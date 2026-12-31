#!/bin/bash
for i in $(seq 500); do [ -f "$NF_OUT/ready.txt" ] && break; sleep 1
  # REAPER's first questions: search the usual plugin folders, yes; choose a sound card, no
  [ $((i % 5)) = 4 ] && osascript -e 'tell application "System Events" to tell process "REAPER"
    set o to ""
    repeat with w in windows
      try
        set n to (name of w) as text
        set o to o & n & "; "
        if n does not contain "canning" and (exists (button "No" of w)) then
          set q to n
          repeat with t in static texts of w
            set q to q & " " & ((value of t) as text)
          end repeat
          if q contains "ortable" then
            click button "Yes" of w
          else
            click button "No" of w
          end if
          return "answered: " & q
        end if
      end try
    end repeat
    return o
  end tell' 2>&1 | sort -u
  [ $i = 25 ] && screencapture -x "$NF_OUT/screen 0 waiting.png"; done
[ -f "$NF_OUT/ready.txt" ] || { screencapture -x "$NF_OUT/screen 1 stuck.png"; sample REAPER 2 2>/dev/null | sed -n "20,110p" | sed -E "s|^[ +!:]*||" | cut -c1-140; touch "$NF_OUT/end.txt"; exit 0; }
sleep 9; screencapture -x "$NF_OUT/screen 1 open.png"
command -v cliclick > /dev/null || brew install -q cliclick > /dev/null 2>&1
allow() { osascript -e 'tell application "System Events" to tell process "UserNotificationCenter" to click (first button of window 1 whose name is "Allow" or name is "OK")' 2>&1 | grep -v error; }      # macOS asks whether REAPER may use the microphone, or this folder
for i in $(seq 12); do allow      # and the trial's own reminder, which can only be closed after a few seconds
  osascript -e 'tell application "System Events" to tell process "REAPER"
    set w to first window whose name starts with "About"
    try
      click button "Still Evaluating" of w
    on error
      click button 1 of w
    end try
  end tell' > /dev/null 2>&1; sleep 1.5
  osascript -e 'tell application "System Events" to tell process "REAPER" to get name of every window' 2>/dev/null | grep -q About || break; done
P=$(osascript -e 'tell application "System Events" to tell process "REAPER" to get {position, size, name} of every window' 2>&1); echo "windows: $P"
where() { read -r X Y A B <<< "$(osascript -e 'tell application "System Events" to tell process "REAPER"
  set frontmost to true
  set w to first window whose name contains "K_Noisefinder"
  perform action "AXRaise" of w
  set {x, y} to position of w
  set {a, b} to size of w
  return (x as integer as text) & " " & (y as integer as text) & " " & (a as integer as text) & " " & (b as integer as text)
end tell' 2>&1)"; echo "the plugin window: $X $Y $A $B"; }; where
at() { local x=$((X + $1 * A / 960)) y=$((Y + B - 640 * A / 960 + $2 * A / 960)); echo "click $1 $2 = $x,$y"; cliclick "c:$x,$y"; }      # places as on the 960 x 640 front
at 735 32; sleep 2; screencapture -x "$NF_OUT/screen 2 mic menu.png"; at 765 46; sleep 3; allow; sleep 3; screencapture -x "$NF_OUT/screen 2 mic open.png"; at 735 32; sleep 2      # the microphone: Input 1, listen, stop
at 495 32; sleep 2; screencapture -x "$NF_OUT/screen 2 noises menu.png"; cliclick kp:esc; sleep 1
screencapture -x "$NF_OUT/screen 2 menu gone.png"
box() { osascript -e 'tell application "System Events" to tell process "REAPER"
  set o to ""
  repeat with w in windows
    set o to o & (name of w as text) & " / " & (subrole of w as text) & " / sheets " & (count of sheets of w) & "; "
  end repeat
  return o
end tell' 2>&1; }
echo "after Esc with a menu open: $(box)"; sleep 8; where      # REAPER shuts the window on Esc: no menu may stay behind. in_reaper.lua opens it again
for i in 1 2 3; do at 626 32; sleep 5; allow; echo "after click $i on Open a file: $(box)"; screencapture -x "$NF_OUT/screen 2 file box $i.png"; box | grep -qiE "open|choose|dialog|sheets [1-9]" && break; done
osascript -e 'tell application "System Events" to keystroke "g" using {command down, shift down}'; sleep 2
osascript -e "tell application \"System Events\" to keystroke \"$NF_PARTS/s3.wav\""; sleep 2; osascript -e 'tell application "System Events" to key code 36'; sleep 2; screencapture -x "$NF_OUT/screen 3 name.png"; osascript -e 'tell application "System Events" to key code 36'
for i in $(seq 245); do [ -f "$NF_OUT/loaded.txt" ] && break; sleep 1; done
screencapture -x "$NF_OUT/screen 4 loaded.png"
