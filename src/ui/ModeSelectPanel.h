#pragma once

#include <QWidget>

#include "core/UiTypes.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class ModeSelectPanel;
}
QT_END_NAMESPACE

class ModeSelectPanel : public QWidget {
    Q_OBJECT

public:
    explicit ModeSelectPanel(QWidget* parent = nullptr);
    ~ModeSelectPanel() override;

    void setPrivilegeLevel(vd::PrivilegeLevel level);

signals:
    void modeViewRequested(vd::ViewState state, const QString& label);
    void actionTriggered(const QString& actionName);

private:
    Ui::ModeSelectPanel* ui = nullptr;
};
