#include "protocol/Device.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QSerialPortInfo>
#include <QTextStream>

using namespace vd;
// 独立、人工启动的现场只读工具。不作为自动化测试执行，也不接受校准写入。
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    auto args = app.arguments();
    try {
        const bool single = argc == 6 && args[5] == "--mag-only";
        const bool mag = single || (argc == 6 && args[5] == "--mag-pair");
        require((argc == 5 || mag) && args[1] == "--confirmed-full" && args[3] == "--new-directory",
                "vdrecord --confirmed-full COMx --new-directory DIR [--mag-pair|--mag-only]");
        QSerialPortInfo info(args[2]);
        require(!info.isNull() && info.vendorIdentifier() == 0x04e2 &&
                    info.productIdentifier() == 0x1410,
                "请重新确认设备与 XR21V1410 串口");
        QDir dir(args[4]);
        require(!dir.exists() && QDir().mkpath(dir.absolutePath()), "请指定新的记录目录");
        Device device;
        auto result = device.open(info.portName(), SuitType::VDSuitFull, dir.filePath("wire.tsv"));
        out << result.description << Qt::endl;
        QList<int> nodes;
        if (mag)
            nodes = {1, 4};
        else
            for (int i = 0; i < 17; ++i)
                nodes << i;
        auto backup = device.backup(nodes);
        backup.save(dir.filePath("original.vdbackup"));
        out << "Backup verified, nodes=" << backup.values.size() << Qt::endl;
        auto modes = mag ? QStringList{"qua", "after"} : QStringList{"before", "after", "qua"};
        if (single)
            modes = {"qua"};
        QFile progress(dir.filePath("progress.tsv"));
        if (mag)
            require(progress.open(QIODevice::NewOnly | QIODevice::WriteOnly), "无法创建进度文件");
        for (QString mode : modes) {
            require(!mag || !dir.exists("stop"), "已取消本次操作");
            Session s;
            s.nodes = expand(result.model, nodes);
            s.mode = mode;
            s.width = mode == "qua" ? 15 : 10;
            if (mag)
                s.task = mode == "qua" ? "mag" : "repairMag";
            std::atomic_int stop = 0;
            auto path = dir.filePath(mode + ".vdr");
            auto recorded = device.collect(s, path, stop, [&](const Progress& p) {
                if (mag) {
                    auto text = (single          ? QString("出厂 MAG")
                                 : mode == "qua" ? QString("1/2   出厂 MAG")
                                                 : QString("2/2   修复 MAG")) +
                                "\t" + p.message + "\t" + QString::number(p.rows) + "\n";
                    // Windows 窗口读文件时无法原子替换。追加进度，显示失败不影响原始录制。
                    const auto bytes = text.toUtf8();
                    if (progress.isOpen() &&
                        (progress.write(bytes) != bytes.size() || !progress.flush())) {
                        progress.close();
                        out << "Progress unavailable, capture continues." << Qt::endl;
                    }
                    if (dir.exists("stop"))
                        stop = 2;
                } else if (p.rows >= 240) {
                    stop = 1;
                    out << mode << " rows=" << p.rows << " errors=" << p.errors
                        << " gaps=" << p.gaps << " backlog=" << p.backlog << " max_ms=" << p.ms
                        << Qt::endl;
                }
            });
            require(stop != 2, "已取消本次操作");
            require(recorded.size() >= 240, "采样帧数不足");
            if (mag) {
                out << mode << " rows=" << recorded.size() << " captureOk=" << recorded.captureOk()
                    << Qt::endl;
                require(recorded.captureOk(), "采集存在错误或缺帧，请检查记录");
            }
        }
        device.close();
    } catch (std::exception& e) {
        QTextStream(stderr) << e.what() << Qt::endl;
        return 1;
    }
}
