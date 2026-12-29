# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Assemble an unsigned APK from aapt2 output and native libraries."""
import os
import pathlib
import sys
import time
import zipfile

base, output, abi, *libraries = sys.argv[1:]
epoch = max(315532800, min(int(os.environ["SOURCE_DATE_EPOCH"]), 4354819198))
stamp = time.gmtime(epoch)[:6]
with zipfile.ZipFile(base) as source, zipfile.ZipFile(output, "w") as target:
    for info in source.infolist():
        target.writestr(info, source.read(info.filename))
    entries = [("classes.dex", pathlib.Path("/tmp/dex/classes.dex"))]
    entries += [(f"lib/{abi}/{pathlib.Path(lib).name}", pathlib.Path(lib))
                for lib in libraries]
    root = pathlib.Path("/work")
    entries += [(f"assets/licenses/{name}", root / name)
                for name in ("LICENSE.md", "NOTICE")]
    entries += [(f"assets/licenses/{path.name}", path)
                for folder in ("licenses", "licenses-exempt")
                for path in sorted((root / "third_party" / folder).iterdir())
                if path.is_file()]
    for name, path in sorted(entries):
        info = zipfile.ZipInfo(name, stamp)
        info.compress_type = zipfile.ZIP_DEFLATED if name.endswith(".so") else zipfile.ZIP_STORED
        target.writestr(info, path.read_bytes())
