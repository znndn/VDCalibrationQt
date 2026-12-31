#pragma once

#include <QMainWindow>
#include <QVector>

#include "core/UiTypes.h"
#include "ui/ResultViewAdapter.h"

class QAction;
class QLabel;
class QSplitter;
class QTableWidget;
class QTabWidget;
class QWidget;
class Workbench;

namespace vd::ui {
class FigureGridWidget;
}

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
    bool replayTest(const QString& path, const QString& dir);
    void setPrivilegeLevel(vd::PrivilegeLevel level);
    void setCalibrationCanvasVisible(bool visible);
    void setInfoState(const QString& text, const QString& state = QString());
    void setResultBundle(const vd::ui::ResultBundle& bundle, bool showTabs);
    void clearResultBundle();

private:
    friend class Workbench;
    Workbench* bench = nullptr;
    void setupPreviewMenu();
    void setupStatusWorkspace();
    void appendTipLog(const QString& message);
    void handleAction(const QString& actionName);

    Ui::MainWindow* ui = nullptr;
    vd::ViewState m_viewState = vd::ViewState::Disconnected;
    vd::PrivilegeLevel m_privilegeLevel = vd::PrivilegeLevel::Normal;

    QWidget* m_statusPage = nullptr;
    QWidget* m_gateBar = nullptr;
    QSplitter* m_statusSplitter = nullptr;
    QTabWidget* m_resultTabs = nullptr;
    QTableWidget* m_paramTable = nullptr;
    QVector<vd::ui::FigureGridWidget*> m_figureGrids;

    QAction* m_actDisconnected = nullptr;
    QAction* m_actConnected = nullptr;
    QAction* m_actDataView = nullptr;
    QAction* m_actCalibration = nullptr;
    QAction* m_actAbnormal = nullptr;
    QAction* m_actPrivNormal = nullptr;
    QAction* m_actPrivAdmin = nullptr;
    QAction* m_actPrivFactory = nullptr;
};
