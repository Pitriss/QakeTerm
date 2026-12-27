#include "ScrcpySession.h"
#include "ScrcpyAppPanel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWindow>
#include <QWidget>
#include <QDebug>
#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QUuid>
#include <cstdlib>
#include <utility>

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <xcb/xcb.h>

namespace {
// Checked XCB queries tolerate windows disappearing during discovery. Do not
// install a process-global Xlib error handler inside a dynamically loaded plugin.
xcb_atom_t findAtom(xcb_connection_t *connection, const char *name, uint16_t length)
{
    auto *reply = xcb_intern_atom_reply(connection,
        xcb_intern_atom(connection, 1, length, name), nullptr);
    const xcb_atom_t atom = reply ? reply->atom : static_cast<xcb_atom_t>(XCB_ATOM_NONE);
    std::free(reply);
    return atom;
}

bool setInputFocus(xcb_connection_t *connection, xcb_window_t window, uint8_t revertTo)
{
    auto *error = xcb_request_check(connection,
        xcb_set_input_focus_checked(connection, revertTo, window, XCB_CURRENT_TIME));
    const bool ok = !error && !xcb_connection_has_error(connection);
    std::free(error);
    return ok;
}
}

ScrcpySession::ScrcpySession(QString scrcpyPath, QString adbPath, QString serial,
                             QString title, QWidget *parent)
    : QWidget(parent),
      m_scrcpyPath(std::move(scrcpyPath)),
      m_adbPath(std::move(adbPath)),
      m_serial(std::move(serial))
{
    setWindowTitle(title);

    auto *central = this;
    auto *rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(8);

    m_videoHost = new QWidget(central);
    m_videoHost->setObjectName(QStringLiteral("scrcpyVideoHost"));
    m_videoHost->setAttribute(Qt::WA_NativeWindow);
    m_videoHost->setMinimumSize(1, 1);
    auto *videoLayout = new QVBoxLayout(m_videoHost);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    videoLayout->setSpacing(0);

    m_placeholder = new QLabel(
        QStringLiteral("Press Start scrcpy to launch the Android mirror.\n"
                       "The scrcpy X11 window will be reparented into this area."),
        m_videoHost);
    m_placeholder->setAlignment(Qt::AlignCenter);
    videoLayout->addWidget(m_placeholder);
    rootLayout->addWidget(m_videoHost, 1);

    auto *controlPanel = new QWidget(central);
    controlPanel->setObjectName(QStringLiteral("scrcpyControlPanel"));
    controlPanel->setMinimumWidth(220);
    controlPanel->setMaximumWidth(320);
    auto *controls = new QVBoxLayout(controlPanel);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(6);
    m_startButton = new QPushButton(QStringLiteral("Start scrcpy"), controlPanel);
    m_stopButton = new QPushButton(QStringLiteral("Stop scrcpy"), controlPanel);
    m_stopButton->setEnabled(false);
    m_screenOffButton = new QPushButton(QStringLiteral("Display off"), controlPanel);
    m_screenOnButton = new QPushButton(QStringLiteral("Display on"), controlPanel);
    m_audioButton = new QPushButton(QStringLiteral("Audio: Off"), controlPanel);
    m_screenOffButton->setEnabled(false);
    m_screenOnButton->setEnabled(false);
    m_audioButton->setEnabled(false);
    m_screenOffButton->setToolTip(QStringLiteral("Turn the Android display off while keeping mirroring active."));
    m_screenOnButton->setToolTip(QStringLiteral("Turn the Android display back on."));
    m_audioButton->setToolTip(QStringLiteral("Start or stop independent audio forwarding without restarting the video."));
    controls->addWidget(m_startButton);
    controls->addWidget(m_stopButton);
    controls->addSpacing(4);
    controls->addWidget(m_screenOffButton);
    controls->addWidget(m_screenOnButton);
    controls->addWidget(m_audioButton);
    controls->addSpacing(6);
    m_appPanel = new ScrcpyAppPanel(m_scrcpyPath, m_adbPath, m_serial, controlPanel);
    controls->addWidget(m_appPanel);
    controls->addStretch(1);

    m_status = new QLabel(QStringLiteral("Stopped"), controlPanel);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    controls->addWidget(m_status);
    rootLayout->addWidget(controlPanel);

    // A windowless audio-only session has its own lifecycle. Never restart
    // or reparent the video client when changing audio playback.
    m_audioProcess = new QProcess(this);
    m_audioProcess->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_audioProcess, &QProcess::readyRead, this, [this] {
        const QByteArray output = m_audioProcess->readAll();
        if (!output.isEmpty()) {
            const QString text = QString::fromLocal8Bit(output).trimmed();
            if (!text.isEmpty())
                m_audioProcess->setProperty("qaketermLastAudioOutput", text.right(2048));
            qInfo().noquote() << "[audio]" << text;
        }
    });
    connect(m_audioProcess, &QProcess::stateChanged, this, [this](QProcess::ProcessState) {
        updateAudioButton();
        updateTransportButtons();
    });
    connect(m_audioProcess, &QProcess::started, this, [this] {
        m_audioProcess->setProperty("qaketermLastAudioOutput", QString());
        if (!m_audioStopping)
            setStatus(QStringLiteral("Audio-only scrcpy started (PID %1).").arg(m_audioProcess->processId()));
    });
    connect(m_audioProcess, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
        updateAudioButton();
        if (!m_audioStopping) {
            const QString mode = m_audioProcess->property("qaketermAudioMode").toString();
            const bool fallbackTried = m_audioProcess->property("qaketermAudioFallbackTried").toBool();
            if (exitCode != 0 && mode == QStringLiteral("playback") && !fallbackTried) {
                m_audioProcess->setProperty("qaketermAudioFallbackTried", true);
                m_audioProcess->setProperty("qaketermAudioMode", QStringLiteral("output"));
                m_audioProcess->setArguments({
                    QStringLiteral("--serial=%1").arg(m_serial),
                    QStringLiteral("--no-window"),
                    QStringLiteral("--audio-codec=aac"),
                    QStringLiteral("--audio-buffer=200")
                });
                setStatus(QStringLiteral("Playback audio capture failed; retrying the device output source..."));
                QTimer::singleShot(150, m_audioProcess, [this] {
                    if (!m_audioStopping && !m_stopping
                        && m_audioProcess->state() == QProcess::NotRunning)
                        m_audioProcess->start();
                });
                return;
            }
            QString message = QStringLiteral("Audio-only scrcpy exited (code %1, %2); video unaffected.")
                                  .arg(exitCode)
                                  .arg(exitStatus == QProcess::NormalExit
                                           ? QStringLiteral("normal") : QStringLiteral("crashed"));
            const QString details = m_audioProcess->property("qaketermLastAudioOutput").toString();
            if (exitCode != 0 && !details.isEmpty())
                message += QStringLiteral(" Last output: %1").arg(details.section(QLatin1Char('\n'), -1));
            setStatus(message);
        }
    });
    connect(m_audioProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        updateAudioButton();
        if (!m_audioStopping)
            setStatus(QStringLiteral("Audio-only scrcpy error: %1").arg(m_audioProcess->errorString()));
    });

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    // Use the selected portable distribution, including its matching ADB and
    // server JAR, rather than accidentally mixing versions from PATH.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("ADB"), m_adbPath);
    const QDir runtime = QFileInfo(m_scrcpyPath).absoluteDir();
    const QString server = runtime.filePath(QStringLiteral("scrcpy-server"));
    if (!environment.contains(QStringLiteral("SCRCPY_SERVER_PATH")) && QFileInfo(server).isFile()) {
        environment.insert(QStringLiteral("SCRCPY_SERVER_PATH"), server);
    }
    for (auto *process : {m_process, m_audioProcess}) {
        process->setProcessEnvironment(environment);
        process->setWorkingDirectory(runtime.absolutePath());
    }
    connect(m_process, &QProcess::readyRead, this, [this] {
        const QByteArray output = m_process->readAll();
        if (!output.isEmpty())
            qInfo().noquote() << QString::fromLocal8Bit(output).trimmed();
    });
    connect(m_process, &QProcess::stateChanged, this, [this](QProcess::ProcessState) {
        updateTransportButtons();
        updateAudioButton();
    });
    connect(m_process, &QProcess::started, this, [this] {
        m_unexpectedMirrorExit = false;
        updateTransportButtons();
        updateAudioButton();
        setStatus(QStringLiteral("scrcpy started; waiting for its X11 window..."));
        if (!m_stopping) {
            m_startupTime.start();
            m_embedTimer->start();
        }
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
        m_embedTimer->stop();
        detachWindow();
        stopAudio();
        const bool unexpected = !m_stopping;
        if (unexpected) {
            m_unexpectedMirrorExit = true;
            if (m_appPanel && !m_appPanel->deviceOnline())
                m_resumeMirrorOnReconnect = true;
        }
        updateTransportButtons();
        updateAudioButton();
        if (m_resumeMirrorOnReconnect && m_appPanel && !m_appPanel->deviceOnline()) {
            setStatus(QStringLiteral("ADB disconnected; mirror will resume automatically."));
        } else {
            setStatus(QStringLiteral("scrcpy exited (code %1, %2)")
                          .arg(exitCode)
                          .arg(exitStatus == QProcess::NormalExit
                                   ? QStringLiteral("normal") : QStringLiteral("crashed")));
        }
    });
    connect(m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        Q_UNUSED(error)
        setStatus(QStringLiteral("scrcpy process error: %1").arg(m_process->errorString()));
        updateTransportButtons();
        updateAudioButton();
    });

    m_embedTimer = new QTimer(this);
    // Let SDL finish initializing its window and renderer before reparenting.
    m_embedTimer->setInterval(2500);
    connect(m_embedTimer, &QTimer::timeout, this, &ScrcpySession::pollForWindow);

    m_display = XOpenDisplay(nullptr);
    int screen = 0;
    m_xcb = xcb_connect(nullptr, &screen);
    if (m_xcb && !xcb_connection_has_error(m_xcb)) {
        auto roots = xcb_setup_roots_iterator(xcb_get_setup(m_xcb));
        for (int i = 0; i < screen && roots.rem; ++i) xcb_screen_next(&roots);
        if (roots.rem) m_root = roots.data->root;
        m_netWmName = findAtom(m_xcb, "_NET_WM_NAME", 12);
        m_netActiveWindow = findAtom(m_xcb, "_NET_ACTIVE_WINDOW", 18);
    }
    if (m_display) {
        int eventBase = 0, errorBase = 0, major = 0, minor = 0;
        m_xtest = XTestQueryExtension(m_display, &eventBase, &errorBase, &major, &minor);
    }
    if (!isAvailable()) {
        m_startButton->setEnabled(false);
        setStatus(QStringLiteral("Cannot open X11 display or XTest extension."));
    }

    connect(m_startButton, &QPushButton::clicked, this, &ScrcpySession::startScrcpy);
    connect(m_stopButton, &QPushButton::clicked, this, &ScrcpySession::stopScrcpy);
    connect(m_screenOffButton, &QPushButton::clicked, this, [this] {
        if (sendScrcpyShortcut(false, XK_o))
            setStatus(QStringLiteral("Requested Android display off."));
        else
            setStatus(QStringLiteral("Could not send the display-off shortcut to scrcpy."));
    });
    connect(m_screenOnButton, &QPushButton::clicked, this, [this] {
        if (sendScrcpyShortcut(true, XK_o))
            setStatus(QStringLiteral("Requested Android display on."));
        else
            setStatus(QStringLiteral("Could not send the display-on shortcut to scrcpy."));
    });
    connect(m_audioButton, &QPushButton::clicked, this, &ScrcpySession::toggleAudio);
    m_appPanel->setRaiseWindowCallback([this](const QString &title) {
        return raiseExternalWindow(title);
    });
    m_appPanel->setConnectivityChangedCallback([this](bool online) {
        handleDeviceConnectivity(online);
    });
}

ScrcpySession::~ScrcpySession()
{
    if (m_appPanel)
        m_appPanel->shutdown();
    stopScrcpy();
    // Do not allow late QProcess callbacks into an object being destroyed.
    disconnect(m_process, nullptr, this, nullptr);
    disconnect(m_audioProcess, nullptr, this, nullptr);
    if (m_xcb) xcb_disconnect(m_xcb);
    if (m_display) XCloseDisplay(m_display);
}

bool ScrcpySession::isAvailable() const
{
    return m_display && m_xcb && m_root && m_xtest && !xcb_connection_has_error(m_xcb);
}

void ScrcpySession::closeEvent(QCloseEvent *event)
{
    // SessionPage sends a real close event for tab removal and application
    // shutdown. Hide/show (tab switch or Quake mode) must not stop processes.
    if (stopScrcpy()) {
        if (m_appPanel)
            m_appPanel->shutdown();
        event->accept();
    } else {
        event->ignore();
    }
}

void ScrcpySession::startScrcpy()
{
    if (!isAvailable() || m_stopping || m_process->state() != QProcess::NotRunning
        || m_audioProcess->state() != QProcess::NotRunning
        || (m_appPanel && !m_appPanel->deviceOnline())) {
        if (m_appPanel && !m_appPanel->deviceOnline()) {
            m_resumeMirrorOnReconnect = true;
            setStatus(QStringLiteral("ADB device is offline; mirror will start after reconnect."));
        }
        return;
    }

    m_resumeMirrorOnReconnect = false;
    m_unexpectedMirrorExit = false;
    detachWindow();
    m_startButton->setEnabled(false);
    m_stopButton->setEnabled(true);
    // A fresh title per launch prevents a second tab or stale external window
    // from being captured by the wrong session.
    m_windowTitle = QStringLiteral("QakeTerm-scrcpy-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    m_process->setProgram(m_scrcpyPath);
    QStringList arguments{
        QStringLiteral("--serial=%1").arg(m_serial),
        QStringLiteral("--window-title=%1").arg(m_windowTitle),
        QStringLiteral("--window-borderless"),
        QStringLiteral("--keyboard=uhid"),
        QStringLiteral("--shortcut-mod=lalt"),
        QStringLiteral("--no-audio")
    };
    m_process->setArguments(arguments);
    setStatus(QStringLiteral("Launching %1 for device %2...").arg(m_scrcpyPath, m_serial));
    m_process->start();
}

bool ScrcpySession::stopScrcpy()
{
    if (m_stopping) return false;
    m_resumeMirrorOnReconnect = false;
    m_unexpectedMirrorExit = false;
    m_stopping = true;
    m_embedTimer->stop();
    m_startButton->setEnabled(false);
    m_stopButton->setEnabled(false);
    stopAudio();
    if (m_process->state() != QProcess::NotRunning) {
        m_process->terminate();
        if (!m_process->waitForFinished(1800) && m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(1800);
        }
    }
    const bool stopped = m_process->state() == QProcess::NotRunning
        && m_audioProcess->state() == QProcess::NotRunning;
    if (m_process->state() == QProcess::NotRunning) detachWindow();
    m_stopping = false;
    updateTransportButtons();
    updateAudioButton();
    setStatus(stopped ? QStringLiteral("Stopped") : QStringLiteral("Could not stop all scrcpy processes."));
    return stopped;
}

void ScrcpySession::pollForWindow()
{
    if (m_embeddedWindow || m_process->state() == QProcess::NotRunning || m_stopping)
        return;
    if (!isAvailable() || m_startupTime.elapsed() >= 30000) {
        const bool reconnecting = m_appPanel && !m_appPanel->deviceOnline();
        stopScrcpy();
        if (reconnecting) {
            m_resumeMirrorOnReconnect = true;
            setStatus(QStringLiteral("ADB disconnected; mirror will resume automatically."));
        } else {
            setStatus(QStringLiteral("Cannot acquire the scrcpy window (timeout or lost X11 connection). Check the log and retry."));
        }
        return;
    }
    const auto window = findWindow(m_root, m_windowTitle);
    if (window) attachWindow(window);
}

void ScrcpySession::attachWindow(unsigned long windowId)
{
    if (m_embeddedWindow || !windowId)
        return;

    auto *foreignWindow = QWindow::fromWinId(static_cast<WId>(windowId));
    if (!foreignWindow) {
        setStatus(QStringLiteral("Qt could not wrap the scrcpy X11 window."));
        return;
    }

    m_windowContainer = QWidget::createWindowContainer(foreignWindow, m_videoHost);
    m_windowContainer->setFocusPolicy(Qt::StrongFocus);
    m_windowContainer->setMinimumSize(1, 1);
    m_videoHost->layout()->removeWidget(m_placeholder);
    m_placeholder->hide();
    m_videoHost->layout()->addWidget(m_windowContainer);
    m_embeddedWindow = windowId;
    m_embedTimer->stop();
    m_screenOffButton->setEnabled(true);
    m_screenOnButton->setEnabled(true);
    updateAudioButton();
    setStatus(QStringLiteral("Embedded X11 window 0x%1. Click the Android view to focus it.")
                  .arg(static_cast<qulonglong>(windowId), 0, 16));
    qInfo() << "Embedded scrcpy X11 window:" << Qt::hex << static_cast<qulonglong>(windowId);
}

void ScrcpySession::detachWindow()
{
    if (m_windowContainer) {
        m_videoHost->layout()->removeWidget(m_windowContainer);
        delete m_windowContainer;
        m_windowContainer = nullptr;
    }
    m_embeddedWindow = 0;
    updateAudioButton();
    if (m_screenOffButton)
        m_screenOffButton->setEnabled(false);
    if (m_screenOnButton)
        m_screenOnButton->setEnabled(false);
    if (m_placeholder) {
        if (m_videoHost->layout()->indexOf(m_placeholder) < 0)
            m_videoHost->layout()->addWidget(m_placeholder);
        m_placeholder->show();
    }
}

unsigned long ScrcpySession::findWindow(unsigned long parent, const QString &title, int depth,
                                        bool requireViewable) const
{
    if (!m_xcb || depth > 12 || xcb_connection_has_error(m_xcb)) return 0;
    auto *reply = xcb_query_tree_reply(m_xcb, xcb_query_tree(m_xcb, parent), nullptr);
    if (!reply) return 0;
    const auto *children = xcb_query_tree_children(reply);
    const int count = xcb_query_tree_children_length(reply);
    unsigned long found = 0;
    for (int i = 0; i < count && !found; ++i) {
        if (windowTitleMatches(children[i], title)) {
            auto *attributes = xcb_get_window_attributes_reply(m_xcb,
                xcb_get_window_attributes(m_xcb, children[i]), nullptr);
            if (attributes && (!requireViewable || attributes->map_state == XCB_MAP_STATE_VIEWABLE))
                found = children[i];
            std::free(attributes);
        }
        if (!found) found = findWindow(children[i], title, depth + 1, requireViewable);
    }
    std::free(reply);
    return found;
}

bool ScrcpySession::windowTitleMatches(unsigned long window, const QString &title) const
{
    const QByteArray expected = title.toUtf8();
    for (const xcb_atom_t atom : {static_cast<xcb_atom_t>(m_netWmName), static_cast<xcb_atom_t>(XCB_ATOM_WM_NAME)}) {
        if (atom == XCB_ATOM_NONE) continue;
        auto *reply = xcb_get_property_reply(m_xcb,
            xcb_get_property(m_xcb, 0, window, atom, XCB_GET_PROPERTY_TYPE_ANY, 0, 256), nullptr);
        if (!reply) continue;
        const bool matches = reply->format == 8 && reply->bytes_after == 0
            && QByteArray(static_cast<const char *>(xcb_get_property_value(reply)),
                          xcb_get_property_value_length(reply)) == expected;
        std::free(reply);
        if (matches) return true;
    }
    return false;
}

bool ScrcpySession::raiseExternalWindow(const QString &title)
{
    if (!m_xcb || !m_root || xcb_connection_has_error(m_xcb))
        return false;
    const unsigned long window = findWindow(m_root, title, 0, false);
    if (!window)
        return false;

    xcb_map_window(m_xcb, static_cast<xcb_window_t>(window));
    const uint32_t stackMode = XCB_STACK_MODE_ABOVE;
    xcb_configure_window(m_xcb, static_cast<xcb_window_t>(window),
                         XCB_CONFIG_WINDOW_STACK_MODE, &stackMode);
    if (m_netActiveWindow != XCB_ATOM_NONE) {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.window = static_cast<xcb_window_t>(window);
        event.type = static_cast<xcb_atom_t>(m_netActiveWindow);
        event.format = 32;
        event.data.data32[0] = 1;
        event.data.data32[1] = XCB_CURRENT_TIME;
        xcb_send_event(m_xcb, 0, m_root,
                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       reinterpret_cast<const char *>(&event));
    } else {
        setInputFocus(m_xcb, static_cast<xcb_window_t>(window), XCB_INPUT_FOCUS_PARENT);
    }
    xcb_flush(m_xcb);
    return true;
}

void ScrcpySession::handleDeviceConnectivity(bool online)
{
    updateTransportButtons();
    updateAudioButton();
    if (!online) {
        if ((m_process && m_process->state() != QProcess::NotRunning)
            || m_unexpectedMirrorExit)
            m_resumeMirrorOnReconnect = true;
        if (m_resumeMirrorOnReconnect)
            setStatus(QStringLiteral("ADB disconnected; waiting to resume mirror."));
        return;
    }

    if (m_resumeMirrorOnReconnect && !m_stopping && m_process
        && m_process->state() == QProcess::NotRunning
        && m_audioProcess->state() == QProcess::NotRunning) {
        m_resumeMirrorOnReconnect = false;
        m_unexpectedMirrorExit = false;
        setStatus(QStringLiteral("ADB reconnected; restarting mirror..."));
        QTimer::singleShot(300, this, [this] {
            if (m_appPanel && m_appPanel->deviceOnline())
                startScrcpy();
        });
    } else if (m_unexpectedMirrorExit) {
        // An ordinary scrcpy failure while ADB stayed online must not loop forever.
        m_unexpectedMirrorExit = false;
    }
}

bool ScrcpySession::sendScrcpyShortcut(bool withShift, unsigned long keySym)
{
    if (!isAvailable() || !m_embeddedWindow || !isVisible() || m_stopping)
        return false;

    auto *focus = xcb_get_input_focus_reply(m_xcb, xcb_get_input_focus(m_xcb), nullptr);
    if (!focus) return false;
    const auto oldFocus = focus->focus;
    const auto oldRevertTo = focus->revert_to;
    std::free(focus);

    const KeyCode altCode = XKeysymToKeycode(m_display, XK_Alt_L);
    const KeyCode shiftCode = XKeysymToKeycode(m_display, XK_Shift_L);
    const KeyCode keyCode = XKeysymToKeycode(m_display, static_cast<KeySym>(keySym));
    if (!altCode || !keyCode || (withShift && !shiftCode))
        return false;

    if (!setInputFocus(m_xcb, m_embeddedWindow, XCB_INPUT_FOCUS_PARENT)) return false;

    bool ok = XTestFakeKeyEvent(m_display, altCode, True, CurrentTime);
    if (withShift)
        ok = XTestFakeKeyEvent(m_display, shiftCode, True, CurrentTime) && ok;
    ok = XTestFakeKeyEvent(m_display, keyCode, True, CurrentTime) && ok;
    ok = XTestFakeKeyEvent(m_display, keyCode, False, CurrentTime) && ok;
    if (withShift)
        ok = XTestFakeKeyEvent(m_display, shiftCode, False, CurrentTime) && ok;
    ok = XTestFakeKeyEvent(m_display, altCode, False, CurrentTime) && ok;
    XSync(m_display, False);

    // A checked restore also handles the old focus window disappearing.
    // Do not steal focus if something else changed it while sending keys.
    focus = xcb_get_input_focus_reply(m_xcb, xcb_get_input_focus(m_xcb), nullptr);
    if (focus && focus->focus == m_embeddedWindow && oldFocus != XCB_NONE
        && oldFocus != XCB_INPUT_FOCUS_POINTER_ROOT) {
        setInputFocus(m_xcb, oldFocus, oldRevertTo);
    }
    std::free(focus);
    return ok;
}

void ScrcpySession::toggleAudio()
{
    if (!m_embeddedWindow || m_process->state() != QProcess::Running || m_audioStopping || m_stopping)
        return;

    if (m_audioProcess->state() != QProcess::NotRunning) {
        stopAudio();
        if (m_audioProcess->state() == QProcess::NotRunning)
            setStatus(QStringLiteral("Local audio off; embedded video unchanged."));
        return;
    }

    m_audioProcess->setProperty("qaketermAudioMode", QStringLiteral("playback"));
    m_audioProcess->setProperty("qaketermAudioFallbackTried", false);
    m_audioProcess->setProgram(m_scrcpyPath);
    m_audioProcess->setArguments({
        QStringLiteral("--serial=%1").arg(m_serial),
        QStringLiteral("--no-window"),
        QStringLiteral("--audio-source=playback"),
        QStringLiteral("--audio-dup"),
        QStringLiteral("--audio-codec=aac"),
        QStringLiteral("--audio-buffer=200"),
        QStringLiteral("--require-audio")
    });
    setStatus(QStringLiteral("Starting playback audio forwarding; embedded video unchanged."));
    m_audioProcess->start();
    updateAudioButton();
}

void ScrcpySession::stopAudio()
{
    if (!m_audioProcess || m_audioStopping || m_audioProcess->state() == QProcess::NotRunning)
        return;

    m_audioStopping = true;
    updateAudioButton();
    m_audioProcess->terminate();
    if (!m_audioProcess->waitForFinished(1800) && m_audioProcess->state() != QProcess::NotRunning) {
        m_audioProcess->kill();
        m_audioProcess->waitForFinished(1800);
    }
    m_audioStopping = false;
    updateAudioButton();
    if (m_audioProcess->state() != QProcess::NotRunning)
        setStatus(QStringLiteral("Audio-only scrcpy did not stop."));
}

void ScrcpySession::updateTransportButtons()
{
    const bool running = m_process->state() != QProcess::NotRunning
        || m_audioProcess->state() != QProcess::NotRunning;
    const bool connected = !m_appPanel || m_appPanel->deviceOnline();
    m_startButton->setEnabled(!m_stopping && !running && isAvailable() && connected);
    m_stopButton->setEnabled(!m_stopping && running);
}

void ScrcpySession::updateAudioButton()
{
    if (!m_audioButton || !m_audioProcess)
        return;

    const auto state = m_audioProcess->state();
    if (m_audioStopping)
        m_audioButton->setText(QStringLiteral("Audio: Stopping..."));
    else if (state == QProcess::Starting)
        m_audioButton->setText(QStringLiteral("Audio: Starting..."));
    else if (state == QProcess::Running)
        m_audioButton->setText(QStringLiteral("Audio: On"));
    else
        m_audioButton->setText(QStringLiteral("Audio: Off"));

    const bool connected = !m_appPanel || m_appPanel->deviceOnline();
    m_audioButton->setEnabled(m_embeddedWindow && m_process
                              && m_process->state() == QProcess::Running && connected
                              && !m_audioStopping && !m_stopping && state != QProcess::Starting);
}

void ScrcpySession::setStatus(const QString &text)
{
    if (m_status)
        m_status->setText(text);
    qInfo().noquote() << text;
}
