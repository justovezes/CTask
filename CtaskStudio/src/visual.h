#pragma once
#include <QImage>
#include <QWidget>

class ImagePicker : public QWidget {
  Q_OBJECT
public:
  ImagePicker(QImage source, bool region, bool path = false);
  double zoom() const;
  void setZoom(double scale);
  void setPanMode(bool enabled);

signals:
  void zoomChanged(double scale);
  void hovered(QPoint point, QColor color);
  void anchorChanged(QPoint point);
  void pathPicked(QPoint a, QPoint b);
  void picked(QRect box, QColor color);

protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void leaveEvent(QEvent *) override;

private:
  QRectF target() const;
  QPoint pixel(QPoint pt) const;
  QPointF centerOf(QPoint pixel) const;
  void zoomAt(double scale, QPointF focus);
  void track(QPoint pos);
  QImage image;
  bool region, path;
  double scale = 0; // zero fits the entire image
  QPointF offset;
  bool panMode = false;
  Qt::MouseButton panning = Qt::NoButton;
  QPoint panStart;
  QPoint anchor{-1, -1}, start{-1, -1}; // source pixels
  QPoint pressPos, end{-1, -1};         // widget coordinates
};
