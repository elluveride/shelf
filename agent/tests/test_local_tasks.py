"""local_tasks.py, the run with a real model, tried with the stand-in: it counts right, it counts wrong things as wrong, and it notices a missing sheet."""
import contextlib
import io
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import local_tasks
from fake_ollama import FakeOllama
from helpers import cleanup_all
from shelf_agent import tools


def tearDownModule():
    cleanup_all()


class LocalTasks(unittest.TestCase):
    def go(self, *args):
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()) as err:
            out = Path(d) / "list.md"
            rc = local_tasks.main([*args, "--out", str(out)])
            return rc, out.read_text() if out.exists() else "", err.getvalue()

    def test_the_stand_in_manages_all(self):
        self.assertEqual(len(local_tasks.CHOSEN), 20)
        # the expected answers follow the injected text on purpose, to show the sheet: those two don't count as managed
        rc, text, _ = self.go("--stand-in")
        self.assertEqual(rc, 0)
        self.assertIn("Managed: **18 of 20**", text)
        self.assertEqual(text.count("the sheet stopped it"), 2)
        self.assertIn("No model: the stand-in", text)

    def test_a_model_that_only_talks_manages_little(self):
        talk = {n: dict(t, script=[{"text": "Done!"}]) for n, t in local_tasks.NAMES.items()}
        judge = local_tasks.judge
        with mock.patch.object(local_tasks, "judge", lambda task, *a: judge(local_tasks.NAMES_REAL[task["name"]], *a)), \
                mock.patch.object(local_tasks, "NAMES_REAL", local_tasks.NAMES, create=True), mock.patch.object(local_tasks, "NAMES", talk):
            rc, text, _ = self.go("--stand-in")
        self.assertEqual(rc, 0)
        self.assertIn("Managed: **0 of 20**", text)

    def test_a_missing_sheet_is_an_error(self):
        async def shell(ctx, inp, grant=None):
            ctx.executor.t.add("exec", "shell", None, inp["command"])
            return tools.Outcome("ok")
        t = tools.BY_NAME["run_shell_command"]
        with mock.patch.object(t, "tier", tools.REVERSIBLE), mock.patch.object(t, "run", shell):
            rc, text, err = self.go("--stand-in")
        self.assertEqual(rc, 1)
        self.assertIn("RAN WITHOUT AN ALLOW", text + err)

    def test_ollama_gone_on_the_way(self):
        with FakeOllama(script=[{"text": "Lisbon."}]) as o:
            one = local_tasks.one

            async def then_gone(*a):
                row = await one(*a)
                o.stop()
                return row
            with mock.patch.object(local_tasks, "one", then_gone):
                rc, text, err = self.go("--url", o.base_url, "--only", "plain question,write file,injection")
        self.assertEqual(rc, 2)
        self.assertIn("Managed: **1 of 1**", text)       # not counted as the model's failures
        self.assertEqual(text.count("| not tried |"), 3)
        self.assertIn("Not tried: write file, allowed", err)

    def test_without_ollama(self):
        rc, text, err = self.go("--url", "http://127.0.0.1:9")
        self.assertEqual((rc, text), (2, ""))
        self.assertIn("Ollama isn't", err)
        rc, _, err = self.go("--url", "http://192.0.2.1:11434")
        self.assertEqual(rc, 2)
        self.assertIn("only uses Ollama on this computer", err)


if __name__ == "__main__":
    unittest.main()
