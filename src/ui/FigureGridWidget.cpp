#include "ui/FigureGridWidget.h"
#include "ui/Theme.h"

#include <QDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace vd::ui {

FigureGridWidget::FigureGridWidget(QWidget* parent, bool allowPopout)
    : QWidget(parent), m_allowPopout(allowPopout) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(2);

    auto* bar = new QWidget(this);
    bar->setStyleSheet(QStringLiteral("background:#F7F7F7; border-bottom:1px solid #DCDCDC;"));
    auto* barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(8, 3, 6, 3);
    barLayout->setSpacing(6);

    m_backBtn = new QPushButton(QStringLiteral("← 返回全部子图"), bar);
    m_prevBtn = new QPushButton(QStringLiteral("上一个"), bar);
    m_nextBtn = new QPushButton(QStringLiteral("下一个"), bar);
    m_titleLabel = new QLabel(bar);
    m_titleLabel->setStyleSheet(QStringLiteral("color:#333333; font-size:9pt; border:none;"));
    m_popoutBtn = new QPushButton(makePopoutIcon(), QStringLiteral("弹出窗口"), bar);
    m_popoutBtn->setToolTip(QStringLiteral("在独立窗口中打开当前图组（兼容 MATLAB 多图窗习惯）"));
    m_popoutBtn->setVisible(m_allowPopout);

    barLayout->addWidget(m_backBtn);
    barLayout->addWidget(m_prevBtn);
    barLayout->addWidget(m_nextBtn);
    barLayout->addWidget(m_titleLabel, 1);
    barLayout->addWidget(m_popoutBtn);
    root->addWidget(bar);

    m_stack = new QStackedWidget(this);
    m_scroll = new QScrollArea(m_stack);
    m_scroll->setWidgetResizable(true);
    m_gridContainer = new QWidget(m_scroll);
    m_gridContainer->setStyleSheet(QStringLiteral("background:#FFFFFF;"));
    m_gridLayout = new QGridLayout(m_gridContainer);
    m_gridLayout->setContentsMargins(6, 6, 6, 6);
    m_gridLayout->setSpacing(6);
    m_scroll->setWidget(m_gridContainer);

    m_singleHost = new QWidget(m_stack);
    auto* singleLayout = new QVBoxLayout(m_singleHost);
    singleLayout->setContentsMargins(2, 2, 2, 2);
    m_single2D = new Plot2DWidget(m_singleHost);
    m_single3D = new Plot3DWidget(m_singleHost);
    singleLayout->addWidget(m_single2D);
    singleLayout->addWidget(m_single3D);

    m_stack->addWidget(m_scroll);
    m_stack->addWidget(m_singleHost);
    root->addWidget(m_stack, 1);

    connect(m_backBtn, &QPushButton::clicked, this, &FigureGridWidget::showGrid);
    connect(m_prevBtn, &QPushButton::clicked, this, [this] {
        if (!m_spec.items.isEmpty())
            showSingle((m_currentIndex + int(m_spec.items.size()) - 1) % int(m_spec.items.size()));
    });
    connect(m_nextBtn, &QPushButton::clicked, this, [this] {
        if (!m_spec.items.isEmpty())
            showSingle((m_currentIndex + 1) % int(m_spec.items.size()));
    });
    connect(m_popoutBtn, &QPushButton::clicked, this, &FigureGridWidget::popOut);

    showGrid();
}

void FigureGridWidget::setPage(FigurePageSpec spec) {
    m_spec = std::move(spec);
    m_currentIndex = -1;
    // A Full replay can have hundreds of plots. Instantiate only the visible tab.
    m_pending = true;
    if (isVisible() || !m_allowPopout)
        populatePage();
}

void FigureGridWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (m_pending)
        populatePage();
}

void FigureGridWidget::populatePage() {
    m_pending = false;
    rebuildGrid();
    if (m_spec.items.size() == 1)
        showSingle(0);
    else
        showGrid();
}

void FigureGridWidget::clearPage(const QString& message) {
    m_pending = false;
    m_spec = {};
    m_currentIndex = -1;
    rebuildGrid();
    m_single2D->setEmptyMessage(message.isEmpty() ? QStringLiteral("暂无图表数据") : message);
    m_single2D->setVisible(true);
    m_single3D->setVisible(false);
    m_backBtn->setVisible(false);
    m_prevBtn->setVisible(false);
    m_nextBtn->setVisible(false);
    m_popoutBtn->setEnabled(false);
    m_titleLabel->setText(message);
    m_stack->setCurrentWidget(m_singleHost);
}

void FigureGridWidget::setRotateEnabled(bool enabled) {
    m_rotateEnabled = enabled;
    m_single3D->setRotateEnabled(enabled);
    for (auto* w : m_grid3Ds)
        w->setRotateEnabled(enabled);
}

void FigureGridWidget::rebuildGrid() {
    m_grid3Ds.clear();
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    const int n = int(m_spec.items.size());
    m_popoutBtn->setEnabled(n > 0);
    if (n == 0)
        return;

    int rows = m_spec.forcedRows;
    int cols = m_spec.forcedCols;
    if (rows <= 0 || cols <= 0) {
        const auto shape = getPlotNum(n);
        rows = shape.first;
        cols = shape.second;
    }

    const bool useCompact = (n > 1);
    const int minH = n <= 2 ? 230 : (n <= 6 ? 190 : 165);
    const int minW = n <= 2 ? 260 : (n <= 6 ? 220 : 195);

    for (int i = 0; i < n; ++i) {
        const auto& item = m_spec.items.at(i);
        const int r = i / cols;
        const int c = i % cols;
        if (item.kind == FigureItem::Kind::Plot3D) {
            auto* w = new Plot3DWidget(m_gridContainer);
            auto sp = item.spec3D;
            sp.compact = useCompact;
            w->setSpec(std::move(sp));
            w->setRotateEnabled(m_rotateEnabled);
            w->setMinimumSize(minW, minH);
            w->setCursor(Qt::PointingHandCursor);
            w->setToolTip(QStringLiteral("点击放大查看 %1").arg(item.label));
            connect(w, &Plot3DWidget::subplotClicked, this, [this, i] { showSingle(i); });
            m_gridLayout->addWidget(w, r, c);
            m_grid3Ds.push_back(w);
        } else {
            auto* w = new Plot2DWidget(m_gridContainer);
            auto sp = item.spec2D;
            sp.compact = useCompact;
            w->setSpec(std::move(sp));
            w->setMinimumSize(minW, minH);
            w->setCursor(Qt::PointingHandCursor);
            w->setToolTip(QStringLiteral("点击放大查看 %1").arg(item.label));
            connect(w, &Plot2DWidget::subplotClicked, this, [this, i] { showSingle(i); });
            m_gridLayout->addWidget(w, r, c);
        }
    }
    for (int r = 0; r < rows; ++r)
        m_gridLayout->setRowStretch(r, 1);
    for (int c = 0; c < cols; ++c)
        m_gridLayout->setColumnStretch(c, 1);
}

void FigureGridWidget::showGrid() {
    m_currentIndex = -1;
    m_backBtn->setVisible(false);
    m_prevBtn->setVisible(false);
    m_nextBtn->setVisible(false);
    QString title = m_spec.windowTitle.isEmpty() ? m_spec.tabTitle : m_spec.windowTitle;
    if (!m_spec.subtitle.isEmpty())
        title += QStringLiteral("    ·    ") + m_spec.subtitle;
    else if (m_spec.items.size() > 1)
        title += QStringLiteral("    （共 %1 个子图，点击任意子图放大）").arg(m_spec.items.size());
    if (m_spec.items.size() > 1) {
        const auto& first = m_spec.items.first();
        QStringList legend;
        if (first.kind == FigureItem::Kind::Plot2D) {
            for (const auto& s : first.spec2D.series)
                legend << QStringLiteral("<span style='color:%1;font-weight:bold'>%2</span> %3")
                              .arg(s.color.name(),
                                   s.penStyle == Qt::DashLine ? QStringLiteral("--") : QStringLiteral("━"),
                                   s.name.toHtmlEscaped());
            for (const auto& hl : first.spec2D.hLines)
                if (!hl.label.isEmpty())
                    legend << QStringLiteral("<span style='color:%1;font-weight:bold'>--</span> %2")
                                  .arg(hl.color.name(), hl.label.toHtmlEscaped());
        } else {
            for (const auto& s : first.spec3D.series)
                legend << QStringLiteral("<span style='color:%1;font-weight:bold'>━</span> %2")
                              .arg(s.color.name(), s.name.toHtmlEscaped());
        }
        if (!legend.isEmpty()) {
            m_titleLabel->setTextFormat(Qt::RichText);
            m_titleLabel->setText(title.toHtmlEscaped() + QStringLiteral("    &nbsp;|&nbsp;    ") +
                                  legend.join(QStringLiteral("&nbsp;&nbsp;")));
            m_stack->setCurrentWidget(m_scroll);
            return;
        }
    }
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setText(title);
    m_stack->setCurrentWidget(m_scroll);
}

void FigureGridWidget::showSingle(int index) {
    if (index < 0 || index >= m_spec.items.size())
        return;
    m_currentIndex = index;
    const auto& item = m_spec.items.at(index);
    const bool multi = m_spec.items.size() > 1;
    m_backBtn->setVisible(multi);
    m_prevBtn->setVisible(multi);
    m_nextBtn->setVisible(multi);

    QString header = item.label.isEmpty() ? m_spec.tabTitle : item.label;
    if (!m_spec.subtitle.isEmpty())
        header += QStringLiteral("    ·    ") + m_spec.subtitle;
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setText(header);

    if (item.kind == FigureItem::Kind::Plot3D) {
        auto sp = item.spec3D;
        sp.compact = false;
        m_single3D->setSpec(std::move(sp));
        m_single3D->setRotateEnabled(m_rotateEnabled);
        m_single2D->setVisible(false);
        m_single3D->setVisible(true);
    } else {
        auto sp = item.spec2D;
        sp.compact = false;
        m_single2D->setSpec(std::move(sp));
        m_single3D->setVisible(false);
        m_single2D->setVisible(true);
    }
    m_stack->setCurrentWidget(m_singleHost);
}

void FigureGridWidget::popOut() {
    if (m_spec.items.isEmpty())
        return;
    auto* dlg = new QDialog(window());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(m_spec.windowTitle.isEmpty() ? m_spec.tabTitle : m_spec.windowTitle);
    dlg->resize(1040, 680);
    auto* lay = new QVBoxLayout(dlg);
    lay->setContentsMargins(0, 0, 0, 0);
    auto* view = new FigureGridWidget(dlg, false);
    view->setRotateEnabled(m_rotateEnabled);
    view->setPage(m_spec);
    if (m_currentIndex >= 0)
        view->showSingle(m_currentIndex);
    lay->addWidget(view);
    dlg->show();
}

} // namespace vd::ui
