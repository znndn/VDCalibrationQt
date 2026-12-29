#include "algo/Diagnostics.h"
#include "protocol/Parameters.h"
#include <iostream>
using namespace vd;
int main() {
    try {
        auto s = example("basic");
        auto normal = diagnose(s);
        require(normal.extra[1](0) == 0 && normal.extra[4](2) == 2, "normal / stuck MAG");
        require(normal.complete(s) && normal.metrics[4](0, 8) > 250 &&
                    normal.selection.accepted == 360,
                "frozen second difference counts");
        s.batches[0].rows[0].present = 2;
        auto partial = diagnose(s);
        require(!partial.complete(s) && partial.extra[4](1) == 4 && !partial.metrics.contains(4),
                "one carried sample must not yield a grade");
        for (auto& b : s.batches)
            for (auto& r : b.rows) {
                r.present = 2;
                r.samples[0][0] = 1;
            }
        s.batches[120].rows[0].present = 18;
        auto bad = diagnose(s);
        require(!bad.complete(s) && bad.extra[1](0) == 2 && bad.extra[4](0) == 3, "late node");
        s = example("repairGyr");
        auto r = analyze(s);
        require(r.selection.done && r.selection.accepted >= 300, "static correction");
        ValuesById p;
        p.insert(1, Params{});
        p.insert(4, Params{});
        auto merged = merge(p, r, s.task, false);
        require(merged[1].raw[0] == identity && std::abs(merged[1].raw[1][0] + .001) < .00001,
                "merge");
        require(parameterGrade(identity, 0, false) == 1, "identity");
        auto c = identity;
        c[3] = 1.5;
        require(parameterGrade(c, 2, false) == 2, "parameter");
        s = example("detectStatic");
        auto a = diagnose(s);
        require(a.selection.faces == 6 && a.selection.done, "six faces");
        require(a.extra[1](0) == 1 && a.extra[4](0) == 2 && a.extra[1](1) == 1 &&
                    a.extra[4](1) == 2,
                "static thresholds");
        s = example("detectDynamic");
        auto dyn = diagnose(s);
        require(dyn.selection.done && dyn.extra[1](2) == 0 && dyn.extra[4](2) == 1,
                "dynamic detection must not use the repair cutoff");
        require(dyn.metrics[1](4) > .3 && dyn.metrics[1](3) < .001 && dyn.complete(s),
                "distinct metrics");
        s.task = "repairMag";
        auto rejected = analyze(s);
        require(!rejected.complete(s) && rejected.rejected.contains(1) &&
                    rejected.results.size() == 1 && rejected.results.front().id == 4 &&
                    rejected.metrics[1](0) > .2,
                "reject a single bad repair without losing peer data");
        try {
            merge(p, rejected, s.task, false);
            return 2;
        } catch (const std::runtime_error&) {
        }
        s.task = "detectDynamic";
        for (auto& b : s.batches)
            for (auto& row : b.rows) {
                row.samples[0][8] = 0;
                row.samples[1][6] += .03;
            }
        dyn = diagnose(s);
        require(!dyn.complete(s) && dyn.extra[1](2) == 4 && dyn.extra[4](2) == 2 &&
                    dyn.rejected.contains(1) && !dyn.metrics.contains(1),
                "planar motion is inconclusive, high bias is abnormal");
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
