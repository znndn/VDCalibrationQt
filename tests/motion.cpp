#include "algo/Motion.h"
#include <iostream>
#include <numbers>
using namespace vd;
int main() {
    try {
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
        require(std::abs(other.ratio - 1) < 1e-8, "legacy 3600");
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
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
