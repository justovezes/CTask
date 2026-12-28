#include "indicator.h"
#include "studio.h"
#include <QApplication>
#include <QIcon>
#include <QTimer>
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  app.setApplicationName("Ctask Studio");
  if (QIcon::themeName().isEmpty())
    QIcon::setThemeName("breeze");
  app.setWindowIcon(QIcon::fromTheme("system-run"));
  if (app.arguments().contains("--recording-indicator"))
    return runIndicator(app);
  Studio win;
  win.show();
  if (app.arguments().contains("--check-ui")) {
    QTimer::singleShot(120, &win, [&] {
      auto dest = qEnvironmentVariable("CTASK_UI_PREVIEW");
      if (!dest.isEmpty())
        win.grab().save(dest);
      app.exit(win.checkUi() ? 0 : 1);
    });
  }
  return app.exec();
}
