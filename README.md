# CTask

CTask is a single-header C11 library for Linux desktop automation. Capture the screen or open a PNG, inspect RGBA pixels, read text with Tesseract, and send keystrokes to the focused window.

**Version 0.1.0** · [Download ctask.h](https://raw.githubusercontent.com/justovezes/CTask/main/ctask.h) · [Installation](#installation) · [Usage](#usage) · [Compilation](#compilation)

## Supported Linux distributions

CTask uses standard Linux input codes and libpng. Your desktop session determines which screen capture and keyboard tools work.

| Distribution | Validation |
| --- | --- |
| Fedora Linux 45 | Built with GCC and Clang. PNG reading, pixel access, and English OCR passed. |
| Debian, Ubuntu, Linux Mint | Installation instructions provided. Local testing is pending. |
| Arch Linux | Installation instructions provided. Local testing is pending. |

Other Linux distributions should work if they provide a C11 compiler, Linux userspace headers, and libpng 1.6 with its simplified API. OCR also requires Tesseract and language data. You can process PNG files on a machine without a graphical session.

### Desktop compatibility

The tests simulate command selection for the desktops below. Live capture and keyboard input still need verification on each desktop. The live capture test on Fedora KDE Wayland failed in the test environment.

| Desktop session | Capture tools in order of preference | Keyboard |
| --- | --- | --- |
| KDE Plasma on Wayland | Spectacle, grim | ydotool |
| GNOME on Wayland | gnome-screenshot, if permitted | ydotool |
| Sway, Hyprland, other Wayland sessions | grim, Spectacle, gnome-screenshot | ydotool |
| KDE Plasma on X11 | Spectacle, scrot, ImageMagick, gnome-screenshot | xdotool or ydotool |
| GNOME on X11 | gnome-screenshot, scrot, ImageMagick, Spectacle | xdotool or ydotool |
| XFCE, Cinnamon, MATE, LXQt, i3 on X11 | scrot, ImageMagick, Spectacle, gnome-screenshot | xdotool or ydotool |

On Wayland, [grim](https://manpages.debian.org/trixie/grim/grim.1.en.html) requires screencopy support. [Spectacle](https://github.com/KDE/spectacle/blob/master/src/Platforms/PlatformLoader.cpp) uses KWin for Wayland capture. If GNOME blocks `gnome-screenshot`, installing Spectacle will not enable capture there. You can still use `ct_load` with an existing PNG.

## Installation

### 1. Install the build dependencies

Choose the command for your distribution. These commands include English OCR support. If you plan to compile without OCR, omit the Tesseract packages.

**[Fedora](https://packages.fedoraproject.org/pkgs/tesseract/tesseract-devel/)**

```sh
sudo dnf install gcc kernel-headers libpng-devel tesseract-devel tesseract tesseract-langpack-eng
```

**[Debian](https://packages.debian.org/stable/libtesseract-dev), [Ubuntu](https://packages.ubuntu.com/noble/libtesseract-dev), and Linux Mint**

```sh
sudo apt update
sudo apt install build-essential linux-libc-dev libpng-dev libtesseract-dev tesseract-ocr tesseract-ocr-eng
```

**[Arch Linux](https://archlinux.org/packages/extra/x86_64/tesseract/)**

```sh
sudo pacman -S --needed gcc linux-api-headers libpng tesseract tesseract-data-eng
```

### 2. Add the header to your project

Download [ctask.h](ctask.h) into the directory containing your C source files. You can also run the following command from that directory.

```sh
curl -fL https://raw.githubusercontent.com/justovezes/CTask/main/ctask.h -o ctask.h
```

Define `CTASK_IMPLEMENTATION` before the first inclusion of `ctask.h` in **exactly one C file**. In all other source files, include the header without that definition.

### 3. Set up desktop tools

Skip this step if you only read PNG files. Check your current session with `echo "$XDG_CURRENT_DESKTOP $XDG_SESSION_TYPE"`. Use your package manager to install one compatible tool from each column you need in the [desktop table](#desktop-compatibility).

- **Screen capture** looks for executables in `PATH`. For ImageMagick, CTask tries `import` and then `magick import` if the standalone command is missing.
- **Keyboard input** uses `xdotool` on X11 when available for the requested key. On Wayland, install [ydotool](https://github.com/ReimuNotMoe/ydotool) and start `ydotoold` according to your distribution's instructions. The daemon needs access to `/dev/uinput`, and your user needs access to its socket. Run your program as your normal user.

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

## Compilation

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
