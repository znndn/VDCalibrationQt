#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class AbnormalTestPanel;
}
QT_END_NAMESPACE

class AbnormalTestPanel : public QWidget {
    Q_OBJECT

public:
    explicit AbnormalTestPanel(QWidget* parent = nullptr);
    ~AbnormalTestPanel() override;

signals:
    void actionTriggered(const QString& actionName);

private:
    Ui::AbnormalTestPanel* ui = nullptr;
};
