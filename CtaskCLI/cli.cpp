#include "recorder.h"
#include <QCoreApplication>

#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <csignal>

static volatile std::sig_atomic_t interrupted;
static void interrupt(int) { interrupted = 1; }
static int error(QString message, int code = 2) {
  fprintf(stderr, "%s\n", qPrintable(message));
  return code;
}
static int save(const Sequence &sequence, QString path) {
  auto why = sequence.save(path);
  return why.isEmpty() ? 0 : error(why, 1);
}
static void outputEvent(QJsonObject event) {
  auto data = QJsonDocument(event).toJson(QJsonDocument::Compact);
  puts(data.constData());
  fflush(stdout);
}
static int record(QStringList args, QCoreApplication &app) {
  QString mode = args.value(2, "simple"), key = args.value(3, "F8").toUpper();
  bool ok;
  int interval = args.value(4, "0").toInt(&ok);
  if (args.size() < 2 || args.size() > 6 ||
      !QStringList{"simple", "precision", "path"}.contains(mode) ||
      !QRegularExpression("^F([1-9]|1[0-2])$").match(key).hasMatch() || !ok ||
      interval < 0 || interval > 10000 ||
      args.value(5, "--no-pauses") != "--no-pauses")
    return error(
        "record FILE [simple|precision|path [F8 [INTERVAL_MS [--no-pauses]]]]");
  Recorder source(mode == "path" ? 1 : -1, keys().value(key), args.size() < 6,
                  mode != "simple", nullptr);
  source.recording.pathOnly = mode == "path";
  source.recording.interval = interval;
  QObject::connect(&source, &Recorder::unavailable, &app,
                   [&](QString why) { app.exit(error(why, 1)); });
  QObject::connect(&source, &Recorder::ready, &app, [&] {
    fprintf(stderr, "Recording %s. Stop with %s or Ctrl+C in this terminal.\n",
            mode == "path" ? "motion" : "global input",
            source.keyboardAvailable() ? qPrintable(key) : "the terminal");
  });
  QObject::connect(&source, &Recorder::ended, &app, [&](QString why) {
    Sequence seq;
    seq.steps = source.recording.finish();
    if (!why.isEmpty())
      return app.exit(error(why, 1));
    if (seq.steps.isEmpty())
      return app.exit(error("No steps recorded", 1));
    if (source.recording.missing)
      fprintf(stderr, "Hidden keys: edit in Studio before playback.\n");
    app.exit(save(seq, args[1]));
  });
  QTimer timer;
  QObject::connect(&timer, &QTimer::timeout, &app, [&] {
    if (interrupted)
      source.stop();
  });
  timer.start(40);
  fprintf(stderr,
          "Recording may include keys from all windows. Avoid passwords.\n");
  QTimer::singleShot(0, &source, &Recorder::start);
  return app.exec();
}
int main(int argc, char **argv) {
  QStringList args;
  for (int i = 1; i < argc; i++)
    args << QString::fromLocal8Bit(argv[i]);
  // Keep Qt from consuming application arguments such as literal text.
  int count = 1;
  char *qtArgs[] = {argv[0], nullptr};
  if (args.value(0) == "record") {
    if (qEnvironmentVariableIsEmpty("DISPLAY") &&
        qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") &&
        qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
      return error("Recording requires a graphical session.", 1);
    QGuiApplication app(count, qtArgs);
    std::signal(SIGINT, interrupt);
    return record(args, app);
  }
  QCoreApplication app(count, qtArgs);
  if (args.isEmpty() || args.first() == "help" || args.first() == "--help") {
    puts(
        R"(ctask [--dry-run | --png FILE | --save FILE] [--repeats N] [--countdown SEC] COMMAND [--then COMMAND ...]
ctask run FILE | keys | capture FILE | record FILE [simple|precision|path [F8 [INTERVAL_MS [--no-pauses]]]]
movemouse Y X MS | moveby DY DX MS | dragmouse Y X Y X MS BUTTON | mousepath absolute|relative MS TIME Y X ...
click BUTTON | hold BUTTON MS | mousedown BUTTON | mouseup BUTTON | scroll DIRECTION
key NAME [--hold MS] [--with MOD]... | keydown NAME | keyup NAME | type TEXT [--delay MS] | paste TEXT | delay MS
pixel Y X [--compare RGB PCT VAR] | waitcolor Y X RGB PCT SEC | ifcolor Y X RGB PCT [--not]
ocr Y X H W LANG | waittext Y X H W LANG TEXT SEC | iftext Y X H W LANG TEXT [--not]
set VAR VALUE | add VAR VALUE | ifnumber VAR OP VALUE | repeat N | break | finish | folder NAME | else | end
See the CLI reference in README.md for values and examples.)");
    return 0;
  }
  if (args == QStringList{"keys"}) {
    puts(qPrintable(keys().keys().join("\n")));
    return 0;
  }
  if (args.size() == 2 && args[0] == "capture") {
    Frame frame;
    auto status = frame.grab({});
    if (status)
      return error(errorMessage(status), 1);
    return frame.image().save(args[1], "PNG") ? 0 : error("Cannot save PNG", 1);
  }
  Runner runner;
  runner.countdown = 0;
  QString output;
  int repeats = 0;
  while (!args.isEmpty() && args.first().startsWith("--")) {
    auto flag = args.takeFirst();
    if (flag == "--dry-run") {
      runner.simulation = true;
      continue;
    }
    if (args.isEmpty() || args.first().isEmpty())
      return error("Missing option value");
    auto value = args.takeFirst();
    if (flag == "--png") {
      runner.png = value;
      runner.simulation = true;
    } else if (flag == "--save")
      output = value;
    else if (flag == "--repeats" || flag == "--countdown") {
      bool ok;
      int n = value.toInt(&ok);
      if (!ok || n < 1 || n > (flag == "--repeats" ? 1000 : 60))
        return error("Invalid count");
      if (flag == "--repeats")
        repeats = n;
      else
        runner.countdown = n;
    } else
      return error("Unknown option: " + flag);
  }
  if (!output.isEmpty() && runner.simulation)
    return error("Choose save or simulation");
  auto &seq = runner.sequence;
  if (args.value(0) == "run") {
    if (args.size() != 2)
      return error("Expected run FILE");
    if (auto why = seq.load(args[1]); !why.isEmpty())
      return error(why, 1);
    int row;
    auto why = seq.problem(row);
    if (!why.isEmpty())
      return error(why);
  } else {
    auto why = seq.parseCommands(args);
    if (!why.isEmpty())
      return error(why);
  }
  if (repeats)
    seq.repeats = repeats;
  if (!output.isEmpty())
    return save(seq, output);
  if (runner.simulation && runner.png.isEmpty())
    for (auto &s : seq.steps)
      if (s.needsImage())
        return error("Image steps require --png FILE in simulation");
  QObject::connect(&runner, &Runner::message,
                   [](QString msg) { outputEvent({{"message", msg}}); });
  QObject::connect(&runner, &Runner::pixelRead, [](int x, int y, QColor color) {
    outputEvent(
        {{"event", "pixel"}, {"x", x}, {"y", y}, {"rgb", color.name()}});
  });
  QObject::connect(&runner, &Runner::textRead, [](QString text) {
    outputEvent({{"event", "ocr"}, {"text", text}});
  });
  QObject::connect(
      &runner, &Runner::variableSet, [](QString name, qint64 value) {
        outputEvent({{"event", "variable"}, {"name", name}, {"value", value}});
      });
  std::signal(SIGINT, interrupt);
  std::signal(SIGTERM, interrupt);
  runner.start();
  while (!runner.wait(25))
    if (interrupted)
      runner.requestInterruption();
  if (interrupted)
    return 130;
  return runner.failure.isEmpty() ? 0 : error(runner.failure, 1);
}
