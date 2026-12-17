#include "VmrcTitle.h"

#include <QDebug>

int main()
{
    struct Case { QString input; QString expected; };
    const Case cases[] = {
        {QString(), QStringLiteral("VMRC")},
        {QStringLiteral("VMware Remote Console"), QStringLiteral("VMRC")},
        {QStringLiteral("vm-01 - VMware Remote Console"), QStringLiteral("vm-01 [VMRC]")},
        {QStringLiteral("VMware Remote Console - vm-02"), QStringLiteral("vm-02 [VMRC]")},
        {QStringLiteral("vm-03 \u2013 VMRC"), QStringLiteral("vm-03 [VMRC]")},
        {QStringLiteral("  vm-04  "), QStringLiteral("vm-04 [VMRC]")},
        {QStringLiteral("vmrc://example.invalid/?ticket=secret"), QStringLiteral("VMRC")},
        {QStringLiteral("ticket=secret"), QStringLiteral("VMRC")},
        {QStringLiteral("VMware VM - guest"), QStringLiteral("VMware VM - guest [VMRC]")},
        {QStringLiteral("vm-05 [VMRC]"), QStringLiteral("vm-05 [VMRC]")},
        {QStringLiteral("VMRC - VMware Remote Console"), QStringLiteral("VMRC")},
    };
    for (const auto &test : cases) {
        if (vmrcTabTitle(test.input) != test.expected) {
            qCritical() << "Unexpected VMRC title normalization";
            return 1;
        }
    }
    return 0;
}
