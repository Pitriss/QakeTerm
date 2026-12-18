#include "VncWorker.h"
#include <QElapsedTimer>
#include <QScopeGuard>
#include <rfb/rfbclient.h>
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
char clientTag;
constexpr int maxDimension = 16384;
constexpr qint64 maxPixels = 32LL * 1024 * 1024;
constexpr int maxClipboard = 256 * 1024;
constexpr size_t maxCommands = 2048;
void discardLog(const char *, ...) {}
}

VncWorker::VncWorker(VncOptions::Connection connection, QList<QHostAddress> addresses,
                     QByteArray password)
    : connection_(std::move(connection)), addresses_(std::move(addresses)),
      password_(std::move(password)), thread_([this] { run(); })
{
}
VncWorker::~VncWorker()
{
    stop();
    if (thread_.joinable())
        thread_.join();
}
void VncWorker::stop()
{
    stopping_ = true;
    std::lock_guard lock(mutex_);
    if (cancelFd_ >= 0)
        ::shutdown(cancelFd_, SHUT_RDWR);
}
VncWorker::Snapshot VncWorker::takeSnapshot()
{
    std::lock_guard lock(mutex_);
    Snapshot result = snapshot_;
    snapshot_.frame = {};
    snapshot_.clipboard.clear();
    snapshot_.hasClipboard = false;
    return result;
}
void VncWorker::enqueue(Command command)
{
    if (connection_.viewOnly || stopping_)
        return;
    std::lock_guard lock(mutex_);
    if (snapshot_.state != State::Connected)
        return;
    if (command.kind == Command::Pointer && !commands_.empty()
        && commands_.back().kind == Command::Pointer && commands_.back().mask == command.mask) {
        commands_.back() = std::move(command);
    } else if (commands_.size() < maxCommands) {
        commands_.push_back(std::move(command));
    } else {
        // Never silently drop a key/button release and leave a key held.
        overflow_ = true;
        stopping_ = true;
        if (cancelFd_ >= 0)
            ::shutdown(cancelFd_, SHUT_RDWR);
    }
}
void VncWorker::key(uint32_t keysym, bool down)
{
    if (keysym)
        enqueue(Command{Command::Key, keysym, down, {}, 0, {}});
}
void VncWorker::pointer(QPoint pos, int mask)
{
    enqueue(Command{Command::Pointer, 0, false, pos, mask, {}});
}
void VncWorker::clipboard(const QString &text)
{
    if (connection_.clipboard && text.toUtf8().size() <= maxClipboard)
        enqueue(Command{Command::Clipboard, 0, false, {}, 0, text});
}

int VncWorker::connectSocket()
{
    // DNS already resolved asynchronously by the session. A single overall
    // deadline covers IPv4/IPv6 candidates; poll checks cancellation promptly.
    QElapsedTimer timer;
    timer.start();
    for (const auto &address : addresses_) {
        if (stopping_ || timer.elapsed() >= 5000)
            break;
        sockaddr_storage storage{};
        socklen_t length;
        auto *sa = reinterpret_cast<sockaddr *>(&storage);
        if (address.protocol() == QAbstractSocket::IPv4Protocol) {
            auto *v4 = reinterpret_cast<sockaddr_in *>(&storage);
            v4->sin_family = AF_INET;
            v4->sin_port = htons(connection_.port);
            v4->sin_addr.s_addr = htonl(address.toIPv4Address());
            length = sizeof(*v4);
        } else if (address.protocol() == QAbstractSocket::IPv6Protocol) {
            auto *v6 = reinterpret_cast<sockaddr_in6 *>(&storage);
            v6->sin6_family = AF_INET6;
            v6->sin6_port = htons(connection_.port);
            const auto bytes = address.toIPv6Address();
            std::memcpy(&v6->sin6_addr, bytes.c, 16);
            const auto scope = address.scopeId();
            if (!scope.isEmpty()) {
                bool numeric = false;
                v6->sin6_scope_id = scope.toUInt(&numeric);
                if (!numeric)
                    v6->sin6_scope_id = if_nametoindex(scope.toUtf8().constData());
            }
            length = sizeof(*v6);
        } else {
            continue;
        }
        const int fd = ::socket(sa->sa_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd < 0)
            continue;
        // The pinned LibVNCClient uses select/FD_SET internally.
        if (fd >= FD_SETSIZE) {
            ::close(fd);
            continue;
        }
        bool connected = ::connect(fd, sa, length) == 0;
        if (!connected && errno == EINPROGRESS) {
            while (!stopping_ && timer.elapsed() < 5000) {
                pollfd pfd{fd, POLLOUT, 0};
                const int result = ::poll(&pfd, 1, 50);
                if (result < 0 && errno == EINTR)
                    continue;
                if (result == 0)
                    continue;
                int error = 0;
                socklen_t size = sizeof(error);
                connected = result > 0 && ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && error == 0;
                break;
            }
        }
        if (connected && !stopping_) {
            int one = 1;
            ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            return fd;
        }
        ::close(fd);
    }
    return -1;
}

VncWorker *VncWorker::self(rfbClient *client)
{
    return static_cast<VncWorker *>(rfbClientGetClientData(client, &clientTag));
}

void VncWorker::run()
{
    // Upstream writes to sockets using write(). Block SIGPIPE on this worker
    // only; a closed VNC socket must not terminate the terminal application.
    sigset_t blockedSignals;
    sigemptyset(&blockedSignals);
    sigaddset(&blockedSignals, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &blockedSignals, nullptr);
    static std::once_flag logFlag;
    std::call_once(logFlag, [] {
        // Do not write untrusted server names / server-provided errors to logs.
        rfbClientLog = discardLog;
        rfbClientErr = discardLog;
    });
    const auto error = connectAndRun();
    password_.fill('\0'); password_.clear();
    std::lock_guard lock(mutex_);
    if (cancelFd_ >= 0) {
        ::close(cancelFd_);
        cancelFd_ = -1;
    }
    commands_.clear();
    snapshot_.state = State::Finished;
    snapshot_.error = overflow_ ? VncOptions::tr("Input queue overflow; connection closed.")
        : stopping_ ? QString() : error;
}

QString VncWorker::connectAndRun()
{
    rfbClient *client = rfbGetClient(8, 3, 4);
    if (!client)
        return VncOptions::tr("Unable to allocate VNC client.");
    const auto cleanup = qScopeGuard([&] { rfbClientCleanup(client); });
    client->serverPort = connection_.port;
    client->readTimeout = 5;
    client->connectTimeout = 5;
    // QImage::Format_RGB32 uses native-endian 0xffRRGGBB.
    client->format.redShift = 16;
    client->format.greenShift = 8;
    client->format.blueShift = 0;
    client->canHandleNewFBSize = TRUE;
    client->appData.shareDesktop = TRUE;
    client->appData.viewOnly = connection_.viewOnly ? TRUE : FALSE;
    client->appData.useRemoteCursor = FALSE;
    const uint32_t scheme = connection_.passwordAuth ? rfbVncAuth : rfbNoAuth;
    SetClientAuthSchemes(client, &scheme, 1);
    if (!client->clientAuthSchemes)
        return VncOptions::tr("Unable to configure authentication.");

    rfbClientSetClientData(client, &clientTag, this);
    client->GetPassword = [](rfbClient *c) -> char * {
        auto *w = self(c);
        if (!w || !w->connection_.passwordAuth || c->authScheme != rfbVncAuth || w->password_.isEmpty())
            return nullptr;
        return ::strdup(w->password_.constData()); // upstream owns/wipes/frees
    };
    client->MallocFrameBuffer = [](rfbClient *c) -> rfbBool {
        auto *w = self(c);
        if (!w || c->width <= 0 || c->height <= 0 || c->width > maxDimension ||
            c->height > maxDimension || qint64(c->width) * c->height > maxPixels)
            return FALSE;
        QImage image(c->width, c->height, QImage::Format_RGB32);
        if (image.isNull())
            return FALSE;
        image.fill(Qt::black);
        w->framebuffer_ = std::move(image);
        c->frameBuffer = w->framebuffer_.bits();
        w->dirty_ = true;
        return TRUE;
    };
    client->FinishedFrameBufferUpdate = [](rfbClient *c) {
        if (auto *w = self(c))
            w->dirty_ = true;
    };
    if (connection_.clipboard && !connection_.viewOnly) {
        // These are noncapturing C callback wrappers.
        client->GotXCutText = [](rfbClient *c, const char *data, int length) {
            auto *w = self(c);
            if (!w || !w->connection_.clipboard || w->connection_.viewOnly ||
                !data || length < 0 || length > maxClipboard)
                return;
            std::lock_guard lock(w->mutex_);
            w->snapshot_.clipboard = QString::fromLatin1(data, length);
            w->snapshot_.hasClipboard = true;
        };
        client->GotXCutTextUTF8 = [](rfbClient *c, const char *data, int length) {
            auto *w = self(c);
            if (!w || !w->connection_.clipboard || w->connection_.viewOnly ||
                !data || length < 0 || length > maxClipboard)
                return;
            std::lock_guard lock(w->mutex_);
            w->snapshot_.clipboard = QString::fromUtf8(data, length);
            w->snapshot_.hasClipboard = true;
        };
    }
    client->sock = connectSocket();
    if (client->sock < 0)
        return VncOptions::tr("Could not connect to VNC server.");
    {
        std::lock_guard lock(mutex_);
        cancelFd_ = fcntl(client->sock, F_DUPFD_CLOEXEC, 0);
        if (cancelFd_ < 0 || stopping_)
            return VncOptions::tr("Connection cancelled or socket unavailable.");
    }
    // Explicit handshake instead of rfbInitClient(): no argv interpretation
    // (especially no conversion of TCP ports below 5900 to display numbers).
    const bool authenticated = InitialiseRFBConnection(client);
    password_.fill('\0'); password_.clear();
    // RFB 3.3 servers select their own security scheme. Reject a mismatch
    // before ever displaying desktop data or sending user input.
    if (!authenticated || client->authScheme != scheme)
        return VncOptions::tr("VNC negotiation failed. Check authentication mode and password.");
    client->width = client->si.framebufferWidth;
    client->height = client->si.framebufferHeight;
    if (!client->MallocFrameBuffer(client))
        return VncOptions::tr("Unsupported or oversized remote framebuffer.");
    client->updateRect.x = client->updateRect.y = 0;
    client->updateRect.w = client->width;
    client->updateRect.h = client->height;
    client->isUpdateRectManagedByLib = TRUE;
    if (!SetFormatAndEncodings(client) ||
        !SendFramebufferUpdateRequest(client, 0, 0, client->width, client->height, FALSE))
        return VncOptions::tr("Could not initialise remote display.");
    {
        std::lock_guard lock(mutex_);
        snapshot_.state = State::Connected;
    }
    QElapsedTimer frameTimer;
    frameTimer.start();
    while (!stopping_) {
        if (!sendCommands(client))
            break;
        const int ready = client->buffered ? 1 : WaitForMessage(client, 15000);
        if (ready < 0 || (ready > 0 && !HandleRFBServerMessage(client)))
            break;
        if (dirty_ && frameTimer.elapsed() >= 33) {
            publishFrame();
            frameTimer.restart();
        }
    }
    return VncOptions::tr("Remote connection closed or interrupted.");
}

void VncWorker::publishFrame()
{
    auto image = framebuffer_.copy(); // never expose the decoder's writable memory
    if (!image.isNull()) {
        // RFB's unused high byte is unspecified; Qt RGB32 requires opaque
        // pixels. Normalize only the published copy, not the decoder buffer.
        for (int y = 0; y < image.height(); ++y) {
            auto *pixels = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x)
                pixels[x] |= 0xff000000u;
        }
        std::lock_guard lock(mutex_);
        snapshot_.frame = std::move(image);
    }
    dirty_ = false;
}

bool VncWorker::sendCommands(rfbClient *client)
{
    std::deque<Command> pending;
    {
        std::lock_guard lock(mutex_);
        pending.swap(commands_);
    }
    if (connection_.viewOnly)
        return true;
    for (auto &cmd : pending) {
        if (stopping_)
            return false;
        switch (cmd.kind) {
        case Command::Key:
            if (!SendKeyEvent(client, cmd.keysym, cmd.down ? TRUE : FALSE))
                return false;
            break;
        case Command::Pointer:
            if (!SendPointerEvent(client, std::clamp(cmd.pos.x(), 0, client->width - 1),
                                  std::clamp(cmd.pos.y(), 0, client->height - 1), cmd.mask))
                return false;
            break;
        case Command::Clipboard: {
            if (!connection_.clipboard)
                break;
#ifdef LIBVNCSERVER_HAVE_LIBZ
            if (client->extendedClipboardServerCapabilities) {
                auto utf8 = cmd.text.toUtf8();
                if (!SendClientCutTextUTF8(client, utf8.data(), int(utf8.size())))
                    return false;
                break;
            }
#endif
            auto latin = cmd.text.toLatin1();
            if (!SendClientCutText(client, latin.data(), int(latin.size())))
                return false;
            break;
        }
        }
    }
    return true;
}
