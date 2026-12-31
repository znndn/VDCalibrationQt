#pragma once

#include "core/UiTypes.h"
#include <QMap>
#include <QPolygonF>
#include <QWidget>

namespace vd::ui {

// Anatomical mannequin & hand topology faithful to MATLAB plot_mini.m / plot_mHandPro.m.
class BodyTopologyWidget : public QWidget {
    Q_OBJECT

  public:
    explicit BodyTopologyWidget(QWidget* parent = nullptr);

    void setTopology(vd::SuitType model, quint32 onlineMask, const QList<int>& selectedIds,
                     const QMap<int, int>& grades = {});

  signals:
    void nodeClicked(int nodeId);

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

  private:
    struct Part {
        int nodeId = -1; // Logical body/hand ID used by chooseNodeListWidget
        int dotId = -1;  // Hardware ID for h_body_dot online state
        bool circle = false;
        QPolygonF poly;  // In MATLAB world coordinates (Y-up)
        QPointF center;  // Sensor dot center
        double dotRadius = 0.1;
        QString label;
        QPointF labelPos;
        bool hasLabel = false;
        bool smallDot = false;
    };

    void rebuildParts();
    QRectF worldBounds() const;
    QPointF toScreen(const QPointF& world, const QRectF& plotRect, const QRectF& wb) const;
    int hitTest(const QPoint& pos) const;
    int partGrade(const Part& part) const;
    bool partOnline(const Part& part) const;
    QColor partColor(const Part& part) const;
    QString gradeText(int id) const;

    vd::SuitType m_model = vd::SuitType::VDSuitFull;
    quint32 m_online = 0;
    QList<int> m_selected;
    QMap<int, int> m_grades; // 0=normal, 1=degraded, 2=abnormal, 3=missing, 4=unknown
    QVector<Part> m_parts;
    int m_hoverIdx = -1;
};

} // namespace vd::ui
