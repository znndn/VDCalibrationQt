#include "ui/DeviceConnectionPanel.h"

#include "ui_DeviceConnectionPanel.h"

DeviceConnectionPanel::DeviceConnectionPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::DeviceConnectionPanel) {
    ui->setupUi(this);

    ui->chooseSuitTypeMenu->addItems(vd::suitTypeDisplayNames());
    ui->chooseSuitTypeMenu->setCurrentIndex(static_cast<int>(vd::SuitType::VDSuitFull));

    ui->comMenu->addItem(QStringLiteral("无可用串口"));

    connect(ui->chooseSuitTypeMenu, &QComboBox::currentIndexChanged, this, [this](int index) {
        emit suitTypeChanged(static_cast<vd::SuitType>(index));
    });
    connect(ui->comSearchButton, &QPushButton::clicked, this, &DeviceConnectionPanel::searchRequested);
    connect(ui->comConnectButton, &QPushButton::clicked, this, &DeviceConnectionPanel::connectRequested);
    connect(ui->comDisconnectButton, &QPushButton::clicked, this, &DeviceConnectionPanel::disconnectRequested);
}

DeviceConnectionPanel::~DeviceConnectionPanel() {
    delete ui;
}

vd::SuitType DeviceConnectionPanel::currentSuitType() const {
    return static_cast<vd::SuitType>(ui->chooseSuitTypeMenu->currentIndex());
}
