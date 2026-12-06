import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

DBusGMainLoop(set_as_default=True)
name = dbus.service.BusName('org.freedesktop.UPower.PowerProfiles', dbus.SessionBus())
properties = 'org.freedesktop.DBus.Properties'

class PowerProfiles(dbus.service.Object):
    active = 'balanced'

    @dbus.service.method(properties, in_signature='s', out_signature='a{sv}')
    def GetAll(self, interface):
        assert interface == 'org.freedesktop.UPower.PowerProfiles'
        return {'ActiveProfile': self.active,
                'Profiles': dbus.Array([{'Profile': 'balanced'},
                                        {'Profile': 'power-saver'}], signature='a{sv}')}

    @dbus.service.method(properties, in_signature='ssv')
    def Set(self, interface, key, value):
        assert interface == 'org.freedesktop.UPower.PowerProfiles'
        assert key == 'ActiveProfile' and value == 'power-saver'
        self.active = str(value)

provider = PowerProfiles(name, '/org/freedesktop/UPower/PowerProfiles')
print('ready', flush=True)
GLib.MainLoop().run()
