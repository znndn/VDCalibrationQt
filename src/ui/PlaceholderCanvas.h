#pragma once
#include "core/UiTypes.h"
#include <QFrame>
#include <QVector>

class PlaceholderCanvas : public QFrame {
    Q_OBJECT
  public:
    explicit PlaceholderCanvas(QWidget* parent = nullptr);
    explicit PlaceholderCanvas(const QString& text, QWidget* parent = nullptr);
    void setPlaceholderText(const QString& text);
    QString placeholderText() const { return label; }
    void plot(QString title, QStringList names, QList<QList<double>> series);
    void topology(vd::SuitType model, quint32 online, QList<int> selected);
    void rotate(bool enabled) {
        spatial = enabled;
        update();
    }
    bool hasData() const { return !data.empty() && !data.front().empty(); }

  protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;

  private:
    QString label;
    QStringList legends;
    QList<QList<double>> data;
    QList<int> selection;
    int suit = -1;
    quint32 mask = 0;
    bool spatial = false;
    QPoint last;
    double yaw = .5, pitch = .45;
};
