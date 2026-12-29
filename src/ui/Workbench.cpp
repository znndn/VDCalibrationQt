#include "ui/Workbench.h"
#include "algo/Diagnostics.h"
#include "algo/Motion.h"
#include "core/Legacy.h"
#include "core/MagStride.h"
#include "ui/MainWindow.h"
#include "ui_MainWindow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QSerialPortInfo>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <cmath>
#include <numbers>
using namespace vd;

static Analysis analyzeRecording(const Session& s);

template <class T> T* Workbench::widget(const char* name) const {
    auto* v = window.findChild<T*>(name);
    Q_ASSERT(v);
    return v;
}
Workbench::Workbench(MainWindow& w, Ui::MainWindow& layout) : QObject(&w), window(w), ui(layout) {
    menu = ui.menubar->addMenu("记录");
    menu->addAction("退出离线回放", this, [this] {
        if (source == Source::Replay)
            disconnectDevice();
    });
    menu->addAction("恢复备份预览…", this, [this] { showPlan("恢复"); });
    menu->addAction("联合求解已载入的 GYR 分段", this, [this] { finishGyro(); });
#ifndef VD_OFFLINE_ONLY
    menu->addAction("保存本次电机速度…", this, [this] { motorParams(true); });
#endif
    auto open = menu->addAction("打开记录…", QKeySequence::Open, this, [this] {
        auto file = QFileDialog::getOpenFileName(&window, "打开离线记录", {}, "会话 (*.vdr)");
        if (!file.isEmpty())
            offline(file);
    });
    auto demo = menu->addAction("ACC 示例", this, [this] { offline({}); });
    menu->addAction("导入旧记录或参数 MAT…", this, [this] {
        if (!previewAllowed())
            return;
        auto path =
            QFileDialog::getOpenFileName(&window, "选择已知来源的 MATLAB 文件", {}, "MAT (*.mat)");
        if (path.isEmpty())
            return;
        auto model = ui.deviceConnectionPanel->currentSuitType();
        bool ok = false;
        auto choice =
            QInputDialog::getItem(&window, "记录布局", "机型取左侧设备选项。请选择文件内容",
                                  {"自动恢复 Qt 导出的记录", "参数 CalibrationParam",
                                   "校准前 10 列", "校准后 10 列", "QuaRawTime 15 列"},
                                  0, false, &ok);
        if (!ok)
            return;
        if (choice.startsWith("参数")) {
            try {
                auto file = readMat(path);
                auto params = importParams(file);
                auto id = widget<QLineEdit>("motorIdEdit")->text().toInt();
                measured = params.motors.value(id);
                measuredId = id;
                QString report = QString("载入 %1 个参数节点，CanAll.need 掩码 %2，电机数 %3\n")
                                     .arg(params.values.size())
                                     .arg(params.need)
                                     .arg(params.motors.size());
                for (auto i : params.nodes) {
                    report += QString("节点 %1，已有项 %2\n").arg(i).arg(params.available.value(i));
                    for (int j = 0; j < 3; ++j)
                        if (params.available[i] & (1 << j)) {
                            for (auto v : params.values[i].raw[j])
                                report += QString::number(v, 'g', 10) + "  ";
                            report += "\n";
                        }
                    if (params.available[i] & 8)
                        report += QString("时间 %1\n").arg(params.values[i].time, 0, 'g', 12);
                }
                if (source != Source::Replay)
                    preview();
                window.setViewState(ViewState::Calibration);
                window.setCalibrationCanvasVisible(false);
                ui.showEdit->setPlainText(report);
                log("仅查看参数，已读取本机所选电机的速度，禁止直接下发");
            } catch (std::exception& e) {
                log(e.what());
            }
            return;
        }
        const bool automatic = choice.startsWith("自动");
        auto hz = automatic ? 0.
                            : QInputDialog::getDouble(&window, "采样频率", "原始采样率 Hz", 60, 1,
                                                      10000, 3, &ok);
        if (!ok)
            return;
        auto s = std::make_shared<Session>();
        auto a = std::make_shared<Analysis>();
        run(
            [=] {
                auto data = readMat(path);
                *s = automatic ? importRecording(data)
                               : importRecording(data, model, hz,
                                                 choice.startsWith("Qua") ? "qua"
                                                 : choice.contains("前")  ? "before"
                                                                          : "after");
                *a = analyzeRecording(*s);
            },
            [this, s, a] {
                session = s;
                analysis = a;
                showSession();
                log(s->options.value("presenceEstimated").toBool()
                        ? "已导入旧 MAT，在线节点和批次为推断值，禁止下发"
                        : "已恢复 MAT 的批次、节点掩码和任务，不含串口原始字节，禁止下发");
            });
    });
    for (bool param : {false, true})
        menu->addAction(param ? "导出九参数 MAT…" : "导出分块记录 MAT…", this, [this, param] {
            if (!session || !analysis)
                return;
            auto path = QFileDialog::getSaveFileName(&window, "保存为新文件", {}, "MAT (*.mat)");
            if (path.isEmpty())
                return;
            run([s = session, a = analysis, path,
                 param] { writeMat(path, param ? exportParams(*s, *a) : exportRecording(*s)); },
                [this, path] { log("已保存 " + path); });
        });
    auto save = menu->addAction("导出报告…", this, [this] { exportData(); });
    menu->addAction("保存记录副本…", this, [this] {
        if (!session)
            return;
        auto file = QFileDialog::getSaveFileName(&window, "保存为新文件", {}, "会话 (*.vdr)");
        if (!file.isEmpty())
            run([s = session, file] { s->save(file); }, [this] { log("已保存记录"); });
    });
    ui.mainToolBar->addSeparator();
    ui.mainToolBar->addActions({open, demo, save});
    ui.mainToolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    ui.tipEdit->setMaximumBlockCount(1000);
    connect(ui.rotate3dAction, &QAction::toggled, ui.axes2Placeholder, &PlaceholderCanvas::rotate);
    connect(widget<QListWidget>("chooseNodeListWidget"), &QListWidget::itemSelectionChanged, this,
            [this] {
                if (session && !busy)
                    updatePlot();
            });
    for (auto key : {"haveMoCheck", "haveAdCheck"})
        connect(widget<QCheckBox>(key), &QCheckBox::toggled, this, [this] { updatePlot(); });
    connect(widget<QComboBox>("chooseDataMenu"), &QComboBox::currentIndexChanged, this,
            [this] { updatePlot(); });
    connect(widget<QLineEdit>("plotLenEdit"), &QLineEdit::editingFinished, this,
            [this] { updatePlot(); });
    log("未连接   可从“记录”打开会话或加载 ACC 示例");
}
Workbench::~Workbench() {
    stop = 2;
    if (serial.isRunning()) {
        serial.quit();
        serial.wait();
    }
}
void Workbench::log(const QString& message) {
    window.statusBar()->showMessage(message);
    window.appendTipLog(message);
}
bool Workbench::previewAllowed() const { return !busy && source != Source::Live; }
void Workbench::preview() {
    if (!previewAllowed())
        return;
    source = Source::Preview;
    segments = {};
    canApply = false;
    session.reset();
    analysis.reset();
    ui.showEdit->clear();
    ui.axes2Placeholder->setPlaceholderText("预览模式");
    ui.deviceConnectionPanel->setEnabled(true);
    window.setWindowTitle("VDCalibrationQt    界面预览");
    log("预览模式，设备操作不可用");
}
void Workbench::run(std::function<void()> work, std::function<void()> finished) {
    if (busy)
        return;
    busy = true;
    ui.mainSplitter->setEnabled(false);
    ui.mainToolBar->setEnabled(false);
    menu->setEnabled(false);
    auto* watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, finished] {
        auto message = watcher->result();
        watcher->deleteLater();
        busy = false;
        ui.mainSplitter->setEnabled(true);
        ui.mainToolBar->setEnabled(true);
        menu->setEnabled(true);
        if (message.isEmpty())
            finished();
        else
            log("操作失败   " + message);
    });
    watcher->setFuture(QtConcurrent::run([work]() -> QString {
        try {
            work();
            return {};
        } catch (std::exception& e) {
            return QString::fromUtf8(e.what());
        }
    }));
}
QList<int> Workbench::ids() const {
    auto* list = widget<QListWidget>("chooseNodeListWidget");
    QList<int> nodes;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->isSelected())
            nodes << i;
    return expand(ui.deviceConnectionPanel->currentSuitType(), nodes);
}
// Run only on a loaded recording. Keep the displayed fit and write preview on
// the original path, even when only the diagnostic fit succeeds.
static Analysis analyzeRecording(const Session& s) {
    Analysis a;
    try {
        a = analyze(s);
    } catch (const std::exception& e) {
        a.warnings << QString::fromUtf8(e.what());
    }
    if ((s.task == "mag" && s.mode == "qua") || (s.task == "repairMag" && s.mode == "after")) {
        const auto c = compareMagStride(s);
        QString text =
            QString("MAG 选样对照（仅诊断）  原版 %1 行，按布局 %2 行，交集 %3 行，分歧 %4 行")
                .arg(c.legacy.accepted)
                .arg(c.layout.accepted)
                .arg(c.overlap)
                .arg(c.different);
        if (c.firstBatch)
            text += QString("\n首处分歧在第 %1 批、第 %2 行，%3 s。")
                        .arg(c.firstBatch)
                        .arg(c.firstRow)
                        .arg(c.firstTime);
        for (const auto& n : c.nodes) {
            text += QString("\n节点 %1  ").arg(n.id);
            if (!n.legacy.failure.isEmpty() || !n.layout.failure.isEmpty()) {
                text += QString("原版 %1，按布局 %2")
                            .arg(n.legacy.failure.isEmpty() ? "可拟合" : n.legacy.failure,
                                 n.layout.failure.isEmpty() ? "可拟合" : n.layout.failure);
                continue;
            }
            double delta = 0;
            for (size_t i = 0; i < n.legacy.params.size(); ++i)
                delta = std::max(delta, std::abs(n.layout.params[i] - n.legacy.params[i]));
            text += QString("半径 %1 / %2 G，九参数最大绝对差 %3")
                        .arg(n.legacy.radius, 0, 'g', 8)
                        .arg(n.layout.radius, 0, 'g', 8)
                        .arg(delta, 0, 'g', 6);
        }
        a.warnings << text;
    }
    return a;
}
void Workbench::offline(const QString& path) {
    if (!previewAllowed())
        return;
    log("正在加载并复算…");
    auto s = std::make_shared<Session>();
    auto a = std::make_shared<Analysis>();
    run(
        [path, s, a] {
            *s = path.isEmpty() ? example() : Session::load(path);
            *a = analyzeRecording(*s);
        },
        [this, s, a] {
            session = s;
            analysis = a;
            showSession();
        });
}
void Workbench::showSession() {
    source = Source::Replay;
    window.setWindowTitle("VDCalibrationQt    离线回放 · 禁止下发");
    window.setPrivilegeLevel(PrivilegeLevel::Factory);
    auto* combo = widget<QComboBox>("chooseSuitTypeMenu");
    combo->setCurrentIndex(int(session->model));
    ui.deviceConnectionPanel->setEnabled(false);
    auto* list = widget<QListWidget>("chooseNodeListWidget");
    QSignalBlocker block(list);
    for (int i = 0; i < list->count(); ++i)
        list->item(i)->setSelected(session->nodes.contains(i));
    window.setViewState(session->task == "view" ? ViewState::DataView : ViewState::Calibration);
    remember();
    showResults();
    log(QString("离线回放   %1 行   %2 Hz   无串口操作").arg(session->size()).arg(session->hz));
}
void Workbench::showResults() {
    ui.infoTextLabel->setText(QString("%1   %2 行   入选 %3   %4 面")
                                  .arg(session->task.toUpper())
                                  .arg(session->size())
                                  .arg(analysis->selection.accepted)
                                  .arg(analysis->selection.faces));
    ui.showEdit->setPlainText(summary(*session, *analysis));
    updatePlot();
    window.setCalibrationCanvasVisible(session->task == "view" || !analysis->results.empty());
}
void Workbench::updatePlot() {
    if (!session || !analysis)
        return;
    auto selected = ids();
    quint32 mask = 0;
    for (auto& b : session->batches)
        if (!b.rows.empty())
            mask |= b.rows.back().present;
    widget<PlaceholderCanvas>("axes1Placeholder")->topology(session->model, mask, selected);
    int id = -1;
    for (int node : selected)
        if (session->nodes.contains(node)) {
            id = node;
            break;
        }
    auto* plot = ui.axes2Placeholder;
    if (id < 0) {
        plot->setPlaceholderText("请选择记录中的节点");
        return;
    }
    if (window.m_viewState == ViewState::Calibration) {
        for (auto& n : analysis->results)
            if (n.id == id) {
                auto& f = n.fit;
                QList<double> before, after, target;
                for (int k = 0; k < f.input.rows(); k += std::max(1, int(f.input.rows() / 3000))) {
                    before << f.input.row(k).norm();
                    after << f.corrected.row(k).norm();
                    target << f.targets[k];
                }
                plot->plot(QString("节点 %1    %2 模长    RMSE  %3 → %4")
                               .arg(id)
                               .arg(session->task.toUpper())
                               .arg(f.rmse(false), 0, 'g', 5)
                               .arg(f.rmse(true), 0, 'g', 5),
                           {"校准前", "校准后", "目标"}, {before, after, target});
                return;
            }
    }
    int type = widget<QComboBox>("chooseDataMenu")->currentIndex();
    if (type >= 3 && session->width < 15) {
        plot->setPlaceholderText("本记录没有四元数或时间列");
        return;
    }
    int offset = type == 4   ? 9
                 : type == 3 ? 11
                             : type * 3,
        count = type == 4   ? 2
                : type == 3 ? 4
                            : 3;
    bool norm = widget<QCheckBox>("haveMoCheck")->isChecked() && type != 4;
    bool ad = widget<QCheckBox>("haveAdCheck")->isChecked() && type < 3;
    QStringList names = type == 4   ? QStringList{"主机 s", "传感器 s"}
                        : type == 3 ? QStringList{"w", "x", "y", "z"}
                                    : QStringList{"x", "y", "z"};
    const double scales[] = {9.8 * 8 / 32768, .07 * std::numbers::pi / 180, 8. / 32768};
    QList<QList<double>> data(norm ? 1 : count);
    qsizetype total = session->size(),
              start =
                  std::max<qsizetype>(0, total - widget<QLineEdit>("plotLenEdit")->text().toInt()),
              k = 0;
    auto pos = session->nodes.indexOf(id);
    for (auto& b : session->batches)
        for (auto& r : b.rows) {
            if (k++ < start || (k - start) % std::max<qsizetype>(1, (total - start) / 3000))
                continue;
            double ss = 0;
            for (int j = 0; j < count; ++j) {
                double v = r.samples[pos][offset + j] / (ad ? scales[type] : 1);
                ss += v * v;
                if (!norm)
                    data[j] << v;
            }
            if (norm)
                data[0] << std::sqrt(ss);
        }
    plot->plot(QString("节点 %1    %2    %3")
                   .arg(id)
                   .arg(widget<QComboBox>("chooseDataMenu")->currentText())
                   .arg(ad ? "AD" : ""),
               norm ? QStringList{"模值"} : names, std::move(data));
}
void Workbench::exportData() {
    if (!session || !analysis ||
        (analysis->results.empty() && analysis->extra.empty() &&
         analysis->selection.mask.empty())) {
        log("需要先完成求解");
        return;
    }
    auto dir = QFileDialog::getExistingDirectory(&window, "选择报告目录");
    if (dir.isEmpty())
        return;
    dir += "/" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    run([s = session, a = analysis, dir] { report(dir, *s, *a); },
        [this, dir] { log("报告已导出 " + dir); });
}
void Workbench::calculate(QString task) {
    if (!session)
        return;
    canApply = false;
    auto output = std::make_shared<Analysis>();
    run(
        [s = session, output, task] {
            auto copy = *s;
            copy.task = task;
            *output = analyze(copy);
        },
        [this, output, task] {
            session = std::make_shared<Session>(*session);
            session->task = task;
            analysis = output;
            canApply = false;
            showResults();
            log("复算完成，点击“校准界面”查看九参数");
        });
}
void Workbench::action(const QString& name) {
    try {
        modeAction(name);
    } catch (const std::exception& e) {
        log(QString::fromUtf8(e.what()));
    }
}
bool Workbench::replayTest(const QString& path, const QString& dir) {
    try {
        session = std::make_shared<Session>(Session::load(path));
        analysis = std::make_shared<Analysis>(analyzeRecording(*session));
        showSession();
        QApplication::processEvents();
        require(analysis->complete(*session) && !analysis->results.empty() &&
                    ui.axes2Placeholder->hasData() &&
                    ui.showEdit->toPlainText().contains(
                        QString::number(analysis->results.front().fit.bias.x(), 'g', 10)),
                "回放界面未显示计算结果");
        if (session->task == "mag" || session->task == "repairMag") {
            window.setCalibrationCanvasVisible(false);
            QApplication::processEvents();
            require(ui.showEdit->isVisible() && ui.showEdit->toPlainText().contains("MAG 选样对照"),
                    "回放界面未显示 MAG 对照");
        }
        report(dir, *session, *analysis);
        return window.grab().save(dir + "/replay.png");
    } catch (std::exception& e) {
        qWarning("%s", e.what());
        return false;
    }
}
namespace {
QString captureFile(QString kind, QString suffix) {
    auto home =
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/VDCalibrationQt/";
    require(QDir().mkpath(home), "无法创建数据目录");
    return home + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz") + "-" + kind +
           suffix;
}
const char* checks[] = {"g8000Check", "g24000Check", "g36000Check", "staticCalCheck"};
} // namespace

void Workbench::command(std::function<void()> work, std::function<void()> done, bool stream) {
    require(!busy, "已有操作正在执行");
    if (!connection) {
        connection = new Device;
        connection->moveToThread(&serial);
        connect(&serial, &QThread::finished, connection, &QObject::deleteLater);
        serial.start();
    }
    busy = true;
    recording = stream;
    ui.mainSplitter->setEnabled(stream);
    menu->setEnabled(false);
    ui.mainToolBar->setEnabled(false);
    ui.modeSelectPanel->setEnabled(!stream);
    ui.nodeSelectionPanel->setEnabled(!stream);
    QMetaObject::invokeMethod(
        connection,
        [this, work, done] {
            QString error;
            try {
                work();
            } catch (std::exception& e) {
                error = QString::fromUtf8(e.what());
            }
            QMetaObject::invokeMethod(
                this,
                [this, error, done] {
                    busy = false;
                    recording = false;
                    ui.mainSplitter->setEnabled(true);
                    menu->setEnabled(true);
                    ui.mainToolBar->setEnabled(true);
                    ui.modeSelectPanel->setEnabled(true);
                    ui.nodeSelectionPanel->setEnabled(true);
                    if (error.isEmpty()) {
                        try {
                            done();
                        } catch (std::exception& e) {
                            log(e.what());
                        }
                    } else {
                        canApply = false;
                        log(error);
                        if (source == Source::Live &&
                            (error.contains("断开") || error.contains("掉线") ||
                             error.contains("无有效帧")))
                            disconnectDevice();
                    }
                    if (closeRequested && !busy) {
                        closeRequested = false;
                        disconnectDevice();
                    }
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}
void Workbench::connectDevice() {
    require(source == Source::None || source == Source::Preview, "请先退出当前会话");
    auto model = ui.deviceConnectionPanel->currentSuitType();
    nodeCount(model);
    auto port = widget<QComboBox>("comMenu")->currentData().toString();
    require(!port.isEmpty(), "请搜索并选择目标串口");
    if (QMessageBox::question(
            &window, "确认目标",
            QString("确认 %1 是 %2，且其他软件已释放串口？\n将按 3000000 波特率读取握手。")
                .arg(port, suitTypeDisplayNames()[int(model)]),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    auto result = std::make_shared<DeviceInfo>();
    auto path = captureFile("wire", ".tsv");
    log("连接中   " + port);
    command([this, result, port, model, path] { *result = connection->open(port, model, path); },
            [this, result, path] {
                source = Source::Live;
                device = *result;
                session.reset();
                analysis.reset();
                segments = {};
                canApply = false;
                backupPath.clear();
                baseline = {};
                ui.showEdit->clear();
                ui.axes2Placeholder->setPlaceholderText("等待采集");
                window.setPrivilegeLevel(device.role);
                window.setViewState(ViewState::Connected);
                window.setWindowTitle("VDCalibrationQt    实机 · " + device.identity);
                widget<QComboBox>("chooseSuitTypeMenu")->setEnabled(false);
                widget<QComboBox>("comMenu")->setEnabled(false);
                ui.infoTextLabel->setText(device.description);
                ui.menubar->actions().first()->setEnabled(false);
                log("连接成功   " + device.description + "   日志 " + path);
            });
}
void Workbench::disconnectDevice() {
    if (recording) {
        stop = 2;
        closeRequested = true;
        return;
    }
    if (busy)
        return;
    auto clear = [this] {
        source = Source::None;
        session.reset();
        analysis.reset();
        segments = {};
        baseline = {};
        device = {};
        canApply = false;
        backupPath.clear();
        window.setViewState(ViewState::Disconnected);
        window.setPrivilegeLevel(PrivilegeLevel::Normal);
        ui.menubar->actions().first()->setEnabled(true);
        ui.deviceConnectionPanel->setEnabled(true);
        widget<QComboBox>("chooseSuitTypeMenu")->setEnabled(true);
        widget<QComboBox>("comMenu")->setEnabled(true);
        window.setWindowTitle("VDCalibrationQt    未连接");
        ui.showEdit->clear();
        log("会话已关闭");
    };
    if (source == Source::Live)
        command([this] { connection->close(); }, clear);
    else
        clear();
}
void Workbench::loadBackup() {
    auto nodes = ids();
    require(!nodes.empty(), "请先选节点");
    auto b = std::make_shared<Backup>();
    auto path = captureFile("parameters", ".vdbackup");
    backupPath.clear();
    log("正在读取 Raw 和 Time 参数…");
    command(
        [this, b, nodes, path] {
            *b = connection->backup(nodes);
            b->save(path);
        },
        [this, b, path] {
            baseline = *b;
            backupPath = path;
            QString text;
            QTextStream out(&text);
            out.setRealNumberPrecision(12);
            for (auto it = b->values.begin(); it != b->values.end(); ++it) {
                out << "节点 " << it.key() << "     时间 " << it->time << "\n";
                bool glove = hand(b->model, false).contains(it.key()) ||
                             hand(b->model, true).contains(it.key());
                int j = 0;
                for (auto& a : it->raw) {
                    int grade = parameterGrade(a, j, glove);
                    out << QStringList{"ACC", "GYR", "MAG"}[j++] << "    "
                        << QStringList{"正常", "未校准", "异常"}[grade] << "   ";
                    for (double v : a)
                        out << v << "   ";
                    out << "\n";
                }
            }
            ui.showEdit->setPlainText(text);
            window.setCalibrationCanvasVisible(false);
            log(QString("已验证 %1 个节点的备份   ").arg(b->values.size()) + path);
        });
}
void Workbench::start(QString task) {
    require(source == Source::Live, "需要已确认的设备");
    Session meta;
    meta.model = device.model;
    meta.nodes = ids();
    meta.hz = device.hz;
    meta.task = task;
    meta.mode = task == "view"                                           ? mode
                : task.startsWith("repair") || task.startsWith("detect") ? "after"
                : task == "basic"                                        ? "before"
                                                                         : "qua";
    if (task == "view") {
        int area = widget<QComboBox>("chooseBodyMenu")->currentIndex();
        if (area == 1 || area == 2)
            meta.nodes = hand(meta.model, area == 2);
        if (area == 0)
            for (bool left : {false, true})
                for (int id : hand(meta.model, left))
                    meta.nodes.removeAll(id);
    }
    if (!device.left || !device.right)
        for (bool left : {false, true})
            if (!(left ? device.left : device.right)) {
                auto ids = hand(meta.model, left);
                if ((meta.model == SuitType::DreamsCapX1 || meta.model == SuitType::VDSuit) &&
                    device.body)
                    ids.removeFirst();
                for (auto id : ids)
                    meta.nodes.removeAll(id);
            }
    meta.width = meta.mode == "qua" ? 15 : 10;
    meta.options["gym"] = widget<QAbstractButton>("calibraModeToggleButton")->isChecked();
    if (task == "static")
        meta.options["time"] = true;
    if (task == "motor") {
        require(widget<QComboBox>("motorSpeedCombo")->currentIndex() < 3, "请选择有效速度");
        meta.options["speed"] = widget<QComboBox>("motorSpeedCombo")->currentText().toInt();
        meta.options["circles"] = widget<QLineEdit>("circlesNumEdit")->text().toInt();
        meta.options["motorId"] = widget<QLineEdit>("motorIdEdit")->text().toInt();
        QMessageBox::information(
            &window, "电机速度采集",
            "仅记录首个节点。开始后静置两秒，由操作员按规程启停电机，停止两秒后点击“结束采集”。");
    }
    meta.check();
    stop = 0;
    paused = false;
    canApply = false;
    auto path = captureFile(task, ".vdr");
    auto full = std::make_shared<Session>(), display = std::make_shared<Session>(meta);
    auto result = std::make_shared<Analysis>();
    session = display;
    analysis = std::make_shared<Analysis>();
    log("自动录制   " + path);
    window.setCalibrationCanvasVisible(true);
    auto notify = [this, display](Progress p) {
        QMetaObject::invokeMethod(
            this,
            [this, display, p = std::move(p)] {
                if (session != display)
                    return;
                display->batches.push_back(p.recent);
                if (display->batches.size() > 300)
                    display->batches.erase(display->batches.begin());
                ui.infoTextLabel->setText(QString("%1   %2 行   入选 %3   %4 面")
                                              .arg(p.message)
                                              .arg(p.rows)
                                              .arg(p.selected)
                                              .arg(p.faces));
                window.statusBar()->showMessage(
                    QString("接收 %1    错误 %2    估计丢帧 %3    峰值积压 %4 B    最慢批次 %5 ms")
                        .arg(p.frames)
                        .arg(p.errors)
                        .arg(p.gaps)
                        .arg(p.backlog)
                        .arg(p.ms, 0, 'f', 2));
                if (!paused)
                    updatePlot();
            },
            Qt::QueuedConnection);
    };
    command(
        [this, meta, full, path, result, notify] {
            *full = connection->collect(meta, path, stop, notify);
            try {
                if (stop != 2)
                    *result = analyze(*full);
                else
                    result->selection = selectSamples(*full);
            } catch (std::exception& e) {
                result->warnings << e.what();
            }
        },
        [this, full, result, path] {
            session = full;
            analysis = result;
            canApply = stop != 2 && result->warnings.isEmpty() && !result->results.empty() &&
                       result->complete(*full);
            if (stop != 2)
                remember();
            showResults();
            log((stop == 2 ? "已取消，原始记录已保留   " : "采集结束   ") + path);
        },
        true);
}
void Workbench::remember() {
    int i = gyroSlot(session->task);
    if (i < 0)
        return;
    segments[i] = session;
    widget<QCheckBox>(checks[i])->setChecked(true);
    if (i == 3)
        widget<QCheckBox>("timeCalCheck")->setChecked(true);
}
void Workbench::finishGyro() {
    if (busy || !session)
        return;
    auto list = segments;
    for (int i = 0; i < 4; ++i) {
        if (!widget<QCheckBox>(checks[i])->isChecked())
            list[i].reset();
        else if (!list[i]) {
            log("所选档位尚未采集或导入");
            return;
        }
    }
    auto result = std::make_shared<Analysis>();
    bool time = widget<QCheckBox>("timeCalCheck")->isChecked();
    canApply = false;
    int id = widget<QLineEdit>("motorIdEdit")->text().toInt();
    auto speed = id == measuredId ? measured : std::array<double, 3>{};
    auto joined = std::make_shared<Session>();
    run(
        [result, list, time, speed, joined, id] {
            *joined = joinGyro(list, time, speed, id);
            *result = analyze(*joined);
        },
        [this, result, joined] {
            session = joined;
            analysis = result;
            canApply = source == Source::Live;
            showResults();
            log(session->options["measured"].toBool() ? "已用当前电机三档实测速度"
                                                      : "电机实测不全或 ID 变化，本次均用默认速度");
        });
}
void Workbench::motorParams(bool save) {
    try {
        int id = widget<QLineEdit>("motorIdEdit")->text().toInt();
        if (save) {
            require(session && analysis && session->task == "motor" && !analysis->extra.empty() &&
                        analysis->motorSpeedEligible,
                    "本次电机结果无效或圈数存疑");
            id = session->options["motorId"].toInt();
        }
        motorFile =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/motor.json";
        QDir().mkpath(QFileInfo(motorFile).absolutePath());
        QJsonObject db;
        QFile f(motorFile);
        if (f.exists()) {
            require(f.open(QIODevice::ReadOnly), "电机文件不可读");
            db = json(f.readAll());
            f.close();
        }
        auto motor = db[QString::number(id)].toObject();
        if (save) {
            auto& v = analysis->extra.first();
            auto key = QString::number(session->options["speed"].toInt());
            if (motor.contains(key) &&
                QMessageBox::question(&window, "替换本地记录", "确认替换该电机此档的本地速度？",
                                      QMessageBox::Yes | QMessageBox::Cancel,
                                      QMessageBox::Cancel) != QMessageBox::Yes)
                return;
            motor[key] = QJsonObject{{"MotorSpeed", v(0, 0)},
                                     {"RateGYR", v(0, 1)},
                                     {"MotorErr", v(0, 2)},
                                     {"CirclesNum", 10},
                                     {"date", QDateTime::currentDateTime().toString(Qt::ISODate)}};
            db[QString::number(id)] = motor;
            saveFile(motorFile, QJsonDocument(db).toJson());
        }
        int i = 0;
        for (auto k : {"8000", "24000", "36000"}) {
            const auto entry = motor[k].toObject();
            measured[i++] =
                measuredMotorSpeed(entry["MotorSpeed"].toDouble(), entry["CirclesNum"].toDouble());
        }
        measuredId = id;
        log(QString("电机 %1   8000 / 24000 / 36000   %2 / %3 / %4 rad/s   缺档则全部回退默认")
                .arg(id)
                .arg(measured[0])
                .arg(measured[1])
                .arg(measured[2]));
    } catch (std::exception& e) {
        log(e.what());
    }
}
void Workbench::showPlan(QString operation) {
    try {
        require(!busy && (source == Source::Live || source == Source::Replay),
                "请先连接或打开记录");
        const bool live = source == Source::Live;
        auto selected = ids();
        auto model = ui.deviceConnectionPanel->currentSuitType();
        auto targets =
            groups(model, selected, live ? device.right : true, live ? device.left : true);
        Backup b;
        if (live) {
            require(!backupPath.isEmpty(), "请先读取并备份所选节点");
            b = Backup::load(backupPath);
            require(b.device == device.identity && b.values == baseline.values, "设备或备份已变化");
        } else {
            b.device = "离线示例基准（单位矩阵，不代表设备原值）";
            b.model = model;
            for (auto g : targets)
                for (int id : g.ids)
                    b.values.insert(id, Params{});
        }
        int fields = 0;
        ValuesById proposed;
        bool eligible = live && device.role == PrivilegeLevel::Factory;
        if (operation == "恢复") {
            require(live, "请先读取当前设备参数");
            auto path = QFileDialog::getOpenFileName(&window, "选择同一设备原始备份", {},
                                                     "参数备份 (*.vdbackup)");
            if (path.isEmpty())
                return;
            auto restore = Backup::load(path);
            require(restore.device == b.device && restore.model == b.model, "恢复目标不匹配");
            proposed = restore.values;
            fields = 15;
            for (auto g : targets)
                for (int id : g.ids)
                    require(proposed.contains(id), "恢复备份缺少选中节点");
        } else if (operation == "Reset") {
            int bit = 1;
            for (auto key : {"checkAcc", "checkGyr", "checkMag", "checkTime"}) {
                if (widget<QCheckBox>(key)->isChecked())
                    fields |= bit;
                bit *= 2;
            }
            for (int id : selected)
                proposed.insert(id, Params{});
        } else {
            require(session && analysis && !analysis->results.empty(), "当前无可预览的求解结果");
            QString task = session->task;
            bool time = session->options["time"].toBool(task == "static");
            fields = task.contains("acc", Qt::CaseInsensitive)   ? 1
                     : task.contains("mag", Qt::CaseInsensitive) ? 4
                                                                 : 2;
            if (fields == 2 && time)
                fields |= 8;
            auto filter = *analysis;
            std::erase_if(filter.results, [&](auto& n) { return !selected.contains(n.id); });
            require(!filter.results.empty(), "所选节点无校准结果");
            proposed = merge(b.values, filter, task, time);
            eligible &= canApply && analysis->warnings.empty() && task != "mag";
        }
        auto plan = changes(b, proposed, targets, fields);
        QDialog dialog(&window);
        dialog.setWindowTitle(operation + " · 预览");
        dialog.resize(720, 520);
        auto* layout = new QVBoxLayout(&dialog);
        auto* diff = new QPlainTextEdit(&dialog);
        diff->setReadOnly(true);
        diff->setPlainText(plan.preview() + "\n备份  " + backupPath + "\n" +
                           (eligible ? "执行前仍需逐次确认，任何失败将停止。"
                                     : "只读预览，当前来源、权限或校验条件不满足实写要求。"));
        layout->addWidget(diff);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
        auto* proceed = buttons->addButton("请求本次执行…", QDialogButtonBox::ActionRole);
        proceed->setEnabled(eligible && !plan.steps.empty());
        proceed->setAutoDefault(false);
        connect(proceed, &QPushButton::clicked, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        if (dialog.exec() != QDialog::Accepted || !eligible || plan.steps.empty())
            return;
        auto text = QInputDialog::getText(
            &window, "最终确认",
            device.identity + "\n" +
                QString("共 %1 条指令。请核对设备、节点和备份。\n确认本次操作请输入 确认%2")
                    .arg(plan.steps.size())
                    .arg(operation));
        if (text != "确认" + operation)
            return;
        auto receipt = std::make_shared<Receipt>();
        canApply = false;
        auto path = backupPath;
        backupPath.clear();
        command(
            [this, plan, path, receipt] {
                *receipt = connection->apply(plan, path, device.identity);
            },
            [this, receipt, path] {
                log(QString("应答 %1   读回一致 %2   %3   恢复备份 %4")
                        .arg(receipt->acknowledged)
                        .arg(receipt->verified)
                        .arg(receipt->error.isEmpty() ? "复测收到数据，请核对性能" : receipt->error,
                             path));
            });
    } catch (std::exception& e) {
        log(e.what());
    }
}
void Workbench::modeAction(const QString& name) {
    if (name == "断开连接") {
        disconnectDevice();
        return;
    }
    if (recording) {
        if (name == "结束" || name == "完成" || name == "结束采集" || name == "结束收集")
            stop = 1;
        else if (name == "取消")
            stop = 2;
        else if (name == "暂停" || name == "继续") {
            paused = name == "暂停";
            log(paused ? "仅暂停刷新，仍在录制" : "继续刷新");
        } else if (name == "清除")
            session->batches.clear();
        else
            log("当前正在录制，请先完成或取消");
        return;
    }
    if (busy)
        return;
#ifdef VD_OFFLINE_ONLY
    if (name == "搜索串口" || name == "连接设备" || name == "读取电机参数") {
        log("离线试用版不访问串口和本机电机库");
        return;
    }
#endif
    if (name == "搜索串口") {
        require(source == Source::None || source == Source::Preview, "当前会话不能搜索串口");
        auto* combo = widget<QComboBox>("comMenu");
        combo->clear();
        for (auto& port : QSerialPortInfo::availablePorts())
            combo->addItem(port.portName() + "   " + port.description(), port.portName());
        combo->setCurrentIndex(-1);
        log("已列出串口，请核实目标后选择");
        return;
    }
    if (name == "连接设备") {
        connectDevice();
        return;
    }
    if (name.startsWith("切换模式")) {
        if (name.endsWith("校准前"))
            mode = "before";
        if (name.endsWith("校准后"))
            mode = "after";
        if (name.endsWith("QuaRawTime"))
            mode = "qua";
        if (session) {
            updatePlot();
            window.setCalibrationCanvasVisible(true);
        }
        log(name);
        return;
    }
    if (source == Source::None || source == Source::Preview) {
        log(name + "   未连接实机");
        return;
    }
    if (name == "开发者模式登录") {
        auto* edit = widget<QLineEdit>("passwordEdit");
        QString pass = edit->text();
        edit->clear();
        if (source != Source::Live)
            return;
        auto role = std::make_shared<PrivilegeLevel>();
        command([this, role, pass] { *role = connection->login(pass); },
                [this, role] {
                    device.role = *role;
                    window.setPrivilegeLevel(*role);
                    window.setViewState(ViewState::Connected);
                    log(*role == PrivilegeLevel::Normal ? "未获得权限" : "已通过本机授权校验");
                });
        return;
    }
    if (name == "写入参数" || name.startsWith("Reset")) {
        showPlan(name == "写入参数" ? "写入" : "Reset");
        return;
    }
    if (name == "读取参数" && source == Source::Live) {
        loadBackup();
        return;
    }
    if (name == "读取电机参数") {
        motorParams(false);
        return;
    }
    if (name == "版本读取" && source == Source::Live) {
        auto versions = std::make_shared<QString>();
        auto nodes = ids();
        command([this, versions, nodes] { *versions = connection->versions(nodes); },
                [this, versions] {
                    ui.showEdit->setPlainText(*versions);
                    window.setCalibrationCanvasVisible(false);
                });
        return;
    }
    if (name == "计算误差") {
        require(bool(session), "请先录制 QuaRawTime 数据");
        canApply = false;
        calculate("angle");
        return;
    }
    if (name == "完成" && session && gyroSlot(session->task) >= 0) {
        finishGyro();
        return;
    }
    if (name == "清除") {
        ui.axes2Placeholder->setPlaceholderText("曲线已清除");
        return;
    }
    QString task;
    if (name == "开始" || name == "开始收集")
        task = "view";
    if (name == "收集数据：力速度")
        task = "acc";
    if (name == "收集数据：磁感应")
        task = "mag";
    if (name == "电机采集")
        task = "motor";
    if (name == "收集数据：角速度") {
        auto* speed = widget<QComboBox>("motorSpeedCombo");
        task = speed->currentIndex() == 3 ? "static" : "gyr" + speed->currentText();
    }
    if (name == "基础检测")
        task = "basic";
    if (name == "静态性能")
        task = "detectStatic";
    if (name == "动态性能")
        task = "detectDynamic";
    if (name == "力速度修复")
        task = "repairAcc";
    if (name == "角速度修复")
        task = "repairGyr";
    if (name == "磁感应修复")
        task = "repairMag";
    if (!task.isEmpty()) {
        if (source == Source::Live) {
            if (task.startsWith("repair"))
                require(device.role != PrivilegeLevel::Normal, "修复需要管理员授权");
            start(task);
        } else if (task == "view") {
            updatePlot();
            window.setCalibrationCanvasVisible(true);
        } else
            calculate(task);
    } else
        log(name);
}
