/* Ctask v0.4.0
MIT License

Copyright (c) 2026 Justo Vezes

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
#ifndef CTASK_H
#define CTASK_H
// Define CTASK_IMPLEMENTATION in one C file. Build with -std=gnu11 -lpng
// and -ltesseract (or define CTASK_NO_OCR everywhere to omit Tesseract).
#define CTASK_VERSION "0.4.0"
#include <linux/input-event-codes.h>
#include <stddef.h>

typedef enum {
  CTASK_OK,
  CTASK_INVALID,
  CTASK_BOUNDS,
  CTASK_MEMORY,
  CTASK_IMAGE,
  CTASK_MISSING,
  CTASK_FAILED,
  CTASK_TIMEOUT,
  CTASK_SYSTEM,
  CTASK_OCR_ERROR,
  CTASK_CANCELLED,
  CTASK_UNSUPPORTED_TEXT,
  CTASK_NO_KDOTOOL,
  CTASK_POSITION
} ct_status;
typedef enum {
  CTASK_SCREEN_AUTO,
  CTASK_GRIM,
  CTASK_SPECTACLE,
  CTASK_GNOME,
  CTASK_SCROT,
  CTASK_IMPORT,
  CTASK_PIPEWIRE,
  CTASK_PIPEWIRE_WINDOW
} ct_screen;
typedef enum { CTASK_INPUT_AUTO, CTASK_YDOTOOL, CTASK_XDOTOOL, CTASK_UINPUT } ct_input;
typedef enum { CTASK_UP, CTASK_DOWN, CTASK_TAP } ct_action;
typedef struct {
  unsigned char r, g, b, a;
} ct_pixel;
typedef struct {
  int x, y, width, height;
} ct_rect;
// Initialize with {0}. Owns its pixels. Do not shallow-copy.
typedef struct {
  int width, height;
  ct_pixel *pixels;
} ct_frame;

const char *ct_error(ct_status status);
void ct_clear(ct_frame *frame);
// Successful calls replace the previous frame. Failures leave it intact.
ct_status ct_load(ct_frame *frame, const char *png_path);
ct_status ct_capture(ct_frame *frame, ct_screen backend);
// Release the shared portal session and virtual devices when finished.
void ct_capture_close(void);
void ct_input_close(void);
// Set the logical desktop size before absolute uinput motion.
ct_status ct_uinput_size(int width, int height);
ct_status ct_get_pixel(const ct_frame *frame, int x, int y, ct_pixel *out);
// Compare RGB channels, ignoring alpha. 0 means exact, 100 accepts all.
int ct_color_matches(ct_pixel actual, ct_pixel expected, double tolerance_pct);
// Uses Linux KEY_* codes. Pair each DOWN with UP on the same backend.
ct_status ct_key(ct_input backend, unsigned code, ct_action action);
// Physical typing supports US and Brazilian ABNT2. Override with CTASK_LAYOUT=br or us.
#define CTASK_TYPE_DELAY_MS 45
ct_status ct_type_text(ct_input backend, const char *text);
// Wait only between characters. Zero disables the extra delay.
ct_status ct_type_text_with_delay(ct_input backend, const char *text, int delay_ms);
// Replaces the clipboard and sends Ctrl+V. Up to 4096 UTF-8 bytes.
ct_status ct_paste_text(ct_input backend, const char *text);
// Use BTN_LEFT, BTN_RIGHT, BTN_MIDDLE, BTN_SIDE or BTN_EXTRA.
ct_status ct_mouse_button(ct_input backend, unsigned button, ct_action action);
// Scroll one detent. Positive means up (or right for horizontal scrolling).
ct_status ct_scroll(ct_input backend, int horizontal, int direction);
ct_status ct_drag_mouse(ct_input backend, unsigned button, int ax, int ay,
                        int bx, int by, int duration_ms);
// Move by signed input units. Pointer acceleration can affect the result.
ct_status ct_move_by(ct_input backend, int dx, int dy);
// Move from the current pointer position. Zero duration goes directly to X/Y.
ct_status ct_move_to(ct_input backend, int x, int y, int duration_ms);
// Logical desktop coordinates. KDE uses kdotool for timed moves
// from the current position and for ydotool feedback. Zero duration jumps directly to B.
ct_status ct_move_mouse(ct_input backend, int ax, int ay, int bx, int by,
                        int duration_ms);
// Return nonzero to stop before the next text block or pointer update.
typedef int (*ct_cancel_fn)(void *user);
ct_status ct_delay(int ms, ct_cancel_fn cancel, void *user);
// Up to four modifiers. Release in reverse order even on cancellation.
ct_status ct_key_combo(ct_input backend, unsigned key, const unsigned *mods,
                       size_t count, int hold_ms, ct_cancel_fn cancel, void *user);
// Absolute coordinates or accumulated offsets. Times are scaled to ms.
typedef struct { int at, x, y; } ct_sample;
ct_status ct_mouse_path(ct_input backend, const ct_sample *points, size_t count,
                        int relative, int ms, ct_cancel_fn cancel, void *user);
ct_status ct_move_to_interruptible(ct_input backend, int x, int y,
                                   int duration_ms, ct_cancel_fn cancel,
                                   void *user);
ct_status ct_drag_mouse_interruptible(ct_input backend, unsigned button,
                                      int ax, int ay, int bx, int by,
                                      int duration_ms, ct_cancel_fn cancel,
                                      void *user);
ct_status ct_type_text_with_delay_interruptible(ct_input backend, const char *text,
                                                int delay_ms, ct_cancel_fn cancel,
                                                void *user);
ct_status ct_type_text_interruptible(ct_input backend, const char *text,
                                     ct_cancel_fn cancel, void *user);
ct_status ct_move_mouse_interruptible(ct_input backend, int ax, int ay,
                                      int bx, int by, int duration_ms,
                                      ct_cancel_fn cancel, void *user);
#ifndef CTASK_NO_OCR
typedef struct ct_ocr ct_ocr;
ct_status ct_ocr_open(ct_ocr **out, const char *languages);
void ct_ocr_close(ct_ocr *engine);
// On success release *out with ct_free_text.
ct_status ct_read_text(ct_ocr *engine, const ct_frame *frame, ct_rect region,
                       char **out);
void ct_free_text(char *text);
#endif

#ifdef CTASK_IMPLEMENTATION
#include <errno.h>
#include <limits.h>
#include <png.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
#ifndef CTASK_TIMEOUT_MS
#define CTASK_TIMEOUT_MS 10000
#endif
_Static_assert(CTASK_TIMEOUT_MS > 0 && CTASK_TIMEOUT_MS <= INT_MAX,
               "Invalid CTASK_TIMEOUT_MS");
_Static_assert(sizeof(ct_pixel) == 4, "Requires packed RGBA");

const char *ct_error(ct_status s) {
  static const char *const messages[] = {"success",
                                         "invalid argument",
                                         "outside frame",
                                         "out of memory",
                                         "invalid, oversized or unreadable PNG",
                                         "backend unavailable",
                                         "backend failed",
                                         "backend timed out",
                                         "system error",
                                         "OCR failed",
                                         "cancelled",
                                         "unsupported text for this keyboard backend",
                                         "kdotool required for KDE Wayland pointer positioning",
                                         "unable to verify pointer position"};
  return (unsigned)s < sizeof(messages) / sizeof(*messages) ? messages[s]
                                                            : "unknown error";
}
void ct_clear(ct_frame *f) {
  if (f) {
    free(f->pixels);
    *f = (ct_frame){0};
  }
}
static int ct_dimensions(unsigned w, unsigned h) {
  return w && h && w <= INT_MAX / 4 && h <= INT_MAX &&
         (uint64_t)w * h <= 67108864;
}
ct_status ct_load(ct_frame *f, const char *path) {
  if (!f || !path || !*path)
    return CTASK_INVALID;
  png_image p = {0};
  p.version = PNG_IMAGE_VERSION;
  ct_status result = CTASK_IMAGE;
  if (!png_image_begin_read_from_file(&p, path) ||
      !ct_dimensions(p.width, p.height))
    goto cleanup;
  p.format = PNG_FORMAT_RGBA;
  ct_pixel *data = malloc(PNG_IMAGE_SIZE(p));
  if (!data) {
    result = CTASK_MEMORY;
    goto cleanup;
  }
  if (!png_image_finish_read(&p, NULL, data, 0, NULL)) {
    free(data);
    goto cleanup;
  }
  ct_clear(f);
  *f = (ct_frame){(int)p.width, (int)p.height, data};
  result = CTASK_OK;
cleanup:
  png_image_free(&p);
  return result;
}
static ct_status ct_region(const ct_frame *f, ct_rect r) {
  if (!f || !f->pixels || !ct_dimensions(f->width, f->height))
    return CTASK_INVALID;
  if (r.x < 0 || r.y < 0 || r.width <= 0 || r.height <= 0 ||
      r.x > f->width - r.width || r.y > f->height - r.height)
    return CTASK_BOUNDS;
  return CTASK_OK;
}
ct_status ct_get_pixel(const ct_frame *f, int x, int y, ct_pixel *out) {
  if (!out)
    return CTASK_INVALID;
  ct_status s = ct_region(f, (ct_rect){x, y, 1, 1});
  if (!s)
    *out = f->pixels[(size_t)y * f->width + x];
  return s;
}

int ct_color_matches(ct_pixel actual, ct_pixel expected, double tolerance_pct) {
  if (!(tolerance_pct >= 0 && tolerance_pct <= 100))
    return 0;
  int difference = abs(actual.r - expected.r);
  int green = abs(actual.g - expected.g);
  int blue = abs(actual.b - expected.b);
  if (difference < green)
    difference = green;
  if (difference < blue)
    difference = blue;
  return difference * 100.0 / 255 <= tolerance_pct;
}

static void ct_pause(void) {
  struct timespec t = {0, 10000000};
  while (nanosleep(&t, &t) < 0 && errno == EINTR) {
  }
}
static ct_status ct_spawn(char *const argv[], const posix_spawn_file_actions_t *actions) {
  pid_t pid;
  struct timespec start, now;
  if (clock_gettime(CLOCK_MONOTONIC, &start))
    return CTASK_SYSTEM;
  int e = posix_spawnp(&pid, argv[0], actions, NULL, argv, environ);
  if (e)
    return e == ENOENT ? CTASK_MISSING : CTASK_SYSTEM;
  for (;;) {
    int status;
    pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid)
      return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? CTASK_OK
                                                           : CTASK_FAILED;
    if (done < 0 && errno != EINTR)
      return CTASK_SYSTEM;
    int failed = clock_gettime(CLOCK_MONOTONIC, &now);
    if (failed || (int64_t)(now.tv_sec - start.tv_sec) * 1000 +
                          (now.tv_nsec - start.tv_nsec) / 1000000 >=
                      CTASK_TIMEOUT_MS) {
      kill(pid, SIGKILL);
      while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {
      }
      return failed ? CTASK_SYSTEM : CTASK_TIMEOUT;
    }
    ct_pause();
  }
}
static ct_status ct_run(char *const argv[]) {
  return ct_spawn(argv, NULL);
}
// Long-lived helpers share a private, full-duplex socket on stdin. No
// screenshots or portal credentials are passed on the command line.
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
typedef struct {
  pid_t pid;
  int fd;
} ct_worker;

static void ct_stop(ct_worker *w) {
  if (!w->pid)
    return;
  close(w->fd);
  for (int i = 0; i < 10; i++) {
    pid_t done = waitpid(w->pid, NULL, WNOHANG);
    if (done == w->pid || (done < 0 && errno == ECHILD))
      goto stopped;
    ct_pause();
  }
  kill(w->pid, SIGKILL);
  while (waitpid(w->pid, NULL, 0) < 0 && errno == EINTR) {
  }
stopped:
  *w = (ct_worker){0};
}

static ct_status ct_start(ct_worker *w, const char *script, const char *arg) {
  int sv[2];
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv))
    return CTASK_SYSTEM;
  if (fcntl(sv[0], F_SETFL, O_NONBLOCK) < 0) {
    close(sv[0]);
    close(sv[1]);
    return CTASK_SYSTEM;
  }
  posix_spawn_file_actions_t a;
  int e = posix_spawn_file_actions_init(&a);
  if (!e) {
    e = posix_spawn_file_actions_adddup2(&a, sv[1], STDIN_FILENO);
    char *argv[] = {"python3", "-I", "-c", (char *)script, (char *)arg, NULL};
    pid_t pid;
    if (!e)
      e = posix_spawnp(&pid, argv[0], &a, NULL, argv, environ);
    if (!e)
      *w = (ct_worker){pid, sv[0]};
    posix_spawn_file_actions_destroy(&a);
  }
  close(sv[1]);
  if (e)
    close(sv[0]);
  return !e ? CTASK_OK : e == ENOENT ? CTASK_MISSING : CTASK_SYSTEM;
}

static int64_t ct_millis(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t))
    return -1;
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
// Suppress only the SIGPIPE generated by this thread's write. Leave the
// application's signal handler and any already pending signal intact.
static ssize_t ct_write_worker(int fd, const void *p, size_t size) {
  sigset_t mask, old, pending;
  sigemptyset(&mask);
  sigaddset(&mask, SIGPIPE);
  if (pthread_sigmask(SIG_BLOCK, &mask, &old)) {
    errno = EIO;
    return -1;
  }
  int was_pending = sigpending(&pending) || sigismember(&pending, SIGPIPE);
  ssize_t n = write(fd, p, size);
  int error = errno;
  if (n < 0 && error == EPIPE && !was_pending) {
    struct timespec zero = {0};
    while (sigtimedwait(&mask, NULL, &zero) < 0 && errno == EINTR) {
    }
  }
  pthread_sigmask(SIG_SETMASK, &old, NULL);
  errno = error;
  return n;
}
static ct_status ct_io(ct_worker *w, void *data, size_t bytes, int output,
                       int64_t deadline) {
  unsigned char *p = data;
  struct pollfd fd = {w->fd, output ? POLLOUT : POLLIN, 0};
  while (bytes) {
    int64_t now = ct_millis(), left = deadline - now;
    if (now < 0)
      return CTASK_SYSTEM;
    if (left <= 0)
      return CTASK_TIMEOUT;
    int ready = poll(&fd, 1, left > INT_MAX ? INT_MAX : (int)left);
    if (!ready)
      return CTASK_TIMEOUT;
    if (ready < 0) {
      if (errno == EINTR)
        continue;
      return CTASK_SYSTEM;
    }
    ssize_t n =
        output ? ct_write_worker(w->fd, p, bytes) : read(w->fd, p, bytes);
    if (n < 0 && (errno == EINTR || errno == EAGAIN))
      continue;
    if (n <= 0)
      return CTASK_FAILED;
    p += n;
    bytes -= (size_t)n;
  }
  return CTASK_OK;
}

// One portal session per process. Serialize reads so each request receives
// one complete frame, even when multiple threads sample the screen.
static pthread_mutex_t ct_stream_lock = PTHREAD_MUTEX_INITIALIZER;
static ct_worker ct_stream;
static ct_screen ct_source;
void ct_capture_close(void) {
  pthread_mutex_lock(&ct_stream_lock);
  ct_stop(&ct_stream);
  pthread_mutex_unlock(&ct_stream_lock);
}

static ct_status ct_stream_read(ct_frame *f, ct_screen source) {
  static const char script[] =
      "import os,struct,sys\n"
      "out=open(0,'wb',closefd=False)\n"
      "if not sys.stdin.buffer.read(1): sys.exit()\n"
      "def reply(w,h=0):\n"
      "    out.write(struct.pack('=II',w,h))\n"
      "    out.flush()\n"
      "try:\n"
      "    import gi\n"
      "    gi.require_version('Gst','1.0')\n"
      "    from gi.repository import Gio,GLib,Gst\n"
      "    Gst.init(None)\n"
      "    if not all(Gst.ElementFactory.find(n) for n in "
      "('pipewiresrc','videoconvert','appsink')):\n"
      "        raise ImportError\n"
      "except (ImportError,ValueError,RuntimeError):\n"
      "    reply(0,1)\n"
      "    sys.exit()\n"
      "try:\n"
      "    bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)\n"
      "except GLib.Error:\n"
      "    reply(0,1)\n"
      "    sys.exit()\n"
      "name='org.freedesktop.portal.Desktop'\n"
      "path='/org/freedesktop/portal/desktop'\n"
      "iface='org.freedesktop.portal.ScreenCast'\n"
      "V=GLib.Variant\n"
      "def request(method,sig,*args,**opts):\n"
      "    token='ct'+os.urandom(8).hex()\n"
      "    opts['handle_token']=V('s',token)\n"
      "    results={}\n"
      "    def response(c,s,p,i,m,v):\n"
      "        results[p]=v.unpack()\n"
      "    "
      "sub=bus.signal_subscribe(name,'org.freedesktop.portal.Request','"
      "Response',None,None,0,response)\n"
      "    try:\n"
      "        params=V('('+sig+'a{sv})',(*args,opts))\n"
      "        "
      "handle,=bus.call_sync(name,path,iface,method,params,None,0,5000,None)."
      "unpack()\n"
      "        while handle not in results:\n"
      "            GLib.MainContext.default().iteration(True)\n"
      "        code,data=results[handle]\n"
      "        if code:\n"
      "            reply(0,2 if code==1 else 3)\n"
      "            sys.exit()\n"
      "        return data\n"
      "    finally:\n"
      "        bus.signal_unsubscribe(sub)\n"
      "try:\n"
      "    "
      "session=request('CreateSession','',session_handle_token=V('s','ct'+os."
      "urandom(8).hex()))['session_handle']\n"
      "except GLib.Error as e:\n"
      "    if Gio.DBusError.get_remote_error(e) in "
      "('org.freedesktop.DBus.Error.ServiceUnknown','org.freedesktop.DBus."
      "Error.UnknownMethod','org.freedesktop.DBus.Error.UnknownInterface'):\n"
      "        reply(0,1)\n"
      "        sys.exit()\n"
      "    raise\n";
  // Keep each literal within the C11 minimum supported string length.
  static const char capture[] =
      "options={'types':V('u',int(sys.argv[1]))}\n"
      "cache=None\n"
      "if sys.argv[1]=='1':\n"
      "    try:\n"
      "        version,=bus.call_sync(name,path,'org.freedesktop.DBus.Properties',\n"
      "            'Get',V('(ss)',(iface,'version')),None,0,5000,None).unpack()\n"
      "        if version>=4:\n"
      "            import fcntl\n"
      "            folder=os.path.join(GLib.get_user_state_dir(),'ctask')\n"
      "            os.makedirs(folder,mode=0o700,exist_ok=True)\n"
      "            lock=open(os.path.join(folder,'monitor.lock'),'a')\n"
      "            fcntl.flock(lock,fcntl.LOCK_EX)\n"
      "            cache=Gio.File.new_for_path(os.path.join(folder,'monitor.token'))\n"
      "            options['persist_mode']=V('u',2)\n"
      "            _,raw,_=cache.load_contents(None)\n"
      "            if raw and len(raw)<=4096 and b'\\0' not in raw:\n"
      "                options['restore_token']=V('s',raw.decode())\n"
      "    except (GLib.Error,OSError,UnicodeError,AttributeError):\n"
      "        pass\n"
      "request('SelectSources','o',session,**options)\n"
      "started=request('Start','os',session,'')\n"
      "if cache:\n"
      "    try:\n"
      "        token=started.get('restore_token')\n"
      "        if token:\n"
      "            flags=Gio.FileCreateFlags\n"
      "            cache.replace_contents(token.encode(),None,False,\n"
      "                flags.PRIVATE|flags.REPLACE_DESTINATION,None)\n"
      "        else:\n"
      "            cache.delete(None)\n"
      "    except GLib.Error:\n"
      "        pass\n"
      "    finally:\n"
      "        lock.close()\n"
      "node=started['streams'][0][0]\n"
      "res,fds=bus.call_with_unix_fd_list_sync(name,path,iface,'"
      "OpenPipeWireRemote',V('(oa{sv})',(session,{})),None,0,5000,None,None)\n"
      "fd=fds.get(res.unpack()[0])\n"
      "pipe=Gst.parse_launch(f'pipewiresrc fd={fd} path={node} "
      "keepalive-time=100 ! videoconvert ! video/x-raw,format=RGBA ! appsink "
      "name=out max-buffers=1 drop=true sync=false')\n"
      "sink=pipe.get_by_name('out')\n"
      "pipe.set_state(Gst.State.PLAYING)\n"
      "try:\n"
      "    while True:\n"
      "        sample=sink.emit('try-pull-sample',5*Gst.SECOND)\n"
      "        if not sample: break\n"
      "        caps=sample.get_caps().get_structure(0)\n"
      "        w,h=caps.get_value('width'),caps.get_value('height')\n"
      "        buf=sample.get_buffer()\n"
      "        if buf.get_size()!=w*h*4 or w*h>67108864: break\n"
      "        reply(w,h)\n"
      "        out.write(buf.extract_dup(0,w*h*4))\n"
      "        out.flush()\n"
      "        sample=buf=None\n"
      "        if not sys.stdin.buffer.read(1): break\n"
      "finally:\n"
      "    pipe.set_state(Gst.State.NULL)\n";
  static int registered;
  if (!registered) {
    if (atexit(ct_capture_close))
      return CTASK_SYSTEM;
    registered = 1;
  }
  if (ct_source != source)
    ct_stop(&ct_stream);
  int opening = !ct_stream.pid;
  if (opening) {
    char helper[sizeof(script) + sizeof(capture) - 1];
    memcpy(helper, script, sizeof(script) - 1);
    memcpy(helper + sizeof(script) - 1, capture, sizeof(capture));
    ct_status s = ct_start(&ct_stream, helper,
                           source == CTASK_PIPEWIRE_WINDOW ? "2" : "1");
    if (s)
      return s;
    ct_source = source;
  }
  // Leave time for the user to choose a source on the first call.
  int64_t deadline = ct_millis() + (opening ? 60000 : CTASK_TIMEOUT_MS);
  uint32_t size[2] = {0};
  char request = 'F';
  ct_status s = ct_io(&ct_stream, &request, 1, 1, deadline);
  if (!s)
    s = ct_io(&ct_stream, size, sizeof(size), 0, deadline);
  if (!s && !size[0])
    s = size[1] == 1   ? CTASK_MISSING
        : size[1] == 2 ? CTASK_CANCELLED
                       : CTASK_FAILED;
  if (!s && !ct_dimensions(size[0], size[1]))
    s = CTASK_IMAGE;
  if (!s) {
    size_t bytes = (size_t)size[0] * size[1] * sizeof(ct_pixel);
    ct_pixel *pixels = malloc(bytes);
    s = pixels ? ct_io(&ct_stream, pixels, bytes, 0, deadline) : CTASK_MEMORY;
    if (!s) {
      ct_clear(f);
      *f = (ct_frame){(int)size[0], (int)size[1], pixels};
      return CTASK_OK;
    }
    free(pixels);
  }
  ct_stop(&ct_stream);
  return s;
}

static ct_status ct_stream_frame(ct_frame *f, ct_screen source) {
  pthread_mutex_lock(&ct_stream_lock);
  ct_status s = ct_stream_read(f, source);
  pthread_mutex_unlock(&ct_stream_lock);
  return s;
}

static const char *ct_env(const char *name) {
  const char *value = getenv(name);
  return value ? value : "";
}

// XDG_CURRENT_DESKTOP is a colon-separated list. Session names can also
// be paths such as /usr/share/wayland-sessions/plasma.desktop.
static int ct_desktop_is(const char *list, const char *name) {
  size_t n = strlen(name);
  while (*list) {
    size_t len = strcspn(list, ":");
    const char *base = list;
    for (size_t i = 0; i < len; i++)
      if (list[i] == '/')
        base = list + i + 1;
    size_t size = (size_t)(list + len - base);
    if (size >= n && !strncasecmp(base, name, n) &&
        (size == n || base[n] == '-' || base[n] == '.'))
      return 1;
    if (!list[len])
      break;
    list += len + 1;
  }
  return 0;
}

static const char *ct_desktop(void) {
  const char *desktop = ct_env("XDG_CURRENT_DESKTOP");
  if (!*desktop)
    desktop = ct_env("XDG_SESSION_DESKTOP");
  if (!*desktop)
    desktop = ct_env("DESKTOP_SESSION");
  return desktop;
}

static int ct_wayland(void) {
  const char *session = ct_env("XDG_SESSION_TYPE");
  if (!strcasecmp(session, "x11"))
    return 0;
  if (!strcasecmp(session, "wayland"))
    return 1;
  // XWayland also sets DISPLAY. Do not mistake it for a full X11 session.
  if (*ct_env("WAYLAND_DISPLAY") || *ct_env("WAYLAND_SOCKET") ||
      *ct_env("SWAYSOCK") || *ct_env("HYPRLAND_INSTANCE_SIGNATURE"))
    return 1;
  const char *name = ct_desktop();
  return strstr(ct_env("DESKTOP_SESSION"), "/wayland-sessions/") != NULL ||
         ct_desktop_is(name, "sway") || ct_desktop_is(name, "hyprland") ||
         ct_desktop_is(name, "plasmawayland");
}

static const ct_screen *ct_capture_order(void) {
  static const ct_screen plasma_wl[] = {CTASK_SPECTACLE, CTASK_GRIM, 0};
  static const ct_screen gnome_wl[] = {CTASK_GNOME, 0};
  static const ct_screen wl[] = {CTASK_GRIM, CTASK_SPECTACLE, CTASK_GNOME, 0};
  static const ct_screen plasma_x[] = {CTASK_SPECTACLE, CTASK_SCROT,
                                       CTASK_IMPORT, CTASK_GNOME, 0};
  static const ct_screen gnome_x[] = {CTASK_GNOME, CTASK_SCROT, CTASK_IMPORT,
                                      CTASK_SPECTACLE, 0};
  // XFCE, Cinnamon, MATE, LXQt and i3 share the X11 root-window path.
  static const ct_screen x[] = {CTASK_SCROT, CTASK_IMPORT, CTASK_SPECTACLE,
                                CTASK_GNOME, 0};
  int wayland = ct_wayland();
  const char *desktop = ct_desktop();
  if (ct_desktop_is(desktop, "KDE") || ct_desktop_is(desktop, "plasma") ||
      ct_desktop_is(desktop, "plasmawayland"))
    return wayland ? plasma_wl : plasma_x;
  if (ct_desktop_is(desktop, "GNOME"))
    return wayland ? gnome_wl : gnome_x;
  // Sway and Hyprland support grim. Try it first on unknown compositors too.
  return wayland ? wl : x;
}
static ct_status ct_shot(ct_frame *f, ct_screen b) {
  char dir[] = "/tmp/ctask-XXXXXX";
  if (!mkdtemp(dir))
    return CTASK_SYSTEM;
  char path[sizeof(dir) + 16];
  snprintf(path, sizeof(path), "%s/screen.png", dir);
  char *commands[][8] = {[CTASK_GRIM] = {"grim", path},
                         [CTASK_SPECTACLE] = {"spectacle", "--new-instance",
                                              "--background", "--nonotify",
                                              "--fullscreen", "--output", path},
                         [CTASK_GNOME] = {"gnome-screenshot", "-f", path},
                         [CTASK_SCROT] = {"scrot", path},
                         [CTASK_IMPORT] = {"import", "-window", "root", path}};
  ct_status s = ct_run(commands[b]);
  if (s == CTASK_MISSING && b == CTASK_IMPORT) {
    // ImageMagick 7 may only install the unified magick executable.
    char *args[] = {"magick", "import", "-window", "root", path, NULL};
    s = ct_run(args);
  }
  if (!s) {
    // Spectacle can exit before the PNG is completely written.
    for (int i = 0;; i++) {
      s = ct_load(f, path);
      if (s != CTASK_IMAGE || b != CTASK_SPECTACLE || i >= 300)
        break;
      ct_pause();
    }
  }
  unlink(path);
  rmdir(dir);
  return s;
}
ct_status ct_capture(ct_frame *f, ct_screen backend) {
  if (!f || (unsigned)backend > CTASK_PIPEWIRE_WINDOW)
    return CTASK_INVALID;
  if (backend == CTASK_PIPEWIRE || backend == CTASK_PIPEWIRE_WINDOW)
    return ct_stream_frame(f, backend);
  if (!backend && ct_wayland()) {
    ct_status s = ct_stream_frame(f, CTASK_PIPEWIRE);
    // Never switch capture methods after the user declines sharing.
    if (s != CTASK_MISSING)
      return s;
  }
  if (backend)
    return ct_shot(f, backend);
  const ct_screen *order = ct_capture_order();
  ct_status last = CTASK_MISSING;
  for (size_t i = 0; order[i]; i++) {
    ct_status s = ct_shot(f, order[i]);
    if (s == CTASK_FAILED || s == CTASK_IMAGE)
      last = s;
    else if (s != CTASK_MISSING)
      return s;
  }
  return last;
}
#include <linux/uinput.h>
#include <sys/ioctl.h>
#ifndef CTASK_UINPUT_PATH
#define CTASK_UINPUT_PATH "/dev/uinput"
#endif
enum { CT_DEVICE_KEYBOARD, CT_DEVICE_MOUSE, CT_DEVICE_RELATIVE };
static int ct_keyboard = -1, ct_mouse = -1, ct_relative = -1;
static int ct_width, ct_height;
void ct_input_close(void) {
  if (ct_keyboard >= 0)
    close(ct_keyboard);
  if (ct_mouse >= 0)
    close(ct_mouse);
  if (ct_relative >= 0)
    close(ct_relative);
  ct_keyboard = ct_mouse = ct_relative = -1;
  ct_width = ct_height = 0;
}
ct_status ct_uinput_size(int width, int height) {
  if (width < 2 || height < 2 || width > 65536 || height > 65536)
    return CTASK_INVALID;
  ct_width = width;
  ct_height = height;
  return CTASK_OK;
}

static int ct_kde(void) {
  const char *desktop = ct_desktop();
  return ct_desktop_is(desktop, "KDE") || ct_desktop_is(desktop, "plasma") ||
         ct_desktop_is(desktop, "plasmawayland");
}

static ct_status ct_geometry(void) {
  if (ct_width)
    return CTASK_OK;
  if (!ct_kde())
    return CTASK_POSITION;
  static const char script[] =
      "import struct,subprocess,json\n"
      "outputs=json.loads(subprocess.check_output(['kscreen-doctor','-j']))['"
      "outputs']\n"
      "active=[o for o in outputs if o['enabled']]\n"
      "if len(active)==1:\n"
      "    o=active[0]\n"
      "    if 'geometry' in o:\n"
      "        w,h=o['geometry']['width'],o['geometry']['height']\n"
      "    else:\n"
      "        size=next(m['size'] for m in o['modes'] if "
      "m['id']==o['currentModeId'])\n"
      "        w,h=[round(size[k]/o['scale']) for k in ('width','height')]\n"
      "        if o['rotation'] in (2,8): w,h=h,w\n"
      "    open(0,'wb',closefd=False).write(struct.pack('=II',w,h))\n";
  ct_worker w = {0};
  ct_status s = ct_start(&w, script, NULL);
  if (s)
    return s;
  uint32_t size[2];
  s = ct_io(&w, size, sizeof(size), 0, ct_millis() + CTASK_TIMEOUT_MS);
  ct_stop(&w);
  if (s || size[0] > INT_MAX || size[1] > INT_MAX)
    return CTASK_POSITION;
  return ct_uinput_size((int)size[0], (int)size[1]);
}

static int ct_keyboard_code(unsigned key) {
  return !(key >= BTN_MISC && key < KEY_OK) &&
         !(key >= BTN_DPAD_UP && key <= BTN_DPAD_RIGHT) &&
         key < BTN_TRIGGER_HAPPY;
}

static ct_status ct_device(int kind) {
  static int registered;
  int mouse = kind != CT_DEVICE_KEYBOARD;
  int *device = kind == CT_DEVICE_RELATIVE ? &ct_relative :
                mouse ? &ct_mouse : &ct_keyboard;
  if (*device >= 0)
    return CTASK_OK;
  if (!registered) {
    if (atexit(ct_input_close))
      return CTASK_SYSTEM;
    registered = 1;
  }
  int fd = open(CTASK_UINPUT_PATH, O_WRONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0)
    return errno == ENOENT || errno == ENODEV || errno == EACCES ||
                   errno == EPERM
               ? CTASK_MISSING
               : CTASK_SYSTEM;
  struct uinput_setup setup = {.id = {BUS_VIRTUAL, 0x1, kind + 1, 1}};
  snprintf(setup.name, sizeof setup.name, "Ctask %s",
           kind == CT_DEVICE_RELATIVE ? "relative pointer" :
           mouse ? "absolute pointer" : "keyboard");
  if (ioctl(fd, UI_SET_EVBIT, EV_KEY) < 0)
    goto fail;
  // Keep pointer and keyboard capabilities on separate virtual devices.
  for (unsigned key = mouse ? BTN_LEFT : 1;
       key <= (mouse ? BTN_EXTRA : KEY_MAX); key++) {
    if (!mouse && !ct_keyboard_code(key))
      continue;
    if (ioctl(fd, UI_SET_KEYBIT, key) < 0)
      goto fail;
  }
  if (kind == CT_DEVICE_RELATIVE) {
    if (ioctl(fd, UI_SET_EVBIT, EV_REL) < 0 ||
        ioctl(fd, UI_SET_RELBIT, REL_X) < 0 ||
        ioctl(fd, UI_SET_RELBIT, REL_Y) < 0)
      goto fail;
  } else if (mouse) {
    if (ioctl(fd, UI_SET_EVBIT, EV_ABS) < 0 ||
        ioctl(fd, UI_SET_EVBIT, EV_REL) < 0 ||
        ioctl(fd, UI_SET_RELBIT, REL_WHEEL) < 0 ||
        ioctl(fd, UI_SET_RELBIT, REL_HWHEEL) < 0)
      goto fail;
    for (int axis = ABS_X; axis <= ABS_Y; axis++) {
      struct uinput_abs_setup abs = {.code = axis,
                                     .absinfo = {.maximum = 65535}};
      if (ioctl(fd, UI_ABS_SETUP, &abs) < 0)
        goto fail;
    }
  }
  if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0)
    goto fail;
  *device = fd;
  // Allow udev and the compositor to attach before the first event.
  for (int i = 0; i < 20; i++)
    ct_pause();
  return CTASK_OK;
fail:
  close(fd);
  return CTASK_FAILED;
}

static ct_status ct_events(int fd, struct input_event *events, size_t count) {
  size_t bytes = count * sizeof(*events);
  ssize_t n;
  do {
    n = write(fd, events, bytes);
  } while (n < 0 && errno == EINTR);
  if (n == (ssize_t)bytes)
    return CTASK_OK;
  // Removing the device releases held keys even if a report was partial.
  close(fd);
  if (fd == ct_mouse)
    ct_mouse = -1;
  else if (fd == ct_relative)
    ct_relative = -1;
  else
    ct_keyboard = -1;
  return CTASK_FAILED;
}
static ct_status ct_press(int fd, unsigned code, ct_action action) {
  struct input_event events[] = {
      {.type = EV_KEY, .code = code, .value = action != CTASK_UP},
      {.type = EV_SYN},
      {.type = EV_KEY, .code = code, .value = 0},
      {.type = EV_SYN}};
  return ct_events(fd, events, action == CTASK_TAP ? 4 : 2);
}
static ct_status ct_absolute(int x, int y) {
  if (x < 0 || y < 0 || x >= ct_width || y >= ct_height)
    return CTASK_BOUNDS;
  struct input_event events[] = {
      {.type = EV_ABS,
       .code = ABS_X,
       .value = (int)(((int64_t)x * 65536 + 32768) / ct_width)},
      {.type = EV_ABS,
       .code = ABS_Y,
       .value = (int)(((int64_t)y * 65536 + 32768) / ct_height)},
      {.type = EV_SYN}};
  return ct_events(ct_mouse, events, 3);
}

static ct_status ct_choose(ct_input *backend, int mouse) {
  int automatic = *backend == CTASK_INPUT_AUTO;
  if (*backend != CTASK_UINPUT && !(automatic && ct_wayland()))
    return CTASK_OK;
  ct_status s = ct_device(mouse);
  if (!s)
    *backend = CTASK_UINPUT;
  if (automatic && s == CTASK_MISSING) {
    *backend = CTASK_YDOTOOL;
    return CTASK_OK;
  }
  return s;
}

// US physical key positions. Validate the complete string before sending.
static int ct_brazilian_layout(void) {
  const char *layout = getenv("CTASK_LAYOUT");
  if (!layout || !*layout)
    layout = getenv("XKB_DEFAULT_LAYOUT");
  if (layout && *layout)
    return !strcmp(layout, "br") || !strncmp(layout, "br,", 3);
  FILE *file = fopen("/etc/X11/xorg.conf.d/00-keyboard.conf", "r");
  if (!file)
    return 0;
  char line[512], value[64] = {0};
  while (fgets(line, sizeof(line), file))
    if (sscanf(line, " Option \"XkbLayout\" \"%63[^\"]", value) == 1)
      break;
  fclose(file);
  return !strcmp(value, "br") || !strncmp(value, "br,", 3);
}

static ct_status ct_type_physical(ct_input backend, int br, const char *text, int delay_ms,
                                  ct_cancel_fn cancel, void *user) {
  static const char plain[] =
      "1234567890-=qwertyuiop[]asdfghjkl;'\x60\\zxcvbnm,./ \t\n";
  static const char shifted[] =
      "!@#$%^&*()_+QWERTYUIOP{}ASDFGHJKL:\"~|ZXCVBNM<>?";
  static const unsigned codes[] = {
      KEY_1,     KEY_2,         KEY_3,         KEY_4,          KEY_5,
      KEY_6,     KEY_7,         KEY_8,         KEY_9,          KEY_0,
      KEY_MINUS, KEY_EQUAL,     KEY_Q,         KEY_W,          KEY_E,
      KEY_R,     KEY_T,         KEY_Y,         KEY_U,          KEY_I,
      KEY_O,     KEY_P,         KEY_LEFTBRACE, KEY_RIGHTBRACE, KEY_A,
      KEY_S,     KEY_D,         KEY_F,         KEY_G,          KEY_H,
      KEY_J,     KEY_K,         KEY_L,         KEY_SEMICOLON,  KEY_APOSTROPHE,
      KEY_GRAVE, KEY_BACKSLASH, KEY_Z,         KEY_X,          KEY_C,
      KEY_V,     KEY_B,         KEY_N,         KEY_M,          KEY_COMMA,
      KEY_DOT,   KEY_SLASH,     KEY_SPACE,     KEY_TAB,        KEY_ENTER};
  _Static_assert(sizeof(plain) - 1 == sizeof(codes) / sizeof(*codes),
                 "key map");
  for (; *text; text++) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    unsigned key, mods[2] = {KEY_LEFTSHIFT, KEY_RIGHTALT};
    size_t count = 0;
    // ABNT2 punctuation pairs, unshifted then shifted. AltGr avoids
    // composing a dead accent with the next character.
    static const char pairs[] = "[{]};:'\"\\|/?~^";
    static const unsigned brazil[] = {
        KEY_RIGHTBRACE, KEY_BACKSLASH, KEY_SLASH, KEY_GRAVE, KEY_102ND,
        KEY_RO, KEY_APOSTROPHE};
    const char *pair = br ? strchr(pairs, *text) : NULL;
    if (br && (unsigned char)*text == 0xc3) {
      key = KEY_SEMICOLON;
      count = (unsigned char)*++text == 0x87;
    } else if (br && *text == '`') {
      key = KEY_LEFTBRACE;
      count = 2;
    } else if (pair) {
      size_t pos = (size_t)(pair - pairs);
      key = brazil[pos / 2];
      count = pos % 2;
      if (*text == '~' || *text == '^') {
        count = *text == '~' ? 1 : 2;
        if (count == 1)
          mods[0] = KEY_RIGHTALT;
      }
    } else {
      const char *p = strchr(plain, *text);
      if (!p) {
        p = strchr(shifted, *text);
        count = 1;
      }
      if (!p)
        return CTASK_UNSUPPORTED_TEXT;
      key = codes[p - (count ? shifted : plain)];
    }
    ct_status s = ct_key_combo(backend, key, mods, count, 0, NULL, NULL);
    if (!s && delay_ms && text[1])
      s = ct_delay(delay_ms, cancel, user);
    if (s)
      return s;
  }
  return CTASK_OK;
}

ct_status ct_key(ct_input backend, unsigned code, ct_action action) {
  if (!code || code > KEY_MAX || (unsigned)action > CTASK_TAP ||
      (unsigned)backend > CTASK_UINPUT)
    return CTASK_INVALID;
  ct_status selected = ct_choose(&backend, 0);
  if (selected)
    return selected;
  if (backend == CTASK_UINPUT)
    return ct_keyboard_code(code) ? ct_press(ct_keyboard, code, action)
                                  : CTASK_INVALID;
  if (backend == CTASK_INPUT_AUTO) {
    if (!ct_wayland() && code <= 247) {
      ct_status s = ct_key(CTASK_XDOTOOL, code, action);
      if (s != CTASK_MISSING)
        return s;
    }
    backend = CTASK_YDOTOOL;
  }
  char first[16], second[16];
  if (backend == CTASK_XDOTOOL) {
    if (code > 247)
      return CTASK_INVALID;
    // Standard Xorg evdev keycodes are offset by eight.
    snprintf(first, sizeof(first), "%u", code + 8);
    char *args[] = {"xdotool",
                    action == CTASK_TAP    ? "key"
                    : action == CTASK_DOWN ? "keydown"
                                           : "keyup",
                    first, NULL};
    return ct_run(args);
  }
  snprintf(first, sizeof(first), "%u:%d", code, action != CTASK_UP);
  snprintf(second, sizeof(second), "%u:0", code);
  char *args[] = {"ydotool", "key", first, action == CTASK_TAP ? second : NULL,
                  NULL};
  return ct_run(args);
}

// Feed a bounded block before spawning. No shell, temporary files, or text in
// the process list. Linux pipes hold at least PIPE_BUF bytes.
static ct_status ct_feed(char *const args[], const char *text, size_t n) {
  int fd[2];
  if (n > PIPE_BUF || pipe(fd))
    return CTASK_SYSTEM;
  ssize_t written;
  do {
    written = write(fd[1], text, n);
  } while (written < 0 && errno == EINTR);
  close(fd[1]);
  posix_spawn_file_actions_t actions;
  if (written != (ssize_t)n || posix_spawn_file_actions_init(&actions)) {
    close(fd[0]);
    return CTASK_SYSTEM;
  }
  ct_status s = CTASK_SYSTEM;
  if (!posix_spawn_file_actions_adddup2(&actions, fd[0], STDIN_FILENO) &&
      (fd[0] == STDIN_FILENO ||
       !posix_spawn_file_actions_addclose(&actions, fd[0])))
    s = ct_spawn(args, &actions);
  posix_spawn_file_actions_destroy(&actions);
  close(fd[0]);
  return s;
}

ct_status ct_type_text_interruptible(ct_input backend, const char *text,
                                     ct_cancel_fn cancel, void *user) {
  return ct_type_text_with_delay_interruptible(backend, text, CTASK_TYPE_DELAY_MS,
                                               cancel, user);
}

ct_status ct_type_text_with_delay(ct_input backend, const char *text, int delay_ms) {
  return ct_type_text_with_delay_interruptible(backend, text, delay_ms, NULL, NULL);
}

ct_status ct_type_text_with_delay_interruptible(ct_input backend, const char *text,
                                                int delay_ms, ct_cancel_fn cancel,
                                                void *user) {
  if (!text || delay_ms < 0 || delay_ms > 600000 || (unsigned)backend > CTASK_UINPUT)
    return CTASK_INVALID;
  if (!*text)
    return CTASK_OK;
  ct_status selected = ct_choose(&backend, 0);
  if (selected)
    return selected;
  int automatic = backend == CTASK_INPUT_AUTO;
  if (automatic)
    backend = ct_wayland() ? CTASK_YDOTOOL : CTASK_XDOTOOL;
  char *x[] = {"xdotool", "type", "--file", "-", NULL};
  char *y[] = {"ydotool", "type", "-f", "-", NULL};
  size_t left = strlen(text);
  int br = backend != CTASK_XDOTOOL && ct_brazilian_layout();
  // Reject unsupported input before
  // typing a partial prefix.
  for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
    if ((*p < 32 && *p != '\n' && *p != '\t') || *p == 127)
      return CTASK_INVALID;
    if (br && *p == 0xc3 && (p[1] == 0xa7 || p[1] == 0x87)) {
      ++p;
      continue;
    }
    if (*p >= 128 && backend != CTASK_XDOTOOL)
      return CTASK_UNSUPPORTED_TEXT;
  }
  if (backend == CTASK_UINPUT || br)
    return ct_type_physical(backend, br, text, delay_ms, cancel, user);
  while (left) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    size_t n = left < 16 ? left : 16;
    if (delay_ms) {
      n = 1;
      while (n < left && ((unsigned char)text[n] & 0xc0) == 0x80)
        ++n;
    } else {
      while (n && ((unsigned char)text[n] & 0xc0) == 0x80)
        --n;
    }
    if (!n)
      return CTASK_INVALID;
    ct_status s = ct_feed(backend == CTASK_YDOTOOL ? y : x, text, n);
    if (s == CTASK_MISSING && automatic && backend == CTASK_XDOTOOL)
      return ct_type_text_with_delay_interruptible(CTASK_YDOTOOL, text, delay_ms,
                                                   cancel, user);
    if (!s && delay_ms && left > n)
      s = ct_delay(delay_ms, cancel, user);
    if (s)
      return s;
    automatic = 0;
    text += n;
    left -= n;
  }
  return CTASK_OK;
}
ct_status ct_type_text(ct_input backend, const char *text) {
  return ct_type_text_interruptible(backend, text, NULL, NULL);
}

ct_status ct_paste_text(ct_input backend, const char *text) {
  if (!text || !*text || strlen(text) > 4096 ||
      (unsigned)backend > CTASK_UINPUT)
    return CTASK_INVALID;
  ct_status selected = ct_choose(&backend, 0);
  if (selected)
    return selected;
  char *wl[] = {"wl-copy", "--type", "text/plain;charset=utf-8", NULL};
  char *x[] = {"xclip", "-selection", "clipboard", "-in", NULL};
  ct_status s = ct_feed(ct_wayland() ? wl : x, text, strlen(text));
  if (s)
    return s;
  s = ct_key(backend, KEY_LEFTCTRL, CTASK_DOWN);
  if (!s)
    s = ct_key(backend, KEY_V, CTASK_TAP);
  ct_status release = ct_key(backend, KEY_LEFTCTRL, CTASK_UP);
  return s ? s : release;
}

ct_status ct_mouse_button(ct_input backend, unsigned button, ct_action action) {
  if ((unsigned)backend > CTASK_UINPUT || (unsigned)action > CTASK_TAP ||
      button < BTN_LEFT || button > BTN_EXTRA)
    return CTASK_INVALID;
  ct_status selected = ct_choose(&backend, 1);
  if (selected)
    return selected;
  if (backend == CTASK_UINPUT)
    return ct_press(ct_mouse, button, action);
  unsigned index = button - BTN_LEFT;
  if (backend == CTASK_XDOTOOL || (backend == CTASK_INPUT_AUTO && !ct_wayland())) {
    char *actions[] = {"mouseup", "mousedown", "click"};
    char *buttons[] = {"1", "3", "2", "8", "9"};
    char *args[] = {"xdotool", actions[action], buttons[index], NULL};
    ct_status status = ct_run(args);
    if (status != CTASK_MISSING || backend == CTASK_XDOTOOL)
      return status;
  }
  const unsigned flags[] = {0x80, 0x40, 0xc0};
  char mask[8];
  snprintf(mask, sizeof mask, "0x%02X", flags[action] | index);
  char *args[] = {"ydotool", "click", mask, NULL};
  return ct_run(args);
}

ct_status ct_scroll(ct_input backend, int horizontal, int direction) {
  if ((unsigned)backend > CTASK_UINPUT || (unsigned)horizontal > 1 ||
      (direction != 1 && direction != -1))
    return CTASK_INVALID;
  ct_status s = ct_choose(&backend, 1);
  if (s)
    return s;
  if (backend == CTASK_UINPUT) {
    struct input_event events[] = {
        {.type = EV_REL,
         .code = horizontal ? REL_HWHEEL : REL_WHEEL,
         .value = direction},
        {.type = EV_SYN}};
    return ct_events(ct_mouse, events, 2);
  }
  if (backend != CTASK_YDOTOOL) {
    char *button = horizontal ? (direction > 0 ? "7" : "6")
                              : (direction > 0 ? "4" : "5");
    char *xd[] = {"xdotool", "click", button, NULL};
    s = ct_run(xd);
    if (s != CTASK_MISSING || backend == CTASK_XDOTOOL)
      return s;
  }
  char *yd[] = {"ydotool", "mousemove", "--wheel", horizontal ? "-x" : "-y",
                direction > 0 ? "1" : "-1", NULL};
  return ct_run(yd);
}

static ct_status ct_pointer(ct_input *backend, int x, int y, int absolute) {
  if (*backend == CTASK_UINPUT)
    return ct_absolute(x, y);
  char a[16], b[16];
  snprintf(a, sizeof a, "%d", x);
  snprintf(b, sizeof b, "%d", y);
  char *xd[] = {"xdotool", "mousemove", a, b, NULL};
  char *yd[] = {"ydotool", "mousemove", "--absolute", "-x", a, "-y", b, NULL};
  char *relative[] = {"ydotool", "mousemove", "-x", a, "-y", b, NULL};
  if (*backend == CTASK_INPUT_AUTO) {
    if (!ct_wayland()) {
      ct_status s = ct_run(xd);
      if (s != CTASK_MISSING) {
        *backend = CTASK_XDOTOOL;
        return s;
      }
    }
    *backend = CTASK_YDOTOOL;
  }
  if (*backend == CTASK_XDOTOOL)
    return ct_run(xd);
  return ct_run(absolute ? yd : relative);
}

ct_status ct_move_by(ct_input backend, int dx, int dy) {
  if ((unsigned)backend > CTASK_UINPUT || dx < -65535 || dx > 65535 ||
      dy < -65535 || dy > 65535)
    return CTASK_INVALID;
  ct_status s = ct_choose(&backend, CT_DEVICE_RELATIVE);
  if (s)
    return s;
  if (backend == CTASK_UINPUT) {
    struct input_event events[] = {
        {.type = EV_REL, .code = REL_X, .value = dx},
        {.type = EV_REL, .code = REL_Y, .value = dy},
        {.type = EV_SYN}};
    return ct_events(ct_relative, events, 3);
  }
  if (backend != CTASK_YDOTOOL) {
    char a[16], b[16];
    snprintf(a, sizeof a, "%d", dx);
    snprintf(b, sizeof b, "%d", dy);
    char *xd[] = {"xdotool", "mousemove_relative", "--", a, b, NULL};
    s = ct_run(xd);
    if (s != CTASK_MISSING || backend == CTASK_XDOTOOL)
      return s;
    backend = CTASK_YDOTOOL;
  }
  return ct_pointer(&backend, dx, dy, 0);
}

// KWin reports logical desktop coordinates. ydotool's "absolute" operation
// actually moves through the top-left corner, so never use it on this path.
typedef struct {
  int x, y;
  double gain;
} ct_cursor;

static ct_status ct_read_cursor(ct_cursor *cursor, int kde) {
  int fd[2];
  if (pipe(fd))
    return CTASK_SYSTEM;
  posix_spawn_file_actions_t actions;
  ct_status status = CTASK_SYSTEM;
  if (!posix_spawn_file_actions_init(&actions)) {
    char *args[] = {kde ? "kdotool" : "xdotool", "getmouselocation", "--shell",
                    NULL};
    if (!posix_spawn_file_actions_addclose(&actions, fd[0]) &&
        !posix_spawn_file_actions_adddup2(&actions, fd[1], STDOUT_FILENO) &&
        (fd[1] == STDOUT_FILENO ||
         !posix_spawn_file_actions_addclose(&actions, fd[1])))
      status = ct_spawn(args, &actions);
    posix_spawn_file_actions_destroy(&actions);
  }
  close(fd[1]);
  if (status == CTASK_OK) {
    // Only parse the two numeric lines. Never evaluate shell output.
    char result[512];
    ssize_t n;
    do {
      n = read(fd[0], result, sizeof(result) - 1);
    } while (n < 0 && errno == EINTR);
    if (n <= 0) {
      status = CTASK_POSITION;
    } else {
      result[n] = 0;
      char end;
      if (sscanf(result, " X=%9d Y=%9d%c", &cursor->x, &cursor->y, &end) != 3 ||
          (end != '\n' && end != '\r'))
        status = CTASK_POSITION;
    }
  }
  close(fd[0]);
  return kde && status == CTASK_MISSING ? CTASK_NO_KDOTOOL : status;
}

static int ct_correction(int error, double gain) {
  double raw = error / gain;
  int delta = (int)(raw + (raw < 0 ? -0.5 : 0.5));
  return delta ? delta : (error > 0) - (error < 0);
}

// Check every sample against KWin instead of accumulating requested deltas.
// Intermediate targets get one update. Both endpoints must be reached.
static ct_status ct_kwin_seek(ct_cursor *cursor, int x, int y, int endpoint,
                              ct_cancel_fn cancel, void *user) {
  for (int i = 0; i < 10; ++i) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    int ox = cursor->x, oy = cursor->y;
    if (ox == x && oy == y)
      return CTASK_OK;
    int dx = ct_correction(x - ox, cursor->gain);
    int dy = ct_correction(y - oy, cursor->gain);
    ct_input backend = CTASK_YDOTOOL;
    ct_status s = ct_pointer(&backend, dx, dy, 0);
    if (s)
      return s;
    s = ct_read_cursor(cursor, 1);
    if (s)
      return s;
    // Estimate the ratio of desktop pixels to input units. Ignore tiny
    // samples, where integer rounding dominates the estimate.
    double distance = (double)dx * dx + (double)dy * dy;
    if (distance >= 64) {
      double observed =
          ((cursor->x - ox) * (double)dx + (cursor->y - oy) * (double)dy) /
          distance;
      if (observed >= 0.25 && observed <= 4)
        cursor->gain = observed;
    }
    if (!endpoint || (cursor->x == x && cursor->y == y))
      return CTASK_OK;
    if (cursor->x == ox && cursor->y == oy) {
      ct_pause();
      s = ct_read_cursor(cursor, 1);
      if (s)
        return s;
    }
  }
  return cursor->x == x && cursor->y == y ? CTASK_OK : CTASK_POSITION;
}

// The pointer is already at A. Never reset the origin during a drag.
static ct_status ct_travel(ct_input backend, ct_cursor *cursor, int ax, int ay,
                           int bx, int by, int duration_ms, ct_cancel_fn cancel,
                           void *user) {
  if (!duration_ms) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    if (cursor)
      return ct_kwin_seek(cursor, bx, by, 1, cancel, user);
    return backend == CTASK_YDOTOOL ? ct_pointer(&backend, bx - ax, by - ay, 0)
                                    : ct_pointer(&backend, bx, by, 1);
  }
  struct timespec start, now;
  if (clock_gettime(CLOCK_MONOTONIC, &start))
    return CTASK_SYSTEM;
  ct_status s = CTASK_OK;
  int prev_x = ax, prev_y = ay;
  int64_t next = 16;
  while (!s) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
      return CTASK_SYSTEM;
    int64_t elapsed = (int64_t)(now.tv_sec - start.tv_sec) * 1000 +
                      (now.tv_nsec - start.tv_nsec) / 1000000;
    if (elapsed >= duration_ms)
      elapsed = duration_ms;
    if (next > duration_ms)
      next = duration_ms;
    if (elapsed < next) {
      struct timespec delay = {0, (long)(next - elapsed) * 1000000L};
      if (nanosleep(&delay, NULL) && errno != EINTR)
        return CTASK_SYSTEM;
      continue;
    }
    // Skip missed frames instead of accumulating process startup delays.
    next = elapsed + 16;
    int x = (int)(ax + ((int64_t)bx - ax) * elapsed / duration_ms);
    int y = (int)(ay + ((int64_t)by - ay) * elapsed / duration_ms);
    if (cursor && (x != prev_x || y != prev_y || elapsed == duration_ms)) {
      s = ct_kwin_seek(cursor, x, y, elapsed == duration_ms, cancel, user);
    } else if (x != prev_x || y != prev_y) {
      // ydotool absolute mode first resets to the origin. Use deltas after A.
      if (backend == CTASK_YDOTOOL)
        s = ct_pointer(&backend, x - prev_x, y - prev_y, 0);
      else
        s = ct_pointer(&backend, x, y, 1);
    }
    if (elapsed == duration_ms)
      return s;
    prev_x = x;
    prev_y = y;
  }
  return s;
}
static ct_status ct_path(ct_input backend, unsigned button, int from_current,
                         int ax, int ay, int bx, int by, int duration_ms,
                         ct_cancel_fn cancel, void *user) {
  if ((unsigned)backend > CTASK_UINPUT || ax < 0 || ay < 0 || bx < 0 ||
      by < 0 || duration_ms < 0)
    return CTASK_INVALID;
  if (cancel && cancel(user))
    return CTASK_CANCELLED;
  int automatic = backend == CTASK_INPUT_AUTO;
  ct_status selected = ct_choose(&backend, 1);
  if (selected)
    return selected;
  if (backend == CTASK_UINPUT) {
    ct_status size = ct_geometry();
    if (size && automatic)
      backend = CTASK_YDOTOOL;
    else if (size)
      return size;
    else if (bx >= ct_width || by >= ct_height ||
             ((!from_current && (duration_ms || button)) &&
              (ax >= ct_width || ay >= ct_height)))
      return CTASK_BOUNDS;
  }
  int kde = backend == CTASK_YDOTOOL && ct_wayland() && ct_kde();
  ct_cursor position = {0, 0, 1.0};
  int jump = !button && !duration_ms;
  ct_status s;
  if (kde) {
    // Reserve headroom for signed deltas at the minimum measured gain.
    if (ax > INT_MAX / 8 || ay > INT_MAX / 8 || bx > INT_MAX / 8 ||
        by > INT_MAX / 8)
      return CTASK_BOUNDS;
    backend = CTASK_YDOTOOL;
    s = ct_read_cursor(&position, 1);
    if (!s && from_current && !jump) {
      ax = position.x;
      ay = position.y;
    } else if (!s) {
      s = ct_kwin_seek(&position, jump ? bx : ax, jump ? by : ay, 1, cancel,
                       user);
    }
  } else if (from_current && !jump) {
    int kwin = backend == CTASK_UINPUT && ct_wayland() && ct_kde();
    if (!kwin && backend != CTASK_XDOTOOL && ct_wayland())
      return CTASK_POSITION;
    s = ct_read_cursor(&position, kwin);
    if (s)
      return s;
    ax = position.x;
    ay = position.y;
    if (backend == CTASK_INPUT_AUTO)
      backend = CTASK_XDOTOOL;
  } else {
    s = ct_pointer(&backend, jump ? bx : ax, jump ? by : ay, 1);
  }
  if (jump || s)
    return s;
  if (button) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    s = ct_mouse_button(backend, button, CTASK_DOWN);
  }
  if (!s)
    s = ct_travel(backend, kde ? &position : NULL, ax, ay, bx, by, duration_ms,
                  cancel, user);
  if (button) {
    ct_status release = ct_mouse_button(backend, button, CTASK_UP);
    if (release)
      return release;
  }
  return s;
}

ct_status ct_drag_mouse_interruptible(ct_input backend, unsigned button, int ax,
                                      int ay, int bx, int by, int duration_ms,
                                      ct_cancel_fn cancel, void *user) {
  if (button < BTN_LEFT || button > BTN_EXTRA)
    return CTASK_INVALID;
  return ct_path(backend, button, 0, ax, ay, bx, by, duration_ms, cancel, user);
}

ct_status ct_drag_mouse(ct_input backend, unsigned button, int ax, int ay,
                        int bx, int by, int duration_ms) {
  return ct_drag_mouse_interruptible(backend, button, ax, ay, bx, by,
                                     duration_ms, NULL, NULL);
}

ct_status ct_move_to_interruptible(ct_input backend, int x, int y,
                                   int duration_ms, ct_cancel_fn cancel,
                                   void *user) {
  return ct_path(backend, 0, 1, 0, 0, x, y, duration_ms, cancel, user);
}

ct_status ct_move_to(ct_input backend, int x, int y, int duration_ms) {
  return ct_move_to_interruptible(backend, x, y, duration_ms, NULL, NULL);
}

ct_status ct_move_mouse_interruptible(ct_input backend, int ax, int ay, int bx,
                                      int by, int duration_ms,
                                      ct_cancel_fn cancel, void *user) {
  return ct_path(backend, 0, 0, ax, ay, bx, by, duration_ms, cancel, user);
}

ct_status ct_move_mouse(ct_input backend, int ax, int ay, int bx, int by,
                        int duration_ms) {
  return ct_move_mouse_interruptible(backend, ax, ay, bx, by, duration_ms,
                                     NULL, NULL);
}

static ct_status ct_wait_until(int64_t deadline, ct_cancel_fn cancel,
                               void *user) {
  for (;;) {
    if (cancel && cancel(user))
      return CTASK_CANCELLED;
    int64_t now = ct_millis();
    if (now < 0)
      return CTASK_SYSTEM;
    if (now >= deadline)
      return CTASK_OK;
    int64_t left = deadline - now;
    struct timespec slice = {0, (long)(left > 25 ? 25 : left) * 1000000L};
    if (nanosleep(&slice, NULL) && errno != EINTR)
      return CTASK_SYSTEM;
  }
}
ct_status ct_delay(int ms, ct_cancel_fn cancel, void *user) {
  if (ms < 0)
    return CTASK_INVALID;
  int64_t now = ct_millis();
  return now < 0 ? CTASK_SYSTEM : ct_wait_until(now + ms, cancel, user);
}

ct_status ct_key_combo(ct_input backend, unsigned key, const unsigned *mods,
                       size_t count, int hold_ms, ct_cancel_fn cancel,
                       void *user) {
  if (!key || key > KEY_MAX || count > 4 || (count && !mods) || hold_ms < 0 ||
      (unsigned)backend > CTASK_UINPUT)
    return CTASK_INVALID;
  for (size_t i = 0; i < count; ++i) {
    if (!mods[i] || mods[i] > KEY_MAX || mods[i] == key)
      return CTASK_INVALID;
    for (size_t j = 0; j < i; ++j)
      if (mods[i] == mods[j])
        return CTASK_INVALID;
  }
  unsigned pressed[5];
  size_t n = 0;
  ct_status status = CTASK_OK;
  for (size_t i = 0; i <= count && !status; ++i) {
    if (cancel && cancel(user)) {
      status = CTASK_CANCELLED;
      break;
    }
    if (i == count && !hold_ms)
      status = ct_key(backend, key, CTASK_TAP);
    else {
      pressed[n++] = i == count ? key : mods[i];
      status = ct_key(backend, pressed[n - 1], CTASK_DOWN);
      if (!status && i == count)
        status = ct_delay(hold_ms, cancel, user);
    }
  }
  while (n) {
    ct_status release = ct_key(backend, pressed[--n], CTASK_UP);
    if (!status || status == CTASK_CANCELLED)
      if (release)
        status = release;
  }
  return status;
}

ct_status ct_mouse_path(ct_input backend, const ct_sample *points, size_t count,
                        int relative, int ms, ct_cancel_fn cancel, void *user) {
  if ((unsigned)backend > CTASK_UINPUT || !points || !count || count > 300000 ||
      ms < 0 || ms > 600000 || (relative != 0 && relative != 1))
    return CTASK_INVALID;
  ct_sample prev = {0};
  for (size_t i = 0; i < count; ++i) {
    ct_sample p = points[i];
    if (p.at < prev.at || p.at > 600000 || p.x > 65535 || p.y > 65535 ||
        p.x < -65535 || p.y < -65535 ||
        (relative ? abs(p.x - prev.x) > 65535 || abs(p.y - prev.y) > 65535
                  : p.x < 0 || p.y < 0))
      return CTASK_INVALID;
    prev = p;
  }
  int duration = prev.at;
  prev = (ct_sample){0};
  int64_t start = ct_millis();
  if (start < 0)
    return CTASK_SYSTEM;
  for (size_t i = 0; i < count; ++i) {
    ct_sample p = points[i];
    int64_t target = duration ? (int64_t)p.at * ms / duration
                              : (int64_t)i * ms / (int64_t)(count > 1 ? count - 1 : 1);
    ct_status s = ct_wait_until(start + target, cancel, user);
    if (s)
      return s;
    if (p.x != prev.x || p.y != prev.y || (!i && !relative)) {
      s = relative ? ct_move_by(backend, p.x - prev.x, p.y - prev.y)
                   : ct_move_to(backend, p.x, p.y, 0);
      if (s)
        return s;
      if (!i && !target && (start = ct_millis()) < 0)
        return CTASK_SYSTEM;
    }
    prev = p;
  }
  return CTASK_OK;
}
#ifndef CTASK_NO_OCR
#include <tesseract/capi.h>
struct ct_ocr {
  TessBaseAPI *api;
};
void ct_ocr_close(ct_ocr *o) {
  if (o) {
    if (o->api)
      TessBaseAPIDelete(o->api);
    free(o);
  }
}
ct_status ct_ocr_open(ct_ocr **out, const char *langs) {
  if (!out || !langs || !*langs)
    return CTASK_INVALID;
  *out = NULL;
  ct_ocr *o = malloc(sizeof(*o));
  if (!o)
    return CTASK_MEMORY;
  o->api = TessBaseAPICreate();
  if (!o->api || TessBaseAPIInit3(o->api, NULL, langs)) {
    ct_ocr_close(o);
    return CTASK_OCR_ERROR;
  }
  *out = o;
  return CTASK_OK;
}
ct_status ct_read_text(ct_ocr *o, const ct_frame *f, ct_rect r, char **out) {
  if (!o || !out)
    return CTASK_INVALID;
  *out = NULL;
  ct_status s = ct_region(f, r);
  if (s)
    return s;
  // A tightly packed crop also works on builds that misread RGBA subregions.
  ct_pixel *crop = NULL;
  if (r.width != f->width || r.height != f->height) {
    size_t stride = (size_t)r.width * sizeof(ct_pixel);
    crop = malloc(stride * r.height);
    if (!crop)
      return CTASK_MEMORY;
    for (int y = 0; y < r.height; ++y)
      memcpy(crop + (size_t)y * r.width,
             f->pixels + (size_t)(r.y + y) * f->width + r.x, stride);
  }
  TessBaseAPISetImage(o->api, (const unsigned char *)(crop ? crop : f->pixels),
                      r.width, r.height, 4, r.width * 4);
  free(crop);
  *out = TessBaseAPIGetUTF8Text(o->api);
  return *out ? CTASK_OK : CTASK_OCR_ERROR;
}
void ct_free_text(char *text) {
  if (text)
    TessDeleteText(text);
}
#endif
#endif
#endif
