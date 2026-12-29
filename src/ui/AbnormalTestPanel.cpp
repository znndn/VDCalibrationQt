#include "ui/AbnormalTestPanel.h"

#include "ui_AbnormalTestPanel.h"

AbnormalTestPanel::AbnormalTestPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::AbnormalTestPanel) {
    ui->setupUi(this);

    // Match MATLAB standalone radiobutton toggle behavior.
    ui->noPlotRadio->setAutoExclusive(false);

    connect(ui->startDetectButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("基础检测"));
    });
    connect(ui->cancelSecButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("取消"));
    });
    connect(ui->statusPropertyButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("静态性能"));
    });
    connect(ui->dynamicPropertyButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("动态性能"));
    });
    connect(ui->accRepairButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("力速度修复"));
    });
    connect(ui->magRepairButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("磁感应修复"));
    });
    connect(ui->gyrRepairButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("角速度修复"));
    });
    connect(ui->calibraModeToggleButton, &QPushButton::toggled, this, [this](bool checked) {
        ui->calibraModeToggleButton->setText(
            checked ? QStringLiteral("体操校准") : QStringLiteral("盒子校准"));
        emit actionTriggered(checked ? QStringLiteral("切换至体操校准") : QStringLiteral("切换至盒子校准"));
    });
}

AbnormalTestPanel::~AbnormalTestPanel() {
    delete ui;
}
