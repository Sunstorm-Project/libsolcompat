import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HeaderAppend(unittest.TestCase):
    def test_refresh_preserves_following_declarations(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            shutil.copy(ROOT / "Makefile", root)
            shutil.copytree(ROOT / "tools", root / "tools")
            source = root / "include/sysroot-prep"
            source.mkdir(parents=True)
            shutil.copy(ROOT / "include/sysroot-prep/termios.h.append", source)
            sysroot = root / "sysroot"
            header = sysroot / "usr/include/termios.h"
            header.parent.mkdir(parents=True)
            guard = "_SOLCOMPAT_TERMIOS_H_APPEND"
            old = (f"#ifndef {guard}\n#define {guard}\n"
                   "#if defined(__cplusplus)\nint old_api;\n#endif\n#endif\n")
            header.write_text("int before;\n" + old + "int after;\n")
            def install():
                return subprocess.run(["make", "install-headers", "SYSROOT=" + str(sysroot)],
                                      cwd=root, capture_output=True, text=True)
            result = install()
            self.assertEqual(result.returncode, 0, result.stderr)
            updated = header.read_text()
            self.assertIn("int after;", updated)
            self.assertNotIn("old_api", updated)
            self.assertIn("tcgetwinsize", updated)
            self.assertEqual(install().returncode, 0)
            self.assertEqual(header.read_text(), updated)
            damaged = "int before;\n" + old.rsplit("#endif", 1)[0]
            header.write_text(damaged)
            self.assertNotEqual(install().returncode, 0)
            self.assertEqual(header.read_text(), damaged)


if __name__ == "__main__":
    unittest.main()
