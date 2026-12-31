#include "ui/Plot3DWidget.h"
#include "ui/Theme.h"

#include <Eigen/Geometry>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace vd::ui {

namespace {

void drawAsterisk(QPainter& p, const QPointF& c, double r) {
    p.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));
    const double d = r * 0.71;
    p.drawLine(QPointF(c.x() - d, c.y() - d), QPointF(c.x() + d, c.y() + d));
    p.drawLine(QPointF(c.x() - d, c.y() + d), QPointF(c.x() + d, c.y() - d));
}

QString fmt3(double v) {
    if (std::abs(v) < 1e-12)
        return QStringLiteral("0");
    return QString::number(v, 'g', 4);
}

} // namespace

Plot3DWidget::Plot3DWidget(QWidget* parent) : QWidget(parent) {
    setAutoFillBackground(true);
    setMinimumSize(110, 95);
}

bool Plot3DWidget::hasData() const {
    for (const auto& s : m_spec.series)
        if (!s.points.isEmpty())
            return true;
    return false;
}

void Plot3DWidget::setSpec(Plot3DSpec spec) {
    m_spec = std::move(spec);
    for (int i = 0; i < m_spec.series.size(); ++i)
        if (!m_spec.series[i].color.isValid())
            m_spec.series[i].color = plotPalette().seriesColor(i);
    computeBounds();
    update();
}

void Plot3DWidget::setEmptyMessage(const QString& text) {
    m_spec = {};
    m_emptyText = text;
    m_legendHits.clear();
    update();
}

void Plot3DWidget::setCompact(bool compact) {
    m_spec.compact = compact;
    update();
}

void Plot3DWidget::resetView() {
    m_azimuth = std::numbers::pi / 4.0;
    m_elevation = std::asin(1.0 / std::sqrt(3.0));
    m_zoom = 1.0;
    m_pan = QPointF(0, 0);
    update();
}

void Plot3DWidget::computeBounds() {
    Eigen::Vector3d lo(std::numeric_limits<double>::infinity(),
                       std::numeric_limits<double>::infinity(),
                       std::numeric_limits<double>::infinity());
    Eigen::Vector3d hi = -lo;
    bool any = false;
    for (const auto& s : m_spec.series) {
        if (!s.visible)
            continue;
        for (const auto& pt : s.points) {
            if (!pt.allFinite())
                continue;
            lo = lo.cwiseMin(pt);
            hi = hi.cwiseMax(pt);
            any = true;
        }
    }
    if (!any) {
        for (const auto& s : m_spec.series)
            for (const auto& pt : s.points)
                if (pt.allFinite()) {
                    lo = lo.cwiseMin(pt);
                    hi = hi.cwiseMax(pt);
                    any = true;
                }
    }
    if (m_spec.refSphereRadius > 0.0) {
        const Eigen::Vector3d r(m_spec.refSphereRadius, m_spec.refSphereRadius,
                                m_spec.refSphereRadius);
        if (any) {
            lo = lo.cwiseMin(-r);
            hi = hi.cwiseMax(r);
        } else {
            lo = -r;
            hi = r;
            any = true;
        }
    }
    if (!any) {
        m_center.setZero();
        m_halfExtent = 1.0;
        return;
    }
    m_center = 0.5 * (lo + hi);
    const double span = (hi - lo).maxCoeff();
    m_halfExtent = span < 1e-12 ? 1.0 : span * 0.58;
}

bool Plot3DWidget::toggleLegendAt(const QPoint& pos) {
    for (const auto& hit : m_legendHits) {
        if (hit.rect.contains(pos) && hit.seriesIndex >= 0 &&
            hit.seriesIndex < m_spec.series.size()) {
            m_spec.series[hit.seriesIndex].visible = !m_spec.series[hit.seriesIndex].visible;
            computeBounds();
            update();
            return true;
        }
    }
    return false;
}

void Plot3DWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& pal = plotPalette();
    m_legendHits.clear();

    p.fillRect(rect(), pal.background);
    if (m_spec.compact) {
        p.setPen(QPen(QColor(0xD8, 0xD8, 0xD8), 1.0));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

    if (!hasData()) {
        p.setPen(pal.mutedText);
        p.drawText(rect().adjusted(10, 10, -10, -10), Qt::AlignCenter | Qt::TextWordWrap,
                   m_emptyText.isEmpty() ? QStringLiteral("无三维数据") : m_emptyText);
        return;
    }

    QFont baseFont = p.font();
    baseFont.setPointSize(m_spec.compact ? 8 : 9);
    p.setFont(baseFont);

    double topPad = m_spec.compact ? 6.0 : 10.0;
    if (!m_spec.title.isEmpty()) {
        QFont tf = baseFont;
        tf.setBold(true);
        tf.setPointSize(m_spec.compact ? 8 : 10);
        p.setFont(tf);
        p.setPen(pal.title);
        const QStringList lines = m_spec.title.split(QLatin1Char('\n'));
        const double lh = p.fontMetrics().height() + 1.0;
        for (const auto& line : lines) {
            p.drawText(QRectF(6, topPad, width() - 12, lh), Qt::AlignCenter, line);
            topPad += lh;
        }
        p.setFont(baseFont);
    }

    if (m_spec.showLegend && !m_spec.series.isEmpty() && !m_spec.compact) {
        const double lh = p.fontMetrics().height();
        double totalW = 0.0;
        for (const auto& s : m_spec.series)
            totalW += 26.0 + p.fontMetrics().horizontalAdvance(s.name) + 14.0;
        double lx = std::max(12.0, width() * 0.5 - totalW * 0.5);
        const double ly = topPad + 2.0;
        for (int i = 0; i < m_spec.series.size(); ++i) {
            const auto& s = m_spec.series[i];
            const double tw = p.fontMetrics().horizontalAdvance(s.name);
            const QRectF hit(lx - 2, ly - 1, 26.0 + tw + 6.0, lh + 2.0);
            if (hit.right() > width() - 6)
                break;
            QColor c = s.visible ? s.color : QColor(0xB0, 0xB0, 0xB0);
            p.setPen(QPen(c, 2.0));
            if (s.drawLines)
                p.drawLine(QPointF(lx, ly + lh * 0.5), QPointF(lx + 18, ly + lh * 0.5));
            if (s.filledDots) {
                p.setBrush(c);
                p.drawEllipse(QPointF(lx + 9, ly + lh * 0.5), 3.2, 3.2);
            } else if (s.drawMarkers) {
                drawAsterisk(p, QPointF(lx + 9, ly + lh * 0.5), 3.0);
            }
            p.setPen(s.visible ? pal.text : pal.mutedText);
            p.drawText(QRectF(lx + 22, ly, tw + 4, lh), Qt::AlignVCenter | Qt::AlignLeft, s.name);
            m_legendHits.push_back({hit, i});
            lx += 26.0 + tw + 14.0;
        }
        topPad += lh + 8.0;
    }

    const double bottomPad = m_spec.compact ? 10.0 : 24.0;
    const QRectF viewRect(8, topPad, std::max(30.0, width() - 16.0),
                          std::max(30.0, height() - topPad - bottomPad));
    const double scale =
        0.31 * std::min(viewRect.width(), viewRect.height()) * m_zoom;
    const QPointF origin = viewRect.center() + m_pan;

    const double ca = std::cos(m_azimuth), sa = std::sin(m_azimuth);
    const double ce = std::cos(m_elevation), se = std::sin(m_elevation);
    const Eigen::Vector3d fwd(ce * ca, ce * sa, se);
    const Eigen::Vector3d camRight(-sa, ca, 0.0);
    const Eigen::Vector3d camUp = fwd.cross(camRight);

    auto project = [&](const Eigen::Vector3d& world) -> Eigen::Vector3d {
        const Eigen::Vector3d q = (world - m_center) / m_halfExtent;
        return {origin.x() + q.dot(camRight) * scale, origin.y() - q.dot(camUp) * scale,
                q.dot(fwd)};
    };
    auto p2 = [&](const Eigen::Vector3d& world) -> QPointF {
        const auto v = project(world);
        return {v.x(), v.y()};
    };

    // Cube corners in world coordinates
    const Eigen::Vector3d cMin = m_center - Eigen::Vector3d::Constant(m_halfExtent);
    const Eigen::Vector3d cMax = m_center + Eigen::Vector3d::Constant(m_halfExtent);
    auto corner = [&](int ix, int iy, int iz) {
        return Eigen::Vector3d(ix ? cMax.x() : cMin.x(), iy ? cMax.y() : cMin.y(),
                               iz ? cMax.z() : cMin.z());
    };

    // Draw back faces with light tint & gridlines
    struct Face {
        Eigen::Vector3d n;
        int fixedAxis;
        int fixedVal;
    };
    const Face faces[6]{
        {{-1, 0, 0}, 0, 0}, {{1, 0, 0}, 0, 1}, {{0, -1, 0}, 1, 0},
        {{0, 1, 0}, 1, 1},  {{0, 0, -1}, 2, 0}, {{0, 0, 1}, 2, 1},
    };
    auto makeFaceCorner = [&](int axis, int val, int u, int v) {
        int c[3] = {0, 0, 0};
        c[axis] = val;
        int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
        c[a1] = u;
        c[a2] = v;
        return corner(c[0], c[1], c[2]);
    };
    for (const auto& f : faces) {
        if (f.n.dot(fwd) >= 0.0)
            continue;
        QPolygonF poly;
        poly << p2(makeFaceCorner(f.fixedAxis, f.fixedVal, 0, 0))
             << p2(makeFaceCorner(f.fixedAxis, f.fixedVal, 1, 0))
             << p2(makeFaceCorner(f.fixedAxis, f.fixedVal, 1, 1))
             << p2(makeFaceCorner(f.fixedAxis, f.fixedVal, 0, 1));
        p.setPen(QPen(QColor(0xB8, 0xB8, 0xB8), 0.9));
        p.setBrush(QColor(0xFA, 0xFB, 0xFC));
        p.drawPolygon(poly);

        p.setPen(QPen(QColor(0xE2, 0xE2, 0xE2), 0.8, Qt::DotLine));
        for (int k = 1; k < 4; ++k) {
            const double t = k / 4.0;
            const int a1 = (f.fixedAxis + 1) % 3;
            const int a2 = (f.fixedAxis + 2) % 3;
            Eigen::Vector3d pA = cMin, pB = cMin;
            pA[f.fixedAxis] = f.fixedVal ? cMax[f.fixedAxis] : cMin[f.fixedAxis];
            pB[f.fixedAxis] = pA[f.fixedAxis];
            pA[a1] = cMin[a1] + t * (cMax[a1] - cMin[a1]);
            pB[a1] = pA[a1];
            pA[a2] = cMin[a2];
            pB[a2] = cMax[a2];
            p.drawLine(p2(pA), p2(pB));

            pA = cMin;
            pB = cMin;
            pA[f.fixedAxis] = f.fixedVal ? cMax[f.fixedAxis] : cMin[f.fixedAxis];
            pB[f.fixedAxis] = pA[f.fixedAxis];
            pA[a2] = cMin[a2] + t * (cMax[a2] - cMin[a2]);
            pB[a2] = pA[a2];
            pA[a1] = cMin[a1];
            pB[a1] = cMax[a1];
            p.drawLine(p2(pA), p2(pB));
        }
    }

    // Subtle reference sphere wireframe (three principal great circles)
    if (m_spec.refSphereRadius > 0.0) {
        p.setPen(QPen(QColor(0x99, 0x99, 0x99, 150), 0.9, Qt::DashLine));
        const double r = m_spec.refSphereRadius;
        constexpr int seg = 64;
        for (int plane = 0; plane < 3; ++plane) {
            QPainterPath circle;
            for (int i = 0; i <= seg; ++i) {
                const double ang = 2.0 * std::numbers::pi * i / seg;
                Eigen::Vector3d pt = Eigen::Vector3d::Zero();
                pt[plane] = r * std::cos(ang);
                pt[(plane + 1) % 3] = r * std::sin(ang);
                const QPointF sp = p2(pt);
                if (i == 0)
                    circle.moveTo(sp);
                else
                    circle.lineTo(sp);
            }
            p.drawPath(circle);
        }
    }

    // Plot series polylines & depth-sorted markers
    struct DotItem {
        QPointF pt;
        double depth;
        QColor color;
        double size;
        bool filled;
    };
    QVector<DotItem> dots;
    for (const auto& s : m_spec.series) {
        if (!s.visible || s.points.isEmpty())
            continue;
        const int n = int(s.points.size());
        const int step = std::max(1, n / (m_spec.compact ? 600 : 2500));
        if (s.drawLines) {
            QPainterPath path;
            bool started = false;
            for (int i = 0; i < n; i += step) {
                const auto& w = s.points.at(i);
                if (!w.allFinite()) {
                    started = false;
                    continue;
                }
                const QPointF sp = p2(w);
                if (!started) {
                    path.moveTo(sp);
                    started = true;
                } else {
                    path.lineTo(sp);
                }
            }
            p.setPen(QPen(s.color, s.lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        if (s.drawMarkers || s.filledDots) {
            const int mStep =
                s.filledDots ? std::max(1, n / (m_spec.compact ? 500 : 2000))
                             : std::max(1, n / (m_spec.compact ? 90 : 300));
            for (int i = 0; i < n; i += mStep) {
                const auto& w = s.points.at(i);
                if (!w.allFinite())
                    continue;
                const auto pr = project(w);
                dots.push_back({QPointF(pr.x(), pr.y()), pr.z(), s.color,
                                m_spec.compact ? std::max(1.8, s.markerSize * 0.78) : s.markerSize,
                                s.filledDots});
            }
        }
    }
    if (!dots.isEmpty()) {
        std::sort(dots.begin(), dots.end(),
                  [](const DotItem& a, const DotItem& b) { return a.depth < b.depth; });
        for (const auto& d : dots) {
            if (d.filled) {
                p.setPen(Qt::NoPen);
                p.setBrush(d.color);
                p.drawEllipse(d.pt, d.size, d.size);
            } else {
                p.setPen(QPen(d.color, 1.0));
                drawAsterisk(p, d.pt, d.size);
            }
        }
    }

    // Primary axes labels (X/Y/Z on the three edges radiating from farthest corner)
    if (!m_spec.compact) {
        const Eigen::Vector3d lowCorner(fwd.x() >= 0 ? cMin.x() : cMax.x(),
                                        fwd.y() >= 0 ? cMin.y() : cMax.y(), cMin.z());
        const struct AxisDef {
            Eigen::Vector3d end;
            QString name;
            double loVal;
            double hiVal;
            int idx;
        } axes[3]{
            {{fwd.x() >= 0 ? cMax.x() : cMin.x(), lowCorner.y(), lowCorner.z()}, m_spec.xLabel, cMin.x(), cMax.x(), 0},
            {{lowCorner.x(), fwd.y() >= 0 ? cMax.y() : cMin.y(), lowCorner.z()}, m_spec.yLabel, cMin.y(), cMax.y(), 1},
            {{lowCorner.x(), lowCorner.y(), cMax.z()}, m_spec.zLabel, cMin.z(), cMax.z(), 2},
        };
        p.setPen(pal.text);
        const QPointF o2 = p2(lowCorner);
        for (const auto& ax : axes) {
            const QPointF e2 = p2(ax.end);
            p.setPen(QPen(pal.axis, 1.1));
            p.drawLine(o2, e2);
            const QPointF mid = 0.5 * (o2 + e2);
            const QPointF off = (mid - origin);
            const double len = std::hypot(off.x(), off.y());
            const QPointF dir = len > 1e-3 ? off / len : QPointF(0, 1);
            const QPointF labelPt = mid + dir * 20.0;
            p.setPen(pal.text);
            p.drawText(QRectF(labelPt.x() - 36, labelPt.y() - 9, 72, 18), Qt::AlignCenter, ax.name);

            // End tick numeric labels
            const QPointF tickEnd = e2 + dir * 12.0;
            p.setPen(pal.mutedText);
            p.drawText(QRectF(tickEnd.x() - 28, tickEnd.y() - 8, 56, 16), Qt::AlignCenter,
                       fmt3(ax.end[ax.idx]));
        }
        p.setPen(pal.mutedText);
        p.drawText(QRectF(10, height() - 18, width() - 20, 16), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("拖拽旋转 · 滚轮缩放 · Shift/右键平移 · 双击复位"));
    }
}

void Plot3DWidget::mousePressEvent(QMouseEvent* event) {
    m_pressPos = event->pos();
    m_lastPos = event->pos();
    m_moved = false;
    if (event->button() == Qt::LeftButton && !m_spec.compact && toggleLegendAt(event->pos()))
        return;
    if (event->button() == Qt::RightButton ||
        (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ShiftModifier))) {
        m_panning = !m_spec.compact;
        m_dragging = false;
    } else if (event->button() == Qt::LeftButton) {
        m_dragging = !m_spec.compact && m_rotateEnabled;
        m_panning = false;
    }
}

void Plot3DWidget::mouseMoveEvent(QMouseEvent* event) {
    const QPoint d = event->pos() - m_lastPos;
    if ((event->pos() - m_pressPos).manhattanLength() > 3)
        m_moved = true;
    m_lastPos = event->pos();
    if (m_dragging) {
        m_azimuth -= d.x() * 0.012;
        m_elevation = std::clamp(m_elevation + d.y() * 0.012, -1.48, 1.48);
        update();
    } else if (m_panning) {
        m_pan += QPointF(d.x(), d.y());
        update();
    }
}

void Plot3DWidget::mouseReleaseEvent(QMouseEvent* event) {
    const bool wasClick = !m_moved && (event->pos() - m_pressPos).manhattanLength() <= 4;
    m_dragging = false;
    m_panning = false;
    if (event->button() == Qt::LeftButton && wasClick && m_spec.compact)
        emit subplotClicked();
}

void Plot3DWidget::mouseDoubleClickEvent(QMouseEvent*) {
    if (!m_spec.compact)
        resetView();
}

void Plot3DWidget::wheelEvent(QWheelEvent* event) {
    if (m_spec.compact) {
        event->ignore();
        return;
    }
    const double steps = event->angleDelta().y() / 120.0;
    if (steps == 0.0)
        return;
    m_zoom = std::clamp(m_zoom * std::pow(1.12, steps), 0.3, 12.0);
    event->accept();
    update();
}

} // namespace vd::ui
