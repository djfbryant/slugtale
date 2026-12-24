#!/usr/bin/env python3
"""Just enough of org.kde.StatusNotifierWatcher to test the tray icon on a private bus.

Prints one line per registration. Never run it on a real desktop's bus.
"""
from gi.repository import Gio, GLib

XML = """<node><interface name='org.kde.StatusNotifierWatcher'>
<method name='RegisterStatusNotifierItem'><arg type='s' direction='in'/></method>
</interface></node>"""


def on_call(_bus, sender, _path, _iface, _method, args, invocation):
    print(f"watcher: registered {args[0]} from {sender}", flush=True)
    invocation.return_value(None)


bus = Gio.bus_get_sync(Gio.BusType.SESSION)
bus.register_object("/StatusNotifierWatcher", Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], on_call)
Gio.bus_own_name_on_connection(bus, "org.kde.StatusNotifierWatcher", Gio.BusNameOwnerFlags.NONE,
                               lambda *_: print("watcher: ready", flush=True), None)
GLib.MainLoop().run()
