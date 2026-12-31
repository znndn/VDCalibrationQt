#include "core/Legacy.h"
#include "algo/Motion.h"
#include <QTemporaryDir>
#include <iostream>
using namespace vd;
template <class F> static void reject(F f, const char* what) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(what);
}
static void verifyRecording(const QTemporaryDir& d) {
    for (auto model :
         {SuitType::VDSuit, SuitType::VDSuitFull, SuitType::mHandPro, SuitType::DreamsCapX1})
        for (auto task : {"basic", "repairAcc", "acc"}) {
            auto s = example(task);
            s.model = model;
            s.nodes = {0, nodeCount(model) - 1};
            s.batches.resize(12);
            s.batches[1].rows.clear();
            s.batches[3].t = s.batches[2].t;
            s.batches.back().rows.clear();
            s.options["capture"] = QJsonObject{{"incomplete", true}};
            s.options["device"] = "合成 设备";
            for (auto& batch : s.batches)
                for (auto& row : batch.rows)
                    row.present = 1u | (1u << s.nodes.last());
            auto& first = s.batches.front().rows;
            first[0].present = 1;
            first[1].samples[0].fill(0);
            auto file = d.filePath(QString("%1_%2.mat").arg(int(model)).arg(task));
            writeMat(file, exportRecording(s, 4));
            auto values = readMat(file);
            auto restored = importRecording(values);
            require(restored.nodes == s.nodes && restored.task == task && restored.model == model &&
                        restored.mode == s.mode && restored.hz == s.hz && !restored.captureOk() &&
                        restored.options["device"] == s.options["device"] &&
                        restored.batches.size() == s.batches.size(),
                    "MAT metadata");
            for (size_t i = 0; i < s.batches.size(); ++i) {
                auto& a = s.batches[i];
                auto& b = restored.batches[i];
                require(a.t == b.t && a.rows.size() == b.rows.size(), "MAT empty and tied batches");
                for (size_t k = 0; k < a.rows.size(); ++k)
                    require(a.rows[k].samples == b.rows[k].samples &&
                                a.rows[k].present == b.rows[k].present &&
                                a.rows[k].tail == b.rows[k].tail,
                            "MAT exact frames");
            }
            reject([&] { importRecording(values, model, s.hz + 1, s.mode); },
                   "conflicting metadata");
            auto bad = values;
            bad["Param"].fields["VDQt"].fields["batches"].data.back() = 1;
            reject([&] { importRecording(bad); }, "unbalanced batch table");
            values["Param"].fields.remove("VDQt");
            reject([&] { importRecording(values); }, "silently inferred header");
            auto legacy = importRecording(values, model, s.hz, s.mode);
            require(legacy.nodes == s.nodes && legacy.task == "view" && legacy.size() == s.size() &&
                        legacy.options["presenceEstimated"].toBool() &&
                        (s.width == 15 || legacy.options["estimated"].toBool()),
                    "MAT legacy paths");
        }
}
int main() {
    try {
        QTemporaryDir d;
        verifyRecording(d);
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
        auto old = v;
        old["Param"].fields.remove("VDQt");
        auto byHost = importRecording(old, s.model, s.hz, s.mode);
        require(byHost.batches.size() == s.batches.size() &&
                    byHost.options["groupedByHostTime"].toBool(),
                "host timestamp grouping");
        auto raw = example("repairAcc");
        auto decoded = importRecording(exportRecording(raw, 127));
        require(analyze(decoded).selection.mask == analyze(raw).selection.mask,
                "10-column mask roundtrip");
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
        auto stat = example("static");
        auto gyro = exportParams(stat, analyze(stat), values);
        auto parsed = importParams(gyro);
        require(parsed.need == 10 && parsed.available[1] == 11 &&
                    parsed.values[1].raw[0] == p.values[1].raw[0] && parsed.values[1].time != 1. &&
                    importParams(values).need == 1,
                "keep old ACC, add GYR/time, original unmodified");
        auto dynamic = example("gyr24000");
        dynamic.options["time"] = true;
        auto fit = analyze(dynamic);
        require(fit.lowSpeedRows.empty() && importParams(exportParams(dynamic, fit)).need == 10,
                "regular GYR flags");
        auto audited = dynamic;
        audited.options["wireReplay"] = QJsonObject{{"originalRows", 1}};
        reject([&] { exportParams(audited, analyze(audited)); }, "diagnostic GYR exported");
        GyroSegments diagnostic{};
        diagnostic[1] = std::make_shared<Session>(audited);
        auto combinedAudit = joinGyro(diagnostic, true, {}, -1);
        auto auditFit = analyze(combinedAudit);
        require(auditFit.wireReplay && !auditFit.warnings.empty(), "diagnostic provenance lost");
        reject([&] { exportParams(combinedAudit, auditFit); }, "joined diagnostic GYR exported");
        reject([&] { merge(parsed.values, auditFit, combinedAudit.task, true); },
               "joined diagnostic GYR eligible for write");
        Matrix speedsTest(3, 3);
        speedsTest << .03, 0, 0, 0, .031, 0, 0, 0, .005;
        fit.checkDynamicSpeed(1, speedsTest);
        require(fit.lowSpeedRows.value(1) == 2 && !fit.complete(dynamic),"low speed diagnosis");
        reject([&] {exportParams(dynamic,fit);},"low speed parameters exported");
        reject([&] {merge({},fit,dynamic.task,true);},"low speed parameters merged");
        auto magnet = example("mag");
        auto review = exportParams(magnet, analyze(magnet), gyro);
        writeMat(d.filePath("review.mat"), review);
        auto all = importParams(readMat(d.filePath("review.mat")));
        require(all.need == 0 && all.available[1] == 15 &&
                    all.values[1].time == parsed.values[1].time &&
                    all.values[1].raw[1] == parsed.values[1].raw[1],
                "MAG must not become a pending write");
        magnet.options["correctMagStride"] = true;
        reject([&] { exportParams(magnet, analyze(magnet), gyro); }, "diagnostic MAG exported");
        stat.options["device"] = "different";
        reject([&] { exportParams(stat, analyze(stat), gyro); }, "mixed device parameter file");
        auto incorrect = values;
        incorrect["CalibrationParam"].fields["CanAll"].fields["need"].data[0] = .5;
        reject([&] { importParams(incorrect); }, "fractional need flag");
        auto repaired = example("repairGyr");
        reject([&] { exportParams(repaired, analyze(repaired), gyro); }, "repair delta exported");
        auto text = describeParams(all, SuitType::VDSuitFull);
        require(text.contains("节点 1") && text.contains("MAG") && text.contains("时间"),
                "param report");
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
        auto withMotor = exportParams(full, a, values);
        require(importParams(withMotor).motors[7] == measured, "motor table discarded");
        auto wrongMotor = values;
        wrongMotor["CalibrationParam"].fields["MotorList"].data = {7.2};
        reject([&] { importParams(wrongMotor); }, "fractional motor ID");
        wrongMotor = values;
        wrongMotor["CalibrationParam"].fields["MotorList"].data = {7, 7};
        wrongMotor["CalibrationParam"].fields["MotorParam"].cells = {entry, entry};
        reject([&] { importParams(wrongMotor); }, "duplicate motor ID");
        wrongMotor = values;
        wrongMotor["CalibrationParam"].fields["MotorParam"].cells[0].fields["MotorID"].data = {8};
        reject([&] { importParams(wrongMotor); }, "mismatched motor ID");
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
