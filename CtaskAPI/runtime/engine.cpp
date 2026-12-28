#include "engine.h"
#include <QGuiApplication>
#include <QScreen>
#include <QElapsedTimer>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QScopeGuard>
#include <algorithm>
#include <memory>
#include <new>

const QMap<QString, int> &keys() {
  static const QMap<QString, int> map = [] {
    QMap<QString, int> m = {{"Enter", KEY_ENTER},
                            {"Ctrl", KEY_LEFTCTRL},
                            {"Alt", KEY_LEFTALT},
                            {"Shift", KEY_LEFTSHIFT},
                            {"Meta", KEY_LEFTMETA},
                            {"Insert", KEY_INSERT},
                            {"Esc", KEY_ESC},
                            {"Tab", KEY_TAB},
                            {"Space", KEY_SPACE},
                            {"Backspace", KEY_BACKSPACE},
                            {"Delete", KEY_DELETE},
                            {"Home", KEY_HOME},
                            {"End", KEY_END},
                            {"Page Up", KEY_PAGEUP},
                            {"Page Down", KEY_PAGEDOWN},
                            {"Up", KEY_UP},
                            {"Down", KEY_DOWN},
                            {"Left", KEY_LEFT},
                            {"Right", KEY_RIGHT}};
    int codes[] = {KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G,
                   KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N,
                   KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U,
                   KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z};
    for (int i = 0; i < 26; i++)
      m[QString(QChar('A' + i))] = codes[i];
    for (int i = 0; i < 10; i++)
      m[QString::number(i)] = i ? KEY_1 + i - 1 : KEY_0;
    for (int i = 1; i <= 12; i++)
      m["F" + QString::number(i)] = i <= 10 ? KEY_F1 + i - 1 : KEY_F11 + i - 11;
    m.insert("Right Ctrl", KEY_RIGHTCTRL);
    m.insert("Right Alt", KEY_RIGHTALT);
    m.insert("Right Shift", KEY_RIGHTSHIFT);
    m.insert("Right Meta", KEY_RIGHTMETA);
    m.insert("Caps Lock", KEY_CAPSLOCK);
    m.insert("Num Lock", KEY_NUMLOCK);
    m.insert("Print Screen", KEY_SYSRQ);
    m.insert("Numpad Enter", KEY_KPENTER);
    for (int i = 0; i < 10; ++i) {
      const int pad[] = {KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4,
                         KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9};
      m.insert(QString("Num %1").arg(i), pad[i]);
    }
    const auto known = m.values();
    for (int code = 1; code < BTN_MISC; ++code)
      if (!known.contains(code))
        m.insert(QString("Key %1").arg(code), code);

    return m;
  }();
  return map;
}

const QStringList &scrollDirections() {
  static const QStringList names = {"Up", "Down", "Right", "Left"};
  return names;
}
const QStringList &mouseButtons() {
  static const QStringList options = {"Left", "Right", "Middle",
                                      "Side 1", "Side 2"};
  return options;
}
const QStringList &dragButtons() {
  // Keep the existing button indices for saved sequences.
  static const QStringList options =
      mouseButtons() + QStringList{"No button"};
  return options;
}
const QStringList &buttonModes() {
  static const QStringList options = {"Click", "Hold for duration",
                                      "Press and hold", "Release"};
  return options;
}
QString title(Kind k) {
  static const QStringList names = {"Pause",
                                    "Press key",
                                    "Read pixel",
                                    "Wait for color",
                                    "Read text",
                                    "Wait for text",
                                    "If color",
                                    "If text",
                                    "Repeat",
                                    "Break loop",
                                    "Finish",
                                    "Change variable",
                                    "If number",
                                    "Else",
                                    "End",
                                    "Type text",
                                    "Move mouse",
                                    "Mouse button",
                                    "Drag mouse",
                                    "Key down",
                                    "Key up",
                                    "Scroll",
                                    "Move by offset",
                                    "Follow path", "Recording"};
  return names.value(k);
}
QString errorMessage(ct_status s) {
  switch (s) {
  case CTASK_OK:
    return {};
  case CTASK_NO_KDOTOOL:
    return "Install kdotool to query pointer position on KDE Wayland.";
  case CTASK_POSITION:
    return "Cannot confirm pointer position. Check monitors and input service.";
  case CTASK_UNSUPPORTED_TEXT:
    return "Unsupported character for this layout. Try Paste if the target accepts Ctrl+V.";
  case CTASK_CANCELLED:
    return "Operation canceled.";
  case CTASK_BOUNDS:
    return "Area outside the image. Check pixel coordinates.";
  case CTASK_MISSING:
    return "Missing tool. Check capture and input tools in PATH.";
  case CTASK_FAILED:
    return "Command failed. Check desktop session and permissions.";
  case CTASK_TIMEOUT:
    return "External tool timed out.";
  case CTASK_IMAGE:
    return "Cannot open PNG. Check file and dimensions.";
  case CTASK_OCR_ERROR:
    return "OCR unavailable. Check Tesseract languages.";
  default:
    return QString::fromLatin1(ct_error(s));
  }
}
const QStringList &positions() {
  static const QStringList names = {"Screen center",   "Top left",
                                    "Top right", "Bottom left",
                                    "Bottom right", "X/Y coordinates"};
  return names;
}
const QStringList &comparisons() {
  static const QStringList ops = {"=", "≠", "<", "≤", ">", "≥"};
  return ops;
}
const QStringList &variables() {
  static const QStringList names = {"A", "B", "C", "D", "E", "F", "G", "H"};
  return names;
}
QPoint Step::pixel(QSize size) const {
  const QRect bounds(QPoint(0, 0), size);
  switch (position) {
  case Center:
    return {size.width() / 2, size.height() / 2};
  case TopLeft:
    return bounds.topLeft();
  case TopRight:
    return bounds.topRight();
  case BottomLeft:
    return bounds.bottomLeft();
  case BottomRight:
    return bounds.bottomRight();
  default:
    return box.topLeft();
  }
}
const QStringList &modifierNames() {
  static const QStringList names = {"Ctrl", "Alt", "Shift", "Meta"};
  return names;
}
const QStringList &sources() {
  static const QStringList names =
      QStringList{"Fixed value", "Pixel red", "Pixel green",
                  "Pixel blue", "OCR number"} +
      variables();
  return names;
}
QString Step::detail() const {
  QString pos = position != Custom
                    ? positions().at(position)
                    : QString("X %1  ·  Y %2").arg(box.x()).arg(box.y());
  switch (kind) {
  case RecordingFolder:
    return content;
  case Delay:
    return QString("%1 ms").arg(ms);
  case TypeText:
    return QString("%1 · %2 characters")
        .arg(paste ? "Paste" : "Type")
        .arg(content.size()) + (paste ? QString() : QString(" · %1 ms/char").arg(typeDelayMs));
  case MouseButton:
    return mouseButtons().at(button) + " · " + buttonModes().at(buttonMode) +
           (buttonMode == HoldButton ? QString(" · %1 ms").arg(ms) : QString());
  case MousePath:
    return QString("%1 samples · %2 ms").arg(samples.size()).arg(ms);
  case RelativeMouse:
    return QString("ΔX %1 · ΔY %2 · %3 ms").arg(to.x()).arg(to.y()).arg(ms);
  case MoveMouse:
    return QString("X %1 · Y %2 · %3 ms").arg(to.x()).arg(to.y()).arg(ms);
  case DragMouse:
    return dragButtons().at(button) + " · " +
           QString("(%1, %2) → (%3, %4) · %5 ms")
               .arg(from.x())
               .arg(from.y())
               .arg(to.x())
               .arg(to.y())
               .arg(ms);
  case KeyDown:
  case KeyUp:
    return key;
  case Scroll:
    return scrollDirections().at(direction);
  case Key: {
    if (key.isEmpty())
      return "Set key";
    QStringList combo;
    for (int i = 0; i < 4; ++i)
      if (modifiers & (1 << i))
        combo << modifierNames().at(i);
    combo << (key.size() == 1 && !modifiers ? key.toLower() : key);
    return combo.join("+") +
           (hold ? QString(" for %1 ms").arg(hold) : QString());
  }
  case Repeat:
    return QString("%1 times").arg(times);
  case Assign:
    return QString("%1 %2 %3")
        .arg(variables().at(variable), operation ? "+=" : "=")
        .arg(source ? sources().at(source) : QString::number(operand));
  case IfNumber:
    return QString("%1 %2 %3")
        .arg(variables().at(variable), comparisons().at(operation))
        .arg(source ? sources().at(source) : QString::number(operand));
  case Pixel:
    if (!comparePixel)
      return pos;
    [[fallthrough]];
  case ColorWait:
  case IfColor:
    return pos + (kind == IfColor && negate ? " ≠ " : " = ") +
           color.name().toUpper() + QString(" ±%1%").arg(tolerancePct) +
           (kind == Pixel ? " → " + variables().at(variable) : QString());
  case IfText:
    return (negate ? QString("Does not contain") : QString("Contains")) + " “" +
           needle + "”";
  case Text:
    return QString("%1 × %2 px  ·  %3")
        .arg(box.width())
        .arg(box.height())
        .arg(language);
  case TextWait:
    return needle.isEmpty() ? "Set text"
                            : QString("“%1”  ·  %2").arg(needle, language);
  default:
    return {};
  }
}
QString Step::problem() const {
  if (kind < Delay || kind >= KindCount || ms < 0 || ms > 600000 ||
      position < Center || position > Custom || buttonMode < ClickButton ||
      buttonMode > ReleaseButton ||
      hold < 0 || hold > 600000 || modifiers < 0 || modifiers > 15 ||
      timeout < 1 || timeout > 600 || times < 1 || times > 1000 ||
      variable < 0 || variable >= variables().size() || source < 0 ||
      source >= sources().size() || operation < 0 ||
      operation > (kind == IfNumber ? 5 : 1) ||
      (kind == MouseButton && (button < 0 || button >= mouseButtons().size())) ||
      (kind == DragMouse && (button < 0 || button >= dragButtons().size())) ||
      (kind == Scroll && (direction < 0 || direction >= scrollDirections().size())))
    return "Invalid step parameters.";
  if ((kind == Key || keyEvent()) && !key.isEmpty() && !keys().contains(key))
    return "Unknown key.";

  if (kind == MousePath) {
    if (samples.isEmpty())
      return "Record or enter path points.";
    if (relativePath) {
      QPoint last;
      for (const auto &sample : samples) {
        QPoint next = sample.point.toPoint();
        if (qAbs(next.x() - last.x()) > 65535 ||
            qAbs(next.y() - last.y()) > 65535)
          return "Insert a point between offsets larger than 65535.";
        last = next;
      }
    }
  }
  if (kind == TypeText) {
    if (!paste && (typeDelayMs < 0 || typeDelayMs > 600000))
      return "Invalid typing interval.";
    if (content.isEmpty())
      return "Enter text to type.";
    if (content.toUtf8().size() > 4096)
      return "Text exceeds 4096 UTF-8 bytes.";
    if (content.contains(QChar::Null))
      return "Text contains a null character.";
  }
  if (kind == Key && key.isEmpty())
    return "Key hidden by libinput. Click Set key to enter it.";
  int modifier = modifierNames().indexOf(key);
  if (kind == Key && modifier >= 0 && (modifiers & (1 << modifier)))
    return "Remove the modifier already used as the main key.";
  if ((kind == TextWait || kind == IfText) && needle.trimmed().isEmpty())
    return "Enter text to find.";
  return {};
}

bool Sequence::layout(QList<int> &jumps) const {
  jumps.fill(-1, steps.size());
  QList<int> stack;
  for (int i = 0; i < steps.size(); ++i) {
    const auto &s = steps.at(i);
    if (s.opener())
      stack.append(i);
    else if (s.marker()) {
      if (stack.isEmpty())
        return false;
      int from = stack.takeLast();
      if (s.kind == Otherwise) {
        if (!steps.at(from).conditional())
          return false;
        stack.append(i);
      }
      jumps[from] = i;
    }
  }
  return stack.isEmpty();
}
int Sequence::blockSize(int row) const {
  if (row < 0 || row >= steps.size() || steps.at(row).marker())
    return 0;
  if (!steps.at(row).opener())
    return 1;
  QList<int> jumps;
  if (!layout(jumps))
    return 0;
  int end = jumps.at(row);
  if (steps.at(end).kind == Otherwise)
    end = jumps.at(end);
  return end - row + 1;
}
int Sequence::sampleCount(int start, int length) const {
  int count = 0;
  for (int i = start; i < steps.size() && i - start < length; ++i)
    count += steps.at(i).samples.size();
  return count;
}
QString Sequence::problem(int &row) const {
  QList<int> jumps;
  row = 0;
  if (!layout(jumps))
    return "Incomplete blocks.";
  QList<int> loops;
  for (; row < steps.size(); ++row) {
    const auto &s = steps.at(row);
    if (!s.problem().isEmpty())
      return s.problem();
    if (s.kind == Repeat)
      loops.append(jumps.at(row));
    if (!loops.isEmpty() && loops.last() == row)
      loops.removeLast();
    if (s.kind == BreakLoop && loops.isEmpty())
      return "Use Break loop inside Repeat.";
  }
  return {};
}

static const QStringList types = {
    "delay",     "key",        "pixel",          "wait_color", "ocr",
    "wait_text", "if_color",   "if_text",        "repeat",     "break",
    "finish",    "assign",     "if_number",      "else",       "end",
    "type_text", "move_mouse", "mouse_button",   "drag_mouse", "key_down",
    "key_up",    "scroll",     "relative_mouse", "mouse_path", "recording"};
QByteArray Sequence::encode() const {
  QJsonArray a;
  int version = 3;
  for (const auto &s : steps) {
    if (s.kind >= KeyDown || (s.kind == Key && s.key.isEmpty()))
      version = 4;
    QJsonObject o{{"type", types.at(s.kind)},
                  {"ms", s.ms},
                  {"key", s.key},
                  {"position", int(s.position)},
                  {"negate", s.negate},
                  {"times", s.times},
                  {"hold", s.hold},
                  {"modifiers", s.modifiers},
                  {"variable", s.variable},
                  {"operand", s.operand},
                  {"source", s.source},
                  {"operation", s.operation},
                  {"x", s.box.x()},
                  {"y", s.box.y()},
                  {"width", s.box.width()},
                  {"height", s.box.height()},
                  {"color", s.color.name()},
                  {"tolerancePercent", s.tolerancePct},
                  {"comparePixel", s.comparePixel},
                  {"language", s.language},
                  {"text", s.needle},
                  {"timeout", s.timeout}};
    if (s.kind == RecordingFolder) {
      o["name"] = s.content;
      o["expanded"] = s.expanded;
    }
    if (s.kind == TypeText) {
      o["content"] = s.content;
      o["paste"] = s.paste;
      if (!s.paste)
        o["typeDelayMs"] = s.typeDelayMs;
    }
    if (s.kind == MousePath) {
      QJsonArray samples;
      for (const auto &point : s.samples)
        samples.append(QJsonArray{point.at, point.point.x(), point.point.y()});
      o["samples"] = samples;
      o["relative"] = s.relativePath;
    }
    if (s.kind == Scroll)
      o["direction"] = s.direction;
    if (s.kind == DragMouse || s.kind == MouseButton)
      o["button"] = s.button;
    if (s.kind == MouseButton)
      o["buttonMode"] = int(s.buttonMode);
    if (s.kind == DragMouse) {
      o["ax"] = s.from.x();
      o["ay"] = s.from.y();
    }
    if (s.kind == RelativeMouse)
      o["timed"] = true;
    if (s.hasPath() || s.kind == RelativeMouse) {
      o["bx"] = s.to.x();
      o["by"] = s.to.y();
    }
    a.append(o);
  }
  return QJsonDocument(QJsonObject{{"version", version},
                                   {"repeats", repeats},
                                   {"steps", a}})
      .toJson(sampleCount() ? QJsonDocument::Compact : QJsonDocument::Indented);
}
QString Sequence::save(const QString &path) const {
  QSaveFile file(path);
  auto data = encode();
  if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() ||
      !file.commit())
    return file.errorString();
  return {};
}
QString Sequence::load(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    return file.errorString();
  if (!decode(file.readAll()))
    return "Invalid or incompatible sequence.";
  return {};
}
bool Sequence::decode(const QByteArray &data) {
  auto root = QJsonDocument::fromJson(data).object();
  Sequence tmp;
  tmp.repeats = root["repeats"].toInt();
  auto a = root["steps"].toArray();
  int version = root["version"].toInt();
  if ((version < 1 || version > 4) || tmp.repeats < 1 || tmp.repeats > 1000 ||
      !root["steps"].isArray())
    return false;
  int sampleCount = 0;
  for (auto v : a) {
    auto o = v.toObject();
    int k = types.indexOf(o["type"].toString());
    if (k < 0 || (version == 1 && k > TextWait) ||
        (version < 3 && k >= TypeText) || (version < 4 && k >= KeyDown))
      return false;
    Step s;
    s.kind = Kind(k);
    if (s.kind == RecordingFolder) {
      s.content = o["name"].toString();
      if (!o["name"].isString() || s.content.size() > 80)
        return false;
      s.expanded = o["expanded"].toBool(true);
    }
    if (s.kind == Scroll) {
      s.direction = o["direction"].toInt(-1);
      if (s.direction < 0 || s.direction >= scrollDirections().size())
        return false;
    }
    s.key = o["key"].toString();
    static const QMap<QString, QString> legacyKeys = {{"Espaço","Space"}, {"Cima","Up"}, {"Baixo","Down"}, {"Esquerda","Left"}, {"Direita","Right"}, {"Ctrl direito","Right Ctrl"}, {"Alt direito","Right Alt"}, {"Shift direito","Right Shift"}, {"Meta direita","Right Meta"}, {"Enter numérico","Numpad Enter"}};
    s.key = legacyKeys.value(s.key, s.key);
    if (s.key.startsWith("Tecla "))
      s.key.replace(0, 6, "Key ");
    s.ms = o["ms"].toInt(-1);
    if (s.kind == DragMouse || s.kind == MouseButton) {
      s.button = o["button"].toInt(-1);
      const auto &options =
          s.kind == DragMouse ? dragButtons() : mouseButtons();
      if (s.button < 0 || s.button >= options.size())
        return false;
    }
    if (s.kind == MouseButton) {
      int mode = o["buttonMode"].toInt(-1);
      if (mode < 0 || mode >= buttonModes().size())
        return false;
      s.buttonMode = ButtonMode(mode);
    }
    if (s.kind == MousePath) {
      auto samples = o["samples"].toArray();
      if (!o["relative"].isBool() || !o["samples"].isArray() ||
          samples.size() > MaxMotionSamples - sampleCount)
        return false;
      s.relativePath = o["relative"].toBool();
      sampleCount += samples.size();
      int last = 0;
      for (const auto &value : samples) {
        const auto point = value.toArray();
        if (point.size() != 3)
          return false;
        int at = point[0].toInt(-1);
        double dx = point[1].toDouble(65536), dy = point[2].toDouble(65536);
        if (at < last || at > 600000 || qAbs(dx) > 65535 || qAbs(dy) > 65535 ||
            (!s.relativePath && (dx < 0 || dy < 0)))
          return false;
        s.samples.append({at, {dx, dy}});
        last = at;
      }
    }
    if (s.kind == RelativeMouse) {
      // Older relative actions stored an unused 1000 ms default.
      if (!o["timed"].toBool())
        s.ms = 0;
      s.to = {o["bx"].toInt(65536), o["by"].toInt(65536)};
      if (!QRect(-65535, -65535, 131071, 131071).contains(s.to))
        return false;
    }
    if (s.hasPath()) {
      auto readPoint = [&](const char *x, const char *y, QPoint &point) {
        point = {o[x].toInt(-1), o[y].toInt(-1)};
        return QRect(0, 0, 65536, 65536).contains(point);
      };
      // Old move_mouse records also had A. Only drags use that point.
      if (!readPoint("bx", "by", s.to) ||
          (s.kind == DragMouse && !readPoint("ax", "ay", s.from)))
        return false;
    }
    if (s.kind == TypeText) {
      if (!o["content"].isString() || !o["paste"].isBool())
        return false;
      s.content = o["content"].toString();
      s.paste = o["paste"].toBool();
      if (o.contains("typeDelayMs")) {
        s.typeDelayMs = o["typeDelayMs"].toInt(-1);
        if (s.typeDelayMs < 0 || s.typeDelayMs > 600000)
          return false;
      }
      if (s.content.contains(QChar::Null) || s.content.toUtf8().size() > 4096)
        return false;
    }
    if (version == 1) {
      if (!o["center"].isBool())
        return false;
      s.position = o["center"].toBool() ? Center : Custom;
    } else {
      int pos = o["position"].toInt(-1);
      s.times = o["times"].toInt();
      s.hold = o["hold"].toInt(-1);
      s.modifiers = o["modifiers"].toInt(-1);
      s.variable = o["variable"].toInt(-1);
      s.operation = o["operation"].toInt(-1);
      s.source = o["source"].toInt(-1);
      if (s.source < 0 || s.source >= sources().size())
        return false;
      s.operand = o["operand"].toInt(1000001);
      if (pos < 0 || pos > Custom || !o["negate"].isBool() || s.times < 1 ||
          s.times > 1000 || s.hold < 0 || s.hold > 600000 || s.modifiers < 0 ||
          s.modifiers > 15 || s.variable < 0 ||
          s.variable >= variables().size() || s.operation < 0 ||
          s.operation > (s.kind == IfNumber ? 5 : 1) || s.operand < -1000000 ||
          s.operand > 1000000)
        return false;
      s.negate = o["negate"].toBool();
      s.position = Position(pos);
    }
    s.color = QColor(o["color"].toString());
    s.language = o["language"].toString();
    s.needle = o["text"].toString();
    s.timeout = o["timeout"].toInt();
    if (version < 3) {
      int raw = o["tolerance"].toInt(-1);
      if (raw < 0 || raw > 255)
        return false;
      // Round up to two decimals to keep exactly the same RGB cutoff.
      s.tolerancePct = ((raw * 10000 + 254) / 255) / 100.0;
    } else {
      s.tolerancePct = o["tolerancePercent"].toDouble(-1);
      if (s.tolerancePct < 0 || s.tolerancePct > 100 ||
          !o["comparePixel"].isBool())
        return false;
      s.comparePixel = o["comparePixel"].toBool();
    }
    int x = o["x"].toInt(-1), y = o["y"].toInt(-1), w = o["width"].toInt(),
        h = o["height"].toInt();
    const bool pending =
        version == 4 && s.kind == Key && o["key"].isString() && s.key.isEmpty();
    if ((!pending && !keys().contains(s.key)) ||
        s.ms < (s.hasPath() || s.kind == RelativeMouse || s.kind == MousePath ? 0 : 1) || s.ms > 600000 ||
        !s.color.isValid() || s.timeout < 1 || s.timeout > 600 || x < 0 ||
        x > 65535 || y < 0 || y > 65535 || w < 1 || w > 65536 || h < 1 ||
        h > 65536 ||
        (s.language != "por" && s.language != "eng" &&
         s.language != "por+eng") ||
        s.needle.size() > 200 || !o["text"].isString())
      return false;
    s.box = QRect(x, y, w, h);
    tmp.steps.append(s);
  }
  QList<int> jumps;
  if (!tmp.layout(jumps))
    return false;
  *this = tmp;
  return true;
}

ct_status Frame::grab(const QString &path) {
  return path.isEmpty() ? ct_capture(&value, CTASK_SCREEN_AUTO)
                        : ct_load(&value, QFile::encodeName(path).constData());
}
QImage Frame::image() const {
  return QImage(reinterpret_cast<const uchar *>(value.pixels), value.width,
                value.height, QImage::Format_RGBA8888)
      .copy();
}
static int cancelled(void *user) {
  return static_cast<Runner *>(user)->isInterruptionRequested();
}
bool Runner::pause(int ms) {
  auto status = ct_delay(qMax(0, ms), cancelled, this);
  if (status && status != CTASK_CANCELLED)
    failure = errorMessage(status);
  return !status;
}
void Runner::run() {
  failure.clear();
  const bool simulate = simulation;
  int invalid;
  failure = sequence.problem(invalid);
  if (!failure.isEmpty())
    return;
  QList<int> jumps;
  sequence.layout(jumps);
  struct Loop {
    int start, end, remaining;
  };
  QList<Loop> loops;
  QList<qint64> values(variables().size(), 0);
  QColor lastPixel;
  QString lastText;
  int executed = 0;
  for (int i = simulate ? 0 : countdown; i > 0; i--) {
    emit message(
        QString("Starting in %1 s. Focus the target window.").arg(i));
    if (!pause(1000))
      return;
  }
  Frame frame;
  std::unique_ptr<ct_ocr, decltype(&ct_ocr_close)> ocr(nullptr, ct_ocr_close);
  QString lang;
  for (int cycle = 1; cycle <= sequence.repeats; ++cycle) {
    if (!failure.isEmpty())
      return;
    QList<int> held, heldKeys;
    auto keyEvent = [&](int code, ct_action action) {
      if (action == CTASK_DOWN)
        heldKeys.prepend(code);
      auto status =
          simulate ? CTASK_OK : ct_key(CTASK_INPUT_AUTO, code, action);
      if (status == CTASK_OK && action == CTASK_UP)
        heldKeys.removeAll(code);
      if (status)
        failure = "Keyboard: " + errorMessage(status);
      return status;
    };
    auto mouse = [&](int button, ct_action action) {
      if (action == CTASK_DOWN)
        held.prepend(button);
      auto status = simulate ? CTASK_OK
                             : ct_mouse_button(CTASK_INPUT_AUTO,
                                               BTN_LEFT + button, action);
      if (!status && action == CTASK_UP)
        held.removeAll(button);
      if (status)
        failure = "Mouse: " + errorMessage(status);
      return status;
    };
    auto cleanup = qScopeGuard([&] {
      for (int code : QList<int>(heldKeys)) {
        if (keyEvent(code, CTASK_UP))
          emit message("Failed to release key " + keys().key(code));
        else
          emit message("Automatic release: " + keys().key(code));
      }
      for (int button : QList<int>(held)) {
        if (mouse(button, CTASK_UP))
          emit message("Failed to release button " + mouseButtons().at(button));
        else
          emit message("Automatic release: " + mouseButtons().at(button));
      }
    });
    for (int i = 0; i < sequence.steps.size(); i++) {
      if (isInterruptionRequested())
        return;
      const auto &s = sequence.steps.at(i);
      if (!loops.isEmpty() && ++executed > 100000) {
        failure = "Loop execution limit of 100,000 steps reached.";
        return;
      }
      emit progress(i, cycle);
      if (s.kind == RecordingFolder)
        continue;
      if (s.kind == Finish) {
        emit message("Finished by sequence.");
        return;
      }
      if (s.kind == Repeat) {
        loops.append({i, jumps.at(i), s.times});
        continue;
      }
      if (s.kind == BreakLoop) {
        i = loops.takeLast().end;
        continue;
      }
      if (s.kind == EndBlock) {
        if (!loops.isEmpty() && loops.last().end == i) {
          if (--loops.last().remaining)
            i = loops.last().start;
          else
            loops.removeLast();
        }
        continue;
      }
      if (s.kind == Otherwise) {
        i = jumps.at(i);
        continue;
      }
      auto branch = [&](bool result) {
        emit message(QString("Step %1 (%2): %3")
                         .arg(i + 1)
                         .arg(s.detail(), result ? "true" : "false"));
        if (!result)
          i = jumps.at(i);
      };
      if (s.kind == Assign || s.kind == IfNumber) {
        qint64 n = s.operand;
        if (s.source >= 5)
          n = values.at(s.source - 5);
        else if (s.source == 4) {
          bool ok;
          n = lastText.toInt(&ok);
          if (!ok) {
            failure =
                QString("Step %1 requires an integer in the last OCR result.")
                    .arg(i + 1);
            return;
          }
        } else if (s.source) {
          if (!lastPixel.isValid()) {
            failure =
                QString("Step %1 requires reading a pixel before using its channels.")
                    .arg(i + 1);
            return;
          }
          const int rgb[] = {lastPixel.red(), lastPixel.green(),
                             lastPixel.blue()};
          n = rgb[s.source - 1];
        }
        auto &v = values[s.variable];
        if (s.kind == Assign) {
          qint64 next = (s.operation ? v : 0) + n;
          if (qAbs(next) > 1000000000000LL) {
            failure = "Variable outside the range of ±1 trillion.";
            return;
          }
          v = next;
          emit variableSet(variables().at(s.variable), v);
          emit message(
              QString("%1 = %2").arg(variables().at(s.variable)).arg(v));
        } else {
          const bool results[] = {v == n, v != n,  (v < n),
                                  v <= n, (v > n), v >= n};
          branch(results[s.operation]);
        }
        continue;
      }
      if (s.kind == Delay) {
        emit message("Pause for " + s.detail());
        if (!simulate && !pause(s.ms))
          return;
        continue;
      }
      if ((s.holdsDuringDrag() ||
           (s.kind == MouseButton && s.buttonMode != ReleaseButton)) &&
          held.contains(s.button)) {
        failure = "Button " + mouseButtons().at(s.button) +
                  " is already held. Release it before using it again.";
        return;
      }
      if (s.kind == MouseButton) {
        emit message((simulate ? "Simulation: " : "") + title(s.kind) + " · " +
                     s.detail());
        if (s.buttonMode == ClickButton) {
          if (mouse(s.button, CTASK_TAP))
            return;
        } else if (s.buttonMode == ReleaseButton) {
          if (mouse(s.button, CTASK_UP))
            return;
        } else {
          if (mouse(s.button, CTASK_DOWN))
            return;
          if (s.buttonMode == HoldButton) {
            if (!simulate && !pause(s.ms))
              return;
            if (mouse(s.button, CTASK_UP))
              return;
          }
        }
        continue;
      }
      if (s.kind == TypeText || s.hasPath()) {
        if (!simulate) {
          ct_status status;
          if (s.holdsDuringDrag()) {
            status = ct_drag_mouse_interruptible(
                CTASK_INPUT_AUTO, BTN_LEFT + s.button, s.from.x(), s.from.y(),
                s.to.x(), s.to.y(), s.ms, cancelled, this);
          } else if (s.kind == MoveMouse) {
            status = ct_move_to_interruptible(CTASK_INPUT_AUTO, s.to.x(),
                                              s.to.y(), s.ms, cancelled, this);
          } else if (s.kind == DragMouse) {
            status = ct_move_mouse_interruptible(CTASK_INPUT_AUTO, s.from.x(),
                                                 s.from.y(), s.to.x(), s.to.y(),
                                                 s.ms, cancelled, this);
          } else {
            QByteArray text = s.content.toUtf8();
            status = s.paste ? ct_paste_text(CTASK_INPUT_AUTO, text.constData())
                             : ct_type_text_with_delay_interruptible(
                                   CTASK_INPUT_AUTO, text.constData(),
                                   s.typeDelayMs, cancelled, this);
          }
          if (status == CTASK_CANCELLED)
            return;
          if (status == CTASK_POSITION && s.kind == MoveMouse && s.ms) {
            failure = "Cannot confirm pointer position. Use 0 ms for instant movement.";
            return;
          }
          if (status) {
            failure = title(s.kind) +
                      (s.hasPath() ? " " + s.detail() : QString()) + ": " +
                      errorMessage(status);
            return;
          }
        }
        emit message((simulate ? "Simulation: " : "") + title(s.kind) + " · " +
                     s.detail());
        if (!simulate && s.paste && !pause(150))
          return;
        continue;
      }
      if (s.kind == MousePath) {
        emit message((simulate ? "Simulation: " : "") + title(s.kind) + " · " +
                     s.detail());
        if (simulate)
          continue;
        QList<ct_sample> path;
        path.reserve(s.samples.size());
        for (const auto &sample : s.samples) {
          auto p = sample.point.toPoint();
          path.append({sample.at, p.x(), p.y()});
        }
        auto status = ct_mouse_path(CTASK_INPUT_AUTO, path.constData(),
                                    path.size(), s.relativePath, s.ms, cancelled, this);
        if (status) {
          if (status != CTASK_CANCELLED)
            failure = "Path: " + errorMessage(status);
          return;
        }
        continue;
      }
      if (s.kind == RelativeMouse) {
        if (!simulate) {
          QElapsedTimer clock;
          clock.start();
          QPoint previous;
          const int frames = qMax(1, (s.ms + 15) / 16);
          for (int frame = 1; frame <= frames; ++frame) {
            if (!pause(int(qint64(s.ms) * frame / frames - clock.elapsed())))
              return;
            const QPoint next = s.to * (double(frame) / frames);
            const QPoint delta = next - previous;
            previous = next;
            if (delta.isNull())
              continue;
            auto status = ct_move_by(CTASK_INPUT_AUTO, delta.x(), delta.y());
            if (status) {
              failure = "Offset: " + errorMessage(status);
              return;
            }
          }
        }
        emit message((simulate ? "Simulation: " : "") + title(s.kind) + " · " +
                     s.detail());
        continue;
      }
      if (s.kind == Scroll) {
        auto status = simulate ? CTASK_OK
                               : ct_scroll(CTASK_INPUT_AUTO, s.direction >= 2,
                                           s.direction % 2 ? -1 : 1);
        if (status) {
          failure = "Scroll: " + errorMessage(status);
          return;
        }
        emit message((simulate ? "Simulation: " : "") + title(s.kind) + " · " +
                     s.detail());
        continue;
      }
      if (s.keyEvent()) {
        int code = keys().value(s.key);
        if (s.kind == KeyDown && heldKeys.contains(code)) {
          failure = "Key " + s.key + " is already held.";
          return;
        }
        if (keyEvent(code, s.kind == KeyDown ? CTASK_DOWN : CTASK_UP))
          return;
        emit message((simulate ? "Simulation: " : "") + title(s.kind) + " · " +
                     s.key);
        continue;
      }
      if (s.kind == Key) {
        if (heldKeys.contains(keys().value(s.key))) {
          failure = "Release key " + s.key + " before using it again.";
          return;
        }
        if (!simulate) {
          unsigned mods[4];
          size_t count = 0;
          for (int bit = 0; bit < 4; ++bit) {
            int code = keys().value(modifierNames().at(bit));
            if ((s.modifiers & (1 << bit)) && !heldKeys.contains(code))
              mods[count++] = code;
          }
          auto status = ct_key_combo(CTASK_INPUT_AUTO, keys().value(s.key),
                                     mods, count, s.hold, cancelled, this);
          if (status == CTASK_CANCELLED)
            return;
          if (status) {
            failure = "Keyboard: " + errorMessage(status);
            return;
          }
        }
        emit message((simulate ? "Simulated key: " : "Sent key: ") +
                     s.detail());
        if (!pause(simulate ? 1 : 60))
          return;
        continue;
      }
      QElapsedTimer timer;
      timer.start();
      bool first = true;
      for (;;) {
        if (isInterruptionRequested())
          return;
        if (!simulate || !frame.value.pixels) {
          auto status = frame.grab(png);
          if (status) {
            failure = "Capture: " + errorMessage(status);
            return;
          }
        }
        if (isInterruptionRequested())
          return;
        bool match;
        QString observation;
        if (!s.region()) {
          auto point = s.pixel({frame.value.width, frame.value.height});
          int x = point.x(), y = point.y();
          ct_pixel p;
          auto status = ct_get_pixel(&frame.value, x, y, &p);
          if (status) {
            failure = errorMessage(status);
            return;
          }
          QColor c(p.r, p.g, p.b);
          lastPixel = c;
          observation = QString("Pixel (%1, %2) = %3  ·  RGB (%4, %5, %6)")
                            .arg(x)
                            .arg(y)
                            .arg(c.name().toUpper())
                            .arg(p.r)
                            .arg(p.g)
                            .arg(p.b);
          const ct_pixel expected = {quint8(s.color.red()),
                                     quint8(s.color.green()),
                                     quint8(s.color.blue()), 255};
          match = ct_color_matches(p, expected, s.tolerancePct);
          if (s.kind == Pixel) {
            if (s.comparePixel) {
              values[s.variable] = match ? 1 : 0;
              emit variableSet(variables().at(s.variable), values[s.variable]);
              observation +=
                  QString(" · %1 · %2 = %3")
                      .arg(match ? "Color matched" : "Color differs",
                           variables().at(s.variable))
                      .arg(values.at(s.variable));
            }
            // A read always completes; only a wait retries on a mismatch.
            match = true;
          }
        } else {
          if (lang != s.language) {
            ct_ocr *raw = nullptr;
            auto status = ct_ocr_open(&raw, s.language.toLatin1().constData());
            if (status) {
              failure = errorMessage(status);
              return;
            }
            ocr.reset(raw);
            lang = s.language;
          }
          char *raw = nullptr;
          auto status = ct_read_text(ocr.get(), &frame.value,
              {s.box.x(), s.box.y(), s.box.width(), s.box.height()}, &raw);
          if (status) {
            failure = errorMessage(status);
            return;
          }
          QString text = QString::fromUtf8(raw).simplified();
          ct_free_text(raw);
          lastText = text;
          observation = "OCR: " + (text.isEmpty() ? QString("(no text)")
                                                  : text.left(2048));
          match = s.kind == Text ||
                  text.contains(s.needle.simplified(), Qt::CaseInsensitive);
        }
        if (first || match) {
          if (s.region())
            emit textRead(lastText);
          else {
            const auto point = s.pixel({frame.value.width, frame.value.height});
            emit pixelRead(point.x(), point.y(), lastPixel);
          }
          emit message(observation);
        }
        if (s.conditional()) {
          branch(match != s.negate);
          break;
        }
        if (match)
          break;
        if (simulate) {
          failure = "Condition not met in PNG.";
          return;
        }
        if (first)
          emit message("Waiting for " + s.detail());
        first = false;
        int remaining = s.timeout * 1000 - int(timer.elapsed());
        if (remaining <= 0) {
          failure = "Timed out waiting for condition.";
          return;
        }
        if (!pause(qMin(350, remaining)))
          return;
        if (timer.elapsed() >= s.timeout * 1000) {
          failure = "Timed out waiting for condition.";
          return;
        }
      }
    }
  }
}

// KWin addresses the logical desktop. Spectacle can return a higher
// resolution image. Only pointer steps need this conversion, not OCR or RGB.
QPoint desktopPoint(QPoint p, QSize pixels, QRect desktop) {
  if (pixels.isEmpty() || desktop.isEmpty()) return {};
  auto scale = [](int v, int input, int output) {
    return qBound(0, int((2LL * v + 1) * output / (2LL * input)), output - 1);
  };
  return desktop.topLeft() +
         QPoint(scale(p.x(), pixels.width(), desktop.width()),
                scale(p.y(), pixels.height(), desktop.height()));
}

bool Step::onDesktop() const {
  return !hasPath() || !QGuiApplication::platformName().startsWith("wayland") ||
    (QGuiApplication::screenAt(to) &&
     (kind != DragMouse || (!ms && !holdsDuringDrag()) || QGuiApplication::screenAt(from)));
}
QRect Step::desktopBounds(QSize pixels, bool file) const {
  QRect desktop(QPoint(), pixels);
  if (hasPath() && QGuiApplication::platformName().startsWith("wayland")) {
    auto screen = QGuiApplication::primaryScreen();
    const auto logical = screen->virtualGeometry();
    if (!file || pixels == logical.size() * screen->devicePixelRatio())
      desktop = logical;
  }
  return desktop;
}

QColor Frame::colorAt(const QImage &image, QPoint point) {
  return image.valid(point) ? image.pixelColor(point) : QColor();
}
