#include "algo/Motion.h"
#include "core/Fixtures.h"
#include "core/Legacy.h"
#include "core/MagStride.h"
#include "core/Report.h"
#include "protocol/Protocol.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QTextStream>
using namespace vd;
static void combine(const QStringList& args, QTextStream& out) {
    require(args.size() >= 4, "vdtool combine NEW_DIR [--time] [--motor MAT ID | "
                              "--motor-run MOTOR.vdr ...] SEGMENT.vdr ...");
    QDir dest(args.at(2));
    require(!QFileInfo::exists(dest.absolutePath()), "联合结果需新的输出目录");
    GyroSegments parts{};
    bool time = false;
    std::array<double, 3> speed{};
    int motor = -1;
    QStringList runs;
    for (int i = 3; i < args.size(); ++i) {
        auto arg = args.at(i);
        if (arg == "--time") {
            time = true;
        } else if (arg == "--motor") {
            require(i + 2 < args.size() && motor < 0 && runs.isEmpty(),
                    "请提供一份电机 MAT 和电机编号，不能混用测速记录");
            auto file = args.at(++i);
            bool ok = false;
            motor = args.at(++i).toInt(&ok);
            require(ok && motor >= 0, "电机编号无效");
            speed = importParams(readMat(file)).motors.value(motor);
        } else if (arg == "--motor-run") {
            require(i + 1 < args.size() && motor < 0 && runs.size() < 3,
                    "每个 --motor-run 后需要一份测速记录，最多三档，不能混用 MAT");
            runs << args.at(++i);
        } else {
            auto part = std::make_shared<Session>(Session::load(arg));
            int slot = gyroSlot(part->task);
            require(slot >= 0 && !parts[slot], "联合校准只接收不重复的 GYR 档位或静止段");
            parts[slot] = std::move(part);
        }
    }
    if (!runs.isEmpty()) {
        MotorRuns measured;
        for (const auto& file : runs)
            measured.add(Session::load(file), parts);
        motor = measured.id;
        speed = measured.speed;
    }
    auto s = joinGyro(parts, time, speed, motor);
    if (args.at(1) == "audit-full-start" || args.at(1) == "audit-full-clock") {
        const auto diagnosis =
            args.at(1) == "audit-full-clock" ? auditFullClock(s) : auditFullStart(s);
        require(!diagnosis.complete(s), "诊断段不能成为合格记录");
        report(dest.absolutePath(), s, diagnosis);
        out << summary(s, diagnosis);
        return; // Deliberately omit gyroCombined.vdr.
    }
    auto a = analyze(s);
    require(a.complete(s) && QDir().mkpath(dest.absolutePath()),
            "联合校准未完成或无法创建输出目录");
    s.save(dest.filePath("gyroCombined.vdr"));
    report(dest.absolutePath(), s, a);
    out << summary(s, a);
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    auto args = app.arguments();
    QTextStream out(stdout);
    try {
        require(args.size() >= 3, "vdtool example DIR | replay FILE DIR | mag-stride FILE NEW_DIR "
                                  "| compare DIR MATLAB_RESULTS "
                                  "| audit-full-clock NEW_DIR --time SEGMENT.vdr ... "
                                  "| audit-full-start NEW_DIR [--time] SEGMENT.vdr ... "
                                  "| combine NEW_DIR [--time] "
                                  "[--motor MAT ID | --motor-run MOTOR.vdr ...] SEGMENT.vdr ... "
                                  "| export-recording VDR MAT "
                                  "| convert MAT [MODEL HZ MODE] VDR | export-params NEW.mat "
                                  "[--base PREVIOUS.mat] RECORDING... | inspect-params MAT MODEL");
        auto action = args[1];
        QString path = args[2];
        if (action == "combine" || action == "audit-full-start" || action == "audit-full-clock") {
            combine(args, out);
            if (action != "combine")
                return 2;
        } else if (action == "inspect-params" && args.size() == 4) {
            bool ok = false;
            auto model = SuitType(args[3].toInt(&ok));
            require(ok, "机型编号无效");
            out << describeParams(importParams(readMat(path)), model);
        } else if (action == "export-params" && args.size() >= 4) {
            MatFile previous;
            int first = 3;
            if (args[3] == "--base") {
                require(args.size() >= 6, "请选择已有 MAT 和需要追加的记录");
                previous = readMat(args[4]);
                first = 5;
            }
            for (int i = first; i < args.size(); ++i) {
                auto s = Session::load(args[i]);
                previous = exportParams(s, analyze(s), std::move(previous));
            }
            auto data = importParams(previous);
            writeMat(path, previous);
            out << "values=" << data.values.size() << " need=" << data.need
                << " motors=" << data.motors.size() << "\n";
        } else if (action == "params" && args.size() <= 4) {
            auto file = readMat(path);
            auto data = importParams(file);
            out << "nodes=" << data.nodes.size() << " values=" << data.values.size()
                << " need=" << data.need << " motors=" << data.motors.size() << "\n";
            if (args.size() == 4) {
                writeMat(args[3], file);
                auto r = importParams(readMat(args[3]));
                require(r.values == data.values && r.motors == data.motors &&
                            r.available == data.available && r.nodes == data.nodes &&
                            r.need == data.need,
                        "MAT 参数往返失败");
            }
        } else if (action == "export-recording" && args.size() == 4) {
            writeMat(args[3], exportRecording(Session::load(path)));
        } else if (action == "convert" && args.size() == 4) {
            importRecording(readMat(path)).save(args[3]);
        } else if (action == "convert" && args.size() == 7) {
            bool valid = false;
            auto model = SuitType(args[3].toInt(&valid));
            require(valid, "机型编号无效");
            importRecording(readMat(path), model, args[4].toDouble(), args[5]).save(args[6]);
#ifndef VD_OFFLINE_ONLY
        } else if (action == "replay-full-wire" && args.size() == 4) {
            QFile original(path);
            QCryptographicHash hash(QCryptographicHash::Sha256);
            require(original.open(QIODevice::ReadOnly) && hash.addData(&original),
                    "无法核对原始录制文件");
            auto profile = Profile::local();
            auto s = replayFullWire(Session::load(path), &profile);
            auto source = s.options.value("wireReplay").toObject();
            source["sha256"] = QString::fromLatin1(hash.result().toHex());
            s.options["wireReplay"] = source;
            out << "Full 原始字节重放，仅供诊断，禁止下发。\n" << verifyDecode(s, &profile)
                << "\n";
            s.save(args[3]); // Recorder uses NewOnly, including for the original file.
        } else if (action == "decode") {
            auto p = Profile::local();
            out << verifyDecode(Session::load(path), &p) << "\n";
#endif
        } else if (action == "fixture") {
            require(QDir().mkpath(path), "不能创建测试目录");
            for (QString task : {"acc", "mag", "repairMag", "basic", "detectStatic",
                                 "detectDynamic", "repairAcc", "repairGyr", "static", "gyr24000",
                                 "motor"}) {
                QString file = QDir(path).filePath(task + ".vdr");
                if (!QFile::exists(file))
                    (task == "motor" ? motorExample(10) : example(task)).save(file);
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
        } else if (action == "gyr-selection" && (args.size() == 5 || args.size() == 7)) {
            auto s = Session::load(path);
            s.task = args[4];
            require(gyroSlot(s.task) >= 0 && gyroSlot(s.task) < 3 && !QFileInfo::exists(args[3]),
                    "请指定动态 GYR 档位与新的选样目录");
            Analysis a;
            if (args.size() == 7) {
                bool ok1 = false, ok2 = false;
                const double first = args[5].toDouble(&ok1), last = args[6].toDouble(&ok2);
                require(ok1 && ok2 && std::isfinite(first) && std::isfinite(last) && first >= 0 &&
                            last > first,
                        "需要有效的起止秒数");
                // 只做反事实选样实验。保留原批边界和主机时标，不另存为可下发记录。
                std::erase_if(s.batches,
                              [=](const Batch& b) { return b.t < first || b.t >= last; });
                require(s.size() > 200, "时间窗口不足 200 行");
                a.warnings << QString("仅取原始时标 [%1, %2) 秒的整批数据，收帧统计对应原记录")
                                  .arg(first)
                                  .arg(last);
            }
            a.selection = selectSamples(s);
            for (int id : s.nodes)
                a.checkDynamicSpeed(id, samples(s, a.selection, id, 3));
            a.warnings << "仅验证动态 GYR 选样，不代表完成校准，禁止下发";
            report(args[3], s, a);
            QByteArray counts;
            for (int count : a.selection.counts)
                counts += QByteArray::number(count) + '\n';
            require(!counts.isEmpty(), "没有稳定方向，检查初始静止与旋转段");
            saveFile(QDir(args[3]).filePath(s.task + ".counts.csv"), counts);
            out << summary(s, a);
            if (!a.complete(s))
                return 2;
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
