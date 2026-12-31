-- the drum pads' names on REAPER's piano roll: does it read them again when another kit is chosen?   NF_OUT = folder for the log
local r, OUT = reaper, os.getenv("NF_OUT") local LOG = io.open(OUT .. "/log.txt", "w")
local function log(...) local t = {} for i, x in ipairs { ... } do t[i] = tostring(x) end LOG:write(table.concat(t, " "), "\n") LOG:flush() end
local function wait(s) local t = r.time_precise() + s while r.time_precise() < t do coroutine.yield() end end
local tr, fx
local function names() local t = {} for k = 35, 52 do t[#t + 1] = tostring(r.GetTrackMIDINoteNameEx(0, tr, k, 0) or "-") end return table.concat(t, ", ") end
local function kind(k) for i = 0, r.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = r.TrackFX_GetParamName(tr, fx, i, "") if n == "Sound type" then r.TrackFX_SetParamNormalized(tr, fx, i, k / 20) return end end end
local function after(what, times) local was = 0 for _, s in ipairs(times) do wait(s - was) was = s log(what, s .. " s:", names()) end end
local function pic(n) os.execute('import -window root "' .. OUT .. '/' .. n .. '.png"') end
local function main()
  r.InsertTrackAtIndex(0, false) tr = r.GetTrack(0, 0) fx = r.TrackFX_AddByName(tr, "VST3i: K_Noisefinder", false, -1) log("opened", fx) wait(12)
  kind(11) after("crash cymbals", { 12 })
  local item = r.CreateNewMIDIItemInProj(tr, 0, 4, false) local t = r.GetActiveTake(item) for i, k in ipairs { 36, 41, 47, 51 } do r.MIDI_InsertNote(t, false, false, i * 480, i * 480 + 240, 0, k, 100, true) end
  r.SetMediaItemSelected(item, true) r.Main_OnCommand(40153, 0) wait(2) local ed = r.MIDIEditor_GetActive() if ed then r.MIDIEditor_OnCommand(ed, 40454) end wait(1) pic("1 crash cymbals")
  local function often(n) for i = 1, n do wait(1) if ed then r.MIDIEditor_OnCommand(ed, 40139 - (i % 2)) end names() end end      -- the piano roll is drawn again and again
  kind(19) wait(12) log("kicks, not asked before:", names()) often(20) log("kicks, asked 20 times:", names()) pic("2 kicks")
  r.TrackFX_Show(tr, fx, 3) wait(3) log("window opened:", names()) r.TrackFX_Show(tr, fx, 2) wait(2)
  r.TrackFX_SetEnabled(tr, fx, false) wait(1) r.TrackFX_SetEnabled(tr, fx, true) wait(1) log("off and on:", names())
  r.CSurf_OnPlay() wait(3) r.CSurf_OnStop() wait(1) log("played:", names())
  r.SetTrackMIDINoteNameEx(0, tr, 100, 0, "x") wait(1) log("a name of the track's own:", names())
  r.TrackFX_SetOffline(tr, fx, true) wait(1) r.TrackFX_SetOffline(tr, fx, false) wait(6) log("offline and back:", names()) kind(2) after("bass", { 12 })
  kind(20) after("snares", { 12 }) if ed then r.MIDIEditor_OnCommand(ed, 2) end
  r.Main_SaveProjectEx(0, OUT .. "/s.rpp", 0) r.Main_openProject("noprompt:" .. OUT .. "/s.rpp") tr = r.GetTrack(0, 0) after("snares, song opened again", { 1, 8 })
  r.SetMediaItemSelected(r.GetTrackMediaItem(tr, 0), true) r.Main_OnCommand(40153, 0) wait(2) pic("3 snares opened again")
end
local co = coroutine.create(main)
local function loop() local ok, e = coroutine.resume(co) if not ok then log("SCRIPT FAULT", e) end
  if coroutine.status(co) == "dead" then log("END") io.open(OUT .. "/end.txt", "w"):close() r.Main_SaveProjectEx(0, OUT .. "/last.rpp", 0) r.Main_OnCommand(40004, 0) return end r.defer(loop) end
loop()
