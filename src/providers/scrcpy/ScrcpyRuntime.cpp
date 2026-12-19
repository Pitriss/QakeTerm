#include "ScrcpyRuntime.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <archive.h>
#include <archive_entry.h>

namespace {
constexpr qint64 maxDownloadBytes = 128 * 1024 * 1024;
constexpr qint64 maxExtractedBytes = 512 * 1024 * 1024;
constexpr int maxArchiveEntries = 4096;

const QString managedSource = QStringLiteral("managed");
const QString officialSource = QStringLiteral("official");
const QString systemSource = QStringLiteral("system");
const QString customSource = QStringLiteral("custom");

QString runtimeVersion()
{
    return QStringLiteral(QAKETERM_SCRCPY_VERSION);
}

QString runtimeRevision()
{
    return QStringLiteral(QAKETERM_SCRCPY_RUNTIME_REVISION);
}

QString runtimeBuildId()
{
    return runtimeVersion() + QLatin1Char('-') + runtimeRevision();
}

QString runtimeRoot()
{
    QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (data.isEmpty())
        data = QDir::homePath() + QStringLiteral("/.local/share");
    return QDir(data).filePath(QStringLiteral("qaketerm/tools/scrcpy"));
}

QString sourceInstallDirectory(const QString &source)
{
    if (source == managedSource)
        return QDir(runtimeRoot()).filePath(QStringLiteral("managed/") + runtimeBuildId());
    if (source == officialSource)
        return QDir(runtimeRoot()).filePath(QStringLiteral("official/") + runtimeVersion());
    return {};
}

QString installedExecutable(const QString &source)
{
    return ScrcpyRuntime::executablePath(QDir(sourceInstallDirectory(source)).filePath(QStringLiteral("scrcpy")));
}

QString managedArchiveName()
{
    return QStringLiteral("qaketerm-scrcpy-runtime-%1-linux-%2.tar.gz")
        .arg(runtimeBuildId(), ScrcpyRuntime::architectureId());
}

QString managedTag()
{
    return QStringLiteral("scrcpy-runtime-v%1").arg(runtimeBuildId());
}

QUrl managedArchiveUrl()
{
    return QUrl(QStringLiteral("https://github.com/Pitriss/QakeTerm/releases/download/%1/%2")
                    .arg(managedTag(), managedArchiveName()));
}

QUrl managedReleaseUrl()
{
    return QUrl(QStringLiteral("https://github.com/Pitriss/QakeTerm/releases/tag/%1").arg(managedTag()));
}

QString officialArchiveName()
{
    return QStringLiteral("scrcpy-linux-x86_64-v%1.tar.gz").arg(runtimeVersion());
}

QUrl officialArchiveUrl()
{
    return QUrl(QStringLiteral("https://github.com/Genymobile/scrcpy/releases/download/v%1/%2")
                    .arg(runtimeVersion(), officialArchiveName()));
}

QUrl officialReleaseUrl()
{
    return QUrl(QStringLiteral("https://github.com/Genymobile/scrcpy/releases/tag/v%1").arg(runtimeVersion()));
}

QString sourceExecutable(const QString &source, const QString &custom)
{
    const QString environment = qEnvironmentVariable("QAKETERM_SCRCPY_PATH");
    if (!environment.isEmpty())
        return ScrcpyRuntime::executablePath(environment);
    if (source == managedSource || source == officialSource)
        return installedExecutable(source);
    if (source == customSource)
        return ScrcpyRuntime::executablePath(custom);
    return QStandardPaths::findExecutable(QStringLiteral("scrcpy"));
}

QString currentSourceFromSettings()
{
    QSettings settings;
    const QString saved = settings.value(QStringLiteral("providers/scrcpy/runtimeSource")).toString();
    if (saved == managedSource || saved == systemSource || saved == customSource)
        return saved;
    if (saved == officialSource && ScrcpyRuntime::officialBuildAvailable())
        return saved;

    // Migrate the old global executable preference without changing saved
    // connection records. An explicit legacy path becomes the custom source.
    const QString legacy = settings.value(QStringLiteral("providers/scrcpy/executable")).toString();
    if (!legacy.trimmed().isEmpty())
        return customSource;
    if (!QStandardPaths::findExecutable(QStringLiteral("scrcpy")).isEmpty())
        return systemSource;
    if (!installedExecutable(managedSource).isEmpty())
        return managedSource;
    return managedSource;
}

QString customPathFromSettings()
{
    QSettings settings;
    const QString current = settings.value(QStringLiteral("providers/scrcpy/customExecutable")).toString();
    if (!current.isEmpty())
        return current;
    return settings.value(QStringLiteral("providers/scrcpy/executable")).toString();
}

bool downloadSmallText(const QUrl &url, QByteArray &output, QWidget *parent, QString *error)
{
    if (!url.isValid() || url.scheme() != QStringLiteral("https")) {
        if (error) *error = QObject::tr("Refusing a non-HTTPS runtime metadata URL.");
        return false;
    }
    QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", "QakeTerm-scrcpy-runtime");
    request.setTransferTimeout(30000);
    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    output = reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300
        && reply->url().scheme() == QStringLiteral("https") && output.size() <= 8192;
    if (!ok && error) {
        *error = QObject::tr("Could not download runtime metadata: %1").arg(reply->errorString());
    }
    reply->deleteLater();
    Q_UNUSED(parent)
    return ok;
}

bool downloadArchive(const QUrl &url, QTemporaryFile &file, const QByteArray &expectedSha256,
                     QWidget *parent, QString *error)
{
    if (!url.isValid() || url.scheme() != QStringLiteral("https")
        || expectedSha256.size() != 64) {
        if (error) *error = QObject::tr("Invalid runtime download request.");
        return false;
    }
    if (!file.open()) {
        if (error) *error = QObject::tr("Could not create a temporary runtime download.");
        return false;
    }

    QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", "QakeTerm-scrcpy-runtime");
    request.setTransferTimeout(120000);
    QNetworkReply *reply = manager.get(request);
    QProgressDialog progress(QObject::tr("Downloading scrcpy runtime..."), QObject::tr("Cancel"),
                             0, 0, parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 received = 0;
    bool writeOk = true;
    bool tooLarge = false;

    QObject::connect(reply, &QNetworkReply::downloadProgress, &progress,
                     [&progress](qint64 done, qint64 total) {
        if (total > 0 && total <= maxDownloadBytes) {
            progress.setMaximum(int(total));
            progress.setValue(int(qMin(done, total)));
        }
    });
    QObject::connect(&progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    QObject::connect(reply, &QIODevice::readyRead, [&] {
        const QByteArray chunk = reply->readAll();
        received += chunk.size();
        if (received > maxDownloadBytes) {
            tooLarge = true;
            reply->abort();
            return;
        }
        if (file.write(chunk) != chunk.size()) {
            writeOk = false;
            reply->abort();
            return;
        }
        hash.addData(chunk);
    });

    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    if (reply->bytesAvailable() > 0) {
        const QByteArray chunk = reply->readAll();
        received += chunk.size();
        if (received > maxDownloadBytes) {
            tooLarge = true;
        } else if (file.write(chunk) != chunk.size()) {
            writeOk = false;
        } else {
            hash.addData(chunk);
        }
    }
    file.flush();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool networkOk = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300
        && reply->url().scheme() == QStringLiteral("https");
    const QByteArray actual = hash.result().toHex();
    const bool checksumOk = actual.compare(expectedSha256, Qt::CaseInsensitive) == 0;
    if ((!networkOk || !writeOk || tooLarge || !checksumOk) && error) {
        if (tooLarge)
            *error = QObject::tr("The runtime archive is unexpectedly large.");
        else if (!writeOk)
            *error = QObject::tr("Could not write the runtime download.");
        else if (!networkOk)
            *error = QObject::tr("Runtime download failed: %1").arg(reply->errorString());
        else
            *error = QObject::tr("Runtime SHA-256 verification failed.");
    }
    reply->deleteLater();
    file.close();
    return networkOk && writeOk && !tooLarge && checksumOk;
}

bool safeArchivePath(const QString &input, QString &normalized)
{
    if (input.isEmpty() || input.contains(QLatin1Char('\\')) || QDir::isAbsolutePath(input))
        return false;
    normalized = QDir::cleanPath(input);
    return !normalized.isEmpty() && normalized != QStringLiteral(".")
        && normalized != QStringLiteral("..")
        && !normalized.startsWith(QStringLiteral("../"))
        && !normalized.contains(QStringLiteral("/../"));
}

bool extractArchive(const QString &archivePath, const QString &destination, QString *error)
{
    archive *reader = archive_read_new();
    archive_read_support_filter_gzip(reader);
    archive_read_support_format_tar(reader);
    const QByteArray encodedArchive = QFile::encodeName(archivePath);
    if (archive_read_open_filename(reader, encodedArchive.constData(), 10240) != ARCHIVE_OK) {
        if (error) *error = QObject::tr("Could not open the downloaded runtime archive.");
        archive_read_free(reader);
        return false;
    }

    archive_entry *entry = nullptr;
    int entries = 0;
    qint64 extractedBytes = 0;
    bool ok = true;
    QString problem;
    int readResult = ARCHIVE_OK;
    while ((readResult = archive_read_next_header(reader, &entry)) == ARCHIVE_OK) {
        if (++entries > maxArchiveEntries) {
            problem = QObject::tr("Runtime archive contains too many files.");
            ok = false;
            break;
        }
        QString relative;
        if (!safeArchivePath(QString::fromUtf8(archive_entry_pathname(entry)), relative)
            || archive_entry_symlink(entry) || archive_entry_hardlink(entry)) {
            problem = QObject::tr("Runtime archive contains an unsafe path or link.");
            ok = false;
            break;
        }
        const mode_t type = archive_entry_filetype(entry);
        if (type != AE_IFREG && type != AE_IFDIR) {
            problem = QObject::tr("Runtime archive contains an unsupported file type.");
            ok = false;
            break;
        }
        if (type == AE_IFREG && archive_entry_size_is_set(entry)) {
            const la_int64_t size = archive_entry_size(entry);
            if (size < 0 || size > maxExtractedBytes || extractedBytes + size > maxExtractedBytes) {
                problem = QObject::tr("Runtime archive expands beyond the safety limit.");
                ok = false;
                break;
            }
            extractedBytes += size;
        }
        const QString output = QDir(destination).filePath(relative);
        const QByteArray encodedOutput = QFile::encodeName(output);
        archive_entry_set_pathname(entry, encodedOutput.constData());
        const int flags = ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_TIME
            | ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_SYMLINKS;
        if (archive_read_extract(reader, entry, flags) != ARCHIVE_OK) {
            const char *archiveError = archive_error_string(reader);
            problem = QObject::tr("Could not extract runtime archive: %1")
                .arg(archiveError ? QString::fromLocal8Bit(archiveError) : QObject::tr("unknown archive error"));
            ok = false;
            break;
        }
    }
    if (ok && readResult != ARCHIVE_EOF) {
        const char *archiveError = archive_error_string(reader);
        problem = QObject::tr("Could not read runtime archive: %1")
            .arg(archiveError ? QString::fromLocal8Bit(archiveError) : QObject::tr("unknown archive error"));
        ok = false;
    }
    archive_read_close(reader);
    archive_read_free(reader);
    if (!ok && error)
        *error = problem;
    return ok;
}

bool installArchive(const QString &source, const QString &archivePath, QString *error)
{
    const QString destination = sourceInstallDirectory(source);
    const QString parent = QFileInfo(destination).absolutePath();
    if (!QDir().mkpath(parent)) {
        if (error) *error = QObject::tr("Could not create the QakeTerm runtime directory.");
        return false;
    }
    QTemporaryDir staging(QDir(parent).filePath(QStringLiteral(".install-XXXXXX")));
    if (!staging.isValid()) {
        if (error) *error = QObject::tr("Could not create a runtime staging directory.");
        return false;
    }
    if (!extractArchive(archivePath, staging.path(), error))
        return false;

    QDir stage(staging.path());
    const QStringList directories = stage.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const QStringList files = stage.entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot);
    if (directories.size() != 1 || !files.isEmpty()) {
        if (error) *error = QObject::tr("Runtime archive has an unexpected top-level layout.");
        return false;
    }
    const QString extracted = stage.filePath(directories.constFirst());
    const QFileInfo scrcpy(QDir(extracted).filePath(QStringLiteral("scrcpy")));
    const QFileInfo server(QDir(extracted).filePath(QStringLiteral("scrcpy-server")));
    if (!scrcpy.isFile() || scrcpy.isSymLink() || !scrcpy.isExecutable()
        || !server.isFile() || server.isSymLink()) {
        if (error) *error = QObject::tr("Runtime archive is missing a safe scrcpy client or server.");
        return false;
    }

    const QString backup = destination + QStringLiteral(".backup-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const bool hadPrevious = QFileInfo::exists(destination);
    if (hadPrevious && !QDir().rename(destination, backup)) {
        if (error) *error = QObject::tr("Could not replace the existing scrcpy runtime.");
        return false;
    }
    if (!QDir().rename(extracted, destination)) {
        if (hadPrevious)
            QDir().rename(backup, destination);
        if (error) *error = QObject::tr("Could not activate the downloaded scrcpy runtime.");
        return false;
    }
    if (hadPrevious)
        QDir(backup).removeRecursively();
    return true;
}

QByteArray managedChecksum(QWidget *parent, QString *error)
{
    QByteArray text;
    if (!downloadSmallText(QUrl(managedArchiveUrl().toString() + QStringLiteral(".sha256")),
                           text, parent, error))
        return {};
    const QString expectedName = managedArchiveName();
    const QRegularExpression pattern(QStringLiteral("^([0-9a-fA-F]{64})[\\t ]+\\*?(.+)$"));
    for (const QByteArray &rawLine : text.split('\n')) {
        const auto match = pattern.match(QString::fromUtf8(rawLine).trimmed());
        if (match.hasMatch() && match.captured(2).trimmed() == expectedName)
            return match.captured(1).toLatin1().toLower();
    }
    if (error) *error = QObject::tr("Managed runtime checksum file is invalid.");
    return {};
}

bool installSource(const QString &source, QWidget *parent, QString *error)
{
    QUrl url;
    QByteArray checksum;
    if (source == managedSource) {
        url = managedArchiveUrl();
        checksum = managedChecksum(parent, error);
        if (checksum.isEmpty())
            return false;
    } else if (source == officialSource && ScrcpyRuntime::officialBuildAvailable()) {
        url = officialArchiveUrl();
        checksum = QByteArray(QAKETERM_SCRCPY_OFFICIAL_AMD64_SHA256);
    } else {
        if (error) *error = QObject::tr("This runtime source cannot be downloaded for this architecture.");
        return false;
    }

    QTemporaryFile archiveFile(QDir::temp().filePath(QStringLiteral("qaketerm-scrcpy-XXXXXX.tar.gz")));
    archiveFile.setAutoRemove(true);
    if (!downloadArchive(url, archiveFile, checksum, parent, error))
        return false;
    return installArchive(source, archiveFile.fileName(), error);
}

QString sourceDescription(const QString &source)
{
    if (source == managedSource)
        return QObject::tr("QakeTerm build %1 from unmodified Genymobile scrcpy v%2 source")
            .arg(runtimeBuildId(), runtimeVersion());
    if (source == officialSource)
        return QObject::tr("Official Genymobile scrcpy v%1 Linux x86_64 build").arg(runtimeVersion());
    if (source == systemSource)
        return QObject::tr("scrcpy found in the system PATH");
    return QObject::tr("User-selected scrcpy executable");
}
}

namespace ScrcpyRuntime {
QString executablePath(const QString &input)
{
    const QString value = input.trimmed();
    if (value.isEmpty())
        return {};
    const QString path = value.contains(QLatin1Char('/'))
        ? QFileInfo(value).absoluteFilePath() : QStandardPaths::findExecutable(value);
    const QFileInfo info(path);
    return info.isFile() && info.isExecutable() ? info.absoluteFilePath() : QString();
}

QString architectureId()
{
    const QString architecture = QSysInfo::currentCpuArchitecture().toLower();
    if (architecture == QStringLiteral("x86_64") || architecture == QStringLiteral("amd64"))
        return QStringLiteral("amd64");
    if (architecture == QStringLiteral("arm64") || architecture == QStringLiteral("aarch64"))
        return QStringLiteral("arm64");
    return architecture;
}

bool officialBuildAvailable()
{
    return architectureId() == QStringLiteral("amd64");
}

QString selectedExecutable()
{
    return sourceExecutable(currentSourceFromSettings(), customPathFromSettings());
}

QString systemAdb()
{
    const QString configured = qEnvironmentVariable("ADB");
    if (!configured.isEmpty())
        return executablePath(configured);
    return QStandardPaths::findExecutable(QStringLiteral("adb"));
}
}

ScrcpyRuntimeSelector::ScrcpyRuntimeSelector(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto *sourceRow = new QHBoxLayout;
    source_ = new QComboBox(this);
    source_->setObjectName(QStringLiteral("scrcpyRuntimeSource"));
    source_->addItem(tr("QakeTerm managed build"), managedSource);
    if (ScrcpyRuntime::officialBuildAvailable())
        source_->addItem(tr("Official Genymobile build"), officialSource);
    source_->addItem(tr("System installation"), systemSource);
    source_->addItem(tr("Custom executable"), customSource);
    sourceRow->addWidget(source_, 1);
    releasePage_ = new QPushButton(tr("Release page"), this);
    sourceRow->addWidget(releasePage_);
    layout->addLayout(sourceRow);

    auto *customRow = new QHBoxLayout;
    customPath_ = new QLineEdit(customPathFromSettings(), this);
    customPath_->setObjectName(QStringLiteral("scrcpyCustomExecutable"));
    customPath_->setPlaceholderText(tr("Path to scrcpy"));
    browse_ = new QPushButton(tr("Browse..."), this);
    customRow->addWidget(customPath_, 1);
    customRow->addWidget(browse_);
    layout->addLayout(customRow);

    auto *actions = new QHBoxLayout;
    download_ = new QPushButton(tr("Download"), this);
    download_->setObjectName(QStringLiteral("scrcpyRuntimeDownload"));
    remove_ = new QPushButton(tr("Remove"), this);
    actions->addWidget(download_);
    actions->addWidget(remove_);
    actions->addStretch(1);
    layout->addLayout(actions);

    status_ = new QLabel(this);
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(status_);

    int index = source_->findData(currentSourceFromSettings());
    if (index < 0)
        index = source_->findData(managedSource);
    source_->setCurrentIndex(qMax(0, index));

    connect(source_, &QComboBox::currentIndexChanged, this, [this] {
        refresh();
        notifyChanged();
    });
    connect(customPath_, &QLineEdit::textChanged, this, [this] {
        refresh();
        notifyChanged();
    });
    connect(browse_, &QPushButton::clicked, this, [this] { browseCustom(); });
    connect(download_, &QPushButton::clicked, this, [this] { downloadSelected(); });
    connect(remove_, &QPushButton::clicked, this, [this] { removeSelected(); });
    connect(releasePage_, &QPushButton::clicked, this, [this] { openReleasePage(); });
    refresh();
}

QString ScrcpyRuntimeSelector::sourceId() const
{
    return source_->currentData().toString();
}

QString ScrcpyRuntimeSelector::executable() const
{
    return sourceExecutable(sourceId(), customPath_->text());
}

QString ScrcpyRuntimeSelector::profileExecutable() const
{
    return sourceId() == customSource ? ScrcpyRuntime::executablePath(customPath_->text()) : QString();
}

bool ScrcpyRuntimeSelector::ready() const
{
    return !executable().isEmpty();
}

void ScrcpyRuntimeSelector::saveSettings() const
{
    if (!qEnvironmentVariable("QAKETERM_SCRCPY_PATH").isEmpty())
        return;
    QSettings settings;
    settings.setValue(QStringLiteral("providers/scrcpy/runtimeSource"), sourceId());
    settings.setValue(QStringLiteral("providers/scrcpy/customExecutable"), customPath_->text().trimmed());
    settings.remove(QStringLiteral("providers/scrcpy/executable"));
}

void ScrcpyRuntimeSelector::setChangedCallback(std::function<void()> callback)
{
    changedCallback_ = std::move(callback);
}

void ScrcpyRuntimeSelector::notifyChanged()
{
    if (changedCallback_)
        changedCallback_();
}

void ScrcpyRuntimeSelector::refresh()
{
    const QString source = sourceId();
    const bool custom = source == customSource;
    const bool downloadable = source == managedSource || source == officialSource;
    customPath_->setVisible(custom);
    browse_->setVisible(custom);
    download_->setVisible(downloadable);
    remove_->setVisible(downloadable);
    releasePage_->setVisible(source == managedSource || source == officialSource);

    const QString override = qEnvironmentVariable("QAKETERM_SCRCPY_PATH");
    if (!override.isEmpty()) {
        source_->setEnabled(false);
        customPath_->setEnabled(false);
        browse_->setEnabled(false);
        download_->setEnabled(false);
        remove_->setEnabled(false);
        releasePage_->setEnabled(false);
        const QString resolved = ScrcpyRuntime::executablePath(override);
        status_->setText(resolved.isEmpty()
            ? tr("QAKETERM_SCRCPY_PATH is set but does not point to an executable file.")
            : tr("QAKETERM_SCRCPY_PATH override: %1").arg(resolved));
        return;
    }

    source_->setEnabled(true);
    customPath_->setEnabled(true);
    browse_->setEnabled(true);
    releasePage_->setEnabled(true);
    const QString resolved = executable();
    const bool installed = downloadable && !installedExecutable(source).isEmpty();
    download_->setEnabled(downloadable);
    download_->setText(installed ? tr("Download / update") : tr("Download"));
    remove_->setEnabled(installed);
    if (!resolved.isEmpty())
        status_->setText(tr("%1\n%2").arg(sourceDescription(source), resolved));
    else if (downloadable)
        status_->setText(tr("%1\nNot installed yet.").arg(sourceDescription(source)));
    else if (source == systemSource)
        status_->setText(tr("scrcpy was not found in PATH."));
    else
        status_->setText(tr("Choose an executable scrcpy binary."));
}

void ScrcpyRuntimeSelector::browseCustom()
{
    const QString selected = QFileDialog::getOpenFileName(this, tr("Select scrcpy executable"),
                                                           customPath_->text());
    if (!selected.isEmpty())
        customPath_->setText(selected);
}

void ScrcpyRuntimeSelector::downloadSelected()
{
    QString error;
    if (!installSource(sourceId(), this, &error)) {
        QMessageBox::warning(this, tr("scrcpy runtime"), error);
        refresh();
        notifyChanged();
        return;
    }
    saveSettings();
    refresh();
    notifyChanged();
}

void ScrcpyRuntimeSelector::removeSelected()
{
    const QString source = sourceId();
    if (source != managedSource && source != officialSource)
        return;
    const QString directory = sourceInstallDirectory(source);
    if (!QFileInfo::exists(directory))
        return;
    if (QMessageBox::question(this, tr("Remove scrcpy runtime"),
                              tr("Remove the locally stored %1?").arg(sourceDescription(source)))
        != QMessageBox::Yes)
        return;
    if (!QDir(directory).removeRecursively()) {
        QMessageBox::warning(this, tr("scrcpy runtime"), tr("Could not remove the runtime directory."));
    }
    refresh();
    notifyChanged();
}

void ScrcpyRuntimeSelector::openReleasePage()
{
    const QUrl url = sourceId() == officialSource ? officialReleaseUrl() : managedReleaseUrl();
    QDesktopServices::openUrl(url);
}
