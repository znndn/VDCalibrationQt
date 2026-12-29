#include "algo/Motion.h"
#include "core/Fixtures.h"
#include <QTemporaryDir>
#include <iostream>
#include <numbers>
using namespace vd;
static void verifyMotorEligibility() {
    auto ten = motorExample(10);
    require(!analyze(ten).motorSpeedEligible, "synthetic speed saved");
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

int main() {
    try {
        verifyMotorEligibility();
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
