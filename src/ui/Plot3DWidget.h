#pragma once

#include <Eigen/Core>
#include <QColor>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWidget>

namespace vd::ui {

struct Series3D {
    QString name;
    QVector<Eigen::Vector3d> points;
    QColor color;
    bool drawLines = true;
    bool drawMarkers = true;
    bool filledDots = false;
    double lineWidth = 1.1;
    double markerSize = 2.6;
    bool visible = true;
};

struct Plot3DSpec {
    QString title;
    QString xLabel = QStringLiteral("X");
    QString yLabel = QStringLiteral("Y");
    QString zLabel = QStringLiteral("Z");
    QVector<Series3D> series;
    double refSphereRadius = 0.0; // Optional dashed wireframe sphere (ACC=9.8, MAG=R, GYR=speed)
    bool compact = false;
    bool showLegend = true;
};

class Plot3DWidget : public QWidget {
    Q_OBJECT

  public:
    explicit Plot3DWidget(QWidget* parent = nullptr);

    void setSpec(Plot3DSpec spec);
    void setEmptyMessage(const QString& text);
    void setCompact(bool compact);
    void setRotateEnabled(bool enabled) { m_rotateEnabled = enabled; }
    void resetView();

    const Plot3DSpec& spec() const { return m_spec; }
    bool hasData() const;

  signals:
    void subplotClicked();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

  private:
    void computeBounds();
    bool toggleLegendAt(const QPoint& pos);

    Plot3DSpec m_spec;
    QString m_emptyText;
    Eigen::Vector3d m_center{0, 0, 0};
    double m_halfExtent = 1.0;

    // MATLAB view([1,1,1]) default: azimuth 45 deg, elevation asin(1/sqrt(3)) deg.
    double m_azimuth = 0.7853981633974483;
    double m_elevation = 0.6154797086703874;
    double m_zoom = 1.0;
    QPointF m_pan{0, 0};
    bool m_rotateEnabled = true;

    bool m_dragging = false;
    bool m_panning = false;
    bool m_moved = false;
    QPoint m_pressPos;
    QPoint m_lastPos;

    struct LegendHit {
        QRectF rect;
        int seriesIndex = -1;
    };
    QVector<LegendHit> m_legendHits;
};

} // namespace vd::ui
