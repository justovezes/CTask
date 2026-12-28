#include "engine.h"
#include <QRegularExpression>

// Consume fixed-arity arguments before recognizing separators, so literal
// text (even "--then") is never interpreted as another action.
namespace {
struct Arguments {
  QStringList args;
  QString take() {
    if (args.isEmpty())
      throw QString("Missing argument");
    return args.takeFirst();
  }
  bool eat(QString token) {
    if (args.isEmpty() || args.first() != token)
      return false;
    args.removeFirst();
    return true;
  }
  int number(int min = 0, int max = 65535) {
    bool ok;
    int n = take().toInt(&ok);
    if (!ok || n < min || n > max)
      throw QString("Expected integer in [%1,%2]").arg(min).arg(max);
    return n;
  }
  int duration(int min = 0) { return number(min, 600000); }
  int option(QStringList choices) {
    auto token = take();
    for (int i = 0; i < choices.size(); i++)
      if (!choices[i].compare(token, Qt::CaseInsensitive))
        return i;
    throw QString("Expected %1").arg(choices.join("|"));
  }
  QPoint point(bool relative = false) {
    int min = relative ? -65535 : 0;
    int y = number(min);
    return {number(min), y};
  }
  void pixel(Step &s) {
    if (eat("at"))
      s.position = Position(option(
          {"center", "topleft", "topright", "bottomleft", "bottomright"}));
    else {
      s.position = Custom;
      s.box.moveTopLeft(point());
    }
  }
  void color(Step &s) {
    auto hex = take();
    if (!QRegularExpression("^#?[0-9a-fA-F]{6}$").match(hex).hasMatch())
      throw QString("Expected RRGGBB");
    s.color = QColor("#" + hex.right(6));
    bool ok;
    s.tolerancePct = take().toDouble(&ok);
    if (!ok || !(s.tolerancePct >= 0 && s.tolerancePct <= 100))
      throw QString("Expected tolerance 0..100");
  }
  Step step() {
    auto cmd = take();
    Step s;
    if (cmd == "delay")
      s.ms = duration(1);
    else if (cmd == "movemouse" || cmd == "moveby" || cmd == "dragmouse") {
      s.kind = cmd == "movemouse" ? MoveMouse
               : cmd == "moveby"  ? RelativeMouse
                                  : DragMouse;
      if (s.kind == DragMouse)
        s.from = point();
      s.to = point(s.kind == RelativeMouse);
      s.ms = duration();
      if (s.kind == DragMouse)
        s.button =
            option({"left", "right", "middle", "side1", "side2", "none"});
    } else if (cmd == "mousepath") {
      s.kind = MousePath;
      s.relativePath = option({"absolute", "relative"});
      s.ms = duration();
      do {
        int at = duration();
        s.samples.append({at, point(s.relativePath)});
      } while (!args.isEmpty() && args.first() != "--then");
    } else if (cmd == "click" || cmd == "hold" || cmd == "mousedown" ||
               cmd == "mouseup") {
      s.kind = MouseButton;
      s.button = option({"left", "right", "middle", "side1", "side2"});
      s.buttonMode = cmd == "click"       ? ClickButton
                     : cmd == "hold"      ? HoldButton
                     : cmd == "mousedown" ? PressButton
                                          : ReleaseButton;
      if (s.buttonMode == HoldButton)
        s.ms = duration(1);
    } else if (cmd == "scroll") {
      s.kind = Scroll;
      s.direction = option(scrollDirections());
    } else if (cmd == "type" || cmd == "paste") {
      s.kind = TypeText;
      s.paste = cmd == "paste";
      s.content = take();
      if (!s.paste && eat("--delay"))
        s.typeDelayMs = duration();
    } else if (cmd == "key" || cmd == "keydown" || cmd == "keyup") {
      s.kind = cmd == "key" ? Key : cmd == "keydown" ? KeyDown : KeyUp;
      auto names = keys().keys();
      s.key = names.at(option(names));
      if (s.kind == Key) {
        if (eat("--hold"))
          s.hold = duration();
        while (eat("--with"))
          s.modifiers |= 1 << option(modifierNames());
      }
    } else if (cmd == "pixel" || cmd == "waitcolor" || cmd == "ifcolor") {
      s.kind = cmd == "pixel"       ? Pixel
               : cmd == "waitcolor" ? ColorWait
                                    : IfColor;
      pixel(s);
      if (s.kind == Pixel && eat("--compare")) {
        s.comparePixel = true;
        color(s);
        s.variable = option(variables());
      }
      if (s.kind != Pixel)
        color(s);
      if (s.kind == ColorWait)
        s.timeout = number(1, 600);
    } else if (cmd == "ocr" || cmd == "waittext" || cmd == "iftext") {
      s.kind = cmd == "ocr" ? Text : cmd == "waittext" ? TextWait : IfText;
      auto origin = point();
      int h = number(1, 65536);
      s.box = QRect(origin, QSize(number(1, 65536), h));
      s.language = take();
      if (s.kind != Text)
        s.needle = take();
      if (s.kind == TextWait)
        s.timeout = number(1, 600);
    } else if (cmd == "set" || cmd == "add" || cmd == "ifnumber") {
      s.kind = cmd == "ifnumber" ? IfNumber : Assign;
      s.variable = option(variables());
      s.operation = s.kind == IfNumber
                        ? option({"eq", "ne", "lt", "le", "gt", "ge"})
                        : int(cmd == "add");
      if (eat("from"))
        s.source = 1 + option(QStringList{"red", "green", "blue", "ocr"} +
                              variables());
      else
        s.operand = number(-1000000, 1000000);
    } else if (cmd == "repeat") {
      s.kind = Repeat;
      s.times = number(1, 1000);
    } else if (cmd == "break")
      s.kind = BreakLoop;
    else if (cmd == "finish")
      s.kind = Finish;
    else if (cmd == "else")
      s.kind = Otherwise;
    else if (cmd == "end")
      s.kind = EndBlock;
    else if (cmd == "folder") {
      s.kind = RecordingFolder;
      s.content = take();
    } else
      throw QString("Unknown command: ") + cmd;
    if (s.kind == IfText || s.kind == IfColor)
      s.negate = eat("--not");
    return s;
  }
};
} // namespace
QString Sequence::parseCommands(QStringList arguments) {
  Arguments input{arguments};
  Sequence parsed;
  try {
    do {
      parsed.steps.append(input.step());
    } while (input.eat("--then"));
    if (!input.args.isEmpty())
      return "Unexpected argument: " + input.args.first();
  } catch (const QString &reason) {
    return QString("Step %1: ").arg(parsed.steps.size() + 1) + reason;
  }
  // Use the same constraints as imported Studio documents.
  Sequence checked;
  if (!checked.decode(parsed.encode()))
    return "Invalid parameters or block structure";
  int row;
  auto error = checked.problem(row);
  if (error.isEmpty())
    *this = checked;
  return error;
}
