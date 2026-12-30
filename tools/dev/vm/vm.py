#!/usr/bin/env python3
"""vm.py: throwaway virtual machines to try Shelf on a fresh Arch, without root on this computer (docs/vm-tests.md).

  vm.py image                         download Arch's cloud image, check its checksum and signature
  vm.py base                          boot it once, make the account tester/tester, update it -> image "arch"
  vm.py new NAME [IMAGE] [--empty]    a fresh machine on top of an image (default arch), or with an empty disk; takes a moment
  vm.py start NAME [options]          boot it and wait until it answers
        --card virtio|qxl|std|vmware|none   --heads N   --res WxH   --mem MB   --cpus N   --bios   --share DIR   --second
        --card2 virtio|qxl|std        a second graphics card with a screen of its own (its picture: shot NAME OUT 0 --card2)
        --windows-clock               the clock runs in local time, as Windows leaves it
                                      --second: with an empty second disk, to install another system on
        --usb FILE                    boot this image from a USB stick (read-only)
  vm.py run NAME [--user] CMD...      run a command inside, as root or in tester's session; exits with its code
  vm.py put NAME FILE... DEST         copy files in (DEST a folder, or a file name for one file)
  vm.py get NAME FILE DEST            copy a file out
  vm.py shot NAME OUT.png [HEAD] [--card2]   picture of the screen, as the graphics card shows it
  vm.py key NAME meta_l-spc ret ...   press keys (QEMU's key names, joined by -)
  vm.py type NAME TEXT                type text (US layout)
  vm.py click NAME X Y [right|double] move there and click; "move" only moves. Pixels of the last picture
  vm.py shelf NAME [PKGDIR]           install Shelf's packages from a folder, as install-shelf.sh does
  vm.py freeze NAME IMAGE [--second]  switch the machine off and keep its disk (or the second one) as an image for "new"
  vm.py stop NAME | rm NAME | list

Machines live in ~/.cache/shelf-dev/vm (SHELF_VM_DIR), QEMU in its folder root/. One runs at a time, as the user unit
shelf-vm-NAME with idle priority, at most 4 processors and 6 GB. There is no window, no host graphics card and no
host folder but the one given with --share, which is read-only. Commands go in through QEMU's guest agent.
SHELF_VM_USER: the account behind "run --user", if it isn't tester.
"""
import argparse, base64, hashlib, json, os, shlex, shutil, socket, struct, subprocess, sys, time, urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'vm'))
from qmp import QMP, char_keys  # noqa: E402  (tools/vm/qmp.py)

DIR = Path(os.environ.get('SHELF_VM_DIR', Path.home() / '.cache/shelf-dev/vm'))
ROOT = DIR / 'root/usr'
IMAGES = DIR / 'images'
MACHINES = DIR / 'machines'
PKGS = Path.home() / '.cache/shelf-dev/pkgs'
CLOUD = 'Arch-Linux-x86_64-cloudimg.qcow2'
URL = 'https://geo.mirror.pkgbuild.com/images/latest/' + CLOUD
KEY_URL = 'https://gitlab.archlinux.org/archlinux/arch-boxes/-/raw/master/README.md'   # signed by this project's key
KEY_FPR = '1B9A16984A4E8CB448712D2AE0B78BF4326C6F8F'   # arch-boxes <arch-boxes@archlinux.org>
MAX_CPUS, MAX_MEM = 4, 6144
ENV = {**os.environ, 'LD_LIBRARY_PATH': str(ROOT / 'lib')}

USER_DATA = """#cloud-config
hostname: shelf-vm
locale: en_US.UTF-8
users:
  - name: tester
    gecos: Test User
    groups: [wheel]
    shell: /bin/bash
    lock_passwd: false
    sudo: ["ALL=(ALL:ALL) ALL"]
chpasswd:
  expire: false
  users:
    - {name: tester, password: tester, type: text}
package_update: true
packages: [qemu-guest-agent]
runcmd:
  - [systemctl, start, qemu-guest-agent]
"""


class Error(Exception):
    pass


def qemu_img(*args):
    subprocess.run([ROOT / 'bin/qemu-img', *map(str, args)], check=True, env=ENV, stdout=subprocess.DEVNULL)


def unit(name):
    return f'shelf-vm-{name}.service'


def running():
    out = subprocess.run(['systemctl', '--user', 'list-units', '--plain', '--no-legend', '--state=active,activating,deactivating',
                          'shelf-vm-*.service'], capture_output=True, text=True).stdout
    return [line.split()[0][len('shelf-vm-'):-len('.service')] for line in out.splitlines()]


def folder(name, must=True):
    if not name or '/' in name or name.startswith('.'):
        raise Error(f'not a name for a machine: {name!r}')
    d = MACHINES / name
    if must and not (d / 'disk.qcow2').exists():
        raise Error(f'no machine called {name}; make it with: vm.py new {name}')
    return d


# --- the guest agent: commands and files ---------------------------------------------------------------------------
class Agent:
    def __init__(self, name, timeout=20):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(timeout)
        self.s.connect(str(folder(name) / 'agent'))
        self.buf = b''
        # what an earlier, interrupted call left behind is skipped: 0xff resets the agent's parser, the id finds the answer
        ident = int(time.time() * 1000) & 0x7fffffff
        self.s.sendall(b'\xff' + json.dumps({'execute': 'guest-sync', 'arguments': {'id': ident}}).encode() + b'\n')
        while True:
            try:
                if json.loads(self._line()).get('return') == ident:
                    break
            except ValueError:
                pass
        self.s.settimeout(120)

    def __enter__(self):   # the agent talks to one caller at a time: every use closes its connection
        return self

    def __exit__(self, *_):
        self.s.close()

    def _line(self):
        while b'\n' not in self.buf:
            d = self.s.recv(1 << 20)
            if not d:
                raise OSError('the agent went away')
            self.buf += d
        line, self.buf = self.buf.split(b'\n', 1)
        return line.replace(b'\xff', b'')

    def cmd(self, name, **args):
        self.s.sendall(json.dumps({'execute': name, 'arguments': args}).encode() + b'\n')
        r = json.loads(self._line())
        if 'error' in r:
            raise Error(f"{name}: {r['error'].get('desc')}")
        return r['return']

    def run(self, argv, timeout=3600, data=None):
        args = {'path': argv[0], 'arg': argv[1:], 'capture-output': True}
        if data is not None:
            args['input-data'] = base64.b64encode(data).decode()
        pid = self.cmd('guest-exec', **args)['pid']
        end, wait = time.time() + timeout, 0.05
        while True:
            r = self.cmd('guest-exec-status', pid=pid)
            if r['exited']:
                out = [base64.b64decode(r.get(k, '')).decode(errors='replace') for k in ('out-data', 'err-data')]
                return r.get('exitcode', 128 + r.get('signal', 0)), *out
            if time.time() > end:
                raise Error(f'still running after {timeout} s: {argv}')
            time.sleep(wait)
            wait = min(1, wait * 1.5)

    def write(self, src, dest):
        h = self.cmd('guest-file-open', path=dest, mode='w')
        with open(src, 'rb') as f:
            while chunk := f.read(2 << 20):
                self.cmd('guest-file-write', handle=h, **{'buf-b64': base64.b64encode(chunk).decode()})
        self.cmd('guest-file-close', handle=h)

    def read(self, src, dest):
        h = self.cmd('guest-file-open', path=src, mode='r')
        with open(dest, 'wb') as f:
            while True:
                r = self.cmd('guest-file-read', handle=h, count=2 << 20)
                f.write(base64.b64decode(r['buf-b64']))
                if r['eof']:
                    break
        self.cmd('guest-file-close', handle=h)


SESSION = ('export XDG_RUNTIME_DIR=/run/user/$(id -u); export DBUS_SESSION_BUS_ADDRESS=unix:path=$XDG_RUNTIME_DIR/bus; '
           'eval "$(systemctl --user show-environment 2>/dev/null | grep -E "^(WAYLAND_DISPLAY|DISPLAY|XAUTHORITY|SHELF_SESSION|'
           'XDG_CONFIG_DIRS|XDG_CURRENT_DESKTOP|QT_[A-Z_]*)=" | sed "s/^/export /")"; cd; ')


def in_guest(name, command, user=False, timeout=3600):
    """(code, stdout, stderr) of a shell command inside, as root or as tester with the session's environment"""
    argv = ['/usr/bin/runuser', '-l', os.environ.get('SHELF_VM_USER', 'tester'), '-c', SESSION + command] if user else \
           ['/usr/bin/env', 'HOME=/root', 'PATH=/usr/local/bin:/usr/bin', 'LANG=C.UTF-8', '/usr/bin/bash', '-c', command]
    with Agent(name) as a:
        return a.run(argv, timeout)


def wait_agent(name, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if name not in running():
            raise Error(f'{name} has stopped; see {folder(name)}/qemu.log and serial.log')
        try:
            with Agent(name, 3) as a:
                a.cmd('guest-ping')
            return
        except (OSError, Error):
            time.sleep(1)
    raise Error(f'{name} did not answer within {seconds} s; see {folder(name)}/serial.log and take a picture')


# --- images --------------------------------------------------------------------------------------------------------
def image():
    IMAGES.mkdir(parents=True, exist_ok=True)
    disk = IMAGES / CLOUD
    for suffix in ('', '.SHA256', '.sig'):
        if not Path(f'{disk}{suffix}').exists():
            part = Path(f'{disk}{suffix}.part')
            with urllib.request.urlopen(URL + suffix, timeout=60) as r, open(part, 'wb') as f:
                shutil.copyfileobj(r, f, 1 << 20)
            part.rename(f'{disk}{suffix}')
    want = Path(f'{disk}.SHA256').read_text().split()[0]
    with open(disk, 'rb') as f:
        if hashlib.file_digest(f, 'sha256').hexdigest() != want:
            raise Error(f'{disk}: wrong checksum; delete it and the files beside it')
    key = IMAGES / 'arch-boxes.gpg'
    if not key.exists():
        text = urllib.request.urlopen(KEY_URL, timeout=60).read().decode()
        begin, end = '-----BEGIN PGP PUBLIC KEY BLOCK-----', '-----END PGP PUBLIC KEY BLOCK-----'
        subprocess.run(['gpg', '--homedir', IMAGES, '--no-options', '--dearmor', '-o', key], check=True, text=True, input=begin + text.split(begin)[1].split(end)[0] + end + '\n')
    r = subprocess.run(['gpgv', '--status-fd', '1', '--keyring', key, f'{disk}.sig', disk], capture_output=True, text=True)
    if not any(line.startswith('[GNUPG:] VALIDSIG') and line.endswith(KEY_FPR) for line in r.stdout.splitlines()):
        raise Error(f'{disk}: the signature is not by the known key\n{r.stdout}{r.stderr}')
    print(f'{disk}: checksum and signature are good')
    return disk


def new(name, source='arch', empty=False):
    d = folder(name, must=False)
    if (d / 'disk.qcow2').exists():
        raise Error(f'{name} exists already; vm.py rm {name}')
    if empty:
        d.mkdir(parents=True, exist_ok=True)
        qemu_img('create', '-f', 'qcow2', d / 'disk.qcow2', '40G')
        shutil.copy(ROOT / 'share/edk2/x64/OVMF_VARS.4m.fd', d / 'vars.fd')
        (d / 'vars.fd').chmod(0o600)
        return
    disk = IMAGES / (source if source.endswith('.qcow2') else source + '.qcow2')
    if not disk.exists():
        raise Error(f'no image {disk.name}; there are: ' + ', '.join(sorted(p.stem for p in IMAGES.glob('*.qcow2'))))
    d.mkdir(parents=True, exist_ok=True)
    qemu_img('create', '-f', 'qcow2', '-F', 'qcow2', '-b', disk, d / 'disk.qcow2', '40G')
    kept = disk.with_suffix('.vars')
    shutil.copy(kept if kept.exists() else ROOT / 'share/edk2/x64/OVMF_VARS.4m.fd', d / 'vars.fd')
    (d / 'vars.fd').chmod(0o600)


def base():
    disk = image()
    if (IMAGES / 'arch.qcow2').exists():
        raise Error('there is an image "arch" already; delete images/arch.qcow2 and what was built on it for a new one')
    name = 'make-arch'
    if (MACHINES / name).exists():
        remove(name)
    new(name, disk.name)
    seed = MACHINES / name / 'seed'
    seed.mkdir()
    (seed / 'user-data').write_text(USER_DATA)
    (seed / 'meta-data').write_text('instance-id: shelf-vm\nlocal-hostname: shelf-vm\n')
    # NoCloud reads any ISO called CIDATA; bsdtar writes one
    subprocess.run(['bsdtar', '-c', '-f', MACHINES / name / 'seed.iso', '--format=iso9660', '--options', 'volume-id=CIDATA,joliet,rockridge',
                    '-C', seed, 'user-data', 'meta-data'], check=True)
    start(name, wait=600)
    steps = ('cloud-init status --wait >/dev/null; id tester', 'pacman -Syu --noconfirm 2>&1 | tail -5; exit ${PIPESTATUS[0]}', 'touch /etc/cloud/cloud-init.disabled',
             'pacman -Scc --noconfirm >/dev/null', 'sync')
    for s in steps:
        code, out, err = in_guest(name, s)
        print(f'$ {s}\n{out}{err}', end='')
        if code:
            raise Error(f'exit code {code}')
    freeze(name, 'arch')
    print('image "arch" is ready')


def freeze(name, target, second=False):
    out = IMAGES / f'{target}.qcow2'
    if out.exists():
        raise Error(f'{out} exists already')
    d = folder(name)
    stop(name)
    (d / ('second.qcow2' if second else 'disk.qcow2')).rename(out)
    out.chmod(0o444)   # everything made from it breaks when it changes
    shutil.copy(d / 'vars.fd', out.with_suffix('.vars'))
    shutil.rmtree(d)


# --- the machine ---------------------------------------------------------------------------------------------------
CARDS = {'virtio': 'virtio-vga', 'qxl': 'qxl-vga', 'std': 'VGA', 'vmware': 'vmware-svga'}
SECOND = {'virtio': 'virtio-gpu-pci', 'qxl': 'qxl', 'std': 'secondary-vga'}


def command(d, card='virtio', heads=1, res='1440x900', mem=6144, cpus=4, bios=False, share=None, second=False, usb=None, card2=None, windows_clock=False):
    """QEMU's command line. Never anything of the host's graphics card in it, and no host folder but `share`."""
    if not 1 <= cpus <= MAX_CPUS or not 512 <= mem <= MAX_MEM:
        raise Error(f'at most {MAX_CPUS} processors and {MAX_MEM} MB: this computer is in use')
    w, h = (int(v) for v in res.split('x'))
    q = [str(ROOT / 'bin/qemu-system-x86_64'), '-L', str(ROOT / 'share/qemu'), '-name', d.name, '-nodefaults', '-no-user-config',
         '-machine', 'q35,accel=kvm', '-cpu', 'host', '-smp', str(cpus), '-m', str(mem), '-display', 'none',
         '-qmp', f'unix:{d}/qmp,server=on,wait=off', '-serial', f'file:{d}/serial.log',
         '-device', 'virtio-serial-pci', '-chardev', f'socket,id=agent,path={d}/agent,server=on,wait=off',
         '-device', 'virtserialport,chardev=agent,name=org.qemu.guest_agent.0',
         # a place in the boot order of its own: with one device more the firmware looks for the disk where it was, and tries the network for minutes
         '-drive', f'file={d}/disk.qcow2,if=none,id=disk,discard=unmap,cache=unsafe', '-device', 'virtio-blk-pci,drive=disk,bootindex=1',
         '-netdev', 'user,id=net', '-device', 'virtio-net-pci,netdev=net,mac=52:54:00:5e:1f:01,romfile=',
         '-device', 'virtio-rng-pci', '-device', 'qemu-xhci', '-device', 'usb-tablet', '-device', 'usb-kbd',
         '-audiodev', 'none,id=quiet', '-device', 'ich9-intel-hda', '-device', 'hda-duplex,audiodev=quiet']
    if not bios:
        q += ['-drive', f'if=pflash,format=raw,readonly=on,file={ROOT}/share/edk2/x64/OVMF_CODE.4m.fd',
              '-drive', f'if=pflash,format=raw,file={d}/vars.fd']
    if usb:
        q += ['-drive', f'if=none,id=stick,file={usb},format=raw,readonly=on', '-device', 'usb-storage,drive=stick,bootindex=0']
    if second:
        q += ['-drive', f'file={d}/second.qcow2,if=virtio,discard=unmap,cache=unsafe']
    if (d / 'seed.iso').exists():
        q += ['-drive', f'file={d}/seed.iso,if=virtio,format=raw,readonly=on']
    if card == 'none':
        q += ['-vga', 'none']
    else:
        size = f',xres={w},yres={h}'
        more = {'virtio': f',max_outputs={heads}' if heads > 1 else '', 'qxl': f',max_outputs={heads}' if heads > 1 else '',
                'std': '', 'vmware': ''}[card]
        q += ['-device', f"{CARDS[card]},id=card{'' if card == 'vmware' else size}{more}"]
    if card2:
        q += ['-device', f'{SECOND[card2]},id=card2' + ('' if card2 == 'qxl' else ',xres=1280,yres=800')]
    if windows_clock:
        q += ['-rtc', 'base=localtime']
    if share:
        q += ['-virtfs', f'local,path={share},mount_tag=share,security_model=none,readonly=on']
    return q


def start(name, wait=180, **options):
    d = folder(name)
    if busy := running():
        raise Error(f'{busy[0]} is running; one machine at a time')
    for f in ('qmp', 'agent', 'serial.log', 'qemu.log'):
        (d / f).unlink(missing_ok=True)
    if options.get('second') and not (d / 'second.qcow2').exists():
        qemu_img('create', '-f', 'qcow2', d / 'second.qcow2', '40G')
    subprocess.run(['systemctl', '--user', 'reset-failed', unit(name)], stderr=subprocess.DEVNULL)
    subprocess.run(['systemd-run', '--user', '-q', f'--unit={unit(name)}', '-p', 'CPUWeight=idle', '-p', 'Nice=19',
                    '-p', 'MemoryMax=7500M', '-p', 'MemorySwapMax=0', '-p', f'StandardOutput=append:{d}/qemu.log', '-p', f'StandardError=append:{d}/qemu.log',
                    '-p', f'UnsetEnvironment=WAYLAND_DISPLAY DISPLAY XAUTHORITY SSH_AUTH_SOCK', '-E', f"LD_LIBRARY_PATH={ENV['LD_LIBRARY_PATH']}",
                    '--', *command(d, **options)], check=True)
    if wait:
        t = time.time()
        wait_agent(name, wait)
        print(f'{name} answers after {time.time() - t:.0f} s')


def stop(name, seconds=60):
    if name in running():
        try:
            qmp(name).cmd('system_powerdown')
        except (OSError, RuntimeError):
            pass
        end = time.time() + seconds
        while name in running() and time.time() < end:
            time.sleep(0.5)
        subprocess.run(['systemctl', '--user', 'stop', unit(name)], stderr=subprocess.DEVNULL)


def remove(name):
    d = folder(name, must=False)
    subprocess.run(['systemctl', '--user', 'stop', unit(name)], stderr=subprocess.DEVNULL)
    if d.exists():
        shutil.rmtree(d)


def qmp(name):
    return QMP(str(folder(name) / 'qmp'))


def png_size(path):
    with open(path, 'rb') as f:
        return struct.unpack('>II', f.read(24)[16:24])


def shot(name, out, head=0, card2=False):
    out = Path(out).resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    more = {'device': 'card2' if card2 else 'card', 'head': head} if head or card2 else {}
    qmp(name).cmd('screendump', filename=str(out), format='png', **more)
    if not more:
        (folder(name) / 'size').write_text('%d %d' % png_size(out))
    return out


def click(name, x, y, how='left'):
    d = folder(name)
    if not (d / 'size').exists():
        shot(name, d / 'last.png')
    w, h = map(int, (d / 'size').read_text().split())
    q = qmp(name)
    q.cmd('input-send-event', events=[{'type': 'abs', 'data': {'axis': a, 'value': round(v * 32767 / (n - 1))}}
                                      for a, v, n in (('x', x, w), ('y', y, h))])
    if how == 'move':
        return
    time.sleep(0.15)
    for _ in range(2 if how == 'double' else 1):
        for down in (True, False):
            q.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': 'right' if how == 'right' else 'left', 'down': down}}])
            time.sleep(0.06)


def install(name, pkgs=PKGS):
    """The packages of a folder, with the command of install-shelf.sh; --noconfirm is the only difference."""
    files = [p for p in sorted(Path(pkgs).glob('*.pkg.tar.zst')) if '-debug-' not in p.name]
    if not files:
        raise Error(f'no packages in {pkgs}')
    with Agent(name) as a:
        a.run(['/usr/bin/rm', '-rf', '/var/tmp/shelf-pkgs'])   # another version, from an update test
        a.run(['/usr/bin/mkdir', '-p', '/var/tmp/shelf-pkgs'])
        for p in files:
            for f in (p, Path(f'{p}.sig')):
                if f.exists():
                    a.write(f, f'/var/tmp/shelf-pkgs/{f.name}')
    code, out, err = in_guest(name, 'cd /var/tmp/shelf-pkgs && pacman -U --needed --noconfirm $(ls *.pkg.tar.zst | grep -v -- -debug-) 2>&1')
    (folder(name) / 'install.log').write_text(out + err)
    print('\n'.join((out + err).splitlines()[-25:]))
    if code:
        raise Error(f'pacman: exit code {code}; all of it in {folder(name)}/install.log')


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='do', required=True, metavar='COMMAND')
    for n in ('image', 'base', 'list'):
        sub.add_parser(n)
    s = {n: sub.add_parser(n) for n in ('new', 'start', 'run', 'put', 'get', 'shot', 'key', 'type', 'click', 'shelf', 'freeze', 'stop', 'rm')}
    for q in s.values():
        q.add_argument('name')
    s['new'].add_argument('image', nargs='?', default='arch')
    s['new'].add_argument('--empty', action='store_true')
    q = s['start']
    q.add_argument('--card', choices=[*CARDS, 'none'], default='virtio')
    q.add_argument('--heads', type=int, default=1)
    q.add_argument('--res', default='1440x900')
    q.add_argument('--mem', type=int, default=6144)
    q.add_argument('--cpus', type=int, default=4)
    q.add_argument('--bios', action='store_true')
    q.add_argument('--share')
    q.add_argument('--second', action='store_true')
    q.add_argument('--usb')
    q.add_argument('--card2', choices=[*SECOND])
    q.add_argument('--windows-clock', action='store_true')
    s['run'].add_argument('command', nargs=argparse.REMAINDER)
    s['put'].add_argument('files', nargs='+')
    s['get'].add_argument('source'), s['get'].add_argument('dest')
    s['shot'].add_argument('out'), s['shot'].add_argument('head', nargs='?', type=int, default=0)
    s['shot'].add_argument('--card2', action='store_true')
    s['key'].add_argument('keys', nargs='+')
    s['type'].add_argument('text')
    s['click'].add_argument('x', type=int), s['click'].add_argument('y', type=int)
    s['click'].add_argument('how', nargs='?', choices=['left', 'right', 'double', 'move'], default='left')
    s['shelf'].add_argument('pkgs', nargs='?', default=PKGS)
    s['freeze'].add_argument('image')
    s['freeze'].add_argument('--second', action='store_true')
    a = p.parse_args()

    if a.do == 'image': image()
    elif a.do == 'base': base()
    elif a.do == 'list':
        on = running()
        print('images:  ', ' '.join(sorted(f.stem for f in IMAGES.glob('*.qcow2'))))
        print('machines:', ' '.join(d.name + (' (running)' if d.name in on else '') for d in sorted(MACHINES.glob('*'))))
    elif a.do == 'new': new(a.name, a.image, a.empty)
    elif a.do == 'start':
        start(a.name, card=a.card, heads=a.heads, res=a.res, mem=a.mem, cpus=a.cpus, bios=a.bios, share=a.share, second=a.second, usb=a.usb and str(Path(a.usb).resolve()),
              card2=a.card2, windows_clock=a.windows_clock)
    elif a.do == 'run':
        words = a.command
        if user := words[:1] == ['--user']:
            words = words[1:]
        if not words:
            raise Error('run NAME [--user] CMD...')
        code, out, err = in_guest(a.name, words[0] if len(words) == 1 else shlex.join(words), user)
        sys.stdout.write(out), sys.stderr.write(err)
        return code
    elif a.do == 'put':
        *files, dest = a.files
        if not files:
            raise Error('put NAME FILE... DEST')
        into = len(files) > 1 or dest.endswith('/')
        with Agent(a.name) as g:
            for f in files:
                g.write(f, dest.rstrip('/') + '/' + Path(f).name if into else dest)
    elif a.do == 'get':
        with Agent(a.name) as g:
            g.read(a.source, a.dest)
    elif a.do == 'shot': print(shot(a.name, a.out, a.head, a.card2))
    elif a.do == 'key':
        q = qmp(a.name)
        for k in a.keys:
            q.keys(k.split('-'))
    elif a.do == 'type':
        q = qmp(a.name)
        for c in a.text:
            q.keys(char_keys(c), 40)
    elif a.do == 'click': click(a.name, a.x, a.y, a.how)
    elif a.do == 'shelf': install(a.name, a.pkgs)
    elif a.do == 'freeze': freeze(a.name, a.image, a.second)
    elif a.do == 'stop': stop(a.name)
    elif a.do == 'rm': remove(a.name)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (Error, OSError, subprocess.CalledProcessError) as e:
        sys.exit(f'vm.py: {e}')
