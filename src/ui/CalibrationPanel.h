#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class CalibrationPanel;
}
QT_END_NAMESPACE

class CalibrationPanel : public QWidget {
    Q_OBJECT

public:
    explicit CalibrationPanel(QWidget* parent = nullptr);
    ~CalibrationPanel() override;

signals:
    void actionTriggered(const QString& actionName);

private:
    Ui::CalibrationPanel* ui = nullptr;
};
