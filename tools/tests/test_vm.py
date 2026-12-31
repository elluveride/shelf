"""tools/dev/vm/vm.py runs beside somebody's work: never his graphics card, his screen, his folders or all of his computer."""
import importlib.util
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


class Vm(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location("vm", REPO / "tools/dev/vm/vm.py")
        cls.vm = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.vm)

    def test_keeps_to_itself(self):
        for card in [*self.vm.CARDS, "none"]:
            line = " ".join(self.vm.command(Path("/x/m"), card=card, heads=2))
            self.assertNotRegex(line, r"virgl|-gl\b|gl=on|vfio|/dev/dri|egl|gtk|sdl|hostfwd|-virtfs|venus", card)
            self.assertIn("-display none", line)
            self.assertIn("-audiodev none", line)

    def test_a_second_card_is_made_up_too(self):
        for card in self.vm.SECOND:
            line = " ".join(self.vm.command(Path("/x/m"), card2=card))
            self.assertNotRegex(line, r"virgl|-gl\b|gl=on|vfio|/dev/dri|egl")
            self.assertIn(f"-device {self.vm.SECOND[card]},id=card2", line)

    def test_a_stick_is_read_only(self):
        self.assertIn("file=/a.iso,format=raw,readonly=on", " ".join(self.vm.command(Path("/x/m"), usb="/a.iso")))

    def test_only_a_part_of_the_computer(self):
        for wrong in ({"cpus": 5}, {"cpus": 0}, {"mem": 8192}):
            with self.assertRaises(self.vm.Error):
                self.vm.command(Path("/x/m"), **wrong)

    def test_shared_folder_is_read_only(self):
        self.assertIn("path=/pkgs,mount_tag=share,security_model=none,readonly=on", " ".join(self.vm.command(Path("/x/m"), share="/pkgs")))

    def test_names(self):
        for name in ("", "../x", ".x", "a/b"):
            with self.assertRaises(self.vm.Error):
                self.vm.folder(name)


if __name__ == "__main__":
    unittest.main()
