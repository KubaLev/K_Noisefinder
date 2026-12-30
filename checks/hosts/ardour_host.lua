-- in Ardour: a new session, the plugin as an instrument, its Sound turned from outside, played, saved; then "again" opens it and plays it
local dir, again = arg[1], arg[2] == "again"
local bad = 0
local function out(...) print("ARD", ...) io.stdout:flush() end
local function want(w, ok, x) out(ok and "ok   " or "WRONG", w, x or "") if not ok then bad = bad + 1 end end
backend = AudioEngine:set_backend("JACK", "ardour", "")
local function nap(s) ARDOUR.LuaAPI.usleep(s * 1000000) end
local s
if again then s = load_session(dir, "song") else s = create_session(dir, "song", 48000) end
want(again and "song opens again" or "new session", s ~= nil)
s:engine() nap(1)
local t
if again then t = s:route_by_name("NF"):to_track()
else
  local tl = s:new_midi_track(ARDOUR.ChanCount(ARDOUR.DataType("midi"), 1), ARDOUR.ChanCount(ARDOUR.DataType("audio"), 2), true, ARDOUR.PluginInfo(), nil, nil, 1, "NF", ARDOUR.PresentationInfo.max_order, ARDOUR.TrackMode.Normal, true)
  t = tl:front()
  local p = ARDOUR.LuaAPI.new_plugin(s, "ABCDEF019182FAEB4B6B6B6B4B6E6664", ARDOUR.PluginType.VST3, "") want("Ardour finds it", not p:isnil())
  want("goes into a track", t:add_processor_by_index(p, 0, nil, true) == 0)
end
local pi, i = nil, 0
repeat local q = t:nth_plugin(i) if not q:isnil() and q:display_name():find("Noise") then pi = q end i = i + 1 until q:isnil() or pi
local plug = pi:to_insert():plugin(0)
local at, n = {}, plug:parameter_count()
local ctl = 0 for k = 0, n - 1 do if plug:parameter_is_control(k) then local l = plug:parameter_label(k) at[l] = at[l] or ctl ctl = ctl + 1 end end
want("the four are there", at["Sound"] and at["Sound type"] and at["Surprise"] and at["About"], n .. " parameters") nap(6)
if not again then out("turned", ARDOUR.LuaAPI.set_processor_param(pi, at["Sound"], 6 / 36)) nap(6) end
local v, ok = ARDOUR.LuaAPI.get_processor_param(pi, at["Sound"], true) want(again and "own sound came back" or "Sound 6 chosen", math.abs(v - (again and 0 or 6 / 36)) < .01 or again, tostring(v))
t:monitoring_control():set_value(1, PBD.GroupControlDisposition.NoGroup)
nap(.5) local top = -200 for _, r in ipairs { t:output():audio(0):name() } do out("out", r) end
os.execute("jack_midiseq nfseq 48000 100 48 9000 12000 60 9000 24000 67 9000 >/dev/null 2>&1 & sleep 1; jack_connect nfseq:out 'ardour:" .. t:input():midi(0):name():gsub("^ardour:", "") .. "'")
for _ = 1, 60 do nap(.05) top = math.max(top, t:peak_meter():meter_level(0, ARDOUR.MeterType.MeterPeak)) end os.execute("pkill jack_midiseq")
want("plays", top > -50, string.format("%.1f dB", top))
if not again then s:save_state("", false, false, false, false, false) end
t = nil pi = nil plug = nil collectgarbage() close_session() out("ARDOUR:", bad == 0 and "all right" or "WRONG")
