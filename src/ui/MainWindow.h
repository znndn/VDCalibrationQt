#pragma once

#include <QMainWindow>

#include "core/UiTypes.h"

class QAction;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void setViewState(vd::ViewState state);
    void setPrivilegeLevel(vd::PrivilegeLevel level);
    void setCalibrationCanvasVisible(bool visible);

private:
    void setupPreviewMenu();
    void appendTipLog(const QString& message);
    void appendPlaceholderAction(const QString& actionName);

    Ui::MainWindow* ui = nullptr;
    vd::ViewState m_viewState = vd::ViewState::Disconnected;
    vd::PrivilegeLevel m_privilegeLevel = vd::PrivilegeLevel::Normal;

    QAction* m_actDisconnected = nullptr;
    QAction* m_actConnected = nullptr;
    QAction* m_actDataView = nullptr;
    QAction* m_actCalibration = nullptr;
    QAction* m_actAbnormal = nullptr;
    QAction* m_actPrivNormal = nullptr;
    QAction* m_actPrivAdmin = nullptr;
    QAction* m_actPrivFactory = nullptr;
};
