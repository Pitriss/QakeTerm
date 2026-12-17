#pragma once

#include <QMainWindow>
#include <QProcess>
#include <QString>
#include <QTimer>


class QLabel;
class QPushButton;
class QWidget;
class QWindow;

struct _XDisplay;

class ScrcpyHostWindow final : public QMainWindow
{
public:
    explicit ScrcpyHostWindow(QString scrcpyPath, QString serial,
                              QWidget *parent = nullptr);
    ~ScrcpyHostWindow() override;

private:
    void startScrcpy();
    void stopScrcpy();
    void pollForWindow();
    void attachWindow(unsigned long windowId);
    void detachWindow();
    unsigned long findWindow(unsigned long parent, const QString &title, int depth = 0) const;
    bool windowTitleMatches(unsigned long window, const QString &title) const;
    void setStatus(const QString &text);
    bool sendScrcpyShortcut(bool withShift, unsigned long keySym);
    void toggleAudio();
    void stopAudio();
    void updateAudioButton();

    QString m_scrcpyPath;
    QString m_serial;
    QString m_windowTitle;
    _XDisplay *m_display = nullptr;

    QProcess *m_process = nullptr;
    QProcess *m_audioProcess = nullptr;
    QTimer *m_embedTimer = nullptr;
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
