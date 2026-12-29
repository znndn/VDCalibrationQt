#include "algo/Diagnostics.h"
#include "protocol/Parameters.h"
#include <iostream>
using namespace vd;
int main() {
    try {
        auto s = example("basic");
        auto normal = diagnose(s);
        require(normal.extra[1](0) == 0, "normal");
        for (auto& b : s.batches)
            for (auto& r : b.rows) {
                r.present = 2;
                r.samples[0][0] = 1;
            }
        auto bad = diagnose(s);
        require(bad.extra[1](0) == 2 && bad.extra[4](0) == 3, "hardware");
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
        s = example("repairMag");
        s.task = "detectDynamic";
        require(diagnose(s).selection.done, "dynamic");
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
