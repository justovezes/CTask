#include "recorder.h"
#include <QDebug>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#define VERIFY(test)                                                           \
  do {                                                                         \
    if (!(test)) {                                                             \
      qCritical() << "Recording test failed at" << __LINE__ << #test;          \
      return 1;                                                                \
    }                                                                          \
  } while (false)

int main(int argc, char **argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QGuiApplication app(argc, argv);
  for(int i=1; i<=12; ++i) {
    auto name=QString("F%1").arg(i);
    Recording shot(20,keys().value(name),true,true);
    VERIFY(!shot.feed("event1 KEYBOARD_KEY KEY_"+name+" pressed",[]{return QPoint();}));
    VERIFY(shot.finish().isEmpty());
  }
  Recording take(500, KEY_F8, true, false);
  QPoint p{15, 20};
  auto pointer = [&] { return p; };
  auto feed = [&](QString s) { return take.feed("-event4  " + s, pointer); };
  VERIFY(feed("KEYBOARD_KEY +0.050s KEY_LEFTCTRL (29) pressed"));
  VERIFY(feed("KEYBOARD_KEY +0.051s KEY_LEFTCTRL (29) pressed"));
  VERIFY(feed("POINTER_BUTTON +0.100s BTN_LEFT (272) pressed, seat count: 1"));
  p = {20, 40};
  VERIFY(feed("POINTER_MOTION +0.113s 5.00/20.00"));
  VERIFY(feed("POINTER_BUTTON +0.130s BTN_LEFT (272) released, seat count: 0"));
  VERIFY(feed("KEYBOARD_KEY +0.150s KEY_LEFTCTRL (29) released"));
  VERIFY(feed("POINTER_SCROLL_WHEEL +0.170s vert -15.00/-120.0* horiz 0.00/0.0 "
              "(wheel)"));
  VERIFY(!feed("KEYBOARD_KEY +0.190s KEY_F8 (66) pressed"));
  auto steps = take.finish();
  VERIFY(steps.size() == 9 && steps[0].kind == KeyDown &&
         steps[0].key == "Ctrl");
  VERIFY(steps[1].kind == MoveMouse && steps[1].ms == 50 &&
         steps[1].to == QPoint(15, 20));
  VERIFY(steps[2].buttonMode == PressButton && steps[3].ms == 30 &&
         steps[3].to == p);
  VERIFY(steps[4].buttonMode == ReleaseButton && steps[5].ms == 20 &&
         steps[6].kind == KeyUp);
  VERIFY(steps[8].kind == Scroll && steps[8].direction == 0);
  Recording travel(20, KEY_F8, true, false);
  VERIFY(travel.feed("POINTER_BUTTON +1.200s BTN_LEFT (272) pressed", pointer));
  VERIFY(travel.feed("POINTER_BUTTON +1.280s BTN_LEFT (272) released", pointer));
  auto moved = travel.finish();
  VERIFY(moved.size() == 3 && moved[0].kind == Delay && moved[0].ms == 450 &&
         moved[1].kind == MoveMouse && moved[1].ms == 750 &&
         moved[2].buttonMode == ClickButton);
  Sequence copy;
  auto encoded = Sequence{steps}.encode();
  VERIFY(copy.decode(encoded) && copy.encode() == encoded);
  VERIFY(!copy.decode(
      QByteArray(encoded).replace("\"direction\": 0", "\"direction\": -1")));
  VERIFY(!copy.decode(
      QByteArray(encoded).replace("\"version\": 4", "\"version\": 3")));

  Recording unlimited(-1, KEY_F8, false, false);
  for (int i = 0; i < 1200; ++i) {
    VERIFY(unlimited.feed("KEYBOARD_KEY +0.1s KEY_SPACE (57) pressed", pointer));
    VERIFY(unlimited.feed("KEYBOARD_KEY +0.2s KEY_SPACE (57) released", pointer));
  }
  auto large = Sequence{unlimited.finish()}.encode();
  VERIFY(!unlimited.full && copy.decode(large) && copy.steps.size() == 1200);
  VERIFY(copy.decode(large.replace("Space", "Espaço")) &&
         copy.steps.last().key == "Space");

  Recording limited(5, KEY_F9, false, false);
  VERIFY(limited.feed("KEYBOARD_KEY +1.1s KEY_F1 (59) pressed", pointer));
  VERIFY(limited.feed("POINTER_BUTTON +1.2s BTN_RIGHT (273) pressed", pointer));
  VERIFY(!limited.feed("KEYBOARD_KEY +1.3s KEY_F2 (60) pressed", pointer));
  auto closed = limited.finish();
  VERIFY(limited.full && closed.size() == 5 && closed.last().kind == KeyUp);

  Recording drag(10, KEY_F10, false, true);
  VERIFY(drag.feed("POINTER_BUTTON +1.0s BTN_RIGHT (273) pressed", pointer));
  VERIFY(!drag.feed("KEYBOARD_KEY +1.1s KEY_F10 (68) pressed", pointer));
  auto cancelled = drag.finish();
  VERIFY(cancelled.size() == 3 && cancelled[2].buttonMode == ReleaseButton);
  Recording rel(8, KEY_F10, false, false);
  auto unknown = [] { return QPoint(-1, -1); };
  VERIFY(rel.feed("POINTER_MOTION +0.01s -3.00/ 2.00 (-3.00/+2.00)", unknown));
  VERIFY(rel.count() == 0);
  VERIFY(rel.feed("POINTER_BUTTON +0.014s BTN_LEFT (272) pressed", unknown));
  VERIFY(rel.feed("POINTER_BUTTON +0.015s BTN_LEFT (272) released", unknown));
  VERIFY(rel.feed("KEYBOARD_KEY +0.02s *** (-1) pressed", unknown));
  VERIFY(rel.feed("KEYBOARD_KEY +0.03s *** (-1) released", unknown));
  auto pending = rel.finish();
  VERIFY(pending.size() == 3 && pending[0].kind == RelativeMouse &&
         pending[0].to == QPoint(-3, 2));
  VERIFY(rel.missing == 1 && !pending[2].problem().isEmpty());
  VERIFY(copy.decode(Sequence{pending}.encode()) &&
         copy.steps[2].key.isEmpty());

  for (bool precise : {false, true}) {
    Recording sample(30, KEY_F8, true, precise);
    for (const auto &line : {"POINTER_BUTTON +0.100s BTN_LEFT (272) pressed",
                             "POINTER_BUTTON +0.180s BTN_LEFT (272) released",
                             "KEYBOARD_KEY +0.200s KEY_A (30) pressed",
                             "KEYBOARD_KEY +0.280s KEY_A (30) released",
                             "POINTER_BUTTON +0.300s BTN_RIGHT (273) pressed",
                             "POINTER_BUTTON +0.800s BTN_RIGHT (273) released"})
      VERIFY(sample.feed(line, unknown));
    auto actions = sample.finish();
    if (precise) {
      VERIFY(actions.size() == 11 && actions[0].buttonMode == PressButton &&
             actions[2].buttonMode == ReleaseButton && actions[4].kind == KeyDown &&
             actions[6].kind == KeyUp);
    } else {
      VERIFY(actions.size() == 5 && actions[0].buttonMode == ClickButton &&
             actions[1].ms == 20 && actions[2].kind == Key &&
             actions[2].hold == 80 && actions[2].detail().startsWith("a ") &&
             actions[3].ms == 20 && actions[4].buttonMode == HoldButton &&
             actions[4].ms == 500);
    }
  }
  Recording shortcut(20, KEY_F8, true, false);
  for (const auto &line : {"KEYBOARD_KEY +0.1s KEY_LEFTSHIFT (42) pressed",
                           "KEYBOARD_KEY +0.2s KEY_A (30) pressed",
                           "KEYBOARD_KEY +0.3s KEY_A (30) released",
                           "KEYBOARD_KEY +0.4s KEY_LEFTSHIFT (42) released"})
    VERIFY(shortcut.feed(line, unknown));
  auto combo = shortcut.finish();
  VERIFY(combo.size() == 1 && combo[0].modifiers == 4 &&
         combo[0].detail() == "Shift+A for 100 ms");
  VERIFY(copy.decode(Sequence{combo}.encode()) && copy.steps[0].modifiers == 4);

  auto trace = [&](int interval) {
    Recording recording(1, KEY_F8, true, true);
    recording.interval = interval;
    recording.pathOnly = true;
    for (const auto &line : {"POINTER_MOTION +0.010s 2/0 (+1.0/+0.0)",
                             "POINTER_MOTION +0.010s 2/0 (+1.0/+0.0)",
                             "KEYBOARD_KEY +0.011s KEY_F1 (59) pressed",
                             "POINTER_MOTION +0.012s 0/5 (+0.0/+5.0)",
                             "POINTER_BUTTON +0.013s BTN_LEFT (272) pressed",
                             "POINTER_MOTION +0.020s -2/-5 (-2.0/-5.0)",
                             "POINTER_MOTION +0.021s 2/2 (+2.0/+2.0)",
                             "POINTER_MOTION +0.022s 1/0 (+1.0/+0.0)",
                             "KEYBOARD_KEY +0.023s KEY_F8 (66) pressed"}) {
      if (!recording.feed(line, unknown))
        break;
    }
    return recording.finish();
  };
  auto every = trace(0);
  VERIFY(every.size() == 1 && every[0].kind == MousePath && every[0].ms == 12);
  auto samples = every[0].samples;
  VERIFY(samples.size() == 6 && samples[0].point == QPointF(1, 0) &&
         samples[1].point == QPointF(2, 0) &&
         samples[2].point == QPointF(2, 5) &&
         samples[3].point == QPointF(0, 0) &&
         samples.last().point == QPointF(3, 2));
  auto filtered = trace(10);
  VERIFY(filtered[0].samples.size() == 3 &&
         filtered[0].samples.at(1).at == 10 &&
         filtered[0].samples.last().at == 12 &&
         filtered[0].samples.last().point == QPointF(3, 2));
  auto json = Sequence{every}.encode();
  VERIFY(copy.decode(json) && copy.encode() == json && copy.sampleCount() == 6);
  every[0].samples[2].at = 200;
  VERIFY(!copy.decode(Sequence{every}.encode()));
  Recording split(8, KEY_F8, false, true);
  VERIFY(split.feed("POINTER_MOTION +0.0s 1/2", unknown));
  VERIFY(split.feed("POINTER_BUTTON +0.1s BTN_LEFT (272) pressed", unknown));
  VERIFY(split.feed("POINTER_MOTION +0.2s -1/-2", unknown));
  auto separated = split.finish();
  VERIFY(separated.size() == 4 && separated[0].kind == MousePath &&
         separated[2].kind == MousePath &&
         separated.last().buttonMode == ReleaseButton);
  QTemporaryDir dir;
  VERIFY(dir.isValid());
  auto mock = [&](QString name) {
    QFile f(dir.filePath(name));
    if (!f.open(QIODevice::WriteOnly))
      return false;
    f.write("#!/bin/sh\necho \"$*\" >> \"$TEST_EVENTS\"\n");
    return f.setPermissions(QFile::ReadOwner | QFile::ExeOwner);
  };
  VERIFY(mock("ydotool") && mock("xdotool"));
  QFile events(dir.filePath("events"));
  qputenv("PATH", dir.path().toUtf8());
  qputenv("TEST_EVENTS", events.fileName().toUtf8());
  Runner run;
  run.countdown = 0;
  run.sequence.steps = {steps[0], pending[0], steps.last(), Step{Finish}};
  for (const auto &session : {"wayland", "x11"}) {
    qputenv("XDG_SESSION_TYPE", session);
    run.start();
    VERIFY(run.wait(3000) && run.failure.isEmpty());
    VERIFY(events.open(QIODevice::ReadOnly));
    auto output = events.readAll();
    events.close();
    VERIFY(events.remove());
    if (QString(session) == "wayland")
      VERIFY(
          output ==
          "key 29:1\nmousemove -x -3 -y 2\nmousemove --wheel -y 1\nkey 29:0\n");
    else
      VERIFY(output ==
             "keydown 37\nmousemove_relative -- -3 2\nclick 4\nkeyup 37\n");
  }
  run.sequence.steps = filtered;
  run.start();
  VERIFY(run.wait(3000) && run.failure.isEmpty());
  VERIFY(events.open(QIODevice::ReadOnly));
  VERIFY(events.readAll() == "mousemove_relative -- 1 0\nmousemove_relative -- "
                             "-1 0\nmousemove_relative -- 3 2\n");
  // Without a keyboard a real pointer stream still works. Denied devices
  // should give a specific error and allow a KDE position-only recording.
  auto tool = [&](QString name, QByteArray body) {
    QFile f(dir.filePath(name));
    if (!f.open(QIODevice::WriteOnly))
      return false;
    f.write("#!/bin/sh\n" + body + "\n");
    return f.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                            QFile::ExeOwner);
  };
  VERIFY(tool("stdbuf", "shift 2; exec \"$@\""));
  VERIFY(tool("libinput",
              "[ -z \"$2\" ] || exit 1\necho 'event2 DEVICE_ADDED Mouse cap:p'\nexec /bin/sleep 3"));
  Recorder mouseOnly(30, KEY_F8, true, true, nullptr);
  mouseOnly.recording.pathOnly = true;
  QEventLoop first;
  bool ready = false;
  QObject::connect(&mouseOnly, &Recorder::ready, &first, [&] {
    ready = !mouseOnly.keyboardAvailable() && !mouseOnly.cursorMode();
    first.quit();
  });
  QTimer::singleShot(1600, &first, &QEventLoop::quit);
  mouseOnly.start();
  first.exec();
  mouseOnly.stop();
  VERIFY(ready);
  VERIFY(tool("libinput", "echo 'Failed to open /dev/input/event0 (Permission "
                          "denied)' >&2\nexit 1"));
  VERIFY(tool("kdotool", R"(
if [ -e "$TEST_MARK" ]; then
  echo X=108
else
  : > "$TEST_MARK"
  echo X=100
fi
echo Y=45
)"));
  qputenv("XDG_CURRENT_DESKTOP", "KDE");
  qputenv("XDG_SESSION_TYPE", "wayland");
  qputenv("TEST_MARK", dir.filePath("sample").toUtf8());
  Recorder fallback(1, KEY_F8, true, true, nullptr);
  fallback.recording.pathOnly = true;
  QEventLoop second;
  QString why;
  QObject::connect(&fallback, &Recorder::unavailable, &second,
                   [&](QString msg) {
                     why = msg;
                     fallback.startCursor();
                   });
  QTimer check;
  QObject::connect(&check, &QTimer::timeout, &second, [&] {
    if (fallback.recording.samples >= 2)
      second.quit();
  });
  check.start(15);
  QTimer::singleShot(2000, &second, &QEventLoop::quit);
  fallback.start();
  second.exec();
  fallback.stop();
  auto path = fallback.recording.finish();
  VERIFY(why.contains("denied") && fallback.cursorMode() && path.size() == 1 &&
         !path.first().relativePath && path.first().samples.size() == 2 &&
         path.first().samples.first().point == QPointF(100, 45) &&
         path.first().samples.last().point == QPointF(108, 45));
  return 0;
}
