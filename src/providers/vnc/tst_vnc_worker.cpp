#include "VncWorker.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtEndian>
#include <cstdio>
#include <memory>
#include <chrono>

namespace {
QByteArray readExactly(QTcpSocket *socket, qsizetype len)
{
    QByteArray result;
    QElapsedTimer timeout;
    timeout.start();
    while (result.size() < len && timeout.elapsed() < 3000) {
        if (!socket->bytesAvailable() && !socket->waitForReadyRead(100))
            continue;
        result += socket->read(len - result.size());
    }
    return result;
}
bool writeBytes(QTcpSocket *socket, const QByteArray &data)
{
    if (socket->write(data) != data.size())
        return false;
    while (socket->bytesToWrite() && socket->waitForBytesWritten(1000)) {}
    return !socket->bytesToWrite();
}
void word(QByteArray &data, quint16 value)
{
    auto be = qToBigEndian(value);
    data.append(reinterpret_cast<const char *>(&be), sizeof(be));
}
void dword(QByteArray &data, quint32 value)
{
    auto be = qToBigEndian(value);
    data.append(reinterpret_cast<const char *>(&be), sizeof(be));
}
// Minimal local RFB 3.8 peer, no external VNC server or system libvncserver.
bool hello(QTcpSocket *peer, bool passwordAuth)
{
    if (!writeBytes(peer, "RFB 003.008\n") || readExactly(peer, 12) != "RFB 003.008\n")
        return false;
    const char scheme = passwordAuth ? 2 : 1;
    if (!writeBytes(peer, QByteArray(1, char(1)) + QByteArray(1, scheme)) || readExactly(peer, 1) != QByteArray(1, scheme))
        return false;
    if (passwordAuth) {
        // Independent DES test vector: password "password", each key byte
        // bit reversed, encrypt the sixteen-byte sequence 00..0f in ECB.
        if (!writeBytes(peer, QByteArray::fromHex("000102030405060708090a0b0c0d0e0f"))
            || readExactly(peer, 16) != QByteArray::fromHex("b866924125c8eebb9debc1db61c538e2"))
            return false;
    }
    if (!writeBytes(peer, QByteArray(4, '\0')) || readExactly(peer, 1).size() != 1)
        return false;
    QByteArray init;
    word(init, 2); word(init, 2);
    init += QByteArray::fromHex("2018000100ff00ff00ff100800000000");
    dword(init, 4); init += "Test";
    return writeBytes(peer, init);
}
bool config(QTcpSocket *peer)
{
    auto format = readExactly(peer, 20);
    if (format.size() != 20 || format.at(0) != 0 || format.at(4) != 32 || format.at(14) != 16)
        return false;
    auto enc = readExactly(peer, 4);
    if (enc.size() != 4 || enc.at(0) != 2)
        return false;
    auto count = qFromBigEndian<quint16>(enc.constData()+2);
    if (readExactly(peer, count * 4).size() != count * 4)
        return false;
    auto request = readExactly(peer, 10);
    return request.size() == 10 && request.at(0) == 3;
}
bool waitFrame(VncWorker &worker, QRgb expected)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000) {
        auto state = worker.takeSnapshot();
        if (!state.frame.isNull() && state.frame.pixel(0,0) == expected)
            return true;
        if (state.state == VncWorker::State::Finished)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    return false;
}
bool scenario(bool viewOnly, bool passwordAuth)
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost))
        return false;
    VncOptions::Connection connection;
    connection.host = "127.0.0.1";
    connection.port = server.serverPort(); // a real TCP port, never a display number
    connection.passwordAuth = passwordAuth;
    connection.viewOnly = viewOnly;
    connection.clipboard = true;
    VncWorker worker(connection, {QHostAddress::LocalHost}, passwordAuth ? QByteArray("password") : QByteArray());
    if (!server.waitForNewConnection(3000))
        return false;
    auto *peer = server.nextPendingConnection();
    if (!hello(peer, passwordAuth) || !config(peer))
        return false;
    QByteArray frame = QByteArray::fromHex("00000001"); // framebuffer update, 1 rect
    word(frame, 0); word(frame, 0); word(frame, 2); word(frame, 2); dword(frame, 0);
    // Raw 32 bpp native-endian pixels (red).
    for (int i = 0; i < 4; ++i) {
        quint32 p = 0x00ff0000;
        frame.append(reinterpret_cast<const char *>(&p), sizeof(p));
    }
    if (!writeBytes(peer, frame) || !waitFrame(worker, qRgb(255,0,0)))
        return false;
    const auto next = readExactly(peer, 10);
    if (next.size() != 10 || next[0] != 3)
        return false;
    worker.key('a', true);
    worker.key('a', false);
    worker.pointer({1,1}, 1);
    worker.pointer({1,1}, 0);
    if (viewOnly) {
        if (peer->bytesAvailable() || peer->waitForReadyRead(250))
            return false;
    } else {
        const auto input = readExactly(peer, 28);
        if (input.size() != 28 || input[0] != 4 || input[1] != 1 || input[7] != 'a'
            || input[8] != 4 || input[9] != 0 || input[16] != 5 || input[17] != 1
            || input[22] != 5 || input[23] != 0)
            return false;
    }
    // A remote cut-text message must not leak into view-only sessions.
    QByteArray cut = QByteArray::fromHex("03000000");
    dword(cut, 4); cut += "test";
    if (!writeBytes(peer, cut))
        return false;
    bool gotClipboard = false;
    QElapsedTimer clipboardTimer;
    clipboardTimer.start();
    while (clipboardTimer.elapsed() < (viewOnly ? 250 : 1500)) {
        auto update = worker.takeSnapshot();
        if (update.hasClipboard) {
            gotClipboard = update.clipboard == "test";
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    if (gotClipboard == viewOnly)
        return false;
    worker.clipboard("local");
    if (viewOnly) {
        if (peer->bytesAvailable() || peer->waitForReadyRead(200))
            return false;
    } else {
        const auto sent = readExactly(peer, 13);
        if (sent != QByteArray::fromHex("0600000000000005") + "local")
            return false;
    }
    worker.stop();
    return true;
}
bool cancelHandshake()
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost))
        return false;
    VncOptions::Connection c;
    c.host = "127.0.0.1"; c.port = server.serverPort(); c.passwordAuth = false;
    auto worker = std::make_unique<VncWorker>(c, QList<QHostAddress>{QHostAddress::LocalHost}, QByteArray());
    if (!server.waitForNewConnection(3000))
        return false;
    server.nextPendingConnection();
    QElapsedTimer timer;
    timer.start();
    worker.reset(); // server intentionally never sends the greeting
    return timer.elapsed() < 1500;
}
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    for (bool viewOnly : {false,true}) {
        for (bool passwordAuth : {false,true}) {
            if (!scenario(viewOnly, passwordAuth)) {
                std::fprintf(stderr,"FAIL: local RFB test (viewOnly=%d, passwordAuth=%d)\n",viewOnly,passwordAuth);
                return 1;
            }
        }
    }
    if (!cancelHandshake()) {
        std::fprintf(stderr,"FAIL: cancel stalled handshake\n");
        return 1;
    }
    return 0;
}
