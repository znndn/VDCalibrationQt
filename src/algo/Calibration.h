#pragma once
#include "algo/Selection.h"
#include <Eigen/Core>
#include <QMap>
#include <memory>
namespace vd {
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
    Nine params() const;
    double rmse(bool after) const;
};
Mat symmetric(const Nine& p);
Matrix samples(const Session& s, const Selection& selected, int id, int col, int count = 3);
Fit sphere(const Matrix& data, bool mag = false, bool repair = false);
inline constexpr std::array<double, 3> speeds{.173719050009929, .519224461179166, .764623027171845};
struct GyroData {
    std::array<Matrix, 4> segments; // 8000、24000、36000、静止，列为 xyz, host, sensor
    std::array<double, 3> measured{};
    bool time = false;
};
double timeScale(const Matrix& time);
Fit gyro(const GyroData& data);
struct NodeFit {
    int id;
    Fit fit;
};
struct Analysis {
    Selection selection;
    std::vector<NodeFit> results;
    QStringList warnings;
    QMap<int, Matrix> extra;
    Matrix motorInput;
    bool motorSpeedEligible = false;
};
Analysis analyze(const Session& s);
} // namespace vd
