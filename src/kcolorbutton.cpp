/*
 *   kcolorbutton.cpp - pure-Qt replacement for KColorButton.
 */

#include "kcolorbutton.h"
#include <QColorDialog>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionButton>

KColorButton::KColorButton(QWidget *parent)
    : QPushButton(parent), _color(Qt::black) {
  connect(this, &QPushButton::clicked, this, &KColorButton::chooseColor);
}

void KColorButton::setColor(const QColor &color) {
  if (_color != color) {
    _color = color;
    update();
    emit changed(_color);
  }
}

void KColorButton::chooseColor() {
  QColor chosen = QColorDialog::getColor(_color, this, QString(),
                                         QColorDialog::ShowAlphaChannel);
  if (chosen.isValid())
    setColor(chosen);
}

void KColorButton::paintEvent(QPaintEvent *event) {
  // Draw a standard button, then a color swatch inside its content rect.
  QPushButton::paintEvent(event);

  QStyleOptionButton opt;
  initStyleOption(&opt);
  QRect r = style()->subElementRect(QStyle::SE_PushButtonContents, &opt, this);
  r.adjust(2, 2, -2, -2);

  QPainter painter(this);
  if (isEnabled())
    painter.setBrush(_color);
  else
    painter.setBrush(_color.lighter());
  painter.setPen(QPen(palette().color(QPalette::Mid), 1));
  painter.drawRect(r.adjusted(0, 0, -1, -1));
}
