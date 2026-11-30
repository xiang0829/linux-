#!/usr/bin/env bash
# 弹出真实 xterm 窗口，逐条键入命令，截取窗口并裁掉下方空白
# 用法: tools/shot.sh <输出png> <命令脚本>  命令脚本中 "#wait N" 表示等待 N 秒
set -u
OUT="$1"; CMDFILE="$2"
COLS="${COLS:-104}"; ROWS="${ROWS:-30}"
export DISPLAY=:0
TITLE="fig$RANDOM$$"

RCF=$(mktemp)
{
  echo "PS1='\[\e[0;32m\]\u@\h\[\e[0m\]:\[\e[1;34m\]\W\[\e[0m\]\$ '"
  echo "export TERM=xterm-256color"
  echo "export LANG=C.UTF-8 LC_ALL=C.UTF-8"
  echo "cd '$PWD'"
  echo "clear"
} > "$RCF"

env LANG=C.UTF-8 LC_ALL=C.UTF-8 TERM=xterm-256color xterm -geometry "${COLS}x${ROWS}+30+30" -fa "DejaVu Sans Mono" -fs 11 \
      -fd "Droid Sans Fallback" -bg "#fefefe" -fg "#111111" -title "$TITLE" \
      -xrm "XTerm*allowSendEvents: true" -xrm "XTerm*scrollBar:false" -sl 400 \
      -e bash --rcfile "$RCF" -i >/dev/null 2>&1 &
XWT=$!
sleep 2.5

WID=$(xwininfo -root -tree | grep "\"$TITLE\"" | awk '{print $1}' | head -1)
[ -z "$WID" ] && { echo "窗口未找到"; kill $XWT; exit 1; }
sleep 1.5
xdotool key --window "$WID" ctrl+u 2>/dev/null
sleep 0.8
xdotool key --window "$WID" ctrl+u 2>/dev/null
sleep 0.4

exec 3< "$CMDFILE"
while IFS= read -r line <&3; do
    line="${line%$'\r'}"
    [ -z "$line" ] && continue
    case "$line" in
        "#wait "*) sleep "${line#* }" ;;
        *) xdotool type --window "$WID" --delay 30 -- "$line" 2>/dev/null
           sleep 0.25
           xdotool key --window "$WID" Return 2>/dev/null
           sleep 0.55 ;;
    esac
done
exec 3<&-

sleep 0.9
import -window "$WID" "$OUT" 2>/dev/null
W=$(identify -format "%w" "$OUT"); TH=$(identify -format "%@" "$OUT" | sed 's/.*x\([0-9]*\)+.*/\1/')
H=$(( TH + 30 )); [ "$H" -gt 980 ] && H=980
convert "$OUT" -crop "${W}x${H}+0+0" +repage "$OUT"
kill $XWT 2>/dev/null; rm -f "$RCF"
echo "saved $OUT $(identify -format '%wx%h' "$OUT")"
