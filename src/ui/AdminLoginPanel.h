#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class AdminLoginPanel;
}
QT_END_NAMESPACE

class AdminLoginPanel : public QWidget {
    Q_OBJECT

public:
    explicit AdminLoginPanel(QWidget* parent = nullptr);
    ~AdminLoginPanel() override;

signals:
    void loginRequested();

private:
    Ui::AdminLoginPanel* ui = nullptr;
};
