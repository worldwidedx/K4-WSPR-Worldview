"""First install from SystemRescue. Never start services on the rescue host."""
from contextlib import ExitStack, contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import wspr_admin as admin
from wspr_admin import require, sha

ROW = Path("opt/k4-fn-row")
HOST = ROW / "plugins/generic/libk4fnrow.so"
MARKER = ROW / ".k4-fn-api-v1"
UNITS = Path("etc/systemd/system")
DROP = UNITS / "ksrv.service.d/90-k4-fn-row.conf"
HOST_HASH = "107ddea5234c761dc39cef9f3c1d3424254525685f1a16af7f37fd8f88d6db7a"
CONFIG = b"""# K4 custom Fn row API 1
[Service]
Environment="QT_PLUGIN_PATH=/opt/k4-fn-row/plugins"
Environment="QT_QPA_GENERIC_PLUGINS=k4fnrow"
"""
DATA = [Path("var/local/k4-wspr"), Path("var/local/k4-world")]
LINKS = {UNITS / "multi-user.target.wants" / unit: "../" + unit for unit in admin.UNITS}


def package(folder):
    version, files = admin.update.verify((folder / admin.ARCHIVE).read_bytes(), current="v0.0.0")
    inventory = files.pop(admin.INVENTORY)
    require(version == admin.update.VERSION and inventory == admin.inventory(files, version),
            "Installer files do not match. Extract the complete SystemRescue ZIP.")
    files[admin.INVENTORY] = inventory
    host = (folder / HOST.name).read_bytes()
    require(sha(host) == HOST_HASH, "Damaged Fn row helper.")
    return {Path(k): v for k, v in files.items()}, host


def partitions(disks):
    result = {}
    for disk in disks:
        if disk["type"] != "disk" or disk["tran"] == "usb" or disk["rm"] or disk["ro"]:
            continue
        parts = disk.get("children", [])
        if any(any(n["mountpoints"] or []) for n in [disk, *parts]):
            continue
        for p in parts:
            if (p["type"] == "part" and p["fstype"] == "ext4" and p["uuid"]
                    and not (p["ro"] or p["rm"] or p.get("children"))
                    and re.fullmatch(r"/dev/[a-zA-Z0-9_-]+", p["path"])):
                result[p["path"]] = p["uuid"]
    return result


def available():
    disks = sp.check_output(["lsblk", "--json", "--tree", "-o",
                             "PATH,TYPE,FSTYPE,UUID,TRAN,RM,RO,MOUNTPOINTS"])
    return partitions(json.loads(disks)["blockdevices"])


def trusted(path, directory=False):
    st = path.lstat()
    require(not path.is_symlink() and st.st_uid == 0 and not st.st_mode & 0o022 and
            (path.is_dir() if directory else path.is_file() and st.st_nlink == 1),
            "Unexpected type or permissions on " + str(path))


def account(root):
    users = [s.split(":") for s in (root / "etc/passwd").read_text().splitlines()]
    groups = [s.split(":") for s in (root / "etc/group").read_text().splitlines()]
    matches = [u for u in users if u[0] == "k4user"]
    if not matches:
        require(not any(g[0] == "k4user" for g in groups), "Unexpected k4user group.")
        return None
    user, = matches
    uid, gid = int(user[2]), int(user[3])
    require(uid > 0 and gid > 0 and user[5] in ("/nonexistent", "/opt/k4-user-mapper/home")
            and user[6] in ("/bin/false", "/usr/bin/false", "/sbin/nologin", "/usr/sbin/nologin")
            and [u[0] for u in users if u[2] == user[2]] == ["k4user"]
            and [g[0] for g in groups if g[2] == user[3]] == ["k4user"]
            and not any("k4user" in g[3].split(",") for g in groups if g[0] != "k4user"),
            "Incompatible k4user account. No existing account will be changed.")
    status = sp.check_output(["passwd", "--root", str(root), "-S", "k4user"],
                             env=dict(os.environ, LC_ALL="C")).split()
    require(status[:2] in ([b"k4user", b"L"], [b"k4user", b"LK"]), "Expected a locked k4user.")
    return uid, gid


def plan(root, files, host):
    require(root.is_absolute() and root != Path("/") and root.resolve() == root, "Invalid disk root.")
    targets = [*files, *LINKS, *DATA, HOST, MARKER, DROP, "etc/passwd", "etc/group",
               "etc/hostname", "etc/fstab", "usr/sbin/kui", "usr/sbin/ksrv"]
    for name in targets:
        for parent in reversed(Path(name).parents):
            if os.path.lexists(root / parent):
                trusted(root / parent, True)
    for name in ("etc/passwd", "etc/group", "etc/hostname", "etc/fstab", "usr/sbin/kui", "usr/sbin/ksrv"):
        trusted(root / name)
    for name in ("usr/sbin/kui", "usr/sbin/ksrv"):
        with (root / name).open("rb") as f:
            header = f.read(20)
        require(header[:7] == b"\x7fELF\x02\x01\x01" and header[18:20] == b"\x3e\x00",
                "Expected x86-64 K4 programs.")
    for line in (root / "etc/fstab").read_text().splitlines():
        fields = line.split("#", 1)[0].split()
        if len(fields) >= 2:
            require(not re.match(r"^/(etc|opt|usr|var/local)(/|$)|^/var/?$", fields[1]),
                    "Unsupported split K4 filesystem.")
    require(not any(os.path.lexists(root / p) for p in [*files, *LINKS]),
            "WSPR files already present. Use Setup > Upgrade from USB for updates.")
    result = dict(files)
    if (root / ROW).exists():
        for path in (HOST, MARKER, DROP):
            trusted(root / path)
        digest = sha((root / HOST).read_bytes())
        require(digest in {HOST_HASH, "fddd6361903d1c4e150076c54a97665e86397881cbb8530c43be33dec54aa5e5"}
                and (root / MARKER).read_bytes() == marker(digest) and (root / DROP).read_bytes() == CONFIG,
                "Incompatible shared Fn row.")
        entries = root / ROW / "apps.d"
        trusted(entries, True)
        require(len(list(entries.glob("*.app"))) < 7, "The K4 needs one free Fn slot.")
    else:
        require(not os.path.lexists(root / DROP) and not os.path.lexists((root / DROP).with_suffix(".conf.disabled")),
                "Existing Fn configuration. Check the K4 installation.")
        for conf in (root / DROP.parent).glob("*.conf"):
            trusted(conf)
            require(b"QT_" not in conf.read_bytes(), "Conflicting K4 display configuration.")
        result.update({HOST: host, MARKER: marker(sha(host)), DROP: CONFIG})
    identity = account(root)
    require(identity or shutil.which("systemd-sysusers"), "Use a current SystemRescue amd64 image.")
    for path in DATA:
        target = root / path
        if os.path.lexists(target):
            st = target.lstat()
            require(not target.is_symlink() and target.is_dir() and not st.st_mode & 0o077
                    and identity == (st.st_uid, st.st_gid), "Check private data ownership.")
    require(shutil.disk_usage(root).free > sum(map(len, result.values())) + 64000000,
            "Insufficient free space on the K4.")
    return result, identity


def marker(digest):
    return ("api=1\nsha256=" + digest + "\n").encode()


def install(root, files, identity):
    require(root.resolve() == root and root != Path("/"), "Refusing a live or redirected target.")
    if identity is None:
        # Create only this locked service identity. Never run other sysusers snippets.
        sp.run(["systemd-sysusers", "--root=" + str(root), "-"], check=True,
               input=b'u k4user - "K4 service" /nonexistent /bin/false\n')
        identity = account(root)
        require(identity is not None, "Could not create the K4 service account.")
    with ExitStack() as undo:
        for name in [*DATA, *files, *LINKS]:
            target = root / name
            for directory in reversed(name.parents):
                path = root / directory
                if not path.exists():
                    path.mkdir(mode=0o755)
                    undo.callback(path.rmdir)
            if name in DATA:
                if not target.exists():
                    target.mkdir(mode=0o700)
                    undo.callback(target.rmdir)
                    os.chown(target, *identity)
            elif name in LINKS:
                target.symlink_to(LINKS[name])
                undo.callback(target.unlink)
                require(target.resolve() == root / UNITS / name.name, "Invalid service link.")
            else:
                with target.open("xb") as out:
                    undo.callback(target.unlink)
                    out.write(files[name])
                    os.fchmod(out.fileno(), 0o755 if name.name == "wsprd" else 0o644)
                require(target.read_bytes() == files[name], "Verification failed for " + str(name))
        admin.installed(root)
        undo.pop_all()


@contextmanager
def mounted(device, root, mode):
    sp.run(["mount", "-t", "ext4", "-o", mode + ",noexec,nodev,nosuid", device, str(root)], check=True)
    try:
        yield
    finally:
        sp.run(["umount", str(root)], check=True)


def main():
    require(os.geteuid() == 0 and Path("/run/archiso/bootmnt").is_mount(), "Boot SystemRescue first.")
    os.umask(0o022)
    files, host = package(HERE)
    sp.run(["lsblk", "-e", "7", "-o", "PATH,TYPE,SIZE,FSTYPE,MODEL,TRAN,RM,MOUNTPOINTS"], check=True)
    options = available()
    require(options, "No available internal ext4 partition.")
    print("Available internal partitions:", ", ".join(options))
    device = input("Type the K4 root partition path, or q to cancel: ").strip()
    require(device in options, "Cancelled before writing.")
    require(available().get(device) == options[device], "The selected partition changed.")
    # Never recursively remove this folder. An unsuccessful unmount must leave it alone.
    root = Path(tempfile.mkdtemp(prefix="k4-wspr-"))
    try:
        with mounted(device, root, "ro,noload"):
            expected = plan(root, files, host)
            hostname = (root / "etc/hostname").read_text().strip()
            require(hostname.isprintable() and hostname, "Check the K4 hostname.")
            print("K4:", hostname, "on", device, "  WSPR + WorldView", admin.update.VERSION)
            if HOST in expected[0]:
                print("The shared Fn row will be installed.")
            if expected[1] is None:
                print("A locked k4user service account will be created.")
            print("Confirm only if this is the correct K4 disk. Keep power connected until finished.")
            answer = input("Type INSTALL " + device + " to continue: ")
            require(answer == "INSTALL " + device, "Cancelled before writing.")
        require(available().get(device) == options[device], "The selected partition changed.")
        with mounted(device, root, "rw"):
            current = plan(root, files, host)
            require(current == expected and (root / "etc/hostname").read_text().strip() == hostname,
                    "The target changed. Run the installer again.")
            install(root, *current)
            sp.run(["sync", "-f", str(root)], check=True)
    finally:
        if not root.is_mount():
            root.rmdir()
    print("WSPR and WorldView installed and verified.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, sp.CalledProcessError, EOFError, KeyboardInterrupt) as exc:
        sys.exit("Installer stopped. " + str(exc))
