"""shelf_agent.service hides PyGObject from dbus_next while it imports it: nothing of that may stay, whatever happens."""
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def run(code):
    return subprocess.run([sys.executable, "-c", f"import sys; sys.path.insert(0, {str(ROOT)!r})\n{code}"], capture_output=True, text=True, timeout=60)


class ServiceImport(unittest.TestCase):
    def test_gi_is_back_after_a_failed_import(self):
        p = run("sys.modules['dbus_next'] = None\ntry:\n    import shelf_agent.service\nexcept ImportError:\n    print('gi' in sys.modules)")
        self.assertEqual(p.stdout.strip(), "False", p.stderr)

    def test_gi_that_was_there_stays(self):
        p = run("import types\nmine = sys.modules['gi'] = types.ModuleType('gi')\ntry:\n    import shelf_agent.service\nexcept ImportError:\n    pass\n"
                "print(sys.modules['gi'] is mine)")
        self.assertEqual(p.stdout.strip(), "True", p.stderr)


if __name__ == "__main__":
    unittest.main()
