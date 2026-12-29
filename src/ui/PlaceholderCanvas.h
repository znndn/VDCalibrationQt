#pragma once

#include <QFrame>
#include <QString>

class QLabel;

class PlaceholderCanvas : public QFrame {
    Q_OBJECT

public:
    explicit PlaceholderCanvas(QWidget* parent = nullptr);
    explicit PlaceholderCanvas(const QString& text, QWidget* parent = nullptr);

    void setPlaceholderText(const QString& text);
    QString placeholderText() const;

private:
    QLabel* m_label = nullptr;
};
