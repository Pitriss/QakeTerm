#pragma once

#include "../config/ColorSchemeCatalog.h"

#include <QFrame>

class ColorSchemePreview final : public QFrame
{
public:
    explicit ColorSchemePreview(QWidget *parent = nullptr);

    void setPreview(const ColorSchemePreviewData &preview);
    void setUnavailable(const QString &message);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ColorSchemePreviewData preview_;
    QString unavailableMessage_;
    bool available_ = true;
};
