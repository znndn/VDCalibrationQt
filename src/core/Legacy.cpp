#include "core/Legacy.h"
#include "algo/Motion.h"
#include <QFile>
#include <QtEndian>
#include <cmath>
#include <cstring>

namespace vd {
namespace {
struct Element {
    int type;
    Bytes data;
};
struct Reader {
    Bytes bytes;
    qsizetype pos = 0;
    Bytes take(qsizetype n) {
        require(n >= 0 && n <= bytes.size() - pos, "MAT 元素截断");
        auto data = bytes.mid(pos, n);
        pos += n;
        return data;
    }
    Element next() {
        auto h = take(8);
        int type = qFromLittleEndian<quint16>(h.constData());
        int small = qFromLittleEndian<quint16>(h.constData() + 2);
        if (small) {
            require(small <= 4, "MAT 短元素无效");
            return {type, h.mid(4, small)};
        }
        quint32 n = qFromLittleEndian<quint32>(h.constData() + 4);
        auto b = take(n);
        if (type != 15)
            take((8 - n % 8) % 8);
        return {type, b};
    }
};
template <class T> double readNumber(const char* p) {
    T v;
    memcpy(&v, p, sizeof(v));
    return double(v);
}
QList<double> numbers(const Element& el) {
    QList<double> d;
    if (el.data.isEmpty())
        return d;
    int stride = el.type <= 2 ? 1 : el.type <= 4 ? 2 : el.type <= 7 ? 4 : 8;
    require(el.data.size() % stride == 0, "MAT 数值长度无效");
    d.reserve(el.data.size() / stride);
    for (qsizetype offset = 0; offset < el.data.size(); offset += stride) {
        auto p = el.data.constData() + offset;
        switch (el.type) {
        case 1:
            d << readNumber<qint8>(p);
            break;
        case 2:
            d << readNumber<quint8>(p);
            break;
        case 3:
            d << readNumber<qint16>(p);
            break;
        case 4:
            d << readNumber<quint16>(p);
            break;
        case 5:
            d << readNumber<qint32>(p);
            break;
        case 6:
            d << readNumber<quint32>(p);
            break;
        case 7:
            d << readNumber<float>(p);
            break;
        case 9:
            d << readNumber<double>(p);
            break;
        case 12:
            d << readNumber<qint64>(p);
            break;
        case 13:
            d << readNumber<quint64>(p);
            break;
        default:
            throw std::runtime_error("不支持的 MAT 数据类型");
        }
    }
    return d;
}
MatValue parse(Element element, QString& name, int depth = 0) {
    require(depth < 20 && element.type == 14, "MAT 嵌套过深或矩阵头无效");
    // MATLAB 对 cell 内未赋值的元素也会输出零长度 miMATRIX。
    if (depth > 0 && element.data.isEmpty())
        return {};
    Reader reader{element.data};
    auto flags = numbers(reader.next());
    auto dims = numbers(reader.next());
    require(flags.size() >= 2 && dims.size() == 2 && dims[0] >= 0 && dims[1] >= 0 &&
                dims[0] * dims[1] <= 64000000,
            "仅支持二维 MAT 数据");
    require((int(flags[0]) & 0x800) == 0, "复数参数不可用");
    int type = int(flags[0]) & 255;
    MatValue v;
    v.rows = int(dims[0]);
    v.cols = int(dims[1]);
    int count = v.rows * v.cols;
    name = QString::fromUtf8(reader.next().data);
    QString temp;
    if (type == 1) {
        require(count < 100000, "cell 数量过多");
        for (int i = 0; i < count; ++i)
            v.cells.push_back(parse(reader.next(), temp, depth + 1));
    } else if (type == 2) {
        require(count == 1, "仅支持标量结构体");
        int length = int(numbers(reader.next()).value(0));
        auto keys = reader.next().data;
        require(length > 0 && keys.size() % length == 0, "MAT 结构字段无效");
        for (int i = 0; i < keys.size(); i += length) {
            QString key = QString::fromUtf8(keys.mid(i, length).constData());
            v.fields[key] = parse(reader.next(), temp, depth + 1);
        }
    } else if (type == 4) {
        auto el = reader.next();
        if (el.type == 16 || el.type == 1 || el.type == 2)
            v.text = QString::fromUtf8(el.data);
        else if (el.type == 17 || el.type == 4)
            v.text = QString::fromUtf16(reinterpret_cast<const char16_t*>(el.data.constData()),
                                        el.data.size() / 2);
        else
            throw std::runtime_error("未知 MAT 字符编码");
    } else {
        require(type >= 6 && type <= 15, "仅支持数值、字符、cell 和结构体");
        v.data = numbers(reader.next());
        require(v.data.size() == count, "MAT 数组尺寸与内容不符");
    }
    return v;
}
Bytes u32(quint32 v) { return Bytes(reinterpret_cast<const char*>(&v), 4); }
Bytes tag(int type, Bytes data) {
    return u32(type) + u32(quint32(data.size())) + data + Bytes((8 - data.size() % 8) % 8, 0);
}
Bytes matrix(QString name, const MatValue& v) {
    int type = !v.cells.isEmpty() ? 1 : !v.fields.isEmpty() ? 2 : !v.text.isNull() ? 4 : 6;
    Bytes bytes =
        tag(6, u32(type) + u32(0)) + tag(5, u32(v.rows) + u32(v.cols)) + tag(1, name.toUtf8());
    if (type == 1) {
        for (auto& cell : v.cells)
            bytes += matrix({}, cell);
    } else if (type == 2) {
        int width = 32;
        Bytes keys;
        for (auto& key : v.fields.keys()) {
            require(key.toUtf8().size() < width, "MAT 字段名过长");
            keys += key.toUtf8().leftJustified(width, 0);
        }
        bytes += tag(5, u32(width)) + tag(1, keys);
        for (auto& field : v.fields)
            bytes += matrix({}, field);
    } else if (type == 4)
        bytes += tag(17, Bytes(reinterpret_cast<const char*>(v.text.utf16()), v.text.size() * 2));
    else {
        require(v.data.size() == v.rows * v.cols, "MAT 矩阵维度不一致");
        bytes +=
            tag(9, Bytes(reinterpret_cast<const char*>(v.data.constData()), v.data.size() * 8));
    }
    return tag(14, bytes);
}
MatValue scalar(double x) {
    MatValue m;
    m.rows = m.cols = 1;
    m.data << x;
    return m;
}
} // namespace
double MatValue::scalar() const {
    require(data.size() == 1 && std::isfinite(data.first()), "需要有限标量");
    return data.first();
}
MatFile readMat(const QString& path) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly) && f.size() <= 512 * 1024 * 1024,
            "MAT 文件无法读取或超过 512 MiB");
    Reader r{f.readAll()};
    require(r.take(128).endsWith("IM"), "需要小端 MAT v5/v7，请将 v7.3 另存为 -v7");
    MatFile result;
    while (r.pos < r.bytes.size()) {
        auto item = r.next();
        if (item.type == 15) {
            auto data = qUncompress(Bytes::fromHex("00001000") + item.data);
            require(!data.isEmpty(), "MAT 解压失败");
            item = Reader{data}.next();
        }
        QString name;
        auto v = parse(item, name);
        result[name] = v;
    }
    return result;
}
void writeMat(const QString& path, const MatFile& values) {
    require(!QFile::exists(path), "不能覆盖已有 MAT 文件");
    Bytes data = Bytes("MATLAB 5.0 MAT-file, VDCalibrationQt").leftJustified(116, ' ') +
                 Bytes(8, 0) + Bytes::fromHex("0001494d");
    for (auto it = values.begin(); it != values.end(); ++it)
        data += matrix(it.key(), it.value());
    saveFile(path, data);
}
Session importRecording(const MatFile& values, SuitType model, double hz, QString mode) {
    Session s;
    s.model = model;
    s.hz = hz;
    s.mode = mode;
    s.width = mode == "qua" ? 15 : 10;
    s.options["source"] = "MAT";
    int n = nodeCount(model);
    for (int i = 0; i < n; ++i)
        s.nodes << i;
    s.check();
    auto total = values.value("Param").fields.value("MatNumber").scalar();
    require(total > 0 && total <= 100000 && total == int(total), "Param.MatNumber 无效");
    int index = 0;
    quint32 online = 0;
    for (int k = 1; k <= total; ++k) {
        QString name = "SaveAllData_" + QString::number(k);
        auto m = values.value(name);
        int cols = n * s.width;
        require(m.rows > 0 && (m.cols == cols || m.cols == cols + 1) &&
                    m.data.size() == m.rows * m.cols,
                "缺少分块或机型与布局不符 " + name);
        for (int i = 0; i < m.rows; ++i) {
            Row r;
            for (int id : s.nodes) {
                Values v{};
                for (int j = 0; j < s.width; ++j) {
                    double x = m.data[(id * s.width + j) * m.rows + i];
                    require(std::isfinite(x), "老记录包含非有限样本");
                    v[j] = x;
                    if (j < 9 && x != 0)
                        r.present |= 1u << id;
                }
                r.samples.push_back(v);
            }
            online |= r.present;
            if (m.cols > cols)
                r.tail = int(m.data[cols * m.rows + i]);
            s.batches.push_back({++index / hz, {}, {}, {std::move(r)}});
        }
    }
    require(online, "旧记录全部为零");
    for (int id = n - 1; id >= 0; --id)
        if (!(online & (1u << id))) {
            s.nodes.removeAt(id);
            for (auto& b : s.batches)
                b.rows[0].samples.erase(b.rows[0].samples.begin() + id);
        }
    // 从 QuaRawTime 的主机时间恢复同批，10 列记录没有读取边界，逐行估算。
    if (s.width == 15) {
        std::vector<Batch> batches;
        double last = -1;
        for (auto& b : s.batches) {
            auto& r = b.rows[0];
            double t = r.samples[0][9];
            if (t < last || t < 0) {
                s.options["estimated"] = true;
                return s;
            }
            if (t != last)
                batches.push_back({t, {}, {}, {}});
            batches.back().rows.push_back(r);
            last = t;
        }
        s.batches = std::move(batches);
    } else
        s.options["estimated"] = true;
    return s;
}
MatFile exportRecording(const Session& s, int chunkSize) {
    s.check();
    require(chunkSize > 0 && s.size() > 0, "无数据");
    MatFile out;
    int number = 0;
    MatValue m;
    auto cols = nodeCount(s.model) * s.width + (s.model == SuitType::VDSuitFull ||
                                                (s.model == SuitType::mHandPro && s.width == 15));
    int count = 0;
    for (auto& b : s.batches)
        for (auto& r : b.rows) {
            if (!m.rows) {
                m.rows = int(std::min<qsizetype>(s.size() - count, chunkSize));
                m.cols = cols;
                m.data.resize(m.cols * m.rows);
            }
            int row = count % chunkSize;
            for (int i = 0; i < s.nodes.size(); ++i)
                for (int j = 0; j < s.width; ++j)
                    m.data[(s.nodes[i] * s.width + j) * m.rows + row] = r.samples[i][j];
            if (cols % s.width)
                m.data[(cols - 1) * m.rows + row] = r.tail;
            ++count;
            if (row + 1 == m.rows) {
                out["SaveAllData_" + QString::number(++number)] = m;
                m = {};
            }
        }
    MatValue param;
    param.rows = param.cols = 1;
    param.fields["MatNumber"] = scalar(number);
    out["Param"] = param;
    return out;
}
LegacyParams importParams(const MatFile& values) {
    auto root = values.value("CalibrationParam").fields;
    require(!root.empty(), "缺少 CalibrationParam");
    LegacyParams result;
    auto m = root.value("CanAll").fields;
    auto need = m.value("need").data;
    for (int i = 0; i < 4; ++i)
        if (need.value(i) != 0)
            result.need |= 1 << i;
    for (double id : m.value("node").data) {
        require(id >= 0 && id < 31 && id == int(id), "节点 ID 异常");
        result.nodes << int(id);
    }
    for (int j = 0; j < 4; ++j) {
        auto cells = m.value(QStringList{"a", "g", "m", "t"}[j]).cells;
        for (int i = 0; i < cells.size(); ++i) {
            auto& v = cells[i].data;
            if (v.empty())
                continue;
            require(i < 31 && v.size() == (j == 3 ? 1 : 9), "旧参数节点或维度无效");
            for (auto x : v)
                require(std::isfinite(x), "参数非有限");
            if (j == 3)
                result.values[i].time = v.front();
            else
                std::copy(v.begin(), v.end(), result.values[i].raw[j].begin());
            result.available[i] |= 1 << j;
        }
    }
    auto ids = root.value("MotorList").data;
    auto params = root.value("MotorParam").cells;
    require(ids.size() == params.size(), "MotorList 和 MotorParam 数量不一致");
    for (int i = 0; i < ids.size(); ++i) {
        int j = 0;
        for (auto k : {"Speed8000", "Speed24000", "Speed36000"}) {
            auto field = params[i].fields.value(k).fields;
            if (field.contains("MotorSpeed") && field.contains("CirclesNum"))
                result.motors[int(ids[i])][j] =
                    measuredMotorSpeed(field["MotorSpeed"].scalar(), field["CirclesNum"].scalar());
            ++j;
        }
    }
    return result;
}
MatFile exportParams(const Session& s, const Analysis& analysis) {
    require(replayComplete(s, analysis.selection), "记录不完整，不能导出参数");
    require(!analysis.results.empty() && !s.task.startsWith("repair"),
            "无可导出的出厂系数，修复增量不能单独下发");
    MatValue root, can;
    root.rows = root.cols = can.rows = can.cols = 1;
    auto& fields = can.fields;
    int n = nodeCount(s.model);
    for (auto key : {"a", "g", "m", "t"}) {
        auto& a = fields[key];
        a.rows = n;
        a.cols = 1;
        a.cells.resize(n);
    }
    auto& need = fields["need"];
    need.rows = 1;
    need.cols = 4;
    need.data.resize(4);
    auto& ids = fields["node"];
    ids.rows = 1;
    int kind = s.task == "acc" ? 0 : s.task == "mag" ? 2 : 1;
    need.data[kind] = 1;
    for (auto& result : analysis.results) {
        if (result.id <= (s.model == SuitType::mHandPro ? 1 : 16))
            ids.data << result.id;
        auto& v = fields[QStringList{"a", "g", "m"}[kind]].cells[result.id];
        v.rows = 1;
        v.cols = 9;
        for (auto x : result.fit.params())
            v.data << x;
        if (kind == 1 && s.options["time"].toBool(s.task == "static")) {
            fields["t"].cells[result.id] = scalar(result.fit.rate);
            need.data[3] = 1;
        }
    }
    ids.cols = int(ids.data.size());
    root.fields["CanAll"] = can;
    return {{"CalibrationParam", root}};
}
} // namespace vd
