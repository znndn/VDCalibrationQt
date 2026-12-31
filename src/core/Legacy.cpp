#include "core/Legacy.h"
#include "core/DeviceLayout.h"
#include "algo/Diagnostics.h"
#include "algo/Motion.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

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
    if constexpr (std::is_integral_v<T> && sizeof(T) == 8) {
        // All application data use double. Prevent lossy re-export of large integers.
        constexpr auto limit = quint64(1) << 53;
        if constexpr (std::is_signed_v<T>)
            require(v >= -qint64(limit) && v <= qint64(limit), "64 位整数超出双精度无损范围");
        else
            require(v <= limit, "64 位整数超出双精度无损范围");
    }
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
    auto flagElement = reader.next(), dimElement = reader.next();
    require(flagElement.type == 6 && dimElement.type == 5, "MAT 数组标记或维度类型异常");
    auto flags = numbers(flagElement);
    auto dims = numbers(dimElement);
    require(flags.size() >= 2 && dims.size() == 2 && dims[0] >= 0 && dims[1] >= 0 &&
                dims[0] * dims[1] <= 64000000,
            "仅支持二维 MAT 数据");
    require((quint32(flags[0]) & 0x800) == 0, "复数参数不可用");
    int type = quint32(flags[0]) & 255;
    MatValue v;
    v.arrayClass = type;
    v.logical = (quint32(flags[0]) & 0x200) != 0;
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
        const auto lengthElement = reader.next();
        require(lengthElement.type == 5 && lengthElement.data.size() == 4, "MAT 结构字段长度无效");
        int length = int(numbers(lengthElement).value(0));
        auto keys = reader.next().data;
        require(length > 0 && keys.size() % length == 0, "MAT 结构字段无效");
        for (qsizetype i = 0; i < keys.size(); i += length) {
            QString key = QString::fromUtf8(keys.mid(i, length).constData());
            require(!key.isEmpty() && !v.fields.contains(key), "MAT 字段重复或为空");
            v.fields[key] = parse(reader.next(), temp, depth + 1);
        }
    } else if (type == 4) {
        auto el = reader.next();
        if (el.type == 16 || el.type == 1 || el.type == 2)
            v.text = QString::fromUtf8(el.data);
        else if (el.type == 17 || el.type == 4) {
            require(el.data.size() % 2 == 0, "MAT UTF-16 字符截断");
            v.text = QString::fromUtf16(reinterpret_cast<const char16_t*>(el.data.constData()),
                                        el.data.size() / 2);
        } else
            throw std::runtime_error("未知 MAT 字符编码");
        require(v.text.size() == count, "MAT 字符矩阵维度不一致");
    } else {
        require(type >= 6 && type <= 15, "仅支持数值、字符、cell 和结构体");
        v.data = numbers(reader.next());
        require(v.data.size() == count, "MAT 数组尺寸与内容不符");
    }
    require(reader.pos == reader.bytes.size(), "MAT 矩阵含未解析数据");
    return v;
}
Bytes u32(quint32 v) { return Bytes(reinterpret_cast<const char*>(&v), 4); }
Bytes tag(int type, Bytes data) {
    return u32(type) + u32(quint32(data.size())) + data + Bytes((8 - data.size() % 8) % 8, 0);
}
template <class T> Bytes typedNumbers(int tagType, const QList<double>& values) {
    Bytes bytes;
    bytes.reserve(values.size() * sizeof(T));
    for (double x : values) {
        if constexpr (std::is_integral_v<T>) {
            require(std::isfinite(x) && std::trunc(x) == x &&
                        std::abs(x) <= double(quint64(1) << 53) &&
                        x >= double(std::numeric_limits<T>::min()) &&
                        x <= double(std::numeric_limits<T>::max()),
                    "MAT 整数转换超出范围");
        }
        const T value = T(x);
        bytes.append(reinterpret_cast<const char*>(&value), sizeof(value));
    }
    return tag(tagType, std::move(bytes));
}
Bytes numericData(int type, const QList<double>& values) {
    switch (type) {
    case 6:
        return tag(9, Bytes(reinterpret_cast<const char*>(values.constData()), values.size() * 8));
    case 7:
        return typedNumbers<float>(7, values);
    case 8:
        return typedNumbers<qint8>(1, values);
    case 9:
        return typedNumbers<quint8>(2, values);
    case 10:
        return typedNumbers<qint16>(3, values);
    case 11:
        return typedNumbers<quint16>(4, values);
    case 12:
        return typedNumbers<qint32>(5, values);
    case 13:
        return typedNumbers<quint32>(6, values);
    case 14:
        return typedNumbers<qint64>(12, values);
    case 15:
        return typedNumbers<quint64>(13, values);
    default:
        throw std::runtime_error("MAT 不支持的数值类别");
    }
}
Bytes matrix(QString name, const MatValue& v) {
    int type = v.arrayClass          ? v.arrayClass
               : !v.cells.isEmpty()  ? 1
               : !v.fields.isEmpty() ? 2
               : !v.text.isNull()    ? 4
                                     : 6;
    require(v.rows >= 0 && v.cols >= 0 && qint64(v.rows) * v.cols <= 64000000, "MAT 矩阵大小无效");
    const auto count = qint64(v.rows) * v.cols;
    Bytes bytes = tag(6, u32(type | (v.logical ? 0x200 : 0)) + u32(0)) +
                  tag(5, u32(v.rows) + u32(v.cols)) + tag(1, name.toUtf8());
    if (type == 1) {
        require(v.cells.size() == count, "MAT cell 维度不一致");
        for (auto& cell : v.cells)
            bytes += matrix({}, cell);
    } else if (type == 2) {
        require(count == 1, "MAT 仅支持标量结构体");
        int width = 32;
        for (auto it = v.fields.cbegin(); it != v.fields.cend(); ++it)
            width = std::max(width, int(it.key().toUtf8().size()) + 1);
        require(width <= 64, "MAT 字段名超过 63 字节");
        Bytes keys;
        for (auto& key : v.fields.keys()) {
            require(!key.isEmpty() && !key.contains(QChar::Null), "MAT 字段名无效");
            keys += key.toUtf8().leftJustified(width, 0);
        }
        bytes += tag(5, u32(width)) + tag(1, keys);
        for (auto& field : v.fields)
            bytes += matrix({}, field);
    } else if (type == 4) {
        require(v.text.size() == count, "MAT 字符矩阵维度不一致");
        bytes += tag(17, Bytes(reinterpret_cast<const char*>(v.text.utf16()), v.text.size() * 2));
    } else {
        require(v.data.size() == count, "MAT 矩阵维度不一致");
        bytes += numericData(type, v.data);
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
namespace {
int integer(double x, int min, int max) {
    require(std::isfinite(x) && x >= min && x <= max && std::trunc(x) == x, "MAT 整数超出范围");
    return int(x);
}
MatValue numeric(int rows, int cols) {
    require(rows >= 0 && cols >= 0 && qint64(rows) * cols <= 64000000, "MAT 输出矩阵过大");
    MatValue result;
    result.rows = rows;
    result.cols = cols;
    result.data.resize(qsizetype(rows) * cols);
    return result;
}
MatValue textValue(QString text) {
    MatValue result;
    result.rows = 1;
    result.cols = int(text.size());
    result.text = std::move(text);
    return result;
}
MatValue structure() {
    MatValue result;
    result.rows = result.cols = 1;
    return result;
}
// Keep SaveAllData_i identical to MATLAB. The optional metadata preserves row
// presence and actual batch boundaries even for 10-column data and empty reads.
MatValue recordingInfo(const Session& s) {
    auto info = structure();
    QJsonArray ids;
    for (int id : s.nodes)
        ids.append(id);
    QJsonObject header{{"version", 1},     {"nodes", ids},        {"model", int(s.model)},
                       {"mode", s.mode},   {"task", s.task},      {"hz", s.hz},
                       {"width", s.width}, {"options", s.options}};
    info.fields["header"] =
        textValue(QString::fromUtf8(QJsonDocument(header).toJson(QJsonDocument::Compact)));
    auto batches = numeric(int(s.batches.size()), 2);
    auto frames = numeric(int(s.size()), 2);
    int i = 0, j = 0;
    double previous = 0;
    for (const auto& b : s.batches) {
        require(std::isfinite(b.t) && b.t >= previous, "批次时间无效");
        previous = b.t;
        batches.data[i] = b.t;
        batches.data[i++ + batches.rows] = double(b.rows.size());
        for (const auto& r : b.rows) {
            require(r.samples.size() == size_t(s.nodes.size()) && r.present <= 0x7fffffff,
                    "记录列数或掩码无效");
            frames.data[j] = r.present;
            frames.data[j++ + frames.rows] = r.tail;
        }
    }
    info.fields["batches"] = std::move(batches);
    info.fields["frames"] = std::move(frames);
    return info;
}
Session restoreInfo(const MatValue& info) {
    auto h = json(info.fields.value("header").text.toUtf8());
    require(h.value("version").toInt() == 1 && h["nodes"].isArray() && h["options"].isObject(),
            "MAT 的 Qt 批次元数据无效");
    Session s;
    s.model = SuitType(h["model"].toInt(-1));
    s.mode = h["mode"].toString();
    s.width = h["width"].toInt();
    s.task = h["task"].toString();
    s.hz = h["hz"].toDouble();
    for (auto v : h["nodes"].toArray())
        s.nodes << v.toInt(-1);
    s.options = h["options"].toObject();
    s.options["matDecodedOnly"] = true;
    s.check();
    return s;
}
Session readRecording(const MatFile& values, Session s, bool exact) {
    auto fields = values.value("Param").fields;
    int total = integer(fields.value("MatNumber").scalar(), 1, 100000);
    const int n = nodeCount(s.model), cols = n * s.width;
    const auto info = fields.value("VDQt").fields;
    const auto groups = info.value("batches"), frames = info.value("frames");
    if (exact) {
        require(groups.rows > 0 && groups.cols == 2 && groups.data.size() == 2LL * groups.rows &&
                    frames.rows > 0 && frames.cols == 2 && frames.data.size() == 2LL * frames.rows,
                "MAT 批次表或在线状态表无效");
        double last = 0;
        int count = 0;
        for (int i = 0; i < groups.rows; ++i) {
            auto t = groups.data[i];
            require(std::isfinite(t) && t >= last, "MAT 批次时间倒退");
            count += integer(groups.data[i + groups.rows], 0, frames.rows - count);
            last = t;
        }
        require(count == frames.rows, "MAT 批次行数与帧表不一致");
    }
    int index = 0, batch = 0, remain = 0;
    auto nextBatch = [&] {
        require(batch < groups.rows, "MAT 批次表短于数据");
        s.batches.push_back({groups.data[batch], {}, {}, {}});
        remain = int(groups.data[batch + groups.rows]);
        ++batch;
    };
    quint32 online = 0;
    int layout = 0;
    for (int k = 1; k <= total; ++k) {
        QString key = "SaveAllData_" + QString::number(k);
        auto m = values.value(key);
        require(m.rows > 0 && (m.cols == cols || m.cols == cols + 1) &&
                    (!layout || m.cols == layout) && m.data.size() == qint64(m.rows) * m.cols &&
                    std::all_of(m.data.cbegin(), m.data.cend(),
                                [](double x) { return std::isfinite(x); }),
                "缺少分块、存在无效样本或机型与布局不符 " + key);
        layout = m.cols;
        for (int i = 0; i < m.rows; ++i) {
            Row r;
            if (exact) {
                require(index < frames.rows, "MAT 比帧表多出数据");
                r.present = quint32(integer(frames.data[index], 0, 0x7fffffff));
                r.tail = integer(frames.data[index + frames.rows], std::numeric_limits<int>::min(),
                                 std::numeric_limits<int>::max());
            }
            for (int id : s.nodes) {
                Values v{};
                for (int j = 0; j < s.width; ++j) {
                    v[j] = m.data[qsizetype(id * s.width + j) * m.rows + i];
                    if (!exact && j < 9 && v[j] != 0)
                        r.present |= 1u << id;
                }
                r.samples.push_back(v);
            }
            online |= r.present;
            if (m.cols > cols) {
                int tail =
                    integer(m.data[qsizetype(cols) * m.rows + i], std::numeric_limits<int>::min(),
                            std::numeric_limits<int>::max());
                require(!exact || tail == r.tail, "MAT 帧尾与帧表不符");
                r.tail = tail;
            }
            ++index;
            if (exact) {
                while (remain == 0)
                    nextBatch();
                s.batches.back().rows.push_back(std::move(r));
                --remain;
            } else
                s.batches.push_back({index / s.hz, {}, {}, {std::move(r)}});
        }
    }
    if (exact) {
        require(index == frames.rows && remain == 0, "MAT 行数少于帧表");
        while (batch < groups.rows)
            nextBatch();
        return s;
    }
    require(online, "旧记录全部为零");
    for (int id = n - 1; id >= 0; --id)
        if (!(online & (1u << id))) {
            s.nodes.removeAt(id);
            for (auto& b : s.batches)
                b.rows[0].samples.erase(b.rows[0].samples.begin() + id);
        }
    // Old files have no presence masks. Group adjacent equal host timestamps
    // when available. A flat, absent or nonmonotone clock cannot recover batches.
    s.options["presenceEstimated"] = true;
    if (s.width == 15) {
        std::vector<Batch> batches;
        double last = -1;
        for (auto& b : s.batches) {
            auto& r = b.rows[0];
            const double t = r.samples[0][9];
            if (t < last || t < 0) {
                batches.clear();
                break;
            }
            if (t != last)
                batches.push_back({t, {}, {}, {}});
            batches.back().rows.push_back(r);
            last = t;
        }
        if (batches.size() > 1 || (index == 1 && !batches.empty())) {
            s.batches = std::move(batches);
            s.options["groupedByHostTime"] = true;
            return s;
        }
    }
    s.options["estimated"] = true;
    return s;
}
} // namespace
Session importRecording(const MatFile& values) {
    auto info = values.value("Param").fields.value("VDQt");
    require(!info.fields.empty(), "该 MAT 无 Qt 元数据，请指定机型、频率和布局");
    return readRecording(values, restoreInfo(info), true);
}
Session importRecording(const MatFile& values, SuitType model, double hz, QString mode) {
    const auto fields = values.value("Param").fields;
    if (fields.contains("VDQt")) {
        auto s = restoreInfo(fields.value("VDQt"));
        require(s.model == model && s.hz == hz && s.mode == mode,
                "指定布局与 MAT 内的机型、频率或模式冲突");
        return readRecording(values, std::move(s), true);
    }
    Session s;
    s.model = model;
    s.hz = hz;
    s.mode = mode;
    s.width = mode == "qua" ? 15 : 10;
    s.options["source"] = "MAT";
    s.options["matDecodedOnly"] = true;
    for (int i = 0; i < nodeCount(model); ++i)
        s.nodes << i;
    s.check();
    return readRecording(values, std::move(s), false);
}
MatFile exportRecording(const Session& s, int chunkSize) {
    s.check();
    const auto rows = s.size();
    require(chunkSize > 0 && rows > 0 && rows <= 32000000 && s.batches.size() <= 32000000,
            "无数据或超出 MAT 矩阵限制");
    MatFile out;
    auto param = structure();
    param.fields["VDQt"] = recordingInfo(s);
    int number = 0;
    MatValue m;
    const int cols =
        nodeCount(s.model) * s.width +
        (s.model == SuitType::VDSuitFull || (s.model == SuitType::mHandPro && s.width == 15));
    int count = 0;
    for (const auto& b : s.batches)
        for (const auto& r : b.rows) {
            if (!m.rows)
                m = numeric(int(std::min<qsizetype>(rows - count, chunkSize)), cols);
            int row = count % chunkSize;
            for (int i = 0; i < s.nodes.size(); ++i)
                for (int j = 0; j < s.width; ++j) {
                    const auto value = r.samples[i][j];
                    require(std::isfinite(value), "MAT 导出含无效样本");
                    m.data[(s.nodes[i] * s.width + j) * m.rows + row] = value;
                }
            if (cols % s.width)
                m.data[(cols - 1) * m.rows + row] = r.tail;
            ++count;
            if (row + 1 == m.rows) {
                out["SaveAllData_" + QString::number(++number)] = std::move(m);
                m = {};
            }
        }
    param.fields["MatNumber"] = scalar(number);
    out["Param"] = std::move(param);
    return out;
}
LegacyParams importParams(const MatFile& values) {
    auto root = values.value("CalibrationParam").fields;
    require(!root.empty(), "缺少 CalibrationParam");
    LegacyParams result;
    auto m = root.value("CanAll").fields;
    auto need = m.value("need").data;
    require(need.empty() ||
                (need.size() == 4 && std::all_of(need.cbegin(), need.cend(),
                                                 [](double x) { return x == 0 || x == 1; })),
            "CanAll.need 应为四个布尔开关");
    for (int i = 0; i < 4; ++i)
        if (need.value(i) != 0)
            result.need |= 1 << i;
    for (double id : m.value("node").data) {
        require(id >= 0 && id < 31 && id == int(id) && !result.nodes.contains(int(id)),
                "节点 ID 异常或重复");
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
        const int id = integer(ids[i], 0, std::numeric_limits<int>::max());
        require(!result.motors.contains(id), "MotorList 电机编号重复");
        if (params[i].fields.contains("MotorID"))
            require(params[i].fields["MotorID"].scalar() == id,
                    "MotorParam 电机编号与 MotorList 不一致");
        auto& motor = result.motors[id];
        int j = 0;
        for (auto k : {"Speed8000", "Speed24000", "Speed36000"}) {
            auto field = params[i].fields.value(k).fields;
            if (field.contains("MotorSpeed") && field.contains("CirclesNum"))
                motor[j] =
                    measuredMotorSpeed(field["MotorSpeed"].scalar(), field["CirclesNum"].scalar());
            ++j;
        }
    }
    return result;
}
QString describeParams(const LegacyParams& data, SuitType model) {
    QString text;
    QTextStream out(&text);
    out.setRealNumberPrecision(12);
    out << "参数节点 " << data.values.size() << "   根节点 " << data.nodes.size()
        << "   CanAll.need 掩码 " << data.need << "   电机 " << data.motors.size() << '\n';
    const auto right = hand(model, false), left = hand(model, true);
    const QStringList groups{"ACC", "GYR", "MAG", "时间"};
    const QStringList grades{"原版未标异常", "单位参数，可能未校准", "原版判异常"};
    auto ids = data.values.keys();
    for (int id : data.nodes)
        if (!ids.contains(id))
            ids << id;
    std::sort(ids.begin(), ids.end());
    for (int id : ids) {
        const bool isHand = right.contains(id) || left.contains(id);
        out << "\n节点 " << id;
        if (id >= nodeCount(model))
            out << "   超出当前机型编号范围，请核对机型";
        out << '\n';
        const auto& p = data.values.value(id);
        for (int kind = 0; kind < 4; ++kind) {
            out << "  " << groups[kind] << "  ";
            if (!(data.available.value(id) & (1 << kind)))
                out << "未提供";
            else if (kind == 3)
                out << p.time;
            else {
                const auto& values = p.raw[kind];
                out << grades[parameterGrade(values, kind, isHand)] << "   ";
                for (auto v : values)
                    out << v << "  ";
            }
            out << '\n';
        }
    }
    for (auto it = data.motors.cbegin(); it != data.motors.cend(); ++it) {
        out << "\n电机 " << it.key() << "   8000 / 24000 / 36000 rad/s";
        for (double v : it.value()) {
            if (v > 0)
                out << "   " << v;
            else
                out << "   不可用";
        }
        out << '\n';
    }
    return text;
}
MatFile exportParams(const Session& s, const Analysis& analysis, MatFile previous) {
    s.check();
    require(!analysis.wireReplay && !s.options.contains("wireReplay"),
            "重新解码的诊断段不能导出参数");
    require(analysis.lowSpeedRows.isEmpty(),"动态 GYR 选入低速数据，仅供诊断，不能导出参数");
    require(analysis.complete(s), "记录或拟合不完整，不能导出参数");
    require(s.task == "acc" || s.task == "mag" || s.task == "gyroCombined" || gyroSlot(s.task) >= 0,
            "无可导出的出厂系数，修复增量不能单独下发");
    require(!s.options["correctMagStride"].toBool(), "按布局选样仅供诊断，不能导出参数");
    require(analysis.results.size() == size_t(s.nodes.size()) &&
                analysis.selection.mask.size() == size_t(s.size()),
            "节点或选样结果不完整");
    if (!previous.empty())
        importParams(previous);
    auto& root = previous["CalibrationParam"];
    if (root.fields.empty())
        root = structure();
    const QJsonObject origin{{"model", int(s.model)},
                             {"synthetic", s.options["synthetic"].toBool()},
                             {"device", s.options["device"].toString()}};
    if (root.fields.contains("VDQtOrigin"))
        require(json(root.fields["VDQtOrigin"].text.toUtf8()) == origin,
                "参数来源的机型、设备或合成标记不一致");
    root.fields["VDQtOrigin"] =
        textValue(QString::fromUtf8(QJsonDocument(origin).toJson(QJsonDocument::Compact)));
    auto& can = root.fields["CanAll"];
    if (can.fields.empty())
        can = structure();
    auto& fields = can.fields;
    int n = nodeCount(s.model);
    for (auto key : {"a", "g", "m", "t"}) {
        auto& a = fields[key];
        require(a.data.empty() && a.fields.empty() && a.text.isEmpty() && a.cells.size() <= 31,
                "CanAll 参数项应为按硬件编号索引的 cell");
        // Empty cells at indices above a smaller model's last ID occur in the
        // original 27-slot preallocation. Never drop populated cells.
        for (qsizetype i = n; i < a.cells.size(); ++i)
            require(a.cells[i].data.isEmpty(), "旧文件含其他机型的参数");
        a.arrayClass = 1;
        a.rows = std::max(n, int(a.cells.size()));
        a.cols = 1;
        a.cells.resize(a.rows);
    }
    // Keep parameter storage separate from the most recent operation's flags.
    // A diagnostic MAG export must not become a pending factory write in MATLAB.
    auto need = numeric(1, 4);
    int kind = s.task == "acc" ? 0 : s.task == "mag" ? 2 : 1;
    const bool time = kind == 1 && s.options["time"].toBool(s.task == "static");
    if (kind != 2)
        need.data[kind] = 1;
    need.data[3] = time;
    MatValue ids;
    ids.rows = 1;
    int index = 0;
    for (const auto& result : analysis.results) {
        require(result.id == s.nodes.at(index++), "结果节点与当前会话不一致");
        if (result.id < deviceLayout(s.model).roots)
            ids.data << result.id;
        auto v = numeric(1, 9);
        const auto p = result.fit.params();
        require(std::all_of(p.begin(), p.end(), [](double x) { return std::isfinite(x); }),
                "导出参数无效");
        std::copy(p.begin(), p.end(), v.data.begin());
        fields[QStringList{"a", "g", "m"}[kind]].cells[result.id] = std::move(v);
        if (time) {
            require(std::isfinite(result.fit.rate) && result.fit.rate > 0, "时间比例无效");
            fields["t"].cells[result.id] = scalar(result.fit.rate);
        }
    }
    ids.cols = int(ids.data.size());
    fields["need"] = std::move(need);
    fields["node"] = std::move(ids);
    return previous;
}
} // namespace vd
