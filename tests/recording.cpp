#include "core/RecordingQueue.h"
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <iostream>
using namespace vd;
int main() {
    try {
        QTemporaryDir dir;
        auto path = dir.filePath("load.vdr");
        Session metadata;
        metadata.hz = 60;
        for (int id = 0; id < 27; ++id)
            metadata.nodes << id;
        RecordingQueue rec(path, metadata);
        Batch b;
        b.rows.resize(3);
        b.rx = QByteArray(2643, 'a');
        for (auto& row : b.rows) {
            row.samples.resize(27);
            row.present = 0x7ffffff;
            for (auto& v : row.samples)
                v.fill(.01234567891234);
        }
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 1024; ++i) {
            b.t = i / 20.;
            b.rows.front().samples[12][1] = i;
            rec.append(b);
        }
        rec.finish({{"peak", rec.peak()}});
        auto writeMs = t.restart();
        auto s = Session::load(path);
        std::cout << "rows=" << s.size() << " peak=" << rec.peak() << " writeMs=" << writeMs
                  << " loadMs=" << t.elapsed() << "\n";
        require(s.size() == 3072 && s.options["capture"].toObject()["peak"] == rec.peak(),
                "queue size");
        for (int i = 0; i < 1024; ++i)
            require(s.batches[i].rows.front().samples[12][1] == i, "order");
        try {
            RecordingQueue duplicate(path, metadata);
            return 2;
        } catch (const std::exception&) {
        }
        RecordingQueue invalid(dir.filePath("bad.vdr"), metadata);
        b.t = -1;
        invalid.append(b);
        try {
            invalid.finish({});
            return 3;
        } catch (const std::exception&) {
        }
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
