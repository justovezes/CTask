#include "studio.h"
#include "pathpanel.h"
#include "recorder.h"
#include "stopshortcut.h"
#include "visual.h"
#include <QtWidgets>

static QIcon icon(QString name, QStyle::StandardPixmap fallback) {
  return QIcon::fromTheme(name, QApplication::style()->standardIcon(fallback));
}

static QIcon stepIcon(Kind kind) {
  static const QStringList names = {
      "chronometer",      "input-keyboard", "color-picker",
      "color-management", "draw-text",      "edit-find",
      "color-picker",     "edit-find",      "view-refresh",
      "go-jump",          "process-stop",   "accessories-calculator",
      "view-filter",      "go-next",        "go-up",
      "insert-text",      "input-mouse",    "input-mouse",
      "transform-move",   "input-keyboard", "input-keyboard",
      "input-mouse",      "transform-move", "draw-freehand", "folder"};
  return icon(names.at(kind), kind == RecordingFolder ? QStyle::SP_DirIcon : QStyle::SP_FileIcon);
}

static QLabel *label(QString text) {
  auto l = new QLabel(text);
  l->setTextFormat(Qt::PlainText);
  return l;
}

static QSpinBox *number(int value, int low, int high, QString suffix = {}) {
  auto box = new QSpinBox;
  box->setRange(low, high);
  box->setValue(value);
  box->setSuffix(suffix);
  box->setKeyboardTracking(false);
  return box;
}
template <class Layout>
static Layout *layoutFor(QWidget *parent, int margin = 0, int gap = 8) {
  auto l = new Layout(parent);
  l->setContentsMargins(margin, margin, margin, margin);
  l->setSpacing(gap);
  return l;
}
static QWidget *row(QBoxLayout *outer, QHBoxLayout *&layout) {
  auto w = new QWidget;
  layout = layoutFor<QHBoxLayout>(w);
  outer->addWidget(w);
  return w;
}

// Local to the dialog. ShortcutOverride keeps shortcuts such as Ctrl+S from
// reaching the editor while recording a single combination.
class KeyDialog final : public QDialog {
  QLabel *prompt;

public:
  KeyCapture capture;
  explicit KeyDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Record key");
    auto layout = new QVBoxLayout(this);
    prompt = label("Press a key or shortcut.\nTo record a modifier alone, press and release it.");
    layout->addWidget(prompt);
    auto cancel = new QPushButton("Cancel");
    cancel->setFocusPolicy(Qt::NoFocus);
    cancel->setAutoDefault(false);
    layout->addWidget(cancel, 0, Qt::AlignRight);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  }

protected:
  bool event(QEvent *event) override {
    if (event->type() == QEvent::ShortcutOverride) {
      event->accept();
      return true;
    }
    if (event->type() != QEvent::KeyPress &&
        event->type() != QEvent::KeyRelease)
      return QDialog::event(event);
    auto e = static_cast<QKeyEvent *>(event);
    auto result = capture.feed(e);
    if (result == KeyCapture::Unknown)
      prompt->setText("Unknown key. Try another one.");
    if (result != KeyCapture::Complete)
      return true;
    accept();
    return true;
  }
};

static bool captureKey(QWidget *parent, Step &step) {
  KeyDialog dialog(parent);
  if (dialog.exec() != QDialog::Accepted)
    return false;
  step.key = dialog.capture.key;
  step.modifiers = step.keyEvent() ? 0 : dialog.capture.modifiers;
  return true;
}

Studio::Studio() {
  resize(1100, 760);
  auto file = menuBar()->addMenu("&File");
  auto editMenu = menuBar()->addMenu("&Edit");
  auto view = menuBar()->addMenu("&View");
  auto insert = menuBar()->addMenu("&Insert");
  auto execute = menuBar()->addMenu("&Run");
  auto help = menuBar()->addMenu("&Help");
  auto bar = addToolBar("Toolbar");
  bar->setObjectName("mainToolbar");
  bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  view->addAction(bar->toggleViewAction());
  view->addSeparator();
  auto dock = [&](QString title, QString id, QWidget *widget,
                  Qt::DockWidgetArea area) {
    auto d = new QDockWidget(title, this);
    d->setObjectName(id);
    d->setWidget(widget);
    addDockWidget(area, d);
    view->addAction(d->toggleViewAction());
    return d;
  };
  auto action = [&](QMenu *menu, QString text, QIcon image, auto slot,
                    QKeySequence key = {}) {
    auto a = menu->addAction(image, text);
    a->setShortcut(key);
    connect(a, &QAction::triggered, this, slot);
    return a;
  };
  auto create = action(
      file, "&New", icon("document-new", QStyle::SP_FileIcon),
      [this] {
        if (!confirm())
          return;
        seq = {};
        path.clear();
        repeats->setValue(1);
        dirty = false;
        reload(-1);
        note("New sequence.");
      },
      QKeySequence::New);
  auto openFile = action(file, "&Open…",
                         icon("document-open", QStyle::SP_DialogOpenButton),
                         &Studio::open, QKeySequence::Open);
  auto saveFile = action(
      file, "&Save", icon("document-save", QStyle::SP_DialogSaveButton),
      [this] { save(false); }, QKeySequence::Save);
  auto saveAs = action(
      file, "Save &as…",
      icon("document-save-as", QStyle::SP_DialogSaveButton),
      [this] { save(true); }, QKeySequence::SaveAs);
  bar->addActions({create, openFile, saveFile});
  file->addSeparator();
  action(file, "E&xit", icon("application-exit", QStyle::SP_DialogCloseButton),
         &Studio::close, QKeySequence::Quit);
  action(help, "&About Ctask Studio", QIcon::fromTheme("help-about"), [this] {
    QMessageBox::about(
        this, "About Ctask Studio",
        QString("Ctask Studio\nAutomation sequence editor\n\nCtask %1")
            .arg(CTASK_VERSION));
  });

  auto palette = new QTreeWidget;
  rail = palette;
  palette->setHeaderHidden(true);
  palette->setIndentation(style()->pixelMetric(QStyle::PM_SmallIconSize));
  setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
  int widest = 0;
  for (int i = 0; i < KindCount; ++i)
    widest = qMax(widest, fontMetrics().horizontalAdvance(title(Kind(i))));
  palette->setMinimumWidth(widest + 3 * palette->indentation() +
                           style()->pixelMetric(QStyle::PM_ScrollBarExtent) +
                           24);
  palette->setAccessibleName("Insert step");
  auto group = [&](QString name, QList<Kind> kinds) {
    if (!insert->isEmpty())
      insert->addSeparator();
    auto parent = new QTreeWidgetItem(palette, QStringList{name});
    auto font = parent->font(0);
    font.setBold(true);
    parent->setFont(0, font);
    for (auto k : kinds) {
      action(insert, title(k), stepIcon(k), [this, k] { add(k); });
      auto item = new QTreeWidgetItem(parent, QStringList{title(k)});
      item->setIcon(0, stepIcon(k));
      item->setData(0, Qt::UserRole, int(k));
      item->setToolTip(0, "Insert after the selected step");
    }
    parent->setExpanded(true);
  };
  group("Actions", {Delay, Key, KeyDown, KeyUp, TypeText, Assign});
  group("Mouse",
        {MouseButton, MoveMouse, RelativeMouse, DragMouse, MousePath, Scroll});
  group("Pixels", {Pixel, ColorWait});
  group("Text", {Text, TextWait});
  group("Conditions", {IfColor, IfText, IfNumber});
  group("Control", {Repeat, BreakLoop, Finish});
  auto activate = [this](QTreeWidgetItem *item) {
    if (item && item->parent())
      add(Kind(item->data(0, Qt::UserRole).toInt()));
  };
  connect(palette, &QTreeWidget::itemClicked, this, activate);
  for (int key : {Qt::Key_Return, Qt::Key_Enter}) {
    auto shortcut = new QShortcut(QKeySequence(key), palette);
    shortcut->setContext(Qt::WidgetShortcut);
    connect(shortcut, &QShortcut::activated, this,
            [palette, activate] { activate(palette->currentItem()); });
  }
  auto stepsDock = dock("Insert step", "steps", rail, Qt::LeftDockWidgetArea);
  resizeDocks({stepsDock}, {palette->minimumWidth()}, Qt::Horizontal);

  auto flow = new QWidget;
  setCentralWidget(flow);
  auto content = layoutFor<QVBoxLayout>(flow);
  list = new QTreeWidget;
  list->setHeaderLabels({"Step", "Action", "Details"});
  list->setTreePosition(1);
  auto expansion = [this](QTreeWidgetItem *item) {
    int i = item->data(0, Qt::UserRole).toInt();
    if (seq.steps.at(i).kind == RecordingFolder)
      seq.steps[i].expanded = item->isExpanded();
  };
  connect(list, &QTreeWidget::itemExpanded, this, expansion);
  connect(list, &QTreeWidget::itemCollapsed, this, expansion);
  list->setAlternatingRowColors(true);
  list->setUniformRowHeights(true);
  list->header()->setSectionsMovable(false);
  list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  list->setColumnWidth(1, fontMetrics().horizontalAdvance("Press key") +
                              60);
  list->setAccessibleName("Sequence");
  list->setContextMenuPolicy(Qt::ActionsContextMenu);
  content->addWidget(list, 1);
  empty = label("Use the Insert menu or the Insert step panel to begin.");
  empty->setAlignment(Qt::AlignCenter);
  empty->setWordWrap(true);
  content->addWidget(empty, 1);
  connect(list, &QTreeWidget::currentItemChanged, this, [this] { edit(); });

  up = action(
      editMenu, "Move up", icon("go-up", QStyle::SP_ArrowUp),
      [this] { moveStep(-1); }, QKeySequence("Alt+Up"));
  down = action(
      editMenu, "Move down", icon("go-down", QStyle::SP_ArrowDown),
      [this] { moveStep(1); }, QKeySequence("Alt+Down"));
  copyStep =
      action(editMenu, "Duplicate", icon("edit-copy", QStyle::SP_FileIcon),
             &Studio::duplicate, QKeySequence("Ctrl+D"));
  remove =
      action(editMenu, "Remove", icon("edit-delete", QStyle::SP_TrashIcon),
             &Studio::removeStep, QKeySequence::Delete);
  remove->setShortcutContext(Qt::WidgetShortcut);
  list->addActions(editMenu->actions());
  bar->addSeparator();
  bar->addActions(editMenu->actions());
  for (auto a : editMenu->actions())
    if (auto b = qobject_cast<QToolButton *>(bar->widgetForAction(a)))
      b->setToolButtonStyle(Qt::ToolButtonIconOnly);
  bar->addSeparator();
  recordBtn = action(
      execute, "Record…", icon("media-record", QStyle::SP_DialogYesButton),
      [this] { record(); }, QKeySequence("Ctrl+R"));
  recordBtn->setToolTip("Record keyboard and mouse actions as editable steps");
  simulateBtn = action(execute, "Simulate",
                       icon("view-preview", QStyle::SP_FileDialogContentsView),
                       [this] { start(true); });
  simulateBtn->setToolTip("Test without sending keys or moving the pointer");
  runBtn = action(execute, "Run",
                  icon("media-playback-start", QStyle::SP_MediaPlay),
                  [this] { start(false); });
  stopBtn = action(execute, "Stop",
                   icon("media-playback-stop", QStyle::SP_MediaStop),
                   &Studio::stop, QKeySequence(Qt::Key_Escape));
  stopBtn->setEnabled(false);
  bar->addActions(execute->actions());
  editing = {create, openFile, saveFile, saveAs};
  editing.append(insert->actions());
  editing.append(editMenu->actions());

  repeatBox = new QWidget;
  auto settings = layoutFor<QHBoxLayout>(repeatBox);
  content->addWidget(repeatBox);
  repeats = number(1, 1, 1000);
  delay = number(3, 1, 60, " s");
  settings->addWidget(label("Repeats:"));
  settings->addWidget(repeats);
  settings->addStretch();
  setStopKey(stopKey);
  settings->addWidget(label("Start in:"));
  settings->addWidget(delay);
  delay->setToolTip("Time to focus the target window");
  connect(repeats, &QSpinBox::valueChanged, this, [this](int n) {
    seq.repeats = n;
    mark();
  });

  auto scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  props = new QWidget;
  form = new QVBoxLayout(props);
  scroll->setWidget(props);
  scroll->setMinimumWidth(fontMetrics().horizontalAdvance("M") * 21);
  dock("Properties", "properties", scroll, Qt::RightDockWidgetArea);

  log = new QPlainTextEdit;
  log->setReadOnly(true);
  log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  log->setMaximumBlockCount(1000);
  auto output =
      dock("Run log", "log", log, Qt::BottomDockWidgetArea);
  resizeDocks({output}, {log->fontMetrics().lineSpacing() * 8}, Qt::Vertical);
  editMenu->addSeparator();
  action(editMenu, "Clear log",
         icon("edit-clear", QStyle::SP_DialogResetButton),
         [this] { log->clear(); });
  state = label("Ready");
  count = label("");
  statusBar()->addWidget(state, 1);
  statusBar()->addPermanentWidget(count);
  connect(&runner, &Runner::message, this, &Studio::note);
  connect(&runner, &Runner::progress, this, [this](int i, int c) {
    QSignalBlocker lock(list);
    list->setCurrentItem(rows.value(i));
    state->setText(QString("Cycle %1/%2  ·  Step %3")
                       .arg(c)
                       .arg(runner.sequence.repeats)
                       .arg(i + 1));
  });
  connect(&runner, &Runner::finished, this, [this] {
    delete playbackStop;
    playbackStop = nullptr;
    busy(false);
    edit();
    if (stopping && runner.failure.isEmpty()) {
      note("Execution stopped.");
      state->setText("Stopped");
    } else if (!runner.failure.isEmpty()) {
      note("Error: " + runner.failure);
      state->setText("Error");
    } else {
      note("Sequence complete.");
      state->setText("Done");
    }
    if (isMinimized())
      showNormal();
  });
  Step sample;
  sample.kind = Pixel;
  seq.steps = {Step{}, sample};
  reload(1);
  note(
      "Example ready. Run to read the center pixel or simulate with a PNG.");
}
void Studio::note(QString t) {
  log->appendPlainText(QTime::currentTime().toString("HH:mm:ss  ") + t);
}
void Studio::updateName() {
  QString text = path.isEmpty() ? "Untitled sequence"
                                : QFileInfo(path).completeBaseName();
  setWindowTitle(text + "[*] — Ctask Studio");
  setWindowModified(dirty);
}
int Studio::currentRow() const {
  return list->currentItem() ? list->currentItem()->data(0, Qt::UserRole).toInt() : -1;
}
void Studio::updateActions() {
  int i = currentRow();
  int length = seq.blockSize(i);
  bool selected = list->isEnabled() && length > 0;
  up->setEnabled(selected && i > 0);
  down->setEnabled(selected && i + length < seq.steps.size());
  copyStep->setEnabled(selected);
  remove->setEnabled(selected);
  recordBtn->setEnabled(list->isEnabled());
  runBtn->setEnabled(list->isEnabled() && !seq.steps.isEmpty());
  simulateBtn->setEnabled(runBtn->isEnabled());
}
void Studio::mark() {
  dirty = true;
  updateName();
  int i = currentRow();
  if (i >= 0 && i < seq.steps.size()) {
    auto detail = seq.steps.at(i).detail();
    list->currentItem()->setText(2, detail);
    list->currentItem()->setToolTip(2, detail.toHtmlEscaped());
  }
}
void Studio::reload(int index) {
  QSignalBlocker lock(list);
  list->clear();
  rows.clear();
  QList<int> jumps, ends;
  seq.layout(jumps);
  auto parent = list->invisibleRootItem();
  bool folders = false;
  int n = seq.steps.size(), depth = 0;
  for (int i = 0; i < n; ++i) {
    const auto &s = seq.steps.at(i);
    if (!ends.isEmpty() && ends.last() == i) {
      // The structural end marker has no editable properties.
      rows.append(parent);
      parent = parent->parent() ? parent->parent() : list->invisibleRootItem();
      ends.removeLast();
      continue;
    }
    if (s.marker())
      --depth;
    auto item = new QTreeWidgetItem(
        parent, {QString::number(i + 1), QString(depth * 3, ' ') + title(s.kind),
               s.detail()});
    if (s.marker() || s.opener()) {
      auto font = list->font();
      font.setBold(true);
      item->setFont(1, font);
    }
    item->setData(0, Qt::UserRole, i);
    rows.append(item);
    if (s.kind == RecordingFolder) {
      folders = true;
      parent = item;
      ends.append(jumps.at(i));
    } else if (s.opener() || s.kind == Otherwise)
      ++depth;
    item->setIcon(1, stepIcon(s.kind));
    item->setToolTip(2, s.detail().toHtmlEscaped());
  }
  list->setRootIsDecorated(folders);
  for (int i = 0; i < n; ++i)
    if (seq.steps.at(i).kind == RecordingFolder)
      rows.at(i)->setExpanded(seq.steps.at(i).expanded);
  auto selected = rows.value(index);
  for (auto p = selected ? selected->parent() : nullptr; p; p = p->parent()) {
    p->setExpanded(true);
    seq.steps[p->data(0, Qt::UserRole).toInt()].expanded = true;
  }
  list->setCurrentItem(selected);
  list->setVisible(n > 0);
  empty->setVisible(!n);
  count->setText(QString("%1 %2").arg(n).arg(n == 1 ? "step" : "steps"));
  updateName();
  edit();
}
void Studio::add(Kind k) {
  if (k == Otherwise || k == EndBlock || !rail->isEnabled())
    return;
  Step s;
  s.kind = k;
  if (k == MoveMouse || k == MousePath)
    s.ms = 0;
  if (k == RelativeMouse)
    s.to = {10, 0};
  if ((k == Key || s.keyEvent()) && !captureKey(this, s))
    return;
  QList<Step> block{s};
  if (s.conditional())
    block.append(Step{Otherwise});
  if (s.opener())
    block.append(Step{EndBlock});
  int i = currentRow() + 1;
  for (int j = 0; j < block.size(); ++j)
    seq.steps.insert(i + j, block.at(j));
  reload(i);
  mark();
}
void Studio::duplicate() {
  int i = currentRow(), length = seq.blockSize(i);
  if (!length)
    return;
  if (seq.sampleCount() + seq.sampleCount(i, length) > MaxMotionSamples) {
    note("Motion sample limit reached.");
    return;
  }
  auto block = seq.steps.mid(i, length);
  for (int j = 0; j < length; ++j)
    seq.steps.insert(i + length + j, block.at(j));
  reload(i + length);
  mark();
}
void Studio::removeStep() {
  int i = currentRow(), length = seq.blockSize(i);
  if (!length || runner.isRunning() || picking)
    return;
  if (length > 1 &&
      QMessageBox::question(
          this, "Remove block",
          "Remove this block and all its steps?",
          QMessageBox::Yes | QMessageBox::Cancel,
          QMessageBox::Cancel) != QMessageBox::Yes)
    return;
  seq.steps.remove(i, length);
  reload(qMin(i, int(seq.steps.size()) - 1));
  mark();
}
void Studio::moveStep(int offset) {
  int i = currentRow(), length = seq.blockSize(i);
  if (!length || i + offset < 0 || i + length + offset > seq.steps.size())
    return;
  // Crossing an adjacent folder moves past its children as a unit.
  int adjacent = offset < 0 ? i - 1 : i + length;
  int header = rows.at(adjacent)->data(0, Qt::UserRole).toInt();
  if (seq.steps.at(header).kind == RecordingFolder &&
      (offset < 0 ? header != adjacent : header == adjacent))
    offset *= seq.blockSize(header);
  auto block = seq.steps.mid(i, length);
  seq.steps.remove(i, length);
  for (int j = 0; j < length; ++j)
    seq.steps.insert(i + offset + j, block.at(j));
  reload(i + offset);
  mark();
}
void Studio::edit() {
  updateActions();
  while (form->count()) {
    auto item = form->takeAt(0);
    delete item->widget();
    delete item;
  }
  int i = currentRow();
  if (i < 0) {
    form->addWidget(label("No step selected."));
    form->addStretch();
    return;
  }
  auto &s = seq.steps[i];
  auto hint = [&](QString t) {
    auto l = label(t);
    l->setWordWrap(true);
    form->addWidget(l);
  };
  auto field = [&](QString t) { form->addWidget(label(t + ":")); };
  auto spin = [&](QBoxLayout *l, int v, int lo, int hi, QString suffix,
                  auto change) {
    auto b = number(v, lo, hi, suffix);
    l->addWidget(b);
    connect(b, &QSpinBox::valueChanged, this, [this, change](int v) {
      change(v);
      mark();
    });
    return b;
  };
  auto coordinates = [&](QVBoxLayout *outer, QPoint point, auto changeX,
                         auto changeY) {
    QHBoxLayout *line;
    row(outer, line);
    line->setSpacing(4);
    auto axis = [&](QString name, int value, auto change) {
      auto caption = label(name);
      caption->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
      line->addWidget(caption);
      auto box = spin(line, value, 0, 65535, "", change);
      box->setAccessibleName(name);
      caption->setBuddy(box);
      line->setStretchFactor(box, 1);
    };
    axis("X", point.x(), changeX);
    line->addSpacing(6);
    axis("Y", point.y(), changeY);
  };
  auto pickerButtons = [&] {
    QHBoxLayout *line;
    row(form, line);
    for (bool file : {false, true}) {
      auto button = new QPushButton(
          QIcon::fromTheme(file ? "document-open" : "color-picker"),
          file ? "From PNG…" : "On screen…");
      line->addWidget(button);
      connect(button, &QPushButton::clicked, this,
              [this, file] { pick(file); });
    }
  };
  auto choice = [&](QStringList options, QString &val) {
    auto c = new QComboBox;
    c->addItems(options);
    c->setCurrentText(val);
    form->addWidget(c);
    connect(c, &QComboBox::currentTextChanged, this, [this, &val](QString x) {
      val = x;
      mark();
    });
  };
  auto tag = label(QString("%1. %2").arg(i + 1).arg(title(s.kind)));
  auto font = tag->font();
  font.setBold(true);
  tag->setFont(font);
  form->addWidget(tag);
  auto select = [&](QStringList options, int value, auto change) {
    auto combo = new QComboBox;
    combo->addItems(options);
    combo->setCurrentIndex(value);
    form->addWidget(combo);
    connect(combo, &QComboBox::currentIndexChanged, this,
            [this, change](int n) {
              change(n);
              mark();
            });
    return combo;
  };
  if (s.kind == RecordingFolder) {
    form->addWidget(label("Recording name"));
    auto name = new QLineEdit(s.content);
    name->setMaxLength(80);
    form->addWidget(name);
    connect(name, &QLineEdit::textChanged, this, [this, &s](const QString &text) {
      s.content = text;
      mark();
    });
    hint("Expand the folder to edit each action. Duplicating or removing it affects all its steps.");
  } else if (s.kind == Otherwise)
    hint("Actions when false.");
  else if (s.kind == EndBlock)
    hint("End of block.");
  else if (s.kind == Finish)
    hint("Ends the sequence, including all repeats.");
  else if (s.kind == BreakLoop)
    hint("Continues after the innermost loop.");
  else if (s.kind == Repeat) {
    field("Block repeats");
    spin(form, s.times, 1, 1000, "", [&s](int n) { s.times = n; });
  } else if (s.kind == Assign || s.kind == IfNumber) {
    field("Variable");
    select(variables(), s.variable, [&s](int n) { s.variable = n; });
    field("Operation");
    select(s.kind == Assign ? QStringList{"Set", "Add"} : comparisons(),
           s.operation, [&s](int n) { s.operation = n; });
    field("Value source");
    auto value = number(s.operand, -1000000, 1000000);
    value->setEnabled(!s.source);
    select(sources(), s.source, [&s, value](int n) {
      s.source = n;
      value->setEnabled(!n);
    });
    form->addWidget(value);
    connect(value, &QSpinBox::valueChanged, this, [this, &s](int n) {
      s.operand = n;
      mark();
    });
  } else if (s.kind == Delay) {
    field("Duration");
    spin(form, s.ms, 1, 600000, " ms", [&s](int v) { s.ms = v; });
  } else if (s.kind == TypeText) {
    field("Method");
    auto info = label("");
    info->setWordWrap(true);
    auto updateHint = [info](int paste) {
      info->setText(paste ? "Replaces clipboard contents."
                          : "On Wayland, use Paste for accented characters.");
    };
    auto method = select({"Type using keyboard", "Paste with Ctrl+V"}, s.paste,
           [&s, updateHint](int n) {
             s.paste = n;
             updateHint(n);
           });
    field("Interval between characters");
    auto interval = spin(form, s.typeDelayMs, 0, 600000, " ms",
                         [&s](int n) { s.typeDelayMs = n; });
    interval->setAccessibleName("Interval between characters");
    interval->setEnabled(!s.paste);
    connect(method, &QComboBox::currentIndexChanged, interval,
            [interval](int n) { interval->setEnabled(n == 0); });
    field("Text");
    auto input = new QPlainTextEdit(s.content);
    input->setAccessibleName("Text to type");
    input->setMinimumHeight(fontMetrics().lineSpacing() * 6);
    form->addWidget(input);
    auto countBytes = label("");
    form->addWidget(countBytes);
    auto refresh = [&s, countBytes] {
      countBytes->setText(
          QString("%1 / 4096 bytes").arg(s.content.toUtf8().size()));
    };
    refresh();
    connect(input, &QPlainTextEdit::textChanged, this,
            [this, input, &s, refresh] {
              s.content = input->toPlainText();
              refresh();
              mark();
            });
    updateHint(s.paste);
    form->addWidget(info);
    hint("Text is saved in plain text in the JSON file.");
  } else if (s.kind == MousePath) {
    auto panel = new PathPanel(s, MaxMotionSamples - seq.sampleCount() +
                                      s.samples.size());
    form->addWidget(panel);
    connect(panel, &PathPanel::changed, this, &Studio::mark);
    connect(panel, &PathPanel::recordRequested, this, [this, i] { record(i); });
  } else if (s.kind == Scroll) {
    field("Direction");
    select(scrollDirections(), s.direction, [&s](int n) { s.direction = n; });
    hint("Each step scrolls one wheel notch.");
  } else if (s.kind == RelativeMouse) {
    field("Duration");
    spin(form, s.ms, 0, 600000, " ms", [&s](int v) { s.ms = v; });
    field("Horizontal offset");
    spin(form, s.to.x(), -65535, 65535, "", [&s](int x) { s.to.setX(x); });
    field("Vertical offset");
    spin(form, s.to.y(), -65535, 65535, "", [&s](int y) { s.to.setY(y); });
    hint("The offset starts at the current position and depends on mouse acceleration.");
  } else if (s.kind == MouseButton) {
    field("Button");
    select(mouseButtons(), s.button, [&s](int n) { s.button = n; });
    field("Action");
    auto duration = number(s.ms, 1, 600000, " ms");
    auto durationLabel = label("Duration:");
    auto update = [&s, duration, durationLabel](int n) {
      s.buttonMode = ButtonMode(n);
      duration->setVisible(n == HoldButton);
      durationLabel->setVisible(n == HoldButton);
    };
    select(buttonModes(), s.buttonMode, update);
    form->addWidget(durationLabel);
    form->addWidget(duration);
    update(s.buttonMode);
    connect(duration, &QSpinBox::valueChanged, this, [this, &s](int n) {
      s.ms = n;
      mark();
    });
  } else if (s.hasPath()) {
    if (s.kind == DragMouse) {
      field("Button to hold");
      select(dragButtons(), s.button, [&s](int n) { s.button = n; });
    }
    auto point = [&](QString name, QPoint &pos) {
      field(name);
      coordinates(
          form, pos, [&pos](int x) { pos.setX(x); },
          [&pos](int y) { pos.setY(y); });
    };
    if (s.kind == DragMouse)
      point("A — Start", s.from);
    point(s.kind == DragMouse ? "B — Target" : "Target", s.to);
    field("Duration");
    spin(form, s.ms, 0, 600000, " ms", [&s](int v) { s.ms = v; });
    field(s.kind == DragMouse ? "Select A and B" : "Select target");
    pickerButtons();
  } else if (s.kind == Key || s.keyEvent()) {
    field(s.keyEvent() ? "Key" : "Key or shortcut");
    auto record =
        new QPushButton(QIcon::fromTheme("input-keyboard"), s.detail());
    record->setAccessibleName("Record key");
    form->addWidget(record);
    connect(record, &QPushButton::clicked, this, [this, record, &s] {
      if (!captureKey(this, s))
        return;
      record->setText(s.detail());
      mark();
    });
    record->setToolTip("Click to record another key or shortcut");
    if (s.keyEvent()) {
      hint("Use separate Key down and Key up steps to combine actions.");
      form->addStretch();
      return;
    }
    field("Hold for");
    spin(form, s.hold, 0, 600000, " ms", [&s, record](int n) {
      s.hold = n;
      record->setText(s.detail());
    });

  } else {
    bool area = s.region();
    auto coords = new QWidget;
    if (!area) {
      field("Pixel position");

      select(positions(), s.position, [&s, coords](int n) {
        s.position = Position(n);
        coords->setVisible(n == Custom);
      });
    }
    auto grid = layoutFor<QVBoxLayout>(coords);
    form->addWidget(coords);
    coords->setVisible(area || s.position == Custom);
    coordinates(
        grid, s.box.topLeft(), [&s](int x) { s.box.moveLeft(x); },
        [&s](int y) { s.box.moveTop(y); });
    if (area) {
      QHBoxLayout *pair;
      row(grid, pair);
      pair->addWidget(label("Width"));
      pair->addWidget(label("Height"));
      row(grid, pair);
      spin(pair, s.box.width(), 1, 65536, "",
           [&s](int v) { s.box.setWidth(v); });
      spin(pair, s.box.height(), 1, 65536, "",
           [&s](int v) { s.box.setHeight(v); });
      field("OCR language");
      choice({"por", "eng", "por+eng"}, s.language);
    }
    if (s.conditional()) {
      field("Condition");
      select(area ? QStringList{"Contains", "Does not contain"}
                  : QStringList{"Color matches", "Color differs"},
             s.negate, [&s](int n) { s.negate = n; });
    }
    field(area ? "Select region" : "Select pixel");
    pickerButtons();
    if (!area) {
      auto box = new QGroupBox(s.kind == Pixel ? "Compare with a color"
                                               : "Expected color");
      form->addWidget(box);
      auto container = new QVBoxLayout(box);
      auto body = new QWidget;
      container->addWidget(body);
      auto comparison = layoutFor<QVBoxLayout>(body);
      if (s.kind == Pixel) {
        box->setCheckable(true);
        box->setChecked(s.comparePixel);
        body->setVisible(s.comparePixel);
        connect(box, &QGroupBox::toggled, body, &QWidget::setVisible);
        connect(box, &QGroupBox::toggled, this, [this, &s](bool on) {
          s.comparePixel = on;
          mark();
        });
      }
      auto swatch = new QPushButton;
      comparison->addWidget(swatch);
      auto refresh = [swatch, &s] {
        QPixmap p(24, 18);
        p.fill(s.color);
        swatch->setIcon(QIcon(p));
        swatch->setText(s.color.name().toUpper());
      };
      refresh();
      connect(swatch, &QPushButton::clicked, this, [this, &s, refresh] {
        auto c = QColorDialog::getColor(s.color, this, "Expected color");
        if (c.isValid()) {
          s.color = c;
          refresh();
          mark();
        }
      });
      comparison->addWidget(label("Tolerance per RGB channel:"));
      auto percent = new QDoubleSpinBox;
      percent->setRange(0, 100);
      percent->setSuffix(" %");
      percent->setValue(s.tolerancePct);
      percent->setAccessibleName("Color tolerance");
      percent->setKeyboardTracking(false);
      auto slider = new QSlider(Qt::Horizontal);
      slider->setRange(0, 100);
      slider->setValue(qRound(s.tolerancePct));
      slider->setAccessibleName("Percentage tolerance");
      auto controls = new QHBoxLayout;
      controls->addWidget(slider, 1);
      controls->addWidget(percent);
      comparison->addLayout(controls);
      connect(slider, &QSlider::valueChanged, percent,
              &QDoubleSpinBox::setValue);
      connect(percent, &QDoubleSpinBox::valueChanged, this,
              [this, &s, slider](double n) {
                QSignalBlocker lock(slider);
                slider->setValue(qRound(n));
                s.tolerancePct = n;
                mark();
              });
      slider->setToolTip("0% requires an exact match. 100% accepts any color.");
      if (s.kind == Pixel) {
        auto output = new QHBoxLayout;
        comparison->addLayout(output);
        output->addWidget(label("Save result in:"));
        auto result = new QComboBox;
        result->addItems(variables());
        result->setCurrentIndex(s.variable);
        output->addWidget(result, 1);
        connect(result, &QComboBox::currentIndexChanged, this,
                [this, &s](int n) {
                  s.variable = n;
                  mark();
                });
        result->setToolTip("1 for a match, 0 otherwise");
      }
    }
    if (s.kind == TextWait || s.kind == IfText) {
      field("Text to find");
      auto input = new QLineEdit(s.needle);
      input->setMaxLength(200);
      form->addWidget(input);
      connect(input, &QLineEdit::textChanged, this, [this, &s](QString t) {
        s.needle = t;
        mark();
      });
    }
    if (s.kind == ColorWait || s.kind == TextWait) {
      field("Timeout");
      spin(form, s.timeout, 1, 600, " s", [&s](int v) { s.timeout = v; });
    }
  }
  form->addStretch();
}
bool Studio::confirm() {
  if (!dirty)
    return true;
  auto answer = QMessageBox::question(
      this, "Ctask Studio", "Save changes?",
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
      QMessageBox::Save);
  return answer == QMessageBox::Discard ||
         (answer == QMessageBox::Save && save(false));
}
bool Studio::save(bool choose) {
  for (const Step &s : std::as_const(seq.steps))
    if (s.kind == TypeText && !s.content.isEmpty() && !s.problem().isEmpty()) {
      QMessageBox::warning(this, "Save failed", s.problem());
      return false;
    }
  QString file = path;
  if (choose || file.isEmpty()) {
    file = QFileDialog::getSaveFileName(this, "Save sequence", path,
                                        "Sequence (*.json)");
    if (file.isEmpty())
      return false;
    if (!file.endsWith(".json", Qt::CaseInsensitive)) {
      file += ".json";
      if (QFile::exists(file) &&
          QMessageBox::question(this, "Replace file",
                                file + " already exists. Replace it?") !=
              QMessageBox::Yes)
        return false;
    }
  }
  if (auto why = seq.save(file); !why.isEmpty()) {
    QMessageBox::warning(this, "Save failed", why);
    return false;
  }
  path = file;
  dirty = false;
  updateName();
  note("Sequence saved.");
  return true;
}
void Studio::open() {
  if (!confirm())
    return;
  QString file = QFileDialog::getOpenFileName(this, "Open sequence", {},
                                              "Sequence (*.json)");
  if (file.isEmpty())
    return;
  if (auto why = seq.load(file); !why.isEmpty()) {
    QMessageBox::warning(this, "Open failed", why);
    return;
  }
  path = file;
  repeats->setValue(seq.repeats);
  dirty = false;
  reload(seq.steps.isEmpty() ? -1 : 0);
  note("Sequence loaded. Review the steps before running.");
}
void Studio::busy(bool active) {
  for (QWidget *w : {rail, props, repeatBox, static_cast<QWidget *>(list)})
    w->setEnabled(!active);
  for (auto a : editing)
    a->setEnabled(!active);
  updateActions();
  stopBtn->setEnabled(active && !picking);
  state->setText(active ? "Preparing…" : "Ready");
}
void Studio::setStopKey(QString key) {
  stopKey = key;
  stopBtn->setShortcuts({QKeySequence(Qt::Key_Escape), QKeySequence(key)});
}

void Studio::record(int pathRow) {
  const bool pathOnly = pathRow >= 0;
  if (recorder || picking || runner.isRunning())
    return;
  QDialog setup(this);
  setup.setWindowTitle(pathOnly ? "Record motion" : "Record steps");
  auto layout = new QVBoxLayout(&setup);
  auto intro = label(
      pathOnly
          ? "Move to replace the path. Press the stop key to finish."
          : "Records keys and mouse across all windows. Avoid passwords and personal data.");
  intro->setWordWrap(true);
  intro->setMinimumWidth(410);
  layout->addWidget(intro);
  auto settings = new QFormLayout;
  auto mode = new QComboBox(&setup);
  mode->addItems({"Simple", "Precision"});
  mode->setCurrentIndex(pathOnly ? 1 : 0);
  if (!pathOnly)
    settings->addRow("Recording mode", mode);
  else
    mode->hide();
  auto trigger = new QComboBox;
  for (int i = 1; i <= 12; ++i)
    trigger->addItem(QString("F%1").arg(i));
  trigger->setCurrentText(stopKey);
  settings->addRow("Stop key", trigger);
  auto interval = number(0, 0, 10000, " ms");
  interval->setSpecialValueText("All events");
  interval->setToolTip(
      "Minimum time between samples. The last point is always kept.");
  settings->addRow("Sampling interval", interval);
  auto description = label("");
  description->setWordWrap(true);
  settings->addRow(description);
  auto updateMode = [=](int index) {
    settings->setRowVisible(interval, index == 1);
    description->setText(
        index ? "Keeps curves and turns."
              : "Groups clicks and keystrokes.");
  };
  connect(mode, &QComboBox::currentIndexChanged, &setup, updateMode);
  updateMode(mode->currentIndex());
  layout->addLayout(settings);
  auto timing = new QCheckBox("Include pauses between steps");
  timing->setChecked(true);
  layout->addWidget(timing);
  timing->setVisible(!pathOnly);
  layout->addWidget(label("Maximum recording time is 5 minutes."));
  auto controls = new QDialogButtonBox;
  controls->addButton("Cancel", QDialogButtonBox::RejectRole);
  controls->addButton("Start recording", QDialogButtonBox::AcceptRole);
  connect(controls, &QDialogButtonBox::accepted, &setup, &QDialog::accept);
  connect(controls, &QDialogButtonBox::rejected, &setup, &QDialog::reject);
  layout->addWidget(controls);
  if (setup.exec() == QDialog::Accepted)
    beginRecording(trigger->currentText(), timing->isChecked(),
                   mode->currentIndex() == 1, interval->value(), pathRow);
}

void Studio::beginRecording(QString trigger, bool timing, bool precise,
                            int interval, int pathRow) {
  setStopKey(trigger);
  int row = currentRow() + 1;
  if (auto item = list->currentItem()) {
    while (item->parent())
      item = item->parent();
    int header = item->data(0, Qt::UserRole).toInt();
    if (seq.steps.at(header).kind == RecordingFolder)
      row = header + seq.blockSize(header);
  }
  recorder = new Recorder(pathRow >= 0 ? 1 : -1,
                          keys().value(trigger), timing, precise, this);
  recorder->recording.pathOnly = pathRow >= 0;
  recorder->recording.interval = interval;
  recorder->recording.remainingSamples =
      MaxMotionSamples - seq.sampleCount() +
      (pathRow >= 0 ? seq.steps.at(pathRow).samples.size() : 0);
  busy(true);
  state->setText("Checking libinput…");
  auto indicator = new QProcess(this);
  auto tray = new QSystemTrayIcon(icon("media-record", QStyle::SP_MediaPlay), recorder);
  auto timer = new QTimer(recorder);

  connect(indicator, &QProcess::errorOccurred, tray, [tray, this](QProcess::ProcessError error) {
    Q_UNUSED(error)
    tray->show();
    note("Corner indicator unavailable. Restore the window to stop.");
  });
  connect(
      recorder, &Recorder::unavailable, this,
      [this, pathRow](QString reason) {
        if (!recorder)
          return;
        note(reason);
        if (pathRow < 0) {
          const bool auth = recorder->canAuthorize();
          QMessageBox choice(
              QMessageBox::Warning, "Device access",
              reason + (auth
                            ? (Recorder::hasPolkitReader()
                                   ? "\n\nPolkit can briefly reuse authorization for the keyboard and mouse reader across this desktop session. Each recording ends when you stop or after five minutes."
                                   : "\n\nAuthorize the event reader for this session through Polkit. Linux will show /usr/bin/timeout, which limits socat and libinput. Access ends when you stop or after five minutes.")
                            : "\n\nYou can record pointer motion alone without keys, clicks or scrolling."),
              QMessageBox::Cancel, this);
          if (auth)
            choice.setInformativeText("Key identification is enabled. Avoid typing passwords.");
          auto authorize = auth ? choice.addButton("Authorize this recording",
                                                   QMessageBox::AcceptRole)
                                : nullptr;
          auto motion =
              choice.addButton("Record motion only", QMessageBox::ActionRole);
          choice.setDefaultButton(QMessageBox::Cancel);
          choice.exec();
          if (authorize && choice.clickedButton() == authorize) {
            state->setText("Waiting for Linux authorization…");
            recorder->requestAuthorization();
            return;
          }
          if (choice.clickedButton() != motion) {
            recorder->stop("Recording canceled.");
            return;
          }
        }
        recorder->startCursor();
      },
      Qt::QueuedConnection);
  connect(recorder, &Recorder::ready, this,
          [this, indicator, trigger, timer, tray, precise] {
            const bool keyboard = recorder->keyboardAvailable();
            const bool cursor = recorder->cursorMode();
            const bool points = cursor || precise;
            auto session = recorder;
            QString caption = cursor     ? "PATH ONLY"
                              : keyboard ? "RECORDING"
                                         : "MOUSE ONLY";
            if (!cursor && !session->pointerAvailable()) {
              caption = "KEYBOARD ONLY";
              note("No accessible mouse detected by libinput.");
            }
            if (keyboard && !session->recording.pathOnly)
              caption = session->pointerAvailable() ? "REC · Keys + mouse" : "REC · Keys";
            else
              caption = session->recording.pathOnly ? "REC · Path" : "REC · Mouse";
            if (cursor)
              note("Recording screen positions without device access. Restore the window to stop.");
            else if (!keyboard)
              note("Keyboard unavailable. Recording mouse only.");
            tray->setProperty("stopKey", keyboard ? trigger : QString());
            auto shortcut = new StopShortcut(session);
            connect(shortcut, &StopShortcut::assigned, tray,
                    [tray](QString key) { tray->setProperty("stopKey", key); });
            connect(shortcut, &StopShortcut::pressed, session,
                    [session] { session->stop(); });
            shortcut->bind(trigger);
            QElapsedTimer elapsed;
            elapsed.start();
            auto refresh = [tray, session, points, caption, indicator, elapsed] {
              const auto key = tray->property("stopKey").toString();
              QString text = "● " + caption + " · " + QTime(0,0).addMSecs(elapsed.elapsed()).toString("mm:ss") + " · " +
                  QString::number(points ? session->recording.samples : session->recording.count());
              if (!key.isEmpty())
                text += " · " + key;
              tray->setToolTip(text);
              if (indicator->state() == QProcess::Running)
                indicator->write(text.toUtf8() + '\n');
            };
            connect(timer, &QTimer::timeout, session, refresh);
            connect(indicator, &QProcess::started, session, refresh);
            state->setText(caption);
            showMinimized();
            if (!qEnvironmentVariableIsEmpty("DISPLAY") &&
                QGuiApplication::platformName() != "offscreen") {
              indicator->start(QCoreApplication::applicationFilePath(),
                               {"-platform", "xcb", "--recording-indicator"});
            } else if (QSystemTrayIcon::isSystemTrayAvailable()) {
              tray->show();
            }
            refresh();
            timer->start(250);
          });
  connect(
      recorder, &Recorder::ended, this,
      [this, indicator, row, pathRow](QString error) {
        indicator->closeWriteChannel();
        if (indicator->state() == QProcess::NotRunning)
          indicator->deleteLater();
        else
          connect(indicator, &QProcess::finished, indicator, &QObject::deleteLater);
        auto result = std::move(recorder->recording);
        auto steps = result.finish();
        recorder->deleteLater();
        recorder = nullptr;
        busy(false);
        if (pathRow >= 0 && !steps.isEmpty() &&
            !steps.first().samples.isEmpty()) {
          seq.steps[pathRow] = steps.first();
          reload(pathRow);
          mark();
          note(QString("Recorded a path with %1 points.").arg(result.samples));
        } else if (pathRow < 0 && !steps.isEmpty()) {
          Step folder{RecordingFolder};
          QSet<QString> names;
          for (const auto &step : std::as_const(seq.steps))
            if (step.kind == RecordingFolder)
              names.insert(step.content);
          int number = 1;
          do {
            folder.content = QString("Recording %1").arg(number++);
          } while (names.contains(folder.content));
          steps.prepend(folder);
          steps.append(Step{EndBlock});
          for (int j = 0; j < steps.size(); ++j)
            seq.steps.insert(row + j, steps.at(j));
          reload(row);
          mark();
          note(QString("Recording complete. Inserted %1 steps at row %2.")
                   .arg(steps.size() - 2)
                   .arg(row + 1));
          if (result.missing)
            note(QString("Fill in %1 hidden key(s) before running.")
                     .arg(result.missing));
          if (result.relative)
            note("Relative movements. Start with the pointer in the same position.");
        } else if (error.isEmpty() && !result.full)
          note("No steps recorded.");
        if (result.full)
          note("Recording stopped at the sample or displacement limit.");
        if (!error.isEmpty()) {
          note(error);
          state->setText("Recording stopped");
        }
        setWindowState(windowState() & ~Qt::WindowMinimized);
        show();
        raise();
        activateWindow();
      });
  recorder->start();
}

void Studio::start(bool simulate) {
  if (recorder || picking || runner.isRunning() || seq.steps.isEmpty())
    return;
  int invalid;
  QString error = seq.problem(invalid);
  if (!error.isEmpty()) {
    list->setCurrentItem(rows.value(invalid));
    note(QString("Step %1: %2").arg(invalid + 1).arg(error));
    return;
  }
  bool image = false, keyboard = false, mouse = false, clipboard = false;
  for (int i = 0; i < seq.steps.size(); ++i) {
    const auto &s = seq.steps.at(i);
    if (!simulate && !s.onDesktop()) {
      note("Point outside the monitor area. Select it again on screen. " + s.detail());
      list->setCurrentItem(rows.value(i));
      return;
    }
    image |= s.needsImage();
    keyboard |= s.kind == Key || s.keyEvent() || s.kind == TypeText;
    mouse |= s.hasPath() || s.kind == MouseButton || s.kind == Scroll ||
             s.kind == RelativeMouse || s.kind == MousePath;
    clipboard |= s.kind == TypeText && s.paste;
  }
  QString png;
  if (simulate && image) {
    png = QFileDialog::getOpenFileName(this, "Simulate with a still image", {},
                                       "PNG image (*.png *.PNG)");
    if (png.isEmpty())
      return;
  }
  if (!simulate && (keyboard || mouse)) {
    QStringList notices;
    if (keyboard)
      notices << "The sequence sends keys or text to the active window.";
    if (mouse)
      notices
          << "The sequence controls the mouse and may click or drag items.";
    if (clipboard)
      notices << "Pasting replaces clipboard contents.";
    notices << QString("You have %1 s to select the target. Restore Studio to stop. Continue?")
                   .arg(delay->value());
    if (QMessageBox::question(this, "Run sequence", notices.join("\n\n"),
                              QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel) != QMessageBox::Yes)
      return;
  }
  stopping = false;
  runner.sequence = seq;
  runner.sequence.steps.detach();
  runner.png = png;
  runner.simulation = simulate;
  runner.countdown = delay->value();
  if (simulate)
    runner.sequence.repeats = 1;
  busy(true);
  note(simulate ? "Simulating one cycle without sending input or changing the clipboard."
                : "Execution started.");
  if (!simulate) {
    playbackStop = new StopShortcut(this);
    connect(playbackStop, &StopShortcut::pressed, this, &Studio::stop);
    connect(playbackStop, &StopShortcut::assigned, this, [this](QString key) {
      note("Global stop shortcut: " + key);
    });
    playbackStop->bind(stopKey);
    showMinimized();
  }
  runner.start();
}
void Studio::stop() {
  if (recorder) {
    recorder->stop();
    return;
  }
  if (!runner.isRunning() || stopping)
    return;
  stopping = true;
  runner.requestInterruption();
  stopBtn->setEnabled(false);
  note("Stopping after the current operation…");
}
void Studio::changeEvent(QEvent *e) {
  QMainWindow::changeEvent(e);
  if (e->type() == QEvent::WindowStateChange) {
    auto previous = static_cast<QWindowStateChangeEvent *>(e)->oldState();
    if ((previous & Qt::WindowMinimized) && !isMinimized() &&
        (recorder || (runner.isRunning() && !runner.simulation)))
      stop();
  }
}
void Studio::closeEvent(QCloseEvent *e) {
  if (recorder || picking || runner.isRunning()) {
    stop();
    e->ignore();
    return;
  }
  if (confirm())
    e->accept();
  else
    e->ignore();
}
void Studio::pick(bool file) {
  QString src;
  if (file) {
    src = QFileDialog::getOpenFileName(this, "Choose reference image",
                                       {}, "PNG image (*.png *.PNG)");
    if (src.isEmpty())
      return;
  }
  picking = true;
  busy(true);
  if (!file)
    hide();
  auto frame = std::make_shared<Frame>();
  auto status = std::make_shared<ct_status>(CTASK_FAILED);
  auto thread = QThread::create([frame, src, status] {
    if (src.isEmpty())
      QThread::msleep(500);
    *status = frame->grab(src);
  });
  connect(thread, &QThread::finished, this,
          [this, frame, status, thread, file] {
            thread->deleteLater();
            finishPick(*status ? QImage() : frame->image(), file, *status);
          });
  thread->start();
}
void Studio::finishPick(QImage image, bool file, ct_status status) {
  auto restore = qScopeGuard([this] {
    picking = false;
    busy(false);
    setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
  });
  if (status || image.isNull()) {
    note(errorMessage(status ? status : CTASK_IMAGE));
    return;
  }
  int i = currentRow();
  if (i < 0)
    return;
  auto &s = seq.steps[i];
  const QSize pixels = image.size();
  const QRect desktop = s.desktopBounds(pixels, file);
  auto point = [pixels, desktop](QPoint p) {
    return desktopPoint(p, pixels, desktop);
  };

  // A visible parent keeps the editor alive when the modal window closes.
  show();
  QDialog dialog(this,
                 Qt::Dialog | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                     Qt::WindowMaximizeButtonHint | Qt::WindowCloseButtonHint);
  dialog.setWindowTitle(s.kind == MoveMouse   ? "Select target"
                        : s.kind == DragMouse ? "Select path"
                        : s.region()          ? "Select region"
                                              : "Select pixel");
  dialog.resize(screen()->availableGeometry().size() * 0.9);
  dialog.setWindowState(Qt::WindowMaximized);
  auto layout = layoutFor<QVBoxLayout>(&dialog, 0, 0);
  auto toolbar = new QToolBar;
  toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  layout->addWidget(toolbar);
  auto picker =
      new ImagePicker(std::move(image), s.region(), s.kind == DragMouse);
  layout->addWidget(picker, 1);
  auto fit = toolbar->addAction(QIcon::fromTheme("zoom-fit-best"), "Fit");
  fit->setShortcut(QKeySequence("Ctrl+0"));
  auto original = toolbar->addAction(QIcon::fromTheme("zoom-original"), "100%");
  original->setShortcut(QKeySequence("Ctrl+1"));
  connect(fit, &QAction::triggered, picker, [picker] { picker->setZoom(0); });
  connect(original, &QAction::triggered, picker,
          [picker] { picker->setZoom(1); });
  toolbar->addSeparator();
  auto zoomAction = [&](bool enlarge) {
    auto button = new QToolButton;
    auto action =
        new QAction(QIcon::fromTheme(enlarge ? "zoom-in" : "zoom-out"),
                    enlarge ? "Zoom in" : "Zoom out", button);
    action->setShortcuts(enlarge ? QKeySequence::ZoomIn
                                 : QKeySequence::ZoomOut);
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    toolbar->addWidget(button);
    connect(action, &QAction::triggered, picker, [picker, enlarge] {
      picker->setZoom(picker->zoom() * (enlarge ? 1.5 : 1 / 1.5));
    });
  };
  zoomAction(false);
  auto zoom = label("");
  zoom->setAlignment(Qt::AlignCenter);
  zoom->setFixedWidth(fontMetrics().horizontalAdvance(" 3200% "));
  toolbar->addWidget(zoom);
  zoomAction(true);
  connect(picker, &ImagePicker::zoomChanged, zoom, [zoom](double scale) {
    zoom->setText(QString::number(scale * 100, 'f', scale < 0.1 ? 1 : 0) + "%");
  });
  toolbar->addSeparator();
  auto pan = toolbar->addAction(QIcon::fromTheme("transform-move"), "Pan");
  pan->setCheckable(true);
  pan->setToolTip("Pan image · Middle mouse button also works");
  connect(pan, &QAction::toggled, picker, &ImagePicker::setPanMode);
  auto space = new QWidget;
  space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  toolbar->addWidget(space);
  connect(toolbar->addAction(QIcon::fromTheme("dialog-cancel"), "Cancel"),
          &QAction::triggered, &dialog, &QDialog::reject);

  auto footer = new QStatusBar;
  footer->setSizeGripEnabled(false);
  layout->addWidget(footer);
  auto instructions =
      label(s.kind == MoveMouse   ? "Click the target."
            : s.kind == DragMouse ? "Select A and B or drag."
            : s.region()          ? "Drag to select a region."
                                  : "Click a pixel.");
  instructions->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  footer->addWidget(instructions, 1);
  auto coords = label("");
  auto color = label("");
  auto swatch = label("");
  footer->addPermanentWidget(coords);
  footer->addPermanentWidget(swatch);
  footer->addPermanentWidget(color);
  footer->addPermanentWidget(label(
      QString("  %1 × %2 px  ").arg(pixels.width()).arg(pixels.height())));
  connect(picker, &ImagePicker::hovered, &dialog, [=](QPoint pos, QColor c) {
    auto p = point(pos);
    coords->setText(QString("X %1   Y %2  ").arg(p.x()).arg(p.y()));
    color->setText(c.name().toUpper());
    QPixmap sample(16, 16);
    sample.fill(c);
    swatch->setPixmap(sample);
  });
  connect(picker, &ImagePicker::anchorChanged, &dialog, [=](QPoint a) {
    auto p = point(a);
    instructions->setText(
        a.x() < 0
            ? "Select A and B or drag."
            : QString("A (%1, %2)   ·   Select B. Right-click to reset A.")
                  .arg(p.x())
                  .arg(p.y()));
  });
  connect(picker, &ImagePicker::pathPicked, &dialog, [&](QPoint a, QPoint b) {
    a = point(a);
    b = point(b);
    if (a == b) {
      footer->showMessage("Choose another point for B.", 3000);
      return;
    }
    if (qMin(qMin(a.x(), b.x()), qMin(a.y(), b.y())) < 0 ||
        qMax(qMax(a.x(), b.x()), qMax(a.y(), b.y())) > 65535) {
      footer->showMessage("Coordinate out of range.", 3000);
      return;
    }
    s.from = a;
    s.to = b;
    dialog.accept();
  });
  connect(picker, &ImagePicker::picked, &dialog, [&](QRect box, QColor c) {
    if (s.kind == MoveMouse) {
      auto dest = point(box.topLeft());
      if (!QRect(0, 0, 65536, 65536).contains(dest)) {
        footer->showMessage("Target out of range.", 3000);
        return;
      }
      s.to = dest;
      dialog.accept();
      return;
    }
    if (box.right() > 65535 || box.bottom() > 65535) {
      footer->showMessage("Coordinate out of range.", 3000);
      return;
    }
    s.position = Custom;
    s.box = box;
    s.color = c;
    dialog.accept();
  });
  if (dialog.exec() == QDialog::Accepted) {
    mark();
    edit();
  }
}
bool Studio::checkUi() {
  if (desktopPoint({1919, 1199}, {1920, 1200}, {0, 0, 1280, 800}) !=
          QPoint(1279, 799) ||
      desktopPoint({330, 450}, {1920, 1200}, {0, 0, 1280, 800}) !=
          QPoint(220, 300))
    return false;
  if (seq.steps.size() != 2 || currentRow() != 1)
    return false;
  auto compare = props->findChild<QGroupBox *>();
  auto pct = props->findChild<QDoubleSpinBox *>();
  auto slider = props->findChild<QSlider *>();
  if (!compare || !pct || !slider || compare->isChecked())
    return false;
  compare->setChecked(true);
  slider->setValue(100);
  if (!seq.steps.at(1).comparePixel || seq.steps.at(1).tolerancePct != 100)
    return false;
  pct->setValue(12.5);
  if (seq.steps.at(1).tolerancePct != 12.5)
    return false;
  compare->setChecked(false);
  busy(true);
  for (auto a : editing)
    if (a->isEnabled())
      return false;
  if (runBtn->isEnabled() || simulateBtn->isEnabled() || !stopBtn->isEnabled())
    return false;
  busy(false);
  if (!up->isEnabled() || down->isEnabled() || stopBtn->isEnabled())
    return false;
  auto nextKey = [] {
    QTimer::singleShot(0, [] {
      auto dialog = QApplication::activeModalWidget();
      if (!dialog)
        return;
      QKeyEvent key(QEvent::KeyPress, Qt::Key_S, Qt::ControlModifier, KEY_S + 8,
                    0, 0);
      QApplication::sendEvent(dialog, &key);
      if (dialog->isVisible())
        dialog->close();
    });
  };
  for (int k = 0; k <= TextWait; ++k) {
    if (k == Key)
      nextKey();
    add(Kind(k));
  }
  up->trigger();
  copyStep->trigger();
  if (list->topLevelItemCount() != 9)
    return false;
  remove->trigger();
  Sequence copy;
  if (!copy.decode(seq.encode()) || copy.steps.size() != 8 ||
      copy.steps.at(6).kind != TextWait)
    return false;
  add(IfColor);
  int first = currentRow();
  add(Repeat);
  add(IfText);
  add(Assign);
  add(IfNumber);
  add(BreakLoop);
  add(Finish);
  list->setCurrentItem(list->topLevelItem(first));
  int length = seq.blockSize(first);
  if (length != 14)
    return false;
  duplicate();
  moveStep(-1);
  if (!copy.decode(seq.encode()) || seq.blockSize(currentRow()) != length)
    return false;
  QImage img(500, 300, QImage::Format_RGB32);
  img.fill(Qt::red);
  ImagePicker picker(img, true);
  picker.resize(img.size());
  QRect picked;
  connect(&picker, &ImagePicker::picked, this,
          [&](QRect box, QColor) { picked = box; });
  QMouseEvent press(QEvent::MouseButtonPress, QPointF(80, 70), QPointF(80, 70),
                    Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QMouseEvent release(QEvent::MouseButtonRelease, QPointF(10, 20),
                      QPointF(10, 20), Qt::LeftButton, Qt::NoButton,
                      Qt::NoModifier);
  QApplication::sendEvent(&picker, &press);
  QApplication::sendEvent(&picker, &release);
  if (picked != QRect(10, 20, 71, 51))
    return false;
  ImagePicker pathPicker(img, false, true);
  pathPicker.resize(img.size());
  QPoint from, to;
  connect(&pathPicker, &ImagePicker::pathPicked, this, [&](QPoint a, QPoint b) {
    from = a;
    to = b;
  });
  QApplication::sendEvent(&pathPicker, &press);
  QApplication::sendEvent(&pathPicker, &release);
  if (from != QPoint(80, 70) || to != QPoint(10, 20))
    return false;
  from = to = {};
  auto click = [&](QPointF point, Qt::MouseButton button = Qt::LeftButton) {
    QMouseEvent down(QEvent::MouseButtonPress, point, point, button, button,
                     Qt::NoModifier);
    QMouseEvent up(QEvent::MouseButtonRelease, point, point, button,
                   Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&pathPicker, &down);
    QApplication::sendEvent(&pathPicker, &up);
  };
  click({40, 50});
  if (!from.isNull() || !to.isNull())
    return false;
  click({40, 50}, Qt::RightButton);
  click({260, 200});
  click({260, 200});
  if (!from.isNull() || !to.isNull())
    return false;
  click({35, 80});
  if (from != QPoint(260, 200) || to != QPoint(35, 80))
    return false;
  // A remains in source coordinates across zoom changes. At 2x the
  // centered 500 x 300 image starts at (-250, -150) in this viewport.
  click({20, 25}, Qt::RightButton);
  click({100, 60});
  pathPicker.setZoom(2);
  click({350, 190});
  if (from != QPoint(100, 60) || to != QPoint(300, 170))
    return false;
  picker.setZoom(2);
  QApplication::sendEvent(&picker, &press);
  QApplication::sendEvent(&picker, &release);
  if (picked != QRect(130, 85, 36, 26))
    return false;

  // Exercise both ways of leaving the real modal selector with no desktop
  // input.
  auto testPick = [&](bool accept) {
    bool tested = false;
    bool single = seq.steps.at(currentRow()).kind == MoveMouse;
    auto previous = seq.steps.at(currentRow()).to;
    picking = true;
    busy(true);
    hide();
    QTimer::singleShot(50, this, [&] {
      auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!dialog)
        return;
      auto view = dialog->findChild<ImagePicker *>();
      if (!view) {
        dialog->reject();
        return;
      }
      view->setZoom(4);
      auto c = view->rect().center();
      auto send = [&](QEvent::Type type, QPoint pos, Qt::MouseButton button,
                      Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, pos, button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view, &event);
      };
      send(QEvent::MouseButtonPress, c, Qt::MiddleButton, Qt::MiddleButton);
      send(QEvent::MouseMove, c + QPoint(40, 20), Qt::NoButton,
           Qt::MiddleButton);
      send(QEvent::MouseButtonRelease, c + QPoint(40, 20), Qt::MiddleButton,
           Qt::NoButton);
      QPoint hovered;
      auto connection = connect(view, &ImagePicker::hovered, view,
                                [&](QPoint p, QColor) { hovered = p; });
      send(QEvent::MouseMove, c, Qt::NoButton, Qt::NoButton);
      auto before = hovered;
      QWheelEvent wheel(c, c, {}, QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                        Qt::NoScrollPhase, false);
      QApplication::sendEvent(view, &wheel);
      tested = view->zoom() > 4 && before == hovered && before.x() < 250 &&
               before.y() < 150;
      disconnect(connection);
      if (accept) {
        send(QEvent::MouseButtonPress, c, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, single ? c : c + QPoint(100, 70),
             Qt::LeftButton, Qt::NoButton);
      }
      if (dialog->isVisible())
        dialog->close();
    });
    finishPick(img, false, CTASK_OK);
    return tested && isVisible() && !isMinimized() && !picking &&
           list->isEnabled() &&
           (seq.steps.at(currentRow()).to != previous) == accept;
  };
  add(DragMouse);
  auto preview = qEnvironmentVariable("CTASK_PATH_PREVIEW");
  if (!preview.isEmpty()) {
    QApplication::processEvents();
    grab().save(preview);
  }
  if (!testPick(false) || !testPick(true))
    return false;
  add(MouseButton);
  add(DragMouse);
  auto buttons = props->findChild<QComboBox *>();
  if (!buttons || buttons->findText("No button") < 0)
    return false;
  buttons->setCurrentText("No button");
  if (seq.steps.at(currentRow()).holdsDuringDrag() ||
      !copy.decode(seq.encode()) ||
      !copy.steps.at(currentRow()).detail().contains("No button"))
    return false;
  add(MoveMouse);
  if (props->findChildren<QSpinBox *>().size() != 3 || !testPick(false) ||
      !testPick(true))
    return false;
  add(TypeText);
  auto input = props->findChild<QPlainTextEdit *>();
  if (!input)
    return false;
  auto interval = props->findChild<QSpinBox *>();
  auto method = props->findChild<QComboBox *>();
  if (!interval || !method || interval->value() != CTASK_TYPE_DELAY_MS)
    return false;
  interval->setValue(17);
  method->setCurrentIndex(1);
  if (interval->isEnabled() || seq.steps.at(currentRow()).typeDelayMs != 17)
    return false;
  method->setCurrentIndex(0);
  if (!interval->isEnabled())
    return false;
  input->setPlainText("Olá!\nTeste");
  if (seq.steps.at(currentRow()).content != input->toPlainText())
    return false;
  nextKey();
  add(Key);
  const auto &step = seq.steps.at(currentRow());
  if (step.kind != Key || step.key != "S" || step.modifiers != 1 ||
      props->findChild<QComboBox *>() || !recordBtn->isEnabled())
    return false;
  for (QString letter : {QString("a"), QString("A")}) {
    QTimer::singleShot(0, this, [letter] {
      auto dialog = QApplication::activeModalWidget();
      if (!dialog)
        return;
      QKeyEvent event(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, KEY_A + 8,
                      0, 0, letter);
      QApplication::sendEvent(dialog, &event);
      if (dialog->isVisible())
        dialog->close();
    });
    Step manual{Key};
    if (!captureKey(this, manual) || manual.key != "A" ||
        manual.detail() != (letter == "a" ? "a" : "Shift+A"))
      return false;
  }
  // Exercise the complete minimize / stop / insertion path with an isolated
  // process fixture. The real desktop's input devices must never be opened.
  QTemporaryDir dir;
  if (!dir.isValid())
    return false;
  const auto oldPath = qgetenv("PATH");
  auto restore = qScopeGuard([&] { qputenv("PATH", oldPath); });
  for (const auto &name : {"libinput", "stdbuf"}) {
    QFile mock(dir.filePath(name));
    if (!mock.open(QIODevice::WriteOnly))
      return false;
    mock.write("#!/bin/sh\n");
    if (QString(name) == "stdbuf")
      mock.write("shift 2\nexec \"$@\"\n");
    else
      mock.write("[ \"$2\" = --show-keycodes ] || exit 1\n"
                 "echo 'event1 DEVICE_ADDED keyboard cap:kp'\n"
                 "echo 'event1 KEYBOARD_KEY +0.050s KEY_F2 (60) pressed'\n"
                 "echo 'event1 KEYBOARD_KEY +0.100s KEY_F2 (60) released'\n"
                 "echo 'event1 KEYBOARD_KEY +0.150s KEY_F8 (66) pressed'\n"
                 "echo 'event1 KEYBOARD_KEY +0.160s KEY_F3 (61) pressed'\n");
    if (!mock.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                             QFile::ExeOwner))
      return false;
  }
  if (!qputenv("PATH", dir.path().toUtf8()))
    return false;
  const int before = seq.steps.size();
  list->setCurrentItem(list->topLevelItem(0));
  bool controlsVerified = false;
  QTimer::singleShot(0, this, [&] {
    auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    if (!dialog)
      return;
    auto mode = dialog->findChild<QComboBox *>();
    auto interval = dialog->findChild<QSpinBox *>();
    if (!mode || !interval || mode->currentText() != "Simple" ||
        interval->isVisible()) {
      dialog->reject();
      return;
    }
    mode->setCurrentIndex(1);
    interval->setValue(10);
    controlsVerified = mode->currentText() == "Precision" &&
                       interval->isVisible() && interval->value() == 10;
    dialog->accept();
  });
  recordBtn->trigger();
  if (!controlsVerified || !recorder || recorder->recording.interval != 10)
    return false;
  if (!recorder || recordBtn->isEnabled() || runBtn->isEnabled())
    return false;
  QEventLoop loop;
  connect(recorder, &Recorder::ended, &loop, &QEventLoop::quit);
  QTimer::singleShot(4000, &loop, &QEventLoop::quit);
  loop.exec();
  if (recorder || isMinimized() || currentRow() != 1 ||
      seq.steps.size() != before + 5 || seq.steps.at(1).kind != RecordingFolder ||
      rows.at(1)->childCount() != 3 || rows.at(1)->child(0) != rows.at(2) ||
      seq.steps.at(2).kind != KeyDown || seq.steps.at(2).key != "F2" ||
      seq.steps.at(3).ms != 50 || seq.steps.at(4).kind != KeyUp ||
      seq.steps.at(5).kind != EndBlock || !recordBtn->isEnabled())
    return false;
  rows.at(1)->setExpanded(false);
  if (!copy.decode(seq.encode()) || copy.steps.at(1).expanded ||
      copy.blockSize(1) != 5 || copy.steps.at(1).content != "Recording 1")
    return false;
  rows.at(1)->setExpanded(true);
  list->setCurrentItem(rows.at(3));
  auto delay = props->findChild<QSpinBox *>();
  if (!delay || currentRow() != 3)
    return false;
  delay->setValue(90);
  if (seq.steps.at(3).ms != 90)
    return false;
  add(MousePath);
  const auto r = currentRow();
  auto table = props->findChild<QTableView *>();
  if (!table)
    return false;
  auto buttonsForPath = props->findChildren<QPushButton *>();
  for (auto button : buttonsForPath)
    if (button->text() == "+ Point") {
      button->click();
      button->click();
    }
  auto model = table->model();
  if (model->rowCount() != 2 || !model->setData(model->index(1, 1), -12.5) ||
      !model->setData(model->index(1, 0), 250) ||
      model->setData(model->index(0, 0), 300) || seq.steps.at(r).ms != 250 ||
      seq.steps.at(r).samples[1].point.x() != -12.5)
    return false;
  auto previewPath = qEnvironmentVariable("CTASK_MOTION_PREVIEW");
  if (!previewPath.isEmpty()) {
    QApplication::processEvents();
    grab().save(previewPath);
  }
  QFile motionLog(dir.filePath("libinput"));
  if (!motionLog.open(QIODevice::WriteOnly))
    return false;
  motionLog.write("#!/bin/sh\n"
                  "echo 'event1 DEVICE_ADDED keyboard cap:kp'\n"
                  "echo 'event2 POINTER_MOTION +0.030s 1.0/2.0'\n"
                  "echo 'event2 POINTER_MOTION +0.032s -1.0/2.0'\n"
                  "echo 'event2 POINTER_MOTION +0.035s 10.0/1.0'\n"
                  "echo 'event1 KEYBOARD_KEY +0.150s KEY_F8 (66) pressed'\n");
  motionLog.close();
  QTimer::singleShot(0, this, [] {
    auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    if (!dialog)
      return;
    auto interval = dialog->findChild<QSpinBox *>();
    if (!interval || !interval->isVisible()) {
      dialog->reject();
      return;
    }
    interval->setValue(10);
    dialog->accept();
  });
  for (auto button : buttonsForPath)
    if (button->text() == "Record motion…")
      button->click();
  if (!recorder)
    return false;
  connect(recorder, &Recorder::ended, &loop, &QEventLoop::quit);
  QTimer::singleShot(4000, &loop, &QEventLoop::quit);
  loop.exec();
  bool recorded = !recorder && currentRow() == r && seq.steps.size() == before + 6 &&
         seq.steps.at(r).samples.size() == 2 &&
         seq.steps.at(r).samples.last().point == QPointF(10, 5) &&
         seq.steps.at(r).ms == 5;
  if (!recorded)
    return false;
  list->setCurrentItem(rows.at(1));
  const int size = seq.blockSize(1);
  duplicate();
  auto name = props->findChild<QLineEdit *>();
  if (!name || currentRow() != 1 + size)
    return false;
  name->setText("Another folder");
  moveStep(-1);
  if (currentRow() != 1 || seq.steps.at(1).content != "Another folder" ||
      seq.blockSize(1) != size)
    return false;
  moveStep(1);
  if (currentRow() != 1 + size || seq.steps.at(1).content != "Recording 1" ||
      !copy.decode(seq.encode()))
    return false;
  seq.steps={Step{Delay}};
  reload(0);
  setStopKey("F12");
  if(!stopBtn->shortcuts().contains(QKeySequence("F12"))) return false;
  start(false);
  if(!playbackStop || !runner.isRunning()) return false;
  emit playbackStop->pressed();
  if(!stopping || !runner.wait(1500)) return false;
  QApplication::processEvents();
  return playbackStop==nullptr;

}
