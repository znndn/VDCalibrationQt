#pragma once
#include "algo/Selection.h"
#include <Eigen/Core>
#include <QMap>
#include <memory>
#include <stdexcept>
namespace vd {
struct EllipsoidError : std::runtime_error {
    explicit EllipsoidError(int round)
        : std::runtime_error(
              QString("第 %1 轮椭球非正定，请检查方向覆盖和数据质量").arg(round).toStdString()),
          iteration(round) {}
    int iteration;
};
using Matrix = Eigen::MatrixXd;
using Vec = Eigen::Vector3d;
using Mat = Eigen::Matrix3d;
using Nine = std::array<double, 9>;
struct Fit {
    Mat w = Mat::Identity();
    Vec bias = Vec::Zero();
    double radius = 0, rate = 1;
    Matrix input, corrected, iterations;
    Eigen::VectorXd targets;
    // 原 GYR 回调在静止零偏修正之前报告动态模长偏差。
    double originalDeviation = 0, fittedDeviation = 0;
    Vec staticAdjustment = Vec::Zero();
    Nine params() const;
    double rmse(bool after) const;
    double normStd() const;
};
Mat symmetric(const Nine& p);
Matrix samples(const Session& s, const Selection& selected, int id, int col, int count = 3);
// Linear offset fit shared by dynamic detection and repair. Only repair has a quality gate.
Fit fitOffset(const Matrix& data, bool mag);
Fit sphere(const Matrix& data, bool mag = false, bool repair = false);
inline constexpr std::array<double, 3> speeds{.173719050009929, .519224461179166, .764623027171845};
struct GyroData {
    std::array<Matrix, 4> segments; // 8000、24000、36000、静止，列为 xyz, host, sensor
    std::array<double, 3> measured{};
    bool time = false;
    Matrix relativeTimes() const;
};
double timeScale(const Matrix& time);
Fit gyro(const GyroData& data);
struct NodeFit {
    int id;
    Fit fit;
};
struct MagComparison;
struct Analysis {
    Selection selection;
    std::vector<NodeFit> results;
    QStringList warnings;
    QMap<int, Matrix> extra;
    QMap<int, Matrix> metrics;
    QMap<int, QString> rejected;
    QMap<int, qsizetype> lowSpeedRows;
    void checkDynamicSpeed(int id, const Matrix& data);
    Matrix motorInput;
    std::shared_ptr<const MagComparison> magComparison;
    bool motorSpeedEligible = false;
    bool wireReplay = false;
    bool clockDiagnostic = false;
    void checkOrigin(const Session& s) {
        if (!wireReplay && s.options.contains("wireReplay")) {
            wireReplay = true;
            warnings << "包含按原始字节重新解码的诊断段，禁止导出参数或下发";
        }
    }
    bool complete(const Session& s) const {
        return !clockDiagnostic && rejected.isEmpty() && lowSpeedRows.isEmpty() &&
               replayComplete(s, selection);
    }
};
Analysis analyze(const Session& s);
} // namespace vd
