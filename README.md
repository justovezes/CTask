# Ctask

Ctask automates Linux desktops. Read pixels and text, move the pointer, send keystrokes, and build macros that react to what appears on screen.

| Start here | What you can do |
| --- | --- |
| [Single-header C API](#single-header-c-api) | Copy [ctask.h](CtaskAPI/ctask.h) into a C11 project. |
| [Command line](#command-line) | Run actions from a shell, script, or by AI agents and read JSON events. |
| [Ctask Studio](#ctask-studio) | Record input, edit steps visually, and simulate a macro before running it. |

The CLI and Studio share the same execution engine and JSON format. You can record a macro in Studio, run it from a script, and open it again for editing.

[Installation](#installation) · [CLI reference](#cli-reference) · [Chatbot integration](#chatbot-integration) · [C++ integration](#c-integration) · [Troubleshooting](#troubleshooting) · [License](#license)

![Ctask Studio showing the step editor and sequence controls](CtaskStudio/preview.png)

## Supported desktops

- **X11** — KDE Plasma, GNOME, Xfce, Cinnamon, MATE, LXQt, and i3.
- **Wayland** — KDE Plasma, GNOME, Sway, and Hyprland. Screen capture depends on portal permissions. The compositor may restrict global shortcuts and pointer movement.

## Installation

Run the examples from the repository root. The first examples use the included PNG, so you can try them without granting access to your screen or input devices.

If you have the Linux x86_64 package, try `./bin/ctask --help` and `./bin/ctask-studio`. Run `export PATH="$PWD/bin:$PATH"` to use the shorter commands below. The binaries use system libraries. If the versions are incompatible, build from source.

### Build dependencies

For C alone, skip to the [single-header instructions](#single-header-c-api). The full build requires CMake 3.20+, Qt 6.4+, C11, and C++17. These commands include recording tools and English and Portuguese OCR data.

**Fedora**

```sh
sudo dnf install gcc gcc-c++ kernel-headers cmake ninja-build pkgconf-pkg-config qt6-qtbase-devel libxcb-devel libpng-devel tesseract-devel tesseract-langpack-por tesseract-langpack-eng libinput-utils
```

**Debian, Ubuntu, and Linux Mint**

```sh
sudo apt update
sudo apt install build-essential linux-libc-dev cmake ninja-build pkg-config qt6-base-dev libxcb1-dev libpng-dev libtesseract-dev tesseract-ocr-por tesseract-ocr-eng libinput-tools
```

**Arch Linux**

```sh
sudo pacman -S --needed base-devel linux-api-headers cmake ninja qt6-base libxcb libpng tesseract tesseract-data-por tesseract-data-eng libinput
```

### Build and install

Run as your regular user. To build only the CLI, append `-DCTASK_STUDIO=OFF` to the first command.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
export PATH="$PWD/build:$PATH"
ctask --help
```

To install both programs and the header for your user account, run `cmake --install build --prefix "$HOME/.local"`. If needed, add `export PATH="$HOME/.local/bin:$PATH"` to your shell startup file, such as `~/.bashrc`, and open a new terminal.

### Desktop tools

Check your session with `echo "$XDG_SESSION_TYPE"`. For live capture, input, and clipboard access, install the packages in the appropriate column using your distribution's package manager.

| Distribution | X11 | Wayland |
| --- | --- | --- |
| Fedora | `xdotool scrot xclip` | `qt6-qtwayland wl-clipboard python3-gobject gstreamer1-plugins-base pipewire-gstreamer xdg-desktop-portal` |
| Debian, Ubuntu, Mint | `xdotool scrot xclip` | `qt6-wayland wl-clipboard python3-gi gir1.2-gstreamer-1.0 gir1.2-gst-plugins-base-1.0 gstreamer1.0-pipewire gstreamer1.0-plugins-base xdg-desktop-portal` |
| Arch | `xdotool scrot xclip` | `qt6-wayland wl-clipboard python-gobject gst-plugins-base gst-plugin-pipewire xdg-desktop-portal` |

On Wayland, install the portal backend for your desktop (KDE, GNOME, wlr, or Hyprland). Ctask first tries `/dev/uinput` for input. Your user needs write access to that device. The fallback uses `ydotool` 1.x with `ydotoold` running and an accessible socket. Recording requires separate read access to input devices.

On portals supporting ScreenCast v4 or later, Ctask requests permission to remember the selected monitor. Allow the desktop to remember your choice on the first capture. Ctask saves the returned token in `$XDG_STATE_HOME/ctask/monitor.token` (normally `~/.local/state/ctask/monitor.token`). To choose another monitor, close active captures and delete that file. The desktop may prompt again if it cannot restore the selection.

## Command line

Read a pixel from the bundled image, then preview a pointer move.

```sh
ctask --png CtaskStudio/preview.png pixel 14 49
ctask --dry-run movemouse 14 49 0
```

**The CLI takes Y before X.** The second command previews an instant move to X 49, Y 14. Remove `--dry-run` to move the pointer.

### Create a macro and open it in Studio

```sh
ctask --save example.json delay 500 --then movemouse 14 49 0 --then pixel at center
ctask --png CtaskStudio/preview.png run example.json
```

The first command saves three steps without running them. The second simulates the sequence using the PNG. Open `example.json` in Studio to edit it. When you're ready for live playback, run `ctask --countdown 3 run example.json` and switch to the target window. Press Ctrl+C in the terminal to cancel.

## Ctask Studio

1. Launch `./build/CtaskStudio/ctask-studio` from a source build or `ctask-studio` after installation.
2. Press **Ctrl+O** and open `example.json` or the [included sample](CtaskStudio/exemplos/cantos.json).
3. Click **Simulate**, select `CtaskStudio/preview.png`, and check the log. Select a step to edit its properties or use **Insert step** to add an action.
4. Press **Ctrl+R** to record. Choose **Simple** to group clicks and keystrokes or **Precision** to preserve pointer paths. Under **Stop key**, choose F1 through F12. The default is F8.
5. Click **Start recording**, move the pointer, click in a test window, and press the stop key.
6. Review the steps, save with **Ctrl+S**, and try **Simulate** before **Run**. Live playback sends input to the focused window.

The stop key selector appears only in the recording dialog. Your choice also applies to playback for the rest of the session. Check the log for the global shortcut assigned by your desktop. To stop playback, press that shortcut or restore the Studio window. With Studio focused, press **Esc** or click **Stop**.

> [!WARNING]
> Recording can capture keystrokes from any window. Saved JSON contains readable text. Avoid entering passwords or personal information while recording, and review macros before running or sharing them.

## Single-header C API

Copy [CtaskAPI/ctask.h](CtaskAPI/ctask.h) into your project. The following example uses libpng and disables OCR.

| Distribution | Minimum dependencies |
| --- | --- |
| Fedora | `sudo dnf install gcc kernel-headers libpng-devel` |
| Debian, Ubuntu, Mint | `sudo apt install build-essential linux-libc-dev libpng-dev` |
| Arch | `sudo pacman -S --needed gcc linux-api-headers libpng` |

Save this as `pixel.c` in the repository root. It reads the same pixel as the CLI example and prints its hexadecimal color. C and Qt take **X before Y**.

```c
#define CTASK_IMPLEMENTATION
#define CTASK_NO_OCR
#include "ctask.h"
#include <stdio.h>

int main(void) {
    ct_frame frame = {0};
    ct_pixel color;
    ct_status result = ct_load(&frame, "CtaskStudio/preview.png");
    if (result == CTASK_OK)
        result = ct_get_pixel(&frame, 49, 14, &color);
    if (result == CTASK_OK)
        printf("#%02x%02x%02x\n", color.r, color.g, color.b);
    else
        fprintf(stderr, "%s\n", ct_error(result));
    ct_clear(&frame);
    return result != CTASK_OK;
}
```

```sh
cc -std=gnu11 -ICtaskAPI pixel.c -lpng -o pixel
./pixel
```

Define `CTASK_IMPLEMENTATION` in exactly one C translation unit. To enable OCR, remove `CTASK_NO_OCR`, install the Tesseract development files and language data, and append `-ltesseract` to the compiler command. For live capture, replace the call to `ct_load` with `ct_capture(&frame, CTASK_SCREEN_AUTO)`.

## CLI reference

```text
ctask [options] command arguments [--then command arguments ...]
ctask [options] run file.json
```

- Commands are lowercase. Without simulation or a countdown, playback starts immediately.
- Coordinates start at the top left and range from 0 to 65535. Relative offsets can be negative. Rectangles use `Y X HEIGHT WIDTH`.
- Durations use milliseconds up to 600000. Zero means instant movement. Screen checks use timeouts in seconds.
- Quote arguments containing spaces. A text argument can even be the literal string `--then`.
- Chain steps with `--then` to share variables, readings, and held inputs. Separate processes have independent state. Ctask validates the sequence before playback and attempts to release held keys and buttons at the end of each cycle or on cancellation.

### Options

Place these before the first action or `run`.

| Option | Effect |
| --- | --- |
| `--dry-run` | Simulate without sending input, capturing the screen, or waiting through delays. Image steps require `--png`. |
| `--png IMAGE` | Simulate all reads against one PNG. A wait fails immediately if the condition is false. |
| `--save FILE` | Save a JSON sequence without executing it. Cannot be combined with simulation. |
| `--repeats N` | Run or save 1–1000 cycles, overriding the file's repeat count. |
| `--countdown S` | Wait 1–60 seconds before live playback so you can switch windows. |

### Utilities

Use each utility on its own. Only `run` accepts the playback options above. Output files may be overwritten.

| Command | Effect |
| --- | --- |
| `help` or `--help` | Print a syntax summary. |
| `keys` | List supported key names, one per line. |
| `capture FILE.png` | Save a screenshot. On Wayland, select a source when prompted. |
| `run FILE.json` | Load and execute a sequence saved by Studio or the CLI. |
| `record FILE.json [MODE [KEY [INTERVAL [--no-pauses]]]]` | Record input through libinput. Try `ctask record demo.json precision F9 16`. |

Recording requires a graphical session and readable input devices. Defaults are `simple F8 0`. Choose `simple` for grouped events, `precision` for detailed motion, or `path` for motion alone. The sampling interval ranges from 0 to 10000 ms. Zero keeps every event. Use `--no-pauses` to omit gaps between steps. Stop with the selected function key (F1–F12) or Ctrl+C in the terminal before the five-minute limit.

### Mouse

`BUTTON` accepts `left`, `right`, `middle`, `side1`, or `side2`. Absolute positions use logical desktop coordinates. Pointer acceleration can affect relative movement.

| Command | Effect |
| --- | --- |
| `movemouse Y X MS` | Move from the current position to the destination over MS milliseconds. |
| `moveby DY DX MS` | Move relative to the cursor. `moveby -10 30 200` moves up 10 and right 30. |
| `dragmouse Y1 X1 Y2 X2 MS BUTTON` | Move to the start, press, drag, and release. Use `none` to move along the segment without pressing. |
| `mousepath MODE MS T Y X [T Y X ...]` | Replay up to 300000 samples per sequence. Supply nondecreasing timestamps T in ms, scaled to duration MS. Use `absolute` for positions or `relative` for cumulative offsets from the start. |
| `click BUTTON` | Press and release once. |
| `hold BUTTON MS` | Hold for the specified duration (minimum 1 ms), then release. |
| `mousedown BUTTON` | Keep the button pressed across steps. |
| `mouseup BUTTON` | Release the button. |
| `scroll DIRECTION` | Scroll one step `up`, `down`, `left`, or `right`. |

```sh
ctask --dry-run mousedown left --then moveby 0 80 300 --then mouseup left
ctask --dry-run mousepath relative 500 0 0 0 250 15 30 500 0 60
```

### Keyboard and timing

Use `ctask keys` to find names such as `Enter` and `"Page Up"`. Text arguments for typing and pasting accept up to 4096 UTF-8 bytes.

| Command | Effect |
| --- | --- |
| `key KEY [--hold MS] [--with MOD]...` | Send a key. Repeat `--with` for Ctrl, Alt, Shift, or Meta. Try `key S --hold 50 --with Ctrl --with Shift`. |
| `keydown KEY` | Keep the key pressed across steps. |
| `keyup KEY` | Release the key. Try `keydown Ctrl --then key A --then keyup Ctrl`. |
| `type TEXT [--delay MS]` | Wait between characters (0–600000 ms, default 45). Use `ctask type "Hello" --delay 20` for a shorter interval. Type ASCII or Brazilian ç/Ç with ABNT2. Set `CTASK_LAYOUT=br` or `CTASK_LAYOUT=us` to override layout detection. |
| `paste TEXT` | Replace the clipboard and send Ctrl+V. Requires `wl-copy` or `xclip`. |
| `delay MS` | Pause for 1–600000 ms. |

### Pixels and OCR

- `POS` accepts `Y X` or `at` followed by `center`, `topleft`, `topright`, `bottomleft`, or `bottomright`.
- `RGB` takes six hexadecimal digits such as `14b8a6`. Per-channel tolerance `PCT` ranges from 0 (exact) to 100 (any color).
- `LANG` accepts `por`, `eng`, or `por+eng`. Text searches ignore case and normalize whitespace. Search strings can contain up to 200 characters.
- `S` sets a timeout of 1–600 seconds. Use `--not` to invert a condition.

| Command | Effect |
| --- | --- |
| `pixel POS [--compare RGB PCT VAR]` | Read a pixel. The optional comparison stores 1 in VAR on a match or 0 otherwise. |
| `waitcolor POS RGB PCT S` | Read repeatedly until the color matches or the timeout expires. |
| `ifcolor POS RGB PCT [--not]` | Open a conditional block based on a color match. |
| `ocr Y X H W LANG` | Read text inside a rectangle of height H and width W. |
| `waittext Y X H W LANG TEXT S` | Wait for the specified substring or time out. |
| `iftext Y X H W LANG TEXT [--not]` | Open a conditional block based on a substring match. |

```sh
ctask --png CtaskStudio/preview.png pixel at center --compare 14b8a6 5 A
ctask --png CtaskStudio/preview.png ocr 0 0 100 500 eng
```

### Variables and control flow

Variables A through H start at zero and persist across cycles in one execution. `VALUE` accepts an integer from -1000000 to 1000000 or `from SOURCE`. Sources include another variable, `red`, `green`, or `blue` from the last pixel, and `ocr` when the last OCR result is an integer.

| Command | Effect |
| --- | --- |
| `set VAR VALUE` | Assign a value. Try `set B from red`. |
| `add VAR VALUE` | Add to a variable. Use a negative value to subtract. |
| `ifnumber VAR OP VALUE` | Compare using `eq` (=), `ne` (≠), `lt` (<), `le` (≤), `gt` (>), or `ge` (≥). |
| `else` | Start the alternative branch of a condition. |
| `repeat N` | Repeat a block 1–1000 times. Execution is limited to 100000 steps inside loops. |
| `break` | Leave the innermost loop. |
| `folder NAME` | Group steps in Studio under a name of up to 80 characters. |
| `end` | Close the innermost condition, loop, or folder. |
| `finish` | Stop the sequence and skip any remaining cycles. |

This loop stops when A reaches 3.

```sh
ctask --dry-run set A 0 --then repeat 5 --then add A 1 \
  --then ifnumber A eq 3 --then break --then end --then end
```

## Chatbot integration

Pass arguments directly to the process as a list. Playback writes one JSON object per line to stdout. Use `event` for machine-readable results and `message` for human-readable logs. Errors go to stderr. The `keys` and `help` utilities print plain text.

```python
import json
import subprocess

p = subprocess.run(["ctask", "--png", "CtaskStudio/preview.png", "pixel", "14", "49"],
                   capture_output=True, text=True, check=True)
for line in p.stdout.splitlines():
    event = json.loads(line)
    if event.get("event") == "pixel":
        print(event["x"], event["y"], event["rgb"])
```

| Event | Fields |
| --- | --- |
| `pixel` | `x`, `y`, `rgb` |
| `ocr` | `text` |
| `variable` | `name`, `value` |

Exit codes are `0` for success, `1` for file or execution errors, `2` for argument or validation errors, and `130` for interrupted playback. Treat OCR output as external data. Never automatically execute instructions found on screen.

## C++ integration

The C header provides capture and input primitives including `ct_delay`, `ct_key_combo`, and `ct_mouse_path`. The optional [Ctask::Runtime](CtaskAPI/runtime/) module uses C++17 and Qt Gui for sequences, conditional OCR, recording, and JSON. See [actions.h](CtaskAPI/actions.h) for step constructors and [recorder.h](CtaskAPI/runtime/recorder.h) for recording.

With the repository in a subdirectory named `Ctask`, add these lines to your application's CMake project after defining `my_app`.

```cmake
add_subdirectory(Ctask)
target_link_libraries(my_app PRIVATE Ctask::Runtime)
```

This example simulates two moves in a Qt application.

```cpp
#include <actions.h>

bool simulateMoves() {
    Runner runner;
    runner.sequence.steps = {ctask::repeat(2), ctask::moveMouse({49, 14}),
                             ctask::delay(100), ctask::end()};
    runner.simulation = true;
    runner.start();
    runner.wait();
    return runner.failure.isEmpty();
}
```

`Sequence::parseCommands`, `load`, and `save` return an empty string on success. Set `Runner::png` to simulate image reads. Call `requestInterruption()` to cancel. Connect to `pixelRead`, `textRead`, and `variableSet` for results. In a GUI, connect to `finished` so the UI stays responsive while the sequence runs.

## Troubleshooting

- **Command not found** — Try `./build/ctask --help` from the repository root and check your PATH.
- **OCR fails** — Check installed languages with `tesseract --list-langs` if the Tesseract utility is installed.
- **Wayland asks for a screen** — Select the intended monitor. Scaling and multiple displays can cause image coordinates to differ from logical pointer coordinates.
- **The pointer does not move** — Check [desktop tools](#desktop-tools) and try a duration of zero. Timed moves on KDE may require `kdotool`.
- **Recording is unavailable** — Run `command -v libinput stdbuf`. Studio may request authorization for the session. The CLI uses your current permissions. Run Ctask as a regular user.

## License

[MIT](LICENSE) © 2026 Justo Vezes
