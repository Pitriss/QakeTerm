#include "../../session/SessionProvider.h"
#include "../../session/SessionProfileCredentialsProvider.h"
#include "../../session/SessionProfileUiProvider.h"
#include <QApplication>
#include <QLineEdit>
#include <QPluginLoader>
#include <QWidget>
#include <memory>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc != 2)
        return 1;
    QPluginLoader loader(QString::fromLocal8Bit(argv[1]));
    auto *instance = loader.instance();
    if (!instance) {
        std::fprintf(stderr, "%s\n", qPrintable(loader.errorString()));
        return 1;
    }
    auto *provider = qobject_cast<SessionProvider *>(instance);
    auto *profile = qobject_cast<SessionProfileProvider *>(instance);
    auto *ui = qobject_cast<SessionProfileUiProvider *>(instance);
    auto *credentials = qobject_cast<SessionProfileCredentialsProvider *>(instance);
    if (!provider || provider->id() != "vnc" || !profile || !ui || !credentials)
        return 1;
    QWidget parent;
    std::unique_ptr<QWidget> editor(credentials->createCredentialEditor(&parent));
    auto *password = editor->findChild<QLineEdit *>("vncPassword");
    if (!password || password->echoMode() != QLineEdit::Password ||
        !credentials->validateCredentialEditor(editor.get()).isEmpty())
        return 1;
    password->setText("123456789");
    if (credentials->validateCredentialEditor(editor.get()).isEmpty())
        return 1;
    const SessionProfileOptions options{{"host", "127.0.0.1"}, {"auth", "none"}};
    QString error;
    std::unique_ptr<QWidget> session(profile->createSessionFromProfile(options, &parent, &error));
    // No event loop: creation and destruction must be safe before any network
    // or password-store operation starts.
    return session && error.isEmpty() && session->windowTitle() == "127.0.0.1:5900"
        && session->findChild<QWidget *>("vncCanvas") ? 0 : 1;
}
