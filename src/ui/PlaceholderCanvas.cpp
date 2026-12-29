#include "ui/PlaceholderCanvas.h"
#include "core/Session.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
PlaceholderCanvas::PlaceholderCanvas(QWidget* parent) : PlaceholderCanvas(QString(), parent) {}
PlaceholderCanvas::PlaceholderCanvas(const QString& text, QWidget* parent)
    : QFrame(parent), label(text) {
    setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setMinimumSize(100, 90);
}
void PlaceholderCanvas::setPlaceholderText(const QString& text) {
    label = text;
    suit = -1;
    data.clear();
    update();
}
void PlaceholderCanvas::plot(QString title, QStringList names, QList<QList<double>> values) {
    setPlaceholderText(title);
    legends = names;
    data = std::move(values);
}
void PlaceholderCanvas::topology(vd::SuitType model, quint32 online, QList<int> selected) {
    suit = int(model);
    mask = online;
    selection = selected;
    update();
}
void PlaceholderCanvas::mousePressEvent(QMouseEvent* e) { last = e->pos(); }
void PlaceholderCanvas::mouseMoveEvent(QMouseEvent* e) {
    if (spatial) {
        yaw += (e->pos().x() - last.x()) * .01;
        pitch += (e->pos().y() - last.y()) * .01;
        last = e->pos();
        update();
    }
}
void PlaceholderCanvas::paintEvent(QPaintEvent* e) {
    QFrame::paintEvent(e);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto ink = palette().color(QPalette::Text), grid = palette().color(QPalette::Mid);
    p.setPen(ink);
    if (suit == 0 || (suit >= 2 && suit <= 4)) {
        const auto model = vd::SuitType(suit);
        auto point = [&](int x, int y) {
            return QPointF(12 + (width() - 24) * x / 100., 12 + (height() - 38) * y / 100.);
        };
        QList<QPointF> pos;
        if (suit == 3) {
            pos = {point(22, 45), point(78, 45)};
        } else
            pos = {point(50, 49), point(50, 26), point(50, 4),  point(30, 30), point(20, 43),
                   point(15, 59), point(70, 30), point(80, 43), point(85, 59), point(37, 62),
                   point(35, 78), point(31, 98), point(63, 62), point(65, 78), point(69, 98),
                   point(40, 22), point(60, 22)};
        QList<int> parent =
            suit == 3 ? QList<int>{-1, -1}
                      : QList<int>{1, 2, -1, 15, 3, 4, 16, 6, 7, 0, 9, 10, 0, 12, 13, 1, 1};
        for (bool left : {false, true}) {
            auto ids = vd::hand(model, left);
            for (int i = 1; i < ids.size(); ++i) {
                pos << point((left ? 100 : 0) + (left ? -1 : 1) * (3 + (i - 1) % 4 * 7),
                             suit == 3 ? 12 + ((i - 1) / 4) * 60 : 68 + ((i - 1) / 4) * 10);
                parent << ids.front();
            }
        }
        p.setPen(QPen(grid, 2));
        for (int i = 0; i < pos.size(); ++i)
            if (parent[i] >= 0)
                p.drawLine(pos[i], pos[parent[i]]);
        auto font = p.font();
        font.setPixelSize(10);
        p.setFont(font);
        for (int i = 0; i < pos.size(); ++i) {
            p.setPen(QPen(selection.contains(i) ? palette().color(QPalette::Highlight) : grid,
                          selection.contains(i) ? 2 : 1));
            p.setBrush(mask & (1u << i) ? QColor("#187954") : palette().color(QPalette::Base));
            p.drawEllipse(pos[i], 8, 8);
            p.setPen(mask & (1u << i) ? Qt::white : ink);
            p.drawText(QRectF(pos[i] - QPointF(10, 9), QSizeF(20, 18)), Qt::AlignCenter,
                       QString::number(i));
        }
        return;
    }
    if (!hasData()) {
        p.drawText(rect().adjusted(8, 8, -8, -8), Qt::AlignCenter | Qt::TextWordWrap, label);
        return;
    }
    QRect area = rect().adjusted(75, 54, -25, -36);
    if (area.width() < 30 || area.height() < 30)
        return;
    p.drawText(15, 23, label);
    QColor colors[] = {QColor("#347fcb"), QColor("#d77716"), QColor("#109269"), QColor("#ab5fa5")};
    int left = 15;
    for (int i = 0; i < legends.size(); ++i) {
        p.setPen(QPen(colors[i % 4], 3));
        p.drawLine(left, 39, left + 18, 39);
        p.setPen(ink);
        p.drawText(left + 24, 44, legends[i]);
        left += 45 + p.fontMetrics().horizontalAdvance(legends[i]);
    }
    double low = data[0][0], high = low;
    for (auto& line : data)
        for (double value : line) {
            low = std::min(low, value);
            high = std::max(high, value);
        }
    if (high - low < 1e-12) {
        high += 1;
        low -= 1;
    }
    int n = int(data[0].size());
    if (spatial && data.size() >= 3) {
        double scale =
            .34 * std::min(area.width(), area.height()) / std::max(std::abs(low), std::abs(high));
        p.setPen(QPen(colors[0], 3));
        for (int i = 0; i < n; ++i) {
            double x = data[0][i], y = data[1][i], z = data[2][i];
            p.drawPoint(area.center() +
                        QPointF((x * std::cos(yaw) - y * std::sin(yaw)) * scale,
                                -(z * std::cos(pitch) +
                                  (x * std::sin(yaw) + y * std::cos(yaw)) * std::sin(pitch)) *
                                    scale));
        }
        return;
    }
    for (int i = 0; i <= 4; ++i) {
        int y = area.bottom() - area.height() * i / 4;
        p.setPen(QPen(grid, 1, Qt::DotLine));
        p.drawLine(area.left(), y, area.right(), y);
        p.setPen(ink);
        p.drawText(0, y - 12, area.left() - 7, 24, Qt::AlignVCenter | Qt::AlignRight,
                   QString::number(low + (high - low) * i / 4, 'g', 5));
    }
    for (int i = 0; i < data.size(); ++i) {
        QPainterPath path;
        int j = 0;
        for (double v : data[i]) {
            QPointF pt(area.left() + j * area.width() / double(std::max(n - 1, 1)),
                       area.bottom() - (v - low) * area.height() / (high - low));
            if (j++)
                path.lineTo(pt);
            else
                path.moveTo(pt);
        }
        p.setPen(QPen(colors[i % 4], 1.5));
        p.drawPath(path);
    }
    p.setPen(ink);
    p.drawText(area.left(), height() - 10, QString("显示 %1 个采样点").arg(n));
}
