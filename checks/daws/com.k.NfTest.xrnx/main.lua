-- Runs by itself when Renoise opens: finds K_Noisefinder, loads it, turns the four parameters outside the window, plays, saves and opens the song again.
local OUT = (os.getenv("NF_OUT") or ".") .. "/"
local function log(...) local t = {} for i = 1, select("#", ...) do t[i] = tostring(select(i, ...)) end local f = io.open(OUT .. "renoise.txt", "a") f:write(table.concat(t, " ") .. "\n") f:close() end
local function wait(s) local e = os.clock() + s local t = os.time() + s while os.time() < t do coroutine.yield() end end
local function props() return renoise.song().instruments[1].plugin_properties end
local function par(n) for _, p in ipairs(props().plugin_device.parameters) do if p.name == n then return p end end end
local function show(w) local t = {} for _, n in ipairs { "Sound", "Sound type", "Surprise", "About" } do local p = par(n) t[#t + 1] = p and p.value_string:gsub("%s+$", "") or "none" end log(w, "|", table.concat(t, " | ")) return t end
local bad = 0 local function want(w, ok, x) log(ok and "RENOISE ok   " or "RENOISE WRONG", w, x or "") if not ok then bad = bad + 1 end end
local function to(n, k, most) local p = par(n) p.value = p.value_min + (p.value_max - p.value_min) * k / most end
local function main()
  wait(8) local path
  for try = 1, 60 do for _, i in ipairs(props().available_plugin_infos) do if (i.name or i.path):lower():find("noisefinder") then path = i.path log("found", i.name, i.path) if i.path:find(os.getenv("NF_KIND") or "VST3") then break end end end if path then break end wait(2) end
  want("in the plugin list", path ~= nil) if not path then for _, i in ipairs(props().available_plugin_infos) do log("  there is", i.path) end return end
  want("loads", props():load_plugin(path) and props().plugin_loaded) wait(8)
  log("parameters", #props().plugin_device.parameters) local a = show("opened") want("opens with a sound by itself", a[1]:find("As loaded") ~= nil) want("whole instructions", a[4]:find("play notes") ~= nil, a[4])
  props().plugin_device.external_editor_visible = true wait(4) log("WINDOW") wait(8)
  to("Sound", 6, 36) wait(6) want("Sound 6", show("sound")[1]:find("Crow") ~= nil) to("Sound type", 2, 18) wait(8) want("third type", show("type")[2] == "Snare")
  to("Surprise", 2, 3) wait(12) want("Mega surprise comes back to Ready", show("mega")[3] == "Ready")
  local s = renoise.song() s.transport.bpm = 120 local l = s.patterns[1].tracks[1].lines for k = 0, 3 do local c = l[1 + k * 8].note_columns[1] c.note_string = "C-4" c.instrument_value = 0 end
  if os.getenv("NF_QUIET") then log("not played: this computer has no sound card") else s.transport:start(renoise.Transport.PLAYMODE_RESTART_PATTERN) wait(4) log("PLAYING") wait(8) s.transport:stop() end
  local v = {} for i, p in ipairs(props().plugin_device.parameters) do if i <= 60 and p.name ~= "Sound" then v[i] = p.value end end
  local ok = renoise.app():save_song_as(OUT .. "nf.xrns") log("saved", ok) if ok ~= false then renoise.app():load_song(OUT .. "nf.xrns") wait(10) local n = 0 for i, p in ipairs(props().plugin_device.parameters) do if v[i] and math.abs(p.value - v[i]) > 1e-3 then n = n + 1 log("  other", p.name, v[i], p.value) end end
    local z = show("reopened") want("song opened again", n == 0 and z[1]:find("Crow") ~= nil and z[2] == "Snare", n) end
  props().plugin_device.external_editor_visible = true wait(5) log("REOPENED") wait(6)
end
local co = coroutine.create(main) local over = false
local function tick() if over then return end local ok, e = coroutine.resume(co) if not ok then log("SCRIPT FAULT", e) bad = bad + 1 end if coroutine.status(co) == "dead" then over = true log("RENOISE END, wrong:", bad) end end
renoise.tool():add_timer(tick, 300) log("tool runs, Renoise", renoise.RENOISE_VERSION, "API", renoise.API_VERSION)
