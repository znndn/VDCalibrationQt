#pragma once

#include "ui/Plot2DWidget.h"
#include "ui/Plot3DWidget.h"
#include <QVector>
#include <QWidget>

class QLabel;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QGridLayout;

namespace vd::ui {

struct FigureItem {
    enum class Kind { Plot2D, Plot3D };
    Kind kind = Kind::Plot2D;
    QString label; // Used for zoom breadcrumb / navigation.
    Plot2DSpec spec2D;
    Plot3DSpec spec3D;
};

struct FigurePageSpec {
    QString tabTitle;
    QString windowTitle;
    QString subtitle; // Optional note (e.g. MAG stride warning / threshold note).
    int forcedRows = 0;
    int forcedCols = 0;
    QVector<FigureItem> items;
};

class FigureGridWidget : public QWidget {
    Q_OBJECT

  public:
    explicit FigureGridWidget(QWidget* parent = nullptr, bool allowPopout = true);

    void setPage(FigurePageSpec spec);
    void clearPage(const QString& message = QString());
    void setRotateEnabled(bool enabled);
    bool hasData() const { return !m_spec.items.isEmpty(); }
    const FigurePageSpec& pageSpec() const { return m_spec; }

  private:
    void showEvent(QShowEvent* event) override;
    void populatePage();
    void rebuildGrid();
    void showSingle(int index);
    void showGrid();
    void popOut();

    FigurePageSpec m_spec;
    bool m_pending = false;
    bool m_allowPopout = true;
    bool m_rotateEnabled = true;
    int m_currentIndex = -1;

    QLabel* m_titleLabel = nullptr;
    QPushButton* m_backBtn = nullptr;
    QPushButton* m_prevBtn = nullptr;
    QPushButton* m_nextBtn = nullptr;
    QPushButton* m_popoutBtn = nullptr;
    QStackedWidget* m_stack = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_gridContainer = nullptr;
    QGridLayout* m_gridLayout = nullptr;
    QWidget* m_singleHost = nullptr;
    Plot2DWidget* m_single2D = nullptr;
    Plot3DWidget* m_single3D = nullptr;
    QVector<Plot3DWidget*> m_grid3Ds;
};

} // namespace vd::ui
