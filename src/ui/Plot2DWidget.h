#pragma once

#include <QColor>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWidget>

namespace vd::ui {

struct Series2D {
    QString name;
    QVector<double> x; // Optional; empty means 1..y.size() (MATLAB 1-based).
    QVector<double> y;
    QColor color;
    double lineWidth = 1.4;
    Qt::PenStyle penStyle = Qt::SolidLine;
    bool markers = false; // MATLAB '-*' marker style when sparse enough.
    bool visible = true;
};

struct RefBand2D {
    double yMin = 0.0;
    double yMax = 0.0;
    QColor color;
    QString label;
};

struct RefLine2D {
    double y = 0.0;
    QString label;
    QColor color;
    Qt::PenStyle penStyle = Qt::DashLine;
};

struct VLine2D {
    double x = 0.0;
    QString label;
    QColor color;
    Qt::PenStyle penStyle = Qt::DashLine;
};

struct Plot2DSpec {
    QString title; // Multi-line supported (e.g. MAG MO bias vector in title).
    QString xLabel;
    QString yLabel;
    QVector<Series2D> series;
    QVector<RefBand2D> bands;
    QVector<RefLine2D> hLines;
    QVector<VLine2D> vLines;
    bool forceYMinZero = false;
    double fixedYMaxHint = 0.0; // Ensures MATLAB threshold bands stay visible.
    bool compact = false;
    bool showLegend = true;
    bool hasCustomX = false;
};

struct FaceGridSpec {
    QString title;
    int goal = 24;
    int active = 0; // 1-based label currently being collected
    int faces = 0;
    QVector<int> counts; // >= 50 means completed
    bool compact = false;
};

class Plot2DWidget : public QWidget {
    Q_OBJECT

  public:
    explicit Plot2DWidget(QWidget* parent = nullptr);

    void setSpec(Plot2DSpec spec);
    void setFaceGrid(FaceGridSpec spec);
    void setEmptyMessage(const QString& text);
    void setCompact(bool compact);
    void resetView();

    const Plot2DSpec& spec() const { return m_spec; }
    const FaceGridSpec& faceSpec() const { return m_face; }
    bool isFaceGrid() const { return m_mode == Mode::FaceGrid; }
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
    void leaveEvent(QEvent* event) override;

  private:
    enum class Mode { Empty, Series, FaceGrid };

    void computeAutoBounds();
    void paintSeries(QPainter& p);
    void paintFaceGrid(QPainter& p);
    QRectF plotArea(const QPainter& p) const;
    double xAt(const Series2D& s, qsizetype idx) const;
    bool toggleLegendAt(const QPoint& pos);

    Mode m_mode = Mode::Empty;
    QString m_emptyText;
    Plot2DSpec m_spec;
    FaceGridSpec m_face;

    double m_autoXMin = 0, m_autoXMax = 1;
    double m_autoYMin = -1, m_autoYMax = 1;
    double m_xMin = 0, m_xMax = 1;
    double m_yMin = -1, m_yMax = 1;
    bool m_zoomed = false;

    bool m_dragging = false;
    bool m_moved = false;
    QPoint m_pressPos;
    QPoint m_lastPos;
    double m_dragXMin = 0, m_dragXMax = 1, m_dragYMin = -1, m_dragYMax = 1;
    QPoint m_hoverPos{-1, -1};
    bool m_hovering = false;

    struct LegendHit {
        QRectF rect;
        int seriesIndex = -1;
    };
    QVector<LegendHit> m_legendHits;
    QRectF m_lastPlotArea;
};

} // namespace vd::ui
