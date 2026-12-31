#pragma once
#include "algo/Calibration.h"
namespace vd {
struct MotorResult {
    double speed = 0, ratio = 0, error = 0, rate = 0, angle = 0;
    int start = 0, end = 0;
};
MotorResult motor(const Matrix& data, int circles);
// Missing or rejected entries use the same zero sentinel as an unmeasured speed slot.
double measuredMotorSpeed(double speed, double circles);
Vec angleError(const Matrix& quaternions);
Analysis analyzeMotion(const Session& s);
using GyroSegments = std::array<std::shared_ptr<Session>, 4>;
// Speeds for one motor and one reference sensor. A missing slot stays zero
// so joinGyro falls back to all three defaults, never a mixed set.
struct MotorRuns {
    int id = -1;
    int node = -1;
    std::array<double, 3> speed{};
    QJsonValue original;
    void add(const Session& run, const GyroSegments& gyro);
};
int gyroSlot(const QString& task);
Session joinGyro(const GyroSegments& sources, bool time, const std::array<double, 3>& measured,
                 int motorId);
GyroSegments splitGyro(const Session& s);
Analysis replayGyro(const Session& s);
// Compare a Full recording with delayed sensors without making a usable calibration.
Analysis auditFullStart(const Session& joined);
// Reproduce the original time fit for a Full recording with selected clock jumps.
Analysis auditFullClock(const Session& joined);
Analysis combineGyro(const std::array<std::shared_ptr<Session>, 4>& sources, bool time,
                     const std::array<double, 3>& speed);
} // namespace vd
