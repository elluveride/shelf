"""Return is never the key that deletes something for good, replaces a file or throws unsaved work away: Cancel is the default there."""
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def read(path):
    return (REPO / path).read_text(encoding="utf-8")


class ReturnIsSafe(unittest.TestCase):
    def test_empty_trash_and_delete_immediately(self):
        self.assertRegex(read("apps/finder/qml/EmptyTrashAlert.qml"), r'"Return", "Enter"\]; onActivated: alert\.erases \? alert\.close\(\)')
        dialog = read("shell/session/SessionDialog.qml")
        self.assertRegex(dialog, r'(?s)"empty-trash": \{.*?erases: true')
        self.assertIn("if (erases) ShellState.cancelSession()", dialog)
        self.assertNotRegex(dialog, r"on(Return|Enter)Pressed: ShellState\.commitSession")

    def test_replace_in_the_save_panel(self):
        alert = read("portal/qml/PanelAlert.qml")
        self.assertEqual(re.findall(r"Keys\.on(?:Return|Enter|Escape)Pressed: (\w+)", alert), ["dismiss"] * 3)
        self.assertIn("cancelButton.forceActiveFocus()", alert)

    def test_force_quit(self):
        self.assertNotRegex(read("shell/session/ForceQuit.qml"), r"on(Return|Enter)Pressed: fq\.confirming \? fq\.commit")

    def test_settings_sheets_that_delete(self):
        for f in (REPO / "apps/settings/qml").rglob("*.qml"):
            for m in re.finditer(r'acceptText: qsTr\("(?:Forget|Delete|Remove|Erase)[^"]*"\)\n(.*)', f.read_text(encoding="utf-8")):
                self.assertIn("destructive: true", m[1], f.name)
        self.assertRegex(read("apps/settings/qml/panes/JarvisPane.qml"), r'objectName: "confirmSheet"\n\s+destructive: true')


if __name__ == "__main__":
    unittest.main()
