#pragma once
#include "core/Report.h"
#include <QObject>
#include <memory>
class MainWindow;
class QMenu;
class QTimer;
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
    bool busy = false;
    void showSession();
    void showResults();
    void updatePlot();
    void run(std::function<void()> work, std::function<void()> finished);
    void exportData();
    void calculate(QString task);
    void log(const QString& text);
    QList<int> ids() const;
    template <class T> T* widget(const char* name) const;
};
