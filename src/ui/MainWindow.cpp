#include "ui/MainWindow.h"
#include "ui/FigureGridWidget.h"
#include "ui/Theme.h"
#include "ui/Workbench.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDateTime>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QSplitter>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBlock>
#include <QVBoxLayout>

#include "ui_MainWindow.h"

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);

    QFont boldFont = ui->infoTextLabel->font();
    boldFont.setBold(true);
    ui->infoTextLabel->setFont(boldFont);
    ui->tipTitleLabel->setFont(boldFont);

    QFont tipFont = ui->tipEdit->font();
    tipFont.setBold(true);
    ui->tipEdit->setFont(tipFont);

    QFont monoFont(QStringLiteral("Consolas"));
    if (!monoFont.exactMatch())
        monoFont = ui->showEdit->font();
    monoFont.setPointSize(9);
    ui->showEdit->setFont(monoFont);

    ui->rotate3dAction->setIcon(vd::ui::makeRotate3dIcon());
    ui->rotate3dAction->setToolTip(QStringLiteral("三维旋转（在 3D 散点/轨迹图中拖拽旋转）"));

    ui->axes2Placeholder->setPlaceholderText(QStringLiteral("请选择有效节点"));
    ui->disconnectedPlaceholder->setPlaceholderText(QString());
    ui->disconnectedPlaceholder->setWelcomeMode(true);

    ui->mainSplitter->setStretchFactor(0, 0);
    ui->mainSplitter->setStretchFactor(1, 1);
    ui->mainSplitter->setSizes({275, 1145});

    ui->contentSplitter->setStretchFactor(0, 4);
    ui->contentSplitter->setStretchFactor(1, 1);
    ui->contentSplitter->setSizes({890, 260});

    setupStatusWorkspace();
    setupPreviewMenu();
    bench = new Workbench(*this, *ui);

    // Left panel wiring.
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::suitTypeChanged, this,
            [this](vd::SuitType suit) {
                ui->nodeSelectionPanel->setSuitType(suit);
                handleAction(QStringLiteral("切换设备类型：%1")
                                 .arg(vd::suitTypeDisplayNames().value(static_cast<int>(suit))));
            });
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::searchRequested, this,
            [this]() { handleAction(QStringLiteral("搜索串口")); });
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::connectRequested, this,
            [this]() { handleAction(QStringLiteral("连接设备")); });
    connect(ui->deviceConnectionPanel, &DeviceConnectionPanel::disconnectRequested, this,
            [this]() { handleAction(QStringLiteral("断开连接")); });
    connect(ui->nodeSelectionPanel, &NodeSelectionPanel::actionTriggered, this,
            &MainWindow::handleAction);

    // Top bar wiring.
    connect(ui->adminLoginPanel, &AdminLoginPanel::loginRequested, this,
            [this]() { handleAction(QStringLiteral("开发者模式登录")); });
    connect(ui->modeSelectPanel, &ModeSelectPanel::modeViewRequested, this,
            [this](vd::ViewState state, const QString& label) {
                setViewState(state);
                handleAction(QStringLiteral("切换模式：%1").arg(label));
            });
    connect(ui->modeSelectPanel, &ModeSelectPanel::actionTriggered, this,
            &MainWindow::handleAction);
    connect(ui->dataViewPanel, &DataViewPanel::actionTriggered, this,
            &MainWindow::handleAction);
    connect(ui->calibrationPanel, &CalibrationPanel::actionTriggered, this,
            &MainWindow::handleAction);
    connect(ui->abnormalTestPanel, &AbnormalTestPanel::actionTriggered, this,
            &MainWindow::handleAction);

    // Middle bars & toolbar wiring.
    connect(ui->firstClearButton, &QPushButton::clicked, this, [this]() {
        ui->showEdit->clear();
        setInfoState(QString());
        clearResultBundle();
    });
    connect(ui->secClearButton, &QPushButton::clicked, this, [this]() {
        ui->tipEdit->clear();
    });
    connect(ui->interfaceToggleButton, &QPushButton::toggled, this,
            [this](bool checked) { setCalibrationCanvasVisible(checked); });
    connect(ui->rotate3dAction, &QAction::toggled, this, [this](bool enabled) {
        for (auto* grid : m_figureGrids)
            grid->setRotateEnabled(enabled);
    });

    // Default startup state matches original MATLAB app (disconnected).
    setPrivilegeLevel(vd::PrivilegeLevel::Normal);
    setViewState(vd::ViewState::Disconnected);
    setCalibrationCanvasVisible(false);
}

MainWindow::~MainWindow() {
    delete bench;
    delete ui;
}

void MainWindow::setupStatusWorkspace() {
    // Wrap showEdit inside a light status page alongside gate pills and MATLAB-equivalent figure tabs.
    // Preserves objectNames "showEdit" and "axes2Placeholder" for replay tests.
    m_statusPage = new QWidget(ui->centerStack);
    auto* pageLayout = new QVBoxLayout(m_statusPage);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(4);

    m_gateBar = new QWidget(m_statusPage);
    m_gateBar->setStyleSheet(QStringLiteral("background:#F7F8FA; border:1px solid #DCE0E5; border-radius:2px;"));
    auto* gateLayout = new QHBoxLayout(m_gateBar);
    gateLayout->setContentsMargins(6, 3, 6, 3);
    gateLayout->setSpacing(6);
    gateLayout->addStretch(1);
    m_gateBar->setVisible(false);
    pageLayout->addWidget(m_gateBar);

    m_statusSplitter = new QSplitter(Qt::Vertical, m_statusPage);
    m_statusSplitter->setChildrenCollapsible(false);

    ui->centerStack->removeWidget(ui->showEdit);
    m_statusSplitter->addWidget(ui->showEdit);
    ui->showEdit->show();

    m_resultTabs = new QTabWidget(m_statusSplitter);
    m_resultTabs->setDocumentMode(false);
    m_paramTable = new QTableWidget(m_resultTabs);
    // Motor and angle pages have no table. An unregistered child would cover the plot.
    m_paramTable->hide();
    m_paramTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_paramTable->setAlternatingRowColors(true);
    m_paramTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_paramTable->verticalHeader()->setVisible(false);
    m_paramTable->verticalHeader()->setDefaultSectionSize(22);
    m_paramTable->horizontalHeader()->setStretchLastSection(true);
    m_resultTabs->setVisible(false);

    m_statusSplitter->addWidget(m_resultTabs);
    m_statusSplitter->setStretchFactor(0, 2);
    m_statusSplitter->setStretchFactor(1, 3);
    m_statusSplitter->setSizes({235, 405});

    pageLayout->addWidget(m_statusSplitter, 1);
    ui->centerStack->insertWidget(0, m_statusPage);
}

void MainWindow::setInfoState(const QString& text, const QString& state) {
    ui->infoTextLabel->setText(text);
    if (ui->infoTextLabel->property("state").toString() != state) {
        ui->infoTextLabel->setProperty("state", state);
        ui->infoTextLabel->style()->unpolish(ui->infoTextLabel);
        ui->infoTextLabel->style()->polish(ui->infoTextLabel);
    }
}

void MainWindow::clearResultBundle() {
    m_resultTabs->hide();
    m_figureGrids.clear();
    while (m_resultTabs->count() > 0) {
        QWidget* w = m_resultTabs->widget(0);
        m_resultTabs->removeTab(0);
        if (w != m_paramTable)
            delete w;
    }
    m_paramTable->clear();
    m_paramTable->setRowCount(0);
    m_paramTable->setColumnCount(0);
    m_resultTabs->setVisible(false);

    auto* gateLayout = static_cast<QHBoxLayout*>(m_gateBar->layout());
    while (QLayoutItem* item = gateLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    gateLayout->addStretch(1);
    m_gateBar->setVisible(false);
}

void MainWindow::setResultBundle(const vd::ui::ResultBundle& bundle, bool showTabs) {
    const QString prevTitle =
        m_resultTabs->currentIndex() >= 0 ? m_resultTabs->tabText(m_resultTabs->currentIndex())
                                          : QString();

    // Update safety gate pills
    auto* gateLayout = static_cast<QHBoxLayout*>(m_gateBar->layout());
    while (QLayoutItem* item = gateLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const auto& g : bundle.gates) {
        auto* pill = new QLabel(g.text, m_gateBar);
        pill->setToolTip(g.tooltip);
        QString bg = QStringLiteral("#E8ECF1"), bd = QStringLiteral("#BCC5D1"),
                fg = QStringLiteral("#2D3748");
        if (g.kind == vd::ui::GateBadge::Kind::Ok) {
            bg = QStringLiteral("#DCF5E3");
            bd = QStringLiteral("#2E8B57");
            fg = QStringLiteral("#145A32");
        } else if (g.kind == vd::ui::GateBadge::Kind::Warn) {
            bg = QStringLiteral("#FFF4CE");
            bd = QStringLiteral("#D4A017");
            fg = QStringLiteral("#6E4E00");
        } else if (g.kind == vd::ui::GateBadge::Kind::Danger) {
            bg = QStringLiteral("#FFE4E4");
            bd = QStringLiteral("#D9534F");
            fg = QStringLiteral("#9B1C1C");
        }
        pill->setStyleSheet(
            QStringLiteral("background:%1; border:1px solid %2; color:%3; border-radius:9px;"
                           "padding:1px 8px; font-size:8.5pt; font-weight:600;")
                .arg(bg, bd, fg));
        gateLayout->addWidget(pill);
    }
    gateLayout->addStretch(1);
    m_gateBar->setVisible(!bundle.gates.isEmpty());

    // Rebuild figure tabs without deleting m_paramTable.
    m_resultTabs->hide();
    m_figureGrids.clear();
    while (m_resultTabs->count() > 0) {
        QWidget* w = m_resultTabs->widget(0);
        m_resultTabs->removeTab(0);
        if (w != m_paramTable)
            delete w;
    }

    int restoreIdx = 0;
    const bool rotateOn = ui->rotate3dAction->isChecked();
    for (const auto& page : bundle.pages) {
        auto* grid = new vd::ui::FigureGridWidget(m_resultTabs, true);
        grid->setRotateEnabled(rotateOn || page.tabTitle.contains(QStringLiteral("3D")));
        grid->setPage(page);
        const int idx = m_resultTabs->addTab(grid, page.tabTitle);
        if (page.tabTitle == prevTitle)
            restoreIdx = idx;
        m_figureGrids.push_back(grid);
    }

    if (!bundle.paramHeaders.isEmpty() && !bundle.paramRows.isEmpty()) {
        m_paramTable->setColumnCount(int(bundle.paramHeaders.size()));
        m_paramTable->setHorizontalHeaderLabels(bundle.paramHeaders);
        m_paramTable->setRowCount(int(bundle.paramRows.size()));
        for (int r = 0; r < bundle.paramRows.size(); ++r) {
            const auto& row = bundle.paramRows.at(r);
            for (int c = 0; c < row.size(); ++c) {
                auto* item = new QTableWidgetItem(row.at(c));
                item->setTextAlignment(c == 0 ? Qt::AlignCenter : Qt::AlignVCenter | Qt::AlignLeft);
                if (row.at(c) == QStringLiteral("异常") ||
                    row.at(c) == QStringLiteral("无法评级") ||
                    row.at(c).contains(QStringLiteral("拦截")) ||
                    row.at(c).contains(QStringLiteral("禁写"))) {
                    item->setForeground(QColor(0x9B, 0x1C, 0x1C));
                    item->setBackground(QColor(0xFF, 0xE8, 0xE8));
                } else if (row.at(c) == QStringLiteral("缺失")) {
                    item->setForeground(QColor(0x55, 0x55, 0x55));
                    item->setBackground(QColor(0xEE, 0xF0, 0xF2));
                } else if (row.at(c) == QStringLiteral("下降")) {
                    item->setForeground(QColor(0x6E, 0x4E, 0x00));
                    item->setBackground(QColor(0xFF, 0xF5, 0xCE));
                } else if (row.at(c) == QStringLiteral("正常")) {
                    item->setForeground(QColor(0x14, 0x5A, 0x32));
                }
                m_paramTable->setItem(r, c, item);
            }
        }
        m_paramTable->resizeColumnsToContents();
        const int idx = m_resultTabs->addTab(
            m_paramTable, bundle.isDetection ? QStringLiteral("检测评级表") : QStringLiteral("拟合参数表"));
        if (m_resultTabs->tabText(idx) == prevTitle)
            restoreIdx = idx;
    }

    const bool visible = showTabs && m_resultTabs->count() > 0;
    if (visible) {
        m_resultTabs->setCurrentIndex(restoreIdx);
        m_resultTabs->show();
        m_statusSplitter->setSizes({235, 405});
    }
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
        connect(action, &QAction::triggered, this, [this, state]() {
            if (bench->previewAllowed()) {
                bench->preview();
                setViewState(state);
            }
        });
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
        connect(action, &QAction::triggered, this, [this, level]() {
            if (bench->previewAllowed()) {
                bench->preview();
                setPrivilegeLevel(level);
            }
        });
    }
}

void MainWindow::setViewState(vd::ViewState state) {
    m_viewState = state;
    const bool isConnected = (state != vd::ViewState::Disconnected);

    ui->nodeSelectionPanel->setVisible(isConnected);
    ui->leftBottomSpacer->changeSize(20, isConnected ? 0 : 20, QSizePolicy::Minimum,
                                     isConnected ? QSizePolicy::Fixed : QSizePolicy::Expanding);
    ui->leftSidebarLayout->invalidate();

    ui->rightStack->setCurrentWidget(isConnected ? ui->rightWorkspacePage
                                                 : ui->disconnectedPlaceholder);

    switch (state) {
    case vd::ViewState::Disconnected:
        m_actDisconnected->setChecked(true);
        ui->topModeStack->setCurrentWidget(ui->emptyTopModePage);
        break;
    case vd::ViewState::Connected:
        m_actConnected->setChecked(true);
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
                                              : m_statusPage);
}

void MainWindow::appendTipLog(const QString& message) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyy/MM/dd HH:mm:ss"));
    auto* doc = ui->tipEdit->document();
    QTextCursor cursor(doc);
    const bool empty = doc->isEmpty();
    cursor.insertText(ts + QLatin1Char(' ') + message);
    if (!empty)
        cursor.insertBlock();
    if (doc->blockCount() > 1000) {
        cursor.setPosition(doc->findBlockByNumber(999).position());
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    ui->tipEdit->moveCursor(QTextCursor::Start);
}

void MainWindow::handleAction(const QString& actionName) {
    if (bench)
        bench->action(actionName);
}

bool MainWindow::replayTest(const QString& path, const QString& dir) {
    return bench->replayTest(path, dir);
}
