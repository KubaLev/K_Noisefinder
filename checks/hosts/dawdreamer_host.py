# in DawDreamer, a program that plays plugins from Python: parameters, notes, a saved state into another one.   python3 dawdreamer_host.py <plugin>
import os,sys,time,tempfile,numpy as np, dawdreamer as D
bad=[]; F=os.path.join(tempfile.mkdtemp(),"dd.state")
def want(w,ok,x=""): print("ok   " if ok else "WRONG",w,x); ok or bad.append(w)
P=os.path.expanduser(sys.argv[1] if len(sys.argv)>1 else "~/.vst3/K_Noisefinder.vst3")
e=D.RenderEngine(48000,512); s=e.make_plugin_processor("nf",P); L=s.get_parameters_description(); n={d["name"]:d["index"] for d in L}
want("parameters seen",all(k in n for k in("Sound","Sound type","Surprise","About")),len(L)); e.load_graph([(s,[])])
def go(sec):
    a=time.time()
    while time.time()-a<sec: e.render(.05); time.sleep(.02)
go(6); print(s.get_parameter_text(n["Sound"]))
s.add_midi_note(60,100,.2,1); s.add_midi_note(67,100,1.2,.5); e.render(2.5); x=e.get_audio(); want("plays",.003<abs(x).max()<1.5,"%.3f"%abs(x).max())
s.save_state(F); 
s2=e.make_plugin_processor("b",P); s2.load_state(F); s2.add_midi_note(60,100,.2,1); s2.add_midi_note(67,100,1.2,.5); e.load_graph([(s2,[])]); e.render(2.5); y=e.get_audio(); want("state into another one",abs(y).max()>.003,"%.3f"%abs(y).max())
print("DAWDREAMER:",bad or "all right"); sys.exit(bool(bad))
