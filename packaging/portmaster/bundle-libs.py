# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Bundle compiler runtime libraries and their notices from the build image."""
import fnmatch
import pathlib
import shutil
import subprocess
import sys

stage = pathlib.Path(sys.argv[1])
arch = sys.argv[2]
system = ("linux-vdso*", "ld-linux*", "ld-linux-*.so*", "libc.so.*", "libm.so.*",
          "libpthread.so.*", "libdl.so.*", "librt.so.*", "libasound.so.*",
          "libdrm*.so.*", "libgbm.so.*", "libEGL*.so.*", "libGL*.so.*",
          "libudev.so.*")
runtime = ("libgcc_s.so.*", "libstdc++.so.*")
seen = set()
for binary in sorted(stage.glob(f"*.{arch}")):
    result = subprocess.run(["ldd", str(binary)], check=True, text=True,
                            stdout=subprocess.PIPE).stdout
    for line in result.splitlines():
        fields = line.split()
        if not fields:
            continue
        name = fields[0]
        if "not found" in line:
            raise SystemExit(f"Missing dependency: {line}")
        if any(fnmatch.fnmatch(name, pattern) for pattern in system):
            continue
        if len(fields) < 3 or fields[1] != "=>" or name in seen:
            continue
        if not any(fnmatch.fnmatch(name, pattern) for pattern in runtime):
            raise SystemExit(f"Review license and bundling for dependency: {line}")
        source = pathlib.Path(fields[2])
        package = ""
        for candidate in (source, source.resolve()):
            query = subprocess.run(["dpkg-query", "-S", str(candidate)],
                                   text=True, stdout=subprocess.PIPE,
                                   stderr=subprocess.DEVNULL)
            if query.returncode == 0:
                package = query.stdout.splitlines()[0].rsplit(": ", 1)[0]
                break
        if not package:
            raise SystemExit(f"Cannot identify package for {source}")
        notice = pathlib.Path("/usr/share/doc") / package.split(":")[0] / "copyright"
        if not notice.is_file():
            raise SystemExit(f"Missing license notice for {package}")
        libdir = stage / f"libs.{arch}"
        libdir.mkdir(exist_ok=True)
        shutil.copyfile(source, libdir / name)
        shutil.copyfile(notice, stage / "licenses" / (package + ".copyright"))
        seen.add(name)
