"""Check the OpenWindows fix without copying vendor headers."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class IceHeader(unittest.TestCase):
    def test_implicit_int_and_explicit_types(self):
        helper = Path(__file__).resolve().parents[1] / "tools/prepare-ice-header.py"
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp) / "ICElib.h"
            for typ in ("", "void ", "int "):
                header.write_text(f"typedef void *IceConn;\nextern {typ}IceFlush (IceConn);\n")
                for _ in range(2):
                    subprocess.run([sys.executable, helper, header], check=True)
                self.assertEqual(header.read_text(),
                                 f"typedef void *IceConn;\nextern {typ or 'int '}IceFlush (IceConn);\n")
                subprocess.run(["c++", "-x", "c++", "-fsyntax-only", header], check=True)
