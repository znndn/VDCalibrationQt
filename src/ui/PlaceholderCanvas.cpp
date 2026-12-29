#include "ui/PlaceholderCanvas.h"

#include <QFont>
#include <QLabel>
#include <QPalette>
#include <QVBoxLayout>

PlaceholderCanvas::PlaceholderCanvas(QWidget* parent)
    : PlaceholderCanvas(QString(), parent) {}

PlaceholderCanvas::PlaceholderCanvas(const QString& text, QWidget* parent)
    : QFrame(parent), m_label(new QLabel(text, this)) {
    setFrameShape(QFrame::StyledPanel);
    setFrameShadow(QFrame::Sunken);
    setAutoFillBackground(true);

    QPalette pal = palette();
    pal.setColor(QPalette::Window, pal.color(QPalette::Base));
    setPalette(pal);

    m_label->setAlignment(Qt::AlignCenter);
    m_label->setWordWrap(true);
    QPalette labelPal = m_label->palette();
    labelPal.setColor(QPalette::WindowText, labelPal.color(QPalette::PlaceholderText));
    m_label->setPalette(labelPal);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(m_label, 1);
}

void PlaceholderCanvas::setPlaceholderText(const QString& text) {
    m_label->setText(text);
}

QString PlaceholderCanvas::placeholderText() const {
    return m_label->text();
}
