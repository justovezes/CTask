#pragma once
#include "engine.h"
#include <QElapsedTimer>
#include <QProcess>
#include <QTimer>
#include <functional>

// Converts the libinput stream into editor steps.
// No stream data is written to disk.
class Recording {
public:
  Recording(int capacity, int stopCode, bool timing, bool precise);
  bool feed(const QString &line, const std::function<QPoint()> &pointer);
  QList<Step> finish();
  bool cursorSample(QPoint point, int ms);
  int count() const { return steps.size(); }
  int missing = 0;
  bool full = false;
  bool relative = false;
  void setOrigin(QPoint point) { origin = point; }
  int remainingSamples = MaxMotionSamples;
  int samples = 0;
  int interval = 0;
  bool pathOnly = false;

private:
  int capacity, stopCode;
  bool timing, precise;
  int last = -1, pathStart = 0, lastKept = 0;
  bool provisional = false;
  QPointF accumulated;
  QPoint origin{-1, -1};
  QPoint position{-1, -1};
  QPointF delta, wheel;
  QList<Step> steps;
  QList<int> held;
  bool append(Step step, int ms, int change = 0);
  bool transition(int code, bool down, int ms);
  bool move(int ms, const std::function<QPoint()> &pointer);
};

class Recorder : public QObject {
  Q_OBJECT
public:
  Recorder(int capacity, int stopCode, bool timing, bool precise,
           QObject *parent);
  void start();
  void stop(QString error = {});
  Recording recording;
  bool keyboardAvailable() const { return keyboard; }
  bool pointerAvailable() const { return pointer; }
  bool cursorMode() const { return polling; }
  void startCursor();
  bool canAuthorize() const {
    return denied && !authorized && !recording.pathOnly;
  }
  static bool hasPolkitReader();
  void requestAuthorization();
signals:
  void ready();
  void unavailable(QString reason);
  void ended(QString error);

private:
  QProcess source;
  QTimer limit;
  bool active = false, started = false, preciseMode;
  bool keyboard = false, pointer = false, polling = false;
  bool denied = false, noSeat = false, authorized = false;
  QTimer sampleTimer, queryTimeout;
  QProcess cursorTool;
  QElapsedTimer clock;
  void consume();
  void diagnostic();
  void initFailed(QString message = {});
  void begin();
  void closeSource();
  void readPosition();
  void acceptPosition(QPoint pos);
};

class QKeyEvent;
struct KeyCapture {
  enum Result { Pending, Unknown, Complete };
  Result feed(const QKeyEvent *e);
  QString key;
  int modifiers = 0;
private:
  int pendingModifier = 0;
};
