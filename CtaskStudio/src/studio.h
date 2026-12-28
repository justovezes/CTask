#pragma once
#include "engine.h"
#include <QMainWindow>
class StopShortcut;
class QComboBox;
class Recorder;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;
class QLabel;
class QPlainTextEdit;
class QVBoxLayout;

class Studio : public QMainWindow {
public:
  Studio();
  bool checkUi();

protected:
  void changeEvent(QEvent *) override;
  void closeEvent(QCloseEvent *) override;

private:
  Sequence seq;
  QString path;
  bool dirty = false, picking = false, stopping = false;
  Runner runner;
  StopShortcut *playbackStop = nullptr;
  QString stopKey = "F8";
  void setStopKey(QString key);
  Recorder *recorder = nullptr;
  void record(int pathRow = -1);
  void beginRecording(QString trigger, bool timing, bool precise,
                      int interval, int pathRow);
  QTreeWidget *list;
  QList<QTreeWidgetItem *> rows;
  QLabel *state, *empty, *count;
  QWidget *rail, *props, *repeatBox;
  QVBoxLayout *form;
  QSpinBox *repeats, *delay;
  QList<QAction *> editing;
  QAction *up, *down, *copyStep, *remove;
  int currentRow() const;
  void updateActions();
  QAction *recordBtn, *runBtn, *simulateBtn, *stopBtn;
  QPlainTextEdit *log;
  void note(QString text);
  void mark();
  void updateName();
  void reload(int index);
  void edit();
  void add(Kind kind);
  void moveStep(int offset);
  void duplicate();
  void removeStep();
  bool confirm();
  bool save(bool choose);
  void open();
  void busy(bool active);
  void start(bool simulate);
  void stop();
  void pick(bool file);
  void finishPick(QImage image, bool file, ct_status status);
};
