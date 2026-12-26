#!/usr/bin/env python3
"""When KWallet asks for a password, and what kwallet-pam changes (docs/m4-no-kde-ui.md, "The KWallet prompt").
Runs against a throwaway wallet only: refuses to start unless HOME and the session bus are the harness's own.
  export HOME=<empty dir> UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>; unset XDG_DATA_HOME XDG_CACHE_HOME
  SHELF_TEST_BUS=all SHOT_APP_CMD='python3 tools/dev/kwallet-pam.py' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-kwallet
pam_kwallet's part is played by login(): the same salt file, hash, pipe and socket (kwallet-pam's pam_kwallet.c), with a
made-up password."""
import hashlib
import os
import pwd
import shutil
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

HOME = os.environ["HOME"]
REAL = pwd.getpwuid(os.getuid()).pw_dir
assert os.path.realpath(HOME) != os.path.realpath(REAL), "needs a throwaway HOME"
assert not os.environ.get("XDG_DATA_HOME"), "XDG_DATA_HOME must be unset (the wallets go to HOME/.local/share)"
assert f"/run/user/{os.getuid()}/bus" not in os.environ["DBUS_SESSION_BUS_ADDRESS"], "needs a private session bus"
WALLETS = f"{HOME}/.local/share/kwalletd"
assert not os.path.exists(WALLETS) or not os.listdir(WALLETS), "needs a HOME without wallets"
ATTR = ["service", "shelf-test"]
daemon = None


def start_plain():
    """D-Bus would start it without a display (the harness's bus has none in its environment)."""
    global daemon
    daemon = subprocess.Popen(["/usr/bin/ksecretd"])
    time.sleep(2)


def login(password):
    """pam_kwallet at login: salt (made once), PBKDF2-SHA512, ksecretd with the hash on a pipe, then the environment."""
    global daemon
    os.makedirs(WALLETS, exist_ok=True)
    salt = f"{WALLETS}/kdewallet.salt"
    if not os.path.exists(salt):
        with open(salt, "wb") as f:
            f.write(os.urandom(56))
    with open(salt, "rb") as f:
        key = hashlib.pbkdf2_hmac("sha512", password.encode(), f.read(), 50000, 56)
    path = f"{os.environ['XDG_RUNTIME_DIR']}/kwallet5.socket"
    if os.path.exists(path):
        os.unlink(path)
    s = socket.socket(socket.AF_UNIX)
    s.bind(path)
    s.listen(5)
    r, w = os.pipe()
    daemon = subprocess.Popen(["/usr/bin/ksecretd", "--pam-login", str(r), str(s.fileno())], pass_fds=(r, s.fileno()),
                              env=os.environ | {"PAM_KWALLET5_LOGIN": path})
    os.write(w, key)
    os.close(w)
    os.close(r)
    with socket.socket(socket.AF_UNIX) as c:   # pam_kwallet_init (plasma-kwallet-pam.service)
        c.connect(path)
        c.sendall("".join(f"{k}={v}\n" for k, v in os.environ.items() if "\n" not in v).encode())
    s.close()
    time.sleep(2)


def quit_daemon():
    daemon.terminate()
    try:
        daemon.wait(5)
    except subprocess.TimeoutExpired:
        daemon.kill()
    time.sleep(1)


def reset():
    """No wallet and no settings: a cancelled KDE prompt already names the asking app's collection as the default."""
    shutil.rmtree(WALLETS, ignore_errors=True)
    if os.path.exists(f"{os.environ['XDG_CONFIG_HOME']}/kwalletrc"):
        os.unlink(f"{os.environ['XDG_CONFIG_HOME']}/kwalletrc")


def app(*cmd, secret=None):
    p = subprocess.Popen(["secret-tool", *cmd], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if secret:
        p.stdin.write(secret)
    p.stdin.close()
    return p


def prompt():
    return ui.window("ksecretd", wait=4)


def done(p):
    try:
        return p.wait(10) == 0
    except subprocess.TimeoutExpired:
        p.kill()
        return False


ui.hold_pointer()
start_plain()
p = app("store", "--label=Test", *ATTR, secret="hush")
ui.check("without kwallet-pam the first app that saves a secret brings up KDE's window", prompt())
ui.capture("kwallet-1-kde-prompt")
p.kill()
quit_daemon()
ui.check("nothing was created", not [f for f in (os.listdir(WALLETS) if os.path.isdir(WALLETS) else []) if f.endswith(".kwl")])
reset()

login("made-up-1")
p = app("store", "--label=Test", *ATTR, secret="hush")
ui.check("first login with kwallet-pam: the secret is saved", done(p), p.stderr.read().strip())
ui.check("  and no window", not prompt())
ui.check("  the wallet exists", os.path.exists(f"{WALLETS}/kdewallet.kwl"), os.listdir(WALLETS))
time.sleep(8)   # the wallet is written 5 s after a change; a real logout ends ksecretd in order, SIGTERM here does not
quit_daemon()

login("made-up-1")
p = app("lookup", *ATTR)
ok = done(p)
ui.check("next login: the secret comes back", ok and p.stdout.read() == "hush", p.stderr.read().strip())
ui.check("  and no window", not prompt())
quit_daemon()

login("made-up-2")
p = app("lookup", *ATTR)
ui.check("login password changed, wallet password not: KDE's window is back", prompt())
ui.capture("kwallet-2-changed-password")
p.kill()
quit_daemon()
ui.finish()
