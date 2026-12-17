#include "ScrcpyHostWindow.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWindow>
#include <QWidget>
#include <QDebug>

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

namespace {
constexpr auto kWindowTitle = "QakeTerm-scrcpy-host-poc";
}

ScrcpyHostWindow::ScrcpyHostWindow(QString scrcpyPath, QString serial, QWidget *parent)
    : QMainWindow(parent),
      m_scrcpyPath(std::move(scrcpyPath)),
      m_serial(std::move(serial)),
      m_windowTitle(QString::fromLatin1(kWindowTitle))
{
    setWindowTitle(QStringLiteral("QakeTerm - scrcpy embedding PoC"));
    resize(900, 850);

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(6);

    auto *controls = new QHBoxLayout;
    m_startButton = new QPushButton(QStringLiteral("Start scrcpy"), central);
    m_stopButton = new QPushButton(QStringLiteral("Stop scrcpy"), central);
    m_stopButton->setEnabled(false);
    controls->addWidget(m_startButton);
    controls->addWidget(m_stopButton);
    m_screenOffButton = new QPushButton(QStringLiteral("Display off"), central);
    m_screenOnButton = new QPushButton(QStringLiteral("Display on"), central);
    m_audioButton = new QPushButton(QStringLiteral("Audio: Off"), central);
    m_screenOffButton->setEnabled(false);
    m_screenOnButton->setEnabled(false);
    m_audioButton->setEnabled(false);
    m_screenOffButton->setToolTip(QStringLiteral("Turn the Android display off while keeping mirroring active."));
    m_screenOnButton->setToolTip(QStringLiteral("Turn the Android display back on."));
    m_audioButton->setToolTip(QStringLiteral("Start or stop independent audio forwarding without restarting the video."));
    controls->addWidget(m_screenOffButton);
    controls->addWidget(m_screenOnButton);
    controls->addWidget(m_audioButton);
    controls->addStretch(1);
    rootLayout->addLayout(controls);

    m_videoHost = new QWidget(central);
    m_videoHost->setObjectName(QStringLiteral("scrcpyVideoHost"));
    m_videoHost->setAttribute(Qt::WA_NativeWindow);
    m_videoHost->setMinimumSize(320, 240);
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

    m_status = new QLabel(QStringLiteral("Stopped"), central);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rootLayout->addWidget(m_status);
    setCentralWidget(central);

    // A windowless audio-only session has its own lifecycle. Never restart
    // or reparent the video client when changing audio playback.
    m_audioProcess = new QProcess(this);
    m_audioProcess->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_audioProcess, &QProcess::readyRead, this, [this] {
        const QByteArray output = m_audioProcess->readAll();
        if (!output.isEmpty())
            qInfo().noquote() << "[audio]" << QString::fromLocal8Bit(output).trimmed();
    });
    connect(m_audioProcess, &QProcess::stateChanged, this, [this](QProcess::ProcessState) {
        updateAudioButton();
    });
    connect(m_audioProcess, &QProcess::started, this, [this] {
        if (!m_audioStopping)
            setStatus(QStringLiteral("Audio-only scrcpy started (PID %1).").arg(m_audioProcess->processId()));
    });
    connect(m_audioProcess, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
        updateAudioButton();
        if (!m_audioStopping)
            setStatus(QStringLiteral("Audio-only scrcpy exited (code %1, %2); video unaffected.")
                          .arg(exitCode)
                          .arg(exitStatus == QProcess::NormalExit
                                   ? QStringLiteral("normal") : QStringLiteral("crashed")));
    });
    connect(m_audioProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        updateAudioButton();
        if (!m_audioStopping)
            setStatus(QStringLiteral("Audio-only scrcpy error: %1").arg(m_audioProcess->errorString()));
    });

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this] {
        const QByteArray output = m_process->readAll();
        if (!output.isEmpty())
            qInfo().noquote() << QString::fromLocal8Bit(output).trimmed();
    });
    connect(m_process, &QProcess::started, this, [this] {
        m_startButton->setEnabled(false);
        m_stopButton->setEnabled(true);
        updateAudioButton();
        setStatus(QStringLiteral("scrcpy started; waiting for its X11 window..."));
        m_embedTimer->start();
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
        m_embedTimer->stop();
        detachWindow();
        stopAudio();
        m_startButton->setEnabled(true);
        m_stopButton->setEnabled(false);
        m_audioButton->setEnabled(false);
        setStatus(QStringLiteral("scrcpy exited (code %1, %2)")
                      .arg(exitCode)
                      .arg(exitStatus == QProcess::NormalExit
                               ? QStringLiteral("normal") : QStringLiteral("crashed")));
    });
    connect(m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        Q_UNUSED(error)
        setStatus(QStringLiteral("scrcpy process error: %1").arg(m_process->errorString()));
        m_startButton->setEnabled(true);
        m_stopButton->setEnabled(m_process->state() != QProcess::NotRunning);
        updateAudioButton();
    });

    m_embedTimer = new QTimer(this);
    // Let SDL finish initializing its window and renderer before reparenting.
    m_embedTimer->setInterval(2500);
    connect(m_embedTimer, &QTimer::timeout, this, &ScrcpyHostWindow::pollForWindow);

    m_display = XOpenDisplay(nullptr);
    if (!m_display) {
        m_startButton->setEnabled(false);
        setStatus(QStringLiteral("Cannot open X11 display. This PoC requires an X11 session."));
    }

    connect(m_startButton, &QPushButton::clicked, this, &ScrcpyHostWindow::startScrcpy);
    connect(m_stopButton, &QPushButton::clicked, this, &ScrcpyHostWindow::stopScrcpy);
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
    connect(m_audioButton, &QPushButton::clicked, this, &ScrcpyHostWindow::toggleAudio);
}

ScrcpyHostWindow::~ScrcpyHostWindow()
{
    stopScrcpy();
    if (m_display)
        XCloseDisplay(m_display);
}

void ScrcpyHostWindow::startScrcpy()
{
    if (!m_display || m_process->state() != QProcess::NotRunning)
        return;

    detachWindow();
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

void ScrcpyHostWindow::stopScrcpy()
{
    m_embedTimer->stop();
    stopAudio();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->terminate();
        if (!m_process->waitForFinished(1800)) {
            m_process->kill();
            m_process->waitForFinished(1800);
        }
    }
    detachWindow();
    if (m_startButton)
        m_startButton->setEnabled(true);
    if (m_stopButton)
        m_stopButton->setEnabled(false);
}

void ScrcpyHostWindow::pollForWindow()
{
    if (!m_display || m_embeddedWindow || m_process->state() == QProcess::NotRunning)
        return;

    XSync(m_display, False);
    const Window window = findWindow(DefaultRootWindow(m_display), m_windowTitle);
    if (window)
        attachWindow(window);
}

void ScrcpyHostWindow::attachWindow(unsigned long windowId)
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
    m_screenOffButton->setEnabled(true);
    m_screenOnButton->setEnabled(true);
    updateAudioButton();
    setStatus(QStringLiteral("Embedded X11 window 0x%1. Click the Android view to focus it.")
                  .arg(static_cast<qulonglong>(windowId), 0, 16));
    qInfo() << "Embedded scrcpy X11 window:" << Qt::hex << static_cast<qulonglong>(windowId);
}

void ScrcpyHostWindow::detachWindow()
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
        m_videoHost->layout()->addWidget(m_placeholder);
        m_placeholder->show();
    }
}

unsigned long ScrcpyHostWindow::findWindow(unsigned long parent, const QString &title, int depth) const
{
    if (!m_display || depth > 12)
        return 0;

    Window root = 0;
    Window parentReturn = 0;
    Window *children = nullptr;
    unsigned int childCount = 0;
    if (!XQueryTree(m_display, parent, &root, &parentReturn, &children, &childCount))
        return 0;

    Window found = 0;
    for (unsigned int i = 0; i < childCount && !found; ++i) {
        if (windowTitleMatches(children[i], title)) {
            found = children[i];
            break;
        }
        found = findWindow(children[i], title, depth + 1);
    }
    if (children)
        XFree(children);
    return found;
}

bool ScrcpyHostWindow::windowTitleMatches(unsigned long window, const QString &title) const
{
    char *legacyName = nullptr;
    if (XFetchName(m_display, window, &legacyName) && legacyName) {
        const QString candidate = QString::fromLocal8Bit(legacyName);
        XFree(legacyName);
        if (candidate == title)
            return true;
    }

    const Atom netWmName = XInternAtom(m_display, "_NET_WM_NAME", True);
    const Atom utf8String = XInternAtom(m_display, "UTF8_STRING", True);
    if (netWmName == None || utf8String == None)
        return false;

    Atom actualType = None;
    int actualFormat = 0;
    unsigned long itemCount = 0;
    unsigned long bytesAfter = 0;
    unsigned char *data = nullptr;
    const int result = XGetWindowProperty(m_display, window, netWmName, 0, 256, False,
                                          utf8String, &actualType, &actualFormat,
                                          &itemCount, &bytesAfter, &data);
    bool matches = false;
    if (result == Success && data && actualFormat == 8) {
        const QString candidate = QString::fromUtf8(
            reinterpret_cast<const char *>(data), static_cast<qsizetype>(itemCount));
        matches = candidate == title;
    }
    if (data)
        XFree(data);
    return matches;
}

bool ScrcpyHostWindow::sendScrcpyShortcut(bool withShift, unsigned long keySym)
{
    if (!m_display || !m_embeddedWindow)
        return false;

    int oldRevertTo = RevertToParent;
    Window oldFocus = None;
    XGetInputFocus(m_display, &oldFocus, &oldRevertTo);

    const KeyCode altCode = XKeysymToKeycode(m_display, XK_Alt_L);
    const KeyCode shiftCode = XKeysymToKeycode(m_display, XK_Shift_L);
    const KeyCode keyCode = XKeysymToKeycode(m_display, static_cast<KeySym>(keySym));
    if (!altCode || !keyCode || (withShift && !shiftCode))
        return false;

    XSetInputFocus(m_display, static_cast<Window>(m_embeddedWindow),
                   RevertToParent, CurrentTime);
    XSync(m_display, False);

    bool ok = XTestFakeKeyEvent(m_display, altCode, True, CurrentTime);
    if (withShift)
        ok = XTestFakeKeyEvent(m_display, shiftCode, True, CurrentTime) && ok;
    ok = XTestFakeKeyEvent(m_display, keyCode, True, CurrentTime) && ok;
    ok = XTestFakeKeyEvent(m_display, keyCode, False, CurrentTime) && ok;
    if (withShift)
        ok = XTestFakeKeyEvent(m_display, shiftCode, False, CurrentTime) && ok;
    ok = XTestFakeKeyEvent(m_display, altCode, False, CurrentTime) && ok;
    XSync(m_display, False);

    if (oldFocus != None && oldFocus != PointerRoot)
        XSetInputFocus(m_display, oldFocus, oldRevertTo, CurrentTime);
    XSync(m_display, False);
    return ok;
}

void ScrcpyHostWindow::toggleAudio()
{
    if (!m_embeddedWindow || m_process->state() != QProcess::Running || m_audioStopping)
        return;

    if (m_audioProcess->state() != QProcess::NotRunning) {
        stopAudio();
        if (m_audioProcess->state() == QProcess::NotRunning)
            setStatus(QStringLiteral("Local audio off; embedded video unchanged."));
        return;
    }

    m_audioProcess->setProgram(m_scrcpyPath);
    m_audioProcess->setArguments({
        QStringLiteral("--serial=%1").arg(m_serial),
        QStringLiteral("--no-window"),
        QStringLiteral("--no-video"),
        QStringLiteral("--no-control"),
        QStringLiteral("--require-audio")
    });
    setStatus(QStringLiteral("Starting audio-only scrcpy; embedded video unchanged."));
    m_audioProcess->start();
    updateAudioButton();
}

void ScrcpyHostWindow::stopAudio()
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

void ScrcpyHostWindow::updateAudioButton()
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

    m_audioButton->setEnabled(m_embeddedWindow && m_process
                              && m_process->state() == QProcess::Running
                              && !m_audioStopping && state != QProcess::Starting);
}

void ScrcpyHostWindow::setStatus(const QString &text)
{
    if (m_status)
        m_status->setText(text);
    qInfo().noquote() << text;
}
