/* CTask v0.1.0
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
#define CTASK_VERSION "0.1.0"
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
  CTASK_OCR_ERROR
} ct_status;
typedef enum {
  CTASK_SCREEN_AUTO,
  CTASK_GRIM,
  CTASK_SPECTACLE,
  CTASK_GNOME,
  CTASK_SCROT,
  CTASK_IMPORT
} ct_screen;
typedef enum { CTASK_INPUT_AUTO, CTASK_YDOTOOL, CTASK_XDOTOOL } ct_input;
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
ct_status ct_get_pixel(const ct_frame *frame, int x, int y, ct_pixel *out);
// Uses Linux KEY_* codes. Pair each DOWN with UP on the same backend.
ct_status ct_key(ct_input backend, unsigned code, ct_action action);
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
                                         "OCR failed"};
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

static void ct_pause(void) {
  struct timespec t = {0, 10000000};
  while (nanosleep(&t, &t) < 0 && errno == EINTR) {
  }
}
static ct_status ct_run(char *const argv[]) {
  pid_t pid;
  struct timespec start, now;
  if (clock_gettime(CLOCK_MONOTONIC, &start))
    return CTASK_SYSTEM;
  int e = posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ);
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
  if (!f || (unsigned)backend > CTASK_IMPORT)
    return CTASK_INVALID;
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
ct_status ct_key(ct_input backend, unsigned code, ct_action action) {
  if (!code || code > KEY_MAX || (unsigned)action > CTASK_TAP ||
      (unsigned)backend > CTASK_XDOTOOL)
    return CTASK_INVALID;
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
  TessBaseAPISetImage(o->api, (const unsigned char *)f->pixels, f->width,
                      f->height, 4, f->width * 4);
  TessBaseAPISetRectangle(o->api, r.x, r.y, r.width, r.height);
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
