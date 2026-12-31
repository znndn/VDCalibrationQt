#include "protocol/Protocol.h"
#include <QJsonArray>
#include <cmath>
#include <iostream>
using namespace vd;
static void checkX1ClockColumns(SuitType model) {
    Session s;
    s.model = model;
    const QList<int> columns{0, 4, 16, 5, 17, 18, 8, 24, 25};
    s.nodes = model == SuitType::DreamsCapX1 ? QList<int>{0, 4, 5, 8, 16, 17, 18, 24, 25}
                                             : QList<int>{0, 4, 16};
    Decoder decoder(s);
    // An X1 row is emitted on the next duplicate node. The leading sensor
    // never wraps. The second wraps alone, the third in both rows of one read.
    auto block = [&](int n) {
        auto ticks = [&](int column, bool glove) {
            if (column && n < column)
                return be((glove ? 42000000 : 119000000) + n, 4);
            return be(10000 * (n + 1), 4);
        };
        Bytes body = be(1, 1) + be(0x10011, 3);
        for (int id = 0; id < 17; ++id)
            body += Bytes(28, 0) + ticks(id == 4 ? 1 : id == 16 ? 2 : 0, false);
        Bytes bytes = command(false, 255, 0xcb, body);
        if (model == SuitType::DreamsCapX1) {
            Bytes hand = Bytes::fromHex("010700") + Bytes(224, 0);
            for (int slot = 0; slot < 8; ++slot)
                hand += ticks(slot <= 2 ? slot : 0, true);
            for (int address : {5, 8})
                bytes += command(true, address, 0x8a, hand + Bytes(2, 0));
        }
        return bytes;
    };
    require(decoder.decode(block(0), 0, nullptr).empty(), "X1 initial row");
    require(decoder.decode(block(1), 1, nullptr).size() == 1, "X1 single read");
    auto rows = decoder.decode(block(2) + block(3), 2, nullptr);
    auto delayed = decoder.decode(block(4), 3, nullptr);
    rows.insert(rows.end(), delayed.begin(), delayed.end());
    require(rows.size() == 3 && !decoder.bad, "X1 grouped reads");
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < s.nodes.size(); ++j) {
            const auto& row = rows.at(i);
            const double period = 4294967295. / (j < 3 ? 36. : 100.);
            const double expected = (i == 0 && j % 3 == 2)
                                        ? (j < 3 ? 119000001. : 42000001.)
                                        : 10000. * (i + 2) + (j % 3 ? period : 0.);
            const int node = columns[j];
            require((row.present & (1u << node)) &&
                        std::abs(row.samples.at(s.nodes.indexOf(node))[10] - expected / 1e6) < 1e-12,
                    "X1 per-column time offset must persist once across batches");
        }
}
static void checkFullPairs() {
    Session s;
    s.width = 10;
    s.mode = "after";
    s.nodes = {0, 1, 4};
    auto frame = [](quint32 mask, int sensors, int tail) {
        return command(false, 255, 0xc7,
                       be(1, 1) + be(mask, 4) + be(4096, 2) + Bytes(sensors * 20 - 2, 0) +
                           char(tail));
    };
    auto a = frame(1, 1, 42), b = frame(18, 2, 43);
    Decoder d(s);
    auto r = d.decode(b + a, 1, nullptr);
    require(r.size() == 1 && r.front().present == 19 && r.front().tail == 42,
            "tie uses small packet");
    r = d.decode(a + b + a, 2, nullptr);
    require(r.size() == 2 && r.back().present == 1 && r.back().tail == 42 &&
                r.back().samples[1][0] == 9.8,
            "Full values can be held but not marked present");
    r = d.decode(a + b + b, 3, nullptr);
    require(r.size() == 2 && r.back().present == 18 && r.back().tail == 43 &&
                r.back().samples[0][0] == 9.8,
            "unequal packet counts");
    r = d.decode(a + frame(3, 2, 44), 4, nullptr);
    require(r.size() == 2 && r[0].present == 1 && r[1].present == 3, "overlap is not a pair");
    r = d.decode(a + frame(2, 1, 45), 5, nullptr);
    require(r.size() == 2 && r[1].present == 2, "equal lengths are independent");
    require(d.decode(frame(1u << 27, 1, 0) + frame(3, 1, 0) + frame(0, 1, 0), 6, nullptr).empty() &&
                d.bad == 3,
            "invalid node masks");
    for (int i = 1; i < b.size(); ++i) {
        Decoder split(s);
        auto first = split.decode(b.first(i), 1, nullptr);
        auto last = split.decode(b.sliced(i), 2, nullptr);
        require(first.empty() && last.size() == 1 && last[0].present == 18 && !split.bad &&
                    !split.parser.errors && split.parser.pending.isEmpty(),
                "all byte boundaries");
    }
}
static void checkFullEmbeddedPacket() {
    // Real Full capture: at offset 72 inside an 881-byte frame, 142 bytes
    // independently passed envelope validation before the second read.
    for (int width : {10, 15}) {
        Session s;
        s.width = width;
        s.mode = width == 15 ? "qua" : "after";
        s.nodes = {0, 1};
        Bytes body = be(1, 1) + be(0x7ffffff, 4) + Bytes(27 * (width == 15 ? 32 : 20), 0) +
                     char(7);
        auto nested = command(false, 1, 0xd1, Bytes(131, 4));
        body.replace(72 - 9, nested.size(), nested);
        const auto packet = command(false, 255, width == 15 ? 0xcb : 0xc7, body);
        for (int cut = 1; cut < packet.size(); ++cut) {
            Decoder d(s);
            require(d.decode(packet.first(cut), 1, nullptr).empty() && d.parser.frames == 0,
                    "partial Full frame consumed as nested packet");
            auto rows = d.decode(packet.sliced(cut), 2, nullptr);
            require(rows.size() == 1 && rows.front().tail == 7 && !d.bad && !d.missing &&
                        !d.parser.errors && !d.parser.discarded && d.parser.frames == 1,
                    "full packet must survive arbitrary read boundaries");
        }
        Decoder broken(s);
        auto corrupt = packet;
        corrupt.back() ^= 1;
        require(broken.decode(corrupt + packet, 1, nullptr).size() == 1 && broken.parser.errors,
                "bad outer checksum still detected, next packet recovered");
        if (width == 15) {
            s.task = "gyr24000";
            s.options["capture"] = QJsonObject{{"incomplete", false}, {"gaps", 1}, {"errors", 4}};
            auto next = packet;
            next[1] = 1;
            next.back() = char(quint8(next.back()) + 1);
            Decoder old(s);
            s.batches = {{1, packet.first(655), {}, {}}, {2, packet.sliced(655), {}, {}},
                         {3, next, {}, old.decode(next, 3, nullptr)}};
            auto replay = replayFullWire(s, nullptr);
            require(replay.size() == 2 && replay.batches[1].rows[0].samples[0][9] == 2 &&
                        replay.options.contains("wireReplay") && replay.captureOk() &&
                        s.size() == 1 && !s.captureOk(), "reproduce dropped row, preserve source");
            auto refuses = [](const Session& bad) {
                try {
                    replayFullWire(bad, nullptr);
                    return false;
                } catch (const std::runtime_error&) {
                    return true;
                }
            };
            auto damaged = s;
            damaged.batches[0].rx.remove(100, 1);
            require(refuses(damaged), "real byte loss must not be repairable");
            damaged = s;
            damaged.batches[2].rows[0].samples[0][2] += 1;
            require(refuses(damaged), "changed values rejected");
            damaged = s;
            damaged.options["capture"] = QJsonObject{{"incomplete", true}, {"gaps", 1}, {"errors", 4}};
            require(refuses(damaged), "interrupted capture rejected");
        }
    }
}
static void checkReplay() {
    Session s;
    s.nodes = {1, 4};
    auto packet =
        command(false, 255, 0xcb, be(1, 1) + be(16, 4) + Bytes(28, 0) + be(7000, 4) + char(0));
    auto frame = [&](int seq) {
        auto b = packet;
        b[1] = char(seq);
        b.back() = char(quint8(b.back()) + seq);
        return b;
    };
    Decoder d(s);
    for (int seq : {254, 255, 0, 3}) {
        auto b = frame(seq);
        double t = 1. + s.batches.size() * .01;
        s.batches.push_back({t, b, {}, d.decode(b, t, nullptr)});
    }
    require(d.missing == 2 && verifyDecode(s, nullptr).contains("missing=2"), "sequence rollover");
    auto mustReject = [&] {
        try {
            verifyDecode(s, nullptr);
        } catch (const std::exception&) {
            return;
        }
        require(false, "incomplete replay accepted");
    };
    s.batches[0].rows[0].samples[1][9] += 1;
    mustReject();
    s.batches[0].rx.clear();
    mustReject();
}
int main() {
    try {
        checkFullPairs();
        checkFullEmbeddedPacket();
        checkReplay();
        checkX1ClockColumns(SuitType::VDSuit);
        checkX1ClockColumns(SuitType::DreamsCapX1);
        auto f = command(false, 1, 0xd1);
        require(f.toHex() == "5b000005ff01d100005d8e", "raw");
        Parser p;
        require(p.feed(f.first(4)).empty() && p.feed(f.sliced(4) + f).size() == 2, "split");
        auto err = f;
        err.back() = 0;
        require(p.feed("bad" + err + f).size() == 1 && p.errors > 0, "resync");
        require(signedWord(32768) == 32768 && signedWord(65535) == -1, "signed");
        Profile profile;
        profile.config["VDSuitFull"] = QJsonArray{1, 3, 2, 5, 4, 6, 0, 7, 2, 1, 3, 0, 4, 5, 6, 7};
        require(profile.scramble(profile.scramble(f, SuitType::VDSuitFull, false),
                                 SuitType::VDSuitFull, true) == f,
                "codec");
        auto plain = command(false, 1, 0xd1, Bytes(57, 1));
        auto coded = command(false, 1, 0xd1, Bytes(57, 1), &profile);
        coded.back() = plain.back();
        Parser replies;
        auto damaged = coded;
        damaged.back() ^= 1;
        require(replies.feed(damaged + coded.first(7), &profile).isEmpty() &&
                    replies.feed(coded.sliced(7), &profile) == QList<Bytes>{plain} &&
                    replies.errors > 0,
                "control response checksum");
        auto handTime = command(false, 5, 0xd3, Bytes(25, 1));
        handTime[3] = 20;
        handTime.back() = char(quint8(handTime.back()) - 10);
        Parser timeReplies;
        timeReplies.fullHandTimeAddress = 5;
        require(timeReplies.feed(handTime.first(26)).isEmpty() &&
                    timeReplies.feed(handTime.sliced(26)) == QList<Bytes>{handTime},
                "Full 6-node D3");
        timeReplies.fullHandTimeAddress = 8;
        require(timeReplies.feed(handTime).isEmpty(), "unrelated D3");
        Session s;
        s.nodes = {1, 4};
        Decoder d(s);
        auto frame = [](int id, quint32 us) {
            return command(false, 255, 0xcb,
                           be(1, 1) + be(1u << id, 4) + be(10000, 2) + Bytes(6, 0) + be(4096, 2) +
                               Bytes(18, 0) + be(us, 4) + char(5));
        };
        auto first = d.decode(frame(4, 119300000), 1, nullptr);
        auto next = d.decode(frame(4, 20000), 2, nullptr);
        require(first.size() == 1 && next.size() == 1 && first[0].samples[1][0] == 9.8 &&
                    next[0].samples[1][10] > 119.3 && next[0].samples[0][0] == 0,
                "wrap");
        s.model = SuitType::mHandPro;
        s.nodes = {0, 1, 2, 9};
        s.width = 10;
        s.mode = "before";
        Decoder handDecoder(s);
        auto handFrame =
            command(true, 5, 0x85, Bytes::fromHex("0103") + be(4096, 2) + Bytes(158, 0));
        auto rows = handDecoder.decode(handFrame, 0, nullptr);
        require(rows.size() == 1 && rows[0].present == 5 && rows[0].samples[0][0] == 9.8, "mHand");
        auto leftFrame =
            command(true, 8, 0x85, Bytes::fromHex("0103") + be(2048, 2) + Bytes(158, 0));
        auto shortRight = command(true, 5, 0x85, Bytes::fromHex("0102") + Bytes(160, 0));
        rows = handDecoder.decode(leftFrame + shortRight, 1, nullptr);
        require(rows.size() == 2 && rows[0].present == 514 && rows[0].samples[0][0] == 9.8 &&
                    rows[1].present == 4 && rows[1].samples[0][0] == 0 &&
                    rows[1].samples[1][0] == 4.9,
                "fresh masks, offline slot clearing and opposite hand hold");
        s.model = SuitType::DreamsCapX1;
        s.nodes = {0, 5, 17};
        Decoder x1(s);
        auto body = command(false, 255, 0x86, Bytes::fromHex("01000001") + Bytes(340, 0));
        auto merged = x1.decode(body + handFrame + body, 0, nullptr);
        require(merged.size() == 1 && merged[0].present == ((1 << 17) + 33), "X1");
        require(handDecoder.decode(body, 1, nullptr).empty() && handDecoder.bad == 1, "wrong body");
        s.nodes = {17};
        Decoder oneFinger(s);
        require(oneFinger.decode(body + handFrame, 1, nullptr).empty(), "wait for repeated ID");
        auto finger = oneFinger.decode(body, 2, nullptr);
        require(finger.size() == 1 && finger.front().present == (1u << 17),
                "unselected body delimiter");
        s.model = SuitType::VDSuit;
        s.nodes = expand(s.model, {0, 5, 8});
        Decoder link(s);
        auto linkRows = link.decode(body + body, 0, nullptr);
        require(link.decode(handFrame, 1, nullptr).empty() && link.bad == 1, "wrong glove");
        require(s.nodes.size() == 3 && nodeCount(s.model) == 17 && linkRows.size() == 1 &&
                    linkRows[0].present == 1,
                "X1 Link");
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
