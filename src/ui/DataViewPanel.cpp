#include "ui/DataViewPanel.h"

#include <QApplication>
#include <QFont>
#include <QIntValidator>
#include <QPalette>
#include <QStyleHints>

#include "ui_DataViewPanel.h"

DataViewPanel::DataViewPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::DataViewPanel) {
    ui->setupUi(this);

    ui->chooseBodyMenu->addItems({
        QStringLiteral("身体"),
        QStringLiteral("右手"),
        QStringLiteral("左手"),
        QStringLiteral("全身"),
    });
    ui->chooseBodyMenu->setCurrentIndex(3);

    ui->chooseDataMenu->addItems({
        QStringLiteral("力速度"),
        QStringLiteral("角速度"),
        QStringLiteral("磁感应"),
        QStringLiteral("四元数"),
        QStringLiteral("时间"),
    });
    ui->chooseDataMenu->setCurrentIndex(0);

    ui->plotLenEdit->setValidator(new QIntValidator(1, 1000000, ui->plotLenEdit));

    const bool isDark =
        (qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark) ||
        (qApp->palette().color(QPalette::Window).lightness() < 128);
    QPalette warnPal = ui->lenWarningLabel->palette();
    warnPal.setColor(QPalette::WindowText,
                     isDark ? QColor(0xFF, 0x6B, 0x6B) : QColor(0xCC, 0x00, 0x00));
    ui->lenWarningLabel->setPalette(warnPal);
    QFont warnFont = ui->lenWarningLabel->font();
    warnFont.setBold(true);
    ui->lenWarningLabel->setFont(warnFont);

    connect(ui->startButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("开始"));
    });
    connect(ui->endButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("结束"));
    });
    connect(ui->clearPlotButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("清除"));
    });
    connect(ui->pauseDataButton, &QPushButton::toggled, this, [this](bool checked) {
        ui->pauseDataButton->setText(checked ? QStringLiteral("继续") : QStringLiteral("暂停"));
        emit actionTriggered(checked ? QStringLiteral("暂停") : QStringLiteral("继续"));
    });
    connect(ui->saveDataButton, &QPushButton::toggled, this, [this](bool checked) {
        ui->saveDataButton->setText(checked ? QStringLiteral("结束收集") : QStringLiteral("开始收集"));
        emit actionTriggered(checked ? QStringLiteral("开始收集") : QStringLiteral("结束收集"));
    });
    connect(ui->calErrButton, &QPushButton::clicked, this, [this]() {
        emit actionTriggered(QStringLiteral("计算误差"));
    });
}

DataViewPanel::~DataViewPanel() {
    delete ui;
}
