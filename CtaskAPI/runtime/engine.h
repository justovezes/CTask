#pragma once
#include <QColor>
#include <QImage>
#include <QMap>
#include <QRect>
#include <QThread>
extern "C" {
#include <ctask.h>
}

enum Kind {
  Delay,
  Key,
  Pixel,
  ColorWait,
  Text,
  TextWait,
  IfColor,
  IfText,
  Repeat,
  BreakLoop,
  Finish,
  Assign,
  IfNumber,
  Otherwise,
  EndBlock,
  TypeText,
  MoveMouse,
  MouseButton,
  DragMouse,
  KeyDown,
  KeyUp,
  Scroll,
  RelativeMouse,
  MousePath,
  RecordingFolder,
  KindCount
};
enum ButtonMode { ClickButton, HoldButton, PressButton, ReleaseButton };
const QStringList &scrollDirections();
const QStringList &mouseButtons();
const QStringList &dragButtons();
const QStringList &buttonModes();
enum Position { Center, TopLeft, TopRight, BottomLeft, BottomRight, Custom };
const QStringList &positions();
const QStringList &comparisons();
const QStringList &variables();
const QStringList &sources();
const QStringList &modifierNames();
// Elapsed time from the first sample and position relative to the start or
// desktop.
struct MotionSample {
  int at;
  QPointF point;
};
constexpr int MaxMotionSamples = 300000;
struct Step {
  Kind kind = Delay;
  int ms = 1000;
  QList<MotionSample> samples;
  bool relativePath = true;
  QString key = "Enter";
  QString content;
  bool paste = false;
  int typeDelayMs = CTASK_TYPE_DELAY_MS;
  bool expanded = true;
  int button = 0, direction = 0;
  bool keyEvent() const { return kind == KeyDown || kind == KeyUp; }
  ButtonMode buttonMode = ClickButton;
  bool holdsDuringDrag() const {
    return kind == DragMouse && button < mouseButtons().size();
  }
  bool hasPath() const { return kind == MoveMouse || kind == DragMouse; }
  QPoint from{0, 0}, to{300, 200};
  Position position = Center;
  bool negate = false;
  int times = 2, hold = 0, modifiers = 0;
  int variable = 0, operand = 0, operation = 0, source = 0;
  bool conditional() const {
    return kind == IfColor || kind == IfText || kind == IfNumber;
  }
  bool opener() const { return conditional() || kind == Repeat || kind == RecordingFolder; }
  bool marker() const { return kind == Otherwise || kind == EndBlock; }
  bool region() const {
    return kind == Text || kind == TextWait || kind == IfText;
  }
  bool needsImage() const {
    return region() || kind == Pixel || kind == ColorWait || kind == IfColor;
  }
  bool onDesktop() const;
  QRect desktopBounds(QSize pixels, bool file) const;
  QPoint pixel(QSize size) const;
  QRect box{0, 0, 300, 80};
  QColor color{"#14b8a6"};
  double tolerancePct = 0;
  bool comparePixel = false;
  QString language = "por", needle;
  int timeout = 10;
  QString detail() const;
  QString problem() const;
};
struct Sequence {
  QList<Step> steps;
  int repeats = 1;
  // Each opener points to its alternative or end, each alternative to its end.
  bool layout(QList<int> &jumps) const;
  int blockSize(int row) const;
  int sampleCount(int start = 0, int length = INT_MAX) const;
  QString problem(int &row) const;
  QByteArray encode() const;
  QString save(const QString &path) const;
  QString load(const QString &path);
  bool decode(const QByteArray &data);
  QString parseCommands(QStringList arguments);
};
const QMap<QString, int> &keys();
QString title(Kind kind);
QString errorMessage(ct_status status);

struct Frame {
  ct_frame value{};
  Frame() = default;
  Frame(const Frame &) = delete;
  Frame &operator=(const Frame &) = delete;
  ~Frame() { ct_clear(&value); }
  ct_status grab(const QString &path);
  static QColor colorAt(const QImage &image, QPoint point);
  QImage image() const;
};

class Runner : public QThread {
  Q_OBJECT
public:
  Sequence sequence;
  QString png;
  bool simulation = false;
  int countdown = 3;
  QString failure;
signals:
  void pixelRead(int x, int y, QColor color);
  void textRead(QString text);
  void variableSet(QString name, qint64 value);
  void message(QString data);
  void progress(int index, int cycle);

private:
  void run() override;
  bool pause(int ms);
};

QPoint desktopPoint(QPoint p, QSize pixels, QRect desktop);
