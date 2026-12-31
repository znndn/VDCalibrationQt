#include "ui/BodyTopologyWidget.h"
#include "core/Session.h"
#include "ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace vd::ui {

namespace {

QPolygonF rectPoly(double x, double y, double w, double h) {
    return {QPointF(x, y), QPointF(x + w, y), QPointF(x + w, y + h), QPointF(x, y + h)};
}

} // namespace

BodyTopologyWidget::BodyTopologyWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setAutoFillBackground(true);
    setMinimumSize(170, 220);
    rebuildParts();
}

void BodyTopologyWidget::setTopology(vd::SuitType model, quint32 onlineMask,
                                     const QList<int>& selectedIds,
                                     const QMap<int, int>& grades) {
    const bool modelChanged = (m_model != model);
    m_model = model;
    m_online = onlineMask;
    m_selected = selectedIds;
    m_grades = grades;
    if (modelChanged)
        rebuildParts();
    update();
}

void BodyTopologyWidget::rebuildParts() {
    m_parts.clear();
    if (m_model == vd::SuitType::VDSuitMiniCore)
        return;

    auto addPatch = [&](int nodeId, int dotId, QPolygonF poly, QPointF dot, QString label = {},
                        QPointF labelPos = {}, bool smallDot = false) {
        if (m_model == vd::SuitType::VDSuit && dotId >= 17)
            return;
        Part part;
        part.nodeId = nodeId;
        part.dotId = dotId;
        part.poly = std::move(poly);
        part.center = dot;
        part.dotRadius = smallDot ? 0.08 : 0.11;
        part.label = std::move(label);
        part.labelPos = labelPos;
        part.hasLabel = !part.label.isEmpty();
        part.smallDot = smallDot;
        m_parts.push_back(std::move(part));
    };

    if (m_model == vd::SuitType::mHandPro) {
        // Exact port of plot_mHandPro.m (Right hand ID=0 with fingers 2..8, Left ID=1 with 9..15).
        const QPointF oR(0, -1);
        addPatch(0, 0, rectPoly(oR.x() - 0.4, oR.y() - 0.4, 1.15, 1.15),
                 QPointF(oR.x() + 0.175, oR.y() + 0.175), QStringLiteral("0"),
                 QPointF(oR.x() - 0.55, oR.y() + 0.175));
        addPatch(0, 2, rectPoly(oR.x() + 1.3, oR.y(), 0.5, 0.25),
                 QPointF(oR.x() + 1.55, oR.y() + 0.125), QStringLiteral("2"),
                 QPointF(oR.x() + 1.55, oR.y() - 0.16), true);
        addPatch(0, 3, rectPoly(oR.x() + 0.5, oR.y() - 1.5, 0.25, 0.5),
                 QPointF(oR.x() + 0.625, oR.y() - 1.25), QStringLiteral("3"),
                 QPointF(oR.x() + 0.625, oR.y() - 1.68), true);
        addPatch(0, 4, rectPoly(oR.x() + 0.2, oR.y() - 1.5, 0.25, 1.0),
                 QPointF(oR.x() + 0.325, oR.y() - 1.0), QStringLiteral("4"),
                 QPointF(oR.x() + 0.325, oR.y() - 1.68), true);
        addPatch(0, 5, rectPoly(oR.x() - 0.1, oR.y() - 1.5, 0.25, 1.0),
                 QPointF(oR.x() + 0.025, oR.y() - 1.0), QStringLiteral("5"),
                 QPointF(oR.x() + 0.025, oR.y() - 1.68), true);
        addPatch(0, 6, rectPoly(oR.x() - 0.4, oR.y() - 1.5, 0.25, 1.0),
                 QPointF(oR.x() - 0.275, oR.y() - 1.0), QStringLiteral("6"),
                 QPointF(oR.x() - 0.275, oR.y() - 1.68), true);
        addPatch(0, 7, rectPoly(oR.x() + 0.8, oR.y(), 0.5, 0.25),
                 QPointF(oR.x() + 1.05, oR.y() + 0.125), QStringLiteral("7"),
                 QPointF(oR.x() + 1.05, oR.y() - 0.16), true);
        addPatch(0, 8, rectPoly(oR.x() + 0.5, oR.y() - 1.0, 0.25, 0.5),
                 QPointF(oR.x() + 0.625, oR.y() - 0.75), QStringLiteral("8"),
                 QPointF(oR.x() + 0.86, oR.y() - 0.75), true);

        const QPointF oL(0, 1);
        addPatch(1, 1, rectPoly(oL.x() - 0.4, oL.y() - 0.75, 1.15, 1.15),
                 QPointF(oL.x() + 0.175, oL.y() - 0.175), QStringLiteral("1"),
                 QPointF(oL.x() - 0.55, oL.y() - 0.175));
        addPatch(1, 9, rectPoly(oL.x() + 1.3, oL.y() - 0.25, 0.5, 0.25),
                 QPointF(oL.x() + 1.55, oL.y() - 0.125), QStringLiteral("9"),
                 QPointF(oL.x() + 1.55, oL.y() + 0.18), true);
        addPatch(1, 10, rectPoly(oL.x() + 0.5, oL.y() + 1.25, 0.25, 0.5),
                 QPointF(oL.x() + 0.625, oL.y() + 1.5), QStringLiteral("10"),
                 QPointF(oL.x() + 0.625, oL.y() + 1.92), true);
        addPatch(1, 11, rectPoly(oL.x() + 0.2, oL.y() + 1.25, 0.25, 1.0),
                 QPointF(oL.x() + 0.325, oL.y() + 1.75), QStringLiteral("11"),
                 QPointF(oL.x() + 0.325, oL.y() + 2.42), true);
        addPatch(1, 12, rectPoly(oL.x() - 0.1, oL.y() + 1.25, 0.25, 1.0),
                 QPointF(oL.x() + 0.025, oL.y() + 1.75), QStringLiteral("12"),
                 QPointF(oL.x() + 0.025, oL.y() + 2.42), true);
        addPatch(1, 13, rectPoly(oL.x() - 0.4, oL.y() + 1.25, 0.25, 1.0),
                 QPointF(oL.x() - 0.275, oL.y() + 1.75), QStringLiteral("13"),
                 QPointF(oL.x() - 0.275, oL.y() + 2.42), true);
        addPatch(1, 14, rectPoly(oL.x() + 0.8, oL.y() - 0.25, 0.5, 0.25),
                 QPointF(oL.x() + 1.05, oL.y() - 0.125), QStringLiteral("14"),
                 QPointF(oL.x() + 1.05, oL.y() + 0.18), true);
        addPatch(1, 15, rectPoly(oL.x() + 0.5, oL.y() + 0.75, 0.25, 0.5),
                 QPointF(oL.x() + 0.625, oL.y() + 1.0), QStringLiteral("15"),
                 QPointF(oL.x() + 0.86, oL.y() + 1.0), true);
        return;
    }

    // Exact port of plot_mini.m
    const bool isMini = (m_model == vd::SuitType::VDSuitMiniFlex);
    const bool isX1 = (m_model == vd::SuitType::DreamsCapX1);

    // Head (ID 2)
    {
        Part head;
        head.nodeId = 2;
        head.dotId = 2;
        head.circle = true;
        head.poly = rectPoly(-1.0, -1.0, 2.0, 2.0);
        head.center = QPointF(0, 0);
        head.dotRadius = 0.12;
        head.label = QStringLiteral("2");
        head.labelPos = QPointF(0, 1.48);
        head.hasLabel = true;
        m_parts.push_back(std::move(head));
    }
    // Torso / Back (ID 1)
    addPatch(1, 1,
             {QPointF(-1.5, -2.1), QPointF(-1.0, -3.1), QPointF(1.0, -3.1), QPointF(1.5, -2.1),
              QPointF(0.5, -1.1), QPointF(-0.5, -1.1)},
             QPointF(0, -2.0), QStringLiteral("1"), QPointF(-1.8, -2.7));
    // Waist (ID 0)
    if (!isMini) {
        addPatch(0, 0,
                 {QPointF(-1.0, -3.3), QPointF(-1.2, -4.5), QPointF(0.0, -5.0), QPointF(1.2, -4.5),
                  QPointF(1.0, -3.3)},
                 QPointF(0.0, -4.25), QStringLiteral("0"), QPointF(0.0, -3.72));
    }
    // Right shoulder (15) & Left shoulder (16)
    addPatch(15, 15, {QPointF(-1.6, -2.0), QPointF(-0.6, -1.0), QPointF(-3.0, -0.1)},
             QPointF(-1.6, -1.05), QStringLiteral("15"), QPointF(-1.8, -0.05));
    addPatch(16, 16, {QPointF(1.6, -2.0), QPointF(0.6, -1.0), QPointF(3.0, -0.1)},
             QPointF(1.6, -1.05), QStringLiteral("16"), QPointF(1.8, -0.05));
    // Right upper arm (3) & Left upper arm (6)
    addPatch(3, 3,
             {QPointF(-2.45, -1.0), QPointF(-2.45, -3.6), QPointF(-1.8, -3.6), QPointF(-1.6, -2.1)},
             QPointF(-2.15, -2.26), QStringLiteral("3"), QPointF(-2.95, -2.26));
    addPatch(6, 6,
             {QPointF(2.45, -1.0), QPointF(2.45, -3.6), QPointF(1.8, -3.6), QPointF(1.6, -2.1)},
             QPointF(2.15, -2.26), QStringLiteral("6"), QPointF(2.95, -2.26));
    // Right forearm (4) & Left forearm (7)
    addPatch(4, 4,
             {QPointF(-2.45, -3.65), QPointF(-2.45, -5.7), QPointF(-2.0, -5.7), QPointF(-1.7, -4.0),
              QPointF(-1.8, -3.65)},
             QPointF(-2.15, -4.55), QStringLiteral("4"), QPointF(-2.95, -4.55));
    addPatch(7, 7,
             {QPointF(2.45, -3.65), QPointF(2.45, -5.7), QPointF(2.0, -5.7), QPointF(1.7, -4.0),
              QPointF(1.8, -3.65)},
             QPointF(2.15, -4.55), QStringLiteral("7"), QPointF(2.95, -4.55));

    // Hands & Fingers
    if (!isX1) {
        // Right palm (5) + 5 fingers (17..21)
        addPatch(5, 5, rectPoly(-2.6, -6.5, 1.0, 0.7), QPointF(-2.1, -6.15), QStringLiteral("5"),
                 QPointF(-3.05, -6.15));
        addPatch(5, 17, rectPoly(-1.5, -6.35, 0.3, 0.25), QPointF(-1.35, -6.225), {}, {}, true);
        addPatch(5, 18, rectPoly(-1.7, -7.1, 0.25, 0.5), QPointF(-1.575, -6.85), {}, {}, true);
        addPatch(5, 19, rectPoly(-2.0, -7.1, 0.25, 0.5), QPointF(-1.875, -6.85), {}, {}, true);
        addPatch(5, 20, rectPoly(-2.3, -7.1, 0.25, 0.5), QPointF(-2.175, -6.85), {}, {}, true);
        addPatch(5, 21, rectPoly(-2.6, -7.1, 0.25, 0.5), QPointF(-2.475, -6.85), {}, {}, true);
        // Left palm (8) + 5 fingers (22..26)
        addPatch(8, 8, rectPoly(1.6, -6.5, 1.0, 0.7), QPointF(2.1, -6.15), QStringLiteral("8"),
                 QPointF(3.05, -6.15));
        addPatch(8, 22, rectPoly(1.2, -6.35, 0.3, 0.25), QPointF(1.35, -6.225), {}, {}, true);
        addPatch(8, 23, rectPoly(1.45, -7.1, 0.25, 0.5), QPointF(1.575, -6.85), {}, {}, true);
        addPatch(8, 24, rectPoly(1.75, -7.1, 0.25, 0.5), QPointF(1.875, -6.85), {}, {}, true);
        addPatch(8, 25, rectPoly(2.05, -7.1, 0.25, 0.5), QPointF(2.175, -6.85), {}, {}, true);
        addPatch(8, 26, rectPoly(2.35, -7.1, 0.25, 0.5), QPointF(2.475, -6.85), {}, {}, true);
    } else {
        // DreamsCapX1: 7 finger segments per hand (17..23 right, 24..30 left)
        addPatch(5, 5, rectPoly(-2.6, -6.8, 0.7, 1.0), QPointF(-2.25, -6.3), QStringLiteral("5"),
                 QPointF(-3.0, -6.3));
        addPatch(5, 17, rectPoly(-1.5, -6.3, 0.3, 0.2), QPointF(-1.35, -6.2), {}, {}, true);
        addPatch(5, 18, rectPoly(-2.0, -7.7, 0.15, 0.4), QPointF(-1.925, -7.5), {}, {}, true);
        addPatch(5, 19, rectPoly(-2.2, -7.7, 0.15, 0.85), QPointF(-2.125, -7.275), {}, {}, true);
        addPatch(5, 20, rectPoly(-2.4, -7.7, 0.15, 0.85), QPointF(-2.325, -7.275), {}, {}, true);
        addPatch(5, 21, rectPoly(-2.6, -7.7, 0.15, 0.85), QPointF(-2.525, -7.275), {}, {}, true);
        addPatch(5, 22, rectPoly(-1.85, -6.3, 0.3, 0.2), QPointF(-1.7, -6.2), {}, {}, true);
        addPatch(5, 23, rectPoly(-2.0, -7.25, 0.15, 0.4), QPointF(-1.925, -7.05), {}, {}, true);

        addPatch(8, 8, rectPoly(1.9, -6.8, 0.7, 1.0), QPointF(2.25, -6.3), QStringLiteral("8"),
                 QPointF(3.0, -6.3));
        addPatch(8, 24, rectPoly(1.2, -6.3, 0.3, 0.2), QPointF(1.35, -6.2), {}, {}, true);
        addPatch(8, 25, rectPoly(1.85, -7.7, 0.15, 0.4), QPointF(1.925, -7.5), {}, {}, true);
        addPatch(8, 26, rectPoly(2.05, -7.7, 0.15, 0.85), QPointF(2.125, -7.275), {}, {}, true);
        addPatch(8, 27, rectPoly(2.25, -7.7, 0.15, 0.85), QPointF(2.325, -7.275), {}, {}, true);
        addPatch(8, 28, rectPoly(2.45, -7.7, 0.15, 0.85), QPointF(2.525, -7.275), {}, {}, true);
        addPatch(8, 29, rectPoly(1.55, -6.3, 0.3, 0.2), QPointF(1.7, -6.2), {}, {}, true);
        addPatch(8, 30, rectPoly(1.85, -7.25, 0.15, 0.4), QPointF(1.925, -7.05), {}, {}, true);
    }

    if (!isMini) {
        // Right thigh (9) & Left thigh (12)
        addPatch(9, 9,
                 {QPointF(-1.2, -4.7), QPointF(-1.1, -7.2), QPointF(-0.35, -7.2),
                  QPointF(-0.05, -5.15)},
                 QPointF(-0.78, -5.85), QStringLiteral("9"), QPointF(-0.72, -6.58));
        addPatch(12, 12,
                 {QPointF(1.2, -4.7), QPointF(1.1, -7.2), QPointF(0.35, -7.2), QPointF(0.05, -5.15)},
                 QPointF(0.78, -5.85), QStringLiteral("12"), QPointF(0.72, -6.58));
        // Right shin (10) & Left shin (13)
        addPatch(10, 10,
                 {QPointF(-1.1, -7.45), QPointF(-1.1, -10.5), QPointF(-0.65, -10.5),
                  QPointF(-0.35, -8.2), QPointF(-0.45, -7.45)},
                 QPointF(-0.8, -8.85), QStringLiteral("10"), QPointF(-1.65, -8.85));
        addPatch(13, 13,
                 {QPointF(1.1, -7.45), QPointF(1.1, -10.5), QPointF(0.65, -10.5),
                  QPointF(0.35, -8.2), QPointF(0.45, -7.45)},
                 QPointF(0.8, -8.85), QStringLiteral("13"), QPointF(1.65, -8.85));
        // Right foot (11) & Left foot (14)
        addPatch(11, 11,
                 {QPointF(-1.15, -11.2), QPointF(-0.65, -11.2), QPointF(-0.65, -10.6),
                  QPointF(-1.15, -10.6), QPointF(-1.65, -11.2)},
                 QPointF(-0.9, -10.9), QStringLiteral("11"), QPointF(-1.85, -11.0));
        addPatch(14, 14,
                 {QPointF(1.15, -11.2), QPointF(0.65, -11.2), QPointF(0.65, -10.6),
                  QPointF(1.15, -10.6), QPointF(1.65, -11.2)},
                 QPointF(0.9, -10.9), QStringLiteral("14"), QPointF(1.85, -11.0));
    }
}

QRectF BodyTopologyWidget::worldBounds() const {
    if (m_model == vd::SuitType::mHandPro)
        return QRectF(-0.9, -2.9, 3.2, 6.2);
    if (m_model == vd::SuitType::VDSuitMiniFlex)
        return QRectF(-3.6, -7.8, 7.2, 9.8);
    return QRectF(-3.6, -11.8, 7.2, 13.8);
}

QPointF BodyTopologyWidget::toScreen(const QPointF& world, const QRectF& plotRect,
                                     const QRectF& wb) const {
    const double sx = plotRect.width() / wb.width();
    const double sy = plotRect.height() / wb.height();
    const double s = std::min(sx, sy);
    const double drawW = wb.width() * s;
    const double drawH = wb.height() * s;
    const double ox = plotRect.left() + (plotRect.width() - drawW) * 0.5;
    const double oy = plotRect.top() + (plotRect.height() - drawH) * 0.5;
    return {ox + (world.x() - wb.left()) * s, oy + (wb.bottom() - world.y()) * s};
}

int BodyTopologyWidget::partGrade(const Part& part) const {
    const auto it = m_grades.constFind(part.dotId);
    if (it != m_grades.cend())
        return it.value();
    const auto parentIt = m_grades.constFind(part.nodeId);
    return parentIt != m_grades.cend() ? parentIt.value() : -1;
}

bool BodyTopologyWidget::partOnline(const Part& part) const {
    return partGrade(part) != 3 && (m_online & (1u << part.dotId)) != 0;
}

QColor BodyTopologyWidget::partColor(const Part& part) const {
    const auto& pal = plotPalette();
    const int grade = partGrade(part);
    if (grade == 2)
        return pal.nodeBad;
    if (grade == 1)
        return pal.nodeWarning;
    if (grade == 3)
        return pal.nodeMissing;
    if (grade == 4)
        return pal.nodeUnknown;
    return m_selected.contains(part.nodeId) ? pal.nodeSelected : pal.nodeUnselected;
}

QString BodyTopologyWidget::gradeText(int id) const {
    if (!m_grades.contains(id))
        return {};
    switch (m_grades.value(id)) {
    case 0:
        return QStringLiteral("正常");
    case 1:
        return QStringLiteral("性能下降");
    case 2:
        return QStringLiteral("异常");
    case 3:
        return QStringLiteral("缺失（窗口内无数据）");
    case 4:
        return QStringLiteral("无法评级（窗口内部分行缺失）");
    default:
        return {};
    }
}

void BodyTopologyWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& pal = plotPalette();

    p.fillRect(rect(), pal.background);
    if (m_parts.isEmpty()) {
        p.setPen(pal.mutedText);
        p.drawText(rect().adjusted(8, 8, -8, -8), Qt::AlignCenter | Qt::TextWordWrap,
                   QStringLiteral("该机型暂无拓扑图"));
        return;
    }

    const QRectF plotRect = rect().adjusted(8, 6, -8, -40);
    const QRectF wb = worldBounds();
    const double scale =
        std::min(plotRect.width() / wb.width(), plotRect.height() / wb.height());

    QFont labelFont = p.font();
    labelFont.setPixelSize(std::clamp(int(scale * 0.42), 9, 12));
    labelFont.setBold(true);
    p.setFont(labelFont);

    for (int i = 0; i < m_parts.size(); ++i) {
        const auto& part = m_parts.at(i);
        const bool hovered = (i == m_hoverIdx);
        QColor fill = partColor(part);
        if (hovered)
            fill = fill.lighter(115);

        const bool selectedGrade = partGrade(part) > 0 && m_selected.contains(part.nodeId);
        p.setPen(QPen(selectedGrade ? pal.nodeSelected
                                    : hovered ? QColor(0x00, 0x3A, 0x66) : QColor(0x1E, 0x1E, 0x1E),
                      selectedGrade ? 2.0 : hovered ? 1.8 : 1.0));
        p.setBrush(fill);

        if (part.circle) {
            const QPointF tl = toScreen(part.poly.at(3), plotRect, wb);
            const QPointF br = toScreen(part.poly.at(1), plotRect, wb);
            p.drawEllipse(QRectF(tl, br).normalized());
        } else {
            QPolygonF screenPoly;
            screenPoly.reserve(part.poly.size());
            for (const auto& pt : part.poly)
                screenPoly << toScreen(pt, plotRect, wb);
            p.drawPolygon(screenPoly);
        }

        // Sensor center dot (h_body_dot: green = online, red = offline)
        const bool online = partOnline(part);
        const double dr = std::max(part.smallDot ? 2.1 : 3.0, part.dotRadius * scale);
        p.setPen(QPen(QColor(0x11, 0x11, 0x11), 0.8));
        p.setBrush(online ? pal.dotOnline : pal.dotOffline);
        p.drawEllipse(toScreen(part.center, plotRect, wb), dr, dr);
    }

    // Draw all numeric ID labels in a second pass so adjacent polygons never clip them.
    for (const auto& part : m_parts) {
        if (!part.hasLabel)
            continue;
        const QPointF lp = toScreen(part.labelPos, plotRect, wb);
        const bool insideDark = (part.nodeId == 0 && (partColor(part).lightness() < 150));
        p.setPen(insideDark ? Qt::white : pal.text);
        p.drawText(QRectF(lp.x() - 14, lp.y() - 9, 28, 18), Qt::AlignCenter, part.label);
    }

    // Two-row compact legend strip at bottom (prevents horizontal crowding).
    QFont lf = p.font();
    lf.setPixelSize(9);
    lf.setBold(false);
    p.setFont(lf);
    auto swatch = [&](double x, double y, QColor c, const QString& text, bool circle) {
        p.setPen(QPen(QColor(0x33, 0x33, 0x33), 0.8));
        p.setBrush(c);
        if (circle)
            p.drawEllipse(QPointF(x + 4, y + 6), 3.6, 3.6);
        else
            p.drawRect(QRectF(x, y + 1.5, 8.5, 8.5));
        p.setPen(pal.text);
        p.drawText(QRectF(x + 12, y, 48, 13), Qt::AlignVCenter | Qt::AlignLeft, text);
    };
    const double row1Y = height() - 32.0;
    const double row2Y = height() - 16.0;
    const double r1X = std::max(6.0, (width() - 196.0) * 0.5);
    swatch(r1X, row1Y, pal.nodeSelected, QStringLiteral("选中"), false);
    swatch(r1X + 46, row1Y, pal.nodeUnselected, QStringLiteral("未选"), false);
    swatch(r1X + 92, row1Y, pal.nodeWarning, QStringLiteral("下降"), false);
    swatch(r1X + 138, row1Y, pal.nodeBad, QStringLiteral("异常"), false);
    const bool incomplete = m_grades.values().contains(3) || m_grades.values().contains(4);
    const double r2X = incomplete ? r1X : std::max(6.0, (width() - 110.0) * 0.5);
    swatch(r2X, row2Y, pal.dotOnline, QStringLiteral("在线"), true);
    swatch(r2X + 46, row2Y, pal.dotOffline, QStringLiteral("离线"), true);
    if (incomplete) {
        swatch(r2X + 92, row2Y, pal.nodeMissing, QStringLiteral("缺失"), false);
        swatch(r2X + 138, row2Y, pal.nodeUnknown, QStringLiteral("无法评级"), false);
    }
}

int BodyTopologyWidget::hitTest(const QPoint& pos) const {
    if (m_parts.isEmpty())
        return -1;
    const QRectF plotRect = rect().adjusted(8, 6, -8, -40);
    const QRectF wb = worldBounds();
    for (int i = int(m_parts.size()) - 1; i >= 0; --i) {
        const auto& part = m_parts.at(i);
        if (part.circle) {
            const QPointF tl = toScreen(part.poly.at(3), plotRect, wb);
            const QPointF br = toScreen(part.poly.at(1), plotRect, wb);
            if (QRectF(tl, br).normalized().contains(pos))
                return i;
        } else {
            QPolygonF screenPoly;
            for (const auto& pt : part.poly)
                screenPoly << toScreen(pt, plotRect, wb);
            if (screenPoly.containsPoint(pos, Qt::OddEvenFill))
                return i;
        }
    }
    return -1;
}

void BodyTopologyWidget::mouseMoveEvent(QMouseEvent* event) {
    const int idx = hitTest(event->pos());
    if (idx != m_hoverIdx) {
        m_hoverIdx = idx;
        setCursor(idx >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    if (idx >= 0) {
        const auto& part = m_parts.at(idx);
        const bool online = partOnline(part);
        const bool sel = m_selected.contains(part.nodeId);
        const int gVal = partGrade(part);
        const QString g = gradeText(m_grades.contains(part.dotId) ? part.dotId : part.nodeId);
        QString tip = QStringLiteral("节点 %1%2\n状态：%3 · %4")
                          .arg(part.dotId)
                          .arg(part.dotId != part.nodeId
                                   ? QStringLiteral("（属主 %1）").arg(part.nodeId)
                                   : QString())
                          .arg(online ? QStringLiteral("在线") : QStringLiteral("离线"),
                               sel ? QStringLiteral("已选") : QStringLiteral("未选"));
        if (!g.isEmpty() && gVal >= 0)
            tip += QStringLiteral("\n评级：%1").arg(g);
        if (part.dotId != part.nodeId ||
            std::any_of(m_parts.cbegin(), m_parts.cend(), [&](const Part& p) {
                return p.nodeId == part.nodeId && p.dotId != p.nodeId;
            }))
            tip += QStringLiteral("\n点选手掌或任一手指会联动整手组 %1").arg(part.nodeId);
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    } else {
        QToolTip::hideText();
    }
}

void BodyTopologyWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton)
        return;
    const int idx = hitTest(event->pos());
    if (idx >= 0)
        emit nodeClicked(m_parts.at(idx).nodeId);
}

} // namespace vd::ui
