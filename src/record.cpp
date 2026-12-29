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
        require(argc == 5 && args[1] == "--confirmed-full" && args[3] == "--new-directory",
                "vdrecord --confirmed-full COMx --new-directory DIR");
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
        for (int i = 0; i < 17; ++i)
            nodes << i;
        auto backup = device.backup(nodes);
        backup.save(dir.filePath("original.vdbackup"));
        out << "Backup verified, nodes=" << backup.values.size() << Qt::endl;
        for (QString mode : {"before", "after", "qua"}) {
            Session s;
            s.nodes = expand(result.model, nodes);
            s.mode = mode;
            s.width = mode == "qua" ? 15 : 10;
            std::atomic_int stop = 0;
            auto path = dir.filePath(mode + ".vdr");
            auto recorded = device.collect(s, path, stop, [&](const Progress& p) {
                if (p.rows >= 240) {
                    stop = 1;
                    out << mode << " rows=" << p.rows << " errors=" << p.errors
                        << " gaps=" << p.gaps << " backlog=" << p.backlog << " max_ms=" << p.ms
                        << Qt::endl;
                }
            });
            require(recorded.size() >= 240, "采样帧数不足");
        }
        device.close();
    } catch (std::exception& e) {
        QTextStream(stderr) << e.what() << Qt::endl;
        return 1;
    }
}
