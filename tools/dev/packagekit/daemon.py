"""appstore-arch.py and appstore-aur.py start this: PackageKit's face for pictures and clicks: 195 updates, an operation that runs for four seconds. Nothing real behind it.
With $PACFAKE the made-up system of tools/dev/aur/fakepacman.py changes instead of the list in $PKFAKE/installed."""
import asyncio, os, pathlib, subprocess
from dbus_next.aio import MessageBus
from dbus_next.service import ServiceInterface, method, signal, dbus_property
from dbus_next.constants import BusType, PropertyAccess
from dbus_next import Variant
D=pathlib.Path(os.environ['PKFAKE'])
UP=[('linux','7.3.11.arch1-2','core'),('kwin','6.8.4-3','extra'),('mesa','1:26.3.3-1','extra'),('qt6-base','6.12.1-2','extra')]+[(f'lib{i}','2-1','extra') for i in range(191)]
class T(ServiceInterface):
    def __init__(s): super().__init__('org.freedesktop.PackageKit.Transaction'); s.p=101
    @method()
    def SetHints(s,h:'as'): pass
    @method()
    def GetUpdates(s,f:'t'): asyncio.ensure_future(s.up())
    async def up(s):
        await asyncio.sleep(.6)
        c=pathlib.Path('/var/cache/PackageKit/alpm'); c.mkdir(parents=True,exist_ok=True); (c/'extra.db.timestamp').write_text('x')
        if not (D/'done').exists():
            for n,v,r in UP: s.Package(5,f'{n};{v};x86_64;{r}','')
        s.Finished(1,1)
    @method()
    def UpdatePackages(s,f:'t',i:'as'): (D/'log').open('a').write(f'update {i}\n'); asyncio.ensure_future(s.go(i,True))
    @method()
    def RemovePackages(s,f:'t',i:'as',a:'b',b:'b'): (D/'log').open('a').write(f'remove {i}\n'); asyncio.ensure_future(s.go(i,False))
    @method()
    def InstallFiles(s,f:'t',i:'as'): (D/'log').open('a').write(f'files {i}\n'); asyncio.ensure_future(s.go(i,'files'))
    async def go(s,i,add):
        for p in range(0,101,5): s.p=p; s.emit_properties_changed({'Percentage':p}); await asyncio.sleep(.2 if add != 'files' else .05)
        if os.environ.get('PACFAKE'):
            subprocess.run([pathlib.Path(__file__).parent.parent/'aur/fakepacman.py','--files' if add=='files' else '--repo' if add else '--drop',*i],check=True)
            if add is True: (D/'done').touch()
            return s.Finished(1,1)
        n=i[0].split(';')[0]; f=D/'installed'; l=[x for x in f.read_text().split('\n') if x and x.split()[0]!=n]
        f.write_text('\n'.join(l+([n+' 9-1'] if add else []))+'\n'); (D/'done').touch(); s.Finished(1,1)
    @method()
    def Cancel(s): s.ErrorCode(17,'cancelled'); s.Finished(3,1)
    @signal()
    def Package(s,a,b,c)->'uss': return [a,b,c]
    @signal()
    def ErrorCode(s,a,b)->'us': return [a,b]
    @signal()
    def Finished(s,a,b)->'uu': return [a,b]
    @dbus_property(access=PropertyAccess.READ)
    def Percentage(s)->'u': return s.p
class P(ServiceInterface):
    def __init__(s,b): super().__init__('org.freedesktop.PackageKit'); s.b=b; s.n=0
    @method()
    def CreateTransaction(s)->'o': s.n+=1; p=f'/t{s.n}'; s.b.export(p,T()); return p
async def main():
    b=await MessageBus(bus_address=os.environ['DBUS_SYSTEM_BUS_ADDRESS']).connect(); b.export('/org/freedesktop/PackageKit',P(b)); await b.request_name('org.freedesktop.PackageKit'); await asyncio.get_event_loop().create_future()
asyncio.run(main())
