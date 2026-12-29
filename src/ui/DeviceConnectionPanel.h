#pragma once

#include <QWidget>

#include "core/UiTypes.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class DeviceConnectionPanel;
}
QT_END_NAMESPACE

class DeviceConnectionPanel : public QWidget {
    Q_OBJECT

public:
    explicit DeviceConnectionPanel(QWidget* parent = nullptr);
    ~DeviceConnectionPanel() override;

    vd::SuitType currentSuitType() const;

signals:
    void suitTypeChanged(vd::SuitType suit);
    void searchRequested();
    void connectRequested();
    void disconnectRequested();

private:
    Ui::DeviceConnectionPanel* ui = nullptr;
};
