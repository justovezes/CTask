#!/bin/sh
set -eu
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
  *) echo "${0##*/} $*" >>log ;;
esac
SH
chmod +x mocks/backend
for name in grim spectacle scrot import xdotool ydotool; do ln -s backend "mocks/$name"; done
echo '#define CTASK_IMPLEMENTATION
#include "ctask.h"' > impl.c
for mode in full minimal; do
  flags=-ltesseract
  if [ "$mode" = minimal ]; then flags=-DCTASK_NO_OCR; fi
  ${CC:-cc} -std=c11 -Wall -Wextra -Werror -pedantic -D_POSIX_C_SOURCE=200809L \
    -DCTASK_TIMEOUT_MS=300 ${CFLAGS:-} -I"$root" impl.c "$root/tests/check.c" -lpng "$flags" -o check
  : >log
  PATH="$PWD/mocks" CTASK_MOCK_DIR="$PWD/mocks" XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=sway ./check
  diff -u - log <<'EXPECTED'
ydotool key 30:1 30:0
ydotool key 28:1
ydotool key 28:0
xdotool key 38
EXPECTED
done
