#include "../../session/SessionUri.h"

#include <QDebug>

int main()
{
    struct Case { QString input; bool valid; };
    const Case cases[] = {
        {QStringLiteral("vmrc://vc.example.invalid/?moid=vm-42"), true},
        {QStringLiteral("vmrc://clone:fake-ticket%26value@vc.example.invalid:443/?moid=vm-42"), true},
        {QStringLiteral("VMRC://vc.example.invalid/?moid=1"), true},
        {QStringLiteral("vmrc://[2001:db8::1]:443/?moid=1"), true},
        {QStringLiteral("https://vc.example.invalid/?moid=1"), false},
        {QStringLiteral("--help"), false},
        {QStringLiteral("vmrc:///?moid=1"), false},
        {QStringLiteral("vmrc://vc.example.invalid/?moid=1\n"), false},
        {QStringLiteral("vmrc://vc.example.invalid/?moid=bad value"), false},
        {QStringLiteral("vmrc://vc.example.invalid/?moid=%ZZ"), false},
        {QStringLiteral("vmrc://vc.example.invalid/?moid=") + QString(17000, QLatin1Char('a')), false},
    };
    for (int i = 0; i < int(sizeof(cases) / sizeof(cases[0])); ++i) {
        if (isValidVmrcUri(cases[i].input) != cases[i].valid) {
            qCritical() << "VMRC URI validation failed, case" << i;
            return 1;
        }
    }
    return 0;
}
