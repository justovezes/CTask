#pragma once
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

// The portal receives just the requested stop shortcut. The desktop may
// reassign it, decline it or leave it unbound.
class StopShortcut final : public QObject {
  Q_OBJECT
public:
  explicit StopShortcut(QObject *parent) : QObject(parent) {}
  ~StopShortcut() override;
  void bind(QString key);
signals:
  void assigned(QString description);
  void pressed();
private slots:
  void kdePressed(QString app, QString action, qlonglong time);
  void response(uint result, QVariantMap data);
  void activated(QDBusObjectPath session, QString id, qulonglong timestamp,
                 QVariantMap options);

private:
  QString preferred, session, request, component, actionId;
  void releaseKde();
  bool bindKde(int key);
  bool bindX11(int number);
  void call(QString method, QVariantList args, QVariantMap options);
};
