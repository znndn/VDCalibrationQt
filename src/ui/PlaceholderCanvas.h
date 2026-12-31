#pragma once
#include "core/UiTypes.h"
#include "ui/Plot2DWidget.h"
#include "ui/Plot3DWidget.h"
#include <QFrame>
#include <QMap>
#include <QStackedLayout>

namespace vd::ui {
class BodyTopologyWidget;
}

class PlaceholderCanvas : public QFrame {
    Q_OBJECT
  public:
    explicit PlaceholderCanvas(QWidget* parent = nullptr);
    explicit PlaceholderCanvas(const QString& text, QWidget* parent = nullptr);

    void setPlaceholderText(const QString& text);
    QString placeholderText() const { return m_label; }
    void setWelcomeMode(bool enabled);

    // Existing API kept compatible with Workbench / tests.
    void plot(QString title, QStringList names, QList<QList<double>> series);
    void topology(vd::SuitType model, quint32 online, QList<int> selected,
                  const QMap<int, int>& grades = {});
    void rotate(bool enabled);
    bool hasData() const;

    // Rich MATLAB-equivalent plotting APIs.
    void setPlot2D(vd::ui::Plot2DSpec spec);
    void setPlot3D(vd::ui::Plot3DSpec spec);
    void setFaceGrid(vd::ui::FaceGridSpec spec);

  signals:
    void nodeClicked(int nodeId);

  protected:
    void paintEvent(QPaintEvent* event) override;

  private:
    void ensureStacked();
    void updateActiveLayer();

    enum class Layer { Text, Welcome, Topology, Plot2D, Plot3D };
    Layer m_layer = Layer::Text;
    bool m_spatial = false;
    QString m_label;

    QStackedLayout* m_stack = nullptr;
    QWidget* m_textPage = nullptr;
    vd::ui::BodyTopologyWidget* m_topology = nullptr;
    vd::ui::Plot2DWidget* m_plot2D = nullptr;
    vd::ui::Plot3DWidget* m_plot3D = nullptr;

    vd::ui::Plot2DSpec m_last2D;
    vd::ui::Plot3DSpec m_last3D;
    bool m_has2D = false;
    bool m_has3D = false;
};
