#include "ui/Plot2DWidget.h"
#include "ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>

namespace vd::ui {

namespace {

double niceStep(double range, int targetTicks) {
    if (!(range > 0.0) || !std::isfinite(range))
        return 1.0;
    const double raw = range / std::max(1, targetTicks);
    const double exp10 = std::pow(10.0, std::floor(std::log10(raw)));
    const double frac = raw / exp10;
    double nice = 1.0;
    if (frac <= 1.0)
        nice = 1.0;
    else if (frac <= 2.0)
        nice = 2.0;
    else if (frac <= 5.0)
        nice = 5.0;
    else
        nice = 10.0;
    return nice * exp10;
}

QVector<double> makeTicks(double minVal, double maxVal, int targetTicks) {
    QVector<double> ticks;
    const double span = maxVal - minVal;
    if (!(span > 0.0) || !std::isfinite(span))
        return ticks;
    const double step = niceStep(span, targetTicks);
    const double first = std::ceil(minVal / step - 1e-9) * step;
    for (double v = first; v <= maxVal + step * 1e-9 && ticks.size() < 40; v += step) {
        const double cleaned = std::abs(v) < step * 1e-9 ? 0.0 : v;
        ticks.push_back(cleaned);
    }
    return ticks;
}

QString fmtTick(double v) {
    if (std::abs(v) < 1e-12)
        return QStringLiteral("0");
    return QString::number(v, 'g', 5);
}

void drawAsteriskMarker(QPainter& p, const QPointF& c, double r) {
    p.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));
    const double d = r * 0.72;
    p.drawLine(QPointF(c.x() - d, c.y() - d), QPointF(c.x() + d, c.y() + d));
    p.drawLine(QPointF(c.x() - d, c.y() + d), QPointF(c.x() + d, c.y() - d));
}

} // namespace

Plot2DWidget::Plot2DWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setAutoFillBackground(true);
    setMinimumSize(110, 90);
}

bool Plot2DWidget::hasData() const {
    if (m_mode == Mode::FaceGrid)
        return true;
    if (m_mode != Mode::Series)
        return false;
    for (const auto& s : m_spec.series)
        if (!s.y.isEmpty())
            return true;
    return false;
}

void Plot2DWidget::setSpec(Plot2DSpec spec) {
    m_mode = Mode::Series;
    m_spec = std::move(spec);
    m_spec.hasCustomX = false;
    for (int i = 0; i < m_spec.series.size(); ++i) {
        if (!m_spec.series[i].color.isValid())
            m_spec.series[i].color = plotPalette().seriesColor(i);
        if (!m_spec.series[i].x.isEmpty())
            m_spec.hasCustomX = true;
    }
    if (!hasData()) {
        m_mode = Mode::Empty;
        if (m_emptyText.isEmpty())
            m_emptyText = QStringLiteral("无有效数据");
    } else {
        computeAutoBounds();
        m_xMin = m_autoXMin;
        m_xMax = m_autoXMax;
        m_yMin = m_autoYMin;
        m_yMax = m_autoYMax;
        m_zoomed = false;
    }
    update();
}

void Plot2DWidget::setFaceGrid(FaceGridSpec spec) {
    m_mode = Mode::FaceGrid;
    m_face = std::move(spec);
    update();
}

void Plot2DWidget::setEmptyMessage(const QString& text) {
    m_mode = Mode::Empty;
    m_emptyText = text;
    m_spec = {};
    m_legendHits.clear();
    update();
}

void Plot2DWidget::setCompact(bool compact) {
    m_spec.compact = compact;
    m_face.compact = compact;
    update();
}

void Plot2DWidget::resetView() {
    if (m_mode != Mode::Series)
        return;
    m_xMin = m_autoXMin;
    m_xMax = m_autoXMax;
    m_yMin = m_autoYMin;
    m_yMax = m_autoYMax;
    m_zoomed = false;
    update();
}

double Plot2DWidget::xAt(const Series2D& s, qsizetype idx) const {
    if (idx < s.x.size())
        return s.x.at(idx);
    return double(idx + 1);
}

void Plot2DWidget::computeAutoBounds() {
    double xLo = std::numeric_limits<double>::infinity();
    double xHi = -std::numeric_limits<double>::infinity();
    double yLo = std::numeric_limits<double>::infinity();
    double yHi = -std::numeric_limits<double>::infinity();

    for (const auto& s : m_spec.series) {
        if (!s.visible || s.y.isEmpty())
            continue;
        for (qsizetype i = 0; i < s.y.size(); ++i) {
            const double xv = xAt(s, i);
            const double yv = s.y.at(i);
            if (!std::isfinite(xv) || !std::isfinite(yv))
                continue;
            xLo = std::min(xLo, xv);
            xHi = std::max(xHi, xv);
            yLo = std::min(yLo, yv);
            yHi = std::max(yHi, yv);
        }
    }
    if (!std::isfinite(yLo)) {
        // Fallback to all series if user hid all.
        for (const auto& s : m_spec.series) {
            for (qsizetype i = 0; i < s.y.size(); ++i) {
                const double xv = xAt(s, i);
                const double yv = s.y.at(i);
                if (!std::isfinite(xv) || !std::isfinite(yv))
                    continue;
                xLo = std::min(xLo, xv);
                xHi = std::max(xHi, xv);
                yLo = std::min(yLo, yv);
                yHi = std::max(yHi, yv);
            }
        }
    }
    for (const auto& hl : m_spec.hLines) {
        if (std::isfinite(hl.y)) {
            yLo = std::min(yLo, hl.y);
            yHi = std::max(yHi, hl.y);
        }
    }
    if (m_spec.forceYMinZero)
        yLo = 0.0;
    if (m_spec.fixedYMaxHint > 0.0)
        yHi = std::max(yHi, m_spec.fixedYMaxHint);

    if (!std::isfinite(xLo) || !std::isfinite(yLo)) {
        m_autoXMin = 0.0;
        m_autoXMax = 1.0;
        m_autoYMin = -1.0;
        m_autoYMax = 1.0;
        return;
    }
    if (xHi - xLo < 1e-12) {
        xLo -= 0.5;
        xHi += 0.5;
    }
    double ySpan = yHi - yLo;
    if (ySpan < 1e-12) {
        ySpan = std::max(1.0, std::abs(yHi) * 0.1);
        yLo -= ySpan * 0.5;
        yHi += ySpan * 0.5;
    } else if (!m_spec.forceYMinZero) {
        yLo -= ySpan * 0.06;
        yHi += ySpan * 0.08;
    } else {
        yHi += ySpan * 0.05;
    }
    m_autoXMin = xLo;
    m_autoXMax = xHi;
    m_autoYMin = yLo;
    m_autoYMax = yHi;
}

QRectF Plot2DWidget::plotArea(const QPainter& p) const {
    const int titleLines =
        m_spec.title.isEmpty() ? 0 : m_spec.title.split(QLatin1Char('\n')).size();
    const double lineH = p.fontMetrics().height();
    double top = m_spec.compact ? 8.0 : 12.0;
    if (titleLines > 0)
        top += titleLines * (lineH + 1.0) + (m_spec.compact ? 3.0 : 5.0);
    const bool showLegendRow = m_spec.showLegend && !m_spec.series.isEmpty() && !m_spec.compact;
    if (showLegendRow)
        top += lineH + 6.0;

    const double left = m_spec.compact ? 48.0 : (m_spec.yLabel.isEmpty() ? 58.0 : 72.0);
    const double right = m_spec.compact ? 22.0 : 24.0;
    const double bottom =
        m_spec.compact ? 24.0 : (m_spec.xLabel.isEmpty() ? 28.0 : 40.0);
    return QRectF(left, top, std::max(20.0, width() - left - right),
                  std::max(20.0, height() - top - bottom));
}

bool Plot2DWidget::toggleLegendAt(const QPoint& pos) {
    for (const auto& hit : m_legendHits) {
        if (hit.rect.contains(pos) && hit.seriesIndex >= 0 &&
            hit.seriesIndex < m_spec.series.size()) {
            m_spec.series[hit.seriesIndex].visible = !m_spec.series[hit.seriesIndex].visible;
            if (!m_zoomed) {
                computeAutoBounds();
                m_xMin = m_autoXMin;
                m_xMax = m_autoXMax;
                m_yMin = m_autoYMin;
                m_yMax = m_autoYMax;
            }
            update();
            return true;
        }
    }
    return false;
}

void Plot2DWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& pal = plotPalette();

    p.fillRect(rect(), pal.background);
    if (m_spec.compact) {
        p.setPen(QPen(QColor(0xD8, 0xD8, 0xD8), 1.0));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

    if (m_mode == Mode::FaceGrid) {
        paintFaceGrid(p);
        return;
    }
    if (m_mode == Mode::Empty || !hasData()) {
        p.setPen(pal.mutedText);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   m_emptyText.isEmpty() ? QStringLiteral("无有效数据") : m_emptyText);
        return;
    }
    paintSeries(p);
}

void Plot2DWidget::paintFaceGrid(QPainter& p) {
    const auto& pal = plotPalette();
    const int goal = std::max(1, m_face.goal);
    const int cols = goal <= 6 ? 3 : 6;
    const int rows = (goal + cols - 1) / cols;

    QFont titleFont = p.font();
    titleFont.setBold(true);
    titleFont.setPointSize(m_face.compact ? 9 : 11);
    p.setFont(titleFont);
    p.setPen(pal.title);
    const QString header =
        m_face.title.isEmpty()
            ? QStringLiteral("多面采集进度（已完成 %1 / %2 面）").arg(m_face.faces).arg(goal)
            : QStringLiteral("%1（已完成 %2 / %3 面）")
                  .arg(m_face.title)
                  .arg(m_face.faces)
                  .arg(goal);
    p.drawText(QRectF(12, 8, width() - 24, 24), Qt::AlignCenter, header);

    // Legend strip
    QFont smallFont = p.font();
    smallFont.setBold(false);
    smallFont.setPointSize(8);
    p.setFont(smallFont);
    struct Item {
        QColor color;
        QString label;
    };
    const QVector<Item> legend{
        {pal.faceEmpty, QStringLiteral("未采集")},
        {pal.faceActive, QStringLiteral("采集中")},
        {pal.faceDone, QStringLiteral("已完成")},
        {pal.faceRevisit, QStringLiteral("已重访")},
    };
    double lx = width() * 0.5 - 150.0;
    const double ly = height() - 22.0;
    for (const auto& item : legend) {
        p.setPen(QPen(QColor(0x40, 0x40, 0x40), 1.0));
        p.setBrush(item.color);
        p.drawRect(QRectF(lx, ly, 12, 12));
        p.setPen(pal.text);
        p.drawText(QRectF(lx + 16, ly - 1, 56, 14), Qt::AlignVCenter | Qt::AlignLeft, item.label);
        lx += 76.0;
    }

    const QRectF area(22, 40, std::max(40.0, width() - 44.0), std::max(40.0, height() - 74.0));
    const double cellW = area.width() / cols;
    const double cellH = area.height() / rows;
    const double pad = std::min(cellW, cellH) * 0.08;

    QFont cellFont = p.font();
    cellFont.setPointSize(cellH > 70 ? 11 : 9);
    cellFont.setBold(true);

    for (int idx = 0; idx < goal; ++idx) {
        // MATLAB DetectorMultFace fills column-major bottom-to-top.
        const int col = idx / rows;
        const int rowFromBottom = idx % rows;
        const int row = (rows - 1) - rowFromBottom;
        const int label = idx + 1;
        const int count = idx < m_face.counts.size() ? m_face.counts.at(idx) : 0;

        QColor fill = pal.faceEmpty;
        QColor ink = pal.text;
        if (count >= 50) {
            if (label == m_face.active) {
                fill = pal.faceRevisit;
                ink = QColor(0x11, 0x11, 0x11);
            } else {
                fill = pal.faceDone;
                ink = Qt::white;
            }
        } else if (label == m_face.active || count > 0) {
            fill = pal.faceActive;
            ink = Qt::white;
        }

        const QRectF cell(area.left() + col * cellW + pad, area.top() + row * cellH + pad,
                          cellW - 2 * pad, cellH - 2 * pad);
        p.setPen(QPen(QColor(0x33, 0x33, 0x33), 1.2));
        p.setBrush(fill);
        p.drawRect(cell);

        p.setFont(cellFont);
        p.setPen(ink);
        const int pct = std::min(100, count * 2);
        const QString text =
            count > 0 ? QStringLiteral("面 %1\n%2%").arg(label).arg(pct) : QStringLiteral("面 %1").arg(label);
        p.drawText(cell, Qt::AlignCenter, text);
    }
}

void Plot2DWidget::paintSeries(QPainter& p) {
    const auto& pal = plotPalette();
    m_legendHits.clear();

    QFont baseFont = p.font();
    baseFont.setPointSize(m_spec.compact ? 8 : 9);
    p.setFont(baseFont);

    const QRectF area = plotArea(p);
    m_lastPlotArea = area;
    if (area.width() < 15 || area.height() < 15)
        return;

    // Title
    if (!m_spec.title.isEmpty()) {
        QFont tf = baseFont;
        tf.setBold(true);
        tf.setPointSize(m_spec.compact ? 8 : 10);
        p.setFont(tf);
        p.setPen(pal.title);
        const QStringList lines = m_spec.title.split(QLatin1Char('\n'));
        double ty = m_spec.compact ? 4.0 : 6.0;
        const double lh = p.fontMetrics().height() + 1.0;
        for (const auto& line : lines) {
            p.drawText(QRectF(8, ty, width() - 16, lh), Qt::AlignCenter, line);
            ty += lh;
        }
        p.setFont(baseFont);
    }

    // Legend row (clickable)
    if (m_spec.showLegend && !m_spec.series.isEmpty() && !m_spec.compact) {
        const QStringList lines = m_spec.title.split(QLatin1Char('\n'));
        const double titleH =
            m_spec.title.isEmpty() ? 0.0 : lines.size() * (p.fontMetrics().height() + 2.0) + 6.0;
        const double ly = 8.0 + titleH;
        const double lh = p.fontMetrics().height();
        double totalW = 0.0;
        for (const auto& s : m_spec.series)
            totalW += 26.0 + p.fontMetrics().horizontalAdvance(s.name) + 14.0;
        double lx = std::max(area.left(), area.center().x() - totalW * 0.5);
        for (int i = 0; i < m_spec.series.size(); ++i) {
            const auto& s = m_spec.series[i];
            const double textW = p.fontMetrics().horizontalAdvance(s.name);
            const QRectF hit(lx - 2, ly - 1, 26.0 + textW + 6.0, lh + 2.0);
            if (hit.right() > width() - 6)
                break;
            QColor c = s.visible ? s.color : QColor(0xB0, 0xB0, 0xB0);
            p.setPen(QPen(c, 2.2, s.penStyle));
            p.drawLine(QPointF(lx, ly + lh * 0.5), QPointF(lx + 18, ly + lh * 0.5));
            if (s.markers)
                drawAsteriskMarker(p, QPointF(lx + 9, ly + lh * 0.5), 3.0);
            p.setPen(s.visible ? pal.text : pal.mutedText);
            p.drawText(QRectF(lx + 22, ly, textW + 4, lh), Qt::AlignVCenter | Qt::AlignLeft, s.name);
            m_legendHits.push_back({hit, i});
            lx += 26.0 + textW + 14.0;
        }
    }

    auto mapX = [&](double x) {
        return area.left() + (x - m_xMin) / (m_xMax - m_xMin) * area.width();
    };
    auto mapY = [&](double y) {
        return area.bottom() - (y - m_yMin) / (m_yMax - m_yMin) * area.height();
    };

    // Clip interior for bands, grid, lines, series.
    p.save();
    p.setClipRect(area);

    // Threshold bands (detectStatic / detectDynamic)
    for (const auto& band : m_spec.bands) {
        const double yTop = std::clamp(mapY(band.yMax), area.top(), area.bottom());
        const double yBot = std::clamp(mapY(band.yMin), area.top(), area.bottom());
        if (yBot > yTop && band.color.alpha() > 0) {
            p.fillRect(QRectF(area.left(), yTop, area.width(), yBot - yTop), band.color);
        }
    }

    // Grid lines
    const auto xTicks = makeTicks(m_xMin, m_xMax, m_spec.compact ? 5 : 6);
    const auto yTicks = makeTicks(m_yMin, m_yMax, m_spec.compact ? 4 : 5);
    p.setPen(QPen(pal.grid, 1.0, Qt::DotLine));
    for (double xt : xTicks) {
        const double px = mapX(xt);
        p.drawLine(QPointF(px, area.top()), QPointF(px, area.bottom()));
    }
    for (double yt : yTicks) {
        const double py = mapY(yt);
        p.drawLine(QPointF(area.left(), py), QPointF(area.right(), py));
    }

    // Horizontal reference lines (e.g. mean, mean±2σ, 0.03 rad/s)
    for (const auto& hl : m_spec.hLines) {
        const double py = mapY(hl.y);
        if (py < area.top() - 2 || py > area.bottom() + 2)
            continue;
        p.setPen(QPen(hl.color.isValid() ? hl.color : QColor(0x44, 0x44, 0x44), 1.2, hl.penStyle));
        p.drawLine(QPointF(area.left(), py), QPointF(area.right(), py));
        if (!hl.label.isEmpty() && !m_spec.compact) {
            p.setPen(hl.color.isValid() ? hl.color.darker(120) : pal.text);
            p.drawText(QRectF(area.left() + 4, py - 15, area.width() - 8, 14),
                       Qt::AlignRight | Qt::AlignBottom, hl.label);
        }
    }

    // Vertical reference markers (e.g. MAG divergence batch/row, motor start/end)
    for (const auto& vl : m_spec.vLines) {
        const double px = mapX(vl.x);
        if (px < area.left() - 2 || px > area.right() + 2)
            continue;
        p.setPen(QPen(vl.color.isValid() ? vl.color : QColor(0xCC, 0x00, 0x00), 1.2, vl.penStyle));
        p.drawLine(QPointF(px, area.top()), QPointF(px, area.bottom()));
        if (!vl.label.isEmpty() && !m_spec.compact) {
            p.drawText(QRectF(px + 3, area.top() + 3, 140, 16), Qt::AlignLeft | Qt::AlignTop,
                       vl.label);
        }
    }

    // Series curves (peak-preserving Min-Max decimation when dense)
    const int pxWidth = std::max(1, int(area.width()));
    for (const auto& s : m_spec.series) {
        if (!s.visible || s.y.isEmpty())
            continue;
        const qsizetype n = s.y.size();

        // Find visible index window when x is monotonic (default or sorted).
        qsizetype iStart = 0, iEnd = n;
        if (!m_spec.hasCustomX) {
            iStart = std::max<qsizetype>(0, qsizetype(std::floor(m_xMin)) - 2);
            iEnd = std::min<qsizetype>(n, qsizetype(std::ceil(m_xMax)) + 2);
        }
        const qsizetype visCount = iEnd - iStart;
        if (visCount <= 0)
            continue;

        QPainterPath path;
        bool started = false;
        auto pushPoint = [&](double xv, double yv) {
            if (!std::isfinite(xv) || !std::isfinite(yv)) {
                started = false;
                return;
            }
            const QPointF pt(mapX(xv), mapY(yv));
            if (!started) {
                path.moveTo(pt);
                started = true;
            } else {
                path.lineTo(pt);
            }
        };

        const bool decimate = visCount > pxWidth * 2;
        if (!decimate) {
            for (qsizetype i = iStart; i < iEnd; ++i)
                pushPoint(xAt(s, i), s.y.at(i));
        } else {
            // Bucket into pixel columns preserving first, min, max, last in order.
            struct Bucket {
                bool valid = false;
                double firstX = 0, firstY = 0;
                double minX = 0, minY = 0;
                double maxX = 0, maxY = 0;
                qsizetype minI = 0, maxI = 0;
                double lastX = 0, lastY = 0;
            };
            QVector<Bucket> buckets(pxWidth);
            for (qsizetype i = iStart; i < iEnd; ++i) {
                const double xv = xAt(s, i);
                const double yv = s.y.at(i);
                if (!std::isfinite(xv) || !std::isfinite(yv))
                    continue;
                if (xv < m_xMin || xv > m_xMax)
                    continue;
                int b = int((xv - m_xMin) / (m_xMax - m_xMin) * (pxWidth - 1));
                b = std::clamp(b, 0, pxWidth - 1);
                auto& bk = buckets[b];
                if (!bk.valid) {
                    bk.valid = true;
                    bk.firstX = bk.minX = bk.maxX = bk.lastX = xv;
                    bk.firstY = bk.minY = bk.maxY = bk.lastY = yv;
                    bk.minI = bk.maxI = i;
                } else {
                    if (yv < bk.minY) {
                        bk.minY = yv;
                        bk.minX = xv;
                        bk.minI = i;
                    }
                    if (yv > bk.maxY) {
                        bk.maxY = yv;
                        bk.maxX = xv;
                        bk.maxI = i;
                    }
                    bk.lastX = xv;
                    bk.lastY = yv;
                }
            }
            for (const auto& bk : buckets) {
                if (!bk.valid)
                    continue;
                pushPoint(bk.firstX, bk.firstY);
                if (bk.minI < bk.maxI) {
                    pushPoint(bk.minX, bk.minY);
                    pushPoint(bk.maxX, bk.maxY);
                } else if (bk.maxI < bk.minI) {
                    pushPoint(bk.maxX, bk.maxY);
                    pushPoint(bk.minX, bk.minY);
                }
                pushPoint(bk.lastX, bk.lastY);
            }
        }

        p.setPen(QPen(s.color, s.lineWidth, s.penStyle, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        if (s.markers && visCount <= (m_spec.compact ? 80 : 260)) {
            p.setPen(QPen(s.color, 1.0));
            const double mr = m_spec.compact ? 2.1 : 2.8;
            for (qsizetype i = iStart; i < iEnd; ++i) {
                const double xv = xAt(s, i);
                const double yv = s.y.at(i);
                if (std::isfinite(xv) && std::isfinite(yv))
                    drawAsteriskMarker(p, QPointF(mapX(xv), mapY(yv)), mr);
            }
        }
    }

    // Band labels drawn on top of curves with subtle light halo for legibility.
    for (const auto& band : m_spec.bands) {
        if (band.label.isEmpty())
            continue;
        const double yTop = std::clamp(mapY(band.yMax), area.top(), area.bottom());
        const double yBot = std::clamp(mapY(band.yMin), area.top(), area.bottom());
        if (yBot - yTop < 12.0)
            continue;
        QFont bf = baseFont;
        bf.setBold(true);
        p.setFont(bf);
        const double tw = p.fontMetrics().horizontalAdvance(band.label) + 10.0;
        const QRectF pill(area.center().x() - tw * 0.5, (yTop + yBot) * 0.5 - 8.5, tw, 17.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 195));
        p.drawRoundedRect(pill, 3, 3);
        p.setPen(QColor(0x1E, 0x1E, 0x1E));
        p.drawText(pill, Qt::AlignCenter, band.label);
        p.setFont(baseFont);
    }

    // Hover crosshair (non-compact only)
    if (!m_spec.compact && m_hovering && area.contains(m_hoverPos)) {
        p.setPen(QPen(QColor(0x66, 0x66, 0x66, 160), 1.0, Qt::DashLine));
        p.drawLine(QPointF(m_hoverPos.x(), area.top()), QPointF(m_hoverPos.x(), area.bottom()));
        p.drawLine(QPointF(area.left(), m_hoverPos.y()), QPointF(area.right(), m_hoverPos.y()));
    }
    p.restore();

    // Axes box & ticks
    p.setPen(QPen(pal.axis, 1.0));
    p.drawRect(area);
    p.setPen(pal.text);
    for (double xt : xTicks) {
        const double px = mapX(xt);
        p.drawLine(QPointF(px, area.bottom()), QPointF(px, area.bottom() - 4));
        const double lw = 56.0;
        const double tx = std::clamp(px - lw * 0.5, 2.0, std::max(2.0, width() - lw - 2.0));
        p.drawText(QRectF(tx, area.bottom() + 2, lw, 16), Qt::AlignTop | Qt::AlignHCenter,
                   fmtTick(xt));
    }
    for (double yt : yTicks) {
        const double py = mapY(yt);
        p.drawLine(QPointF(area.left(), py), QPointF(area.left() + 4, py));
        p.drawText(QRectF(2, py - 8, area.left() - 7, 16), Qt::AlignVCenter | Qt::AlignRight,
                   fmtTick(yt));
    }

    if (!m_spec.compact && !m_spec.xLabel.isEmpty()) {
        p.drawText(QRectF(area.left(), height() - 19, area.width(), 17),
                   Qt::AlignCenter, m_spec.xLabel);
    }
    if (!m_spec.compact && !m_spec.yLabel.isEmpty()) {
        p.save();
        p.translate(14, area.center().y());
        p.rotate(-90);
        p.drawText(QRectF(-area.height() * 0.5, -10, area.height(), 18), Qt::AlignCenter,
                   m_spec.yLabel);
        p.restore();
    }

    // Hover numeric readout pill
    if (!m_spec.compact && m_hovering && area.contains(m_hoverPos)) {
        const double hx = m_xMin + (m_hoverPos.x() - area.left()) / area.width() * (m_xMax - m_xMin);
        QStringList rows{QStringLiteral("X = %1").arg(hx, 0, 'g', 6)};
        for (const auto& s : m_spec.series) {
            if (!s.visible || s.y.isEmpty())
                continue;
            qsizetype best = -1;
            double bestDist = std::numeric_limits<double>::infinity();
            if (!m_spec.hasCustomX) {
                best = std::clamp<qsizetype>(qsizetype(std::llround(hx - 1.0)), 0, s.y.size() - 1);
                bestDist = std::abs(xAt(s, best) - hx);
            } else {
                for (qsizetype i = 0; i < s.y.size(); ++i) {
                    const double d = std::abs(xAt(s, i) - hx);
                    if (d < bestDist) {
                        bestDist = d;
                        best = i;
                    }
                }
            }
            if (best >= 0 && std::isfinite(bestDist))
                rows << QStringLiteral("%1: %2").arg(s.name, QString::number(s.y.at(best), 'g', 6));
        }
        const QString tip = rows.join(QLatin1Char('\n'));
        QRectF br = p.fontMetrics().boundingRect(QRect(0, 0, 220, 200), Qt::AlignLeft, tip);
        br.adjust(-6, -4, 6, 4);
        double bx = m_hoverPos.x() + 12;
        double by = m_hoverPos.y() + 12;
        if (bx + br.width() > area.right())
            bx = m_hoverPos.x() - br.width() - 12;
        if (by + br.height() > area.bottom())
            by = m_hoverPos.y() - br.height() - 12;
        br.moveTopLeft(QPointF(std::max(area.left() + 2, bx), std::max(area.top() + 2, by)));
        p.setPen(QPen(QColor(0x99, 0x99, 0x99), 1.0));
        p.setBrush(QColor(255, 255, 245, 240));
        p.drawRoundedRect(br, 3, 3);
        p.setPen(pal.text);
        p.drawText(br.adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignVCenter, tip);
    }
}

void Plot2DWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton)
        return;
    m_pressPos = event->pos();
    m_lastPos = event->pos();
    m_moved = false;
    if (!m_spec.compact && toggleLegendAt(event->pos()))
        return;
    if (m_mode == Mode::Series && !m_spec.compact && m_lastPlotArea.contains(event->pos())) {
        m_dragging = true;
        m_dragXMin = m_xMin;
        m_dragXMax = m_xMax;
        m_dragYMin = m_yMin;
        m_dragYMax = m_yMax;
    }
}

void Plot2DWidget::mouseMoveEvent(QMouseEvent* event) {
    m_hoverPos = event->pos();
    m_hovering = true;
    if (m_dragging && m_lastPlotArea.width() > 1 && m_lastPlotArea.height() > 1) {
        if ((event->pos() - m_pressPos).manhattanLength() > 3)
            m_moved = true;
        const double dx =
            -(event->pos().x() - m_pressPos.x()) / m_lastPlotArea.width() * (m_dragXMax - m_dragXMin);
        const double dy =
            (event->pos().y() - m_pressPos.y()) / m_lastPlotArea.height() * (m_dragYMax - m_dragYMin);
        m_xMin = m_dragXMin + dx;
        m_xMax = m_dragXMax + dx;
        m_yMin = m_dragYMin + dy;
        m_yMax = m_dragYMax + dy;
        m_zoomed = true;
    }
    m_lastPos = event->pos();
    if (!m_spec.compact || m_dragging)
        update();
}

void Plot2DWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const bool wasClick = !m_moved && (event->pos() - m_pressPos).manhattanLength() <= 4;
        m_dragging = false;
        if (wasClick && m_spec.compact)
            emit subplotClicked();
    }
}

void Plot2DWidget::mouseDoubleClickEvent(QMouseEvent*) {
    if (!m_spec.compact)
        resetView();
}

void Plot2DWidget::wheelEvent(QWheelEvent* event) {
    if (m_mode != Mode::Series || m_spec.compact || !m_lastPlotArea.contains(event->position())) {
        event->ignore();
        return;
    }
    const double steps = event->angleDelta().y() / 120.0;
    if (steps == 0.0)
        return;
    const double factor = std::pow(0.85, steps);
    const double rx = std::clamp((event->position().x() - m_lastPlotArea.left()) /
                                     m_lastPlotArea.width(),
                                 0.0, 1.0);
    const double ry = std::clamp((m_lastPlotArea.bottom() - event->position().y()) /
                                     m_lastPlotArea.height(),
                                 0.0, 1.0);
    const double cx = m_xMin + rx * (m_xMax - m_xMin);
    const double cy = m_yMin + ry * (m_yMax - m_yMin);
    const double newW = (m_xMax - m_xMin) * factor;
    const double newH = (m_yMax - m_yMin) * factor;
    if (newW < 1e-9 || newH < 1e-9 || newW > 1e12 || newH > 1e12)
        return;
    m_xMin = cx - rx * newW;
    m_xMax = m_xMin + newW;
    m_yMin = cy - ry * newH;
    m_yMax = m_yMin + newH;
    m_zoomed = true;
    event->accept();
    update();
}

void Plot2DWidget::leaveEvent(QEvent*) {
    m_hovering = false;
    if (!m_spec.compact)
        update();
}

} // namespace vd::ui
