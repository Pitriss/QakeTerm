#pragma once

#include <QByteArray>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <utility>

// Optional Secret Service backend. secret-tool uses libsecret, including
// the service's unlocking and encryption protocol. Never fall back to a file.
namespace SessionSecretStore {

inline QString executable()
{
    return QStandardPaths::findExecutable(QStringLiteral("secret-tool"));
}

inline bool available() { return !executable().isEmpty(); }

inline void wipe(QByteArray &value) { value.fill('\0'); value.clear(); }
inline void wipe(QString &value) { value.fill(QChar(u'\0')); value.clear(); }

struct Result
{
    bool ok = false;
    QByteArray output;
};

inline Result invoke(const QStringList &args, QByteArray input, QWidget *parent)
{
    const QString program = executable();
    if (program.isEmpty()) {
        wipe(input);
        return {};
    }
    // Run asynchronously while a modal, cancellable dialog protects the
    // owning widget from user interaction. Unlock prompts may take a while.
    QDialog progress(parent);
    progress.setWindowTitle(QObject::tr("Password storage"));
    auto *layout = new QVBoxLayout(&progress);
    auto *label = new QLabel(QObject::tr("Accessing the system password store. Unlock it or allow access if prompted."), &progress);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &progress);
    layout->addWidget(buttons);
    progress.resize(420, progress.sizeHint().height());

    QProcess process;
    process.setProcessChannelMode(QProcess::SeparateChannels);
    QTimer timeout;
    timeout.setSingleShot(true);
    bool ok = false;
    bool inputOk = true;
    bool finished = false;
    QObject::connect(buttons, &QDialogButtonBox::rejected, &progress, &QDialog::reject);
    QObject::connect(&timeout, &QTimer::timeout, &progress, &QDialog::reject);
    QObject::connect(&process, &QProcess::started, &progress, [&] {
        if (!input.isEmpty()) {
            inputOk = process.write(input) == input.size();
            wipe(input);
        }
        process.closeWriteChannel();
        if (!inputOk)
            process.kill();
    });
    QObject::connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
        &progress, [&](int code, QProcess::ExitStatus status) {
            finished = true;
            ok = inputOk && status == QProcess::NormalExit && code == 0;
            progress.accept();
        });
    QObject::connect(&process, &QProcess::errorOccurred, &progress, [&](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finished = true;
            progress.accept();
        } else if (error == QProcess::WriteError || error == QProcess::ReadError) {
            inputOk = false;
            progress.reject();
        }
    });
    QTimer::singleShot(0, &progress, [&] {
        timeout.start(60000);
        process.start(program, args);
    });
    const int answer = progress.exec();
    timeout.stop();
    const bool success = answer == QDialog::Accepted && finished && ok;
    QObject::disconnect(&process, nullptr, &progress, nullptr);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
    wipe(input);
    auto output = process.readAllStandardOutput();
    auto errors = process.readAllStandardError();
    wipe(errors); // Never show raw output from the credential helper.
    if (!success || output.size() > 4096) {
        wipe(output);
        return {};
    }
    return {true, std::move(output)};
}

inline QStringList attributes(const QString &key)
{
    return {QStringLiteral("application"), QStringLiteral("io.github.pitriss.qaketerm"),
        QStringLiteral("credential-key"), key};
}

inline bool store(const QString &key, const QString &label, const QString &password, QWidget *parent)
{
    // Piped input is stored verbatim by secret-tool; do not append a newline.
    QStringList args{QStringLiteral("store"), QStringLiteral("--label=") + label};
    args.append(attributes(key));
    auto result = invoke(args, password.toUtf8(), parent);
    wipe(result.output);
    return result.ok;
}

inline QString lookup(const QString &key, QWidget *parent)
{
    QStringList args{QStringLiteral("lookup")};
    args.append(attributes(key));
    auto result = invoke(args, {}, parent);
    QString password;
    if (result.ok) {
        // secret-tool adds a newline only for a TTY, not for QProcess pipes.
        password = QString::fromUtf8(result.output);
        auto bytes = password.toUtf8();
        if (bytes != result.output)
            wipe(password);
        wipe(bytes);
    }
    wipe(result.output);
    return password;
}

inline bool clear(const QString &key, QWidget *parent)
{
    QStringList args{QStringLiteral("clear")};
    args.append(attributes(key));
    auto result = invoke(args, {}, parent);
    wipe(result.output);
    return result.ok;
}

} // namespace SessionSecretStore
