#pragma once

#include <QColor>
#include <QIcon>
#include <QPair>
#include <QVector>

class QApplication;

namespace vd::ui {

struct PlotPalette {
    QColor background{0xFF, 0xFF, 0xFF};
    QColor panel{0xF4, 0xF4, 0xF4};
    QColor axis{0x26, 0x26, 0x26};
    QColor grid{0xDC, 0xDC, 0xDC};
    QColor text{0x1A, 0x1A, 0x1A};
    QColor mutedText{0x59, 0x59, 0x59};
    QColor title{0x11, 0x11, 0x11};
    // MATLAB R2014b+ default color order on white background.
    QVector<QColor> series{
        QColor(0x00, 0x72, 0xBD), // blue
        QColor(0xD9, 0x53, 0x19), // orange
        QColor(0xED, 0xB1, 0x20), // yellow-gold
        QColor(0x7E, 0x2F, 0x8E), // purple
        QColor(0x77, 0xAC, 0x30), // green
        QColor(0x4D, 0xBE, 0xEE), // cyan
        QColor(0xA2, 0x14, 0x2F), // crimson
    };
    // Semantic colors matching VDCalibrationTools.fig / plot_mini.m / DetectorMultFace.m.
    QColor nodeSelected{0x00, 0x72, 0xBD};
    QColor nodeUnselected{0xFB, 0xE8, 0x70};
    QColor nodeWarning{0xF5, 0xA6, 0x23};
    QColor nodeBad{0xE0, 0x3A, 0x3A};
    QColor nodeMissing{0xD1, 0xD5, 0xDB};
    QColor nodeUnknown{0x93, 0x33, 0xEA};
    QColor dotOnline{0x1F, 0xA3, 0x4A};
    QColor dotOffline{0xDC, 0x26, 0x26};

    QColor faceEmpty{0xFF, 0xFF, 0xFF};
    QColor faceActive{0x25, 0x63, 0xEB};
    QColor faceDone{0xDC, 0x26, 0x26};
    QColor faceRevisit{0xFA, 0xCC, 0x15};

    QColor bandGood{0xFF, 0xFF, 0xFF, 0};
    QColor bandWarn{0xFF, 0xEE, 0x55, 130};
    QColor bandBad{0xFF, 0x6E, 0x6E, 125};

    QColor seriesColor(int index) const {
        if (series.isEmpty())
            return axis;
        return series.at((index % series.size() + series.size()) % series.size());
    }
};

const PlotPalette& plotPalette();

// Forces the crisp white/light MATLAB-inspired palette (no dark mode toggle).
void applyLightTheme(QApplication& app);

// Matches MATLAB VDCalibrationTools.m getPlotNum(plot_num).
QPair<int, int> getPlotNum(int count);

// Pure QPainter icons (avoids adding Qt6Svg runtime dependency).
QIcon makeRotate3dIcon();
QIcon makePopoutIcon();

} // namespace vd::ui
