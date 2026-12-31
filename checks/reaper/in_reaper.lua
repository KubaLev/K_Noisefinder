-- K_Noisefinder in real REAPER, run by GitHub's machines (never on anybody's own): opens the installed VST3, waits for a person's way of loading a sound
-- (window_* does the clicking), plays, saves the song, opens it again, renders. Folders come from NF_OUT and NF_PARTS.
local r = reaper
local OUT, PARTS = os.getenv("NF_OUT"), os.getenv("NF_PARTS")
local LOG = io.open(OUT .. "/log.txt", "w")
local function log(...) local t = {} for i, x in ipairs { ... } do t[i] = tostring(x) end LOG:write(table.concat(t, " "), "\n") LOG:flush() end
local function rd(p) local f = io.open(p, "rb") if not f then return end local d = f:read("a") f:close() return d end
local function wr(p, d) local f = io.open(p, "wb") f:write(d) f:close() end
local B = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
local E, D = {}, {} for i = 1, 64 do E[i - 1] = B:sub(i, i) D[B:byte(i)] = i - 1 end
local function enc(s) local t = {} for i = 1, #s, 3 do local a, b, c = s:byte(i, i + 2) local v = a * 65536 + (b or 0) * 256 + (c or 0)
  t[#t + 1] = E[v >> 18] .. E[v >> 12 & 63] .. (b and E[v >> 6 & 63] or "=") .. (c and E[v & 63] or "=") end return table.concat(t) end
local function dec(s) s = s:gsub("[^%w+/]", "") local t = {} for i = 1, #s, 4 do local a, b, c, d = s:byte(i, i + 3) local v = (D[a] << 18) + ((D[b] or 0) << 12) + ((D[c] or 0) << 6) + (D[d] or 0)
  t[#t + 1] = string.char(v >> 16, v >> 8 & 255, v & 255):sub(1, d and 3 or c and 2 or 1) end return table.concat(t) end
local function wait(s) local t = r.time_precise() + s while r.time_precise() < t do coroutine.yield() end end
local tr, fx, item
local function length(s, at) local ns = string.unpack("<i4", s, at + 8) local n = string.unpack("<i4", s, at + 12 + ns * 12) return 16 + ns * 12 + n * 4, n end   -- our own part of a saved song
local function chunk() local ok, c = r.TrackFX_GetNamedConfigParm(tr, fx, "vst_chunk") return ok and dec(c) or "" end
local function state(s) local c = chunk() local at = c:find("1FNK", 1, true) if not at then log("NO STATE FOUND in", #c, "bytes") return false end
  local old = length(c, at) local size = string.unpack("<i4", c, 1)
  local new = c:sub(1, at - 1) .. s .. c:sub(at + old)
  new = string.pack("<i4", size + #s - old) .. new:sub(5)
  return r.TrackFX_SetNamedConfigParm(tr, fx, "vst_chunk", enc(new)) end
local function floats() if (os.getenv("NF_ADD") or ""):find("AU") == 1 then local _, c = r.GetTrackStateChunk(tr, "", false) return #c // 6 end local c = chunk() local at = c:find("1FNK", 1, true) if not at then return 0 end return select(2, length(c, at)) end
local function render(name, len)
  local function I(k, v) r.GetSetProjectInfo(0, k, v, true) end local function T(k, v) r.GetSetProjectInfo_String(0, k, v, true) end
  I("RENDER_SETTINGS", 0) I("RENDER_BOUNDSFLAG", 0) I("RENDER_STARTPOS", 0) I("RENDER_ENDPOS", len or 10) I("RENDER_SRATE", 48000) I("RENDER_CHANNELS", 2) I("RENDER_TAILFLAG", 0) I("RENDER_ADDTOPROJ", 0) I("RENDER_DITHER", 0) I("RENDER_NORMALIZE", 0)
  T("RENDER_FILE", OUT) T("RENDER_PATTERN", name) T("RENDER_FORMAT", "ZXZhdyAAAA==")
  local a = r.time_precise() r.Main_OnCommand(42230, 0) log("rendered", name, string.format("%.2f s", r.time_precise() - a))
end
local function notes(L, len) if item then r.DeleteTrackMediaItem(tr, item) end item = r.CreateNewMIDIItemInProj(tr, 0, len or 10, false) local t = r.GetActiveTake(item)
  for _, x in ipairs(L) do r.MIDI_InsertNote(t, false, false, r.MIDI_GetPPQPosFromProjTime(t, x[1]), r.MIDI_GetPPQPosFromProjTime(t, x[1] + .5), 0, x[2], 100, true) end r.MIDI_Sort(t) end
local function knob(w, v) for i = 0, r.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = r.TrackFX_GetParamName(tr, fx, i, "") if n:find(w, 1, true) then r.TrackFX_SetParamNormalized(tr, fx, i, v) return true end end log("NO KNOB", w) end
-- the four parameters outside the window, turned the way a script or an AI tool turns them, with the window closed
local function outside(ADD)
  if item then r.DeleteTrackMediaItem(tr, item) item = nil end r.TrackFX_Delete(tr, 0) wait(.2) fx = r.TrackFX_AddByName(tr, ADD, false, -1) r.TrackFX_Show(tr, fx, 2)
  local at = {} for i = 0, r.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = r.TrackFX_GetParamName(tr, fx, i, "") at[n] = at[n] or i end
  local function text(n) return select(2, r.TrackFX_GetFormattedParamValue(tr, fx, at[n], "")) end
  local function all() return text("Sound") .. " | " .. text("Sound type") .. " | " .. text("Surprise") end
  local function want(what, ok) log(ok and "OUTSIDE ok   " or "OUTSIDE WRONG", what, "|", all()) end
  local function till(f, s) local a = r.time_precise() repeat wait(.3) until f() or r.time_precise() - a > s return f() end
  local function turn(n, v, top) r.TrackFX_SetParamNormalized(tr, fx, at[n], v / top) end
  for _, n in ipairs { "Sound", "Sound type", "Surprise", "About" } do if not at[n] then log("OUTSIDE WRONG", "no parameter called", n) return end end
  log("OUTSIDE steps", select(2, r.TrackFX_GetParameterStepSizes(tr, fx, at["Sound"])), "about:", text("About"))
  want("a new one opens with a sound by itself", till(function() return text("Sound"):find("^0%. As loaded: ") end, 30))
  turn("Sound", 6, 36) want("Sound 6 is chosen", till(function() return text("Sound"):find("^6%.") end, 20)) wait(3)
  turn("Sound type", 2, 20) wait(6) want("the third sound type is chosen", math.abs(r.TrackFX_GetParamNormalized(tr, fx, at["Sound type"]) - 2 / 20) < .01)
  notes { { .5, 60 }, { 1.5, 64 }, { 2.5, 48 } } render("outside 1", 5)
  local function knobs() local t = {} for _, n in ipairs { "Real-Processed", "Length (%)", "Tone", "Tape", "Dirt (%)", "Smear", "Surprise" } do if at[n] then t[#t + 1] = n .. " " .. text(n) .. string.format(" (%.3f)", r.TrackFX_GetParamNormalized(tr, fx, at[n])) end end return table.concat(t, ", ") end
  log("OUTSIDE before Mega:", knobs()) turn("Surprise", 2, 3) wait(.1) log("OUTSIDE asked:", knobs()) wait(8) log("OUTSIDE 8 s later:", knobs())
  if text("Surprise") ~= "Ready" then turn("Volume (dB)", .75, 1) wait(1) log("OUTSIDE another knob turned:", knobs()) r.CSurf_OnPlay() wait(2) log("OUTSIDE playing:", knobs()) r.CSurf_OnStop() wait(1) r.TrackFX_Show(tr, fx, 3) wait(2) log("OUTSIDE window open:", knobs()) r.TrackFX_Show(tr, fx, 2) end
  want("Mega surprise comes back to Ready", till(function() return text("Surprise") == "Ready" end, 60)) wait(3) render("outside 2", 5)
  want("still Sound 6", text("Sound"):find("^6%."))
  -- the drum pads' names on the piano roll: does REAPER get them, and new ones when the kit changes?
  local function names() local t = {} for _, k in ipairs { 35, 36, 41, 47, 51, 52 } do t[#t + 1] = k .. "=" .. tostring(r.GetTrackMIDINoteNameEx(0, tr, k, 0)) end return table.concat(t, ", ") end
  turn("Sound type", 11, 20) wait(8) log("NAMES crash cymbals:", names())
  notes { { .5, 36 }, { 1, 41 }, { 1.5, 47 }, { 2, 51 } } r.SetMediaItemSelected(item, true) r.Main_OnCommand(40153, 0) wait(2) local ed = r.MIDIEditor_GetActive() if ed then r.MIDIEditor_OnCommand(ed, 40454) end wait(2)
  if r.GetOS():find("Linux") or r.GetOS():find("Other") then os.execute('import -window root "' .. OUT .. '/screen 7 names.png"') elseif r.GetOS():find("mac") or r.GetOS():find("OSX") then os.execute('screencapture -x "' .. OUT .. '/screen 7 names.png"') end
  turn("Sound type", 19, 20) wait(8) log("NAMES kicks:", names()) if ed then if r.GetOS():find("Linux") or r.GetOS():find("Other") then os.execute('import -window root "' .. OUT .. '/screen 8 names.png"') end r.MIDIEditor_OnCommand(ed, 2) end
  turn("Sound type", 2, 20) wait(5) log("NAMES snare:", names())
end
local function main()
  log("REAPER", r.GetAppVersion()) r.GetSetProjectInfo(0, "PROJECT_SRATE", 48000, true) r.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true)
  r.InsertTrackAtIndex(0, false) tr = r.GetTrack(0, 0)
  local ADD = os.getenv("NF_ADD") or "VST3i: K_Noisefinder" local AU = ADD:find("AU") == 1
  local a = r.time_precise() fx = r.TrackFX_AddByName(tr, ADD, false, -1)
  if fx < 0 then log("NOT FOUND by REAPER") return end
  local _, nm = r.TrackFX_GetFXName(tr, fx, "") log("opened", nm, string.format("in %.2f s,", r.time_precise() - a), r.TrackFX_GetNumParams(tr, fx), "knobs, audio running:", r.Audio_IsRunning())
  r.TrackFX_Show(tr, fx, 3) wait(3) local empty, was = floats(), -1 while empty ~= was do wait(2) was = empty empty = floats() end log("saved numbers with the first sound", empty) wr(OUT .. "/ready.txt", "window open")
  a = r.time_precise() while math.abs(floats() - empty) < 1000 and r.time_precise() - a < 240 do wait(.5) if not r.TrackFX_GetFloatingWindow(tr, fx) then wait(5) r.TrackFX_Show(tr, fx, 3) log("the window was shut, opened again") wait(1) end end
  local by = math.abs(floats() - empty) >= 1000 log(by and "LOADED through the window" or "NOT LOADED through the window", string.format("after %.0f s,", r.time_precise() - a), floats(), "numbers") wait(8) wr(OUT .. "/loaded.txt", "x") wait(3)
  if by then
    notes { { .5, 60 }, { 1.5, 64 }, { 2.5, 48 }, { 3.5, 67 } } knob("Variation", 0) knob("Vibrato (", 0) knob("Quantise strength", 0) wait(2) render("user before", 6)
    local song = OUT .. "/song.rpp" r.Main_SaveProjectEx(0, song, 0) log("song saved", #(rd(song) or ""), "bytes") item = nil
    r.Main_openProject("noprompt:" .. song) wait(3) tr = r.GetTrack(0, 0) fx = 0 item = r.GetTrackMediaItem(tr, 0) log("song opened again,", floats(), "numbers") wait(4) render("user after", 6)
    r.TrackFX_CopyToTrack(tr, 0, tr, 1, false) wait(3) log("copied inside the track,", r.TrackFX_GetCount(tr), "plugins") r.TrackFX_Delete(tr, 1) wait(1)
    r.TrackFX_Show(tr, 0, 3) wait(1) r.TrackFX_Show(tr, 0, 2) wait(1) log("window opened and shut")
  end
  for k = AU and 21 or 0, 20 do local s, n = rd(PARTS .. "/k" .. k .. ".state"), {} if not s then log("no part", k) break end
    for l in io.lines(PARTS .. "/n" .. k .. ".txt") do local at, p = l:match("(%d+) (%d+)") n[#n + 1] = { at / 48000, tonumber(p) } end
    -- a new one each time: the level keeper remembers the sound before, in the REAPER version too
    r.TrackFX_Delete(tr, fx) wait(.2) fx = r.TrackFX_AddByName(tr, ADD, false, -1) wait(.2) if not state(s) then log("STATE REFUSED", k) end notes(n) wait(.3) render("type " .. k)
    local t = {} for i = 0, r.TrackFX_GetNumParams(tr, fx) - 1 do local _, nm = r.TrackFX_GetParamName(tr, fx, i, "") if not nm:find("^MIDI CC") then t[#t + 1] = nm .. "=" .. select(2, r.TrackFX_GetFormattedParamValue(tr, fx, i, "")) end end
    local _, cnt = r.MIDI_CountEvts(r.GetActiveTake(item)) for i = 0, cnt - 1 do local _, _, _, a, b, _, p, v = r.MIDI_GetNote(r.GetActiveTake(item), i) t[#t + 1] = string.format("note %d %.3f to %.3f loud %d", p, a, b, v) end
    wr(OUT .. "/knobs " .. k .. ".txt", table.concat(t, "; ") .. "\n") end
  if not AU then local song = OUT .. "/song2.rpp" r.Main_SaveProjectEx(0, song, 0) item = nil r.Main_openProject("noprompt:" .. song) wait(.5) tr = r.GetTrack(0, 0) fx = 0 render("type 20 again") log("song with sound type 20 opened again") end
  outside(ADD)
  for i = 1, 12 do r.TrackFX_Delete(tr, 0) wait(.2) r.TrackFX_AddByName(tr, ADD, false, -1) r.TrackFX_Show(tr, 0, 3) wait(.2) end log("put in and taken out 12 times")
  r.Main_OnCommand(40859, 0) wait(1)
end
local co = coroutine.create(main)
local function loop() local ok, e = coroutine.resume(co) if not ok then log("SCRIPT FAULT", e) end
  if coroutine.status(co) == "dead" then log("END") wr(OUT .. "/end.txt", "x") LOG:close() r.Main_SaveProjectEx(0, OUT .. "/last.rpp", 0) r.Main_OnCommand(40004, 0) return end r.defer(loop) end
loop()
