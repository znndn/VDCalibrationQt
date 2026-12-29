#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class DataViewPanel;
}
QT_END_NAMESPACE

class DataViewPanel : public QWidget {
    Q_OBJECT

public:
    explicit DataViewPanel(QWidget* parent = nullptr);
    ~DataViewPanel() override;

signals:
    void actionTriggered(const QString& actionName);

private:
    Ui::DataViewPanel* ui = nullptr;
};
