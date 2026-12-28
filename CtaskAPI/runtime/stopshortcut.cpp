#include "stopshortcut.h"
#include <QGuiApplication>
#include <QKeySequence>
#include <QUuid>
#include <QtDBus>

namespace {
const QString service = "org.freedesktop.portal.Desktop";
const QString desktop = "/org/freedesktop/portal/desktop";
const QString shortcuts = "org.freedesktop.portal.GlobalShortcuts";
const QString requests = "org.freedesktop.portal.Request";
using Bindings = QList<QPair<QString, QVariantMap>>;
QString token() { return "ctask" + QUuid::createUuid().toString(QUuid::Id128); }
void closePath(QString path, QString interface) {
  if (!path.isEmpty())
    QDBusConnection::sessionBus().send(
        QDBusMessage::createMethodCall(service, path, interface, "Close"));
}
} // namespace

namespace {
const QString kdeService = "org.kde.kglobalaccel";
QDBusMessage accel(const QString &method, const QVariantList &args) {
  auto msg = QDBusMessage::createMethodCall(kdeService, "/kglobalaccel",
                                            "org.kde.KGlobalAccel", method);
  msg.setArguments(args);
  return msg;
}
} // namespace

void StopShortcut::releaseKde() {
  if (!actionId.isEmpty()) {
    QDBusConnection::sessionBus().send(
        accel("unregister", {component, actionId}));
    actionId.clear();
  }
}

bool StopShortcut::bindKde(int key) {
  auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected())
    return false;
  qDBusRegisterMetaType<QList<int>>();
  component =
      "ctaskstudio" + QString::number(QCoreApplication::applicationPid());
  actionId = "_k_session:" + token();
  const QStringList id{component, actionId, "Ctask Studio",
                       "Stop macro or recording"};
  // KGlobalAccel SetPresent | NoAutoloading. Never replace another app's
  // binding.
  const QVariant keys = QVariant::fromValue(QList<int>{key});
  if (!bus.send(accel("doRegister", {QVariant::fromValue(id)}))) {
    actionId.clear();
    return false;
  }
  QDBusReply<QList<int>> result =
      bus.call(accel("setShortcut", {QVariant::fromValue(id), keys, 6u}),
               QDBus::Block, 1000);
  if (result.isValid() && result.value().contains(key)) {
    QDBusReply<QDBusObjectPath> obj =
        bus.call(accel("getComponent", {component}), QDBus::Block, 1000);
    if (obj.isValid() &&
        bus.connect(kdeService, obj.value().path(),
                    "org.kde.kglobalaccel.Component", "globalShortcutPressed",
                    this, SLOT(kdePressed(QString, QString, qlonglong))))
      return true;
  }
  releaseKde();
  return false;
}

void StopShortcut::kdePressed(QString app, QString action, qlonglong) {
  if (!actionId.isEmpty() && app == component && action == actionId)
    emit pressed();
}

#ifdef CTASK_XCB
#include <QSocketNotifier>
#include <xcb/xcb.h>
bool StopShortcut::bindX11(int number) {
  int screen = 0;
  auto conn = xcb_connect(nullptr, &screen);
  if (!conn || xcb_connection_has_error(conn)) {
    if (conn)
      xcb_disconnect(conn);
    return false;
  }
  const auto *setup = xcb_get_setup(conn);
  auto roots = xcb_setup_roots_iterator(setup);
  while (screen-- > 0 && roots.rem)
    xcb_screen_next(&roots);
  const int count = setup->max_keycode - setup->min_keycode + 1;
  auto map = xcb_get_keyboard_mapping_reply(
      conn, xcb_get_keyboard_mapping(conn, setup->min_keycode, count), nullptr);
  int code = 0;
  if (map && map->keysyms_per_keycode) {
    auto symbols = xcb_get_keyboard_mapping_keysyms(map);
    for (int i = 0; i < count; i++)
      if (symbols[i * map->keysyms_per_keycode] == unsigned(0xffbd + number)) {
        code = setup->min_keycode + i;
        break;
      }
  }
  free(map);
  if (!code || !roots.rem) {
    xcb_disconnect(conn);
    return false;
  }
  // Reserve just this key, including the Num Lock and Caps Lock variants.
  for (int mods : {0, 2, 16, 18}) {
    auto err = xcb_request_check(
        conn, xcb_grab_key_checked(conn, 0, roots.data->root, mods, code,
                                   XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC));
    if (err) {
      free(err);
      xcb_disconnect(conn);
      return false;
    }
  }
  auto notifier = new QSocketNotifier(xcb_get_file_descriptor(conn),
                                      QSocketNotifier::Read, this);
  connect(notifier, &QObject::destroyed, [conn] { xcb_disconnect(conn); });
  connect(notifier, &QSocketNotifier::activated, this, [this, conn, notifier] {
    while (auto event = xcb_poll_for_event(conn)) {
      bool down = event->response_type == XCB_KEY_PRESS;
      free(event);
      if (down) {
        notifier->setEnabled(false);
        emit pressed();
        return;
      }
    }
    if (xcb_connection_has_error(conn))
      notifier->setEnabled(false);
  });
  return true;
}
#endif

StopShortcut::~StopShortcut() {
  releaseKde();
  closePath(request, requests);
  closePath(session, "org.freedesktop.portal.Session");
}

void StopShortcut::bind(QString key) {
  if (QGuiApplication::platformName() == "offscreen")
    return;
  int number = key.mid(1).toInt();
  if (number < 1 || number > 12 || key != "F" + QString::number(number))
    return;
  if (qEnvironmentVariable("XDG_CURRENT_DESKTOP")
          .contains("KDE", Qt::CaseInsensitive) &&
      bindKde(Qt::Key_F1 + number - 1)) {
    emit assigned(key);
    return;
  }
#ifdef CTASK_XCB
  if (QGuiApplication::platformName() == "xcb" &&
      qEnvironmentVariable("XDG_SESSION_TYPE") != "wayland" &&
      bindX11(number)) {
    emit assigned(key);
    return;
  }
#endif
  preferred = key;
  auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected())
    return;
  qDBusRegisterMetaType<Bindings>();
  bus.connect(
      service, desktop, shortcuts, "Activated", this,
      SLOT(activated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
  call("CreateSession", {}, {{"session_handle_token", token()}});
}

void StopShortcut::call(QString method, QVariantList args,
                        QVariantMap options) {
  auto bus = QDBusConnection::sessionBus();
  const QString id = token();
  request = desktop + "/request/" + bus.baseService().mid(1).replace('.', '_') +
            "/" + id;
  if (!bus.connect(service, request, requests, "Response", this,
                   SLOT(response(uint, QVariantMap))))
    return;
  options["handle_token"] = id;
  args.append(options);
  auto message =
      QDBusMessage::createMethodCall(service, desktop, shortcuts, method);
  message.setArguments(args);
  bus.asyncCall(message);
}

void StopShortcut::response(uint result, QVariantMap data) {
  QDBusConnection::sessionBus().disconnect(service, request, requests,
                                           "Response", this,
                                           SLOT(response(uint, QVariantMap)));
  request.clear();
  if (result)
    return;
  if (session.isEmpty()) {
    session = data.value("session_handle").toString();
    if (!session.startsWith(desktop + "/session/")) {
      session.clear();
      return;
    }
    Bindings bindings = {
        {"stop-" + preferred,
         {{"description", "Stop Ctask Studio macro or recording"},
          {"preferred_trigger", preferred}}}};
    call("BindShortcuts",
         {QVariant::fromValue(QDBusObjectPath(session)),
          QVariant::fromValue(bindings), QString()},
         {});
    return;
  }
  const auto bindings = qdbus_cast<Bindings>(data.value("shortcuts"));
  for (const auto &item : bindings) {
    auto name = item.second.value("trigger_description").toString();
    if (item.first == "stop-" + preferred && !name.isEmpty())
      emit assigned(name);
  }
}

void StopShortcut::activated(QDBusObjectPath path, QString id, qulonglong,
                             QVariantMap) {
  if (id == "stop-" + preferred && !session.isEmpty() && session == path.path())
    emit pressed();
}
