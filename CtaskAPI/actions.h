#pragma once
#include "runtime/engine.h"

// Typed constructors for Studio steps. Coordinates use Qt's (x,y) order.
// Validate externally supplied values through Sequence::parseCommands or
// decode.
namespace ctask {
enum class Button { Left, Right, Middle, Side1, Side2, None };
enum class Direction { Up, Down, Right, Left };
enum class Compare { Equal, Different, Less, LessEqual, Greater, GreaterEqual };
enum class Variable { A, B, C, D, E, F, G, H };
enum class Source { Constant, Red, Green, Blue, OCR, A, B, C, D, E, F, G, H };
struct Value {
  Source source;
  int number;
  Value(int n) : source(Source::Constant), number(n) {}
  Value(Source src) : source(src), number(0) {}
};
inline Step delay(int ms) {
  Step s{Delay};
  s.ms = ms;
  return s;
}
inline Step key(QString name, int hold = 0, int modifiers = 0) {
  Step s{Key};
  s.key = name;
  s.hold = hold;
  s.modifiers = modifiers;
  return s;
}
inline Step keyDown(QString name) {
  Step s = key(name);
  s.kind = KeyDown;
  return s;
}
inline Step keyUp(QString name) {
  Step s = key(name);
  s.kind = KeyUp;
  return s;
}
inline Step typeText(QString text, bool paste = false) {
  Step s{TypeText};
  s.content = text;
  s.paste = paste;
  return s;
}
inline Step moveMouse(QPoint to, int ms = 0) {
  Step s{MoveMouse};
  s.to = to;
  s.ms = ms;
  return s;
}
inline Step moveBy(QPoint offset, int ms = 0) {
  auto s = moveMouse(offset, ms);
  s.kind = RelativeMouse;
  return s;
}
inline Step dragMouse(QPoint from, QPoint to, int ms,
                      Button button = Button::Left) {
  auto s = moveMouse(to, ms);
  s.kind = DragMouse;
  s.from = from;
  s.button = int(button);
  return s;
}
inline Step mouseButton(Button button, ButtonMode mode = ClickButton,
                        int ms = 1000) {
  Step s{MouseButton};
  s.button = int(button);
  s.buttonMode = mode;
  s.ms = ms;
  return s;
}
inline Step scroll(Direction direction) {
  Step s{Scroll};
  s.direction = int(direction);
  return s;
}
inline Step mousePath(QList<MotionSample> samples, int ms, bool relative) {
  Step s{MousePath};
  s.samples = samples;
  s.ms = ms;
  s.relativePath = relative;
  return s;
}
inline Step pixel(QPoint p) {
  Step s{Pixel};
  s.position = Custom;
  s.box.moveTopLeft(p);
  return s;
}
inline Step pixel(Position position) {
  Step s{Pixel};
  s.position = position;
  return s;
}
inline Step comparePixel(QPoint p, QColor color, double tolerance,
                         Variable variable) {
  auto s = pixel(p);
  s.comparePixel = true;
  s.color = color;
  s.tolerancePct = tolerance;
  s.variable = int(variable);
  return s;
}
inline Step ifColor(QPoint p, QColor color, double tolerance = 0,
                    bool negate = false) {
  auto s = pixel(p);
  s.kind = IfColor;
  s.color = color;
  s.tolerancePct = tolerance;
  s.negate = negate;
  return s;
}
inline Step waitColor(QPoint p, QColor color, double tolerance, int seconds) {
  auto s = ifColor(p, color, tolerance);
  s.kind = ColorWait;
  s.timeout = seconds;
  return s;
}
inline Step ocr(QRect box, QString language) {
  Step s{Text};
  s.box = box;
  s.language = language;
  return s;
}
inline Step ifText(QRect box, QString language, QString text,
                   bool negate = false) {
  auto s = ocr(box, language);
  s.kind = IfText;
  s.needle = text;
  s.negate = negate;
  return s;
}
inline Step waitText(QRect box, QString language, QString text, int seconds) {
  auto s = ifText(box, language, text);
  s.kind = TextWait;
  s.timeout = seconds;
  return s;
}
inline Step assign(Variable variable, Value value) {
  Step s{Assign};
  s.variable = int(variable);
  s.source = int(value.source);
  s.operand = value.number;
  return s;
}
inline Step add(Variable variable, Value value) {
  auto s = assign(variable, value);
  s.operation = 1;
  return s;
}
inline Step ifNumber(Variable variable, Compare op, Value value) {
  auto s = assign(variable, value);
  s.kind = IfNumber;
  s.operation = int(op);
  return s;
}
inline Step repeat(int times) {
  Step s{Repeat};
  s.times = times;
  return s;
}
inline Step folder(QString name) {
  Step s{RecordingFolder};
  s.content = name;
  return s;
}
inline Step otherwise() { return Step{Otherwise}; }
inline Step end() { return Step{EndBlock}; }
inline Step breakLoop() { return Step{BreakLoop}; }
inline Step finish() { return Step{Finish}; }
} // namespace ctask
