"""Regression checks for the release and documentation gates."""
import importlib.util
import io
import re
import runpy
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def check_script(name, file, old, new):
    original = Path.read_text

    def changed(path, **kwargs):
        text = original(path, **kwargs)
        if path == ROOT / file:
            assert old in text, file
            return text.replace(old, new)
        return text

    with patch.object(Path, "read_text", changed):
        with redirect_stdout(io.StringIO()):
            runpy.run_path(str(ROOT / "scripts" / name), run_name="__main__")


class Gates(unittest.TestCase):
    def test_packaging(self):
        spec = "packaging/obs/gameshub.spec"
        for file, old, new in [
            (spec, "\n%{_datadir}/applications/", "\n#%{_datadir}/applications/"),
            (spec, "\n%{_datadir}/metainfo/", "\n#%{_datadir}/metainfo/"),
            (spec, "-DGAMESHUB_UPDATER=OFF", "-DGAMESHUB_UPDATER=OFF -DGAMESHUB_UPDATER:BOOL=Y"),
            (spec, "-DGAMESHUB_UPDATER=OFF", "# -DGAMESHUB_UPDATER=OFF"),
            ("packaging/gameshub.desktop.in", "games;", "games;extra;"),
        ]:
            with self.subTest(new=new):
                with self.assertRaises(SystemExit) as result:
                    check_script("packaging-check.py", file, old, new)
                self.assertEqual(result.exception.code, 1)

    def test_release(self):
        component = ET.fromstring(read(next((ROOT / "packaging/obs").glob("*.metainfo.xml"))))
        newest = component.find("releases/release")
        current = newest.get("version")
        newest.set("version", "9.9.9")
        with patch.object(ET, "fromstring", return_value=component), self.assertRaises(SystemExit):
            check_script("packaging-check.py", "CHANGELOG.md", f"## [{current}]", "## [9.9.9]")

    def test_target(self):
        view = "src/canasta/canastaview.cpp"
        default = re.search(r"kDefaultTarget = \d+;", read(view))
        with self.assertRaises(SystemExit) as result:
            check_script("scorepad-check.py", view, default[0], "kDefaultTarget = 0;")
        self.assertEqual(result.exception.code, 1)

    def test_docs(self):
        docs = runpy.run_path(str(ROOT / "scripts/doc-refs-check.py"))
        tree = docs["Tree"](["scripts/check.py"])
        for source, reason in [
            ("\n`python3 scripts/missing.py`", "scripts/missing.py"),
            ("\n[long\nlabel](gone.md)", "gone.md"),
            ("\n`oldfolder/x.py`", "oldfolder/x.py"),
            ("````\n```\n```\n```\n````\n[bad](gone.md)", "gone.md"),
            ("~~~\n~~~info", "fence"),
        ]:
            with self.subTest(source=source), patch.object(Path, "read_text", return_value=source):
                errors, _ = docs["check"](ROOT / "README.md", "README.md", tree)
                self.assertTrue(any(reason in error for error in errors), errors)
                if "long" in source:
                    self.assertIn("README.md:2:", errors[0])

    def test_contrast(self):
        pairs = runpy.run_path(str(ROOT / "scripts/legibility-check.py"))
        for digit in range(1, 9):
            with self.subTest(digit=digit):
                self.assertTrue(any(f"kDigits[{digit}]" in row[0] for row in pairs["PAIRS"]))
        with redirect_stdout(io.StringIO()) as output:
            pairs["check_contrast"]()
        self.assertIn(f"default (v > {max(pairs['tile_values']()[:-1])})", output.getvalue())

    def test_workflows(self):
        workflow = re.sub(r"\n +", " ", read(".github/workflows/ci.yml"))
        keys = re.findall(r"qt-.*?hashFiles\(.*?\)", workflow)
        self.assertEqual(len(keys), 3)
        for key in keys:
            self.assertIn("env.AQT_SRC", key)
            self.assertIn("install-qt.py", key)
            self.assertIn("install-qt-requirements.txt", key)

    def test_docs_job(self):
        for script in ("scripts/packaging-check.py", "tests/scorepad-rules-test.mjs"):
            self.assertIn(script, read(".github/workflows/docs.yml"))

    @unittest.skipUnless(importlib.util.find_spec("yaml") and sys.platform.startswith("linux"),
                         "local-ci needs Linux and PyYAML")
    def test_local_steps(self):
        with tempfile.TemporaryDirectory() as folder:
            checkout = Path(folder)
            workflows = checkout / ".github/workflows"
            workflows.mkdir(parents=True)
            (workflows / "ci.yml").write_text("""jobs:
  lint:
    steps:
      - name: Consume stdin
        run: cat
      - name: Must still run
        run: echo reached
""", encoding="utf-8")
            (workflows / "docs.yml").write_text("jobs: {}\n", encoding="utf-8")
            script = checkout / "scripts/local-ci.sh"
            script.parent.mkdir()
            script.write_text(read("scripts/local-ci.sh"), encoding="utf-8")
            done = subprocess.run(["bash", str(script), "--lint", "--verbose"],
                                  capture_output=True, timeout=20)
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertIn(b"reached", done.stdout)

    def test_step_count(self):
        steps = read("scripts/local-ci.sh")
        self.assertEqual(steps.count('-c "$BODY" </dev/null'), 2)
        self.assertIn('"$STEPS_READ" -ne', steps)

    def test_shipping(self):
        self.assertIn("Get-FileHash", read("scripts/wintest-build.ps1"))
        self.assertIn("incoming", read("scripts/wintest-ci.sh"))

    def test_cache(self):
        build = read("scripts/wintest-build.ps1")
        self.assertIn("--fresh", build)
        self.assertIn("$QtVersion|$Defines", build)

    def test_notice(self):
        self.assertRegex(read("CMakeLists.txt"),
                         r"if\(GAMESHUB_UPDATER\)\s+install\(FILES packaging/THIRD-PARTY")


if __name__ == "__main__":
    unittest.main()
