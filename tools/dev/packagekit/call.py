"""call.py <what> [args]: one PackageKit transaction, everything it says printed"""
import asyncio, sys, os
from dbus_next.aio import MessageBus
from dbus_next import BusType, Message
N='org.freedesktop.PackageKit'; T=N+'.Transaction'
async def run(b, member, sig, body, hints=('interactive=true','background=false')):
    r=await b.call(Message(destination=N,path='/org/freedesktop/PackageKit',interface=N,member='CreateTransaction'))
    path=r.body[0]; done=asyncio.get_event_loop().create_future()
    def on(m):
        if m.path==path and m.interface==T and m.member in('Package','Packages','ErrorCode','Finished','RequireRestart','Details'):
            print('  ',m.member,m.body,flush=True)
            if m.member=='Finished' and not done.done(): done.set_result(m.body)
    b.add_message_handler(on)
    await b.call(Message(destination='org.freedesktop.DBus',path='/org/freedesktop/DBus',interface='org.freedesktop.DBus',member='AddMatch',signature='s',body=[f"type='signal',path='{path}'"]))
    await b.call(Message(destination=N,path=path,interface=T,member='SetHints',signature='as',body=[list(hints)]))
    r=await b.call(Message(destination=N,path=path,interface=T,member=member,signature=sig,body=body))
    print(member,body,'->',r.message_type.name,r.body)
    if r.message_type.name!='ERROR':
        try: await asyncio.wait_for(done,60)
        except asyncio.TimeoutError: print('   TIMEOUT')
    b.remove_message_handler(on)
async def main():
    b=await MessageBus(bus_type=BusType.SYSTEM).connect(); a=sys.argv[1:]
    f=1<<1
    c={'updates':('GetUpdates','t',[0]),'refresh':('RefreshCache','b',[True]),'update':('UpdatePackages','tas',[f,a[1:]]),'sim-update':('UpdatePackages','tas',[f|1<<2,a[1:]]),
       'install':('InstallPackages','tas',[f,a[1:]]),'sim-install':('InstallPackages','tas',[f|1<<2,a[1:]]),'remove':('RemovePackages','tasbb',[f,a[1:],False,True]),'sim-remove':('RemovePackages','tasbb',[f|1<<2,a[1:],False,True]),'resolve':('Resolve','tas',[0,a[1:]])}[a[0]]
    await run(b,*c)
asyncio.run(main())
