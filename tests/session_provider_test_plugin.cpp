#include "../src/session/SessionProvider.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

// Development-only plugin. Not installed or included in release packages.
class DemoSession final : public QWidget
{
public:
    explicit DemoSession(QWidget *parent) : QWidget(parent)
    {
        setWindowTitle(QStringLiteral("Demo session"));
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel(QStringLiteral("Non-terminal session provider test"), this));
        auto *title = new QPushButton(QStringLiteral("Change provider title"), this);
        title->setObjectName(QStringLiteral("demoChangeTitle"));
        layout->addWidget(title);
        connect(title, &QPushButton::clicked, this, [this] {
            setWindowTitle(windowTitle() == QStringLiteral("Demo session")
                ? QStringLiteral("Demo session renamed") : QStringLiteral("Demo session"));
        });
        veto_ = new QCheckBox(QStringLiteral("Refuse session close"), this);
        veto_->setObjectName(QStringLiteral("demoRefuseClose"));
        layout->addWidget(veto_);
        layout->addStretch();
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (veto_->isChecked()) {
            event->ignore();
        } else {
            event->accept();
        }
    }

private:
    QCheckBox *veto_ = nullptr;
};

class DemoProvider final : public QObject, public SessionProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)
    Q_INTERFACES(SessionProvider)

public:
    QString id() const override { return QStringLiteral("demo"); }
    QString displayName() const override { return QStringLiteral("Demo (test only)"); }
    QWidget *createSession(QWidget *parent, QString *error) override
    {
        if (error) {
            error->clear();
        }
        return new DemoSession(parent);
    }
};

#include "session_provider_test_plugin.moc"
