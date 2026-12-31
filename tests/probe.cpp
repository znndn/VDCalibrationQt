#include "protocol/Probe.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>

using namespace vd;

template <class F> static void reject(F f, const char* reason) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(reason);
}

static void roundTrip(const Backup& b, int node, const QString& mode, int field) {
    QTemporaryDir dir;
    require(dir.isValid(), "test directory");
    const auto file = dir.filePath("preview.json");
    const auto initial = previewProbe(b, "test", file, node, mode);
    auto save = [&](const QJsonObject& doc) { saveFile(file, QJsonDocument(doc).toJson()); };
    auto read = [&] { return readProbe(b, "test", file); };
    save(initial.document);
    const auto probe = read();
    const auto& step = probe.plan.steps.first();
    require(step.field == field && step.group.root == node &&
                step.before.size() == (node == 1 ? 1 : 6) &&
                step.before.keys() == step.after.keys(),
            "wrong group");
    auto expected = step.before;
    if (field == 4)
        expected[node].time = 1.000000001;
    else
        expected[node].raw[field - 1][0] = field == 1 ? .0001 : 2.9999;
    require(expected == step.after, "unexpected modification");
    const auto apply = probe.document["apply_token"].toString();
    const auto restore = probe.document["restore_token"].toString();
    require(apply != restore && !apply.isEmpty() && !restore.isEmpty() &&
                previewProbe(b, "test", file, node, mode).document["apply_token"] != apply,
            "confirmations not independent");
    auto moved = dir.filePath("other.json");
    saveFile(moved, QJsonDocument(probe.document).toJson());
    reject([&] { readProbe(b, "test", moved); }, "moved preview");
    reject([&] { readProbe(b, "other", file); }, "wrong backup");
    for (const auto& key : probe.document.keys()) {
        auto incomplete = probe.document;
        incomplete.remove(key);
        save(incomplete);
        reject(read, "missing required field accepted");
    }
    for (auto key : {"before", "after"}) {
        auto invalid = probe.document;
        auto group = invalid[key].toObject();
        group.remove(QString::number(step.group.ids.last()));
        invalid[key] = group;
        save(invalid);
        reject(read, "missing grouped node accepted");
    }
    auto invalid = probe.document;
    auto after = invalid["after"].toObject();
    auto entry = after[QString::number(node)].toArray();
    entry[27] = 999;
    after[QString::number(node)] = entry;
    invalid["after"] = after;
    save(invalid);
    reject(read, "modified reserved field");
    save(probe.document);
    reject([&] { claimProbe(probe, file, true, restore); }, "restore before apply");
    reject([&] { claimProbe(probe, file, false, restore); }, "wrong token");
    claimProbe(probe, file, false, apply);
    reject([&] { claimProbe(read(), file, false, apply); }, "repeated apply");

    ValuesById current = step.before;
    int sends = 0;
    Transport io{[&](const Group&) { return current; },
                 [&](const Change& c) {
                     ++sends;
                     current = c.after;
                     return true;
                 },
                 [](const Group&) { return true; }};
    current[step.group.ids.last()].reserved++;
    require(!commitPlan(probe.plan, b, b.device, io).error.isEmpty() && !sends,
            "changed grouped node did not block write");
    current = step.before;
    const auto receipt = commitPlan(probe.plan, b, b.device, io);
    require(receipt.error.isEmpty() && receipt.verified == 1 && current == step.after,
            "mock apply failed");
    auto staged = b;
    staged.values.insert(current);
    const auto reverse = changes(staged, step.before, {step.group}, 1 << (field - 1));
    reject([&] { claimProbe(probe, file, true, apply); }, "apply token used for restore");
    claimProbe(probe, file, true, restore);
    require(commitPlan(reverse, staged, b.device, io).error.isEmpty() && current == step.before &&
                sends == 2,
            "mock restore failed");
    reject([&] { claimProbe(read(), file, true, restore); }, "repeated restore");
    reject([&] { claimProbe(read(), file, false, apply); }, "repeated cycle");
}

int main() {
    try {
        Backup b;
        b.device = "test";
        for (int id = 0; id < 27; ++id) {
            b.values[id].reserved = quint16(100 + id);
            b.values[id].raw[1][0] = 3.;
        }
        roundTrip(b, 1, "acc-1lsb", 1);
        roundTrip(b, 5, "gyr-1lsb", 2);
        roundTrip(b, 8, "time-1lsb", 4);
        auto attempt = [&](int node, const QString& mode) {
            previewProbe(b, "test", "unused", node, mode);
        };
        reject([&] { attempt(17, "acc-1lsb"); }, "finger as root");
        reject([&] { attempt(1, "mag-1lsb"); }, "unsupported mode");
        b.values[1].raw[0][0] = .00002;
        reject([&] { attempt(1, "acc-1lsb"); }, "off-grid value");
        b.values.remove(17);
        reject([&] { attempt(5, "acc-1lsb"); }, "missing glove member");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
