#include "core/Session.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryFile>
#include <cmath>
#include <numbers>

namespace vd {
void require(bool ok, const QString& error) {
    if (!ok)
        throw std::runtime_error(error.toStdString());
}
QJsonObject json(const QByteArray& data) {
    QJsonParseError err;
    auto doc = QJsonDocument::fromJson(data, &err);
    require(doc.isObject(), "JSON 无效 " + err.errorString());
    return doc.object();
}
void saveFile(const QString& path, const QByteArray& data) {
    QSaveFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit(),
            path + " " + f.errorString());
}
int nodeCount(SuitType model) {
    switch (model) {
    case SuitType::VDSuit:
        return 17;
    case SuitType::VDSuitFull:
        return 27;
    case SuitType::mHandPro:
        return 16;
    case SuitType::DreamsCapX1:
        return 31;
    default:
        throw std::runtime_error("原工具此机型不可用");
    }
}
QList<int> hand(SuitType model, bool left) {
    if (model == SuitType::VDSuit)
        return {left ? 8 : 5};
    bool pro = model == SuitType::mHandPro;
    int n = model == SuitType::VDSuitFull ? 5 : 7;
    int start = (pro ? 2 : 17) + (left ? n : 0);
    QList<int> ids{pro ? int(left) : (left ? 8 : 5)};
    for (int i = 0; i < n; ++i)
        ids << start + i;
    return ids;
}
QList<int> expand(SuitType model, QList<int> ids) {
    for (bool left : {false, true}) {
        auto group = hand(model, left);
        if (ids.contains(group.front()))
            for (int id : group)
                if (!ids.contains(id))
                    ids << id;
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}
qsizetype Session::size() const {
    qsizetype n = 0;
    for (auto& b : batches)
        n += b.rows.size();
    return n;
}
static void validateCapture(const QJsonValue& value) {
    if (value.isUndefined())
        return; // Older MATLAB recordings have no capture statistics.
    const auto obj = value.toObject();
    require(value.isObject() && (!obj.contains("incomplete") || obj["incomplete"].isBool()),
            "采集状态无效");
    for (auto key : {"errors", "gaps"})
        require(!obj.contains(key) || obj[key].toInteger(-1) >= 0, "采集错误计数无效");
}
bool Session::captureOk() const {
    validateCapture(options["capture"]);
    const auto stats = options["capture"].toObject();
    return !stats["incomplete"].toBool() && !stats["errors"].toInteger() &&
           !stats["gaps"].toInteger();
}
void Session::check() const {
    validateCapture(options["capture"]);
    for (auto key : {"synthetic", "gym", "time", "correctMagStride", "estimated"})
        require(!options.contains(key) || options[key].isBool(),
                QString("无效布尔选项 %1").arg(key));
    require(!options.contains("device") || options["device"].isString(), "设备标识无效");
    require((mode == "qua" && width == 15) ||
                ((mode == "before" || mode == "after") && width == 10),
            "记录模式和列数不一致");
    static const QStringList raw{"acc",    "mag",          "gyr8000", "gyr24000", "gyr36000",
                                 "static", "gyroCombined", "motor",   "angle"};
    static const QStringList corrected{"repairAcc", "repairGyr", "repairMag", "detectStatic",
                                       "detectDynamic"};
    require(
        task == "view" || (task == "basic" && mode == "before") ||
            (raw.contains(task) && mode == "qua") || (corrected.contains(task) && mode == "after"),
        QString("任务 %1 与记录模式 %2 不匹配，检查出厂、校准后或原始检测布局").arg(task, mode));
    require(task == "gyroCombined" || !options.contains("parts"), "联合 GYR 必须按分段回放");
    require(task != "repairGyr" || !options["time"].toBool(),
            "GYR 修复没有双时钟，不能计算时间比例");
    require((width == 10 || width == 15) && hz > 0 && hz <= 10000 && !nodes.empty(),
            "检查记录布局、频率与节点列表");
    int prev = -1;
    for (int id : nodes) {
        require(id > prev && id < nodeCount(model), "节点应按硬件 ID 升序且不重复");
        prev = id;
    }
}
Recorder::Recorder(const QString& path, const Session& s)
    : file(path), width(s.width), nodes(int(s.nodes.size())) {
    s.check();
    require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly), path + " " + file.errorString());
    QJsonArray ids;
    for (auto id : s.nodes)
        ids.append(id);
    write({{"vdr", 1},
           {"model", int(s.model)},
           {"width", width},
           {"nodes", ids},
           {"hz", s.hz},
           {"mode", s.mode},
           {"task", s.task},
           {"options", s.options},
           {"units", "m/s^2,rad/s,G,raw10/256 or host_s,sensor_s,wxyz"}});
}
void Recorder::write(const QJsonObject& obj) {
    auto line = QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
    require(file.write(line) == line.size() && file.flush(), "录制落盘失败 " + file.errorString());
}
void Recorder::append(const Batch& b) {
    require(file.isOpen(), "录制已结束");
    require(std::isfinite(b.t) && b.t >= last, "主机时间倒退");
    last = b.t;
    QJsonArray data;
    for (auto& r : b.rows) {
        require(int(r.samples.size()) == nodes && r.present <= 0x7fffffff, "录制节点数或掩码异常");
        QJsonArray a{qint64(r.present), r.tail};
        for (auto& sample : r.samples)
            for (int j = 0; j < width; ++j) {
                require(std::isfinite(sample[j]), "非有限样本");
                a.append(sample[j]);
            }
        data.append(a);
    }
    write({{"t", b.t},
           {"rx", QString::fromLatin1(b.rx.toHex())},
           {"tx", QString::fromLatin1(b.tx.toHex())},
           {"rows", data}});
    rows += b.rows.size();
    ++count;
}
void Recorder::finish(const QJsonObject& stats) {
    require(file.isOpen(), "录制已结束");
    validateCapture(stats);
    write({{"end", count}, {"samples", rows}, {"capture", stats}});
    file.close();
}
void Session::save(const QString& path) const {
    Recorder rec(path, *this);
    for (auto& b : batches)
        rec.append(b);
    rec.finish();
}
Session Session::load(const QString& path) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), path + " " + f.errorString());
    auto h = json(f.readLine());
    require(h["vdr"].toInt() == 1, "未知记录版本");
    Session s;
    require(h["options"].isObject() && h["nodes"].isArray(), "记录头缺少选项或节点");
    s.model = SuitType(h["model"].toInt(-1));
    s.width = h["width"].toInt();
    s.hz = h["hz"].toDouble();
    s.mode = h["mode"].toString();
    s.task = h["task"].toString();
    s.options = h["options"].toObject();
    for (auto v : h["nodes"].toArray())
        s.nodes << v.toInt(-1);
    s.check();
    double last = 0;
    while (!f.atEnd()) {
        auto line = json(f.readLine());
        if (line.contains("end")) {
            require(f.atEnd() && !line.contains("rows") && !line.contains("t") &&
                        line["end"].toInteger(-1) == qint64(s.batches.size()) &&
                        line["samples"].toInteger(-1) == s.size(),
                    "尾块或记录总数不一致");
            const auto capture = line.value("capture");
            validateCapture(capture);
            if (!capture.toObject().isEmpty()) {
                require(!s.options.contains("capture") || s.options.value("capture") == capture,
                        "记录头与尾块采集状态不一致");
                s.options["capture"] = capture;
            }
            return s;
        }
        Batch b;
        b.t = line["t"].toDouble(-1);
        require(b.t >= last && line["rows"].isArray(), "批次时间或数据无效");
        last = b.t;
        auto bytes = [&](QString k) {
            require(line[k].isString(), "缺少收发帧字符串 " + k);
            auto raw = line[k].toString().toLatin1();
            auto v = QByteArray::fromHex(raw);
            require(v.toHex() == raw.toLower(), "收发帧十六进制无效");
            return v;
        };
        b.rx = bytes("rx");
        b.tx = bytes("tx");
        for (auto v : line["rows"].toArray()) {
            auto a = v.toArray();
            require(a.size() == 2 + s.nodes.size() * s.width && a[0].toInteger(-1) >= 0 &&
                        a[0].toInteger() <= 0x7fffffff,
                    "解码列数或掩码无效");
            require(a[1].isDouble() && a[1].toDouble() == a[1].toInt(), "帧尾非整数");
            Row r{quint32(a[0].toInteger()), a[1].toInt(), {}};
            int i = 2;
            r.samples.resize(s.nodes.size());
            for (auto& sample : r.samples)
                for (int j = 0; j < s.width; ++j) {
                    require(a[i].isDouble(), "记录中存在非数值样本");
                    sample[j] = a[i++].toDouble();
                }
            b.rows.push_back(std::move(r));
        }
        s.batches.push_back(std::move(b));
    }
    throw std::runtime_error("录制未正常结束，缺失尾块。保留原文件供排查");
}

// Fibonacci 球面，硬件 ID 非连续。确定性微扰保留静止检测所需的非零方差。
Session example(QString task, int batchSize) {
    require(batchSize > 0 && batchSize < 100, "示例批次大小无效");
    Session s;
    s.nodes = {1, 4};
    s.task = task;
    s.options = {{"synthetic", true}};
    int row = 0;
    auto add = [&](int face, int n) {
        double z = 1 - (2.0 * face + 1) / 24, phi = face * 2.399963229728653,
               rad = std::sqrt(1 - z * z);
        double x = rad * std::cos(phi), y = rad * std::sin(phi);
        Batch b;
        b.t = (row + n) / s.hz;
        for (int k = 0; k < n; ++k) {
            ++row;
            Row r{18, row % 256, {}};
            for (int id : s.nodes) {
                double a = std::sin(row * 1.345 + id), u = std::cos(row * 2.65 + id),
                       v = std::sin(row * .755 + id);
                double noise = row <= 201 ? .004 : .0008;
                Values m{9.8 * (1.03 * x + .012 * y - .006 * z) + .15 + noise * a,
                         9.8 * (.012 * x + .97 * y + .007 * z) - .16 + noise * u,
                         9.8 * (-.006 * x + .007 * y + 1.01 * z) + .02 * id + noise * v,
                         .001 + noise * a * .1,
                         -.002 + noise * u * .1,
                         .003 + noise * v * .1,
                         .43 * x + .03,
                         .46 * y - .01,
                         .41 * z + .02,
                         b.t,
                         row * .009997,
                         1,
                         0,
                         0,
                         0};
                if (task == "mag" || task == "repairMag") {
                    double t = row * .037;
                    m[6] = .43 * std::cos(t) * std::sin(.31 * t) + .03;
                    m[7] = .46 * std::sin(t) * std::sin(.31 * t) - .01;
                    m[8] = .41 * std::cos(.31 * t) + .02;
                }
                if (task.startsWith("gyr") && row > 201) {
                    double speed = task == "gyr8000"    ? .173719050009929
                                   : task == "gyr24000" ? .519224461179166
                                                        : .764623027171845;
                    m[3] += speed * (1.02 * x + .009 * y);
                    m[4] += speed * (.009 * x + .98 * y + .013 * z);
                    m[5] += speed * (.013 * y + 1.015 * z);
                }
                if (task == "basic") {
                    // One healthy sensor. The other stops changing on one MAG axis.
                    for (int j = 0; j < 9; ++j)
                        m[j] = std::round(500 * std::sin(row * (.32 + .2 * j) + id) + j * 50);
                    if (id == 4 && row > 20)
                        m[8] = -50;
                } else if (task == "detectStatic") {
                    // Both 0.2 / 0.4 m/s² and 10 / 30 AD thresholds have a positive case.
                    const double g = id == 1 ? 10.05 : 10.26;
                    m[0] = g * x;
                    m[1] = g * y;
                    m[2] = g * z;
                    m[3] = (id == 1 ? 12 : 31) * .07 * std::numbers::pi / 180;
                } else if (task == "detectDynamic") {
                    // Antipodal samples on two concentric shells deliberately fail the
                    // 0.2 repair gate while the first sensor's offset remains zero.
                    const int axis = ((row - 1) / 2) % 3;
                    const double radius = id == 1 ? (((row - 1) / 6) % 2 ? .92 : .22) : .42;
                    std::fill(m.begin() + 6, m.begin() + 9, 0.);
                    m[6 + axis] = row % 2 ? radius : -radius;
                    if (id == 4)
                        m[6] += .025;
                }
                if (task.startsWith("repair") || task.startsWith("detect") || task == "basic") {
                    s.width = 10;
                    s.mode = task == "basic" ? "before" : "after";
                    std::fill(m.begin() + 10, m.end(), 0);
                }
                r.samples.push_back(m);
            }
            b.rows.push_back(std::move(r));
        }
        s.batches.push_back(std::move(b));
    };
    while (row < 200)
        add(0, batchSize);
    for (int face = 0; face < 24; ++face)
        for (int j = 0; j < 55 + (20 + batchSize - 1) / batchSize; ++j)
            add(face, batchSize);
    return s;
}
} // namespace vd
