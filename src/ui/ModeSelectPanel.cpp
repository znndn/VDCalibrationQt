#include "ui/ModeSelectPanel.h"

#include "ui_ModeSelectPanel.h"

ModeSelectPanel::ModeSelectPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::ModeSelectPanel) {
    ui->setupUi(this);

    setPrivilegeLevel(vd::PrivilegeLevel::Normal);

    connect(ui->dataBeforeButton, &QPushButton::clicked, this, [this]() {
        emit modeViewRequested(vd::ViewState::DataView, QStringLiteral("校准前"));
    });
    connect(ui->dataAfterButton, &QPushButton::clicked, this, [this]() {
        emit modeViewRequested(vd::ViewState::DataView, QStringLiteral("校准后"));
    });
    connect(ui->dataQuaRawTimeButton, &QPushButton::clicked, this, [this]() {
        emit modeViewRequested(vd::ViewState::DataView, QStringLiteral("QuaRawTime"));
    });
    connect(ui->firstCalibrationButton, &QPushButton::clicked, this, [this]() {
        emit modeViewRequested(vd::ViewState::Calibration, QStringLiteral("出厂校准"));
    });
    connect(ui->dataDetectButton, &QPushButton::clicked, this, [this]() {
        emit modeViewRequested(vd::ViewState::AbnormalDetect, QStringLiteral("设备检测"));
    });
    connect(ui->verReadButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("版本读取"));
    });
}

ModeSelectPanel::~ModeSelectPanel() {
    delete ui;
}

void ModeSelectPanel::setPrivilegeLevel(vd::PrivilegeLevel level) {
    const bool isAdminOrAbove =
        (level == vd::PrivilegeLevel::Admin || level == vd::PrivilegeLevel::Factory);
    const bool isFactory = (level == vd::PrivilegeLevel::Factory);

    // Matches VDCalibrationTools.m Loginpushbutton_Callback visibility tiers.
    ui->dataDetectButton->setVisible(true);
    ui->dataAfterButton->setVisible(isAdminOrAbove);
    ui->verReadButton->setVisible(isAdminOrAbove);
    ui->dataBeforeButton->setVisible(isFactory);
    ui->dataQuaRawTimeButton->setVisible(isFactory);
    ui->firstCalibrationButton->setVisible(isFactory);
}
