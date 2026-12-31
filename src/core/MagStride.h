#pragma once
#include "algo/Calibration.h"

namespace vd {
// Offline comparison only. No device, parameter plan or session changes.
struct MagEvaluation {
    Nine params{};
    double radius = 0, rmse = 0;
    Matrix corrected;
    Eigen::VectorXd residual;
    QString failure;
    int invalidIteration = 0; // 0 有效，1–5 首轮非正定，-1 其他失败
};
struct MagNodeComparison {
    int id;
    MagEvaluation legacy, layout;
};
struct MagComparison {
    Selection legacy, layout;
    qsizetype overlap = 0, different = 0, firstBatch = 0, firstRow = 0;
    double firstTime = 0;
    std::vector<MagNodeComparison> nodes;
};
MagComparison compareMagStride(Session s);
QString writeMagComparison(const QString& dir, const Session& s, const MagComparison& result);
} // namespace vd
