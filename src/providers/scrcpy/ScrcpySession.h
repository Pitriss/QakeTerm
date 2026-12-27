#pragma once

#include <QWidget>
#include <QElapsedTimer>
#include <QProcess>
#include <QString>
#include <QTimer>


class QLabel;
class ScrcpyAppPanel;
class QPushButton;
class QWindow;
class QCloseEvent;

struct _XDisplay;
struct xcb_connection_t;

class ScrcpySession final : public QWidget
{
public:
    explicit ScrcpySession(QString scrcpyPath, QString adbPath, QString serial,
                           QString title, QWidget *parent = nullptr);
    ~ScrcpySession() override;
    bool isAvailable() const;
    void startSavedSession() { startScrcpy(); }

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void startScrcpy();
    bool stopScrcpy();
    void pollForWindow();
    void attachWindow(unsigned long windowId);
    void detachWindow();
    unsigned long findWindow(unsigned long parent, const QString &title, int depth = 0,
                             bool requireViewable = true) const;
    bool windowTitleMatches(unsigned long window, const QString &title) const;
    bool raiseExternalWindow(const QString &title);
    void handleDeviceConnectivity(bool online);
    void setStatus(const QString &text);
    bool sendScrcpyShortcut(bool withShift, unsigned long keySym);
    void toggleAudio();
    void stopAudio();
    void updateAudioButton();
    void updateTransportButtons();

    QString m_scrcpyPath;
    QString m_adbPath;
    QString m_serial;
    QString m_windowTitle;
    _XDisplay *m_display = nullptr;
    xcb_connection_t *m_xcb = nullptr;
    unsigned long m_root = 0;
    unsigned long m_netWmName = 0;
    unsigned long m_netActiveWindow = 0;
    QElapsedTimer m_startupTime;
    bool m_xtest = false;
    bool m_stopping = false;
    bool m_resumeMirrorOnReconnect = false;
    bool m_unexpectedMirrorExit = false;

    QProcess *m_process = nullptr;
    QProcess *m_audioProcess = nullptr;
    QTimer *m_embedTimer = nullptr;
    ScrcpyAppPanel *m_appPanel = nullptr;
    QWidget *m_videoHost = nullptr;
    QWidget *m_windowContainer = nullptr;
    QLabel *m_placeholder = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QPushButton *m_screenOffButton = nullptr;
    QPushButton *m_screenOnButton = nullptr;
    QPushButton *m_audioButton = nullptr;
    unsigned long m_embeddedWindow = 0;
    bool m_audioStopping = false;
};
