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
int gyroSlot(const QString& task);
Session joinGyro(const GyroSegments& sources, bool time, const std::array<double, 3>& measured,
                 int motorId);
GyroSegments splitGyro(const Session& s);
Analysis replayGyro(const Session& s);
Analysis combineGyro(const std::array<std::shared_ptr<Session>, 4>& sources, bool time,
                     const std::array<double, 3>& speed);
} // namespace vd
