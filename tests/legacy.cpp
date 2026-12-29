#include "core/Legacy.h"
#include "algo/Motion.h"
#include <QTemporaryDir>
#include <iostream>
using namespace vd;
int main() {
    try {
        QTemporaryDir d;
        Session s = example();
        s.batches.resize(12);
        s.batches.back().rows.pop_back();
        auto path = d.filePath("data.mat");
        writeMat(path, exportRecording(s, 11));
        auto v = readMat(path);
        auto r = importRecording(v, s.model, s.hz, s.mode);
        require(r.nodes == s.nodes && r.size() == 35 && r.batches.size() == 12 &&
                    r.batches.back().rows.back().samples == s.batches.back().rows.back().samples,
                "MAT tail");
        auto full = example();
        auto a = analyze(full);
        path = d.filePath("param.mat");
        writeMat(path, exportParams(full, a));
        auto p = importParams(readMat(path));
        require(!p.values.contains(0) && !p.available.contains(0), "empty cell");
        require(p.nodes == full.nodes && p.need == 1 &&
                    p.values[4].raw[0] == a.results.back().fit.params(),
                "CanAll");
        auto values = readMat(path);
        auto& root = values["CalibrationParam"].fields;
        root["MotorList"].data = {7};
        MatValue entry;
        for (auto name : {"Speed8000", "Speed24000", "Speed36000"}) {
            auto& speed = entry.fields[name].fields;
            speed["MotorSpeed"].data = {.52};
            speed["CirclesNum"].data = {10};
        }
        auto& middle = entry.fields["Speed24000"].fields;
        middle["CirclesNum"].data = {5};
        middle["MotorSpeed"].data = {10473.};
        root["MotorParam"].cells = {entry};
        auto measured = importParams(values).motors.value(7);
        require(measured == std::array<double, 3>{.52, 0, .52}, "five-turn MAT speed");
        GyroSegments sources{};
        sources[0] = std::make_shared<Session>(example("gyr8000"));
        require(!joinGyro(sources, false, measured, 7).options["measured"].toBool(),
                "incomplete MAT speed must fall back to defaults");
        middle.remove("CirclesNum");
        root["MotorParam"].cells = {entry};
        require(importParams(values).motors.value(7)[1] == 0, "MAT missing turn count");
        v.remove("SaveAllData_2");
        try {
            importRecording(v, s.model, s.hz, s.mode);
            return 2;
        } catch (std::exception&) {
        }
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
