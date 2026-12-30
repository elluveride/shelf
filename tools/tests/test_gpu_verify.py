"""tools/gpu/shelf-gpu-verify: goes into every tester's report, so it must not say that a graphics card draws when the processor does."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "tools/gpu/shelf-gpu-verify"


class Verify(unittest.TestCase):
    def said(self, kwin="", eglinfo=None):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / "bin").mkdir()
            (t / "sys/class/drm/card1/device").mkdir(parents=True)
            (t / "sys/drivers/amdgpu").mkdir(parents=True)
            (t / "sys/class/drm/card1/device/driver").symlink_to(t / "sys/drivers/amdgpu")
            (t / "dev/dri").mkdir(parents=True)
            (t / "dev/dri/renderD128").touch()
            (t / "cmdline").write_text("quiet\n")
            for name in ("basename", "readlink", "ls", "grep", "tr", "cut", "head", "sed", "cat"):
                (t / "bin" / name).symlink_to(f"/usr/bin/{name}")
            fakes = {"busctl": f"case \"$*\" in *supportInformation*) printf '%s' '{kwin}';; esac"}
            if eglinfo:
                fakes["eglinfo"] = f"echo 'OpenGL core profile renderer: {eglinfo}'"
            for name, body in fakes.items():
                (t / "bin" / name).write_text(f"#!/bin/bash\n{body}\n")
                (t / "bin" / name).chmod(0o755)
            r = subprocess.run(["/bin/bash", TOOL], env={"PATH": str(t / "bin"), "SHELF_SYSFS": str(t / "sys"), "SHELF_DEV": str(t / "dev"), "SHELF_CMDLINE_FILE": str(t / "cmdline")},
                               capture_output=True, text=True)
            return r.returncode, r.stdout

    def test_kwin_says_who_draws(self):
        code, text = self.said(kwin=r's "OpenGL vendor string: Mesa\nOpenGL renderer string: llvmpipe (LLVM 23.1.7, 256 bits)\nOpenGL version"')
        self.assertIn("drawn by the processor: llvmpipe (LLVM 23.1.7, 256 bits)\n", text)
        self.assertEqual(code, 1)
        code, text = self.said(kwin=r's "OpenGL renderer string: AMD Radeon RX 7800 XT\nx"', eglinfo="llvmpipe")
        self.assertIn("The graphics card draws the desktop.", text)
        self.assertEqual(code, 0)

    def test_outside_a_session(self):
        self.assertIn("drawn by the processor", self.said(eglinfo="llvmpipe (LLVM 23)")[1])
        text = self.said()[1]
        self.assertNotIn("draws the desktop", text)
        self.assertIn("nobody says what draws", text)


if __name__ == "__main__":
    unittest.main()
