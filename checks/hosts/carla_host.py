# in Carla's engine, without its window
import sys,os,time; sys.path.insert(0,"/usr/share/carla"); from carla_backend import *
bad=[]
def want(w,ok,x=""): print("ok   " if ok else "WRONG",w,x); ok or bad.append(w)
h=CarlaHostDLL("/usr/lib/x86_64-linux-gnu/carla/libcarla_standalone2.so" if os.path.exists("/usr/lib/x86_64-linux-gnu/carla/libcarla_standalone2.so") else "/usr/lib/carla/libcarla_standalone2.so",True)
h.set_engine_option(ENGINE_OPTION_PATH_BINARIES,0,"/usr/lib/carla"); print([h.get_engine_driver_name(i) for i in range(h.get_engine_driver_count())])
h.set_engine_option(ENGINE_OPTION_PROCESS_MODE,ENGINE_PROCESS_MODE_CONTINUOUS_RACK,""); h.set_engine_option(ENGINE_OPTION_AUDIO_BUFFER_SIZE,512,""); h.set_engine_option(ENGINE_OPTION_AUDIO_SAMPLE_RATE,48000,"")
want("engine",h.engine_init("Dummy","t"),h.get_last_error())
P=os.path.expanduser("~/.vst3/K_Noisefinder.vst3")
def run(s):
    a=time.time(); m=0
    while time.time()-a<s: h.engine_idle(); m=max(m,h.get_output_peak_value(0,True)); time.sleep(.02)
    return m
want("opens",h.add_plugin(BINARY_NATIVE,PLUGIN_VST3,P,"","",0,None,0),h.get_last_error()); h.set_active(0,True); n=h.get_parameter_count(0); N={h.get_parameter_info(0,i)["name"]:i for i in range(n)}; print(n,h.get_plugin_info(0)["maker"])
want("the four are there",all(k in N for k in("Sound","Sound type","Surprise","About"))); run(6); T=lambda k:h.get_parameter_text(0,N[k])
print("text",T("Sound")); h.set_parameter_value(0,N["Sound"],6 if h.get_parameter_ranges(0,N["Sound"])["max"]>1 else 6/36); run(6); want("Sound 6 chosen","6." in T("Sound"),T("Sound"))
h.send_midi_note(0,0,60,100); p=run(1); h.send_midi_note(0,0,60,0); want("plays",p>.003,"%.3f"%p)
h.save_project("/tmp/c.carxp"); h.remove_plugin(0); run(.5); want("song opens again",h.load_project("/tmp/c.carxp")); run(3); h.send_midi_note(0,0,60,100); p=run(1); want("and plays",p>.003,"%.3f"%p)
h.engine_close(); print("CARLA:",bad or "all right"); sys.exit(bool(bad))
