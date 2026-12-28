#!/usr/bin/env python3
# K_Plugin words v1.00 - what the window says in the plugin where the REAPER version talks about REAPER. Changes nothing in how it sounds.
#   python3 "K_Plugin words v1.00.py" <K_NoiseFinder vX.jsfx> <new file>
import re, sys
s = open(sys.argv[1], encoding="utf-8").read()
def put(old, new, times=1):
    global s
    assert s.count(old) == times, (s.count(old), old)
    s = s.replace(old, new)
put('txtl(24, 16, 32, "K_NoiseFinder"); gfx_measurestr("K_NoiseFinder", gw_, gq_);', 'txtl(24, 16, 32, "K_Noisefinder"); gfx_measurestr("K_Noisefinder", gw_, gq_);')
s, n = re.subn(r'col\(10329509\); fnt\(12\); txtl\(gx_, 17, 32, "v[\d.]+"\); gx_ \+= 52;', 'gx_ += 6;', s); assert n == 1            # no version number in the window
put('"Use selected item", 0)', '"Open a file", 0)')
put('or select an item in REAPER and press Use selected item', 'or press Open a file')
put('(dt_ ? "I can\'t read that kind of file here." : "I can\'t read that kind of file here. Put it in REAPER, select it and press Use selected item.")', '"I can\'t read that kind of file here."')
put('(dt_ ? "Its helper isn\'t running. Reopen REAPER once." : "This button\'s helper starts with REAPER. Close and reopen REAPER once.")', '"Not ready yet. Try again in a moment."')
put('"The sound comes in as soon as REAPER\'s audio runs."', '"The sound comes in as soon as the song\'s audio runs."')
put('"Another K_NoiseFinder has the mic. Stop that one first."', '"Something else has the mic. Stop that one first."')
# the list under Find noises, without Kuba's own samples and without the trained bird listener
put(r'''mine_list(); nmine > 0 ? ( strcat(#mn, ">My samples|"); i = 0; loop(nmine, from_codes(#k1, FNM + i * 100, 96); i == nmine - 1 ? strcat(#mn, "<"); strcat(#mn, #k1); strcat(#mn, "|"); i += 1; ); ) : strcat(#mn, "#My samples: none yet|"); ''', '')
put('loop(NBIRD, bird_name(#k1, i); strcat(#mn, #k1); strcat(#mn, "|"); i += 1; ); strcat(#mn, busy ? "|<#Look for birds in a folder...||" : "|<Look for birds in a folder...||");',
    'loop(NBIRD, bird_name(#k1, i); i == NBIRD - 1 ? strcat(#mn, "<"); strcat(#mn, #k1); strcat(#mn, "|"); i += 1; ); strcat(#mn, "|");')
put('a -= 1; k = max(nmine, 1); a > 0 && a <= k ? ( nmine > 0 ? ask(13, a); a = -1; ) : a > k ? a -= k; a < 0', 'a -= 1; a < 0')
put('a == NBIRD + 1 ? ( busy ? 0 : ask(11, 0); ) : a > 0 ? ( a -= NBIRD + 1;', 'a > 0 ? ( a -= NBIRD;')
g = s[s.index("\n@gfx"):]
left = [w for w in re.findall(r'"([^"\n]*)"', g) if re.search(r"REAPER|helper|selected item|My samples|Kuba", w)]
assert not left, left
open(sys.argv[2], "w", encoding="utf-8").write(s)
