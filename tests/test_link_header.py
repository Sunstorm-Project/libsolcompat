"""Check the production linker-header transform with an authored fixture."""
from pathlib import Path
import runpy
import subprocess
import tempfile
import unittest

prepare = runpy.run_path(str(Path(__file__).resolve().parents[1] /
                             'tools/prepare-link-header.py'))['prepare']
FIXTURE = '''#include <sys/link.h>
#include <libelf.h>
/* ld support library calls */
#ifdef __STDC__
extern void ld_file(Elf *);
extern void ld_section(Elf *);
#endif /* __STDC__ */
extern int runtime_symbol;
'''


class LinkHeader(unittest.TestCase):
    def test_widths_and_repeated_install(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'sys').mkdir()
            (root/'sys/link.h').write_text('extern int iterator;\n')
            (root/'libelf.h').write_text('#if _FILE_OFFSET_BITS != 32\n#error unsupported\n#endif\ntypedef int Elf;\n')
            header = root/'link.h'
            header.write_text(FIXTURE)
            prepare(header)
            once = header.read_bytes()
            prepare(header)
            self.assertEqual(once, header.read_bytes())
            for width in (32, 64):
                result = subprocess.check_output(
                    ['cc', '-E', '-D_ILP32', f'-D_FILE_OFFSET_BITS={width}',
                     '-I', tmp, str(header)], text=True)
                self.assertIn('iterator;', result)
                self.assertIn('runtime_symbol;', result)
                self.assertEqual('ld_file(' in result, width == 32)

    def test_unknown_layout_fails_without_changing_input(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp)/'link.h'
            text = FIXTURE.replace('ld_file(', 'changed(')
            header.write_text(text)
            with self.assertRaises(ValueError):
                prepare(header)
            self.assertEqual(text, header.read_text())


if __name__ == '__main__':
    unittest.main()
