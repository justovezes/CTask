# Ctask

Ctask is a single-header C11 library for Linux desktop automation. Capture the screen or open a PNG, inspect RGBA pixels, read text with Tesseract, type text, send keystrokes, and move the pointer.

**Version 0.4.0** · [Download ctask.h](https://raw.githubusercontent.com/justovezes/Ctask-Studio/main/CtaskAPI/ctask.h) · [Installing](#installing) · [Usage](#usage) · [Compiling](#compiling)

## Supported desktops and window managers

- KDE Plasma (X11 and Wayland)
- GNOME (X11 and Wayland, subject to capture permissions)
- Xfce (X11)
- Cinnamon (X11)
- MATE (X11)
- LXQt (X11)
- i3 (X11)
- Sway (Wayland)
- Hyprland (Wayland)

## Installing

### Build dependencies

Choose the command for your distribution. These commands include English OCR support. If you plan to compile without OCR, omit the Tesseract packages.

**Fedora**

```sh
sudo dnf install gcc kernel-headers libpng-devel tesseract-devel tesseract tesseract-langpack-eng
```

**Debian, Ubuntu, and Linux Mint**

```sh
sudo apt update
sudo apt install build-essential linux-libc-dev libpng-dev libtesseract-dev tesseract-ocr tesseract-ocr-eng
```

**Arch Linux**

```sh
sudo pacman -S --needed gcc linux-api-headers libpng tesseract tesseract-data-eng
```

### Desktop tools

Skip this section if you only read PNG files. Run `echo "$XDG_SESSION_TYPE"` to check your session.

#### Wayland capture and input

On Wayland, `CTASK_SCREEN_AUTO` opens the XDG ScreenCast portal and reads RGBA frames from a PipeWire stream. The embedded helper uses Python 3, PyGObject, GStreamer 1.0 introspection data, the PipeWire plugin, videoconvert and appsink. Install the portal backend for your desktop. The helper runs in isolated mode (`python3 -I`). No extra Python file is needed.

- `CTASK_PIPEWIRE` selects a monitor. `CTASK_PIPEWIRE_WINDOW` lets you choose a window on desktops that support it. The first request allows 60 seconds for selection. Canceling returns `CTASK_CANCELLED` without attempting another capture method.
- Repeated captures reuse the selection. Call `ct_capture_close()` to stop sharing. On ScreenCast v4 or later, Ctask requests persistent monitor selection and rotates the private restore token in `$XDG_STATE_HOME/ctask/monitor.token` (default `~/.local/state/ctask/monitor.token`). Delete that file after closing the session to select a different monitor. Window selection remains per session. `ct_clear()` only frees one frame. Switching between window and monitor starts a new session.
- Frame coordinates are relative to the selected image. Pointer coordinates are logical desktop coordinates. Account for scaling and the window or monitor offset before using a pixel position as a click target. Selecting a window does not focus it.

`CTASK_INPUT_AUTO` prefers the Linux uinput keyboard and absolute pointer on Wayland. The user running the program needs write access to `/dev/uinput`. Use `CTASK_UINPUT` to require this backend. The devices persist across calls. Serialize input calls and call `ct_input_close()` after releasing held keys and buttons. Both capture and input also close at normal process exit.

Set the logical desktop size with `ct_uinput_size(width, height)` before moving the pointer. On KDE with one active display, Ctask can also read it from `kscreen-doctor -j` using Python 3. Update the size after a layout change. The range is 2 to 65536 per axis. The compositor controls mapping across multiple displays.

#### X11 and fallback tools

X11 keeps its previous capture and input tools. Wayland automatic mode can use the tools below when the portal is unavailable, uinput cannot be opened or the absolute pointer size is unknown.

| Distribution | X11 | Wayland |
| --- | --- | --- |
| Fedora | `sudo dnf install xdotool` | `sudo dnf install ydotool` |
| Debian | `sudo apt install xdotool` | `sudo apt install ydotool` |
| Ubuntu | `sudo apt install xdotool` | `sudo apt install ydotool` |
| Linux Mint | `sudo apt install xdotool` | `sudo apt install ydotool` |
| Arch Linux | `sudo pacman -S --needed xdotool` | `sudo pacman -S --needed ydotool` |

For the fallback, Ctask uses the key event syntax from [ydotool 1.x](https://github.com/ReimuNotMoe/ydotool). On Debian, Ubuntu, and Linux Mint, check `apt policy ydotool` first. If the candidate is 0.x, use a compatible backport or follow the upstream build instructions. On Debian 13 with [trixie-backports](https://packages.debian.org/stable-backports/ydotool) enabled, run `sudo apt install -t trixie-backports ydotool`.

Start `ydotoold` according to your distribution's instructions. The daemon needs access to `/dev/uinput`, and your user needs access to its socket. Run your program as your normal user.

For fallback screen capture, install `scrot` or ImageMagick on X11. On Wayland, use Spectacle for KDE Plasma, `grim` for Sway or Hyprland, or `gnome-screenshot` for GNOME if permitted.

## Usage

Save this as `example.c`. It prints the top-left pixel and reads English text from the same image. Pass a PNG path to work offline, or omit the path to capture the desktop.

```c
#define CTASK_IMPLEMENTATION
#include "ctask.h"
#include <stdio.h>

int main(int argc, char **argv) {
    ct_frame frame = {0};
    ct_pixel pixel;
    ct_status status = argc > 1 ? ct_load(&frame, argv[1])
                                : ct_capture(&frame, CTASK_SCREEN_AUTO);

    if (status == CTASK_OK)
        status = ct_get_pixel(&frame, 0, 0, &pixel);
    if (status == CTASK_OK)
        printf("RGB #%02X%02X%02X\n", pixel.r, pixel.g, pixel.b);

#ifndef CTASK_NO_OCR
    ct_ocr *ocr = NULL;
    char *text = NULL;
    if (status == CTASK_OK)
        status = ct_ocr_open(&ocr, "eng");
    if (status == CTASK_OK) {
        ct_rect area = {0, 0, frame.width, frame.height};
        status = ct_read_text(ocr, &frame, area, &text);
    }
    if (status == CTASK_OK)
        puts(text);
    ct_free_text(text);
    ct_ocr_close(ocr);
#endif

    if (status != CTASK_OK)
        fprintf(stderr, "%s\n", ct_error(status));
    ct_clear(&frame);
    return status != CTASK_OK;
}
```

### Reading a region

Coordinates start at the top-left corner of the captured image. A `ct_rect` holds `x`, `y`, `width`, and `height` in image pixels. To read a 300 × 80 region starting at (20, 40), replace the `area` declaration with `ct_rect area = {20, 40, 300, 80};`. The entire rectangle must fit inside the image.

Reuse the same frame for multiple pixel reads. A successful capture replaces its contents. On failure the previous image remains available, so check the return value before acting on it. Release the frame with `ct_clear` and avoid copying it by value.

For repeated OCR calls, reuse the engine and release each returned UTF-8 string with `ct_free_text`. Run `tesseract --list-langs` to see which language codes you can pass to `ct_ocr_open`.

### Sending a keystroke

The following snippet taps Enter in the **focused window**. Check the focus before calling it.

```c
ct_status result = ct_key(CTASK_INPUT_AUTO, KEY_ENTER, CTASK_TAP);
if (result != CTASK_OK)
    fprintf(stderr, "%s\n", ct_error(result));
```

Use Linux `KEY_*` codes. To hold a key, pair `CTASK_DOWN` with `CTASK_UP` on the same backend, including on error paths. A failed command may already have sent events, so Ctask does not retry it.

### Pixel tolerance

Use `ct_color_matches(pixel, (ct_pixel){255, 0, 0, 255}, 10.0)` after `ct_get_pixel` to test for red with 10% tolerance. It returns 1 when each RGB channel differs by at most 10% of 255 (25 integer levels). Alpha is ignored. Zero requires an exact match and 100 accepts any RGB value. An invalid percentage returns 0.

### Text and mouse movement

These calls affect the active desktop. Check the return value of each call before continuing.

```c
ct_status status = ct_type_text(CTASK_INPUT_AUTO, "Hello world!");
if (status == CTASK_OK)
    status = ct_move_to(CTASK_INPUT_AUTO, 650, 350, 750);
```

- `ct_type_text` and its interruptible variant wait 45 ms between characters. Use `ct_type_text_with_delay(CTASK_INPUT_AUTO, "Hello", 20)` or `ct_type_text_with_delay_interruptible(backend, text, delay_ms, cancel, user)` for a custom delay from 0 to 600000 ms. Zero disables the extra wait. External tools can add their own latency.
- `ct_type_text` supports US ASCII and Brazilian ABNT2 (ASCII plus ç/Ç) with uinput and ydotool. It checks `CTASK_LAYOUT`, then `XKB_DEFAULT_LAYOUT`, then the first layout in `/etc/X11/xorg.conf.d/00-keyboard.conf`. It defaults to US. Desktop layout switching is not tracked. Set `CTASK_LAYOUT=br` or `CTASK_LAYOUT=us` before launching if needed. A newline presses Enter. Unsupported characters return `CTASK_UNSUPPORTED_TEXT` before typing. The [xdotool backend](https://github.com/jordansissel/xdotool/blob/master/cmd_type.c) accepts UTF-8.
- `ct_paste_text(CTASK_INPUT_AUTO, "Olá!")` explicitly replaces the clipboard and sends Ctrl+V. Use this for up to 4096 UTF-8 bytes in applications that support Ctrl+V. Install wl-clipboard on Wayland or xclip on X11. The clipboard may retain the text.
- `ct_move_by(backend, dx, dy)` sends a relative movement. Each component ranges from −65535 to 65535 input units. Pointer acceleration can affect the distance.
- `ct_move_to(backend, x, y, duration_ms)` takes only a destination. Use 0 for an immediate move. Timed moves read the current position with kdotool on KDE Wayland or xdotool on X11. Other Wayland desktops require 0 ms. The interruptible form `ct_move_to_interruptible` accepts a cancellation callback and context.
- `ct_move_mouse(backend, ax, ay, bx, by, duration_ms)` moves to A and follows a straight line to B. Use nonnegative desktop coordinates. Zero milliseconds jumps straight to B. Command latency can affect timing. For the ydotool fallback on KDE Wayland install [kdotool](https://github.com/jinliu/kdotool) with `getmouselocation --shell` support in addition to ydotool. Use KWin logical coordinates. Ctask measures the pointer position and adjusts relative input throughout the movement. On other Wayland desktops, the fallback [ydotool absolute positioning](https://github.com/ReimuNotMoe/ydotool/blob/v1.0.4/Client/tool_mousemove.c) still depends on pointer acceleration and scaling.
- `ct_type_text_interruptible` and `ct_move_mouse_interruptible` take two extra arguments, an `int (*cancel)(void *)` callback and its context. Returning nonzero stops before the next chunk or pointer update with `CTASK_CANCELLED`. Completed input stays in effect.

### Mouse buttons, scrolling and dragging

Use `ct_scroll(backend, horizontal, direction)` for one wheel step. Set horizontal to 0 for vertical movement or 1 for horizontal movement. A direction of 1 scrolls up or right, and −1 scrolls down or left.

Use Linux button constants `BTN_LEFT`, `BTN_RIGHT`, `BTN_MIDDLE`, `BTN_SIDE` or `BTN_EXTRA`. A click acts at the current pointer location.

```c
ct_status status = ct_mouse_button(CTASK_INPUT_AUTO, BTN_RIGHT, CTASK_TAP);
if (status == CTASK_OK)
    status = ct_drag_mouse(CTASK_INPUT_AUTO, BTN_LEFT, 80, 60, 500, 300, 750);
```

For a manual hold, use `CTASK_DOWN` followed by `CTASK_UP` on the same button and backend, including on error paths. For a drag, `ct_drag_mouse` positions the pointer at A, presses there, moves to B, and releases. The interruptible variant `ct_drag_mouse_interruptible` takes a cancellation callback and context after the duration. It attempts release on cancellation and failure. The [ydotool click backend](https://github.com/ReimuNotMoe/ydotool/blob/v1.0.4/Client/tool_click.c) uses separate flags for press and release.

## Compiling

Run these commands in the directory containing `example.c` and `ctask.h`.

**With OCR**

```sh
cc -std=gnu11 -Wall -Wextra example.c -o example -lpng -ltesseract
./example screenshot.png
```

Replace `screenshot.png` with your PNG path. Run `./example` without arguments to capture the desktop.

**Without OCR**

```sh
cc -std=gnu11 -Wall -Wextra -DCTASK_NO_OCR example.c -o example -lpng
./example screenshot.png
```

Apply `-DCTASK_NO_OCR` to every source file in a multi-file build. For strict C11, replace `-std=gnu11` with `-std=c11 -D_POSIX_C_SOURCE=200809L`.

## Troubleshooting

| Status | What to check |
| --- | --- |
| `CTASK_NO_KDOTOOL` | Install kdotool on KDE Wayland. |
| `CTASK_POSITION` | Set `ct_uinput_size` for absolute input. For KDE cursor feedback, check that `kdotool getmouselocation --shell` reports the cursor and that the target is reachable. A failed approach prevents pressing the button. If the destination cannot be reached after pressing, Ctask attempts to release and reports an error. |
| `CTASK_MISSING` | Check portal dependencies, access to `/dev/uinput` and executable availability in `PATH`. |
| `CTASK_FAILED` | Read the tool's terminal output and check desktop permissions or the ydotool daemon. |
| `CTASK_TIMEOUT` | The external command exceeded its time limit. The default is 10 seconds per command. |
| `CTASK_BOUNDS` | Check the coordinates against `frame.width` and `frame.height`. |
| `CTASK_OCR_ERROR` | Check that the requested Tesseract language data is installed. |

## Tests

From a repository checkout, run `./tests/check.sh` or `CC=clang ./tests/check.sh`. The suite needs ImageMagick, fontconfig, a sans-serif font, and English Tesseract data. It generates a temporary PNG, performs real OCR, and uses simulated desktop commands, portal frames and uinput devices so no keystrokes reach your windows.

## License

Ctask is available under the [MIT License](../LICENSE). Copyright © 2026 Justo Vezes.
