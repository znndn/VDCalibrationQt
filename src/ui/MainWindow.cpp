#include "ui/MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDateTime>
#include <QFont>
#include <QMenu>
#include <QPalette>
#include <QStyleHints>

#include "ui_MainWindow.h"

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);

    // Subtle native palette/font tweaks (zero QSS) with dark/light contrast safety.
    const QPalette basePal = qApp->palette();
    const bool isDark =
        (qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark) ||
        (basePal.color(QPalette::Window).lightness() < 128);

    QPalette outerPal = basePal;
    outerPal.setColor(QPalette::WindowText,
                      isDark ? QColor(0x66, 0xA3, 0xFF) : QColor(0x00, 0x33, 0xCC));
    ui->outerFrameBox->setPalette(outerPal);
    QFont outerFont = ui->outerFrameBox->font();
    outerFont.setPointSize(12);
    outerFont.setBold(true);
    ui->outerFrameBox->setFont(outerFont);

    // Explicitly resolve WindowText on mainSplitter so outerFrameBox's blue title does not cascade.
    QPalette contentPal = basePal;
    contentPal.setColor(QPalette::WindowText, basePal.color(QPalette::WindowText));
    ui->mainSplitter->setPalette(contentPal);
    QFont normalContentFont;
    normalContentFont.setPointSize(9);
    normalContentFont.setBold(false);
    ui->mainSplitter->setFont(normalContentFont);

    QFont boldFont = ui->infoTextLabel->font();
    boldFont.setBold(true);
    ui->infoTextLabel->setFont(boldFont);
    ui->tipTitleLabel->setFont(boldFont);

    QFont tipFont = ui->tipEdit->font();
    tipFont.setBold(true);
    ui->tipEdit->setFont(tipFont);

    ui->axes2Placeholder->setPlaceholderText(
        QStringLiteral("曲线与校准状态图占位区 (axes2)\n暂不绘制"));
    ui->disconnectedPlaceholder->setPlaceholderText(
        QStringLiteral("未连接设备\n可通过顶部「预览」菜单切换界面状态"));

    ui->mainSplitter->setStretchFactor(0, 0);
    ui->mainSplitter->setStretchFactor(1, 1);
    ui->mainSplitter->setSizes({260, 1160});

    ui->contentSplitter->setStretchFactor(0, 3);
    ui->contentSplitter->setStretchFactor(1, 1);
    ui->contentSplitter->setSizes({860, 290});

    setupPreviewMenu();

    // Left panel wiring.
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::suitTypeChanged, this,
            [this](vd::SuitType suit) {
                ui->nodeSelectionPanel->setSuitType(suit);
                appendPlaceholderAction(
                    QStringLiteral("切换设备类型：%1")
                        .arg(vd::suitTypeDisplayNames().value(static_cast<int>(suit))));
            });
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::searchRequested, this,
            [this]() { appendPlaceholderAction(QStringLiteral("搜索串口")); });
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::connectRequested, this,
            [this]() { appendPlaceholderAction(QStringLiteral("连接设备")); });
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::disconnectRequested, this,
            [this]() {
                setViewState(vd::ViewState::Disconnected);
                appendPlaceholderAction(QStringLiteral("断开连接"));
            });
    connect(ui->nodeSelectionPanel, &NodeSelectionPanel::actionTriggered, this,
            &MainWindow::appendPlaceholderAction);

    // Top bar wiring.
    connect(ui->adminLoginPanel, &AdminLoginPanel::loginRequested, this,
            [this]() { appendPlaceholderAction(QStringLiteral("开发者模式登录")); });
    connect(ui->modeSelectPanel, &ModeSelectPanel::modeViewRequested, this,
            [this](vd::ViewState state, const QString& label) {
                setViewState(state);
                appendPlaceholderAction(QStringLiteral("切换模式：%1").arg(label));
            });
    connect(ui->modeSelectPanel, &ModeSelectPanel::actionTriggered, this,
            &MainWindow::appendPlaceholderAction);
    connect(ui->dataViewPanel, &DataViewPanel::actionTriggered, this,
            &MainWindow::appendPlaceholderAction);
    connect(ui->calibrationPanel, &CalibrationPanel::actionTriggered, this,
            &MainWindow::appendPlaceholderAction);
    connect(ui->abnormalTestPanel, &AbnormalTestPanel::actionTriggered, this,
            &MainWindow::appendPlaceholderAction);

    // Middle bars & toolbar wiring.
    connect(ui->firstClearButton, &QPushButton::clicked, this, [this]() {
        ui->showEdit->clear();
        ui->infoTextLabel->clear();
    });
    connect(ui->secClearButton, &QPushButton::clicked, this, [this]() {
        ui->tipEdit->clear();
    });
    connect(ui->interfaceToggleButton, &QPushButton::toggled, this,
            [this](bool checked) { setCalibrationCanvasVisible(checked); });
    connect(ui->rotate3dAction, &QAction::toggled, this, [this](bool checked) {
        appendPlaceholderAction(checked ? QStringLiteral("开启三维旋转（占位）")
                                        : QStringLiteral("关闭三维旋转（占位）"));
    });

    // Default startup state matches original MATLAB app (disconnected).
    setPrivilegeLevel(vd::PrivilegeLevel::Normal);
    setViewState(vd::ViewState::Disconnected);
    setCalibrationCanvasVisible(false);
}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::setupPreviewMenu() {
    QMenu* previewMenu = ui->menubar->addMenu(QStringLiteral("预览"));

    auto* viewGroup = new QActionGroup(this);
    viewGroup->setExclusive(true);

    m_actDisconnected = previewMenu->addAction(QStringLiteral("未连接（默认启动态）"));
    m_actConnected = previewMenu->addAction(QStringLiteral("已连接"));
    m_actDataView = previewMenu->addAction(QStringLiteral("数据可视化（校准前/后/QuaRawTime）"));
    m_actCalibration = previewMenu->addAction(QStringLiteral("出厂校准"));
    m_actAbnormal = previewMenu->addAction(QStringLiteral("异常检测"));

    const QList<QPair<QAction*, vd::ViewState>> viewItems = {
        {m_actDisconnected, vd::ViewState::Disconnected},
        {m_actConnected, vd::ViewState::Connected},
        {m_actDataView, vd::ViewState::DataView},
        {m_actCalibration, vd::ViewState::Calibration},
        {m_actAbnormal, vd::ViewState::AbnormalDetect},
    };
    for (const auto& [action, state] : viewItems) {
        action->setCheckable(true);
        viewGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, state]() { setViewState(state); });
    }

    previewMenu->addSeparator();

    auto* privGroup = new QActionGroup(this);
    privGroup->setExclusive(true);

    m_actPrivNormal = previewMenu->addAction(QStringLiteral("权限：普通用户"));
    m_actPrivAdmin = previewMenu->addAction(QStringLiteral("权限：管理员"));
    m_actPrivFactory = previewMenu->addAction(QStringLiteral("权限：开发者（出厂模式）"));

    const QList<QPair<QAction*, vd::PrivilegeLevel>> privItems = {
        {m_actPrivNormal, vd::PrivilegeLevel::Normal},
        {m_actPrivAdmin, vd::PrivilegeLevel::Admin},
        {m_actPrivFactory, vd::PrivilegeLevel::Factory},
    };
    for (const auto& [action, level] : privItems) {
        action->setCheckable(true);
        privGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, level]() { setPrivilegeLevel(level); });
    }
}

void MainWindow::setViewState(vd::ViewState state) {
    m_viewState = state;
    const bool isConnected = (state != vd::ViewState::Disconnected);

    ui->nodeSelectionPanel->setVisible(isConnected);
    ui->leftBottomSpacer->changeSize(20, isConnected ? 0 : 20, QSizePolicy::Minimum,
                                     isConnected ? QSizePolicy::Fixed : QSizePolicy::Expanding);
    ui->leftSidebarLayout->invalidate();

    ui->rightStack->setCurrentWidget(isConnected ? ui->rightWorkspacePage : ui->disconnectedPlaceholder);

    switch (state) {
    case vd::ViewState::Disconnected:
        m_actDisconnected->setChecked(true);
        ui->topModeStack->setCurrentWidget(ui->emptyTopModePage);
        break;
    case vd::ViewState::Connected:
        m_actConnected->setChecked(true);
        // Matches COM_connect_button_Callback: abnormalTestuipane is shown after connect.
        ui->topModeStack->setCurrentWidget(ui->abnormalTestPanel);
        break;
    case vd::ViewState::DataView:
        m_actDataView->setChecked(true);
        ui->topModeStack->setCurrentWidget(ui->dataViewPanel);
        break;
    case vd::ViewState::Calibration:
        m_actCalibration->setChecked(true);
        ui->topModeStack->setCurrentWidget(ui->calibrationPanel);
        break;
    case vd::ViewState::AbnormalDetect:
        m_actAbnormal->setChecked(true);
        ui->topModeStack->setCurrentWidget(ui->abnormalTestPanel);
        break;
    }
}

void MainWindow::setPrivilegeLevel(vd::PrivilegeLevel level) {
    m_privilegeLevel = level;
    ui->modeSelectPanel->setPrivilegeLevel(level);

    switch (level) {
    case vd::PrivilegeLevel::Normal:
        m_actPrivNormal->setChecked(true);
        break;
    case vd::PrivilegeLevel::Admin:
        m_actPrivAdmin->setChecked(true);
        break;
    case vd::PrivilegeLevel::Factory:
        m_actPrivFactory->setChecked(true);
        break;
    }
}

void MainWindow::setCalibrationCanvasVisible(bool visible) {
    if (ui->interfaceToggleButton->isChecked() != visible) {
        ui->interfaceToggleButton->blockSignals(true);
        ui->interfaceToggleButton->setChecked(visible);
        ui->interfaceToggleButton->blockSignals(false);
    }
    ui->interfaceToggleButton->setText(
        visible ? QStringLiteral("校准界面") : QStringLiteral("状态界面"));
    ui->firstClearButton->setVisible(!visible);
    ui->centerStack->setCurrentWidget(visible ? static_cast<QWidget*>(ui->axes2Placeholder)
                                              : static_cast<QWidget*>(ui->showEdit));
}

void MainWindow::appendTipLog(const QString& message) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyy/MM/dd HH:mm:ss"));
    ui->tipEdit->appendPlainText(QStringLiteral("%1 %2").arg(ts, message));
}

void MainWindow::appendPlaceholderAction(const QString& actionName) {
    appendTipLog(QStringLiteral("[占位] 触发：%1").arg(actionName));
}
