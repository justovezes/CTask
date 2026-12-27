# CTask

CTask is a single-header C11 library for Linux desktop automation. Capture the screen or open a PNG, inspect RGBA pixels, read text with Tesseract, and send keystrokes to the focused window.

**Version 0.1.0** · [Download ctask.h](https://raw.githubusercontent.com/justovezes/CTask/main/ctask.h) · [Installing](#installing) · [Usage](#usage) · [Compiling](#compiling)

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

For keyboard input, choose the command for your distribution and session.

| Distribution | X11 | Wayland |
| --- | --- | --- |
| Fedora | `sudo dnf install xdotool` | `sudo dnf install ydotool` |
| Debian | `sudo apt install xdotool` | `sudo apt install ydotool` |
| Ubuntu | `sudo apt install xdotool` | `sudo apt install ydotool` |
| Linux Mint | `sudo apt install xdotool` | `sudo apt install ydotool` |
| Arch Linux | `sudo pacman -S --needed xdotool` | `sudo pacman -S --needed ydotool` |

CTask uses the key event syntax from [ydotool 1.x](https://github.com/ReimuNotMoe/ydotool). On Debian, Ubuntu, and Linux Mint, check `apt policy ydotool` first. If the candidate is 0.x, use a compatible backport or follow the upstream build instructions. On Debian 13 with [trixie-backports](https://packages.debian.org/stable-backports/ydotool) enabled, run `sudo apt install -t trixie-backports ydotool`.

Start `ydotoold` according to your distribution's instructions. The daemon needs access to `/dev/uinput`, and your user needs access to its socket. Run your program as your normal user.

For screen capture, install `scrot` or ImageMagick on X11. On Wayland, use Spectacle for KDE Plasma, `grim` for Sway or Hyprland, or `gnome-screenshot` for GNOME if permitted.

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

Use Linux `KEY_*` codes. To hold a key, pair `CTASK_DOWN` with `CTASK_UP` on the same backend, including on error paths. A failed command may already have sent events, so CTask does not retry it.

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
| `CTASK_MISSING` | Check that the selected executable is in your program's `PATH`. |
| `CTASK_FAILED` | Read the tool's terminal output and check desktop permissions or the ydotool daemon. |
| `CTASK_TIMEOUT` | The external command exceeded its time limit. The default is 10 seconds per command. |
| `CTASK_BOUNDS` | Check the coordinates against `frame.width` and `frame.height`. |
| `CTASK_OCR_ERROR` | Check that the requested Tesseract language data is installed. |

## Tests

From a repository checkout, run `./tests/check.sh` or `CC=clang ./tests/check.sh`. The suite needs ImageMagick, fontconfig, a sans-serif font, and English Tesseract data. It generates a temporary PNG, performs real OCR, and uses simulated desktop commands so no keystrokes reach your windows.

## License

CTask is available under the [MIT License](LICENSE). Copyright © 2026 Justo Vezes.
