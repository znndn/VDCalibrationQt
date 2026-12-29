#pragma once
#include "core/Session.h"
#include <deque>
namespace vd {
struct Selection {
    std::vector<quint8> mask;
    std::vector<int> counts;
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
bool replayComplete(const Session& s, const Selection& selection);
} // namespace vd
