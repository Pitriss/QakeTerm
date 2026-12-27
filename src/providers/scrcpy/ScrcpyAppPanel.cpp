#include "ScrcpyAppPanel.h"

#include "ScrcpyConnection.h"
#include "ScrcpyDevices.h"

#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QDebug>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

struct ScrcpyAppPanel::AppWindow
{
    QString name;
    QString packageName;
    QString windowTitle;
    QProcess *process = nullptr;
    QWidget *row = nullptr;
    QLabel *label = nullptr;
    QPushButton *action = nullptr;
    QPushButton *close = nullptr;
    bool desired = true;
    bool resumeAfterReconnect = false;
    bool restartScheduled = false;
    QString lastOutput;
};

ScrcpyAppPanel::ScrcpyAppPanel(QString scrcpyPath, QString adbPath, QString serial,
                               QWidget *parent)
    : QWidget(parent)
    , scrcpyPath_(std::move(scrcpyPath))
    , adbPath_(std::move(adbPath))
    , serial_(std::move(serial))
    , wireless_(isScrcpyWirelessSerial(serial_))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Apps"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    auto *connectionRow = new QHBoxLayout;
    connectionStatus_ = new QLabel(this);
    connectionStatus_->setWordWrap(true);
    reconnectButton_ = new QPushButton(tr("Reconnect"), this);
    reconnectButton_->setToolTip(tr("Retry the selected ADB device now."));
    connectionRow->addWidget(connectionStatus_, 1);
    connectionRow->addWidget(reconnectButton_);
    layout->addLayout(connectionRow);

    apps_ = new QComboBox(this);
    apps_->setEditable(true);
    apps_->setInsertPolicy(QComboBox::NoInsert);
    apps_->setMaxVisibleItems(18);
    apps_->lineEdit()->setPlaceholderText(tr("Search installed apps"));
    apps_->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    apps_->completer()->setFilterMode(Qt::MatchContains);
    layout->addWidget(apps_);

    auto *actions = new QHBoxLayout;
    refreshAppsButton_ = new QPushButton(tr("Refresh apps"), this);
    summonButton_ = new QPushButton(tr("Summon"), this);
    summonButton_->setEnabled(false);
    actions->addWidget(refreshAppsButton_);
    actions->addWidget(summonButton_);
    layout->addLayout(actions);

    appsStatus_ = new QLabel(tr("Waiting for ADB device..."), this);
    appsStatus_->setWordWrap(true);
    appsStatus_->setTextFormat(Qt::PlainText);
    layout->addWidget(appsStatus_);

    auto *opened = new QLabel(tr("Opened app windows"), this);
    layout->addWidget(opened);
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMaximumHeight(150);
    windowsWidget_ = new QWidget(scroll);
    windowsLayout_ = new QVBoxLayout(windowsWidget_);
    windowsLayout_->setContentsMargins(0, 0, 0, 0);
    windowsLayout_->setSpacing(3);
    scroll->setWidget(windowsWidget_);
    layout->addWidget(scroll);

    probeProcess_ = new QProcess(this);
    probeProcess_->setProcessChannelMode(QProcess::SeparateChannels);
    reconnectProcess_ = new QProcess(this);
    reconnectProcess_->setProcessChannelMode(QProcess::MergedChannels);
    catalogProcess_ = new QProcess(this);
    catalogProcess_->setProcessChannelMode(QProcess::MergedChannels);
    catalogProcess_->setProcessEnvironment(scrcpyEnvironment());
    catalogProcess_->setWorkingDirectory(QFileInfo(scrcpyPath_).absoluteDir().absolutePath());

    probeTimer_ = new QTimer(this);
    probeTimer_->setInterval(2500);
    probeTimeout_ = new QTimer(this);
    probeTimeout_->setSingleShot(true);
    reconnectTimeout_ = new QTimer(this);
    reconnectTimeout_->setSingleShot(true);
    catalogTimeout_ = new QTimer(this);
    catalogTimeout_->setSingleShot(true);

    connect(probeTimer_, &QTimer::timeout, this, &ScrcpyAppPanel::probeDevice);
    connect(probeTimeout_, &QTimer::timeout, this, [this] {
        if (probeProcess_->state() != QProcess::NotRunning)
            probeProcess_->kill();
    });
    connect(reconnectTimeout_, &QTimer::timeout, this, [this] {
        if (reconnectProcess_->state() != QProcess::NotRunning)
            reconnectProcess_->kill();
    });
    connect(catalogTimeout_, &QTimer::timeout, this, [this] {
        if (catalogProcess_->state() != QProcess::NotRunning) {
            appsStatus_->setText(tr("App discovery timed out."));
            catalogProcess_->kill();
        }
    });

    connect(probeProcess_, &QProcess::finished, this, &ScrcpyAppPanel::finishProbe);
    connect(probeProcess_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            probeTimeout_->stop();
            setDeviceOnline(false, tr("cannot start adb"));
        }
    });
    connect(reconnectProcess_, &QProcess::finished, this,
            [this](int, QProcess::ExitStatus) {
        reconnectTimeout_->stop();
        const QByteArray output = reconnectProcess_->readAll();
        if (!output.isEmpty())
            qInfo().noquote() << "[adb-reconnect]" << QString::fromLocal8Bit(output).trimmed();
        QTimer::singleShot(200, this, &ScrcpyAppPanel::probeDevice);
    });
    connect(reconnectProcess_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            reconnectTimeout_->stop();
            connectionStatus_->setText(tr("ADB reconnect could not start."));
        }
    });
    connect(catalogProcess_, &QProcess::finished, this, &ScrcpyAppPanel::finishRefreshApps);
    connect(catalogProcess_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            catalogTimeout_->stop();
            refreshAppsButton_->setEnabled(deviceOnline_);
            appsStatus_->setText(tr("Could not start scrcpy app discovery."));
        }
    });
    connect(refreshAppsButton_, &QPushButton::clicked, this, &ScrcpyAppPanel::refreshApps);
    connect(summonButton_, &QPushButton::clicked, this, &ScrcpyAppPanel::summonSelected);
    connect(reconnectButton_, &QPushButton::clicked, this, &ScrcpyAppPanel::attemptReconnect);
    connect(apps_, &QComboBox::currentIndexChanged, this, [this] {
        summonButton_->setEnabled(deviceOnline_ && selectedApp());
    });
    connect(apps_->lineEdit(), &QLineEdit::textChanged, this, [this] {
        summonButton_->setEnabled(deviceOnline_ && selectedApp());
    });
    connect(apps_->lineEdit(), &QLineEdit::returnPressed, this, [this] {
        if (summonButton_->isEnabled())
            summonSelected();
    });

    updateConnectionUi();
    probeTimer_->start();
    QTimer::singleShot(0, this, &ScrcpyAppPanel::probeDevice);
}

ScrcpyAppPanel::~ScrcpyAppPanel()
{
    shutdown();
    for (AppWindow *window : std::as_const(appWindows_))
        delete window;
}

void ScrcpyAppPanel::setConnectivityChangedCallback(std::function<void(bool)> callback)
{
    connectivityChangedCallback_ = std::move(callback);
}

void ScrcpyAppPanel::setRaiseWindowCallback(std::function<bool(const QString &)> callback)
{
    raiseWindowCallback_ = std::move(callback);
}

QProcessEnvironment ScrcpyAppPanel::scrcpyEnvironment() const
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("ADB"), adbPath_);
    const QDir runtime = QFileInfo(scrcpyPath_).absoluteDir();
    const QString server = runtime.filePath(QStringLiteral("scrcpy-server"));
    if (!environment.contains(QStringLiteral("SCRCPY_SERVER_PATH")) && QFileInfo(server).isFile())
        environment.insert(QStringLiteral("SCRCPY_SERVER_PATH"), server);
    return environment;
}

void ScrcpyAppPanel::probeDevice()
{
    if (shuttingDown_ || probeProcess_->state() != QProcess::NotRunning)
        return;
    probeProcess_->setProgram(adbPath_);
    probeProcess_->setArguments({QStringLiteral("devices"), QStringLiteral("-l")});
    probeTimeout_->start(5000);
    probeProcess_->start();
}

void ScrcpyAppPanel::finishProbe(int exitCode, QProcess::ExitStatus exitStatus)
{
    probeTimeout_->stop();
    if (shuttingDown_)
        return;

    bool online = false;
    QString state;
    if (exitStatus == QProcess::NormalExit && exitCode == 0) {
        const auto devices = parseScrcpyDevices(probeProcess_->readAllStandardOutput());
        for (const auto &device : devices) {
            if (device.serial == serial_) {
                state = device.state;
                online = device.state == QStringLiteral("device");
                break;
            }
        }
    } else {
        state = tr("adb error");
    }
    probeProcess_->readAllStandardError();
    setDeviceOnline(online, state);

    if (!online && wireless_
        && (!reconnectThrottle_.isValid() || reconnectThrottle_.elapsed() >= 5000)) {
        attemptReconnect();
    }
}

void ScrcpyAppPanel::attemptReconnect()
{
    if (shuttingDown_)
        return;
    if (!wireless_) {
        appsStatus_->setText(tr("Scanning for the USB device..."));
        probeDevice();
        return;
    }
    if (reconnectProcess_->state() != QProcess::NotRunning)
        return;

    reconnectThrottle_.restart();
    connectionStatus_->setText(tr("ADB: reconnecting %1...").arg(serial_));
    reconnectProcess_->setProgram(adbPath_);
    reconnectProcess_->setArguments({QStringLiteral("connect"), serial_});
    reconnectTimeout_->start(8000);
    reconnectProcess_->start();
}

void ScrcpyAppPanel::setDeviceOnline(bool online, const QString &state)
{
    const bool changed = deviceOnline_ != online;
    deviceOnline_ = online;
    deviceState_ = state;
    updateConnectionUi();

    refreshAppsButton_->setEnabled(online && catalogProcess_->state() == QProcess::NotRunning);
    summonButton_->setEnabled(online && selectedApp());
    if (changed && connectivityChangedCallback_)
        connectivityChangedCallback_(online);

    if (!changed)
        return;
    if (!online) {
        for (AppWindow *window : appWindows_) {
            if (window->desired)
                window->resumeAfterReconnect = true;
        }
        return;
    }

    int resumeDelay = 1200;
    for (AppWindow *window : appWindows_) {
        if (window->desired && window->resumeAfterReconnect
            && window->process->state() == QProcess::NotRunning) {
            scheduleAppRestart(window, resumeDelay);
            resumeDelay += 350;
        }
    }
    if (appCatalog_.isEmpty())
        QTimer::singleShot(1500, this, &ScrcpyAppPanel::refreshApps);
}

void ScrcpyAppPanel::updateConnectionUi()
{
    connectionStatus_->setToolTip(QString());
    if (deviceOnline_) {
        connectionStatus_->setText(wireless_ ? tr("ADB: connected (wireless)")
                                             : tr("ADB: connected (USB)"));
        reconnectButton_->setText(tr("Reconnect"));
        return;
    }

    if (wireless_) {
        connectionStatus_->setText(tr("ADB: disconnected; automatic wireless reconnect active"));
        reconnectButton_->setText(tr("Reconnect now"));
    } else {
        connectionStatus_->setText(tr("ADB: waiting for USB device %1").arg(serial_));
        reconnectButton_->setText(tr("Scan now"));
    }
    if (!deviceState_.isEmpty() && deviceState_ != QStringLiteral("device"))
        connectionStatus_->setToolTip(tr("Last ADB state: %1").arg(deviceState_));
}

void ScrcpyAppPanel::refreshApps()
{
    if (shuttingDown_ || !deviceOnline_ || catalogProcess_->state() != QProcess::NotRunning)
        return;

    refreshAppsButton_->setEnabled(false);
    summonButton_->setEnabled(false);
    appsStatus_->setText(tr("Loading installed Android apps..."));
    catalogProcess_->setProgram(scrcpyPath_);
    catalogProcess_->setArguments({QStringLiteral("--serial=%1").arg(serial_),
                                   QStringLiteral("--list-apps")});
    catalogTimeout_->start(30000);
    catalogProcess_->start();
}

void ScrcpyAppPanel::finishRefreshApps(int exitCode, QProcess::ExitStatus exitStatus)
{
    catalogTimeout_->stop();
    if (shuttingDown_)
        return;

    const QByteArray output = catalogProcess_->readAll();
    refreshAppsButton_->setEnabled(deviceOnline_);
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        if (!output.isEmpty())
            qInfo().noquote() << "[scrcpy-app-list]" << QString::fromLocal8Bit(output).trimmed();
        appsStatus_->setText(deviceOnline_
            ? tr("Could not read the Android app list. Check the QakeTerm log.")
            : tr("App discovery stopped because ADB disconnected."));
        return;
    }

    appCatalog_ = parseScrcpyApps(output);
    if (appCatalog_.isEmpty() && !output.trimmed().isEmpty())
        qInfo().noquote() << "[scrcpy-app-list] unparsed output:"
                          << QString::fromLocal8Bit(output).trimmed();
    std::sort(appCatalog_.begin(), appCatalog_.end(), [](const ScrcpyApp &left, const ScrcpyApp &right) {
        const int byName = QString::localeAwareCompare(left.name, right.name);
        return byName == 0 ? left.packageName < right.packageName : byName < 0;
    });

    apps_->clear();
    for (const auto &app : appCatalog_) {
        const int index = apps_->count();
        apps_->addItem(app.name, app.packageName);
        apps_->setItemData(index, app.packageName, Qt::ToolTipRole);
        apps_->setItemData(index, app.system, Qt::UserRole + 1);
    }
    appsStatus_->setText(appCatalog_.isEmpty()
        ? tr("No launchable apps were reported by scrcpy.")
        : tr("%1 apps available. Type to search, then Summon.").arg(appCatalog_.size()));
    summonButton_->setEnabled(deviceOnline_ && selectedApp());
}

const ScrcpyApp *ScrcpyAppPanel::selectedApp() const
{
    const QString text = apps_->currentText().trimmed();
    const int index = apps_->currentIndex();
    if (index >= 0 && apps_->itemText(index) == text) {
        const QString packageName = apps_->itemData(index).toString();
        for (const auto &app : appCatalog_) {
            if (app.packageName == packageName)
                return &app;
        }
    }
    for (const auto &app : appCatalog_) {
        if (app.packageName == text || app.name.compare(text, Qt::CaseInsensitive) == 0)
            return &app;
    }
    return nullptr;
}

void ScrcpyAppPanel::summonSelected()
{
    const ScrcpyApp *app = selectedApp();
    if (!deviceOnline_ || !app)
        return;

    for (AppWindow *window : appWindows_) {
        if (window->packageName != app->packageName || !window->desired)
            continue;
        if (window->process->state() == QProcess::NotRunning)
            startAppWindow(window);
        else if (raiseWindowCallback_)
            raiseWindowCallback_(window->windowTitle);
        return;
    }

    auto *window = new AppWindow;
    window->name = app->name;
    window->packageName = app->packageName;
    window->process = new QProcess(this);
    window->process->setProcessChannelMode(QProcess::MergedChannels);
    window->process->setProcessEnvironment(scrcpyEnvironment());
    window->process->setWorkingDirectory(QFileInfo(scrcpyPath_).absoluteDir().absolutePath());

    window->row = new QWidget(windowsWidget_);
    auto *rowLayout = new QHBoxLayout(window->row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(3);
    window->label = new QLabel(window->name, window->row);
    window->label->setToolTip(window->packageName);
    window->label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    window->action = new QPushButton(tr("Raise"), window->row);
    window->close = new QPushButton(QStringLiteral("x"), window->row);
    window->close->setToolTip(tr("Close this Android app window"));
    window->close->setMaximumWidth(28);
    rowLayout->addWidget(window->label, 1);
    rowLayout->addWidget(window->action);
    rowLayout->addWidget(window->close);
    windowsLayout_->addWidget(window->row);
    appWindows_.append(window);

    connect(window->process, &QProcess::readyRead, this, [window] {
        const QByteArray output = window->process->readAll();
        if (!output.isEmpty()) {
            const QString text = QString::fromLocal8Bit(output).trimmed();
            if (!text.isEmpty()) {
                const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                if (!lines.isEmpty())
                    window->lastOutput = lines.constLast().trimmed();
            }
            qInfo().noquote() << QStringLiteral("[scrcpy-app %1]").arg(window->packageName) << text;
        }
    });
    connect(window->process, &QProcess::stateChanged, this,
            [this, window](QProcess::ProcessState) { updateAppWindow(window); });
    connect(window->process, &QProcess::finished, this,
            [this, window](int exitCode, QProcess::ExitStatus exitStatus) {
        updateAppWindow(window);
        if (window->desired && !deviceOnline_) {
            window->resumeAfterReconnect = true;
            window->label->setText(tr("%1 (waiting for reconnect)").arg(window->name));
        } else if (window->desired && window->resumeAfterReconnect && deviceOnline_) {
            scheduleAppRestart(window, 1200);
        } else if (window->desired && (exitCode != 0 || exitStatus != QProcess::NormalExit)) {
            const QString detail = window->lastOutput.isEmpty()
                ? tr("scrcpy exited with code %1").arg(exitCode)
                : window->lastOutput;
            appsStatus_->setText(tr("%1 window failed: %2").arg(window->name, detail));
        }
    });
    connect(window->action, &QPushButton::clicked, this, [this, window] {
        if (window->process->state() == QProcess::NotRunning) {
            startAppWindow(window);
        } else if (raiseWindowCallback_ && !raiseWindowCallback_(window->windowTitle)) {
            appsStatus_->setText(tr("The app window is still starting or could not be raised."));
        }
    });
    connect(window->close, &QPushButton::clicked, this,
            [this, window] { removeAppWindow(window); });

    startAppWindow(window);
}

void ScrcpyAppPanel::startAppWindow(AppWindow *window)
{
    if (!window || !window->desired || !deviceOnline_
        || window->process->state() != QProcess::NotRunning)
        return;

    // Creating two Android virtual displays at exactly the same time is needlessly
    // racy on some vendor builds. Keep launches close to interactive, but serialize
    // display creation by a short interval.
    constexpr int minLaunchSpacingMs = 1200;
    if (appLaunchThrottle_.isValid() && appLaunchThrottle_.elapsed() < minLaunchSpacingMs) {
        scheduleAppRestart(window, minLaunchSpacingMs - int(appLaunchThrottle_.elapsed()));
        return;
    }

    window->restartScheduled = false;
    window->resumeAfterReconnect = false;
    window->lastOutput.clear();
    window->label->setText(tr("%1 (starting)").arg(window->name));
    const QString launchId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString shortId = launchId.left(12);
    window->windowTitle = QStringLiteral("%1 [%2] - %3 - %4")
        .arg(window->name, window->packageName, serial_, shortId.left(8));
    window->process->setProgram(scrcpyPath_);
    window->process->setArguments({
        QStringLiteral("--serial=%1").arg(serial_),
        QStringLiteral("--new-display"),
        QStringLiteral("--vd-name=qaketerm-%1").arg(shortId),
        QStringLiteral("--no-vd-system-decorations"),
        QStringLiteral("--window-height=900"),
        QStringLiteral("--keep-active"),
        QStringLiteral("--start-app=%1").arg(window->packageName),
        QStringLiteral("--window-title=%1").arg(window->windowTitle),
        QStringLiteral("--keyboard=uhid"),
        QStringLiteral("--shortcut-mod=lalt"),
        QStringLiteral("--no-audio")
    });
    appLaunchThrottle_.restart();
    window->process->start();
    updateAppWindow(window);
}

void ScrcpyAppPanel::scheduleAppRestart(AppWindow *window, int delayMs)
{
    if (!window || !window->desired || window->restartScheduled || shuttingDown_)
        return;
    window->restartScheduled = true;
    window->label->setText(tr("%1 (waiting to launch)").arg(window->name));
    const QString packageName = window->packageName;
    QTimer::singleShot(delayMs, this, [this, packageName] {
        AppWindow *target = nullptr;
        for (AppWindow *candidate : appWindows_) {
            if (candidate->packageName == packageName && candidate->desired) {
                target = candidate;
                break;
            }
        }
        if (!target)
            return;
        target->restartScheduled = false;
        if (!shuttingDown_ && deviceOnline_
            && target->process->state() == QProcess::NotRunning)
            startAppWindow(target);
    });
}

void ScrcpyAppPanel::updateAppWindow(AppWindow *window)
{
    if (!window)
        return;
    const auto state = window->process->state();
    if (state == QProcess::Running) {
        window->label->setText(window->name);
        window->action->setText(tr("Raise"));
        window->action->setEnabled(true);
    } else if (state == QProcess::Starting) {
        window->label->setText(tr("%1 (starting)").arg(window->name));
        window->action->setText(tr("Raise"));
        window->action->setEnabled(false);
    } else {
        window->label->setText(deviceOnline_ ? tr("%1 (exited)").arg(window->name)
                                             : tr("%1 (waiting for reconnect)").arg(window->name));
        window->action->setText(tr("Restart"));
        window->action->setEnabled(deviceOnline_ && window->desired);
    }
}

void ScrcpyAppPanel::removeAppWindow(AppWindow *window)
{
    if (!window)
        return;
    window->desired = false;
    disconnect(window->process, nullptr, this, nullptr);
    stopProcess(window->process);
    appWindows_.removeOne(window);
    delete window->row;
    window->process->deleteLater();
    delete window;
}

void ScrcpyAppPanel::stopProcess(QProcess *process, int timeoutMs)
{
    if (!process || process->state() == QProcess::NotRunning)
        return;
    process->terminate();
    if (!process->waitForFinished(timeoutMs) && process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(timeoutMs);
    }
}

void ScrcpyAppPanel::shutdown()
{
    if (shuttingDown_)
        return;
    shuttingDown_ = true;
    probeTimer_->stop();
    probeTimeout_->stop();
    reconnectTimeout_->stop();
    catalogTimeout_->stop();
    for (QProcess *process : {probeProcess_, reconnectProcess_, catalogProcess_})
        stopProcess(process, 800);
    for (AppWindow *window : appWindows_) {
        window->desired = false;
        disconnect(window->process, nullptr, this, nullptr);
        stopProcess(window->process);
    }
}
