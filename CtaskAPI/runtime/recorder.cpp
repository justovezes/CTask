#include "recorder.h"
#include <QKeyEvent>
#include <QCursor>
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>

Recording::Recording(int capacity, int stopCode, bool timing, bool precise)
    : capacity(capacity), stopCode(stopCode), timing(timing), precise(precise) {
}

bool Recording::append(Step step, int ms, int change) {
  const int elapsed = last < 0 ? 0 : qBound(0, ms - last, 600000);
  int wait = elapsed;
  if (!precise && (step.kind == MoveMouse || step.kind == RelativeMouse)) {
    const int available = last < 0 ? ms : elapsed;
    step.ms = available > 0 ? qMin(750, available) : 150;
    wait = qMax(0, available - step.ms);
  }
  const bool delay = timing && wait > 0;
  // Reserve enough space to release all pending keys and buttons on stop.
  if (capacity >= 0 && steps.size() + 1 + delay + held.size() + change > capacity) {
    full = true;
    return false;
  }
  if (delay) {
    Step pause{Delay};
    pause.ms = wait;
    steps.append(pause);
  }
  steps.append(step);
  last = ms;
  return true;
}

bool Recording::transition(int code, bool down, int ms) {
  if (held.contains(code) == down)
    return true;
  Step s;
  if (code >= BTN_LEFT && code <= BTN_EXTRA) {
    s.kind = MouseButton;
    s.button = code - BTN_LEFT;
    s.buttonMode = down ? PressButton : ReleaseButton;
  } else {
    s.key = keys().key(code);
    if (s.key.isEmpty())
      return true;
    s.kind = down ? KeyDown : KeyUp;
  }
  if (!append(s, ms, down ? 1 : -1))
    return false;
  if (down)
    held.prepend(code);
  else
    held.removeAll(code);
  return true;
}

bool Recording::move(int ms, const std::function<QPoint()> &pointer) {
  origin = {-1, -1};
  const QPoint point = relative ? QPoint(-1, -1) : pointer();
  if (QRect(0, 0, 65536, 65536).contains(point)) {
    delta = {};
    if (position == point)
      return true;
    position = point;
    Step s{MoveMouse};
    s.ms = 0;
    s.to = point;
    return append(s, ms);
  }
  relative = true;
  Step s{RelativeMouse};
  s.to = delta.toPoint();
  delta -= s.to;
  if (s.to.isNull())
    return true;
  s.to.setX(qBound(-65535, s.to.x(), 65535));
  s.to.setY(qBound(-65535, s.to.y(), 65535));
  return append(s, ms);
}

bool Recording::feed(const QString &line,
                     const std::function<QPoint()> &pointer) {
  // Stop even when the device reports a symbolic function key without a
  // numeric code or a differently formatted timestamp.
  static const QRegularExpression functionKey(
      R"(\bKEYBOARD_KEY\b.*\bKEY_F(1[0-2]|[1-9])\b.*\bpressed\b)");
  if (line.contains("KEYBOARD_KEY")) {
    const auto key = functionKey.match(line);
    if (key.hasMatch() && keys().value("F" + key.captured(1)) == stopCode)
      return false;
  }
  static const QRegularExpression event(
      R"(\b(KEYBOARD_KEY|POINTER_BUTTON|POINTER_MOTION(?:_ABSOLUTE)?|POINTER_SCROLL_WHEEL|POINTER_AXIS|POINTER_SCROLL_FINGER|POINTER_SCROLL_CONTINUOUS)\s+\+?([0-9.]+)s\s+(.+))");
  const auto match = event.match(line);
  if (!match.hasMatch())
    return true;
  const QString kind = match.captured(1), data = match.captured(3);
  const int ms = qRound(qBound(0., match.captured(2).toDouble(), 600.) * 1000);
  if (pathOnly && !kind.startsWith("POINTER_MOTION") && kind != "KEYBOARD_KEY")
    return true;
  if (kind == "KEYBOARD_KEY" || kind == "POINTER_BUTTON") {
    const bool down = data.contains("pressed");
    if (!down && !data.contains("released"))
      return true;
    static const QRegularExpression number(R"(\((-?\d+)\))");
    int code = number.match(data).captured(1).toInt();
    if (kind == "KEYBOARD_KEY") {
      if (code == stopCode)
        return !down;
      if (pathOnly)
        return true;
      if (code <= 0 || code >= BTN_MISC || data.contains("***")) {
        if (!down)
          return true;
        Step pending{Key};
        pending.key.clear();
        if (!append(pending, ms))
          return false;
        ++missing;
        return true;
      }
    } else {
      if (code < BTN_LEFT || code > BTN_EXTRA)
        return true;
      if (held.contains(code) == down)
        return true;
      if (!move(ms, pointer))
        return false;
    }
    // Only fold adjacent matching events. A move or another input between
    // them must keep its position relative to the press and release.
    if (!precise && !down && !steps.isEmpty() && held.contains(code)) {
      auto &press = steps.last();
      const int duration = qBound(0, ms - last, 600000);
      if (press.kind == KeyDown && keys().value(press.key) == code) {
        press.kind = Key;
        press.hold = duration;
      } else if (press.kind == MouseButton && press.buttonMode == PressButton &&
                 press.button == code - BTN_LEFT) {
        press.buttonMode = duration <= 300 ? ClickButton : HoldButton;
        if (press.buttonMode == HoldButton)
          press.ms = duration;
      } else {
        // A modifier enclosing just one completed key can be represented
        // by the editor's combination step, including nested modifiers.
        const int bit = modifierNames().indexOf(keys().key(code));
        int start = steps.size() - 2;
        if (start >= 0 && steps.at(start).kind == Delay)
          --start;
        if (bit < 0 || start < 0 || steps.at(start).kind != KeyDown ||
            keys().value(steps.at(start).key) != code || press.kind != Key ||
            press.key.isEmpty())
          return transition(code, down, ms);
        Step combo = press;
        combo.modifiers |= 1 << bit;
        steps.resize(start);
        steps.append(combo);
      }
      held.removeAll(code);
      last = ms;
      return true;
    }
    return transition(code, down, ms);
  }
  if (kind.startsWith("POINTER_MOTION")) {
    static const QRegularExpression motionPair(
        R"(([+-]?[0-9.]+)\s*/\s*([+-]?[0-9.]+))");
    if (kind == "POINTER_MOTION_ABSOLUTE")
      return pathOnly || !precise || move(ms, pointer);
    auto pair = motionPair.match(data);
    if (!pair.hasMatch())
      return true;
    if (!precise) {
      delta +=
          QPointF(pair.captured(1).toDouble(), pair.captured(2).toDouble());
      return true;
    }

    // libinput reports the unaccelerated pair in parentheses. Keep every
    // sample, including changes of direction within the same millisecond.
    auto raw = motionPair.match(data, pair.capturedEnd());
    if (raw.hasMatch())
      pair = raw;
    const QPointF d(pair.captured(1).toDouble(), pair.captured(2).toDouble());
    if (qAbs(d.x()) > 65535 || qAbs(d.y()) > 65535)
      return true;
    if (steps.isEmpty() || steps.last().kind != MousePath) {
      if (remainingSamples <= 0) {
        full = true;
        return false;
      }
      if (!pathOnly && QRect(0, 0, 65536, 65536).contains(origin)) {
        Step start{MoveMouse};
        start.ms = 0;
        start.to = origin;
        if (!append(start, ms))
          return false;
      }
      origin = {-1, -1};
      pathStart = ms;
      accumulated = {};
      lastKept = 0;
      provisional = false;
      if (!append(Step{MousePath}, ms))
        return false;
    }
    auto &path = steps.last();
    const int at = qMax(path.samples.isEmpty() ? 0 : path.samples.last().at,
                        ms - pathStart);
    accumulated += d;
    accumulated = {qRound(accumulated.x() * 100) / 100.,
                   qRound(accumulated.y() * 100) / 100.};
    if (qAbs(accumulated.x()) > 65535 || qAbs(accumulated.y()) > 65535) {
      full = true;
      return false;
    }
    // Keep the newest endpoint even when it falls between sample deadlines.
    // Replacing it never discards a sample that met the requested interval.
    bool keep = path.samples.isEmpty() || at - lastKept >= interval;
    if (provisional) {
      path.samples.last() = {at, accumulated};
    } else {
      if (remainingSamples <= 0) {
        full = true;
        return false;
      }
      path.samples.append({at, accumulated});
      --remainingSamples;
      ++samples;
    }
    provisional = !keep;
    if (keep)
      lastKept = at;
    path.ms = at;
    last = ms;
    position = {-1, -1};
    return true;
  }
  static const QRegularExpression axis(
      R"((vert|horiz)\s+([+-]?[0-9.]+)/([+-]?[0-9.]+))");
  auto axes = axis.globalMatch(data);
  while (axes.hasNext()) {
    auto a = axes.next();
    const bool horizontal = a.captured(1) == "horiz";
    double &amount = horizontal ? wheel.rx() : wheel.ry();
    double value = a.captured(3).toDouble();
    if (kind == "POINTER_SCROLL_WHEEL")
      value /= 120.;
    else if (value == 0)
      value = a.captured(2).toDouble() / 15.;
    amount += qBound(-100., value, 100.);
    if (qAbs(amount) >= 1 && !move(ms, pointer))
      return false;
    while (qAbs(amount) >= 1) {
      Step s{Scroll};
      s.direction = horizontal ? (amount > 0 ? 2 : 3) : (amount > 0 ? 1 : 0);
      if (!append(s, ms))
        return false;
      amount += amount > 0 ? -1 : 1;
    }
  }
  return true;
}

// Cursor polling is a motion-only fallback. Keep the original position,
// but leave the current macro untouched if the pointer never actually moves.
bool Recording::cursorSample(QPoint point, int ms) {
  if (position == point)
    return true;
  if (position == QPoint(-1, -1)) {
    position = point;
    return true;
  }
  if (steps.isEmpty()) {
    if (remainingSamples < 2 || capacity == 0) {
      full = true;
      return false;
    }
    Step path{MousePath};
    path.relativePath = false;
    path.samples.append({0, position});
    steps.append(path);
    ++samples;
    --remainingSamples;
    pathStart = ms;
  }
  if (!remainingSamples) {
    full = true;
    return false;
  }
  auto &path = steps.last();
  path.ms = ms - pathStart;
  path.samples.append({path.ms, point});
  position = point;
  ++samples;
  --remainingSamples;
  return true;
}

QList<Step> Recording::finish() {
  while (!held.isEmpty())
    transition(held.first(), false, last);
  return steps;
}

static QPoint parseCursor(const QByteArray &data) {
  static const QRegularExpression pos(R"(X=(\d+)\s+Y=(\d+))");
  const auto match = pos.match(QString::fromUtf8(data));
  return match.hasMatch()
             ? QPoint(match.captured(1).toInt(), match.captured(2).toInt())
             : QPoint(-1, -1);
}

static bool isX11() {
  return QGuiApplication::platformName() == "xcb" &&
         qEnvironmentVariable("XDG_SESSION_TYPE") != "wayland";
}

static QPoint pointerPosition() {
  if (isX11()) {
    auto point = QCursor::pos();
    if (auto screen = QGuiApplication::screenAt(point))
      return screen->geometry().topLeft() +
             (point - screen->geometry().topLeft()) *
                 screen->devicePixelRatio();
    return point;
  }
  if (!qEnvironmentVariable("XDG_CURRENT_DESKTOP")
           .contains("KDE", Qt::CaseInsensitive))
    return {-1, -1};
  QProcess tool;
  tool.start("kdotool", {"getmouselocation", "--shell"});
  if (!tool.waitForFinished(200) || tool.exitCode() != 0)
    return {-1, -1};
  return parseCursor(tool.readAllStandardOutput());
}

Recorder::Recorder(int capacity, int stopCode, bool timing, bool precise,
                   QObject *parent)
    : QObject(parent), recording(capacity, stopCode, timing, precise),
      preciseMode(precise) {
  limit.setSingleShot(true);
  connect(&limit, &QTimer::timeout, this, [this] {
    if (started)
      stop("Five-minute limit reached.");
    else if (!authorized && denied && !recording.pathOnly &&
             (!keyboard || !pointer))
      initFailed();
    else if (pointer || (keyboard && !recording.pathOnly))
      begin();
    else
      initFailed();
  });
  connect(&source, &QProcess::readyReadStandardOutput, this,
          &Recorder::consume);
  connect(&source, &QProcess::readyReadStandardError, this,
          &Recorder::diagnostic);
  connect(&source, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError e) {
            if (active && e == QProcess::FailedToStart)
              initFailed("Cannot start libinput and stdbuf.");
          });
  connect(&source, &QProcess::finished, this, [this](int code) {
    if (!active || polling)
      return;
    diagnostic();
    if (authorized && !started && (code == 126 || code == 127))
      initFailed(code == 126 ? "Authorization canceled."
                             : "Polkit denied recording. Check the session authentication agent.");
    else if (started)
      stop("libinput closed during recording.");
    else
      initFailed();
  });
  sampleTimer.setTimerType(Qt::PreciseTimer);
  connect(&sampleTimer, &QTimer::timeout, this, &Recorder::readPosition);
  queryTimeout.setSingleShot(true);
  connect(&queryTimeout, &QTimer::timeout, this,
          [this] { stop("Pointer query timed out."); });
  connect(&cursorTool, &QProcess::finished, this, [this](int exitCode) {
    queryTimeout.stop();
    if (active && polling)
      acceptPosition(exitCode
                         ? QPoint(-1, -1)
                         : parseCursor(cursorTool.readAllStandardOutput()));
  });
  connect(&cursorTool, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError e) {
            if (active && e == QProcess::FailedToStart)
              stop("Cannot start kdotool.");
          });
}

void Recorder::diagnostic() {
  // Retain only error categories. Never echo the event stream.
  auto text = source.readAllStandardError().toLower();
  denied |= text.contains("permission denied") ||
            text.contains("operation not permitted");
  noSeat |= text.contains("failed to set seat");
}

void Recorder::initFailed(QString message) {
  if (!active || started)
    return;
  active = false;
  limit.stop();
  closeSource();
  if (authorized && message.isEmpty())
    message = "Authorized capture found no devices. Check session and libinput.";
  if (message.isEmpty()) {
    if (denied)
      message = "Linux denied libinput access to input devices in this session.";
    else if (noSeat)
      message = "libinput failed to set seat.";
    else if (!QDir("/dev/input").exists())
      message = "Input devices unavailable (/dev/input missing).";
    else if (QDir("/dev/input")
                 .entryList({"event*"}, QDir::System | QDir::Readable)
                 .isEmpty())
      message = "No readable input devices in /dev/input. Keys and clicks are unavailable.";
    else if (keyboard && recording.pathOnly)
      message = "libinput found a keyboard but no accessible pointer.";
    else
      message = "No usable devices detected. Check access to /dev/input.";
  }
  if (authorized) {
    emit ended(message);
    return;
  }
  emit unavailable(message);
}

void Recorder::start() {
  active = true;
  if (QStandardPaths::findExecutable("libinput").isEmpty() ||
      QStandardPaths::findExecutable("stdbuf").isEmpty()) {
    initFailed(
        "Install libinput and stdbuf to record device events.");
    return;
  }
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("LC_ALL", "C");
  source.setProcessEnvironment(env);
  limit.start(3500);
  QStringList args{"-oL", "-eL", "libinput", "debug-events"};
  if (!recording.pathOnly)
    args.append("--show-keycodes");
  source.start("stdbuf", args);
}

static const QString polkitReader = QStringLiteral("/usr/libexec/ctask-studio-reader");

bool Recorder::hasPolkitReader() {
  const QFileInfo reader(polkitReader);
  const QFileInfo policy("/usr/share/polkit-1/actions/org.ctask.studio.record.policy");
  for (const auto &file : {reader, policy}) {
    if (!file.isFile() || file.isSymLink() || file.ownerId() != 0 ||
        (file.permissions() & (QFile::WriteGroup | QFile::WriteOther)))
      return false;
  }
  return reader.isExecutable();
}

// No shell, user paths or supplied arguments.
// Use the same per-session keyboard choice as the unprivileged reader.
// Closing stdin terminates the relay. The reader also dies with its parent,
// and a system timeout bounds the whole process tree independently of Qt.
void Recorder::requestAuthorization() {
  if (active || started || !canAuthorize())
    return;
  authorized = true;
  active = true;
  denied = noSeat = keyboard = pointer = false;
  if (hasPolkitReader()) {
    limit.start(90000);
    source.start("/usr/bin/pkexec", {"--disable-internal-agent", polkitReader});
    return;
  }
  QString reader = "/usr/libexec/libinput/libinput-debug-events";
  if (!QFileInfo(reader).isExecutable())
    reader = "/usr/bin/libinput";
  for (const auto &path :
       QStringList{"/usr/bin/pkexec", "/usr/bin/timeout", "/usr/bin/socat",
                   "/usr/bin/setpriv", "/usr/bin/stdbuf", reader}) {
    if (!QFileInfo(path).isExecutable()) {
      initFailed("Missing component for temporary authorization: " + path);
      return;
    }
  }
  if (reader == "/usr/bin/libinput")
    reader += " debug-events";
  if (!recording.pathOnly)
    reader += " --show-keycodes";
  const QStringList args = {
      "--disable-internal-agent",
      "/usr/bin/timeout",
      "-k",
      "1",
      "305",
      "/usr/bin/socat",
      "-t0.15",
      "STDIO",
      "EXEC:/usr/bin/setpriv --pdeathsig KILL /usr/bin/stdbuf -oL -eL " +
          reader};
  limit.start(90000);
  source.start("/usr/bin/pkexec", args);
}

void Recorder::begin() {
  if (!active || started)
    return;
  started = true;
  limit.start(300000);
  if (preciseMode && !recording.pathOnly && !polling)
    recording.setOrigin(pointerPosition());
  emit ready();
}

void Recorder::consume() {
  while (active && !polling && source.canReadLine()) {
    auto line = QString::fromUtf8(source.readLine());
    if (!started) {
      static const QRegularExpression caps(
          R"(DEVICE_ADDED.*\bcap:\s*([a-z]+))",
          QRegularExpression::CaseInsensitiveOption);
      auto capabilities = caps.match(line).captured(1).toLower();
      keyboard |= capabilities.contains('k') || line.contains("KEYBOARD_KEY");
      pointer |= capabilities.contains('p') || line.contains("POINTER_");
      if (pointer && keyboard)
        begin();
      else if ((pointer || (keyboard && !recording.pathOnly)) &&
               limit.remainingTime() > 500)
        limit.start(500);
      continue;
    }
    if (!keyboard && line.contains("KEYBOARD_KEY"))
      continue;
    if (!recording.feed(line, pointerPosition))
      stop();
  }
}

void Recorder::startCursor() {
  if (active || started)
    return;
  active = true;
  polling = true;
  keyboard = false;
  recording.pathOnly = true;
  if (!isX11() && (!qEnvironmentVariable("XDG_CURRENT_DESKTOP")
                        .contains("KDE", Qt::CaseInsensitive) ||
                   QStandardPaths::findExecutable("kdotool").isEmpty())) {
    stop("Use X11 or KDE Wayland with kdotool to query pointer position.");
    return;
  }
  clock.start();
  sampleTimer.start(qMax(recording.interval, isX11() ? 5 : 16));
  readPosition();
}

void Recorder::readPosition() {
  if (!active || !polling)
    return;
  if (isX11()) {
    acceptPosition(pointerPosition());
    return;
  }
  if (cursorTool.state() != QProcess::NotRunning)
    return;
  queryTimeout.start(1500);
  cursorTool.start("kdotool", {"getmouselocation", "--shell"});
}

void Recorder::acceptPosition(QPoint pos) {
  if (!QRect(0, 0, 65536, 65536).contains(pos)) {
    stop("Desktop returned an invalid pointer position.");
    return;
  }
  if (!started)
    begin();
  if (active && !recording.cursorSample(pos, int(clock.elapsed())))
    stop();
}

void Recorder::closeSource() {
  if (source.state() != QProcess::NotRunning) {
    if (authorized) {
      source.closeWriteChannel();
      if (source.waitForFinished(1000))
        return;
    }
    source.terminate();
    if (!source.waitForFinished(250)) {
      source.kill();
      source.waitForFinished(500);
    }
  }
}

void Recorder::stop(QString error) {
  if (!active && error.isEmpty())
    return;
  active = false;
  limit.stop();
  sampleTimer.stop();
  queryTimeout.stop();
  if (cursorTool.state() != QProcess::NotRunning) {
    cursorTool.kill();
    cursorTool.waitForFinished(500);
  }
  closeSource();
  emit ended(error);
}

KeyCapture::Result KeyCapture::feed(const QKeyEvent *e) {
    if (!e || (e->type()!=QEvent::KeyPress && e->type()!=QEvent::KeyRelease)) return Pending;
    if (e->isAutoRepeat())
      return Pending;
    // XKB keycodes used by Qt on X11 and Wayland include an offset of 8.
    int code = int(e->nativeScanCode()) - 8;
    bool modifier = code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL ||
                    code == KEY_LEFTALT || code == KEY_RIGHTALT ||
                    code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT ||
                    code == KEY_LEFTMETA || code == KEY_RIGHTMETA;
    if (e->type() == QEvent::KeyPress && modifier) {
      pendingModifier = code;
      return Pending;
    }
    if (e->type() == QEvent::KeyRelease &&
        (!modifier || code != pendingModifier))
      return Pending;
    key = keys().key(code);
    if (key.isEmpty()) return Unknown;
    auto mods = e->modifiers();
    modifiers = (mods.testFlag(Qt::ControlModifier) ? 1 : 0) |
                (mods.testFlag(Qt::AltModifier) ? 2 : 0) |
                (mods.testFlag(Qt::ShiftModifier) ? 4 : 0) |
                (mods.testFlag(Qt::MetaModifier) ? 8 : 0);
    // Qt reports the resulting letter with Caps Lock taken into account.
    // Store the intended case as a Shift combination for normal playback.
    if (!(modifiers & (1 | 2 | 8)) && key.size() == 1 &&
        e->text().size() == 1 && e->text().toUpper() == key && key[0].isLetter())
      modifiers = e->text()[0].isUpper() ? 4 : 0;
    if (modifier)
      modifiers = 0;
    return Complete;
}
