#pragma once
#include "engine.h"
#include <QWidget>

class PathPanel final : public QWidget {
  Q_OBJECT
public:
  PathPanel(Step &step, int capacity);
signals:
  void changed();
  void recordRequested();
};
