#include "core/Fixtures.h"
#include "core/Legacy.h"
#include "core/MagStride.h"
#include "core/Report.h"
#include "protocol/Protocol.h"
#include <QCoreApplication>
#include <QDir>
#include <QTextStream>
using namespace vd;
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    auto args = app.arguments();
    QTextStream out(stdout);
    try {
        require(args.size() >= 3, "vdtool example DIR | replay FILE DIR | mag-stride FILE NEW_DIR "
                                  "| compare DIR MATLAB_RESULTS");
        auto action = args[1];
        QString path = args[2];
        if (action == "params") {
            auto file = readMat(path);
            auto data = importParams(file);
            out << "nodes=" << data.nodes.size() << " values=" << data.values.size()
                << " need=" << data.need << " motors=" << data.motors.size() << "\n";
            if (args.size() == 4) {
                writeMat(args[3], file);
                auto r = importParams(readMat(args[3]));
                require(r.values == data.values && r.motors == data.motors &&
                            r.nodes == data.nodes && r.need == data.need,
                        "MAT 参数往返失败");
            }
        } else if (action == "convert" && args.size() == 7) {
            importRecording(readMat(path), SuitType(args[3].toInt()), args[4].toDouble(), args[5])
                .save(args[6]);
#ifndef VD_OFFLINE_ONLY
        } else if (action == "decode") {
            auto p = Profile::local();
            out << verifyDecode(Session::load(path), &p) << "\n";
#endif
        } else if (action == "fixture") {
            require(QDir().mkpath(path), "不能创建测试目录");
            for (QString task : {"acc", "mag", "repairMag"}) {
                QString file = QDir(path).filePath(task + ".vdr");
                if (!QFile::exists(file))
                    example(task).save(file);
            }
        } else if (action == "example") {
            for (QString task :
                 {"acc", "mag", "repairMag", "repairAcc", "repairGyr", "gyr8000", "gyr24000",
                  "gyr36000", "static", "basic", "detectStatic", "detectDynamic"}) {
                auto s = example(task);
                auto a = analyze(s);
                report(path, s, a);
                out << summary(s, a) << "\n";
                s.save(QDir(path).filePath(task + ".vdr"));
            }
            interoperabilityExamples(path);
        } else if (action == "replay" && (args.size() == 4 || args.size() == 5)) {
            auto s = Session::load(path);
            if (args.size() == 5)
                s.task = args[4];
            auto a = analyze(s);
            report(args[3], s, a);
            out << summary(s, a);
            if (!a.complete(s))
                return 2;
        } else if (action == "mag-stride" && args.size() == 4) {
            const auto s = Session::load(path);
            const auto result = compareMagStride(s);
            out << writeMagComparison(args[3], s, result);
            if (!result.legacy.done || !result.layout.done || result.legacy.missing ||
                result.layout.missing)
                return 2;
            for (auto& n : result.nodes)
                if (!n.legacy.failure.isEmpty() || !n.layout.failure.isEmpty())
                    return 2;
        } else if (action == "compare" && args.size() == 4) {
            bool ok = false;
            out << compare(path, args[3], ok);
            return ok ? 0 : 2;
        } else
            throw std::runtime_error("无效操作");
    } catch (std::exception& e) {
        QTextStream(stderr) << e.what() << "\n";
        return 1;
    }
}
