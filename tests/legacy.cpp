#include "core/Legacy.h"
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
