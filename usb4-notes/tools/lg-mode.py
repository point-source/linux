"""Temporarily change refresh on an already scanning LG in the test layout."""
from gi.repository import Gio,GLib
import sys
a='org.gnome.Mutter.DisplayConfig'
proxy=Gio.DBusProxy.new_for_bus_sync(Gio.BusType.SESSION,0,None,a,'/org/gnome/Mutter/DisplayConfig',a,None)
def get():
    serial,monitors,layout,props=proxy.GetCurrentState()
    current={}
    options={}
    for spec,modes,detail in monitors:
        port=spec[0]
        for mode,w,h,hz,_,scales,flags in modes:
            if flags.get('is-current'):
                current[port]=mode
            if port=='HDMI-1' and (w,h)==(5120,2160) and 1.25 in scales:
                options[mode]=hz
    print('current',current,'LG options',options,flush=True)
    return serial,current,options,layout,props

def change(hz):
    serial,current,options,layout,props=get()
    if hz is None:
        return
    if hz not in (30,50,72) or props.get('layout-mode')!=1 or len(layout)!=2 or current.get('HDMI-1') not in options:
        raise SystemExit('unexpected layout')
    if abs(options[current['HDMI-1']]-hz)<0.1:
        return
    modes=[k for k,v in options.items() if abs(v-hz)<.1]
    if len(modes)!=1:
        raise SystemExit('no unique matching mode')
    target=[]
    for x,y,scale,t,primary,specs,_ in layout:
        if len(specs)!=1 or t!=0:
            raise SystemExit('unexpected layout')
        port=specs[0][0]
        if (x,y,scale,primary)!={'HDMI-1':(1512,0,1.25,False),'eDP-1':(0,0,2.,True)}[port]:
            raise SystemExit('unexpected monitor geometry')
        mode=modes[0] if port=='HDMI-1' else current[port]
        target.append((x,y,scale,t,primary,[(port,mode,{})]))
    for method in (0,1):
        proxy.call_sync('ApplyMonitorsConfig',GLib.Variant('(uua(iiduba(ssa{sv}))a{sv})',
            (serial,method,target,{})),0,6000,None)
        print('verified' if not method else 'temporary change applied',modes[0],flush=True)
if __name__=='__main__':
    change(int(sys.argv[1]) if len(sys.argv)==2 else None)
