#!/bin/bash
# a person's way: click the big box, type the file's name, press Enter
for i in $(seq 60); do [ -f "$NF_OUT/ready.txt" ] && break; sleep 1
  [ $((i % 5)) = 4 ] && for q in "Portable [Ii]nstallation:Return" "^REAPER$:Tab Return"; do W=$(xdotool search --name "${q%%:*}" | tail -1); [ -n "$W" ] && { xdotool windowactivate --sync "$W"; xdotool key ${q##*:}; echo "answered $q"; }; done; done
[ -f "$NF_OUT/ready.txt" ] || { import -window root "$NF_OUT/screen 1 stuck.png"; touch "$NF_OUT/end.txt"; exit 0; }
import -window root "$NF_OUT/screen 1 open.png"
W=$(xdotool search --name "K_Noisefinder" | tail -1); echo "window $W"; xdotool getwindowgeometry "$W"
eval "$(xdotool getwindowgeometry --shell "$W")"; xdotool mousemove $((X + 626 * WIDTH / 960)) $((Y + HEIGHT - 622 * WIDTH / 960)) click 1; sleep 4
import -window root "$NF_OUT/screen 2 file box.png"
for t in 1 2 3 4; do xdotool mousemove $((X + 486 * WIDTH / 960)) $((Y + HEIGHT - 152 * WIDTH / 960)) click 1; sleep 1; xdotool key ctrl+a; sleep .3; xdotool type --delay 60 "$NF_PARTS/s3.wav"; sleep 1; import -window root "$NF_OUT/screen 3 after.png"
  xdotool key Return; sleep 2; xdotool key Return; sleep 14; [ -f "$NF_OUT/loaded.txt" ] && break; done
for i in $(seq 245); do [ -f "$NF_OUT/loaded.txt" ] && break; sleep 1; done
import -window root "$NF_OUT/screen 4 loaded.png"
