#include "ui/PlaceholderCanvas.h"
#include "ui/BodyTopologyWidget.h"
#include "ui/Theme.h"

#include <QPainter>
#include <QPainterPath>

namespace {

class TextOrWelcomeWidget : public QWidget {
  public:
    explicit TextOrWelcomeWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setAutoFillBackground(true);
    }
    void setContent(const QString& text, bool welcome) {
        m_text = text;
        m_welcome = welcome;
        update();
    }

  protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto& pal = vd::ui::plotPalette();
        p.fillRect(rect(), pal.background);

        if (!m_welcome) {
            p.setPen(pal.mutedText);
            QFont f = p.font();
            f.setPointSize(10);
            p.setFont(f);
            p.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                       m_text);
            return;
        }

        // Subtle engineering grid backdrop on crisp white canvas
        p.setPen(QPen(QColor(0xF0, 0xF3, 0xF7), 1.0));
        for (int x = 0; x < width(); x += 36)
            p.drawLine(x, 0, x, height());
        for (int y = 0; y < height(); y += 36)
            p.drawLine(0, y, width(), y);

        const QPointF c(width() * 0.5, height() * 0.44);
        const double cardW = std::min(560.0, width() - 48.0);
        const double cardH = 260.0;
        const QRectF card(c.x() - cardW * 0.5, c.y() - cardH * 0.5, cardW, cardH);

        p.setPen(QPen(QColor(0xD0, 0xD7, 0xE2), 1.2));
        p.setBrush(QColor(0xFA, 0xFC, 0xFF));
        p.drawRoundedRect(card, 8, 8);

        // Minimal geometric emblem (3-axis sphere icon)
        const QPointF ec(c.x(), card.top() + 50);
        p.setPen(QPen(QColor(0x00, 0x72, 0xBD), 2.0));
        p.setBrush(QColor(0xE8, 0xF3, 0xFC));
        p.drawEllipse(ec, 24, 24);
        p.drawArc(QRectF(ec.x() - 24, ec.y() - 9, 48, 18), 0, 360 * 16);
        p.setPen(QPen(QColor(0xD9, 0x53, 0x19), 2.0));
        p.drawLine(ec, ec + QPointF(16, -10));
        p.setPen(QPen(QColor(0x1F, 0xA3, 0x4A), 2.0));
        p.drawLine(ec, ec + QPointF(0, -18));

        QFont tf = p.font();
        tf.setPointSize(16);
        tf.setBold(true);
        p.setFont(tf);
        p.setPen(QColor(0x00, 0x3B, 0x8E));
        p.drawText(QRectF(card.left() + 20, card.top() + 86, card.width() - 40, 32),
                   Qt::AlignCenter, QStringLiteral("VDCalibrationQt"));

        QFont sf = p.font();
        sf.setPointSize(10);
        sf.setBold(false);
        p.setFont(sf);
        p.setPen(QColor(0x33, 0x33, 0x33));
        p.drawText(QRectF(card.left() + 24, card.top() + 122, card.width() - 48, 24),
                   Qt::AlignCenter, QStringLiteral("动捕传感器出厂校准与离线复算桌面平台"));

        p.setPen(QColor(0xD8, 0xDE, 0xE6));
        p.drawLine(QPointF(card.left() + 44, card.top() + 158),
                   QPointF(card.right() - 44, card.top() + 158));

        p.setPen(QColor(0x4A, 0x55, 0x68));
        p.drawText(QRectF(card.left() + 30, card.top() + 170, card.width() - 60, 74),
                   Qt::AlignCenter | Qt::TextWordWrap,
                   m_text.isEmpty()
                       ? QStringLiteral("• 实机操作：在左侧选择机型与串口，搜索并连接设备\n"
                                        "• 离线复算：点击工具栏“打开记录…”打开 *.vdr 会话\n"
                                        "• 快速体验：点击工具栏“ACC 示例”查看完整图组与门禁")
                       : m_text);
    }

  private:
    QString m_text;
    bool m_welcome = false;
};

} // namespace

PlaceholderCanvas::PlaceholderCanvas(QWidget* parent) : PlaceholderCanvas(QString(), parent) {}

PlaceholderCanvas::PlaceholderCanvas(const QString& text, QWidget* parent)
    : QFrame(parent), m_label(text) {
    setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setMinimumSize(100, 90);
    ensureStacked();
    static_cast<TextOrWelcomeWidget*>(m_textPage)->setContent(m_label, false);
}

void PlaceholderCanvas::ensureStacked() {
    if (m_stack)
        return;
    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(0, 0, 0, 0);
    m_textPage = new TextOrWelcomeWidget(this);
    m_topology = new vd::ui::BodyTopologyWidget(this);
    m_plot2D = new vd::ui::Plot2DWidget(this);
    m_plot3D = new vd::ui::Plot3DWidget(this);
    m_stack->addWidget(m_textPage);
    m_stack->addWidget(m_topology);
    m_stack->addWidget(m_plot2D);
    m_stack->addWidget(m_plot3D);
    connect(m_topology, &vd::ui::BodyTopologyWidget::nodeClicked, this,
            &PlaceholderCanvas::nodeClicked);
}

void PlaceholderCanvas::updateActiveLayer() {
    switch (m_layer) {
    case Layer::Text:
    case Layer::Welcome:
        m_stack->setCurrentWidget(m_textPage);
        break;
    case Layer::Topology:
        m_stack->setCurrentWidget(m_topology);
        break;
    case Layer::Plot2D:
        m_stack->setCurrentWidget(m_plot2D);
        break;
    case Layer::Plot3D:
        m_stack->setCurrentWidget(m_plot3D);
        break;
    }
}

void PlaceholderCanvas::setPlaceholderText(const QString& text) {
    m_label = text;
    m_has2D = false;
    m_has3D = false;
    m_layer = Layer::Text;
    static_cast<TextOrWelcomeWidget*>(m_textPage)->setContent(m_label, false);
    updateActiveLayer();
}

void PlaceholderCanvas::setWelcomeMode(bool enabled) {
    m_layer = enabled ? Layer::Welcome : Layer::Text;
    static_cast<TextOrWelcomeWidget*>(m_textPage)->setContent(m_label, enabled);
    updateActiveLayer();
}

bool PlaceholderCanvas::hasData() const {
    if (m_layer == Layer::Plot2D)
        return m_plot2D->hasData();
    if (m_layer == Layer::Plot3D)
        return m_plot3D->hasData();
    return m_has2D || m_has3D;
}

void PlaceholderCanvas::plot(QString title, QStringList names, QList<QList<double>> values) {
    m_label = title;
    vd::ui::Plot2DSpec spec;
    spec.title = title;
    const auto& pal = vd::ui::plotPalette();
    for (int i = 0; i < values.size(); ++i) {
        vd::ui::Series2D s;
        s.name = i < names.size() ? names.at(i) : QStringLiteral("序列 %1").arg(i + 1);
        s.y = QVector<double>(values.at(i).begin(), values.at(i).end());
        s.color = pal.seriesColor(i);
        s.markers = s.y.size() <= 180;
        spec.series.push_back(std::move(s));
    }
    m_last2D = spec;
    m_has2D = !values.isEmpty() && !values.front().isEmpty();

    // If 3-axis data is passed, also prepare a 3D scatter/trajectory view for rotate3d toggle.
    m_has3D = false;
    if (values.size() >= 3 && !values.at(0).isEmpty()) {
        const auto n = values.at(0).size();
        if (values.at(1).size() == n && values.at(2).size() == n) {
            vd::ui::Plot3DSpec s3;
            s3.title = title;
            vd::ui::Series3D ser;
            ser.name = QStringLiteral("三维轨迹");
            ser.color = pal.seriesColor(0);
            ser.drawLines = true;
            ser.drawMarkers = true;
            ser.points.reserve(n);
            for (qsizetype k = 0; k < n; ++k)
                ser.points.push_back({values.at(0).at(k), values.at(1).at(k), values.at(2).at(k)});
            s3.series.push_back(std::move(ser));
            m_last3D = std::move(s3);
            m_has3D = true;
        }
    }

    if (m_spatial && m_has3D) {
        m_plot3D->setSpec(m_last3D);
        m_plot3D->setRotateEnabled(true);
        m_layer = Layer::Plot3D;
    } else {
        m_plot2D->setSpec(m_last2D);
        m_layer = Layer::Plot2D;
    }
    updateActiveLayer();
}

void PlaceholderCanvas::setPlot2D(vd::ui::Plot2DSpec spec) {
    m_label = spec.title;
    m_last2D = std::move(spec);
    m_has2D = true;
    m_plot2D->setSpec(m_last2D);
    m_layer = Layer::Plot2D;
    updateActiveLayer();
}

void PlaceholderCanvas::setPlot3D(vd::ui::Plot3DSpec spec) {
    m_label = spec.title;
    m_last3D = std::move(spec);
    m_has3D = true;
    m_plot3D->setSpec(m_last3D);
    m_plot3D->setRotateEnabled(true);
    m_layer = Layer::Plot3D;
    updateActiveLayer();
}

void PlaceholderCanvas::setFaceGrid(vd::ui::FaceGridSpec spec) {
    m_label = spec.title;
    m_has2D = true;
    m_has3D = false;
    m_plot2D->setFaceGrid(std::move(spec));
    m_layer = Layer::Plot2D;
    updateActiveLayer();
}

void PlaceholderCanvas::topology(vd::SuitType model, quint32 online, QList<int> selected,
                                 const QMap<int, int>& grades) {
    m_topology->setTopology(model, online, selected, grades);
    m_layer = Layer::Topology;
    updateActiveLayer();
}

void PlaceholderCanvas::rotate(bool enabled) {
    m_spatial = enabled;
    m_plot3D->setRotateEnabled(enabled);
    if (enabled && m_has3D && m_layer == Layer::Plot2D && !m_plot2D->isFaceGrid()) {
        m_plot3D->setSpec(m_last3D);
        m_layer = Layer::Plot3D;
        updateActiveLayer();
    } else if (!enabled && m_has2D && m_layer == Layer::Plot3D) {
        m_plot2D->setSpec(m_last2D);
        m_layer = Layer::Plot2D;
        updateActiveLayer();
    }
}

void PlaceholderCanvas::paintEvent(QPaintEvent* event) { QFrame::paintEvent(event); }
