"""Stand-in for polkitd: writes every question down; answers POLKIT_ANSWER (yes | no | cancel)."""
import asyncio, os, sys
from dbus_next.aio import MessageBus
from dbus_next.service import ServiceInterface, method, dbus_property, signal
from dbus_next.constants import PropertyAccess
class A(ServiceInterface):
    def __init__(s): super().__init__('org.freedesktop.PolicyKit1.Authority')
    @method()
    def CheckAuthorization(s, subject: '(sa{sv})', action: 's', details: 'a{ss}', flags: 'u', cancel: 's') -> '(bba{ss})':
        a = open(os.environ['POLKIT_ANSWER_FILE']).read().strip()
        print('ASK', action, 'interactive' if flags & 1 else 'quiet', a, flush=True)
        return [a == 'yes', False, {'polkit.dismissed': 'true'} if a == 'cancel' else {}]
    @method()
    def CancelCheckAuthorization(s, i: 's'): pass
    @method()
    def EnumerateActions(s, l: 's') -> 'a(ssssssuuua{ss})': return []
    @signal()
    def Changed(s): pass
    @dbus_property(access=PropertyAccess.READ)
    def BackendName(s) -> 's': return 'mock'
    @dbus_property(access=PropertyAccess.READ)
    def BackendVersion(s) -> 's': return '1'
    @dbus_property(access=PropertyAccess.READ)
    def BackendFeatures(s) -> 'u': return 1
async def main():
    from dbus_next.constants import BusType
    b = await MessageBus(bus_type=BusType.SYSTEM).connect()
    b.export('/org/freedesktop/PolicyKit1/Authority', A())
    await b.request_name('org.freedesktop.PolicyKit1'); print('ready', flush=True)
    await asyncio.get_event_loop().create_future()
asyncio.run(main())
