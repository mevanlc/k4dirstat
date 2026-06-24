#pragma once
/*
 *   kcolorbutton.h - pure-Qt replacement for KColorButton.
 *
 *   A push button that displays a color swatch and opens a QColorDialog when
 *   clicked. Keeps the KColorButton name and the color()/setColor()/changed()
 *   API so the preferences dialog needs no changes beyond the include.
 */

#include <QColor>
#include <QPushButton>

class KColorButton : public QPushButton {
  Q_OBJECT
  Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)

public:
  explicit KColorButton(QWidget *parent = nullptr);

  QColor color() const { return _color; }
  void setColor(const QColor &color);

signals:
  void changed(const QColor &newColor);

protected:
  void paintEvent(QPaintEvent *event) override;

private slots:
  void chooseColor();

private:
  QColor _color;
};
