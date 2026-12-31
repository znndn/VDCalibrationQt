#include "algo/Motion.h"
#include "core/Fixtures.h"
#include "core/Legacy.h"
#include "core/Report.h"
#include "protocol/Parameters.h"
#include <QJsonArray>
#include <QTemporaryDir>
#include <iostream>
#include <numbers>
using namespace vd;
template <class F> static void reject(F f, const char* reason) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(reason);
}
static void verifyMetadata(GyroSegments& inputs, Session joined) {
    auto valid = joined.options;
    joined.options["speeds"] = QJsonArray{.1736, .5192, .7645};
    reject([&] { analyze(joined); }, "default flag with custom speeds");
    joined.options["measured"] = true;
    joined.options["speeds"] = QJsonArray{.1736, 0, .7645};
    reject([&] { analyze(joined); }, "missing measured speed");
    joined.options = valid;
    auto parts = valid["parts"].toArray();
    auto p = parts.at(1).toObject();
    for (auto key : {"shift", "count", "slot", "options"}) {
        auto bad = p;
        bad.remove(key);
        parts[1] = bad;
        joined.options["parts"] = parts;
        reject([&] { splitGyro(joined); }, key);
    }
    joined.options = valid;
    joined.options["device"] = "mismatch";
    reject([&] { splitGyro(joined); }, "inconsistent parent device");
    inputs[1]->hz = 200;
    reject([&] { combineGyro(inputs, false, {}); }, "different sample rate");
    inputs[1]->hz = 100;
    inputs[1]->options["synthetic"] = false;
    reject([&] { joinGyro(inputs, true, {}, 0); }, "mixed synthetic and real segments");
    inputs[1]->options["synthetic"] = true;
    std::swap(inputs[1], inputs[2]);
    reject([&] { combineGyro(inputs, false, {}); }, "wrong segment type");
    std::swap(inputs[1], inputs[2]);
    auto sample = example("repairAcc");
    sample.task = "acc";
    reject([&] { analyze(sample); }, "misclassified After data");
    sample.task = "repairAcc";
    sample.batches.front().rows.front().samples.clear();
    reject([&] { analyze(sample); }, "short row");
}
static void verifyMotorEligibility() {
    auto ten = motorExample(10);
    auto synthetic = analyze(ten);
    require(!synthetic.motorSpeedEligible, "synthetic speed saved");
    const auto& metrics = synthetic.metrics[1];
    require(metrics.cols() == 6 && std::abs(metrics(0) - .01 / .00998) < 1e-10 &&
                std::abs(metrics(1) - 3600.) < 1e-7 && metrics(2) == 102 && metrics(3) == 6101 &&
                std::abs(metrics(4) - std::numbers::pi / 3) < 1e-10 && metrics(5) == 0.,
            "motor display statistics or one-based motion boundaries");
    auto malformed = ten;
    malformed.options["oldG"] = QJsonArray{1, 2, 3};
    reject([&] { analyze(malformed); }, "short oldG");
    malformed = ten;
    malformed.options["circles"] = 10.5;
    reject([&] { analyze(malformed); }, "fractional turns");
    ten.options.remove("synthetic"); // Model a complete recording, no hardware or file access.
    require(analyze(ten).motorSpeedEligible, "valid ten turns rejected");
    ten.options["circles"] = 5;
    require(!analyze(ten).motorSpeedEligible, "ten turns labelled five");
    ten.options["circles"] = 10;
    ten.options["capture"] = QJsonObject{{"incomplete", true}};
    require(!analyze(ten).motorSpeedEligible, "interrupted measurement");
    ten.options.remove("capture");
    ten.options.remove("oldG");
    require(!analyze(ten).motorSpeedEligible, "missing original GYR");

    auto five = motorExample(5);
    double radians = 0;
    for (const auto& batch : five.batches)
        radians += batch.rows[0].samples[0][5] / five.hz;
    require(five.size() == 3201 && std::abs(radians - 10 * std::numbers::pi) < 1e-9,
            "physical five turns");
    try {
        analyze(five);
        throw std::logic_error("singular five-turn denominator accepted");
    } catch (const std::runtime_error& e) {
        require(QString::fromUtf8(e.what()).contains("3600"), "unexpected failure");
    }
    // A small positive error avoids the singularity, but amplifies the ratio to 10,000.
    auto high = motorExample(5, 1.0001);
    high.options.remove("synthetic");
    const auto result = analyze(high);
    require(std::abs(result.extra[1](0, 1) - 10000) < .001 && !result.motorSpeedEligible,
            "unstable five turns accepted");
    five.options.remove("synthetic");
    five.options["circles"] = 10;
    require(!analyze(five).motorSpeedEligible, "five turns labelled ten");
    require(measuredMotorSpeed(.5, 5) == 0 && measuredMotorSpeed(.5, 0) == 0 &&
                measuredMotorSpeed(.5, 10) == .5 && measuredMotorSpeed(-1, 10) == 0,
            "stored speed validation");
}

static void verifyMotorRuns() {
    auto ref = std::make_shared<Session>(example("gyr8000"));
    ref->options = {{"device", "test"}};
    GyroSegments sources{ref};
    auto spin = motorExample(10);
    spin.options.remove("synthetic");
    spin.options["device"] = "test";
    MotorRuns runs;
    runs.add(spin, sources);
    require(runs.id == 1 && runs.speed[1] > 0 &&
                !joinGyro(sources, false, runs.speed, runs.id).options["measured"].toBool(),
            "one motor run should use default speeds");
    reject([&] { runs.add(spin, sources); }, "duplicate motor run");
    spin.options["speed"] = 8000;
    auto changed = spin;
    changed.options["device"] = "other";
    reject([&] { runs.add(changed, sources); }, "foreign motor run");
    changed = spin;
    changed.options["motorId"] = 2;
    reject([&] { runs.add(changed, sources); }, "different motor");
    changed = spin;
    changed.options["oldG"] = QJsonArray{.01, 0, 0, 1, 1, 1, 0, 0, 0};
    reject([&] { runs.add(changed, sources); }, "different original GYR parameters");
    changed = spin;
    changed.options["circles"] = 5;
    reject([&] { runs.add(changed, sources); }, "ineligible motor run");
    runs.add(spin, sources);
    spin.options["speed"] = 36000;
    runs.add(spin, sources);
    require(joinGyro(sources, false, runs.speed, runs.id).options["measured"].toBool(),
            "complete motor runs should use measured speeds");
}

static void verifyClockChecks() {
    Session s;
    s.nodes = {1, 4};
    s.task = "gyr24000";
    Batch b;
    for (double t : {42., .1, .2}) {
        Row r{18, 0, {Values{}, Values{}}};
        r.samples[1][10] = t;
        b.rows.push_back(r);
    }
    s.batches.push_back(b);
    Selection sel;
    sel.mask = {1, 0, 1};
    auto clocks = checkClocks(s, sel);
    require(clocks.raw.size() == 1 && clocks.raw.first().contains("1→2") &&
                clocks.selected.size() == 1 && clocks.selected.first().contains("1→3") &&
                clocks.selected.first().contains("gyr24000 节点 4"),
            "missed clock discontinuity across excluded rows");
    s.batches[0].rows[2].samples[1][10] = 43;
    clocks = checkClocks(s, sel);
    require(clocks.raw.size() == 1 && clocks.selected.isEmpty(), "raw-only clock drop");
    s.batches[0].rows[1].present = 2;
    require(checkClocks(s, sel).raw.isEmpty(), "stale data counted as a new clock");

    auto segment = std::make_shared<Session>(example("gyr24000"));
    GyroSegments inputs{nullptr, segment};
    const auto last = segment->batches.size() / 2;
    for (size_t i = last; i < segment->batches.size(); ++i)
        for (auto& row : segment->batches[i].rows)
            row.samples[1][10] -= 40.;
    auto fit = combineGyro(inputs, false, {});
    require(!fit.warnings.isEmpty() && fit.results.size() == 2, "untimed diagnostics");
    reject([&] { combineGyro(inputs, true, {}); }, "timed fit accepted clock drop");
}

static void verifyFullClockAudit() {
    auto dynamic = std::make_shared<Session>(example("gyr24000", 1));
    auto stationary = std::make_shared<Session>(example("static", 1));
    GyroSegments parts{nullptr, dynamic, nullptr, stationary};
    auto clean = joinGyro(parts, true, {}, -1);
    const auto original = analyze(clean);
    reject([&] { auditFullClock(clean); }, "clean segment accepted as a clock diagnostic");

    // Offset only the second sensor. The static segment has a different time origin.
    for (size_t i = dynamic->batches.size() / 2; i < dynamic->batches.size(); ++i)
        dynamic->batches[i].rows.front().samples[1][10] -= 1.;
    for (auto& batch : stationary->batches)
        batch.rows.front().samples[1][10] += 600.;
    const auto joined = joinGyro(parts, true, {}, -1);
    reject([&] { analyze(joined); }, "ordinary replay accepted a clock jump");
    reject([&] { auditFullStart(joined); }, "startup audit accepted a clock jump");
    reject([&] { auditFullClock(joinGyro(parts, false, {}, -1)); }, "untimed clock audit");
    const auto audit = auditFullClock(joined);
    require(audit.clockDiagnostic && !audit.complete(joined) &&
                audit.selection.mask == original.selection.mask && audit.results.size() == 2 &&
                audit.results[0].fit.rate == original.results[0].fit.rate &&
                audit.results[1].fit.params() == original.results[1].fit.params() &&
                summary(joined, audit).contains("禁止下发") &&
                audit.warnings.join('\n').contains("gyr24000 节点 4"),
            "clock audit changed selection, other nodes or calibration");
    Matrix times(audit.selection.accepted, 2);
    Eigen::Index offset = 0;
    for (const auto& part : {dynamic, stationary}) {
        auto t = samples(*part, selectSamples(*part), 4, 9, 2);
        times.middleRows(offset, t.rows()) = t.rowwise() - t.row(0);
        offset += t.rows();
    }
    require(std::abs(audit.results[1].fit.rate - timeScale(times)) < 1e-12 &&
                std::abs(audit.results[1].fit.rate - original.results[1].fit.rate) > 1e-4,
            "clock audit did not preserve the jump or segment origins");
    reject([&] { exportParams(joined, audit); }, "exported diagnostic clock rate to MAT");
    reject([&] { merge({{1, Params{}}, {4, Params{}}}, audit, joined.task, true); },
           "merged diagnostic clock rate");
    dynamic->options["wireReplay"] = QJsonObject{{"batch", 11}};
    reject([&] { auditFullClock(joinGyro(parts, true, {}, -1)); }, "accepted wire replay");
    dynamic->options.remove("wireReplay");
    dynamic->batches[0].rows.front().present = 0;
    reject([&] { auditFullClock(joinGyro(parts, true, {}, -1)); }, "accepted missing nodes");
}
static void verifyFullStartAudit() {
    auto s = std::make_shared<Session>(example("gyr24000", 1));
    for (int i = 0; i < 5; ++i) {
        auto& row = s->batches[i].rows.front();
        row.samples.back() = {};
        row.present &= ~(1u << s->nodes.back());
    }
    GyroSegments parts{};
    parts[1] = s;
    auto joined = joinGyro(parts, true, {}, -1);
    reject([&] { analyze(joined); }, "normal joint accepted missing nodes");
    auto diagnostic = auditFullStart(joined);
    require(diagnostic.selection.missing == 5 && !diagnostic.complete(joined) &&
                diagnostic.selection.mask.size() == size_t(s->size()) &&
                diagnostic.selection.mask == selectSamples(*s).mask,
            "startup check changed masks or status");
    s->batches[450].rows.front().present = 0;
    reject([&] { auditFullStart(joinGyro(parts, true, {}, -1)); }, "ignored mid-run loss");
}
int main() {
    try {
        verifyFullClockAudit();
        verifyFullStartAudit();
        verifyMotorEligibility();
        verifyMotorRuns();
        verifyClockChecks();
        Matrix d = Matrix::Zero(6201, 5);
        for (int i = 0; i < d.rows(); ++i) {
            d(i, 3) = i * .01;
            d(i, 4) = i * .00998;
            if (i > 100 && i <= 6100)
                d(i, 2) = std::numbers::pi / 3;
        }
        auto r = motor(d, 10);
        require(std::abs(r.angle - 3600) < 1e-7 &&
                    std::abs(r.speed - std::numbers::pi / 3) < 1e-9 && r.error < 1e-7,
                "10 turns");
        auto other = motor(d, 5);
        require(std::abs(other.ratio - 1) < 1e-8, "legacy 3600 on ten turns labelled five");
        Matrix q = Matrix::Zero(42, 4);
        q.col(0).setOnes();
        q(31, 0) = q(31, 3) = std::sqrt(.5);
        require((angleError(q) - Vec(0, 0, 90)).norm() < 1e-9, "yaw");
        d.col(2).setZero();
        try {
            motor(d, 10);
            return 2;
        } catch (std::exception&) {
        }
        std::array<std::shared_ptr<Session>, 4> inputs;
        int j = 0;
        for (auto task : {"gyr8000", "gyr24000", "gyr36000", "static"})
            inputs[j++] = std::make_shared<Session>(example(task));
        auto a = combineGyro(inputs, true, {});
        auto b = combineGyro(inputs, true, {.2, 0, 0});
        require(a.results[0].fit.params() == b.results[0].fit.params() &&
                    std::abs(a.results[0].fit.rate - 1.0003) < .0001,
                "GYR fallback");
        QTemporaryDir dir;
        auto f = dir.filePath("combined.vdr");
        auto joined = joinGyro(inputs, true, {.2, 0, 0}, 7);
        joined.save(f);
        auto result = analyze(Session::load(f));
        require(result.results.at(1).fit.params() == a.results.at(1).fit.params() &&
                    result.selection.mask.size() == size_t(joined.size()) &&
                    !joined.options["measured"].toBool(),
                "combined replay");
        verifyMetadata(inputs, joined);
        inputs[0]->nodes = {2, 4};
        try {
            joinGyro(inputs, true, {}, 7);
            return 3;
        } catch (const std::exception&) {
        }
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
