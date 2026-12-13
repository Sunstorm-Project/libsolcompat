"""Make the Solaris 7 OpenWindows implicit int declaration valid in C++."""
from pathlib import Path
import sys

path = Path(sys.argv[1])
if path.is_symlink():
    raise ValueError(f"refusing symlink: {path}")
text = path.read_text(encoding="latin1")
old = "\nextern IceFlush ("
if old in text:
    path.write_text(text.replace(old, "\nextern int IceFlush ("), encoding="latin1")
