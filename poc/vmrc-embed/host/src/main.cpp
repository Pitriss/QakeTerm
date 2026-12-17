#include <QApplication>
#include <QByteArray>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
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
            if (!id || id == ownWindow)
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
};

class VmrcHost final : public QMainWindow
{
public:
    VmrcHost()
    {
        setWindowTitle(QStringLiteral("QakeTerm - VMRC embedding PoC"));
        resize(1100, 760);
        auto *central = new QWidget(this);
        auto *layout = new QVBoxLayout(central);
        layout->setContentsMargins(8, 8, 8, 8);
        auto *controls = new QHBoxLayout;
        m_windows = new QComboBox(central);
        m_windows->setMinimumContentsLength(25);
        m_windows->setPlaceholderText(QStringLiteral("Select the VM console"));
        m_windows->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_all = new QCheckBox(QStringLiteral("Show all windows"), central);
        m_refresh = new QPushButton(QStringLiteral("Refresh"), central);
        m_attach = new QPushButton(QStringLiteral("Embed"), central);
        m_detach = new QPushButton(QStringLiteral("Detach"), central);
        controls->addWidget(m_windows, 1);
        controls->addWidget(m_all);
        controls->addWidget(m_refresh);
        controls->addWidget(m_attach);
        controls->addWidget(m_detach);
        layout->addLayout(controls);

        m_host = new QWidget(central);
        m_host->setAttribute(Qt::WA_NativeWindow);
        m_host->setMinimumSize(320, 240);
        m_content = new QVBoxLayout(m_host);
        m_content->setContentsMargins(0, 0, 0, 0);
        m_content->setSpacing(0);
        m_placeholder = new QLabel(QStringLiteral("Open a VMware Remote Console normally,\n"
            "wait for the VM display, then Refresh, select the console and click Embed."), m_host);
        m_placeholder->setAlignment(Qt::AlignCenter);
        m_content->addWidget(m_placeholder);
        layout->addWidget(m_host, 1);
        m_status = new QLabel(central);
        m_status->setTextFormat(Qt::PlainText);
        m_status->setWordWrap(true);
        m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(m_status);
        setCentralWidget(central);

        connect(m_refresh, &QPushButton::clicked, this, [this] { refresh(); });
        connect(m_all, &QCheckBox::toggled, this, [this] { refresh(); });
        connect(m_windows, &QComboBox::currentIndexChanged, this, [this](int) { updateControls(); });
        connect(m_attach, &QPushButton::clicked, this, [this] { attach(); });
        connect(m_detach, &QPushButton::clicked, this, [this] { detach(true); });
        m_monitor.setInterval(500);
        connect(&m_monitor, &QTimer::timeout, this, [this] { monitor(); });
        updateControls();
        QTimer::singleShot(0, this, [this] { refresh(); });
    }

    ~VmrcHost() override
    {
        detach(false);
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (m_busy) {
            event->ignore();
            return;
        }
        detach(false);
        if (m_embedded) {
            setStatus(QStringLiteral("Close cancelled: detach the VMRC window first."));
            event->ignore();
            return;
        }
        QMainWindow::closeEvent(event);
    }

private:
    xcb_window_t hostId() const
    {
        return static_cast<xcb_window_t>(winId());
    }

    void setStatus(const QString &message)
    {
        m_status->setText(message);
        // Avoid printing VM names, hostnames or connection URLs to logs.
    }

    void updateControls()
    {
        const bool available = m_x11.valid() && !m_embedded && !m_busy;
        m_refresh->setEnabled(available);
        m_all->setEnabled(available);
        m_windows->setEnabled(available);
        m_attach->setEnabled(available && m_windows->currentIndex() >= 0);
        m_detach->setEnabled(m_embedded && !m_busy);
    }

    void refresh()
    {
        if (m_embedded || m_busy)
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
            const auto clients = m_x11.clients(m_all->isChecked(), hostId());
            for (const auto &client : clients) {
                const QString description = QStringLiteral("%1 [%2] (0x%3)")
                    .arg(client.title.isEmpty() ? QStringLiteral("(untitled)") : client.title,
                         client.wmClass.isEmpty() ? QStringLiteral("no class") : client.wmClass)
                    .arg(static_cast<qulonglong>(client.id), 0, 16);
                m_windows->addItem(description, QVariant::fromValue(static_cast<qulonglong>(client.id)));
            }
            const int index = m_windows->findData(previous);
            // Never preselect an unrelated desktop window after refreshing.
            m_windows->setCurrentIndex(index);
        }
        updateControls();
        if (!m_windows->count()) {
            setStatus(QStringLiteral("No matching visible X11 windows. Open/restore VMRC, then Refresh. "
                                     "If necessary, enable Show all windows."));
        } else {
            setStatus(QStringLiteral("Select the actual VM console, not a login or connection dialog, then Embed."));
        }
    }

    void attach()
    {
        if (m_busy || m_embedded || !m_x11.valid() || m_windows->currentIndex() < 0)
            return;
        const auto id = static_cast<xcb_window_t>(m_windows->currentData().toULongLong());
        if (!id || id == hostId() || !m_x11.viewable(id)) {
            setStatus(QStringLiteral("The selected window is no longer visible. Refresh the list."));
            return;
        }
        auto *foreign = QWindow::fromWinId(static_cast<WId>(id));
        if (!foreign) {
            setStatus(QStringLiteral("Qt could not wrap the selected foreign X11 window."));
            return;
        }
        m_busy = true;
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
        if (!m_x11.exists(m_embedded)) {
            qInfo() << "VMRC X11 window disappeared";
            detach(true);
            setStatus(QStringLiteral("The external console window closed. You can select another console."));
            return;
        }
        if (m_x11.isDescendant(m_embedded, hostId())) {
            if (!m_verified) {
                m_verified = true;
                const auto title = m_x11.title(m_embedded);
                setWindowTitle(title.isEmpty() ? QStringLiteral("QakeTerm - embedded VMRC")
                                               : QStringLiteral("QakeTerm - %1").arg(title));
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

    void detach(bool refreshList)
    {
        if (m_busy || !m_embedded)
            return;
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
        if (existed && m_x11.isDescendant(id, hostId())) {
            if (!m_x11.reparentToRoot(id)) {
                qWarning() << "VMRC detach fallback failed";
                m_busy = false;
                setStatus(QStringLiteral("Could not detach the VMRC window from the host."));
                updateControls();
                m_monitor.start();
                return;
            }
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
        m_placeholder->show();
        setWindowTitle(QStringLiteral("QakeTerm - VMRC embedding PoC"));
        m_busy = false;
        if (refreshList)
            refresh();
        updateControls();
        if (restored) {
            setStatus(QStringLiteral("Console detached. VMRC remains running as a separate window."));
            qInfo() << "VMRC detach requested: external window remapped";
        } else {
            setStatus(QStringLiteral("Console released; its external window is no longer available."));
        }
    }

    X11Windows m_x11;
    QComboBox *m_windows = nullptr;
    QCheckBox *m_all = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_attach = nullptr;
    QPushButton *m_detach = nullptr;
    QWidget *m_host = nullptr;
    QVBoxLayout *m_content = nullptr;
    QLabel *m_placeholder = nullptr;
    QLabel *m_status = nullptr;
    QPointer<QWindow> m_foreign;
    QWidget *m_container = nullptr;
    QTimer m_monitor;
    xcb_window_t m_embedded = XCB_WINDOW_NONE;
    int m_ticks = 0;
    bool m_verified = false;
    bool m_busy = false;
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("qaketerm-vmrc-host"));
    if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
        qCritical() << "This PoC requires the Qt XCB platform plugin and an X11 session.";
        return 2;
    }
    VmrcHost window;
    window.show();
    return app.exec();
}
