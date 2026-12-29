#include "algo/Motion.h"
#include "core/Legacy.h"
#include "core/RecordingQueue.h"
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <limits>
using namespace vd;

template <class F> static void mustFail(F operation, const char* reason) {
    try {
        operation();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(reason);
}

static void interrupted(const QTemporaryDir& dir) {
    const auto file = dir.filePath("aborted.vdr");
    auto original = example("static");
    require(analyze(original).selection.done, "invalid control");
    {
        Session meta = original;
        meta.batches.clear();
        RecordingQueue rec(file, meta);
        for (auto& b : original.batches)
            rec.append(b);
        // Simulate unwinding after the sampling goal but before a clean finish.
    }
    auto s = Session::load(file);
    require(s.size() == original.size() && s.options["capture"].toObject()["incomplete"].toBool(),
            "destructor must drain pending data and mark incomplete");
    auto result = analyze(s);
    require(!result.selection.done && result.selection.missing && !result.warnings.empty(),
            "interrupted calibration approved");
    mustFail([&] { exportParams(s, result); }, "interrupted parameters exported");
    auto copy = dir.filePath("copy.vdr");
    s.save(copy);
    require(!analyze(Session::load(copy)).selection.done, "copy lost interruption");
    GyroSegments parts{};
    parts[3] = std::make_shared<Session>(s);
    mustFail([&] { analyze(joinGyro(parts, true, {}, 1)); }, "interrupted segment");
    parts[3] = std::make_shared<Session>(original);
    auto joined = joinGyro(parts, true, {}, 1);
    joined.options["capture"] = s.options["capture"];
    mustFail([&] { analyze(joined); }, "interrupted combined replay");
    s = example("basic");
    s.options["capture"] = QJsonObject{{"incomplete", true}};
    mustFail([&] { analyze(s); }, "interrupted diagnostics graded");
    for (auto key : {"errors", "gaps"}) {
        original.options["capture"] = QJsonObject{{key, 1}};
        auto sel = selectSamples(original);
        require(!sel.done && sel.missing, "capture fault overlooked");
    }
}

static void batchOrder(const QTemporaryDir& dir) {
    auto file = dir.filePath("order.vdr");
    Session s;
    s.nodes = {1};
    RecordingQueue queue(file, s);
    // Include split frames, TX only, tied timestamps and a short last batch.
    Batch b;
    for (int i = 0; i < 7; ++i) {
        b.t = (i / 3) * .1;
        b.rx = i ? QByteArray(2, char(i)) : QByteArray();
        b.tx = i ? QByteArray() : QByteArray::fromHex("00ff");
        b.rows.clear();
        if (i >= 2)
            for (int k = 0; k < (i == 6 ? 1 : 3); ++k)
                b.rows.push_back({2, i * 3 + k, {Values{double(i * 3 + k)}}});
        s.batches.push_back(b);
        queue.append(b);
    }
    queue.finish({});
    mustFail([&] { queue.append(b); }, "append after finish");
    mustFail([&] { queue.finish({}); }, "second footer");
    auto loaded = Session::load(file);
    require(loaded.batches.size() == 7 && loaded.size() == 13, "short tail or empty batch lost");
    for (size_t i = 0; i < s.batches.size(); ++i) {
        auto& a = s.batches[i];
        auto& d = loaded.batches[i];
        require(d.t == a.t && d.rx == a.rx && d.tx == a.tx && d.rows.size() == a.rows.size(),
                "wire order");
        for (size_t j = 0; j < a.rows.size(); ++j)
            require(d.rows[j].tail == a.rows[j].tail && d.rows[j].samples == a.rows[j].samples,
                    "row order");
    }
    QFile raw(file);
    require(raw.open(QIODevice::ReadOnly), "read");
    const auto all = raw.readAll();
    auto lines = all.trimmed().split('\n');
    auto footer = json(lines.takeLast());
    auto body = lines.join('\n') + '\n';
    auto reject = [&](const QByteArray& bytes) {
        auto path = dir.filePath("invalid.vdr");
        saveFile(path, bytes);
        mustFail([&] { Session::load(path); }, "broken recording accepted");
    };
    reject(body);
    reject(all + lines.last() + '\n');
    reject(body + "{\"end\":7,\"samples\":14}\n");
    reject(body + "{\"end\":7,\"samples\":13,\"capture\":{\"incomplete\":\"true\"}}\n");
    reject(QByteArray(all).replace("\"model\":2,", ""));
    reject(QByteArray(all).replace("\"options\":{}", "\"options\":{\"synthetic\":0}"));
    reject(QByteArray(all).replace("\"rx\":\"\"", "\"rx\":32"));
    reject(QByteArray(all).replace("\"end\":7", "\"end\":7,\"rows\":[]"));
    reject(QByteArray(all).replace("\"task\":\"view\"", "\"task\":\"repairAcc\""));
    auto outOfOrder = lines;
    outOfOrder.swapItemsAt(2, 7);
    reject(outOfOrder.join('\n') + '\n' + QJsonDocument(footer).toJson(QJsonDocument::Compact));
    auto failed = dir.filePath("writer-error.vdr");
    RecordingQueue writer(failed, Session{.nodes = {1}});
    writer.append(b);
    b.rows.front().samples.front()[0] = std::numeric_limits<double>::quiet_NaN();
    writer.append(b);
    mustFail([&] { writer.finish({}); }, "writer error not propagated");
    mustFail([&] { Session::load(failed); }, "partial write approved");
}

int main() {
    try {
        QTemporaryDir dir;
        require(dir.isValid(), "temp");
        interrupted(dir);
        batchOrder(dir);
    } catch (const std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
