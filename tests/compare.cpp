#include "core/Report.h"
#include <QTemporaryDir>
#include <iostream>

using namespace vd;
int main() {
    try {
        QTemporaryDir data, reference;
        require(data.isValid() && reference.isValid(), "temp");
        saveFile(data.filePath("mag.mask.csv"), "0\n1\n");
        saveFile(data.filePath("mag_1.params.csv"), "1,2\n");
        saveFile(reference.filePath("mag_1.params.csv"), "1,2\n");
        bool ok = true;
        try {
            compare(data.path(), reference.path(), ok);
            return 2;
        } catch (const std::runtime_error&) {
            require(!ok, "incomplete reference reported as success");
        }
        saveFile(reference.filePath("mag.mask.csv"), "0\n1.00000000001\n");
        auto report = compare(data.path(), reference.path(), ok);
        require(!ok && report.contains("FAIL first=(2,1)"), "mask comparison must be exact");
        saveFile(reference.filePath("mag.mask.csv"), "0\n1\n");
        report = compare(data.path(), reference.path(), ok);
        require(ok && report.count(" PASS") == 2, "complete reference");
        saveFile(data.filePath("basic_4.grade.csv"), "0,0,2\n");
        saveFile(reference.filePath("basic_4.grade.csv"), "0,0,2.00000000001\n");
        report = compare(data.path(), reference.path(), ok);
        require(!ok && report.contains("FAIL first=(1,3)"), "grades must match exactly");
        saveFile(data.filePath("basic_4.metrics.csv"), "0,1,2\n");
        try {
            compare(data.path(), reference.path(), ok);
            return 3;
        } catch (const std::runtime_error&) {
            require(!ok, "missing diagnostic metrics");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
