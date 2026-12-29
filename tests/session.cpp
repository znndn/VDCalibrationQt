#include "core/Session.h"
#include <QTemporaryDir>
#include <iostream>
using namespace vd;
int main() {
    try {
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
