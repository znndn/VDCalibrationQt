#include "protocol/Parameters.h"
#include <QTemporaryDir>
#include <iostream>
using namespace vd;
int main() {
    try {
        Backup b{SuitType::VDSuitFull, "mock", {}};
        Params p;
        p.reserved = 0xabcd;
        auto gs = groups(b.model, {1, 5});
        for (auto& g : gs)
            for (int i : g.ids)
                b.values[i] = p;
        auto v = b.values;
        v[1].raw[0][0] = -.00015;
        v[5].time = 1.000000003;
        QTemporaryDir temp;
        auto file = temp.filePath("original.vdbackup");
        b.save(file);
        b = Backup::load(file);
        auto plan = changes(b, v, gs, 9);
        require(plan.steps.size() == 2, "diff");
        auto next = plan.steps.first().after;
        require(next[1].raw[0][0] == -.0001 || next[1].raw[0][0] == -.0002, "round");
        auto all = gs[0].write(0, next, nullptr);
        auto t = gs[0].write(4, next, nullptr);
        require(t.size() == 35 && all.size() == 68 &&
                    gs[0].decode(all.mid(10, 56), t.mid(9, 4)) == next,
                "round trip");
        require(plan.steps.back().after[17] == p && gs[1].write(4, v, nullptr).size() == 35,
                "hand");
        for (int mode = 0; mode < 6; ++mode) {
            auto current = b.values;
            int sent = 0;
            Transport io{[&](auto& g) {
                             ValuesById r;
                             for (int id : g.ids)
                                 r[id] = current[id];
                             return r;
                         },
                         [&](auto& c) {
                             ++sent;
                             if (mode == 1)
                                 throw std::runtime_error("timeout");
                             if (mode == 2 || (mode == 3 && sent == 2))
                                 return false;
                             if (mode != 4)
                                 for (int id : c.group.ids)
                                     current[id] = c.after[id];
                             return true;
                         },
                         [&](auto&) { return true; }};
            auto r = commitPlan(plan, b, mode == 5 ? "" : "mock", io);
            require((mode == 0) == r.error.isEmpty(), "protection");
            require(sent == (mode == 5 ? 0 : mode == 0 || mode == 3 ? 2 : 1), "stop on failure");
            if (mode == 3)
                require(r.verified == 1, "partial");
        }
        v[1].raw[0][0] = -3.2768;
        try {
            changes(b, v, gs, 1);
            return 2;
        } catch (std::exception&) {
        }
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
