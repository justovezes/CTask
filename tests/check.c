#ifdef NDEBUG
#error Tests require assertions
#endif
#include "../CtaskAPI/ctask.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cancelled(void *data) {
  int *counter = data;
  return ++*counter > 1;
}

int main(int argc, char **argv) {
  ct_frame f = {0};
  int stop = 1;
  assert(ct_delay(10, cancelled, &stop) == CTASK_CANCELLED);
  assert(ct_key_combo(CTASK_INPUT_AUTO, KEY_A, NULL, 1, 0, NULL, NULL) == CTASK_INVALID);
  ct_sample path[] = {{0, 2, 3}, {20, 5, 6}};
  assert(ct_mouse_path(CTASK_INPUT_AUTO, path, 2, 1, 20, cancelled, &stop) == CTASK_CANCELLED);
  path[1].at = -1;
  assert(ct_mouse_path(CTASK_INPUT_AUTO, path, 2, 1, 20, NULL, NULL) == CTASK_INVALID);
  // Refuse to invoke any real desktop tools, even if run manually.
  assert(getenv("CTASK_MOCK_DIR") &&
         !strcmp(getenv("PATH"), getenv("CTASK_MOCK_DIR")));
  if (argc == 2) {
    ct_status s = ct_capture(&f, CTASK_SCREEN_AUTO);
    if (!strcmp(argv[1], "missing"))
      assert(s == CTASK_MISSING);
    else if (!strcmp(argv[1], "failed"))
      assert(s == CTASK_FAILED);
    else
      assert(s == CTASK_OK && f.width == 420 && f.height == 120);
    ct_clear(&f);
    ct_status k = ct_key(CTASK_INPUT_AUTO, KEY_A, CTASK_TAP);
    if (!strcmp(argv[1], "keyfail"))
      assert(k == CTASK_FAILED);
    else
      assert(k == CTASK_OK);
    return 0;
  }
  ct_pixel red = {255,0,0,255}, near = {230,25,0,128}, far = {0,255,255,0};
  assert(ct_color_matches(red, red, 0));
  assert(!ct_color_matches(red, near, 0));
  assert(ct_color_matches(red, near, 10));
  assert(!ct_color_matches(red, near, 9));
  assert(!ct_color_matches(red, far, 99.99));
  assert(ct_color_matches(red, far, 100));
  assert(!ct_color_matches(red, red, -1));
  assert(!ct_color_matches(red, red, 101));
  ct_pixel p;
  assert(ct_get_pixel(&f, 0, 0, &p) == CTASK_INVALID);
  assert(ct_load(&f, "sample.png") == CTASK_OK);
  assert(ct_get_pixel(&f, 0, 0, &p) == CTASK_OK);
  assert(p.r == 255 && p.g == 255 && p.b == 255 && p.a == 255);
  assert(ct_get_pixel(&f, f.width - 1, f.height - 1, &p) == CTASK_OK);
  assert(ct_get_pixel(&f, -1, 0, &p) == CTASK_BOUNDS);
  assert(ct_get_pixel(&f, 0, f.height, &p) == CTASK_BOUNDS);
  assert(ct_load(&f, "bad.png") == CTASK_IMAGE);
  assert(ct_get_pixel(&f, 0, 0, &p) == CTASK_OK);
#ifndef CTASK_NO_OCR
  ct_ocr *o = NULL;
  char *text = NULL;
  assert(ct_ocr_open(&o, "eng") == CTASK_OK);
  assert(ct_read_text(o, &f, (ct_rect){INT_MAX, 0, 1, 1}, &text) ==
         CTASK_BOUNDS);
  assert(ct_read_text(o, &f, (ct_rect){0, 0, f.width, f.height}, &text) ==
         CTASK_OK);
  assert(strstr(text, "HELLO"));
  ct_free_text(text);
  ct_ocr_close(o);
#endif
  assert(ct_capture(&f, CTASK_SCREEN_AUTO) == CTASK_OK);
  assert(ct_capture(&f, CTASK_GNOME) == CTASK_MISSING);
  assert(ct_capture(&f, CTASK_IMPORT) == CTASK_TIMEOUT);
  assert(ct_capture(&f, CTASK_SCROT) == CTASK_FAILED);
  assert(ct_get_pixel(&f, 0, 0, &p) == CTASK_OK);
  assert(ct_key(CTASK_INPUT_AUTO, KEY_A, CTASK_TAP) == CTASK_OK);
  assert(ct_key(CTASK_YDOTOOL, KEY_ENTER, CTASK_DOWN) == CTASK_OK);
  assert(ct_key(CTASK_YDOTOOL, KEY_ENTER, CTASK_UP) == CTASK_OK);
  assert(ct_key(CTASK_INPUT_AUTO, KEY_MAX + 1, CTASK_TAP) == CTASK_INVALID);
  assert(setenv("XDG_SESSION_TYPE", "x11", 1) == 0);
  assert(ct_capture(&f, CTASK_SCROT) == CTASK_OK);
  assert(ct_key(CTASK_INPUT_AUTO, KEY_A, CTASK_TAP) == CTASK_OK);
  assert(ct_type_text(CTASK_INPUT_AUTO, NULL) == CTASK_INVALID);
  assert(ct_type_text_with_delay(CTASK_INPUT_AUTO, "", 0) == CTASK_OK);
  assert(ct_type_text(CTASK_YDOTOOL, "um texto com ç") == CTASK_UNSUPPORTED_TEXT);
  assert(ct_type_text_with_delay(CTASK_INPUT_AUTO, "Olá!\n--abc $() \\n fim", 0) == CTASK_OK);
  assert(ct_type_text_with_delay(CTASK_YDOTOOL, "--help\n\t\\n", 0) == CTASK_OK);
  assert(ct_move_mouse(CTASK_XDOTOOL, 0, 0, -1, 1, 10) == CTASK_INVALID);
  assert(ct_move_mouse(CTASK_XDOTOOL, 0, 0, 1, 1, -1) == CTASK_INVALID);
  assert(ct_move_mouse(CTASK_INPUT_AUTO, 1, 2, 100, 200, 0) == CTASK_OK);
  assert(ct_move_mouse(CTASK_INPUT_AUTO, 99, 98, 10, 20, 1) == CTASK_OK);
  assert(setenv("XDG_SESSION_TYPE", "wayland", 1) == 0);
  assert(ct_move_mouse(CTASK_INPUT_AUTO, 40, 50, 10, 20, 1) == CTASK_OK);
  int calls = 0;
  assert(ct_move_mouse_interruptible(CTASK_INPUT_AUTO, 4, 5, 1, 2, 30000,
                                      cancelled, &calls) == CTASK_CANCELLED);
  calls = 0;
  assert(ct_type_text_with_delay_interruptible(CTASK_INPUT_AUTO,"0123456789abcdefEXTRA", 0,
                                    cancelled,&calls) == CTASK_CANCELLED);
  assert(ct_paste_text(CTASK_INPUT_AUTO, "ação") == CTASK_OK);
  assert(ct_mouse_button(CTASK_INPUT_AUTO, KEY_A, CTASK_TAP) == CTASK_INVALID);
  assert(ct_mouse_button(CTASK_INPUT_AUTO, BTN_RIGHT, CTASK_TAP) == CTASK_OK);
  assert(ct_mouse_button(CTASK_XDOTOOL, BTN_MIDDLE, CTASK_TAP) == CTASK_OK);
  assert(ct_mouse_button(CTASK_XDOTOOL, BTN_RIGHT, CTASK_DOWN) == CTASK_OK);
  assert(ct_mouse_button(CTASK_XDOTOOL, BTN_RIGHT, CTASK_UP) == CTASK_OK);
  assert(ct_drag_mouse(CTASK_INPUT_AUTO, BTN_LEFT, 90, 20, 45, 40, 0)==CTASK_OK);
  assert(ct_drag_mouse(CTASK_INPUT_AUTO, 0, 90, 20, 45, 40, 0)==CTASK_INVALID);
  ct_clear(&f);
  ct_clear(&f);
  puts("OK");
}
