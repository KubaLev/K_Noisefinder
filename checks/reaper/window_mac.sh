#!/bin/bash
for i in $(seq 60); do [ -f "$NF_OUT/ready.txt" ] && break; sleep 1; done
screencapture -x "$NF_OUT/screen 1 open.png"
P=$(osascript -e 'tell application "System Events" to tell process "REAPER" to get {position, size, name} of every window' 2>&1); echo "windows: $P"
XY=$(osascript -e 'tell application "System Events" to tell process "REAPER"
  set frontmost to true
  set w to first window whose name contains "K_Noisefinder"
  set {x, y} to position of w
  set {a, b} to size of w
  return ((x + a / 2) as integer as text) & "," & ((y + 160) as integer as text)
end tell' 2>&1); echo "click $XY"
command -v cliclick > /dev/null || brew install -q cliclick > /dev/null 2>&1; cliclick "c:$XY"; sleep 4; screencapture -x "$NF_OUT/screen 2 file box.png"
osascript -e 'tell application "System Events" to keystroke "g" using {command down, shift down}'; sleep 2
osascript -e "tell application \"System Events\" to keystroke \"$NF_PARTS/s3.wav\""; sleep 2; osascript -e 'tell application "System Events" to key code 36'; sleep 2; screencapture -x "$NF_OUT/screen 3 name.png"; osascript -e 'tell application "System Events" to key code 36'
for i in $(seq 100); do [ -f "$NF_OUT/loaded.txt" ] && break; sleep 1; done
screencapture -x "$NF_OUT/screen 4 loaded.png"
