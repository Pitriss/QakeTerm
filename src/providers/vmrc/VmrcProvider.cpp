#include "../../session/SessionProvider.h"
#include "../../session/SessionProfileProvider.h"
#include "../../session/SessionUriProvider.h"
#include "../../session/SessionUri.h"
#include "VmrcTitle.h"

#include <QByteArray>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSet>
#include <QStandardPaths>
#include <QString>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>
#include <QWindow>

#include <xcb/xcb.h>

#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <memory>

namespace {

// All sessions live on the GUI thread. Reserve an XID even before Qt has
// finished reparenting it, since the WM client list may still advertise it.
QSet<xcb_window_t> &reservedWindows()
{
    static QSet<xcb_window_t> windows;
    return windows;
}

// Only one automatic launch may be awaiting a new console at a time.
QPointer<QWidget> &pendingLaunch()
{
    static QPointer<QWidget> session;
    return session;
}

// Prefer positive process evidence over a guessed match by title. The
// launcher may exec VMRC directly or spawn a child; if it delegates to an
// already running process (or an exited wrapper), use manual selection.
bool belongsToLaunch(uint32_t pid, qint64 launcherPid)
{
    if (!pid || launcherPid <= 0)
        return false;
    for (int depth = 0; depth < 32 && pid > 1; ++depth) {
        if (static_cast<qint64>(pid) == launcherPid)
            return true;
        QFile status(QStringLiteral("/proc/%1/status").arg(pid));
        if (!status.open(QIODevice::ReadOnly | QIODevice::Text))
            return false;
        uint32_t parent = 0;
        while (!status.atEnd()) {
            const QByteArray line = status.readLine();
            if (line.startsWith("PPid:")) {
                bool ok = false;
                parent = line.mid(5).trimmed().toUInt(&ok);
                if (!ok)
                    return false;
                break;
            }
        }
        if (!parent || parent == pid)
            return false;
        pid = parent;
    }
    return false;
}

template <typename T>
using XReply = std::unique_ptr<T, decltype(&std::free)>;

template <typename T>
XReply<T> owned(T *p)
{
    return XReply<T>(p, &std::free);
}

class X11Windows final
{
public:
    X11Windows()
    {
        int screenNumber = 0;
        m_connection = xcb_connect(nullptr, &screenNumber);
        if (!m_connection || xcb_connection_has_error(m_connection))
            return;
        auto screen = xcb_setup_roots_iterator(xcb_get_setup(m_connection));
        while (screenNumber-- > 0 && screen.rem)
            xcb_screen_next(&screen);
        if (screen.rem && screen.data)
            m_root = screen.data->root;
        m_clientList = atom("_NET_CLIENT_LIST");
        m_netName = atom("_NET_WM_NAME");
        m_pid = atom("_NET_WM_PID");
        m_windowType = atom("_NET_WM_WINDOW_TYPE");
        m_normalType = atom("_NET_WM_WINDOW_TYPE_NORMAL");
    }

    ~X11Windows()
    {
        if (m_connection)
            xcb_disconnect(m_connection);
    }

    X11Windows(const X11Windows &) = delete;
    X11Windows &operator=(const X11Windows &) = delete;

    bool valid() const
    {
        return m_connection && m_root && !xcb_connection_has_error(m_connection);
    }

    struct Client {
        xcb_window_t id = XCB_WINDOW_NONE;
        QString title;
        QString wmClass;
        uint32_t pid = 0;
    };

    QVector<Client> clients(bool showAll, xcb_window_t ownWindow) const
    {
        QVector<Client> result;
        if (!valid())
            return result;
        auto list = property(m_root, m_clientList, XCB_ATOM_WINDOW);
        if (!list || list->format != 32 || list->type != XCB_ATOM_WINDOW)
            return result;
        const auto *ids = static_cast<const xcb_window_t *>(xcb_get_property_value(list.get()));
        const int count = xcb_get_property_value_length(list.get()) / sizeof(xcb_window_t);
        for (int i = 0; i < count; ++i) {
            const auto id = ids[i];
            if (!id || id == ownWindow || reservedWindows().contains(id)
                || isDescendant(id, ownWindow))
                continue;
            auto attrs = attributes(id);
            if (!attrs || attrs->map_state != XCB_MAP_STATE_VIEWABLE || attrs->override_redirect)
                continue;
            Client item;
            item.id = id;
            item.pid = pid(id);
            if (item.pid == static_cast<uint32_t>(QCoreApplication::applicationPid()))
                continue;
            item.title = textProperty(id, m_netName, true);
            if (item.title.isEmpty())
                item.title = textProperty(id, XCB_ATOM_WM_NAME, false);
            item.wmClass = textProperty(id, XCB_ATOM_WM_CLASS, false);
            const QString match = item.title + QLatin1Char(' ') + item.wmClass;
            if (!showAll && !match.contains(QStringLiteral("vmware"), Qt::CaseInsensitive)
                         && !match.contains(QStringLiteral("vmrc"), Qt::CaseInsensitive))
                continue;
            if (item.title.isEmpty() && item.wmClass.isEmpty())
                continue;
            result.append(item);
        }
        return result;
    }

    // Include unmapped windows in the pre-launch snapshot. An older
    // minimized console becoming visible is not a new console.
    bool snapshot(QSet<xcb_window_t> &ids) const
    {
        ids.clear();
        auto list = property(m_root, m_clientList, XCB_ATOM_WINDOW);
        if (!list || list->format != 32 || list->type != XCB_ATOM_WINDOW || list->bytes_after)
            return false;
        const auto *values = static_cast<const xcb_window_t *>(xcb_get_property_value(list.get()));
        const int count = xcb_get_property_value_length(list.get()) / sizeof(xcb_window_t);
        for (int i = 0; i < count; ++i)
            ids.insert(values[i]);
        return true;
    }

    bool autoConsole(const Client &client) const
    {
        // Do not automatically take arbitrary VMware windows, authentication
        // dialogs or windows that have not yet acquired a meaningful title.
        const QString klass = client.wmClass.toLower();
        const QString title = client.title.toLower();
        const bool vmrcClass = klass.contains(QStringLiteral("vmrc"))
            || klass.contains(QStringLiteral("vmware remote console"))
            || klass.contains(QStringLiteral("vmware-remote-console"))
            || (klass.contains(QStringLiteral("vmware"))
                && title.contains(QStringLiteral("vmware remote console")));
        if (!vmrcClass || vmrcTabTitle(client.title) == QStringLiteral("VMRC"))
            return false;
        auto transient = property(client.id, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW);
        if (transient && transient->type == XCB_ATOM_WINDOW
            && xcb_get_property_value_length(transient.get()) > 0)
            return false;
        auto types = property(client.id, m_windowType, XCB_ATOM_ATOM);
        if (types && types->type != XCB_ATOM_NONE) {
            if (types->type != XCB_ATOM_ATOM || types->format != 32
                || xcb_get_property_value_length(types.get()) < int(sizeof(xcb_atom_t)))
                return false;
            const auto *values = static_cast<const xcb_atom_t *>(xcb_get_property_value(types.get()));
            // EWMH orders window types by preference. Only NORMAL qualifies.
            if (values[0] != m_normalType)
                return false;
        }
        return true;
    }

    bool exists(xcb_window_t id) const
    {
        return valid() && id && bool(attributes(id));
    }

    bool viewable(xcb_window_t id) const
    {
        if (!valid() || !id)
            return false;
        auto attrs = attributes(id);
        return attrs && attrs->map_state == XCB_MAP_STATE_VIEWABLE;
    }

    QString title(xcb_window_t id) const
    {
        const auto name = textProperty(id, m_netName, true);
        return name.isEmpty() ? textProperty(id, XCB_ATOM_WM_NAME, false) : name;
    }

    bool isDescendant(xcb_window_t child, xcb_window_t ancestor) const
    {
        if (!valid() || !child || !ancestor || child == ancestor)
            return false;
        for (int depth = 0; depth < 32 && child; ++depth) {
            auto tree = owned(xcb_query_tree_reply(m_connection,
                xcb_query_tree(m_connection, child), nullptr));
            if (!tree || !tree->parent || tree->parent == child)
                return false;
            if (tree->parent == ancestor)
                return true;
            child = tree->parent;
        }
        return false;
    }

    // Only used when normal Qt detachment leaves the foreign window below our host.
    bool reparentToRoot(xcb_window_t id) const
    {
        if (!exists(id))
            return false;
        return checked(xcb_reparent_window_checked(m_connection, id, m_root, 40, 40));
    }

    bool map(xcb_window_t id) const
    {
        if (!exists(id))
            return false;
        return checked(xcb_map_window_checked(m_connection, id));
    }

private:
    xcb_atom_t atom(const char *name) const
    {
        auto reply = owned(xcb_intern_atom_reply(m_connection,
            xcb_intern_atom(m_connection, 0, static_cast<uint16_t>(std::strlen(name)), name), nullptr));
        return reply ? reply->atom : XCB_ATOM_NONE;
    }

    XReply<xcb_get_property_reply_t> property(xcb_window_t id, xcb_atom_t key,
                                             xcb_atom_t type = XCB_GET_PROPERTY_TYPE_ANY) const
    {
        if (!valid() || !key || !id)
            return owned<xcb_get_property_reply_t>(nullptr);
        // Bounded reply size; synchronous XCB replies consume BadWindow errors
        // without using the process-global Xlib error handler.
        return owned(xcb_get_property_reply(m_connection,
            xcb_get_property(m_connection, 0, id, key, type, 0, 16384), nullptr));
    }

    XReply<xcb_get_window_attributes_reply_t> attributes(xcb_window_t id) const
    {
        return owned(xcb_get_window_attributes_reply(m_connection,
            xcb_get_window_attributes(m_connection, id), nullptr));
    }

    QString textProperty(xcb_window_t id, xcb_atom_t key, bool utf8) const
    {
        auto reply = property(id, key);
        if (!reply || reply->format != 8)
            return {};
        const auto *data = static_cast<const char *>(xcb_get_property_value(reply.get()));
        const int size = xcb_get_property_value_length(reply.get());
        if (!data || size <= 0)
            return {};
        QByteArray bytes(data, size);
        // WM_CLASS is two NUL-separated strings.
        bytes.replace('\0', ' ');
        return (utf8 ? QString::fromUtf8(bytes) : QString::fromLocal8Bit(bytes)).simplified();
    }

    uint32_t pid(xcb_window_t id) const
    {
        auto reply = property(id, m_pid, XCB_ATOM_CARDINAL);
        if (!reply || reply->format != 32 || reply->type != XCB_ATOM_CARDINAL
                   || xcb_get_property_value_length(reply.get()) < int(sizeof(uint32_t)))
            return 0;
        uint32_t value = 0;
        std::memcpy(&value, xcb_get_property_value(reply.get()), sizeof(value));
        return value;
    }

    bool checked(xcb_void_cookie_t cookie) const
    {
        auto error = owned(xcb_request_check(m_connection, cookie));
        return !error && !xcb_connection_has_error(m_connection);
    }

    xcb_connection_t *m_connection = nullptr;
    xcb_window_t m_root = XCB_WINDOW_NONE;
    xcb_atom_t m_clientList = XCB_ATOM_NONE;
    xcb_atom_t m_netName = XCB_ATOM_NONE;
    xcb_atom_t m_pid = XCB_ATOM_NONE;
    xcb_atom_t m_windowType = XCB_ATOM_NONE;
    xcb_atom_t m_normalType = XCB_ATOM_NONE;
};

class VmrcSession final : public QWidget
{
public:
    explicit VmrcSession(QWidget *parent = nullptr) : QWidget(parent)
    {
        setWindowTitle(vmrcTabTitle({}));
        auto *central = this;
        auto *layout = new QVBoxLayout(central);
        layout->setContentsMargins(6, 6, 6, 6);
        auto *controls = new QHBoxLayout;
        m_windows = new QComboBox(central);
        m_windows->setMinimumContentsLength(16);
        m_windows->setPlaceholderText(QStringLiteral("Select the VM console"));
        m_windows->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_all = new QCheckBox(QStringLiteral("Show all windows"), central);
        m_refresh = new QPushButton(QStringLiteral("Refresh"), central);
        m_attach = new QPushButton(QStringLiteral("Embed"), central);
        m_detach = new QPushButton(QStringLiteral("Detach"), central);
        m_cancelLaunch = new QPushButton(QStringLiteral("Manual selection"), central);
        m_cancelLaunch->hide();
        controls->addWidget(m_windows, 1);
        controls->addWidget(m_all);
        controls->addWidget(m_refresh);
        controls->addWidget(m_attach);
        controls->addWidget(m_detach);
        controls->addWidget(m_cancelLaunch);
        layout->addLayout(controls);

        m_host = new QWidget(central);
        m_host->setAttribute(Qt::WA_NativeWindow);
        m_host->setMinimumSize(1, 1);
        m_content = new QVBoxLayout(m_host);
        m_content->setContentsMargins(0, 0, 0, 0);
        m_content->setSpacing(0);
        m_placeholder = new QLabel(QStringLiteral("Open a VMware Remote Console normally,\n"
            "wait for the VM display, then Refresh, select the console and click Embed."), m_host);
        m_placeholder->setAlignment(Qt::AlignCenter);
        m_placeholder->setWordWrap(true);
        m_content->addWidget(m_placeholder);
        layout->addWidget(m_host, 1);
        m_status = new QLabel(central);
        m_status->setTextFormat(Qt::PlainText);
        m_status->setWordWrap(true);
        m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(m_status);

        connect(m_refresh, &QPushButton::clicked, this, [this] { refresh(); });
        connect(m_all, &QCheckBox::toggled, this, [this] { refresh(); });
        connect(m_windows, &QComboBox::currentIndexChanged, this, [this](int) { updateControls(); });
        connect(m_attach, &QPushButton::clicked, this, [this] { attach(); });
        connect(m_detach, &QPushButton::clicked, this, [this] { detach(true); });
        connect(m_cancelLaunch, &QPushButton::clicked, this, [this] {
            finishLaunch();
            refresh();
            setStatus(QStringLiteral("Automatic selection cancelled. Select the intended VMRC console manually."));
        });
        m_launchTimer.setInterval(400);
        connect(&m_launchTimer, &QTimer::timeout, this, [this] { pollLaunch(); });
        m_monitor.setInterval(500);
        connect(&m_monitor, &QTimer::timeout, this, [this] { monitor(); });
        updateControls();
        QTimer::singleShot(0, this, [this] { refresh(); });
    }

    ~VmrcSession() override
    {
        finishLaunch();
        const auto id = m_embedded;
        if (!detach(false)) {
            qWarning() << "VMRC forced destruction: could not safely detach foreign window";
            reservedWindows().remove(id);
        }
    }

    bool isAvailable() const { return m_x11.valid(); }

    void selectSavedConsole(const QString &name)
    {
        m_savedTitle = vmrcTabTitle(name);
        setWindowTitle(m_savedTitle);
        // MainWindow inserts the new tab synchronously after this factory
        // returns. Only attempt automatic attachment for an exact, unique
        // matching, ordinary VMRC console, never for a login dialog.
        QTimer::singleShot(0, this, [this] {
            refresh();
            const int index = savedMatchIndex();
            if (isVisible() && index >= 0) {
                m_windows->setCurrentIndex(index);
                attach(true);
            }
        });
    }

    bool launchUri(const QString &uri, QString *error)
    {
        if (!isValidVmrcUri(uri)) {
            if (error)
                *error = QStringLiteral("Invalid VMRC URI.");
            return false;
        }
        if (pendingLaunch()) {
            if (error)
                *error = QStringLiteral("Another VMRC console is awaiting automatic attachment. "
                                        "Finish it or choose Manual selection before opening another link.");
            return false;
        }
        QString executable = qEnvironmentVariable("QAKETERM_VMRC_PATH");
        if (executable.isEmpty())
            executable = QStandardPaths::findExecutable(QStringLiteral("vmrc"));
        if (executable.isEmpty() || !QFileInfo(executable).isFile()
            || !QFileInfo(executable).isExecutable()) {
            if (error)
                *error = QStringLiteral("VMRC executable not found. Install VMware Remote Console "
                                        "or set QAKETERM_VMRC_PATH to its executable.");
            return false;
        }
        executable = QFileInfo(executable).absoluteFilePath();
        // Snapshot immediately before launching. If the WM cannot provide a
        // reliable snapshot, launch normally but never auto-select a window.
        const bool canAutoAttach = m_x11.snapshot(m_beforeLaunch);
        QProcess process;
        process.setProgram(executable);
        process.setArguments({uri});
        process.setStandardInputFile(QProcess::nullDevice());
        process.setStandardOutputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        // Invoke the real binary directly, never xdg-open (which would recurse
        // into our own handler), and never a shell. VMRC remains independent.
        if (!process.startDetached(&m_launcherPid)) {
            if (error)
                *error = QStringLiteral("Could not start VMware Remote Console.");
            return false;
        }
        if (canAutoAttach) {
            pendingLaunch() = this;
            m_launchClock.start();
            m_launchTimer.start();
            updateControls();
            setStatus(QStringLiteral("VMRC launched. Waiting for a new console window; "
                                     "complete any VMware login or confirmation dialogs normally."));
        } else {
            QTimer::singleShot(0, this, [this] {
                refresh();
                setStatus(QStringLiteral("VMRC launched, but the X11 window list could not be snapshotted. "
                                         "Select the console manually once it appears."));
            });
        }
        return true;
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        finishLaunch();
        if (!detach(false)) {
            setStatus(QStringLiteral("Close cancelled: detach the VMRC window first."));
            event->ignore();
            return;
        }
        QWidget::closeEvent(event);
    }

private:
    xcb_window_t hostId() const
    {
        return static_cast<xcb_window_t>(m_host->winId());
    }

    xcb_window_t mainWindowId() const
    {
        return static_cast<xcb_window_t>(window()->winId());
    }

    bool belongsToHost(xcb_window_t id) const
    {
        return m_x11.isDescendant(id, hostId())
            || m_x11.isDescendant(id, mainWindowId());
    }

    void setStatus(const QString &message)
    {
        m_status->setText(message);
        // Avoid printing VM names, hostnames or connection URLs to logs.
    }

    void updateControls()
    {
        const bool waiting = m_launchTimer.isActive();
        const bool available = m_x11.valid() && !m_embedded && !m_busy && !waiting;
        m_cancelLaunch->setVisible(waiting);
        m_refresh->setEnabled(available);
        m_all->setEnabled(available);
        m_windows->setEnabled(available);
        m_attach->setEnabled(available && m_windows->currentIndex() >= 0);
        m_detach->setEnabled(m_embedded && !m_busy);
    }

    int savedMatchIndex() const
    {
        if (m_savedTitle.isEmpty() || !m_x11.valid() || m_all->isChecked())
            return -1;
        const auto clients = m_x11.clients(false, mainWindowId());
        int result = -1;
        for (const auto &client : clients) {
            if (!m_x11.autoConsole(client) || vmrcTabTitle(client.title) != m_savedTitle)
                continue;
            const int index = m_windows->findData(QVariant::fromValue(static_cast<qulonglong>(client.id)));
            if (index < 0 || result >= 0)
                return -1;
            result = index;
        }
        return result;
    }

    void refresh()
    {
        if (m_embedded || m_busy || m_launchTimer.isActive())
            return;
        if (!m_x11.valid()) {
            setStatus(QStringLiteral("Cannot connect to X11."));
            updateControls();
            return;
        }
        const auto previous = m_windows->currentData();
        {
            const QSignalBlocker blocker(m_windows);
            m_windows->clear();
            const auto clients = m_x11.clients(m_all->isChecked(), mainWindowId());
            for (const auto &client : clients) {
                const QString description = QStringLiteral("%1 [%2] (0x%3)")
                    .arg(client.title.isEmpty() ? QStringLiteral("(untitled)") : client.title,
                         client.wmClass.isEmpty() ? QStringLiteral("no class") : client.wmClass)
                    .arg(static_cast<qulonglong>(client.id), 0, 16);
                m_windows->addItem(description, QVariant::fromValue(static_cast<qulonglong>(client.id)));
            }
            int index = m_windows->findData(previous);
            // Preserve explicit selections. Otherwise preselect only an exact,
            // unique saved console; never use an unrelated desktop window.
            if (index < 0)
                index = savedMatchIndex();
            m_windows->setCurrentIndex(index);
        }
        updateControls();
        if (!m_savedTitle.isEmpty() && m_windows->currentIndex() < 0) {
            setStatus(QStringLiteral("Saved VMRC console is not uniquely available. Open it in vSphere, "
                                     "then Refresh; select the intended console manually if necessary."));
        } else if (!m_windows->count()) {
            setStatus(QStringLiteral("No matching visible X11 windows. Open/restore VMRC, then Refresh. "
                                     "If necessary, enable Show all windows."));
        } else {
            setStatus(QStringLiteral("Select the actual VM console, not a login or connection dialog, then Embed."));
        }
    }

    void finishLaunch()
    {
        m_launchTimer.stop();
        if (pendingLaunch().data() == this)
            pendingLaunch().clear();
        m_beforeLaunch.clear();
        m_launcherPid = 0;
        m_candidate = XCB_WINDOW_NONE;
        m_candidateSince = 0;
        updateControls();
    }

    void pollLaunch()
    {
        if (!m_launchTimer.isActive())
            return;
        if (!m_x11.valid() || m_launchClock.elapsed() >= 90000) {
            finishLaunch();
            refresh();
            setStatus(QStringLiteral("Automatic VMRC selection timed out. Use Refresh and select the "
                                     "intended console manually; the VMware process was not stopped."));
            return;
        }
        // Do not embed into a hidden native host while the user is completing
        // a login or has switched to another tab. The deadline still applies.
        if (!isVisible()) {
            m_candidate = XCB_WINDOW_NONE;
            return;
        }
        QVector<xcb_window_t> candidates;
        bool unassociated = false;
        const auto clients = m_x11.clients(false, mainWindowId());
        for (const auto &client : clients) {
            if (m_beforeLaunch.contains(client.id) || !m_x11.autoConsole(client))
                continue;
            if (belongsToLaunch(client.pid, m_launcherPid))
                candidates.append(client.id);
            else
                unassociated = true;
        }
        if (candidates.size() > 1) {
            finishLaunch();
            refresh();
            setStatus(QStringLiteral("Multiple new VMRC windows appeared. Select the intended console manually."));
            return;
        }
        if (candidates.isEmpty()) {
            m_candidate = XCB_WINDOW_NONE;
            if (unassociated) {
                finishLaunch();
                refresh();
                setStatus(QStringLiteral("A new VMRC window appeared without a matching launcher PID. "
                                         "Select the intended console manually."));
            }
            return;
        }
        const auto id = candidates.constFirst();
        if (m_candidate != id) {
            m_candidate = id;
            m_candidateSince = m_launchClock.elapsed();
            return;
        }
        // Let the new console finish initialization before Qt reparents it.
        if (m_launchClock.elapsed() - m_candidateSince < 1600)
            return;
        finishLaunch();
        refresh();
        const int index = m_windows->findData(QVariant::fromValue(static_cast<qulonglong>(id)));
        if (index >= 0) {
            m_windows->setCurrentIndex(index);
            attach();
        } else {
            setStatus(QStringLiteral("The new VMRC window changed. Select the intended console manually."));
        }
    }

    void attach(bool fromSavedProfile = false)
    {
        if (m_busy || m_embedded || m_launchTimer.isActive() || !m_x11.valid() || m_windows->currentIndex() < 0)
            return;
        const auto id = static_cast<xcb_window_t>(m_windows->currentData().toULongLong());
        if (!id || reservedWindows().contains(id)) {
            setStatus(QStringLiteral("This console is already attached to another tab. Refresh the list."));
            return;
        }
        // Refresh the eligibility check before wrapping a possibly stale XID.
        const auto clients = m_x11.clients(m_all->isChecked(), mainWindowId());
        bool eligible = false;
        QString selectedTitle;
        for (const auto &client : clients) {
            if (client.id == id) {
                selectedTitle = vmrcTabTitle(client.title);
                eligible = !fromSavedProfile || (m_x11.autoConsole(client)
                    && selectedTitle == m_savedTitle);
                break;
            }
        }
        if (!eligible || !m_x11.viewable(id)) {
            setStatus(QStringLiteral("The selected window is no longer available. Refresh the list."));
            return;
        }
        auto *foreign = QWindow::fromWinId(static_cast<WId>(id));
        if (!foreign) {
            setStatus(QStringLiteral("Qt could not wrap the selected foreign X11 window."));
            return;
        }
        // Preserve the console name before Qt reparents its native window.
        setWindowTitle(selectedTitle);
        m_busy = true;
        reservedWindows().insert(id);
        m_embedded = id;
        m_foreign = foreign;
        m_ticks = 0;
        m_verified = false;
        m_placeholder->hide();
        m_container = QWidget::createWindowContainer(foreign, m_host);
        m_container->setFocusPolicy(Qt::StrongFocus);
        m_container->setMinimumSize(1, 1);
        m_content->addWidget(m_container, 1);
        m_container->show();
        m_busy = false;
        updateControls();
        setStatus(QStringLiteral("Embedding X11 window 0x%1; verifying its parent...")
                  .arg(static_cast<qulonglong>(id), 0, 16));
        qInfo().noquote() << QStringLiteral("VMRC attach requested: XID 0x%1")
                             .arg(static_cast<qulonglong>(id), 0, 16);
        m_monitor.start();
    }

    void monitor()
    {
        if (m_busy || !m_embedded)
            return;
        if (!m_x11.valid()) {
            setStatus(QStringLiteral("X11 connection lost; cannot safely release the console."));
            return;
        }
        if (!m_x11.exists(m_embedded)) {
            qInfo() << "VMRC X11 window disappeared";
            detach(true);
            setStatus(QStringLiteral("The external console window closed. You can select another console."));
            return;
        }
        // Hidden tabs need not be viewable; switching tabs is not a detach.
        if (!isVisible())
            return;
        if (m_x11.isDescendant(m_embedded, hostId())) {
            const QString title = vmrcTabTitle(m_x11.title(m_embedded));
            // A reparented VMRC window may temporarily expose only its
            // product name. Keep the last meaningful console title.
            if (title != QStringLiteral("VMRC") && windowTitle() != title)
                setWindowTitle(title);
            if (!m_verified) {
                m_verified = true;
                setStatus(QStringLiteral("X11 embedding verified. Click inside the VM console to focus it."));
                qInfo() << "VMRC embedding verified: foreign XID is a descendant of the Qt host";
            }
        } else if (m_verified || ++m_ticks >= 10) {
            m_verified = false;
            m_ticks = 10;
            setStatus(QStringLiteral("Selected window is not a descendant of the Qt host. "
                                     "VMRC may have rejected or undone embedding. Click Detach."));
        }
    }

    bool detach(bool refreshList)
    {
        if (m_busy)
            return false;
        if (!m_embedded)
            return true;
        if (!m_x11.valid()) {
            setStatus(QStringLiteral("Cannot safely detach: X11 connection unavailable."));
            return false;
        }
        m_busy = true;
        m_monitor.stop();
        const auto id = m_embedded;
        QPointer<QWindow> foreign = m_foreign;
        QWidget *container = m_container;
        const bool existed = m_x11.exists(id);

        // Qt documents setParent(nullptr) as the way to remove the foreign
        // window from a window container without transferring its native ownership.
        if (existed && foreign) {
            foreign->setParent(nullptr);
            QGuiApplication::sync();
        }
        if (existed && m_x11.exists(id) && belongsToHost(id)) {
            m_x11.reparentToRoot(id);
        }
        // Do not destroy the container while the foreign native window is
        // still below any QakeTerm window, or if X11 can no longer be queried.
        if (!m_x11.valid() || (m_x11.exists(id) && belongsToHost(id))) {
            qWarning() << "VMRC detach fallback failed";
            m_busy = false;
            setStatus(QStringLiteral("Could not detach the VMRC window from the host."));
            updateControls();
            m_monitor.start();
            return false;
        }

        m_embedded = XCB_WINDOW_NONE;
        m_foreign.clear();
        m_container = nullptr;
        if (container) {
            m_content->removeWidget(container);
            delete container;
        }
        if (foreign)
            delete foreign.data();
        // Ensure Qt's reparent/unmap requests are processed before mapping
        // the external window again via our separate XCB connection.
        QGuiApplication::sync();
        const bool restored = existed && m_x11.exists(id) && m_x11.map(id);
        reservedWindows().remove(id);
        m_placeholder->show();
        setWindowTitle(vmrcTabTitle({}));
        m_busy = false;
        if (refreshList)
            refresh();
        updateControls();
        if (restored) {
            setStatus(QStringLiteral("Console detached. VMRC remains running as a separate window."));
            qInfo() << "VMRC detach requested: external window remapped";
        } else if (m_x11.exists(id)) {
            setStatus(QStringLiteral("Console released, but its external window could not be remapped."));
        } else {
            setStatus(QStringLiteral("Console released; its external window is no longer available."));
        }
        return true;
    }

    X11Windows m_x11;
    QString m_savedTitle;
    QComboBox *m_windows = nullptr;
    QCheckBox *m_all = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_attach = nullptr;
    QPushButton *m_detach = nullptr;
    QPushButton *m_cancelLaunch = nullptr;
    QWidget *m_host = nullptr;
    QVBoxLayout *m_content = nullptr;
    QLabel *m_placeholder = nullptr;
    QLabel *m_status = nullptr;
    QPointer<QWindow> m_foreign;
    QWidget *m_container = nullptr;
    QTimer m_monitor;
    QTimer m_launchTimer;
    QElapsedTimer m_launchClock;
    QSet<xcb_window_t> m_beforeLaunch;
    xcb_window_t m_candidate = XCB_WINDOW_NONE;
    qint64 m_candidateSince = 0;
    qint64 m_launcherPid = 0;
    xcb_window_t m_embedded = XCB_WINDOW_NONE;
    int m_ticks = 0;
    bool m_verified = false;
    bool m_busy = false;
};

} // namespace

class VmrcProvider final : public QObject, public SessionProvider, public SessionUriProvider,
                           public SessionProfileProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)
    Q_INTERFACES(SessionProvider SessionUriProvider SessionProfileProvider)
public:
    QString id() const override { return QStringLiteral("vmrc"); }
    QString displayName() const override { return tr("VMware Remote Console (VMRC)"); }

    QList<SessionProfileField> profileFields() const override
    {
        return {{QStringLiteral("console"), tr("VM console name"), {},
                 tr("Server name from the VMRC window title, not a URI"), true}};
    }

    QString validateProfile(const SessionProfileOptions &options) const override
    {
        const QString name = options.value(QStringLiteral("console"));
        if (name.size() > 256 || vmrcTabTitle(name) == QStringLiteral("VMRC"))
            return tr("Enter a specific VM console name, not a VMware URL or ticket.");
        return {};
    }

    QWidget *createSessionFromProfile(const SessionProfileOptions &options,
                                      QWidget *parent, QString *error) override
    {
        const QString invalid = validateProfile(options);
        if (!invalid.isEmpty()) {
            if (error) *error = invalid;
            return nullptr;
        }
        auto *session = static_cast<VmrcSession *>(createSession(parent, error));
        if (session)
            session->selectSavedConsole(options.value(QStringLiteral("console")));
        return session;
    }

    QStringList uriSchemes() const override { return {QStringLiteral("vmrc")}; }

    QWidget *createSessionFromUri(const QString &uri, QWidget *parent, QString *error) override
    {
        auto *session = static_cast<VmrcSession *>(createSession(parent, error));
        if (!session)
            return nullptr;
        if (!session->launchUri(uri, error)) {
            delete session;
            return nullptr;
        }
        return session;
    }

    QWidget *createSession(QWidget *parent, QString *error) override
    {
        if (error)
            error->clear();
        if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
            if (error)
                *error = tr("The VMRC embedding provider currently requires X11 (Qt xcb).");
            return nullptr;
        }
        auto *session = new VmrcSession(parent);
        if (!session->isAvailable()) {
            if (error)
                *error = tr("Cannot connect to X11.");
            delete session;
            return nullptr;
        }
        return session;
    }
};

#include "VmrcProvider.moc"
