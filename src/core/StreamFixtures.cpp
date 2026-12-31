#include "core/Fixtures.h"
#include "core/Report.h"
#include "protocol/Protocol.h"
#include <QDir>

namespace vd {
namespace {
// Synthetic replies. Fixed slots in Link/X1 and the gloves differ from Full's packed masks.
Bytes packet(const Session& s, int address, quint32 mask, int step, bool stagger = false) {
    const bool glove = address != 255, full = s.model == SuitType::VDSuitFull;
    bool qua = s.width == 15;
    int opcode = qua ? (glove ? 0x8a : 0xcb)
                     : (glove  ? 0x85
                        : full ? 0xc6
                               : 0x86) +
                           int(s.mode == "after");
    Bytes data = be(1, 1) + be(mask, glove ? 1 : full ? 4 : 3);
    Bytes quats, raw, times;
    for (int slot = 0; slot < (glove ? 8 : full ? 27 : 17); ++slot) {
        if (full && !(mask & (1u << slot)))
            continue;
        const int id = glove ? hand(s.model, address == 8)[slot] : slot;
        int delta = 37 * id + 3 * step;
        Bytes q = be(10000, 2) + be(12000 + delta, 2) + be(65536 - 13000, 2) + be(delta, 2);
        Bytes sensor;
        for (int v :
             {4096 + delta, 32768, 32769, 65535, 0, delta, 32767, 65000 - delta, 1, 25 * 256})
            sensor += be(v, 2);
        bool fast = glove || (full && (slot == 5 || slot == 8 || slot >= 17));
        int us = step == 0 ? (fast ? 42000000 : 119000000) : step * 10000;
        if (stagger && full) {
            // Full's original reader applies a correction to fingers only if
            // their palm wraps in the same read. Fingers 17 and 22 lead by one.
            if (step == 1 && (id == 5 || id == 8 || id == 26))
                us = 42948000;
        } else if (stagger) {
            // X1: only non-leading columns wrap, first with a single row
            // and then a two-row read. A later read exposes stale offsets.
            const int at = glove ? (slot <= 2 ? slot : 0) : (id == 4 ? 1 : id == 16 ? 2 : 0);
            us = step < at ? (fast ? 42000000 : 119000000) + step * 10000
                           : (step + 1) * 10000;
        }
        auto tick = be(us + id, 4);
        if (!qua)
            data += sensor;
        else if (!glove)
            data += q + sensor + tick;
        else {
            quats += q;
            raw += sensor;
            times += tick;
        }
    }
    if (glove && qua)
        data += char(0) + quats + raw + times + char(0);
    if (full || (glove && qua))
        data += char(42 + step);
    return command(glove, address, opcode, data);
}

constexpr quint32 body = 1u | (1u << 4) | (1u << 16);
constexpr quint32 hands = (1u << 5) | (1u << 8) | (1u << 17) | (1u << 22) | (1u << 26);
Bytes incoming(const Session& s, int step, bool split, bool stagger = false) {
    if (split) {
        Bytes pair = packet(s, 255, hands, step) + packet(s, 255, body, step);
        if (step == 1)
            pair += packet(s, 255, body, step + 1);
        if (step == 2)
            pair += packet(s, 255, hands, step + 1);
        return pair;
    }
    if (s.model == SuitType::VDSuitFull)
        return packet(s, 255, body | hands, step, stagger);
    Bytes result;
    if (s.model != SuitType::mHandPro)
        result += packet(s, 255, body, step, stagger);
    if (s.model != SuitType::VDSuit)
        for (int addr : {5, 8})
            result += packet(s, addr, 255, step, stagger);
    return result;
}
} // namespace

void streamExamples(const QDir& directory, SuitType model) {
    QList<int> endpoints;
    if (model != SuitType::mHandPro)
        endpoints << 255;
    if (model == SuitType::DreamsCapX1 || model == SuitType::mHandPro)
        endpoints << 5 << 8;
    Bytes requests;
    for (const QString mode : {"before", "after", "qua", "stop"})
        for (int addr : endpoints)
            requests +=
                streamCommand(model, addr, mode,
                              model == SuitType::VDSuitFull ? QList<int>{0, 4, 5, 8, 16, 17, 22, 26}
                                                            : QList<int>{0});
    Bytes values;
    for (char c : requests)
        values += QByteArray::number(quint8(c)) + '\n';
    auto key = directory.filePath(QString("stream%1").arg(int(model)));
    saveFile(key + ".wire.csv", values);

    const QStringList modes{"before", "after", "qua"};
    for (int layout = 0; layout < 3; ++layout) {
        Session s;
        s.model = model;
        s.mode = modes[layout];
        s.width = layout == 2 ? 15 : 10;
        for (int id = 0; id < nodeCount(model); ++id)
            s.nodes << id;
        const bool split = model == SuitType::VDSuitFull && layout < 2;
        const bool x1 = model == SuitType::VDSuit || model == SuitType::DreamsCapX1;
        const int variations = model == SuitType::VDSuitFull || (x1 && layout == 2) ? 2 : 1;
        for (int variant = 0; variant < variations; ++variant) {
            const QString prefix = key + QString("_%1_%2").arg(layout).arg(variant);
            Decoder decoder(s);
            Bytes input;
            std::vector<Row> all;
            const bool stagger = layout == 2 && variant == 1;
            int step = 0;
            for (int i = 0; i < (stagger ? 5 : 4); ++i) {
                auto rx = incoming(s, step++, split && variant == 1, stagger);
                if (x1 && stagger && i == 2)
                    rx += incoming(s, step++, false, true);
                for (char c : rx)
                    input += QByteArray::number(i + 1) + ',' + QByteArray::number(quint8(c)) + '\n';
                auto rows = decoder.decode(rx, i + 1, nullptr);
                all.insert(all.end(), rows.begin(), rows.end());
            }
            require(!all.empty() && !decoder.bad && !decoder.parser.errors &&
                        decoder.parser.pending.isEmpty(),
                    "合成数据解析失败");
            Matrix result(all.size(), s.nodes.size() * s.width + 1);
            for (int i = 0; i < all.size(); ++i) {
                for (int j = 0; j < s.nodes.size(); ++j)
                    for (int c = 0; c < s.width; ++c)
                        result(i, j * s.width + c) = all[i].samples[j][c];
                result(i, result.cols() - 1) = all[i].tail;
            }
            saveFile(prefix + ".packets.csv", input);
            saveFile(prefix + ".rows.csv", csv(result));
        }
    }
}
} // namespace vd
