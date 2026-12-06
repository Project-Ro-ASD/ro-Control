import os
from pathlib import Path

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib


DBusGMainLoop(set_as_default=True)
name = dbus.service.BusName('org.freedesktop.login1', dbus.SessionBus())
session_path = '/org/freedesktop/login1/session/fixture'


class Manager(dbus.service.Object):
    @dbus.service.method('org.freedesktop.login1.Manager', in_signature='u', out_signature='o')
    def GetSessionByPID(self, pid):
        assert pid > 0
        return session_path


class Session(dbus.service.Object):
    @dbus.service.method('org.freedesktop.login1.Session', in_signature='ssu')
    def SetBrightness(self, subsystem, device, level):
        assert subsystem == 'backlight' and device == 'test-panel'
        assert 0 < level <= 120
        root = Path(os.environ['RO_CONTROL_BACKLIGHT_ROOT'])
        (root / device / 'brightness').write_text(str(level))


manager = Manager(name, '/org/freedesktop/login1')
session = Session(name, session_path)
print('ready', flush=True)
GLib.MainLoop().run()
