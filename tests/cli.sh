#!/bin/sh
set -eu
cli=$1
png=$(dirname "$0")/../CtaskStudio/preview.png
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
reject() {
  if "$cli" --dry-run "$@" >"$tmp/out" 2>/dev/null; then exit 1; fi
  test ! -s "$tmp/out"
}
reject movemouse 1 2
reject click left --then movemouse -1 2 0
reject mousepath relative 500 5 1 3 4 0 0
reject repeat 3 --then key A
reject break
reject pixel 1 2
reject key Invalid
reject pixel 0 0 --compare ffffff nan A
"$cli" --dry-run movemouse 14 49 0 | grep 'X 49 .*Y 14'
"$cli" --save "$tmp/m.json" folder demo --then keydown Ctrl --then key A --hold 1 \
 --then keyup Ctrl --then key S --with Ctrl --with Shift --then type --then \
 --then paste 'hello world' --then click right --then hold middle 20 \
 --then mousedown left --then moveby -1 4 100 --then mouseup left --then scroll down \
 --then dragmouse 1 2 3 4 500 none --then mousepath relative 200 0 0 0 200 -10 20 \
 --then delay 1 --then end --then set A 1 --then repeat 3 --then add A 2 \
 --then ifnumber A ge 5 --then break --then else --then delay 1 --then end \
 --then end --then finish --then set A 8
"$cli" --dry-run run "$tmp/m.json" >"$tmp/out"
grep 'A = 5' "$tmp/out"
! grep 'A = 8' "$tmp/out"
"$cli" --png "$png" pixel 14 49 --compare ffffff 100 A --then set B from red \
 --then ifcolor at center 112233 100 --then waitcolor at topleft 112233 100 1 --then end | grep 'A = 1'
"$cli" --save "$tmp/ocr.json" ocr 0 0 100 200 eng --then iftext 0 0 100 200 por hello --not \
 --then waittext 0 0 100 200 por+eng world 1 --then end
cat >"$tmp/libinput" <<'MOCK'
#!/bin/sh
echo 'event1 DEVICE_ADDED keyboard cap:kp'
echo 'event1 KEYBOARD_KEY +0.050s KEY_F2 (60) pressed'
echo 'event1 KEYBOARD_KEY +0.100s KEY_F2 (60) released'
echo 'event1 KEYBOARD_KEY +0.150s KEY_F8 (66) pressed'
MOCK
chmod +x "$tmp/libinput"
ln -s "$(command -v stdbuf)" "$tmp/stdbuf"
QT_QPA_PLATFORM=offscreen PATH="$tmp" "$cli" record "$tmp/record.json"
"$cli" --dry-run run "$tmp/record.json" | grep F2
reject type hello --delay -1
reject type hello --delay 600001
reject paste hello --delay 10
"$cli" --dry-run type hello | grep '45 ms/char'
"$cli" --save "$tmp/typing.json" type hello --delay 17 --then type world --delay 0
"$cli" --dry-run run "$tmp/typing.json" >"$tmp/typing.out"
grep '17 ms/char' "$tmp/typing.out"
grep '0 ms/char' "$tmp/typing.out"
