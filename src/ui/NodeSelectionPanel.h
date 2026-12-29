#pragma once

#include <QWidget>

#include "core/UiTypes.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class NodeSelectionPanel;
}
QT_END_NAMESPACE

class NodeSelectionPanel : public QWidget {
    Q_OBJECT

public:
    explicit NodeSelectionPanel(QWidget* parent = nullptr);
    ~NodeSelectionPanel() override;

    void setSuitType(vd::SuitType suit);
    void selectAll();
    void clearSelectionToFirst();

signals:
    void actionTriggered(const QString& actionName);

private:
    Ui::NodeSelectionPanel* ui = nullptr;
};
