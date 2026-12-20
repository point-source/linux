"""Show a brief two-state output check on the external LG only, then exit."""
import gi
gi.require_version('Gtk','4.0')
gi.require_version('Gdk','4.0')
from gi.repository import Gtk,Gdk,GLib

display=Gdk.Display.get_default()
matches=[m for m in display.get_monitors() if m.get_connector()=='HDMI-1' and
         m.get_geometry().width==4096 and m.get_geometry().height==1728]
if len(matches)!=1:
    raise SystemExit('LG display layout does not match')
monitor=matches[0]
loop=GLib.MainLoop()
w=Gtk.Window(title='DisplayPort check')
w.set_decorated(False)
w.set_focusable(False)
w.set_default_size(800,340)
w.connect('close-request',lambda *_: loop.quit())
css=Gtk.CssProvider()
css.load_from_string("""
  .check {color: white; font-size: 158px; font-weight: bold;}
  .blue {background-color: #12508c;}
  .teal {background-color: #037463;}
  .red {background-color: #a23827;}
""")
Gtk.StyleContext.add_provider_for_display(display,css,Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)
def show(second):
    line=Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL,homogeneous=True)
    items=[('1','blue'),('2','teal'),('3','red')]
    if second: items.reverse()
    for number,style in items:
        label=Gtk.Label(label=number)
        label.add_css_class('check')
        label.add_css_class(style)
        label.set_hexpand(True)
        label.set_vexpand(True)
        line.append(label)
    w.set_child(line)
    return False
show(False)
w.fullscreen_on_monitor(monitor)
w.set_visible(True)
GLib.timeout_add(4000,show,True)
GLib.timeout_add(8000,loop.quit)
loop.run()
w.destroy()
