#!/bin/bash
for i in $(seq 200); do [ -f "$NF_OUT/ready.txt" ] && break; sleep 1
  # REAPER's first questions: search the usual plugin folders, yes; choose a sound card, no
  [ $((i % 5)) = 4 ] && osascript -e 'tell application "System Events" to tell process "REAPER"
    set o to ""
    repeat with w in windows
      set o to o & name of w & "; "
      if exists button "No" of w and name of w does not contain "canning" then
        if name of w contains "ortable" then
          click button "Yes" of w
        else
          click button "No" of w
        end if
        return "answered " & name of w
      end if
    end repeat
    return o
  end tell' 2>&1 | sort -u
  [ $i = 25 ] && screencapture -x "$NF_OUT/screen 0 waiting.png"; done
[ -f "$NF_OUT/ready.txt" ] || { screencapture -x "$NF_OUT/screen 1 stuck.png"; sample REAPER 2 2>/dev/null | sed -n "20,110p" | sed -E "s|^[ +!:]*||" | cut -c1-140; touch "$NF_OUT/end.txt"; exit 0; }
sleep 9; screencapture -x "$NF_OUT/screen 1 open.png"
osascript -e 'tell application "System Events" to tell process "REAPER" to click button "Still Evaluating" of (first window whose name starts with "About")' 2>&1; sleep 1      # the trial's own reminder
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
