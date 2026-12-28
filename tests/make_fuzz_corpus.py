# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Create small, valid parser inputs for libFuzzer to mutate."""
import pathlib
import struct
import sys

corpus = pathlib.Path(sys.argv[1])
corpus.mkdir(parents=True, exist_ok=True)
(corpus / "protocol").write_bytes(b"MOOD\t0.5\t-0.5")
(corpus / "config").write_bytes(b"[audio]\noutput_rate=48000\n")
frame = b"TIT2" + struct.pack(">I", 7) + b"\0\0\x03Title\0"
size = len(frame)
synchsafe = bytes((size >> shift) & 0x7f for shift in (21, 14, 7, 0))
(corpus / "id3").write_bytes(b"ID3\x03\0\0" + synchsafe + frame)
pcm = bytes(128)
fmt = struct.pack("<HHIIHH", 1, 1, 44100, 88200, 2, 16)
wav = b"WAVEfmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(pcm)) + pcm
(corpus / "wav").write_bytes(b"RIFF" + struct.pack("<I", len(wav)) + wav)
streaminfo = bytearray(34)
struct.pack_into(">HH", streaminfo, 0, 4096, 4096)
struct.pack_into(">Q", streaminfo, 10, (44100 << 44) | (15 << 36))
(corpus / "flac").write_bytes(b"fLaC\x80\x00\x00\x22" + streaminfo)

# One record of each type and a NUL-terminated string table.
offsets = (64, 80, 104, 136, 232)
header = bytearray(64)
header[:8] = b"TCLIB\0\0\0"
struct.pack_into("<I", header, 8, 1)
struct.pack_into("<IIII", header, 16, 1, 1, 1, 1)
struct.pack_into("<IIIII", header, 32, *offsets)
struct.pack_into("<I", header, 52, 1)
struct.pack_into("<Q", header, 56, 233)
(corpus / "library").write_bytes(header + bytes(169))
