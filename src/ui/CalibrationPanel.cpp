#include "ui/CalibrationPanel.h"

#include <QIntValidator>

#include "ui_CalibrationPanel.h"

CalibrationPanel::CalibrationPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::CalibrationPanel) {
    ui->setupUi(this);

    ui->motorSpeedCombo->addItems({
        QStringLiteral("8000"),
        QStringLiteral("24000"),
        QStringLiteral("36000"),
        QStringLiteral("静止校准"),
    });
    ui->motorSpeedCombo->setCurrentIndex(0);

    ui->motorIdEdit->setValidator(new QIntValidator(0, 9999, ui->motorIdEdit));
    ui->circlesNumEdit->setValidator(new QIntValidator(1, 10000, ui->circlesNumEdit));

    connect(ui->accButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("收集数据：力速度"));
    });
    connect(ui->gyrButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("收集数据：角速度"));
    });
    connect(ui->magButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("收集数据：磁感应"));
    });
    connect(ui->stopDataButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("完成"));
    });
    connect(ui->cancelDataButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("取消"));
    });
    connect(ui->readCalibrationButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("读取参数"));
    });
    connect(ui->writeCalibrationButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("写入参数"));
    });
    connect(ui->motorCollectionButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("电机采集"));
    });
    connect(ui->motorStopButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("结束采集"));
    });
    connect(ui->readMotorParamButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("读取电机参数"));
    });
    connect(ui->resetButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("Reset（危险按钮）"));
    });
}

CalibrationPanel::~CalibrationPanel() {
    delete ui;
}
