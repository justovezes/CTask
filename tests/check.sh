#!/bin/sh
set -eu
export CTASK_LAYOUT=us
cd "$(dirname "$0")/.."
root=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir mocks
tool=magick
command -v magick >/dev/null || tool=convert
"$tool" -size 420x120 xc:white -fill black -font "$(fc-match -f '%{file}' sans)" -pointsize 64 -gravity center -annotate 0 HELLO sample.png
echo invalid >bad.png
cat > mocks/backend <<'SH'
#!/bin/sh
case "${0##*/}" in
  grim) exit 1 ;;
  spectacle) test "$5" = --output || exit 1; /bin/cp sample.png "$6" ;;
  scrot) test "$XDG_SESSION_TYPE" = x11 || exit 1; /bin/cp sample.png "$1" ;;
  import) exec /bin/sleep 5 ;;
  wl-copy) /bin/cat >clipboard ;;
  *) echo "${0##*/} $*" >>log
     if [ "$1" = type ]; then /bin/cat >>typed; fi ;;

esac
SH
chmod +x mocks/backend
for name in grim spectacle scrot import xdotool ydotool wl-copy; do ln -s backend "mocks/$name"; done
echo '#define CTASK_IMPLEMENTATION
#define CTASK_UINPUT_PATH "/dev/ctask-test-nonexistent"
#include "ctask.h"' > impl.c
for mode in full minimal; do
  flags=-ltesseract
  if [ "$mode" = minimal ]; then flags=-DCTASK_NO_OCR; fi
  ${CC:-cc} -std=c11 -Wall -Wextra -Werror -pedantic -D_POSIX_C_SOURCE=200809L \
    -DCTASK_TIMEOUT_MS=300 ${CFLAGS:-} -I"$root/CtaskAPI" impl.c "$root/tests/check.c" -lpng "$flags" -o check
  : >log
  : >typed
  PATH="$PWD/mocks" CTASK_MOCK_DIR="$PWD/mocks" XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=sway ./check
  diff -u - log <<'EXPECTED'
ydotool key 30:1 30:0
ydotool key 28:1
ydotool key 28:0
xdotool key 38
xdotool type --file -
xdotool type --file -
ydotool type -f -
xdotool mousemove 100 200
xdotool mousemove 99 98
xdotool mousemove 10 20
ydotool mousemove --absolute -x 40 -y 50
ydotool mousemove -x -30 -y -30
ydotool mousemove --absolute -x 4 -y 5
ydotool type -f -
ydotool key 29:1
ydotool key 47:1 47:0
ydotool key 29:0
ydotool click 0xC1
xdotool click 2
xdotool mousedown 3
xdotool mouseup 3
ydotool mousemove --absolute -x 90 -y 20
ydotool click 0x40
ydotool mousemove -x -45 -y 20
ydotool click 0x80
EXPECTED
  test "$(cat clipboard)" = "ação"
  printf 'Olá!\n--abc $() \\n fim--help\n\t\\n0123456789abcdef' | cmp - typed
done

# Exercise the public API with an isolated PATH and verify the actual argv.
cat > mocks/backend <<'SH'
#!/bin/sh
set -eu
name=${0##*/}
echo "$name" >>log
if [ "$name" = "$FAIL" ]; then exit 1; fi
case "$name" in
  grim|scrot) test "$#" = 1 ;;
  spectacle) test "$1 $2 $3 $4 $5" = "--new-instance --background --nonotify --fullscreen --output"; shift 5 ;;
  gnome-screenshot) test "$1" = -f; shift ;;
  magick) test "$1" = import; shift; test "$1 $2" = "-window root"; shift 2 ;;
  import) test "$1 $2" = "-window root"; shift 2 ;;
  xdotool) test "$*" = "key 38"; exit ;;
  ydotool) test "$*" = "key 30:1 30:0"; exit ;;
  *) exit 1 ;;
esac
/bin/cp sample.png "$1"
SH
ln -s backend mocks/gnome-screenshot
ln -s backend mocks/magick
unset SWAYSOCK HYPRLAND_INSTANCE_SIGNATURE WAYLAND_SOCKET WAYLAND_DISPLAY XDG_SESSION_DESKTOP DESKTOP_SESSION
scenario() {
  : >log
  XDG_SESSION_TYPE="$1" XDG_CURRENT_DESKTOP="$2" FAIL="${4:-}" \
    PATH="$PWD/mocks" CTASK_MOCK_DIR="$PWD/mocks" ./check "${5:-ok}"
  actual=$(paste -sd ' ' log)
  if [ "$actual" != "$3" ]; then
    echo "$1 $2 expected '$3', got '$actual'" >&2
    exit 1
  fi
}
for desktop in XFCE X-Cinnamon MATE LXQt i3; do
  scenario x11 "$desktop" "scrot xdotool"
done
scenario X11 KDE "spectacle xdotool"
scenario x11 GNOME "gnome-screenshot xdotool"
scenario wayland KDE "spectacle ydotool"
scenario wayland ubuntu:GNOME "gnome-screenshot ydotool"
scenario wayland gnome-classic "gnome-screenshot ydotool" gnome-screenshot failed
scenario wayland Hyprland "grim ydotool"
scenario wayland sway "grim ydotool"
DISPLAY=:99 scenario '' sway "grim ydotool"
WAYLAND_DISPLAY=wayland-1 DISPLAY=:99 scenario '' unknown "grim ydotool"
XDG_SESSION_DESKTOP=plasma scenario Wayland '' "spectacle ydotool"
DESKTOP_SESSION=/usr/share/wayland-sessions/plasma.desktop scenario '' '' "spectacle ydotool"
scenario x11 i3 "scrot import xdotool" scrot
scenario x11 i3 "scrot xdotool" xdotool keyfail
unlink mocks/import
scenario x11 XFCE "scrot magick xdotool" scrot
unlink mocks/scrot
unlink mocks/magick
unlink mocks/gnome-screenshot
unlink mocks/xdotool
scenario x11 GNOME "spectacle ydotool"
scenario wayland GNOME "ydotool" '' missing
echo "Desktop routing OK"

# Substitute a tiny binary protocol fixture for Python and the actual portal.
cat >mocks/python3 <<'SH'
#!/bin/sh
set -eu
printf "%s" "$3" >helper.py
exec 1>&0
read_frame_request() {
  test "$(/bin/dd bs=1 count=1 2>/dev/null)" = F
}
frame() {
  printf '\002\000\000\000\001\000\000\000'
  printf "$1"
  printf '\000\000\377\000\000\000\377'
}
read_frame_request
if [ "$4" = 2 ]; then
  frame '\003'
elif [ -e shared ]; then
  printf '\000\000\000\000\002\000\000\000'
else
  : >shared
  frame '\001'
  read_frame_request
  frame '\002'
fi
SH
chmod +x mocks/python3
${CC:-cc} -std=c11 -Wall -Wextra -Werror -pedantic -D_POSIX_C_SOURCE=200809L \
  ${CFLAGS:-} "$root/tests/wayland.c" -lpng -o wayland
PATH="$PWD/mocks" CTASK_MOCK_DIR="$PWD/mocks" XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=KDE ./wayland
XDG_STATE_HOME="$tmp/state" python3 -I "$root/tests/portal.py"
