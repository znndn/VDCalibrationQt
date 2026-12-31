#include "ui/Theme.h"

#include <QApplication>
#include <QPalette>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace vd::ui {

const PlotPalette& plotPalette() {
    static const PlotPalette palette;
    return palette;
}

void applyLightTheme(QApplication& app) {
    app.setStyle(QStringLiteral("Fusion"));

    QPalette pal;
    const QColor window(0xF0, 0xF0, 0xF0);
    const QColor base(0xFF, 0xFF, 0xFF);
    const QColor altBase(0xF7, 0xF8, 0xFA);
    const QColor button(0xF0, 0xF0, 0xF0);
    const QColor text(0x1A, 0x1A, 0x1A);
    const QColor muted(0x78, 0x78, 0x78);
    const QColor highlight(0x00, 0x72, 0xBD);

    pal.setColor(QPalette::Window, window);
    pal.setColor(QPalette::WindowText, text);
    pal.setColor(QPalette::Base, base);
    pal.setColor(QPalette::AlternateBase, altBase);
    pal.setColor(QPalette::ToolTipBase, QColor(0xFF, 0xFF, 0xF0));
    pal.setColor(QPalette::ToolTipText, text);
    pal.setColor(QPalette::Text, text);
    pal.setColor(QPalette::Button, button);
    pal.setColor(QPalette::ButtonText, text);
    pal.setColor(QPalette::BrightText, Qt::red);
    pal.setColor(QPalette::Link, highlight);
    pal.setColor(QPalette::Highlight, highlight);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Mid, QColor(0xC2, 0xC2, 0xC2));
    pal.setColor(QPalette::Dark, QColor(0x9E, 0x9E, 0x9E));
    pal.setColor(QPalette::Light, base);

    pal.setColor(QPalette::Disabled, QPalette::Text, muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, muted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    pal.setColor(QPalette::Disabled, QPalette::Base, QColor(0xF3, 0xF3, 0xF3));

    // Keep list selection visible even when unfocused.
    pal.setColor(QPalette::Inactive, QPalette::Highlight, highlight);
    pal.setColor(QPalette::Inactive, QPalette::HighlightedText, Qt::white);

    app.setPalette(pal);

    // Compact, MATLAB-faithful light stylesheet with semantic action colors.
    const QString qss = QStringLiteral(R"(
QMainWindow, QDialog {
    background-color: #F0F0F0;
    color: #1A1A1A;
}
QMenuBar {
    background-color: #F4F4F4;
    border-bottom: 1px solid #D4D4D4;
}
QMenuBar::item:selected {
    background-color: #DCEAF7;
}
QMenu {
    background-color: #FFFFFF;
    border: 1px solid #C8C8C8;
}
QMenu::item:selected {
    background-color: #0072BD;
    color: #FFFFFF;
}
QToolBar {
    background-color: #F4F4F4;
    border-bottom: 1px solid #D4D4D4;
    spacing: 4px;
    padding: 2px 4px;
}
QToolButton {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 3px;
    padding: 3px 6px;
    color: #1A1A1A;
}
QToolButton:hover {
    background-color: #E3EDF6;
    border-color: #A8C8E4;
}
QToolButton:checked {
    background-color: #CCE4F7;
    border-color: #0072BD;
    color: #004E82;
}
QGroupBox {
    background-color: #F4F4F4;
    border: 1px solid #C6C6C6;
    border-radius: 3px;
    margin-top: 8px;
    padding-top: 6px;
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 8px;
    padding: 0 3px;
    color: #1A1A1A;
}
QGroupBox#outerFrameBox {
    background-color: #F0F0F0;
    border: 1px solid #B8B8B8;
    margin-top: 10px;
}
QGroupBox#outerFrameBox::title {
    subcontrol-position: top center;
    color: #0000CC;
    font-weight: bold;
    font-size: 12pt;
    padding: 0 6px;
}
QPushButton {
    background-color: #F0F0F0;
    border: 1px solid #ADADAD;
    border-radius: 3px;
    padding: 3px 8px;
    color: #1A1A1A;
    min-height: 20px;
}
QPushButton:hover {
    background-color: #E5F1FB;
    border-color: #0078D7;
}
QPushButton:pressed {
    background-color: #CCE4F7;
    border-color: #005499;
}
QPushButton:disabled {
    background-color: #EBEBEB;
    border-color: #CCCCCC;
    color: #888888;
}
QPushButton:checked {
    background-color: #CCE4F7;
    border-color: #0072BD;
}
QPushButton#resetButton,
QPushButton#accRepairButton,
QPushButton#magRepairButton,
QPushButton#gyrRepairButton {
    background-color: #FF6666;
    border: 1px solid #CC3333;
    color: #111111;
    font-weight: 600;
}
QPushButton#resetButton:hover,
QPushButton#accRepairButton:hover,
QPushButton#magRepairButton:hover,
QPushButton#gyrRepairButton:hover {
    background-color: #FF4D4D;
}
QPushButton#resetButton:disabled,
QPushButton#accRepairButton:disabled,
QPushButton#magRepairButton:disabled,
QPushButton#gyrRepairButton:disabled {
    background-color: #F2B5B5;
    border-color: #D49090;
    color: #555555;
}
QPushButton#calibraModeToggleButton {
    background-color: #99FF66;
    border: 1px solid #5AA832;
    color: #111111;
    font-weight: 600;
}
QPushButton#calibraModeToggleButton:checked {
    background-color: #66E033;
    border: 1px solid #3A801A;
    color: #111111;
}
QPushButton#firstClearButton {
    background-color: #66F0F0;
    border: 1px solid #2A9D9D;
    color: #111111;
}
QPushButton#firstClearButton:hover {
    background-color: #3DE6E6;
}
QPushButton#secClearButton {
    background-color: #FF99C8;
    border: 1px solid #C45C8D;
    color: #111111;
}
QPushButton#secClearButton:hover {
    background-color: #FF7FB9;
}
QPushButton#pauseDataButton:checked {
    background-color: #008000;
    border-color: #005A00;
    color: #FFFFFF;
}
QLabel#infoTextLabel {
    background-color: #D4D0C8;
    border: 1px solid #A8A39B;
    border-radius: 2px;
    color: #111111;
    font-size: 11pt;
    font-weight: bold;
    padding: 2px 8px;
}
QLabel#infoTextLabel[state="error"] {
    background-color: #FFE4E4;
    border-color: #D9534F;
    color: #9B1C1C;
}
QLabel#infoTextLabel[state="active"] {
    background-color: #DCEEFD;
    border-color: #0072BD;
    color: #0B4F8A;
}
QLabel#infoTextLabel[state="ok"] {
    background-color: #DCF5E3;
    border-color: #2E8B57;
    color: #145A32;
}
QLabel#lenWarningLabel {
    color: #CC0000;
    font-weight: bold;
}
QPlainTextEdit, QTextEdit, QLineEdit, QComboBox, QListWidget, QTableWidget {
    background-color: #FFFFFF;
    color: #1A1A1A;
    border: 1px solid #BFBFBF;
    border-radius: 2px;
    selection-background-color: #0072BD;
    selection-color: #FFFFFF;
}
QComboBox QAbstractItemView {
    background-color: #FFFFFF;
    color: #1A1A1A;
    selection-background-color: #0072BD;
    selection-color: #FFFFFF;
}
QHeaderView::section {
    background-color: #F2F2F2;
    color: #1A1A1A;
    border: none;
    border-right: 1px solid #D8D8D8;
    border-bottom: 1px solid #C8C8C8;
    padding: 3px 6px;
    font-weight: 600;
}
QTabWidget::pane {
    background-color: #FFFFFF;
    border: 1px solid #C6C6C6;
    top: -1px;
}
QTabBar::tab {
    background-color: #EBEBEB;
    color: #333333;
    border: 1px solid #C6C6C6;
    border-bottom: none;
    border-top-left-radius: 3px;
    border-top-right-radius: 3px;
    padding: 3px 7px;
    margin-right: 1px;
    font-size: 8.5pt;
}
QTabBar::tab:selected {
    background-color: #FFFFFF;
    color: #0072BD;
    font-weight: 600;
}
QTabBar::tab:hover:!selected {
    background-color: #E2EEF8;
}
QSplitter::handle {
    background-color: #E0E0E0;
}
QSplitter::handle:horizontal {
    width: 4px;
}
QSplitter::handle:vertical {
    height: 4px;
}
QStatusBar {
    background-color: #F4F4F4;
    border-top: 1px solid #D4D4D4;
    color: #333333;
}
QScrollArea {
    background-color: #FFFFFF;
    border: none;
}
)");
    app.setStyleSheet(qss);
}

QPair<int, int> getPlotNum(int count) {
    if (count <= 0)
        return {1, 1};
    int goodNum = count;
    auto isPrime = [](int v) {
        if (v < 2)
            return false;
        for (int i = 2; i * i <= v; ++i)
            if (v % i == 0)
                return false;
        return true;
    };
    while (isPrime(goodNum) && count > 3)
        ++goodNum;
    int rows = 1;
    int cols = goodNum;
    int bestDiff = goodNum;
    for (int i = 1; i * i <= goodNum; ++i) {
        if (goodNum % i == 0) {
            int j = goodNum / i;
            if (j - i < bestDiff) {
                rows = i;
                cols = j;
                bestDiff = j - i;
            }
        }
    }
    return {rows, cols};
}

QIcon makeRotate3dIcon() {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Wireframe cube
    p.setPen(QPen(QColor(0x00, 0x72, 0xBD), 1.6));
    const QPolygonF top{QPointF(12, 4), QPointF(18, 7.5), QPointF(12, 11), QPointF(6, 7.5)};
    p.drawPolygon(top);
    p.drawLine(QPointF(6, 7.5), QPointF(6, 14.5));
    p.drawLine(QPointF(18, 7.5), QPointF(18, 14.5));
    p.drawLine(QPointF(12, 11), QPointF(12, 18));
    p.drawLine(QPointF(6, 14.5), QPointF(12, 18));
    p.drawLine(QPointF(18, 14.5), QPointF(12, 18));

    // Orbit arrow around bottom
    p.setPen(QPen(QColor(0xD9, 0x53, 0x19), 1.7));
    p.drawArc(QRectF(2.5, 13.0, 19.0, 8.0), 195 * 16, 150 * 16);
    QPainterPath arrow;
    arrow.moveTo(20.6, 17.5);
    arrow.lineTo(17.5, 18.8);
    arrow.lineTo(19.0, 15.8);
    arrow.closeSubpath();
    p.setBrush(QColor(0xD9, 0x53, 0x19));
    p.setPen(Qt::NoPen);
    p.drawPath(arrow);
    return QIcon(pm);
}

QIcon makePopoutIcon() {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(0x33, 0x33, 0x33), 1.5));
    p.drawRect(QRectF(3, 6, 10, 11));
    p.drawLine(QPointF(9, 11), QPointF(16, 4));
    p.drawLine(QPointF(11.5, 4), QPointF(16, 4));
    p.drawLine(QPointF(16, 4), QPointF(16, 8.5));
    return QIcon(pm);
}

} // namespace vd::ui
