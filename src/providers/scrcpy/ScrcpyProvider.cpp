#include "../../session/SessionProvider.h"
#include "../../session/SessionProfileProvider.h"
#include "../../session/SessionQuickSave.h"
#include "ScrcpyDevices.h"
#include "ScrcpyRuntime.h"
#include "ScrcpySession.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>

namespace {
class DeviceDialog final : public QDialog
{
public:
    DeviceDialog(const QSet<QString> &inUse, const SessionQuickSaveContext &quickSave, QWidget *parent)
        : QDialog(parent), inUse_(inUse)
    {
        setWindowTitle(tr("Android (scrcpy)"));
        resize(620, 230);
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        QSettings settings;
        lastSerial_ = settings.value(QStringLiteral("providers/scrcpy/serial")).toString();
        runtime_ = new ScrcpyRuntimeSelector(this);
        form->addRow(tr("scrcpy runtime:"), runtime_);
        devices_ = new QComboBox(this);
        auto *deviceRow = new QHBoxLayout;
        refresh_ = new QPushButton(tr("Refresh devices"), this);
        deviceRow->addWidget(devices_, 1);
        deviceRow->addWidget(refresh_);
        form->addRow(tr("ADB device:"), deviceRow);
        layout->addLayout(form);
        quickSave_ = new SessionQuickSaveControls(quickSave, this);
        layout->addWidget(quickSave_);
        status_ = new QLabel(this);
        status_->setWordWrap(true);
        status_->setTextFormat(Qt::PlainText);
        layout->addWidget(status_);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        ok_ = buttons->button(QDialogButtonBox::Ok);
        ok_->setText(tr("Open session"));
        ok_->setEnabled(false);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        runtime_->setChangedCallback([this] {
            devices_->clear();
            resolvedScrcpy_.clear();
            resolvedAdb_.clear();
            ok_->setEnabled(false);
            status_->setText(tr("Refresh devices after changing the scrcpy runtime."));
        });
        connect(devices_, &QComboBox::currentIndexChanged, this, [this] { updateOk(); });
        connect(refresh_, &QPushButton::clicked, this, [this] { refreshDevices(); });
        process_ = new QProcess(this);
        process_->setProcessChannelMode(QProcess::SeparateChannels);
        timeout_ = new QTimer(this);
        timeout_->setSingleShot(true);
        connect(timeout_, &QTimer::timeout, this, [this] {
            timedOut_ = true;
            process_->kill();
        });
        connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                finishRefresh(tr("Cannot start ADB: %1").arg(process_->errorString()));
            }
        });
        connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
            const QByteArray output = process_->readAllStandardOutput();
            const QString errors = QString::fromLocal8Bit(process_->readAllStandardError()).trimmed();
            if (timedOut_) {
                finishRefresh(tr("ADB device discovery timed out."));
                return;
            }
            if (code != 0 || exit != QProcess::NormalExit) {
                finishRefresh(tr("ADB device discovery failed: %1").arg(errors));
                return;
            }
            const auto found = parseScrcpyDevices(output);
            int selected = -1;
            int unavailable = 0;
            for (const auto &device : found) {
                if (device.state != QStringLiteral("device") || inUse_.contains(device.serial)) {
                    ++unavailable;
                    continue;
                }
                const QString label = device.model.isEmpty() ? device.serial
                    : QStringLiteral("%1 (%2)").arg(device.model, device.serial);
                devices_->addItem(label, device.serial);
                if (device.serial == lastSerial_) {
                    selected = devices_->count() - 1;
                }
            }
            if (selected >= 0) {
                devices_->setCurrentIndex(selected);
            }
            finishRefresh(devices_->count() ? tr("Select a connected Android device. Unavailable or in-use: %1.").arg(unavailable)
                : tr("No available authorized device. Check USB debugging, authorization or other open sessions (%1 unavailable).").arg(unavailable));
        });
        QTimer::singleShot(0, this, [this] { refreshDevices(); });
    }

    ~DeviceDialog() override
    {
        if (process_->state() != QProcess::NotRunning) {
            disconnect(process_, nullptr, this, nullptr);
            process_->kill();
            process_->waitForFinished(1000);
        }
    }

    QString scrcpy() const { return resolvedScrcpy_; }
    QString adb() const { return resolvedAdb_; }
    QString serial() const { return devices_->currentData().toString(); }
    QString modelTitle() const { return devices_->currentText(); }
    QString profileExecutable() const { return runtime_->profileExecutable(); }
    void saveRuntimeSettings() const { runtime_->saveSettings(); }
    bool saveRequested() const { return quickSave_->requested(); }
    QString saveGroup() const { return quickSave_->group(); }

private:
    void updateOk()
    {
        ok_->setEnabled(process_ && process_->state() == QProcess::NotRunning
                        && devices_->currentIndex() >= 0 && !serial().isEmpty()
                        && !resolvedScrcpy_.isEmpty() && !resolvedAdb_.isEmpty());
    }

    void refreshDevices()
    {
        if (process_->state() != QProcess::NotRunning) {
            return;
        }
        devices_->clear();
        ok_->setEnabled(false);
        resolvedScrcpy_ = runtime_->executable();
        resolvedAdb_.clear();
        if (resolvedScrcpy_.isEmpty()) {
            status_->setText(tr("Choose or download a scrcpy runtime first."));
            return;
        }
        resolvedAdb_ = ScrcpyRuntime::systemAdb();
        if (resolvedAdb_.isEmpty()) {
            status_->setText(tr("System ADB was not found. Install the adb package or set ADB."));
            return;
        }
        timedOut_ = false;
        runtime_->setEnabled(false);
        refresh_->setEnabled(false);
        status_->setText(tr("Discovering ADB devices..."));
        process_->setProgram(resolvedAdb_);
        process_->setArguments({QStringLiteral("devices"), QStringLiteral("-l")});
        timeout_->start(8000);
        process_->start();
    }

    void finishRefresh(const QString &message)
    {
        timeout_->stop();
        runtime_->setEnabled(true);
        refresh_->setEnabled(true);
        status_->setText(message);
        updateOk();
    }

    QSet<QString> inUse_;
    ScrcpyRuntimeSelector *runtime_ = nullptr;
    QComboBox *devices_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *refresh_ = nullptr;
    QPushButton *ok_ = nullptr;
    QProcess *process_ = nullptr;
    QTimer *timeout_ = nullptr;
    QString resolvedScrcpy_;
    QString resolvedAdb_;
    QString lastSerial_;
    SessionQuickSaveControls *quickSave_ = nullptr;
    bool timedOut_ = false;
};
} // namespace

class ScrcpyProvider final : public QObject, public SessionProvider, public SessionProfileProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)
    Q_INTERFACES(SessionProvider SessionProfileProvider)
public:
    QString id() const override { return QStringLiteral("scrcpy"); }
    QString displayName() const override { return tr("Android (scrcpy)"); }

    QList<SessionProfileField> profileFields() const override
    {
        QSettings settings;
        return {{QStringLiteral("serial"), tr("ADB serial"),
                 settings.value(QStringLiteral("providers/scrcpy/serial")).toString(),
                 tr("Serial from adb devices -l"), true},
                {QStringLiteral("executable"), tr("scrcpy executable override"), {},
                 tr("Empty = use the globally selected scrcpy runtime"), false}};
    }

    QString validateProfile(const SessionProfileOptions &options) const override
    {
        const QString serial = options.value(QStringLiteral("serial"));
        if (serial.isEmpty() || serial.size() > 256 || serial.startsWith(QLatin1Char('-'))
            || serial.contains(QStringLiteral("://")))
            return tr("Enter the ADB device serial, not a connection URL.");
        for (const QChar ch : serial) {
            if (ch.isSpace() || ch.category() == QChar::Other_Control)
                return tr("The ADB serial must not contain whitespace or control characters.");
        }
        return {};
    }

    QWidget *createSessionFromProfile(const SessionProfileOptions &options,
                                      QWidget *parent, QString *error) override
    {
        if (error) error->clear();
        const QString invalid = validateProfile(options);
        if (!invalid.isEmpty()) {
            if (error) *error = invalid;
            return nullptr;
        }
        if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
            if (error) *error = tr("The scrcpy embedding provider currently requires X11 (Qt xcb).");
            return nullptr;
        }
        const QString serial = options.value(QStringLiteral("serial"));
        const QString configured = options.value(QStringLiteral("executable"));
        const QString scrcpy = configured.isEmpty() ? ScrcpyRuntime::selectedExecutable()
                                                    : ScrcpyRuntime::executablePath(configured);
        if (scrcpy.isEmpty()) {
            if (error) *error = tr("The selected scrcpy runtime is unavailable. Open a new scrcpy session to configure it.");
            return nullptr;
        }
        const QString adb = ScrcpyRuntime::systemAdb();
        if (adb.isEmpty()) {
            if (error) *error = tr("System ADB was not found. Install the adb package or set ADB.");
            return nullptr;
        }
        auto *session = createAndroidSession(scrcpy, adb, serial,
            tr("%1 [Android]").arg(serial), parent, error);
        if (session) {
            // Explicit Open from the manager starts only the saved serial.
            // Defer until MainWindow has inserted and selected the new tab.
            QTimer::singleShot(0, session, [session] {
                if (session->isVisible())
                    session->startSavedSession();
            });
        }
        return session;
    }

    QWidget *createSession(QWidget *parent, QString *error) override
    {
        if (error) error->clear();
        if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
            if (error) *error = tr("The scrcpy embedding provider currently requires X11 (Qt xcb).");
            return nullptr;
        }
        DeviceDialog dialog(activeSerials_, SessionQuickSave::context(this), parent);
        if (dialog.exec() != QDialog::Accepted) {
            return nullptr;
        }
        auto *session = createAndroidSession(dialog.scrcpy(), dialog.adb(), dialog.serial(),
                                              dialog.modelTitle(), parent, error);
        if (session) {
            dialog.saveRuntimeSettings();
            QSettings settings;
            settings.setValue(QStringLiteral("providers/scrcpy/serial"), dialog.serial());
            if (dialog.saveRequested()) {
                SessionProfileOptions options{{QStringLiteral("serial"), dialog.serial()},
                    {QStringLiteral("executable"), dialog.profileExecutable()}};
                QString name = dialog.modelTitle().trimmed();
                if (name.isEmpty())
                    name = dialog.serial();
                SessionQuickSave::setRequest(session, dialog.saveGroup(), name, options);
            }
        }
        return session;
    }

private:
    ScrcpySession *createAndroidSession(const QString &scrcpy, const QString &adb,
                                       const QString &serial, const QString &title,
                                       QWidget *parent, QString *error)
    {
        if (serial.isEmpty() || activeSerials_.contains(serial)) {
            if (error) *error = tr("This Android device already has a session or is unavailable.");
            return nullptr;
        }
        auto *session = new ScrcpySession(scrcpy, adb, serial, title, parent);
        if (!session->isAvailable()) {
            if (error) *error = tr("Cannot connect to X11 or the XTest extension.");
            delete session;
            return nullptr;
        }
        activeSerials_.insert(serial);
        connect(session, &QObject::destroyed, this, [this, serial] { activeSerials_.remove(serial); });
        return session;
    }

    QSet<QString> activeSerials_;
};

#include "ScrcpyProvider.moc"
