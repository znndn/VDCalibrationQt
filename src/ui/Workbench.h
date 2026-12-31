#pragma once
#include "core/Report.h"
#include "protocol/Device.h"
#include <QObject>
#include <QThread>
#include <memory>
#include <optional>
class MainWindow;
class QMenu;
class QTimer;
namespace vd::ui {
struct ResultBundle;
}
namespace Ui {
class MainWindow;
}
class Workbench : public QObject {
  public:
    Workbench(MainWindow& parent, Ui::MainWindow& layout);
    ~Workbench() override;
    void action(const QString& name);
    void offline(const QString& path);
    bool replayTest(const QString& path, const QString& dir);
    bool previewAllowed() const;
    void preview();

  private:
    MainWindow& window;
    Ui::MainWindow& ui;
    enum class Source { None, Preview, Replay, Live } source = Source::None;
    QMenu* menu;
    QString mode = "qua";
    std::shared_ptr<vd::Session> session;
    std::shared_ptr<vd::Analysis> analysis;
    QVector<Eigen::Vector3d> liveMagPoints;
    QMap<int, int> nodeGrades;
    bool busy = false;
    QThread serial;
    vd::Device* connection = nullptr;
    vd::DeviceInfo device;
    vd::Backup baseline;
    QString backupPath;
    std::atomic_int stop{0};
    bool recording = false, paused = false, canApply = false, closeRequested = false;
    std::array<std::shared_ptr<vd::Session>, 4> segments;
    std::array<double, 3> measured{};
    int measuredId = -1;
    struct MotorInputs {
        QString id, turns;
        int speed;
    };
    std::optional<MotorInputs> savedMotorInputs;
    void showRecordedMotor(const vd::Session* data);
    QString motorFile;
    void command(std::function<void()> work, std::function<void()> done, bool stream = false);
    void connectDevice();
    void disconnectDevice();
    void loadBackup();
    void start(QString task);
    void showPlan(QString operation);
    void remember();
    void finishGyro();
    void motorParams(bool save);
    void modeAction(const QString& name);
    void showSession();
    void showResults();
    void updatePlot(const vd::ui::ResultBundle* ready = nullptr);
    void updateLiveCanvas(const vd::Progress& p);
    void run(std::function<void()> work, std::function<void()> finished);
    void exportData();
    void calculate(QString task);
    void log(const QString& text);
    QList<int> ids() const;
    template <class T> T* widget(const char* name) const;
};
