#include "ProfileDialog.h"
#include "ColorSchemePreview.h"
#include "CommandLineText.h"
#include "../config/ColorSchemeCatalog.h"

#include <QComboBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFont>
#include <QFontComboBox>
#include <QImageReader>
#include <QPixmap>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QSizePolicy>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QUuid>
#include <utility>

ProfileDialog::ProfileDialog(QList<TerminalProfile> profiles, QWidget *parent)
    : QDialog(parent), profiles_(std::move(profiles))
{
    ColorSchemeCatalog::initialize();

    setWindowTitle(tr("Terminal profiles"));
    resize(760, 560);

    profileList_ = new QListWidget(this);
    auto *addButton = new QPushButton(tr("Add"), this);
    auto *removeButton = new QPushButton(tr("Remove"), this);

    auto *listButtons = new QHBoxLayout;
    listButtons->addWidget(addButton);
    listButtons->addWidget(removeButton);

    auto *listLayout = new QVBoxLayout;
    listLayout->addWidget(profileList_);
    listLayout->addLayout(listButtons);

    nameEdit_ = new QLineEdit(this);
    shellEdit_ = new QLineEdit(this);
    argumentsEdit_ = new QLineEdit(this);
    workingDirectoryEdit_ = new QLineEdit(this);
    environmentEdit_ = new QPlainTextEdit(this);
    environmentEdit_->setPlaceholderText(tr("EDITOR=vim\nLANG=en_US.UTF-8"));
    environmentEdit_->setMaximumHeight(90);

    colorSchemeCombo_ = new QComboBox(this);
    colorSchemeCombo_->setEditable(true);
    colorSchemeCombo_->setInsertPolicy(QComboBox::NoInsert);
    colorSchemeCombo_->setToolTip(tr("Choose a QTermWidget or Konsole color scheme, or import a .colorscheme file."));
    if (colorSchemeCombo_->lineEdit()) {
        colorSchemeCombo_->lineEdit()->setPlaceholderText(tr("Custom scheme name or file path"));
    }
    importColorSchemeButton_ = new QPushButton(tr("Import…"), this);
    auto *colorSchemeRow = new QWidget(this);
    auto *colorSchemeLayout = new QHBoxLayout(colorSchemeRow);
    colorSchemeLayout->setContentsMargins(0, 0, 0, 0);
    colorSchemeLayout->addWidget(colorSchemeCombo_, 1);
    colorSchemeLayout->addWidget(importColorSchemeButton_);
    colorSchemePreview_ = new ColorSchemePreview(this);

    backgroundImagePathEdit_ = new QLineEdit(this);
    backgroundImagePathEdit_->setPlaceholderText(tr("No background image"));
    auto *browseBackgroundImageButton = new QPushButton(tr("Browse…"), this);
    auto *clearBackgroundImageButton = new QPushButton(tr("Clear"), this);
    auto *backgroundImageRow = new QWidget(this);
    auto *backgroundImageLayout = new QHBoxLayout(backgroundImageRow);
    backgroundImageLayout->setContentsMargins(0, 0, 0, 0);
    backgroundImageLayout->addWidget(backgroundImagePathEdit_, 1);
    backgroundImageLayout->addWidget(browseBackgroundImageButton);
    backgroundImageLayout->addWidget(clearBackgroundImageButton);
    backgroundImageModeCombo_ = new QComboBox(this);
    backgroundImageModeCombo_->addItem(tr("Original size"),
        static_cast<int>(TerminalProfile::BackgroundImageMode::None));
    backgroundImageModeCombo_->addItem(tr("Stretch"),
        static_cast<int>(TerminalProfile::BackgroundImageMode::Stretch));
    backgroundImageModeCombo_->addItem(tr("Zoom"),
        static_cast<int>(TerminalProfile::BackgroundImageMode::Zoom));
    backgroundImageModeCombo_->addItem(tr("Fit"),
        static_cast<int>(TerminalProfile::BackgroundImageMode::Fit));
    backgroundImageModeCombo_->addItem(tr("Center"),
        static_cast<int>(TerminalProfile::BackgroundImageMode::Center));
    backgroundImagePreviewLabel_ = new QLabel(tr("No background image selected"), this);
    backgroundImagePreviewLabel_->setFrameShape(QFrame::StyledPanel);
    backgroundImagePreviewLabel_->setAlignment(Qt::AlignCenter);
    backgroundImagePreviewLabel_->setMinimumHeight(fontMetrics().height() * 6);
    backgroundImagePreviewLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    fontFamilyCombo_ = new QFontComboBox(this);
    fontFamilyCombo_->setFontFilters(QFontComboBox::MonospacedFonts);
    fontPreviewLabel_ = new QLabel(tr("Aa Bb 0123  <> [] {}"), this);
    fontPreviewLabel_->setMinimumHeight(34);
    fontPreviewLabel_->setFrameShape(QFrame::StyledPanel);
    fontSizeSpin_ = new QSpinBox(this);
    fontSizeSpin_->setRange(6, 48);

    historyModeCombo_ = new QComboBox(this);
    historyModeCombo_->addItem(tr("Unlimited"), -1);
    historyModeCombo_->addItem(tr("Limited"), 1);
    historyModeCombo_->addItem(tr("Disabled"), 0);
    historyLinesSpin_ = new QSpinBox(this);
    historyLinesSpin_->setRange(1, 1000000);
    historyLinesSpin_->setSingleStep(1000);

    inheritGlobalTabTitleSettingsCheck_ = new QCheckBox(
        tr("Inherit global tab title settings"), this);
    inheritGlobalTabTitleSettingsCheck_->setChecked(true);
    tabTitleSettingsWidget_ = new TabTitleSettingsWidget(this);
    auto *tabAppearanceGroup = new QGroupBox(tr("Tab appearance"), this);
    auto *tabAppearanceLayout = new QVBoxLayout(tabAppearanceGroup);
    tabAppearanceLayout->addWidget(inheritGlobalTabTitleSettingsCheck_);
    tabAppearanceLayout->addWidget(tabTitleSettingsWidget_);

    auto *form = new QFormLayout;
    form->addRow(tr("Profile name"), nameEdit_);
    form->addRow(tr("Shell executable"), shellEdit_);
    form->addRow(tr("Shell arguments"), argumentsEdit_);
    form->addRow(tr("Working directory"), workingDirectoryEdit_);
    form->addRow(tr("Environment overrides"), environmentEdit_);
    form->addRow(tr("Color scheme"), colorSchemeRow);
    form->addRow(tr("Scheme preview"), colorSchemePreview_);
    form->addRow(tr("Background image"), backgroundImageRow);
    form->addRow(tr("Image mode"), backgroundImageModeCombo_);
    form->addRow(tr("Image preview"), backgroundImagePreviewLabel_);
    form->addRow(tr("Font family"), fontFamilyCombo_);
    form->addRow(tr("Font preview"), fontPreviewLabel_);
    form->addRow(tr("Font size"), fontSizeSpin_);
    form->addRow(tr("Scrollback"), historyModeCombo_);
    form->addRow(tr("Maximum lines"), historyLinesSpin_);
    form->addRow(tabAppearanceGroup);

    auto *formWidget = new QWidget(this);
    formWidget->setLayout(form);

    auto *formScrollArea = new QScrollArea(this);
    formScrollArea->setFrameShape(QFrame::NoFrame);
    formScrollArea->setWidgetResizable(true);
    formScrollArea->setWidget(formWidget);

    auto *contentLayout = new QHBoxLayout;
    contentLayout->addLayout(listLayout, 1);
    contentLayout->addWidget(formScrollArea, 2);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                           this);
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->addLayout(contentLayout);
    mainLayout->addWidget(buttonBox);

    for (const TerminalProfile &profile : profiles_) {
        profileList_->addItem(profile.name);
    }
    if (profiles_.isEmpty()) {
        profiles_.append(TerminalProfile::defaultProfile());
        profileList_->addItem(profiles_.constFirst().name);
    }

    connect(profileList_, &QListWidget::currentRowChanged,
            this, &ProfileDialog::handleProfileSelection);
    connect(addButton, &QPushButton::clicked, this, &ProfileDialog::addProfile);
    connect(removeButton, &QPushButton::clicked, this, &ProfileDialog::removeProfile);
    connect(importColorSchemeButton_, &QPushButton::clicked,
            this, &ProfileDialog::importColorScheme);
    connect(browseBackgroundImageButton, &QPushButton::clicked,
            this, &ProfileDialog::browseBackgroundImage);
    connect(clearBackgroundImageButton, &QPushButton::clicked,
            this, &ProfileDialog::clearBackgroundImage);
    connect(backgroundImagePathEdit_, &QLineEdit::textChanged,
            this, &ProfileDialog::updateBackgroundImagePreview);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &ProfileDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &ProfileDialog::reject);
    connect(historyModeCombo_, &QComboBox::currentIndexChanged,
            this, [this] { updateHistoryControls(); });
    connect(fontFamilyCombo_, &QFontComboBox::currentFontChanged,
            this, [this] { updateFontPreview(); });
    connect(fontSizeSpin_, &QSpinBox::valueChanged,
            this, [this] { updateFontPreview(); });
    connect(colorSchemeCombo_, &QComboBox::currentTextChanged,
            this, [this] { updateColorSchemePreview(); });
    connect(inheritGlobalTabTitleSettingsCheck_, &QCheckBox::toggled,
            this, [this](bool inherit) { tabTitleSettingsWidget_->setEnabled(!inherit); });

    refreshColorSchemeChoices();
    updateHistoryControls();
    updateFontPreview();
    profileList_->setCurrentRow(0);
}

QList<TerminalProfile> ProfileDialog::profiles() const
{
    return profiles_;
}

void ProfileDialog::handleProfileSelection(int row)
{
    if (currentProfileIndex_ >= 0) {
        saveCurrentProfile();
    }
    loadProfile(row);
}

void ProfileDialog::addProfile()
{
    if (currentProfileIndex_ >= 0) {
        saveCurrentProfile();
    }

    TerminalProfile profile = TerminalProfile::defaultProfile();
    profile.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    profile.name = tr("New profile %1").arg(profiles_.size() + 1);
    profiles_.append(profile);
    profileList_->addItem(profile.name);
    profileList_->setCurrentRow(profiles_.size() - 1);
}

void ProfileDialog::removeProfile()
{
    const int row = profileList_->currentRow();
    if (row < 0 || profiles_.size() <= 1) {
        QMessageBox::information(this, tr("Terminal profiles"),
                                 tr("At least one profile must remain."));
        return;
    }

    saveCurrentProfile();
    currentProfileIndex_ = -1;
    {
        const QSignalBlocker blocker(profileList_);
        profiles_.removeAt(row);
        delete profileList_->takeItem(row);
    }
    profileList_->setCurrentRow(qMin(row, profiles_.size() - 1));
}

void ProfileDialog::importColorScheme()
{
    const QString sourcePath = QFileDialog::getOpenFileName(
        this,
        tr("Import Konsole color scheme"),
        QString(),
        tr("Konsole color schemes (*.colorscheme)"));
    if (sourcePath.isEmpty()) {
        return;
    }

    QString importedPath;
    QString error;
    if (!ColorSchemeCatalog::importColorScheme(sourcePath,
                                               ColorSchemeCatalog::userColorSchemeDirectory(),
                                               &importedPath,
                                               &error)) {
        QMessageBox::warning(this, tr("Cannot import color scheme"), error);
        return;
    }

    refreshColorSchemeChoices(importedPath);
}

bool ProfileDialog::saveCurrentProfile()
{
    if (currentProfileIndex_ < 0 || currentProfileIndex_ >= profiles_.size()) {
        return false;
    }

    TerminalProfile &profile = profiles_[currentProfileIndex_];
    profile.name = nameEdit_->text().trimmed();
    profile.shellProgram = shellEdit_->text().trimmed();
    profile.arguments = CommandLineText::parse(argumentsEdit_->text());
    profile.workingDirectory = workingDirectoryEdit_->text().trimmed();
    profile.environment.clear();
    for (const QString &line : environmentEdit_->toPlainText().split(QLatin1Char('\n'),
                                                                      Qt::SkipEmptyParts)) {
        const QString entry = line.trimmed();
        if (!entry.isEmpty()) {
            profile.environment.append(entry);
        }
    }
    profile.colorScheme = currentColorSchemeReference();
    profile.backgroundImagePath = backgroundImagePathEdit_->text().trimmed();
    profile.backgroundImageMode = static_cast<TerminalProfile::BackgroundImageMode>(
        backgroundImageModeCombo_->currentData().toInt());
    profile.fontFamily = fontFamilyCombo_->currentFont().family();
    profile.fontPointSize = fontSizeSpin_->value();
    const int historyMode = historyModeCombo_->currentData().toInt();
    profile.historyLines = historyMode == 1 ? historyLinesSpin_->value() : historyMode;
    profile.inheritGlobalTabTitleSettings = inheritGlobalTabTitleSettingsCheck_->isChecked();
    profile.tabTitleSettings = tabTitleSettingsWidget_->settings();

    if (QListWidgetItem *item = profileList_->item(currentProfileIndex_)) {
        item->setText(profile.name.isEmpty() ? tr("(unnamed profile)") : profile.name);
    }
    return true;
}

void ProfileDialog::loadProfile(int row)
{
    currentProfileIndex_ = row;
    if (row < 0 || row >= profiles_.size()) {
        return;
    }

    const TerminalProfile &profile = profiles_.at(row);
    nameEdit_->setText(profile.name);
    inheritGlobalTabTitleSettingsCheck_->setChecked(profile.inheritGlobalTabTitleSettings);
    tabTitleSettingsWidget_->setSettings(profile.tabTitleSettings);
    tabTitleSettingsWidget_->setEnabled(!profile.inheritGlobalTabTitleSettings);
    shellEdit_->setText(profile.shellProgram);
    argumentsEdit_->setText(CommandLineText::format(profile.arguments));
    workingDirectoryEdit_->setText(profile.workingDirectory);
    environmentEdit_->setPlainText(profile.environment.join(QLatin1Char('\n')));
    backgroundImagePathEdit_->setText(profile.backgroundImagePath);
    const int backgroundModeIndex = backgroundImageModeCombo_->findData(
        static_cast<int>(profile.backgroundImageMode));
    backgroundImageModeCombo_->setCurrentIndex(backgroundModeIndex >= 0 ? backgroundModeIndex
                                                                         : backgroundImageModeCombo_->findData(static_cast<int>(
                                                                             TerminalProfile::BackgroundImageMode::Zoom)));

    const int schemeIndex = colorSchemeCombo_->findData(profile.colorScheme);
    if (profile.colorScheme.isEmpty()) {
        colorSchemeCombo_->setCurrentIndex(0);
    } else if (schemeIndex >= 0) {
        colorSchemeCombo_->setCurrentIndex(schemeIndex);
    } else {
        const int textIndex = colorSchemeCombo_->findText(profile.colorScheme,
                                                           Qt::MatchFixedString);
        if (textIndex >= 0) {
            colorSchemeCombo_->setCurrentIndex(textIndex);
        } else {
            colorSchemeCombo_->setEditText(profile.colorScheme);
        }
    }

    const QFont storedFont(profile.fontFamily.isEmpty() ? QStringLiteral("Monospace")
                                                        : profile.fontFamily);
    fontFamilyCombo_->setCurrentFont(storedFont);
    fontSizeSpin_->setValue(profile.fontPointSize);
    if (profile.historyLines == -1) {
        historyModeCombo_->setCurrentIndex(historyModeCombo_->findData(-1));
    } else if (profile.historyLines == 0) {
        historyModeCombo_->setCurrentIndex(historyModeCombo_->findData(0));
    } else {
        historyModeCombo_->setCurrentIndex(historyModeCombo_->findData(1));
        historyLinesSpin_->setValue(profile.historyLines);
    }
    updateHistoryControls();
    updateFontPreview();
    updateColorSchemePreview();
    updateBackgroundImagePreview();
}

void ProfileDialog::browseBackgroundImage()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose terminal background image"),
        backgroundImagePathEdit_->text(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff);;All files (*)"));
    if (!path.isEmpty()) {
        backgroundImagePathEdit_->setText(path);
    }
}

void ProfileDialog::clearBackgroundImage()
{
    backgroundImagePathEdit_->clear();
}

void ProfileDialog::updateBackgroundImagePreview()
{
    const QString path = backgroundImagePathEdit_->text().trimmed();
    if (path.isEmpty()) {
        backgroundImagePreviewLabel_->setPixmap(QPixmap());
        backgroundImagePreviewLabel_->setText(tr("No background image selected"));
        return;
    }

    QImageReader reader(path);
    const QImage image = reader.read();
    if (image.isNull()) {
        backgroundImagePreviewLabel_->setPixmap(QPixmap());
        backgroundImagePreviewLabel_->setText(tr("Image unavailable: %1").arg(reader.errorString()));
        return;
    }

    backgroundImagePreviewLabel_->setText(QString());
    QSize previewSize = backgroundImagePreviewLabel_->contentsRect().size();
    if (!previewSize.isValid() || previewSize.isEmpty()) {
        previewSize = QSize(image.width(), image.height());
    }
    backgroundImagePreviewLabel_->setPixmap(QPixmap::fromImage(image).scaled(
        previewSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void ProfileDialog::updateHistoryControls()
{
    historyLinesSpin_->setEnabled(historyModeCombo_->currentData().toInt() == 1);
}

void ProfileDialog::updateFontPreview()
{
    QFont previewFont = fontFamilyCombo_->currentFont();
    previewFont.setPointSize(fontSizeSpin_->value());
    fontPreviewLabel_->setFont(previewFont);
}

void ProfileDialog::refreshColorSchemeChoices(const QString &preferredReference)
{
    const QString previousReference = preferredReference.isEmpty()
        ? currentColorSchemeReference() : preferredReference;
    const QString previousText = colorSchemeCombo_->currentText();
    const QSignalBlocker blocker(colorSchemeCombo_);

    colorSchemeCombo_->clear();
    colorSchemeCombo_->addItem(tr("System theme (Qt palette)"), QString());
    colorSchemeCombo_->addItem(tr("QTermWidget default"),
                               ColorSchemeCatalog::qtermWidgetDefaultReference());
    for (const ColorSchemeInfo &scheme : ColorSchemeCatalog::availableSchemes()) {
        const int index = colorSchemeCombo_->count();
        colorSchemeCombo_->addItem(scheme.name, scheme.reference);
        if (!scheme.description.isEmpty()) {
            colorSchemeCombo_->setItemData(index, scheme.description + QStringLiteral("\n")
                                                   + scheme.path, Qt::ToolTipRole);
        } else if (!scheme.path.isEmpty()) {
            colorSchemeCombo_->setItemData(index, scheme.path, Qt::ToolTipRole);
        }
    }

    int index = colorSchemeCombo_->findData(previousReference);
    if (index < 0 && !previousReference.isEmpty()) {
        index = colorSchemeCombo_->findText(previousReference, Qt::MatchFixedString);
    }
    if (index >= 0) {
        colorSchemeCombo_->setCurrentIndex(index);
    } else if (!previousReference.isEmpty()) {
        const QString editText = preferredReference.isEmpty() && !previousText.isEmpty()
            ? previousText : previousReference;
        colorSchemeCombo_->setEditText(editText);
    } else {
        colorSchemeCombo_->setCurrentIndex(0);
    }

    updateColorSchemePreview();
}

void ProfileDialog::updateColorSchemePreview()
{
    ColorSchemePreviewData preview;
    QString error;
    const QString reference = currentColorSchemeReference();
    if (ColorSchemeCatalog::previewForReference(reference, &preview, &error)) {
        colorSchemePreview_->setPreview(preview);
    } else {
        colorSchemePreview_->setUnavailable(error);
    }
}

QString ProfileDialog::currentColorSchemeReference() const
{
    const int index = colorSchemeCombo_->currentIndex();
    if (index >= 0 && colorSchemeCombo_->currentText() == colorSchemeCombo_->itemText(index)) {
        return colorSchemeCombo_->itemData(index).toString();
    }
    return colorSchemeCombo_->currentText().trimmed();
}

void ProfileDialog::accept()
{
    saveCurrentProfile();
    for (const TerminalProfile &profile : profiles_) {
        QString error;
        if (!profile.isValid(&error)) {
            QMessageBox::warning(this, tr("Invalid profile"),
                                 tr("Profile '%1': %2").arg(profile.name, error));
            return;
        }
    }
    QDialog::accept();
}
