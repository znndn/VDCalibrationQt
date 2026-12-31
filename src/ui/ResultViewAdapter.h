#pragma once

#include "core/Report.h"
#include "ui/FigureGridWidget.h"
#include <QColor>
#include <QMap>
#include <QStringList>
#include <QVector>

namespace vd::ui {

struct GateBadge {
    QString text;
    enum class Kind { Neutral, Ok, Warn, Danger };
    Kind kind = Kind::Neutral;
    QString tooltip;
};

struct DataViewOptions {
    int dataMenuIndex = 0; // 0=ACC, 1=GYR, 2=MAG, 3=Quat, 4=Time
    QString dataLabel;
    bool norm = false;
    bool ad = false;
    int plotLen = 500;
};

struct ResultBundle {
    QVector<FigurePageSpec> pages;
    QMap<int, int> nodeGrades; // Worst grade per node for mannequin coloring.
    QVector<GateBadge> gates;
    QStringList paramHeaders;
    QVector<QStringList> paramRows;
    bool isDetection = false;
    bool clockWarning = false;
    bool hasResults = false;
};

// Pure read-only view adapter. Does NOT alter any algorithm, threshold, or protocol state.
ResultBundle buildResultBundle(const Session& s, const Analysis& a, const QList<int>& selectedIds,
                               const DataViewOptions& viewOpts, bool isReplay);

// Helper for live capture face-grid or raw multi-node view on axes2.
Plot2DSpec buildLiveNodePlot(const Session& s, int id, const DataViewOptions& opts);

} // namespace vd::ui
