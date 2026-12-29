"""Run under Linux as root with a temporary synthetic target. No block devices."""
import os
from contextlib import contextmanager
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from rescue import offline as r


class Selection(unittest.TestCase):
    def test_selection(self):
        part = dict(path="/dev/sda4", type="part", uuid="abc", fstype="ext4",
                    ro=False, rm=False, mountpoints=[None])
        disk = dict(type="disk", tran="sata", rm=False, ro=False, mountpoints=[None], children=[part])
        self.assertEqual(r.partitions([disk]), {"/dev/sda4": "abc"})
        for change in [dict(tran="usb"), dict(rm=True), dict(ro=True),
                       dict(children=[part, dict(part, mountpoints=["/run/archiso/bootmnt"])])]:
            self.assertFalse(r.partitions([dict(disk, **change)]))
        for change in [dict(fstype="vfat"), dict(ro=True), dict(mountpoints=["/"]), dict(uuid=None)]:
            self.assertFalse(r.partitions([dict(disk, children=[dict(part, **change)])]))

    def test_confirmation(self):
        modes = []

        @contextmanager
        def mount(device, root, mode):
            modes.append(mode)
            (root / "etc").mkdir()
            (root / "etc/hostname").write_text("test-k4")
            try:
                yield
            finally:
                (root / "etc/hostname").unlink()
                (root / "etc").rmdir()

        with patch.object(r.os, "geteuid", return_value=0), patch.object(Path, "is_mount", lambda p: p == Path("/run/archiso/bootmnt")), \
             patch.object(r, "available", return_value={"/dev/test": "test-id"}), \
             patch.object(r, "mounted", mount), patch.object(r, "package", return_value=({}, b"")), \
             patch.object(r, "plan", return_value=({}, (900, 900))), patch.object(r, "install") as write, \
             patch.object(r.sp, "run"), patch("builtins.print"):
            with patch("builtins.input", side_effect=["/dev/test", "INSTALL /dev/other"]):
                with self.assertRaisesRegex(RuntimeError, "Cancelled"):
                    r.main()
            self.assertEqual(modes, ["ro,noload"])
            write.assert_not_called()
            with patch("builtins.input", side_effect=["/dev/test", "INSTALL /dev/test"]):
                r.main()
            self.assertEqual(modes, ["ro,noload", "ro,noload", "rw"])
            write.assert_called_once()


@unittest.skipUnless(sys.platform == "linux" and os.geteuid() == 0, "Needs Linux file ownership and sysusers")
class Rescue(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "radio"
        self.kit = Path(temp.name) / "K4-WSPR"
        with zipfile.ZipFile(r.HERE.parent / "dist/K4-WSPR-SystemRescue.zip") as z:
            z.extractall(temp.name)
        sp.run(["sha256sum", "--quiet", "-c", "SHA256SUMS"], cwd=self.kit, check=True)
        sp.run(["bash", "-n", "Install-K4-WSPR"], cwd=self.kit, check=True)
        self.files, self.host = r.package(self.kit)
        self.put("etc/hostname", b"test-k4\n")
        self.put("etc/fstab", b"/dev/sda4 / ext4 defaults 0 1\n")
        self.put("etc/passwd", b"root:x:0:0:root:/root:/bin/sh\n")
        self.put("etc/group", b"root:x:0:\n")
        self.put("etc/shadow", b"root:!:19000::::::\n")
        (self.root / "etc/shadow").chmod(0o600)
        for name in ("ksrv", "kui"):
            self.put("usr/sbin/" + name, b"\x7fELF\x02\x01\x01" + bytes(11) + b"\x3e\x00")

    def put(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def plan(self):
        return r.plan(self.root, self.files, self.host)

    def test_new(self):
        r.install(self.root, *self.plan())
        for link in r.LINKS:
            self.assertTrue((self.root / link).is_file())
        for data in r.DATA:
            st = (self.root / data).stat()
            self.assertEqual((st.st_uid, st.st_gid), r.account(self.root))
            self.assertEqual(st.st_mode & 0o777, 0o700)
        for name, data in self.files.items():
            self.assertEqual((self.root / name).read_bytes(), data)
        with self.assertRaisesRegex(RuntimeError, "already present"):
            self.plan()

    def test_shared(self):
        self.put(r.HOST, self.host)
        self.put(r.MARKER, r.marker(r.sha(self.host)))
        self.put(r.DROP, r.CONFIG)
        self.put(r.ROW / "apps.d/10-ft8.app", b"existing")
        for name, record in [
            ("passwd", b"k4user:x:900:900:mapper:/opt/k4-user-mapper/home:/bin/false\n"),
            ("group", b"k4user:x:900:\n"), ("shadow", b"k4user:!:19000::::::\n")
        ]:
            with (self.root / "etc" / name).open("ab") as out:
                out.write(record)
        files, identity = self.plan()
        self.assertNotIn(r.HOST, files)
        self.assertEqual(identity, (900, 900))
        r.install(self.root, files, identity)
        self.assertEqual((self.root / r.ROW / "apps.d/10-ft8.app").read_bytes(), b"existing")

    def test_rollback(self):
        files, _ = self.plan()
        with patch.object(r.admin, "installed", side_effect=RuntimeError("verify failed")):
            with self.assertRaisesRegex(RuntimeError, "verify failed"):
                r.install(self.root, files, (900, 900))
        for name in [*files, *r.LINKS, *r.DATA]:
            self.assertFalse(os.path.lexists(self.root / name))

    def test_reject_wrong_layout(self):
        (self.root / "opt").symlink_to("etc")
        with self.assertRaises(RuntimeError):
            self.plan()
        (self.root / "opt").unlink()
        self.put("etc/fstab", b"/dev/sda1 /opt ext4 defaults 0 1")
        with self.assertRaises(RuntimeError):
            self.plan()

    def test_full_row(self):
        self.put(r.HOST, self.host)
        self.put(r.MARKER, r.marker(r.sha(self.host)))
        self.put(r.DROP, r.CONFIG)
        for i in range(7):
            self.put(r.ROW / f"apps.d/{i}0-existing.app", b"existing")
        with self.assertRaisesRegex(RuntimeError, "one free Fn slot"):
            self.plan()

    def test_corrupt_zip(self):
        self.put("usr/sbin/kui", b"wrong")
        with self.assertRaises(RuntimeError):
            self.plan()
        (self.kit / r.admin.ARCHIVE).write_bytes(b"bad")
        with self.assertRaises(RuntimeError):
            r.package(self.kit)


if __name__ == "__main__":
    unittest.main()
