#include "core/Session.h"
#include "core/DeviceLayout.h"
#include <QTemporaryDir>
#include <iostream>
using namespace vd;
int main() {
    try {
        constexpr auto full = deviceLayout(SuitType::VDSuitFull);
        static_assert(full.nodes() == 27 && full.roots == 17);
        static_assert(full.right.fingerMask() == 0x3e0000 && full.left.fingerMask() == 0x7c00000);
        require(hand(full.model, false) == QList<int>{5, 17, 18, 19, 20, 21} &&
                    hand(full.model, true) == QList<int>{8, 22, 23, 24, 25, 26},
                "Full group order");
        constexpr auto unknown = static_cast<SuitType>(100);
        constexpr DeviceLayout newLayout{unknown, 3, {}, {}, true, false};
        static_assert(newLayout.valid() && newLayout.nodes() == 3);
        static_assert(!DeviceLayout{unknown, 3, {0, 3, 2}, {1, 4, 2}, true, false}.valid());
        require(newLayout.right.ids().isEmpty(), "no implicit glove");
        try {
            expand(unknown, {0});
            return 4;
        } catch (const std::runtime_error&) {
        }
        QTemporaryDir dir;
        require(dir.isValid(), "temp");
        auto s = example();
        s.batches.back().rows.pop_back();
        s.batches[0].rx = QByteArray::fromHex("00ff5b");
        s.batches[0].tx = "tx";
        auto path = dir.filePath("带空格 sample.vdr");
        s.save(path);
        auto r = Session::load(path);
        require(r.size() == s.size() && r.nodes == s.nodes && r.batches.back().rows.size() == 2 &&
                    r.batches[0].tx == "tx" && r.batches[0].rx == s.batches[0].rx,
                "tail");
        require(r.batches[12].rows[1].samples == s.batches[12].rows[1].samples, "precision");
        require(expand(s.model, {5, 8}).size() == 12 &&
                    expand(SuitType::mHandPro, {0, 1}).size() == 16 &&
                    expand(SuitType::DreamsCapX1, {8}).last() == 30,
                "hand");
        QFile f(path);
        require(f.open(QIODevice::ReadWrite) && f.resize(f.size() - 20), "truncate");
        f.close();
        try {
            Session::load(path);
            return 2;
        } catch (const std::exception&) {
        }
    } catch (const std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
