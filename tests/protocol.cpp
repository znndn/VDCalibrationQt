#include "protocol/Protocol.h"
#include <QJsonArray>
#include <iostream>
using namespace vd;
int main() {
    try {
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
        s.model = SuitType::DreamsCapX1;
        s.nodes = {0, 5, 17};
        Decoder x1(s);
        auto body = command(false, 255, 0x86, Bytes::fromHex("01000001") + Bytes(340, 0));
        auto merged = x1.decode(body + handFrame + body, 0, nullptr);
        require(merged.size() == 1 && merged[0].present == ((1 << 17) + 33), "X1");
        s.model = SuitType::VDSuit;
        s.nodes = expand(s.model, {0, 5, 8});
        Decoder link(s);
        auto linkRows = link.decode(body + body, 0, nullptr);
        require(s.nodes.size() == 3 && nodeCount(s.model) == 17 && linkRows.size() == 1 &&
                    linkRows[0].present == 1,
                "X1 Link");
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
