#ifdef NDEBUG
#error Tests require assertions
#endif
#include "../ctask.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  ct_frame f = {0};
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
  ct_clear(&f);
  ct_clear(&f);
  puts("OK");
}
