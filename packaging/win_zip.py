# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Check Windows system DLL dependencies before creating the archive."""
import os
import pathlib
import re
import runpy
import subprocess
import sys

stage = pathlib.Path(sys.argv[1]) / "thoughtcrime"
compiler = pathlib.Path(os.environ["TC_CC"])
target = compiler.name.removesuffix("-cc")
objdump = compiler.with_name(target + "-objdump")
system = set("""
advapi32 bcrypt comctl32 comdlg32 d3d11 dwmapi dxgi gdi32 imm32 kernel32
msvcrt ntdll ole32 oleaut32 opengl32 secur32 setupapi shell32 shlwapi
user32 ucrtbase version winmm ws2_32 winspool.drv dinput8 hid cfgmgr32
""".split())
for binary in sorted(stage.glob("*.exe")):
    report = subprocess.check_output([str(objdump), "-p", str(binary)], text=True)
    for name in re.findall(r"DLL Name:\s*(\S+)", report):
        lower = name.lower()
        if lower.removesuffix(".dll") in system or lower.startswith(("api-ms-win-", "ext-ms-win-")):
            continue
        raise SystemExit("Unexpected Windows runtime dependency: " + name)

runpy.run_path(str(pathlib.Path(__file__).with_name("archive.py")), run_name="__main__")
