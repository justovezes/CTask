// The virtual devices are ordinary files. No test can send real input.
#include <assert.h>
#include <sys/ioctl.h>
static int mock_ioctl(int fd, unsigned long request, ...) {
  (void)request;
  return fd < 0 ? -1 : 0;
}
#define ioctl mock_ioctl
#define CTASK_UINPUT_PATH "device"
#define CTASK_IMPLEMENTATION
#define CTASK_NO_OCR
#include "../CtaskAPI/ctask.h"

static void event(FILE *f, int type, int code, int value) {
  struct input_event e;
  assert(fread(&e, sizeof(e), 1, f) == 1);
  assert(e.type == type && e.code == code && e.value == value);
}
static void key(FILE *f, int code, int state) {
  event(f, EV_KEY, code, state);
  event(f, EV_SYN, SYN_REPORT, 0);
}
static int cancel(void *user) { return ++*(int *)user == 3; }
int main(void) {
  assert(getenv("CTASK_MOCK_DIR") &&
         !strcmp(getenv("PATH"), getenv("CTASK_MOCK_DIR")));
  FILE *f = fopen("device", "w+");
  assert(f);
  assert(ct_key(CTASK_INPUT_AUTO, KEY_A, CTASK_TAP) == CTASK_OK);
  assert(ct_type_text(CTASK_UINPUT, "A") == CTASK_OK);
  assert(ct_type_text(CTASK_UINPUT, "aç") == CTASK_UNSUPPORTED_TEXT);
  ct_input_close();
  key(f, KEY_A, 1);
  key(f, KEY_A, 0);
  key(f, KEY_LEFTSHIFT, 1);
  key(f, KEY_A, 1);
  key(f, KEY_A, 0);
  key(f, KEY_LEFTSHIFT, 0);
  assert(getc(f) == EOF);
  fclose(f);

  f = fopen("device", "w+");
  assert(f);
  assert(setenv("CTASK_LAYOUT", "br", 1) == 0);
  int checks = 0;
  assert(ct_type_text_with_delay(CTASK_UINPUT, "a", -1) == CTASK_INVALID);
  assert(ct_type_text_with_delay_interruptible(CTASK_UINPUT, "ab", 500,
                                               cancel, &checks) == CTASK_CANCELLED);
  assert(ct_type_text(CTASK_UINPUT, "aé") == CTASK_UNSUPPORTED_TEXT);
  assert(ct_type_text(CTASK_UINPUT, ":/ç;") == CTASK_OK);
  ct_input_close();
  key(f, KEY_A, 1);
  key(f, KEY_A, 0);
  key(f, KEY_LEFTSHIFT, 1);
  key(f, KEY_SLASH, 1);
  key(f, KEY_SLASH, 0);
  key(f, KEY_LEFTSHIFT, 0);
  key(f, KEY_RO, 1);
  key(f, KEY_RO, 0);
  key(f, KEY_SEMICOLON, 1);
  key(f, KEY_SEMICOLON, 0);
  key(f, KEY_SLASH, 1);
  key(f, KEY_SLASH, 0);
  assert(getc(f) == EOF);
  fclose(f);

  f = fopen("device", "w+");
  assert(f);
  assert(ct_uinput_size(0, 10) == CTASK_INVALID);
  assert(ct_uinput_size(1024, 512) == CTASK_OK);
  assert(ct_move_to(CTASK_INPUT_AUTO, 1024, 0, 0) == CTASK_BOUNDS);
  assert(ct_move_to(CTASK_INPUT_AUTO, 0, 511, 0) == CTASK_OK);
  assert(ct_scroll(CTASK_INPUT_AUTO, 0, 1) == CTASK_OK);
  assert(ct_scroll(CTASK_UINPUT, 1, -1) == CTASK_OK);
  assert(ct_scroll(CTASK_UINPUT, 1, 0) == CTASK_INVALID);
  int calls = 0;
  assert(ct_drag_mouse_interruptible(CTASK_UINPUT, BTN_LEFT, 512, 256, 0, 0, 30,
                                     cancel, &calls) == CTASK_CANCELLED);
  ct_input_close();
  event(f, EV_ABS, ABS_X, 32);
  event(f, EV_ABS, ABS_Y, 65472);
  event(f, EV_SYN, SYN_REPORT, 0);
  event(f, EV_REL, REL_WHEEL, 1);
  event(f, EV_SYN, SYN_REPORT, 0);
  event(f, EV_REL, REL_HWHEEL, -1);
  event(f, EV_SYN, SYN_REPORT, 0);
  event(f, EV_ABS, ABS_X, 32800);
  event(f, EV_ABS, ABS_Y, 32832);
  event(f, EV_SYN, SYN_REPORT, 0);
  key(f, BTN_LEFT, 1);
  key(f, BTN_LEFT, 0);
  assert(getc(f) == EOF);
  fclose(f);

  f = fopen("device", "w+");
  assert(f);
  assert(ct_move_by(CTASK_INPUT_AUTO, -7, 9) == CTASK_OK);
  assert(ct_move_by(CTASK_UINPUT, 65536, 0) == CTASK_INVALID);
  ct_input_close();
  event(f, EV_REL, REL_X, -7);
  event(f, EV_REL, REL_Y, 9);
  event(f, EV_SYN, SYN_REPORT, 0);
  assert(getc(f) == EOF);
  fclose(f);

  ct_frame frame = {0};
  assert(ct_capture(&frame, CTASK_SCREEN_AUTO) == CTASK_OK);
  assert(frame.width == 2 && frame.height == 1 && frame.pixels[0].r == 1);
  assert(ct_capture(&frame, CTASK_PIPEWIRE) == CTASK_OK);
  assert(frame.pixels[0].r == 2);
  assert(ct_capture(&frame, CTASK_PIPEWIRE_WINDOW) == CTASK_OK);
  assert(frame.pixels[0].r == 3);
  assert(ct_capture(&frame, CTASK_SCREEN_AUTO) == CTASK_CANCELLED);
  assert(frame.pixels[0].r == 3);
  ct_capture_close();
  ct_clear(&frame);
  puts("Wayland OK");
}
