#pragma once

#include <QString>
#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace ScrcpyRuntime {
QString executablePath(const QString &input);
QString selectedExecutable();
QString systemAdb();
QString architectureId();
bool officialBuildAvailable();
}

class ScrcpyRuntimeSelector final : public QWidget
{
public:
    explicit ScrcpyRuntimeSelector(QWidget *parent = nullptr);

    QString executable() const;
    QString profileExecutable() const;
    QString sourceId() const;
    bool ready() const;
    void saveSettings() const;
    void setChangedCallback(std::function<void()> callback);

private:
    void refresh();
    void notifyChanged();
    void browseCustom();
    void downloadSelected();
    void removeSelected();
    void openReleasePage();

    QComboBox *source_ = nullptr;
    QLineEdit *customPath_ = nullptr;
    QPushButton *browse_ = nullptr;
    QPushButton *download_ = nullptr;
    QPushButton *remove_ = nullptr;
    QPushButton *releasePage_ = nullptr;
    QLabel *status_ = nullptr;
    std::function<void()> changedCallback_;
};
