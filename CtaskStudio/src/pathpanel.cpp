#include "pathpanel.h"
#include <QtWidgets>

// A virtual table avoids allocating one widget per recorded coordinate.
class Points final : public QAbstractTableModel {
public:
  Step &step;
  Points(Step &s, QObject *parent) : QAbstractTableModel(parent), step(s) {}
  int rowCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : step.samples.size();
  }
  int columnCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : 3;
  }
  QVariant headerData(int section, Qt::Orientation o, int role) const override {
    if (role != Qt::DisplayRole)
      return {};
    if (o == Qt::Vertical)
      return section + 1;
    return QStringList{"Time (ms)", "X", "Y"}.value(section);
  }
  Qt::ItemFlags flags(const QModelIndex &i) const override {
    return QAbstractTableModel::flags(i) | Qt::ItemIsEditable;
  }
  QVariant data(const QModelIndex &i, int role) const override {
    if (!i.isValid() || (role != Qt::DisplayRole && role != Qt::EditRole))
      return {};
    const auto &sample = step.samples.at(i.row());
    if (i.column() == 0)
      return sample.at;
    return i.column() == 1 ? sample.point.x() : sample.point.y();
  }
  bool setData(const QModelIndex &i, const QVariant &value, int role) override {
    if (role != Qt::EditRole || !i.isValid())
      return false;
    const int row = i.row();
    if (i.column() == 0) {
      const int ms = value.toInt();
      if (ms < (row ? step.samples.at(row - 1).at : 0) ||
          ms > (row + 1 < rowCount() ? step.samples.at(row + 1).at : 600000))
        return false;
      step.samples[row].at = ms;
    } else {
      const double v = value.toDouble();
      if (!qIsFinite(v) || v < (step.relativePath ? -65535 : 0) || v > 65535)
        return false;
      if (i.column() == 1)
        step.samples[row].point.setX(v);
      else
        step.samples[row].point.setY(v);
    }
    emit dataChanged(i, i);
    return true;
  }
  void insert(int row) {
    MotionSample s{0, {}};
    if (row > 0)
      s = step.samples.at(row - 1);
    int end =
        row < rowCount() ? step.samples.at(row).at : qMin(600000, s.at + 100);
    s.at = row < rowCount() ? (s.at + end) / 2 : end;
    beginInsertRows({}, row, row);
    step.samples.insert(row, s);
    endInsertRows();
  }
  void erase(int row) {
    if (row < 0 || row >= rowCount())
      return;
    beginRemoveRows({}, row, row);
    step.samples.removeAt(row);
    endRemoveRows();
  }
};

class PointDelegate final : public QStyledItemDelegate {
  Points *model;

public:
  explicit PointDelegate(Points *m) : QStyledItemDelegate(m), model(m) {}
  QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                        const QModelIndex &i) const override {
    if (!i.column()) {
      auto editor = new QSpinBox(parent);
      const auto &samples = model->step.samples;
      editor->setRange(i.row() ? samples.at(i.row() - 1).at : 0,
                       i.row() + 1 < samples.size() ? samples.at(i.row() + 1).at
                                                    : 600000);
      return editor;
    }
    auto editor = new QDoubleSpinBox(parent);
    editor->setRange(model->step.relativePath ? -65535 : 0, 65535);
    editor->setDecimals(2);
    return editor;
  }
};

class TracePreview final : public QWidget {
  Step &step;

public:
  explicit TracePreview(Step &s) : step(s) { setMinimumHeight(110); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    p.setPen(palette().text().color());
    if (step.samples.isEmpty()) {
      p.drawText(rect(), Qt::AlignCenter, "Record or add points");
      return;
    }
    QPolygonF points;
    if (step.relativePath)
      points.append(QPointF());
    for (const auto &sample : std::as_const(step.samples))
      points.append(sample.point);
    auto bounds = points.boundingRect();
    const double scale = qMin((width() - 24) / qMax(1., bounds.width()),
                              (height() - 24) / qMax(1., bounds.height()));
    for (auto &point : points)
      point = (point - bounds.center()) * scale + QPointF(rect().center());
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette().highlight(), 1.8));
    p.drawPolyline(points);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#16a379"));
    p.drawEllipse(points.first(), 5, 5);
    p.setBrush(QColor("#e26836"));
    p.drawEllipse(points.last(), 4, 4);
  }
};

PathPanel::PathPanel(Step &s, int capacity) {
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  auto record =
      new QPushButton(QIcon::fromTheme("media-record"), "Record motion…");
  record->setEnabled(capacity > 0);
  connect(record, &QPushButton::clicked, this, &PathPanel::recordRequested);
  layout->addWidget(record);
  auto preview = new TracePreview(s);
  preview->setToolTip("Green marks the start and orange marks the end.");
  layout->addWidget(preview);
  auto reference = new QComboBox;
  reference->addItems({"Relative to start", "Screen coordinates"});
  reference->setCurrentIndex(s.relativePath ? 0 : 1);
  layout->addWidget(reference);
  auto model = new Points(s, this);
  auto table = new QTableView;
  table->setModel(model);
  table->setItemDelegate(new PointDelegate(model));
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->verticalHeader()->setDefaultSectionSize(24);
  table->setMinimumHeight(164);
  table->setSelectionMode(QAbstractItemView::SingleSelection);
  table->setAlternatingRowColors(true);
  table->setAccessibleName("Path points");
  layout->addWidget(table);
  auto buttons = new QHBoxLayout;
  auto add = new QPushButton("+ Point");
  auto del = new QPushButton("Remove");
  buttons->addWidget(add);
  buttons->addWidget(del);
  layout->addLayout(buttons);
  layout->addWidget(new QLabel("Playback duration"));
  auto duration = new QSpinBox;
  duration->setRange(0, 600000);
  duration->setSuffix(" ms");
  duration->setValue(s.ms);
  layout->addWidget(duration);
  auto info = new QLabel("Double-click to edit. Time starts at the beginning of the path.");
  info->setWordWrap(true);
  layout->addWidget(info);
  connect(duration, &QSpinBox::valueChanged, this, [this, &s](int ms) {
    s.ms = ms;
    emit changed();
  });
  connect(reference, &QComboBox::currentIndexChanged, this, [=, &s](int index) {
    if (index == 1) {
      for (const auto &v : std::as_const(s.samples)) {
        if (v.point.x() < 0 || v.point.y() < 0) {
          reference->setCurrentIndex(0);
          QMessageBox::information(
              this, "Screen coordinates",
              "Fix negative points before switching to screen coordinates.");
          return;
        }
      }
    }
    s.relativePath = index == 0;
    preview->update();
    emit changed();
  });
  auto update = [=, &s] {
    add->setEnabled(model->rowCount() < capacity);
    del->setEnabled(model->rowCount() > 0);
    preview->update();
    duration->setValue(s.samples.isEmpty() ? 0 : s.samples.last().at);
    emit changed();
  };
  add->setEnabled(model->rowCount() < capacity);
  del->setEnabled(model->rowCount() > 0);
  connect(model, &Points::rowsInserted, this, update);
  connect(model, &Points::rowsRemoved, this, update);
  connect(model, &Points::dataChanged, this, [=](QModelIndex i) {
    if (!i.column())
      update();
    else {
      preview->update();
      emit changed();
    }
  });
  connect(add, &QPushButton::clicked, this, [=] {
    int row = table->currentIndex().isValid() ? table->currentIndex().row() + 1
                                              : model->rowCount();
    model->insert(row);
    table->setCurrentIndex(model->index(row, 1));
  });
  connect(del, &QPushButton::clicked, this, [=] {
    int row = table->currentIndex().row();
    model->erase(row < 0 ? model->rowCount() - 1 : row);
  });
}
