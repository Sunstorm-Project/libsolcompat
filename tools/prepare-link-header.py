"""Expose the Solaris runtime linker with large files, without enabling libelf."""
from pathlib import Path
import sys

guard = '#if !defined(_ILP32) || (_FILE_OFFSET_BITS == 32) /* SOLCOMPAT_LD_SUPPORT */'


def prepare(path):
    if path.is_symlink():
        raise ValueError(f"refusing symlink: {path}")
    if not path.exists():
        return
    text = path.read_text(encoding='latin1')
    if guard in text:
        if text.count(guard) != 2:
            raise ValueError(f"partial Solaris link.h conversion: {path}")
        return
    # sys/link.h has already selected the Solaris data model. Only libelf
    # and the link-editor callbacks require the 32-bit file interface.
    include = '#include <libelf.h>'
    if include not in text:
        return
    if text.count(include) != 1 or '#include <sys/link.h>' not in text.split(include)[0]:
        raise ValueError(f"unexpected Solaris link.h layout: {path}")
    start = text.index('#ifdef __STDC__', text.index('ld support library calls'))
    end = text.index('#endif /* __STDC__ */', start) + len('#endif /* __STDC__ */')
    block = text[start:end]
    if 'ld_file(' not in block or 'ld_section(' not in block:
        raise ValueError(f"unexpected linker callback declarations: {path}")
    def wrap(section):
        return guard + '\n' + section + '\n#endif /* SOLCOMPAT_LD_SUPPORT */'
    result = text[:start].replace(include, wrap(include)) + wrap(block) + text[end:]
    path.write_text(result, encoding='latin1')


if __name__ == '__main__':
    prepare(Path(sys.argv[1]))
