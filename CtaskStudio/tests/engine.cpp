#include "actions.h"
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QTemporaryDir>
#define VERIFY(condition)                                                      \
  do {                                                                         \
    if (!(condition)) {                                                        \
      qCritical() << "Failed at" << __LINE__ << #condition;                    \
      return 1;                                                                \
    }                                                                          \
  } while (0)

static bool script(const QString &name, const QByteArray &body) {
  QFile f(name);
  if (!f.open(QIODevice::WriteOnly))
    return false;
  f.write("#!/bin/sh\n" + body + "\n");
  return f.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner);
}

int main(int argc, char **argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QGuiApplication app(argc, argv);
  {
    using namespace ctask;
    Sequence typed{{moveMouse({49,14}), repeat(2), add(Variable::A,1), end()}};
    Sequence commands;
    VERIFY(commands.parseCommands({"movemouse","14","49","0","--then","repeat","2",
                                   "--then","add","A","1","--then","end"}).isEmpty());
    VERIFY(typed.encode() == commands.encode());
    VERIFY(!mouseButton(Button::None).problem().isEmpty());
  }
  QTemporaryDir tmp;
  VERIFY(tmp.isValid());
  QImage image(500, 320, QImage::Format_RGB32);
  image.fill(Qt::white);
  QPainter p(&image);
  QFont font("Noto Sans");
  font.setPixelSize(64);
  p.setFont(font);
  p.drawText(QRect(0, 0, 500, 120), Qt::AlignCenter, "HELLO");
  p.end();
  image.setPixelColor(250, 160, QColor("#32aabb"));
  QString img = tmp.filePath("test.png");
  VERIFY(image.save(img));
  VERIFY(script(tmp.filePath("grim"), "/bin/cp \"$TEST_PNG\" \"$1\""));
  VERIFY(script(tmp.filePath("ydotool"), "echo \"$*\" >> \"$TEST_KEYS\""));
  QFile record(tmp.filePath("events"));
  qputenv("TEST_PNG", img.toUtf8());
  qputenv("TEST_KEYS", record.fileName().toUtf8());
  qputenv("XDG_SESSION_TYPE", "wayland");
  qputenv("XDG_CURRENT_DESKTOP", "sway");
  VERIFY(qputenv("PATH", tmp.path().toUtf8()));
  VERIFY(qgetenv("PATH") == tmp.path().toUtf8());
  Step color;
  color.kind = ColorWait;
  color.color = QColor("#32aabb");
  color.tolerancePct = 0;
  Step ocr;
  ocr.kind = TextWait;
  ocr.language = "eng";
  ocr.box = {0, 0, 500, 120};
  ocr.needle = "hello";
  Step key;
  key.kind = Key;
  Sequence original{{color, ocr, key}, 2}, loaded;
  auto data = original.encode();
  VERIFY(loaded.decode(data) && loaded.encode() == data);
  VERIFY(!loaded.decode("{}") && loaded.encode() == data);
  VERIFY(!loaded.decode(QByteArray(data).replace("Enter", "bad input")));
  VERIFY(!loaded.decode(QByteArray(data).replace("wait_text", "unknown")));
  Runner r;
  r.countdown = 0;
  r.sequence = loaded;
  r.png = img;
  r.simulation = true;
  QObject::connect(&r, &Runner::message, [](QString text) {
    fprintf(stderr, "%s\n", qPrintable(text));
  });
  r.start();
  VERIFY(r.wait(15000));
  if (!r.failure.isEmpty())
    qWarning() << r.failure;
  VERIFY(r.failure.isEmpty() && !record.exists());
  r.sequence.steps[0].color = Qt::black;
  r.start();
  VERIFY(r.wait(3000));
  VERIFY(!r.failure.isEmpty() && !record.exists());
  // Distinct corners catch both transposed axes and off-by-one coordinates.
  Sequence corners;
  int channel = 1;
  for (auto point :
       {QPoint(0, 0), QPoint(499, 0), QPoint(0, 319), QPoint(499, 319)}) {
    Step step = color;
    step.position = Position(channel);
    step.color = QColor(channel++, 40, 80);
    image.setPixelColor(point, step.color);
    corners.steps.append(step);
    VERIFY(step.pixel(QSize(1, 1)) == QPoint(0, 0));
  }
  VERIFY(image.save(img));
  VERIFY(r.sequence.decode(corners.encode()));
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty());
  VERIFY(!r.sequence.decode(
      corners.encode().replace("\"position\": 1", "\"position\": 9")));
  auto old = original.encode()
                 .replace("\"version\": 3", "\"version\": 1")
                 .replace("\"position\": 0", "\"center\": true")
                 .replace("\"tolerancePercent\": 0", "\"tolerance\": 0");
  VERIFY(loaded.decode(old) && loaded.steps.first().position == Center);
  VERIFY(loaded.decode(old.replace("\"center\": true", "\"center\": false")) &&
         loaded.steps.first().position == Custom);

  Step testColor = color, testText = ocr, other{Otherwise}, end{EndBlock},
       wrong = key;
  testColor.kind = IfColor;
  testText.kind = IfText;
  wrong.key = "Esc";
  QStringList sent;
  QObject::connect(&r, &Runner::message, [&](QString line) {
    if (line.startsWith("Simulated key: "))
      sent.append(line.section(": ", 1));
  });
  auto simulate = [&](QList<Step> steps) {
    sent.clear();
    Sequence program{steps, 1};
    if (!r.sequence.decode(program.encode()))
      return false;
    r.start();
    return r.wait(10000) && r.failure.isEmpty();
  };
  VERIFY(simulate(
      {testColor, testText, key, other, wrong, end, other, wrong, end}));
  VERIFY(sent == QStringList{"Enter"});
  Step readPixel{Pixel}, checkMatch{IfNumber};
  readPixel.color = QColor("#4baabb");
  readPixel.variable = checkMatch.variable = 2;
  readPixel.comparePixel = true;
  checkMatch.operand = 1;
  readPixel.tolerancePct = 10;
  VERIFY(simulate({readPixel, checkMatch, key, other, wrong, end}));
  VERIFY(sent == QStringList{"Enter"});
  readPixel.tolerancePct = 0;
  VERIFY(simulate({readPixel, checkMatch, wrong, other, key, end}));
  VERIFY(sent == QStringList{"Enter"});
  readPixel.color = Qt::white;
  readPixel.tolerancePct = 100;
  VERIFY(simulate({readPixel, checkMatch, key, other, wrong, end}));
  VERIFY(sent == QStringList{"Enter"});
  readPixel.tolerancePct = 101;
  VERIFY(!simulate({readPixel}));
  testColor.negate = true;
  VERIFY(simulate({testColor, wrong, other, key, end}));
  VERIFY(sent == QStringList{"Enter"});
  testText.needle = "missing";
  VERIFY(simulate({testText, wrong, other, key, end}));
  VERIFY(sent == QStringList{"Enter"});
  Step loop{Repeat}, inc{Assign}, check{IfNumber}, leave{BreakLoop};
  loop.times = 8;
  inc.operation = 1;
  inc.operand = 1;
  check.operand = 3;
  VERIFY(simulate(
      {loop, inc, check, leave, other, key, end, end, Step{Finish}, wrong}));
  VERIFY(sent == QStringList({"Enter", "Enter"}));
  VERIFY(simulate({loop, loop, key, leave, end, end}));
  VERIFY(sent.size() == 8);
  Step folder{RecordingFolder};
  folder.content = "Exemplo";
  folder.expanded = false;
  VERIFY(simulate({loop, folder, key, end, end}));
  VERIFY(sent.size() == 8);
  VERIFY(!simulate({folder, key}));
  Step red{Assign};
  red.source = 1;
  check.operand = 50;
  VERIFY(simulate({Step{Pixel}, red, check, key, other, wrong, end}));
  VERIFY(sent == QStringList{"Enter"});
  VERIFY(!simulate({red, key}) && sent.isEmpty());
  VERIFY(!simulate({leave, key}) && sent.isEmpty());
  VERIFY(!simulate({testColor, other, other, end}));
  VERIFY(!simulate({loop, other, end}));
  VERIFY(!simulate({end}));
  VERIFY(!simulate({testColor}));
  VERIFY(!record.exists());
  QImage digits(500, 120, QImage::Format_RGB32);
  digits.fill(Qt::white);
  QPainter painter(&digits);
  painter.setFont(font);
  painter.drawText(digits.rect(), Qt::AlignCenter, "12345");
  painter.end();
  r.png = tmp.filePath("digits.png");
  VERIFY(digits.save(r.png));
  Step read = ocr;
  read.kind = Text;
  Step amount{Assign};
  amount.source = 4;
  check.operand = 12345;
  VERIFY(simulate({read, amount, check, key, other, wrong, end}));
  VERIFY(sent == QStringList{"Enter"});

  QDir project = QFileInfo(__FILE__).absoluteDir();
  VERIFY(project.cdUp());
  QFile example(project.filePath("exemplos/cantos.json"));
  VERIFY(example.open(QIODevice::ReadOnly));
  VERIFY(r.sequence.decode(example.readAll()));
  // The version 2 sample has a raw tolerance of 35 per channel.
  auto percent = r.sequence.steps.at(1).tolerancePct;
  VERIFY(ct_color_matches({35, 0, 0, 255}, {0, 0, 0, 255}, percent));
  VERIFY(!ct_color_matches({36, 0, 0, 255}, {0, 0, 0, 255}, percent));
  r.png = project.filePath("preview.png");
  QList<int> visited;
  auto track = QObject::connect(&r, &Runner::progress,
                                [&](int i, int) { visited.append(i); });
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty());
  QObject::disconnect(track);
  VERIFY(visited.contains(4) && visited.contains(10) && !visited.contains(12));
  Step typing{TypeText}, move{MoveMouse};
  typing.typeDelayMs = 0;
  typing.content = "--test 123";
  move.ms = 90;

  move.to = {150, 350};
  Sequence one{{move}, 1};
  auto encoded = one.encode();
  VERIFY(!encoded.contains("\"ax\"") && !encoded.contains("\"ay\""));
  auto legacy =
      QByteArray(encoded).replace("\"bx\":", "\"ax\":400, \"ay\":250, \"bx\":");
  VERIFY(one.decode(legacy) && one.encode() == encoded);
  VERIFY(!one.decode(QByteArray(encoded).replace("\"bx\":", "\"missing\":")));
  Step click{MouseButton}, hold{MouseButton}, press{MouseButton},
      release{MouseButton}, drag{DragMouse};
  click.button = 1;
  hold.button = 2;
  hold.buttonMode = HoldButton;
  hold.ms = 50;
  press.buttonMode = PressButton;
  release.buttonMode = ReleaseButton;
  drag.from = {90, 60};
  drag.to = {20, 30};
  drag.ms = 0;
  VERIFY(simulate({typing, move, click, hold, press, release, drag}) &&
         !record.exists());
  VERIFY(r.sequence.steps.last().to == drag.to &&
         r.sequence.steps.at(3).buttonMode == HoldButton);
  VERIFY(!simulate({press, drag}) && !record.exists());
  click.button = mouseButtons().size();
  VERIFY(!simulate({click}));
  click.button = 1;
  typing.paste = true;
  typing.content = "olá";
  VERIFY(simulate({typing}) && !record.exists());
  VERIFY(!simulate({Step{TypeText}}));
  typing.paste = false;
  typing.content = "--test 123";
  r.sequence = original;
  r.sequence.steps[0].color = Qt::black;
  r.simulation = false;
  r.png.clear();
  r.sequence.steps[0].timeout = 1;
  r.start();
  VERIFY(r.wait(5000));
  VERIFY(r.failure.contains("Timed out") && !record.exists());
  r.sequence.steps = {Step{}, key};
  r.sequence.steps[0].ms = 10000;
  r.start();
  QThread::msleep(100);
  r.requestInterruption();
  VERIFY(r.wait(2000));
  VERIFY(!record.exists());
  r.sequence.steps = {color, key};
  r.start();
  VERIFY(r.wait(5000));
  VERIFY(r.failure.isEmpty());
  VERIFY(record.open(QIODevice::ReadOnly));
  VERIFY(record.readAll() == "key 28:1 28:0\nkey 28:1 28:0\n");
  key.modifiers = 5;
  key.hold = 20;
  r.sequence = {{key}, 1};
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty());
  VERIFY(record.readAll() ==
         "key 29:1\nkey 42:1\nkey 28:1\nkey 28:0\nkey 42:0\nkey 29:0\n");
  key.hold = 10000;
  r.sequence = {{key}, 1};
  r.start();
  for (int attempts = 0; attempts < 100 && record.bytesAvailable() < 27;
       ++attempts)
    QThread::msleep(10);
  r.requestInterruption();
  VERIFY(r.wait(3000));
  VERIFY(record.readAll() ==
         "key 29:1\nkey 42:1\nkey 28:1\nkey 28:0\nkey 42:0\nkey 29:0\n");
  Step jump = move;
  jump.ms = 0;
  r.sequence = {{typing, jump}, 1};
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty());
  VERIFY(record.readAll() == "type -f -\nmousemove --absolute -x 150 -y 350\n");
  qputenv("XDG_SESSION_TYPE", "x11");
  VERIFY(script(tmp.filePath("xdotool"), R"(
if [ "$*" = "getmouselocation --shell" ]; then
  printf 'X=301\nY=167\nSCREEN=0\nWINDOW=1\n'
else
  echo "$*" >> "$TEST_KEYS"
fi
)"));
  r.sequence = one;
  QElapsedTimer clock;
  clock.start();
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty() && clock.elapsed() >= 90);
  auto events = record.readAll().trimmed().split('\n');
  VERIFY(!events.isEmpty() && events.last() == "mousemove 150 350");
  for (const auto &event : events) {
    auto parts = event.split(' ');
    VERIFY(parts.size() == 3 && parts.first() == "mousemove");
    VERIFY(parts[1].toInt() >= 150 && parts[1].toInt() < 301);
    VERIFY(parts[2].toInt() > 167 && parts[2].toInt() <= 350);
  }
  qputenv("XDG_SESSION_TYPE", "wayland");
  Step glide = drag;
  glide.button = dragButtons().indexOf("No button");
  glide.ms = 1;
  Sequence savedGlide{{glide}, 1};
  VERIFY(r.sequence.decode(savedGlide.encode()));
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty());
  VERIFY(record.readAll() ==
         "mousemove --absolute -x 90 -y 60\nmousemove -x -70 -y -30\n");
  r.sequence = {{click, hold, press, release, drag}, 1};
  clock.restart();
  r.start();
  VERIFY(r.wait(3000) && r.failure.isEmpty() && clock.elapsed() >= hold.ms);
  VERIFY(record.readAll() ==
         "click 0xC1\nclick 0x42\nclick 0x82\nclick 0x40\nclick 0x80\n"
         "mousemove --absolute -x 90 -y 60\nclick 0x40\nmousemove -x -70 -y "
         "-30\nclick 0x80\n");
  r.sequence = {{press, Step{Finish}}, 1};
  r.start();
  VERIFY(r.wait(3000) && record.readAll() == "click 0x40\nclick 0x80\n");
  r.sequence = {{press, red}, 1};
  r.start();
  VERIFY(r.wait(3000) && !r.failure.isEmpty() &&
         record.readAll() == "click 0x40\nclick 0x80\n");
  for (auto step : {hold, drag}) {
    step.ms = 10000;
    r.sequence = {{step}, 1};
    r.start();
    qint64 minimum = step.kind == DragMouse ? 42 : 10;
    for (int attempt = 0; attempt < 100 && record.bytesAvailable() < minimum;
         ++attempt)
      QThread::msleep(10);
    r.requestInterruption();
    VERIFY(r.wait(2000));
    auto output = record.readAll();
    VERIFY(output.endsWith(step.kind == DragMouse ? "click 0x80\n"
                                                  : "click 0x82\n"));
  }
  // Simulate the KDE session, including pointer acceleration. Check the actual
  // position at both button events, not just the sum of requested movements.
  qputenv("XDG_CURRENT_DESKTOP", "KDE");
  QString cursor = tmp.filePath("cursor");
  qputenv("TEST_CURSOR", cursor.toUtf8());
  auto position = [&](QByteArray point) {
    QFile file(cursor);
    return file.open(QIODevice::WriteOnly) &&
           file.write(point + "\n") == point.size() + 1;
  };
  VERIFY(position("320 240"));
  VERIFY(QFile::remove(tmp.filePath("ydotool")));
  VERIFY(script(tmp.filePath("kdotool"), R"(
test "$*" = "getmouselocation --shell" || exit 1
read x y < "$TEST_CURSOR"
printf 'X=%s\nY=%s\nSCREEN=0\nWINDOW=\n' "$x" "$y"
)"));
  VERIFY(script(tmp.filePath("ydotool"), R"(
read x y < "$TEST_CURSOR"
case "$1" in
  mousemove)
    test "$2" = "-x" && test "$4" = "-y" || exit 1
    if test "$TEST_FREEZE" != "yes"; then
      x=$((x + $3 + $3/2))
      y=$((y + $5 + $5/2))
      echo "$x $y" > "$TEST_CURSOR"
    fi ;;
  click) echo "$2 at $x $y" >> "$TEST_KEYS" ;;
  *) exit 1 ;;
esac
)"));
  r.sequence = {{move, click}, 1};
  r.start();
  VERIFY(r.wait(4000) && r.failure.isEmpty());
  VERIFY(record.readAll() == "0xC1 at 150 350\n");
  VERIFY(position("320 240"));
  drag.from = {730, 410};
  drag.to = {97, 752};
  drag.ms = 180;
  r.sequence = {{drag}, 1};
  r.start();
  VERIFY(r.wait(4000) && r.failure.isEmpty());
  VERIFY(record.readAll() == "0x40 at 730 410\n0x80 at 97 752\n");
  drag.ms = 0;
  r.sequence = {{drag}, 1};
  r.start();
  VERIFY(r.wait(4000) && r.failure.isEmpty());
  VERIFY(record.readAll() == "0x40 at 730 410\n0x80 at 97 752\n");
  qputenv("TEST_FREEZE", "yes");
  r.start();
  VERIFY(r.wait(4000) && !r.failure.isEmpty() && record.readAll().isEmpty());
  VERIFY(position("730 410"));
  r.start();
  VERIFY(r.wait(4000) && !r.failure.isEmpty());
  VERIFY(record.readAll() == "0x40 at 730 410\n0x80 at 730 410\n");
  VERIFY(QFile::remove(tmp.filePath("kdotool")));
  r.start();
  VERIFY(r.wait(3000) && r.failure.contains("kdotool") &&
         record.readAll().isEmpty());
  return 0;
}
