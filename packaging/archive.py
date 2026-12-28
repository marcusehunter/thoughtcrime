# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Write a sorted ZIP with stable timestamps and Unix permissions."""
import os
import pathlib
import sys
import time
import zipfile

root = pathlib.Path(sys.argv[1])
destination = sys.argv[2]
epoch = max(315532800, int(os.environ["SOURCE_DATE_EPOCH"]))
stamp = time.gmtime(min(epoch, 4354819198))[:6]
with zipfile.ZipFile(destination, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        info = zipfile.ZipInfo(path.relative_to(root).as_posix(), stamp)
        info.create_system = 3
        info.external_attr = (0o100755 if os.access(path, os.X_OK) else 0o100644) << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        archive.writestr(info, path.read_bytes())
