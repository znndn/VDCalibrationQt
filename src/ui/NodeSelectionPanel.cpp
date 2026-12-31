#include "ui/NodeSelectionPanel.h"

#include <QPalette>

#include "ui_NodeSelectionPanel.h"

NodeSelectionPanel::NodeSelectionPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::NodeSelectionPanel) {
    ui->setupUi(this);

    // Keep selected nodes visibly highlighted even when the list widget loses focus.
    QPalette listPal = ui->chooseNodeListWidget->palette();
    listPal.setColor(QPalette::Inactive, QPalette::Highlight,
                     listPal.color(QPalette::Active, QPalette::Highlight));
    listPal.setColor(QPalette::Inactive, QPalette::HighlightedText,
                     listPal.color(QPalette::Active, QPalette::HighlightedText));
    ui->chooseNodeListWidget->setPalette(listPal);

    ui->axes1Placeholder->setPlaceholderText(QStringLiteral("等待节点数据"));
    setSuitType(vd::SuitType::VDSuitFull);
    connect(ui->axes1Placeholder, &PlaceholderCanvas::nodeClicked, this, [this](int nodeId) {
        for (int i = 0; i < ui->chooseNodeListWidget->count(); ++i) {
            auto* item = ui->chooseNodeListWidget->item(i);
            if (item->text().section(QLatin1Char(' '), 0, 0).toInt() == nodeId) {
                item->setSelected(!item->isSelected());
                break;
            }
        }
    });

    connect(ui->chooseAllButton, &QPushButton::clicked, this, [this]() {
        selectAll();
        emit actionTriggered(QStringLiteral("全选节点"));
    });
    connect(ui->cancelButton, &QPushButton::clicked, this, [this]() {
        clearSelectionToFirst();
        emit actionTriggered(QStringLiteral("取消节点选择（仅保留首节点）"));
    });
}

NodeSelectionPanel::~NodeSelectionPanel() {
    delete ui;
}

void NodeSelectionPanel::setSuitType(vd::SuitType suit) {
    ui->chooseNodeListWidget->clear();
    const QStringList nodes = vd::mockBodyNodeList(suit);
    ui->chooseNodeListWidget->addItems(nodes);
    selectAll();
}

void NodeSelectionPanel::selectAll() {
    ui->chooseNodeListWidget->selectAll();
}

void NodeSelectionPanel::clearSelectionToFirst() {
    ui->chooseNodeListWidget->clearSelection();
    if (ui->chooseNodeListWidget->count() > 0) {
        ui->chooseNodeListWidget->item(0)->setSelected(true);
    }
}
