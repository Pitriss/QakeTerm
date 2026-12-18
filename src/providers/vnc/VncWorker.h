#pragma once

#include "VncOptions.h"
#include <QImage>
#include <QList>
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>

struct _rfbClient;

// All RFB operations and the mutable framebuffer live on one connection's
// worker thread. The GUI only exchanges bounded commands and copied images.
class VncWorker final
{
public:
    enum class State { Connecting, Connected, Finished };
    struct Snapshot {
        State state = State::Connecting;
        QString error;
        QImage frame; // latest new frame, not an unbounded queued signal
        QString clipboard;
        bool hasClipboard = false;
    };

    VncWorker(VncOptions::Connection connection, QList<QHostAddress> addresses, QByteArray password);
    ~VncWorker();
    VncWorker(const VncWorker &) = delete;
    VncWorker &operator=(const VncWorker &) = delete;

    void stop();
    Snapshot takeSnapshot();
    void key(uint32_t keysym, bool down);
    void pointer(QPoint position, int mask);
    void clipboard(const QString &text);

private:
    struct Command {
        enum Kind { Key, Pointer, Clipboard } kind;
        uint32_t keysym = 0;
        bool down = false;
        QPoint pos;
        int mask = 0;
        QString text;
    };
    void enqueue(Command command);
    void run();
    QString connectAndRun();
    int connectSocket();
    bool sendCommands(_rfbClient *client);
    void publishFrame();
    static VncWorker *self(_rfbClient *client);

    const VncOptions::Connection connection_;
    const QList<QHostAddress> addresses_;
    QByteArray password_; // accessed by worker only after construction
    QImage framebuffer_;
    bool dirty_ = false;
    std::mutex mutex_;
    std::deque<Command> commands_;
    Snapshot snapshot_;
    int cancelFd_ = -1; // duplicate owned under mutex, never a borrowed fd
    std::atomic<bool> stopping_{false};
    bool overflow_ = false;
    std::thread thread_;
};
