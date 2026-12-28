#include "visual.h"
#include "engine.h"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <cmath>

ImagePicker::ImagePicker(QImage src, bool area, bool line)
    : image(std::move(src)), region(area), path(line) {
  setMinimumSize(320, 220);
  setMouseTracking(true);
  setCursor(Qt::CrossCursor);
}
double ImagePicker::zoom() const {
  return scale ? scale
               : qMin(32.0, qMin(double(width()) / image.width(),
                                 double(height()) / image.height()));
}
QRectF ImagePicker::target() const {
  QSizeF size = QSizeF(image.size()) * zoom();
  auto axis = [](double pos, double available) {
    return available >= 0 ? available / 2 : qBound(available, pos, 0.0);
  };
  return {QPointF(axis(offset.x(), width() - size.width()),
                  axis(offset.y(), height() - size.height())),
          size};
}
QPoint ImagePicker::pixel(QPoint pt) const {
  // Map the center of the screen pixel through the same transform used by
  // paintEvent.
  auto p = (pt + QPointF(0.5, 0.5) - target().topLeft()) / zoom();
  return {qBound(0, qFloor(p.x()), image.width() - 1),
          qBound(0, qFloor(p.y()), image.height() - 1)};
}
QPointF ImagePicker::centerOf(QPoint p) const {
  return target().topLeft() + (p + QPointF(0.5, 0.5)) * zoom();
}
void ImagePicker::zoomAt(double factor, QPointF focus) {
  auto local = (focus - target().topLeft()) / zoom();
  double fit =
      qMin(double(width()) / image.width(), double(height()) / image.height());
  scale = factor > 0 ? qBound(qMin(1.0, fit), factor, 32.0) : 0;
  offset = focus - local * zoom();
  offset = target().topLeft();
  emit zoomChanged(zoom());
  if (end.x() >= 0)
    track(end);
  update();
}
void ImagePicker::setZoom(double factor) {
  zoomAt(factor, QRectF(rect()).center());
}
void ImagePicker::setPanMode(bool enabled) {
  panMode = enabled;
  setCursor(enabled ? Qt::OpenHandCursor : Qt::CrossCursor);
}
void ImagePicker::resizeEvent(QResizeEvent *event) {
  if (scale && event->oldSize().isValid()) {
    auto change = event->size() - event->oldSize();
    offset += QPointF(change.width() / 2.0, change.height() / 2.0);
  }
  offset = target().topLeft();
  emit zoomChanged(zoom());
}
void ImagePicker::wheelEvent(QWheelEvent *e) {
  double steps = e->angleDelta().y() / 120.0;
  if (!steps)
    steps = e->pixelDelta().y() / 80.0;
  if (steps)
    zoomAt(zoom() * std::pow(1.4, steps),
           e->position().toPoint() + QPointF(0.5, 0.5));
  e->accept();
}
void ImagePicker::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.fillRect(rect(), palette().dark());
  p.drawImage(target(), image);
  const bool hover = end.x() >= 0;
  if (region && start.x() >= 0 && hover) {
    auto fill = palette().highlight().color();
    fill.setAlpha(55);
    p.setBrush(fill);
    p.setPen(QPen(palette().highlight().color(), 2));
    p.drawRect(QRectF(centerOf(start), centerOf(pixel(end)))
                   .normalized()
                   .adjusted(-zoom() / 2, -zoom() / 2, zoom() / 2, zoom() / 2));
  }
  if (path && (anchor.x() >= 0 || start.x() >= 0)) {
    auto a = centerOf(anchor.x() >= 0 ? anchor : start);
    if (hover) {
      p.setPen(QPen(Qt::black, 4));
      p.drawLine(a, centerOf(pixel(end)));
      p.setPen(QPen(Qt::white, 2));
      p.drawLine(a, centerOf(pixel(end)));
    }
    p.setBrush(palette().highlight());
    p.setPen(QPen(Qt::white, 1));
    p.drawEllipse(a, 5, 5);
    QRectF badge(
        a + QPointF(a.x() < width() - 36 ? 8 : -31, a.y() < 32 ? 8 : -30),
        QSizeF(22, 22));
    p.fillRect(badge, palette().highlight());
    p.setPen(palette().highlightedText().color());
    p.drawText(badge, Qt::AlignCenter, "A");
  }
  if (!hover || panMode || panning != Qt::NoButton)
    return;
  auto c = centerOf(pixel(end));
  p.setBrush(Qt::NoBrush);
  if (zoom() >= 6) {
    auto size = QSizeF(zoom(), zoom());
    QRectF outline(c - QPointF(zoom() / 2, zoom() / 2), size);
    p.setPen(QPen(Qt::black, 3));
    p.drawRect(outline);
    p.setPen(QPen(Qt::white, 1));
    p.drawRect(outline);
  }
  double gap = qMax(3.0, zoom() / 2 + 2);
  for (auto pen : {QPen(Qt::black, 3), QPen(Qt::white, 1)}) {
    p.setPen(pen);
    for (auto direction :
         {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)})
      p.drawLine(c + direction * gap, c + direction * (gap + 9));
  }
}
void ImagePicker::track(QPoint pos) {
  if (start.x() < 0 && !target().contains(pos + QPointF(0.5, 0.5)))
    end = {-1, -1};
  else {
    end = pos;
    auto point = pixel(pos);
    emit hovered(point, Frame::colorAt(image, point));
  }
  update();
}
void ImagePicker::leaveEvent(QEvent *) {
  if (start.x() < 0) {
    end = {-1, -1};
    update();
  }
}
void ImagePicker::mouseMoveEvent(QMouseEvent *e) {
  if (panning != Qt::NoButton) {
    offset = target().topLeft() + (e->pos() - panStart);
    panStart = e->pos();
  }
  track(e->pos());
}
void ImagePicker::mousePressEvent(QMouseEvent *e) {
  if (panning != Qt::NoButton)
    return;
  if (start.x() < 0 && (e->button() == Qt::MiddleButton ||
                        (panMode && e->button() == Qt::LeftButton))) {
    panning = e->button();
    panStart = e->pos();
    setCursor(Qt::ClosedHandCursor);
    return;
  }
  if (path && e->button() == Qt::RightButton) {
    anchor = start = QPoint(-1, -1);
    emit anchorChanged(anchor);
    update();
    return;
  }
  if (e->button() == Qt::LeftButton &&
      target().contains(e->pos() + QPointF(0.5, 0.5))) {
    pressPos = e->pos();
    start = pixel(pressPos);
    track(pressPos);
  }
}
void ImagePicker::mouseReleaseEvent(QMouseEvent *e) {
  if (panning != Qt::NoButton) {
    if (e->button() == panning) {
      panning = Qt::NoButton;
      setPanMode(panMode);
      track(e->pos());
    }
    return;
  }
  if (start.x() < 0 || e->button() != Qt::LeftButton)
    return;
  auto a = start, b = pixel(e->pos());
  start = {-1, -1};
  if (path) {
    bool dragged = (e->pos() - pressPos).manhattanLength() >=
                   QApplication::startDragDistance();
    if (anchor.x() < 0 && (!dragged || a == b)) {
      anchor = a;
      emit anchorChanged(anchor);
    } else {
      if (anchor.x() >= 0)
        a = anchor;
      if (a != b)
        emit pathPicked(a, b);
      else
        emit anchorChanged(anchor);
    }
    update();
    return;
  }
  QRect area(QPoint(qMin(a.x(), b.x()), qMin(a.y(), b.y())),
             QPoint(qMax(a.x(), b.x()), qMax(a.y(), b.y())));
  emit picked(region ? area : QRect(b, QSize(1, 1)), Frame::colorAt(image, b));
}
