#pragma once
#include "core/Session.h"
#include <deque>
namespace vd {
// MotorStopButton 的模长统计界限仅用于诊断，不能用于替代原版选样条件。
inline constexpr double gyroSpeedReference = .03;
struct DirectionSpeed {
    std::array<double, 3> center;
    double sum = 0, minimum = 0, maximum = 0;
    int low = 0;
    int completion = 0;
    double last = 0;
};
struct Selection {
    std::vector<quint8> mask;
    std::vector<int> counts;
    std::vector<DirectionSpeed> directions;
    int initialized = 0, accepted = 0, faces = 0, active = 0, goal = 24, missing = 0;
    bool done = false;
    QString message;
};
class Selector {
  public:
    explicit Selector(const Session& s);
    void add(const Batch& b);
    const Selection& result() const { return out; }

  private:
    void consume(const Batch& batch);
    void addHands(const Batch& batch);
    quint32 leftMask = 0, rightMask = 0;
    Row pendingHand;
    bool still(const Row& r) const;
    bool magnetMoving() const;
    bool takeFace(const Row& r);
    Session meta;
    Selection out;
    int window, initial, elapsed = 0;
    double lastTime = 0;
    bool dynamic, stationary, mag, repair;
    std::deque<Row> history;
    std::vector<Values> sigma, mean;
    std::vector<std::array<double, 3>> centers;
};
Selection selectSamples(const Session& s);
struct ClockCheck {
    QStringList raw, selected;
};
// Compare within one original segment. A jump on an excluded row can still
// straddle two selected samples, so both timelines must be checked separately.
ClockCheck checkClocks(const Session& s, const Selection& selection);
bool replayComplete(const Session& s, const Selection& selection);
} // namespace vd
