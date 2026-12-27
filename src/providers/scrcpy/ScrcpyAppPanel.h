#pragma once

#include "ScrcpyApps.h"

#include <QElapsedTimer>
#include <QList>
#include <QProcess>
#include <QProcessEnvironment>
#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;
class QVBoxLayout;

class ScrcpyAppPanel final : public QWidget
{
public:
    explicit ScrcpyAppPanel(QString scrcpyPath, QString adbPath, QString serial,
                            QWidget *parent = nullptr);
    ~ScrcpyAppPanel() override;

    bool deviceOnline() const { return deviceOnline_; }
    void shutdown();
    void setConnectivityChangedCallback(std::function<void(bool)> callback);
    void setRaiseWindowCallback(std::function<bool(const QString &)> callback);

private:
    struct AppWindow;

    void refreshApps();
    void finishRefreshApps(int exitCode, QProcess::ExitStatus exitStatus);
    void summonSelected();
    const ScrcpyApp *selectedApp() const;
    void startAppWindow(AppWindow *window);
    void scheduleAppRestart(AppWindow *window, int delayMs);
    void updateAppWindow(AppWindow *window);
    void removeAppWindow(AppWindow *window);
    void stopProcess(QProcess *process, int timeoutMs = 1200);

    void probeDevice();
    void finishProbe(int exitCode, QProcess::ExitStatus exitStatus);
    void attemptReconnect();
    void setDeviceOnline(bool online, const QString &state = {});
    void updateConnectionUi();

    QProcessEnvironment scrcpyEnvironment() const;

    QString scrcpyPath_;
    QString adbPath_;
    QString serial_;
    bool wireless_ = false;
    bool deviceOnline_ = false;
    bool shuttingDown_ = false;
    QString deviceState_;
    QElapsedTimer reconnectThrottle_;
    QElapsedTimer appLaunchThrottle_;

    QComboBox *apps_ = nullptr;
    QPushButton *refreshAppsButton_ = nullptr;
    QPushButton *summonButton_ = nullptr;
    QLabel *appsStatus_ = nullptr;
    QLabel *connectionStatus_ = nullptr;
    QPushButton *reconnectButton_ = nullptr;
    QWidget *windowsWidget_ = nullptr;
    QVBoxLayout *windowsLayout_ = nullptr;

    QProcess *probeProcess_ = nullptr;
    QProcess *reconnectProcess_ = nullptr;
    QProcess *catalogProcess_ = nullptr;
    QTimer *probeTimer_ = nullptr;
    QTimer *probeTimeout_ = nullptr;
    QTimer *reconnectTimeout_ = nullptr;
    QTimer *catalogTimeout_ = nullptr;

    QList<ScrcpyApp> appCatalog_;
    QList<AppWindow *> appWindows_;
    std::function<void(bool)> connectivityChangedCallback_;
    std::function<bool(const QString &)> raiseWindowCallback_;
};
