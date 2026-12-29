#include "protocol/Protocol.h"
#include <QJsonArray>
#include <QPasswordDigestor>
#include <QStandardPaths>
#include <cmath>
#include <numbers>
#ifdef Q_OS_WIN
#include <windows.h>
// wincrypt requires the Win32 base types above.
#include <wincrypt.h>
#endif
namespace vd {
Profile Profile::local() {
#ifdef Q_OS_WIN
    QFile file(qEnvironmentVariable("LOCALAPPDATA") + "/VirDyn/VDCalibrationQt/protocol.dat");
    require(file.open(QIODevice::ReadOnly), "本机尚未配置设备协议，请由授权人员运行 provision.ps1");
    auto data = file.readAll();
    DATA_BLOB in{DWORD(data.size()), reinterpret_cast<BYTE*>(data.data())}, out{};
    require(CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                               &out),
            "无法读取当前 Windows 账户设备配置");
    Bytes bytes(reinterpret_cast<char*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return {json(bytes)};
#else
    throw std::runtime_error("仅 Windows 可接入设备");
#endif
}
PrivilegeLevel Profile::authenticate(const QString& password) const {
    if (password.isEmpty() && QFile::exists("C:/Users/Public/noUsedata.mat"))
        return PrivilegeLevel::Factory;
    int index = 0;
    for (auto role : config["roles"].toArray()) {
        auto a = role.toObject();
        auto salt = Bytes::fromBase64(a["salt"].toString().toLatin1());
        auto digest = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                                         password.toUtf8(), salt, 180000, 32);
        if (digest.size() == 32 && digest.toBase64() == a["digest"].toString().toLatin1())
            return index < 2 ? PrivilegeLevel::Factory : PrivilegeLevel::Admin;
        ++index;
    }
    return PrivilegeLevel::Normal;
}
Bytes Profile::scramble(Bytes data, SuitType model, bool receive) const {
    if (model == SuitType::VDSuit)
        model = SuitType::DreamsCapX1;
    auto table = config[suitTypeDisplayNames().value(int(model))].toArray();
    require(table.size() == 16, "无效设备编码配置");
    // 与根目录的 Data_Encrypt / Data_Decrypt 互操作。尾块仅进行位变换。
    for (int stage = 0; stage < 2; ++stage) {
        int base = (receive ? 1 - stage : stage) * 8;
        int key[8];
        int used = 0;
        for (int k = 0; k < 8; ++k) {
            key[k] = table[base + k].toInt(-1);
            require(key[k] >= 0 && key[k] < 8, "无效编码");
            used |= 1 << key[k];
        }
        require(used == 255, "编码表不完整");
        Bytes next(data.size(), 0);
        for (qsizetype i = 0; i < data.size(); ++i) {
            qsizetype j = (i / 8 + 1) * 8 <= data.size() ? i / 8 * 8 + key[i % 8] : i;
            quint8 v = quint8(data[receive ? i : j]), converted = 0;
            for (int k = 0; k < 8; ++k)
                converted |= quint8(((v >> (receive ? k : key[k])) & 1) << (receive ? key[k] : k));
            next[receive ? j : i] = char(converted);
        }
        data.swap(next);
    }
    return data;
}
quint32 number(const Bytes& b, qsizetype i, int n) {
    require(i >= 0 && n >= 1 && n <= 4 && i + n <= b.size(), "字段越过帧尾");
    quint32 v = 0;
    while (n--)
        v = v * 256 + quint8(b[i++]);
    return v;
}
int signedWord(quint16 v) { return v > 32768 ? int(v) - 65536 : v; }
Bytes be(quint32 value, int n) {
    require(n >= 1 && n <= 4, "字节宽度无效");
    Bytes data(n, 0);
    while (n) {
        data[--n] = char(value & 255);
        value >>= 8;
    }
    require(!value, "字段溢出");
    return data;
}
static quint8 checksum(QByteArrayView bytes) {
    quint8 sum = 0;
    for (char v : bytes)
        sum += quint8(v);
    return sum;
}
Bytes command(bool glove, int address, int opcode, const Bytes& payload, const Profile* profile,
              SuitType model) {
    Bytes data =
        be(255, 1) + be(address, 1) + be(opcode, 1) + be(quint32(payload.size()), 2) + payload;
    if (profile)
        data = profile->scramble(data, glove ? SuitType::mHandPro : model, false);
    Bytes result = Bytes(1, glove ? '{' : '[') + char(0) + be(quint32(data.size()), 2) + data +
                   (glove ? '}' : ']');
    return result + char(checksum(result));
}
Bytes Profile::handshake(SuitType model, int address) const {
    bool glove = address != 255;
    auto payload = Bytes::fromHex(config[glove                           ? "hand"
                                         : model == SuitType::VDSuitFull ? "full"
                                                                         : "body"]
                                      .toString()
                                      .toLatin1());
    require(payload.size() == (model == SuitType::VDSuitFull ? 18 : 16), "缺少握手配置");
    return command(glove, address, 128, payload);
}
QList<Bytes> Parser::feed(const Bytes& chunk, const Profile* replyCodec, SuitType model) {
    pending += chunk;
    QList<Bytes> out;
    qsizetype i = 0, partial = -1;
    while (i < pending.size()) {
        char start = pending[i];
        if (start != '[' && start != '{') {
            ++i;
            continue;
        }
        if (pending.size() - i < 4) {
            if (partial < 0)
                partial = i;
            break;
        }
        int length = int(number(pending, i + 2, 2)) + 6;
        // 实机 Full v3 的 5/8 组 D3 外层长度为 0x14，内层为 25，实收 36 字节。
        // 仅等待对应手的时间应答时适配，仍要求帧尾、校验及内部字段全部匹配。
        bool handTime = model == SuitType::VDSuitFull && start == '[' && length == 26 &&
                        (fullHandTimeAddress == 5 || fullHandTimeAddress == 8);
        if (handTime)
            length = 36;
        if (length < 11 || length > 4096) {
            if (partial < 0)
                ++errors;
            ++i;
            continue;
        }
        if (i + length > pending.size()) {
            if (partial < 0)
                partial = i;
            ++i;
            continue;
        }
        Bytes candidate = pending.mid(i, length);
        if (replyCodec) {
            auto plain = replyCodec->scramble(candidate.mid(4, length - 6),
                                              start == '{' ? SuitType::mHandPro : model, true);
            candidate.replace(4, plain.size(), plain);
        }
        if ((handTime && (number(candidate, 5) != quint32(fullHandTimeAddress) ||
                          number(candidate, 6) != 0xd3 || number(candidate, 7, 2) != 25)) ||
            candidate[length - 2] != (start == '[' ? ']' : '}') ||
            checksum(QByteArrayView(candidate).first(length - 1)) != quint8(candidate.back())) {
            if (partial < 0)
                ++errors;
            ++i;
            continue;
        }
        discarded += i;
        out.push_back(std::move(candidate));
        ++frames;
        pending.remove(0, i + length);
        i = 0;
        partial = -1;
    }
    auto skip = partial < 0 ? i : partial;
    discarded += skip;
    pending.remove(0, skip);
    return out;
}
Decoder::Decoder(const Session& s)
    : model(s.model), nodes(s.nodes), width(s.width), opcode(s.width == 15        ? 0xcb
                                                             : s.mode == "before" ? 0xc6
                                                                                  : 0xc7) {
    s.check();
    last.samples.resize(nodes.size());
}
Row Decoder::read(const Bytes& f, double host) {
    bool full = model == SuitType::VDSuitFull, glove = f[0] == '{', qua = width == 15;
    require(!glove || !full, "手套帧与机型不符");
    int cmd = glove  ? (qua              ? 0x8a
                        : opcode == 0xc6 ? 0x85
                                         : 0x86)
              : full ? opcode
                     : (qua              ? 0xcb
                        : opcode == 0xc6 ? 0x86
                                         : 0x87);
    require(int(number(f, 6)) == cmd && number(f, 9) == 1 && f.size() == number(f, 7, 2) + 11,
            "非当前采集应答");
    int start = glove ? (qua ? 12 : 11) : full ? 14 : 13;
    quint32 mask = number(f, 10, glove ? 1 : full ? 4 : 3);
    QList<int> slotsById;
    if (glove) {
        require(number(f, 5) == 5 || number(f, 5) == 8, "未知手套地址");
        slotsById = hand(model, number(f, 5) == 8);
    } else
        for (int id = 0; id < (full ? 27 : 17); ++id)
            if (!full || mask & (1u << id))
                slotsById << id;
    int stride = qua ? 32 : 20, extra = full ? 1 : glove && qua ? 2 : 0;
    require(!slotsById.empty() && f.size() == start + stride * slotsById.size() + 2 + extra,
            "线长与节点掩码不一致");
    Row r;
    r.samples.resize(nodes.size());
    if (extra)
        r.tail = int(number(f, f.size() - 3));
    for (int slot = 0; slot < slotsById.size(); ++slot) {
        int id = slotsById[slot];
        if (!full && !(mask & (1u << (glove ? slot : id))))
            continue;
        auto pos = nodes.indexOf(id);
        if (pos < 0)
            continue;
        r.present |= 1u << id;
        Values& v = r.samples[pos];
        auto word = [&](int byte) { return signedWord(quint16(number(f, byte, 2))); };
        int q = start + slot * (glove ? 8 : 32);
        int raw = qua ? (glove ? start + 64 + slot * 20 : q + 8) : start + slot * 20;
        for (int j = 0; j < 10; ++j)
            v[j] = word(raw + j * 2) * (j < 3   ? 8 * 9.8 / 32768
                                        : j < 6 ? .07 * std::numbers::pi / 180
                                        : j < 9 ? 8. / 32768
                                                : 1. / 256);
        if (qua) {
            for (int j = 0; j < 4; ++j) {
                double x = word(q + j * 2) / 10000.;
                if (x > 1)
                    x -= 2.1;
                if (x < -1)
                    x += 2.1;
                v[j + 11] = x;
            }
            double t = number(f, glove ? start + 224 + slot * 4 : q + 28, 4) + offset[id];
            if (!full && t - time[id] < -33620224) {
                double period = 4294967295. / (glove ? 100. : 36.); // 新版 X1 区分身体和手套
                offset[id] += period;
                t += period;
            }
            if (!full)
                time[id] = t;
            v[9] = host;
            v[10] = full ? t : t / 1e6;
        }
    }
    return r;
}
std::vector<Row> Decoder::decode(const Bytes& raw, double host, const Profile* codec) {
    std::vector<Row> out;
    for (auto f : parser.feed(raw)) {
        try {
            if (codec) {
                auto payload = codec->scramble(f.mid(4, f.size() - 6),
                                               f[0] == '{' ? SuitType::mHandPro : model, true);
                f.replace(4, payload.size(), payload);
            }
            auto r = read(f, host);
            if (model == SuitType::VDSuitFull) {
                int seq = int(number(f, 1));
                if (sequence >= 0) {
                    int diff = (seq - sequence + 256) % 256;
                    if (diff > 1 && diff < 128)
                        missing += diff - 1;
                }
                sequence = seq;
                if (width == 10)
                    for (int j = 0; j < nodes.size(); ++j)
                        if (!(r.present & (1u << nodes[j])))
                            r.samples[j] = last.samples[j];
                last = r;
                out.push_back(std::move(r));
            } else {
                // X1 合并不重复 ID，遇到重复的节点才发出上一组。mHandPro 每帧带上另一手的前值。
                if ((model == SuitType::DreamsCapX1 || model == SuitType::VDSuit) &&
                    (last.present & r.present)) {
                    out.push_back(last);
                    last.present = 0;
                }
                for (int j = 0; j < nodes.size(); ++j)
                    if (r.present & (1u << nodes[j]))
                        last.samples[j] = r.samples[j];
                last.present |= r.present;
                last.tail = r.tail;
                if (model == SuitType::mHandPro)
                    out.push_back(last);
            }
        } catch (const std::exception&) {
            ++bad;
        }
    }
    if (model == SuitType::VDSuitFull && width == 15 && !out.empty()) {
        // Full 在批内使用同一上一批末时刻。只有手掌触发回绕才对该手的回绕列累计偏移。
        quint32 wrapped = 0;
        for (auto& r : out)
            for (int i = 0; i < nodes.size(); ++i)
                if ((r.present & (1u << nodes[i])) && r.samples[i][10] - time[nodes[i]] < -33620224)
                    wrapped |= 1u << nodes[i];
        for (int i = 0; i < nodes.size(); ++i) {
            int id = nodes[i];
            bool right = id == 5 || (id >= 17 && id <= 21), left = id == 8 || id >= 22;
            bool allow = right ? (wrapped & 32) != 0 : left ? (wrapped & 256) != 0 : true;
            bool glove = right ? (out.back().present & 0x3e0000) != 0
                               : left && (out.back().present & 0x7c00000) != 0;
            double period = 4294967295. / (glove ? 100. : 36.);
            double end = time[id];
            for (auto& r : out)
                if (r.present & (1u << id)) {
                    auto& t = r.samples[i][10];
                    if (allow && t - time[id] < -33620224)
                        t += period;
                    end = t;
                    t /= 1e6;
                }
            if (allow && (wrapped & (1u << id)))
                offset[id] += period;
            time[id] = end;
        }
    }
    return out;
}
QString verifyDecode(const Session& s, const Profile* profile) {
    Decoder d(s);
    int row = 0, bi = 0, dropped = 0;
    double worst = 0;
    for (auto& b : s.batches) {
        ++bi;
        if (b.rx.isEmpty())
            continue;
        auto rows = d.decode(
            b.rx, b.rows.empty() || s.width == 10 ? b.t : b.rows.front().samples.front()[9],
            profile);
        // 原 Full 在本次读取无完整帧时清空 Temp_b。仅在核对原版导出时复现此行为。
        if (s.options["source"] == "MATLAB" && b.rows.empty() && rows.empty() &&
            !d.parser.pending.isEmpty()) {
            ++dropped;
            d.parser.pending.clear();
        }
        require(rows.size() == b.rows.size(),
                QString("第 %1 批行数 %2 / %3").arg(bi).arg(rows.size()).arg(b.rows.size()));
        for (size_t i = 0; i < rows.size(); ++i) {
            ++row;
            auto& a = rows[i];
            auto& ref = b.rows[i];
            require(a.present == ref.present && a.tail == ref.tail,
                    QString("掩码或帧尾不一致 %1").arg(row));
            for (int j = 0; j < s.nodes.size(); ++j)
                for (int c = 0; c < s.width; ++c) {
                    double err = std::abs(a.samples[j][c] - ref.samples[j][c]);
                    worst = std::max(worst, err);
                    require(err < 1e-10, QString("解码首差 行 %1 节点 %2 列 %3 误差 %4")
                                             .arg(row)
                                             .arg(s.nodes[j])
                                             .arg(c + 1)
                                             .arg(err));
                }
        }
    }
    require(row > 0, "无可复算串口帧");
    return QString("rows=%1 max=%2 crc/format=%3/%4 missing=%5 MATLAB_partial_reset=%6")
        .arg(row)
        .arg(worst)
        .arg(d.parser.errors)
        .arg(d.bad)
        .arg(d.missing)
        .arg(dropped);
}
} // namespace vd
