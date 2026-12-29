#include "ui/Workbench.h"
#include "ui/MainWindow.h"
#include "ui_MainWindow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QStatusBar>
#include <QToolBar>
#include <QtConcurrent>
#include <cmath>
#include <numbers>
using namespace vd;

template <class T> T* Workbench::widget(const char* name) const {
    auto* v = window.findChild<T*>(name);
    Q_ASSERT(v);
    return v;
}
Workbench::Workbench(MainWindow& w, Ui::MainWindow& layout) : QObject(&w), window(w), ui(layout) {
    menu = ui.menubar->addMenu("记录");
    auto open = menu->addAction("打开记录…", QKeySequence::Open, this, [this] {
        auto file = QFileDialog::getOpenFileName(&window, "打开离线记录", {}, "会话 (*.vdr)");
        if (!file.isEmpty())
            offline(file);
    });
    auto demo = menu->addAction("ACC 示例", this, [this] { offline({}); });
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
Workbench::~Workbench() = default;
void Workbench::log(const QString& message) {
    window.statusBar()->showMessage(message);
    window.appendTipLog(message);
}
bool Workbench::previewAllowed() const { return !busy && source != Source::Live; }
void Workbench::preview() {
    if (!previewAllowed())
        return;
    source = Source::Preview;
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
void Workbench::offline(const QString& path) {
    if (!previewAllowed())
        return;
    log("正在加载并复算…");
    auto s = std::make_shared<Session>();
    auto a = std::make_shared<Analysis>();
    run(
        [path, s, a] {
            *s = path.isEmpty() ? example() : Session::load(path);
            if (s->task != "view")
                try {
                    *a = analyze(*s);
                } catch (std::exception& e) {
                    a->warnings << e.what();
                }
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
    window.setCalibrationCanvasVisible(true);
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
    if (!session || !analysis || analysis->results.empty()) {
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
    auto output = std::make_shared<Analysis>();
    run(
        [s = session, output, task] {
            auto copy = *s;
            copy.task = task;
            *output = analyze(copy);
        },
        [this, output, task] {
            session->task = task;
            analysis = output;
            showResults();
            log("复算完成，点击“校准界面”查看九参数");
        });
}
void Workbench::action(const QString& name) {
    if (busy)
        return;
    if (source != Source::Replay) {
        log(name + "   请连接设备或打开记录");
        return;
    }
    if (name == "收集数据：力速度")
        calculate("acc");
    else if (name == "收集数据：磁感应")
        calculate("mag");
    else if (name == "收集数据：角速度") {
        int index = widget<QComboBox>("motorSpeedCombo")->currentIndex();
        calculate(index == 3 ? "static"
                             : "gyr" + widget<QComboBox>("motorSpeedCombo")->currentText());
    } else if (name == "完成")
        calculate(session->task);
    else if (name == "清除")
        ui.axes2Placeholder->setPlaceholderText("曲线已清除，原记录保留");
    else if (name == "写入参数") {
        window.setCalibrationCanvasVisible(false);
        log("离线预览，禁止下发。九参数见状态区");
    } else {
        updatePlot();
        log("离线回放   " + name);
    }
}
bool Workbench::replayTest(const QString& path, const QString& dir) {
    try {
        session = std::make_shared<Session>(Session::load(path));
        analysis = std::make_shared<Analysis>(analyze(*session));
        showSession();
        QApplication::processEvents();
        require(!analysis->results.empty() && ui.axes2Placeholder->hasData() &&
                    ui.showEdit->toPlainText().contains(
                        QString::number(analysis->results.front().fit.bias.x(), 'g', 10)),
                "回放界面未显示计算结果");
        report(dir, *session, *analysis);
        return window.grab().save(dir + "/replay.png");
    } catch (std::exception& e) {
        qWarning("%s", e.what());
        return false;
    }
}
