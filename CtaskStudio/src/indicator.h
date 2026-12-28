#pragma once
#include <QtWidgets>
#include <unistd.h>

// Only this small, independent window uses XWayland. Closing the studio's
// pipe also closes the indicator if the editor exits unexpectedly.
inline int runIndicator(QApplication &app) {
  app.setQuitOnLastWindowClosed(false);
  QLabel badge(nullptr, Qt::Tool | Qt::FramelessWindowHint |
                            Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus |
                            Qt::WindowTransparentForInput | Qt::X11BypassWindowManagerHint);
  badge.setAttribute(Qt::WA_ShowWithoutActivating);
  badge.setTextFormat(Qt::PlainText);
  badge.setStyleSheet("color:white;background:#ad2334;padding:3px 7px;font:bold 12px sans-serif");
  QByteArray pending;
  QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
  QTimer timer;
  auto update = [&] {
    if (badge.text().isEmpty())
      return;
    const QPoint corner = app.primaryScreen()->availableGeometry().topLeft() + QPoint(6,6);
    const int margin = badge.isVisible() ? 32 : 48;
    const QRect area(corner, badge.size());
    if (area.adjusted(-margin,-margin,margin,margin).contains(QCursor::pos())) {
      badge.hide();
      return;
    }
    badge.move(corner);
    if (!badge.isVisible())
      badge.show();
  };
  QObject::connect(&input, &QSocketNotifier::activated, &app, [&] {
    char buffer[512];
    const auto count = ::read(STDIN_FILENO, buffer, sizeof buffer);
    if (count <= 0) {
      app.quit();
      return;
    }
    pending.append(buffer, count);
    while (pending.contains('\n')) {
      int end = pending.indexOf('\n');
      badge.setText(QString::fromUtf8(pending.left(end)));
      pending.remove(0,end+1);
      badge.adjustSize();
      update();
    }
  });
  QObject::connect(&timer, &QTimer::timeout, &app, update);
  timer.start(33);
  return app.exec();
}
