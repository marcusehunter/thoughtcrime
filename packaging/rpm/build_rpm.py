#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Deterministic RPM v4 package builder (gzip-compressed newc CPIO payload).

No external rpmbuild binary is required so RPM targets for Fedora, RHEL/Alma,
and openSUSE can be produced directly from the single Debian 13 build image.
"""
import argparse
import gzip
import hashlib
import io
import os
import pathlib
import stat
import struct
import sys

# RPM lead constants
RPM_MAGIC = b"\xed\xab\xee\xdb"
HDR_MAGIC = b"\x8e\xad\xe8\x01\x00\x00\x00\x00"

# RPM tag types
TYPE_NULL = 0
TYPE_CHAR = 1
TYPE_INT8 = 2
TYPE_INT16 = 3
TYPE_INT32 = 4
TYPE_INT64 = 5
TYPE_STRING = 6
TYPE_BIN = 7
TYPE_STRING_ARRAY = 8
TYPE_I18NSTRING = 9

# Signature header tags
RPMSIGTAG_SIZE = 1000
RPMSIGTAG_MD5 = 1004
RPMSIGTAG_PAYLOADSIZE = 1007
RPMSIGTAG_SHA1 = 269
RPMSIGTAG_SHA256 = 273

# Main header tags
RPMTAG_HEADERSIGNATURES = 62
RPMTAG_HEADERIMMUTABLE = 63
RPMTAG_HEADERI18NTABLE = 100
RPMTAG_NAME = 1000
RPMTAG_VERSION = 1001
RPMTAG_RELEASE = 1002
RPMTAG_SUMMARY = 1004
RPMTAG_DESCRIPTION = 1005
RPMTAG_BUILDTIME = 1006
RPMTAG_SIZE = 1009
RPMTAG_VENDOR = 1011
RPMTAG_LICENSE = 1014
RPMTAG_GROUP = 1016
RPMTAG_URL = 1020
RPMTAG_OS = 1021
RPMTAG_ARCH = 1022
RPMTAG_FILESIZES = 1028
RPMTAG_FILEMODES = 1030
RPMTAG_FILERDEVS = 1033
RPMTAG_FILEMTIMES = 1034
RPMTAG_FILEDIGESTS = 1035
RPMTAG_FILELINKTOS = 1036
RPMTAG_FILEFLAGS = 1037
RPMTAG_FILEUSERNAME = 1039
RPMTAG_FILEGROUPNAME = 1040
RPMTAG_REQUIREFLAGS = 1048
RPMTAG_REQUIRENAME = 1049
RPMTAG_REQUIREVERSION = 1050
RPMTAG_FILEDEVICES = 1095
RPMTAG_FILEINODES = 1096
RPMTAG_FILELANGS = 1097
RPMTAG_DIRINDEXES = 1116
RPMTAG_BASENAMES = 1117
RPMTAG_DIRNAMES = 1118
RPMTAG_PAYLOADFORMAT = 1124
RPMTAG_PAYLOADCOMPRESSOR = 1125
RPMTAG_PAYLOADFLAGS = 1126
RPMTAG_FILEDIGESTALGO = 5011

PGP_HASH_SHA256 = 8
RPM_ALIGN = {
    TYPE_INT16: 2,
    TYPE_INT32: 4,
    TYPE_INT64: 8,
}


def _pack_header_section(entries, region_tag=None, align_end=False):
    """Serialize sorted (tag, type, count, raw_bytes) entries into an RPM header.

    When region_tag is set (62 for signature header, 63 for main header), emits
    an RPM v4 immutable region trailer so rpm verifies header digests accurately
    after adding install-time tags into the rpmdb.
    """
    entries = sorted(entries, key=lambda e: e[0])
    index = bytearray()
    store = bytearray()
    if region_tag is not None:
        il = len(entries) + 1
        # Place region tag first; its 16-byte BIN value is appended last.
        entries = [(region_tag, TYPE_BIN, 16, None)] + entries
    for tag, typ, count, raw in entries:
        if raw is None:
            # Placeholder offset for region tag; filled once store is complete.
            index.extend(struct.pack(">IIII", tag, typ, 0, count))
            continue
        align = RPM_ALIGN.get(typ, 1)
        pad = (-len(store)) % align
        if pad:
            store.extend(b"\x00" * pad)
        offset = len(store)
        store.extend(raw)
        index.extend(struct.pack(">IIII", tag, typ, offset, count))
    if region_tag is not None:
        # RPM stores the region trailer as a 16-byte entry at the end of store.
        # Its offset field is negative, pointing backwards over the immutable
        # index entries: -(il * 16).
        trailer_offset = len(store)
        trailer = struct.pack(">IIiI", region_tag, TYPE_BIN, -(il * 16), 16)
        store.extend(trailer)
        struct.pack_into(">IIII", index, 0, region_tag, TYPE_BIN, trailer_offset, 16)
    hdr = HDR_MAGIC + struct.pack(">II", len(entries), len(store)) + index + store
    if align_end:
        pad = (-len(hdr)) % 8
        if pad:
            hdr += b"\x00" * pad
    return hdr


def _str_entry(tag, value, typ=TYPE_STRING):
    raw = value.encode("utf-8") + b"\x00"
    return (tag, typ, 1, raw)


def _str_array_entry(tag, values):
    raw = b"".join(v.encode("utf-8") + b"\x00" for v in values)
    return (tag, TYPE_STRING_ARRAY, len(values), raw)


def _int32_entry(tag, values):
    if isinstance(values, int):
        values = [values]
    raw = struct.pack(f">{len(values)}I", *values)
    return (tag, TYPE_INT32, len(values), raw)


def _int16_entry(tag, values):
    raw = struct.pack(f">{len(values)}H", *values)
    return (tag, TYPE_INT16, len(values), raw)


def _bin_entry(tag, data):
    return (tag, TYPE_BIN, len(data), bytes(data))


def _newc_entry(rel_path, mode, data, mtime, ino):
    name = rel_path.encode("utf-8") + b"\x00"
    size = len(data)
    hdr = (
        f"070701"
        f"{ino:08x}{mode:08x}{0:08x}{0:08x}"
        f"{1:08x}{mtime:08x}{size:08x}"
        f"{0:08x}{0:08x}{0:08x}{0:08x}"
        f"{len(name):08x}{0:08x}"
    ).encode("ascii")
    out = bytearray(hdr)
    out.extend(name)
    out.extend(b"\x00" * ((-len(out)) % 4))
    out.extend(data)
    out.extend(b"\x00" * ((-len(out)) % 4))
    return bytes(out)


def _build_cpio_gz(files, mtime):
    cpio = bytearray()
    for ino, (pkg_path, src_path, mode) in enumerate(files, start=1):
        data = src_path.read_bytes()
        rel = "." + pkg_path  # ./usr/bin/mom
        cpio.extend(_newc_entry(rel, mode, data, mtime, ino))
    cpio.extend(_newc_entry("TRAILER!!!", 0, b"", 0, 0))
    # Pad to 512-byte block
    pad = (-len(cpio)) % 512
    if pad:
        cpio.extend(b"\x00" * pad)
    raw_cpio = bytes(cpio)
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, compresslevel=9, mtime=0) as gz:
        gz.write(raw_cpio)
    return raw_cpio, buf.getvalue()


def _arch_id(arch):
    return {
        "x86_64": 1,
        "i686": 1,
        "aarch64": 1,
        "armv7hl": 1,
    }.get(arch, 1)


def _build_lead(nevra, arch):
    name_bytes = nevra.encode("utf-8")[:65]
    name_bytes = name_bytes.ljust(66, b"\x00")
    return struct.pack(
        ">4sBBHH66sHH16s",
        RPM_MAGIC,
        3, 0,              # RPM lead format version 3.0 (standard for RPM v4)
        0,                 # type: binary
        _arch_id(arch),
        name_bytes,
        1,                 # os: Linux
        5,                 # signature_type: RPMSIGTYPE_HEADERSIG
        b"\x00" * 16,
    )


def build_rpm(args):
    root = pathlib.Path(args.root).resolve()
    out_path = pathlib.Path(args.output)
    epoch = int(os.environ.get("SOURCE_DATE_EPOCH", "0"))
    mtime = max(0, min(epoch, 0x7FFFFFFF))

    files = []
    for p in sorted(root.rglob("*")):
        if not p.is_file():
            continue
        rel = "/" + p.relative_to(root).as_posix()
        st = p.stat()
        mode = stat.S_IFREG | (0o755 if (st.st_mode & 0o111) else 0o644)
        files.append((rel, p, mode))

    if not files:
        raise SystemExit(f"no files found in {root}")

    raw_cpio, payload_gz = _build_cpio_gz(files, mtime)

    # Split paths into RPM dirnames/basenames/dirindexes
    dir_map = {}
    dirnames = []
    basenames = []
    dirindexes = []
    filesizes = []
    filemodes = []
    filemtimes = []
    filedigests = []
    fileflags = []
    filelinktos = []
    fileuser = []
    filegroup = []
    filelangs = []
    filedevs = []
    fileinodes = []
    filerdevs = []
    total_size = 0

    for ino, (pkg_path, src_path, mode) in enumerate(files, start=1):
        dname = os.path.dirname(pkg_path)
        if not dname.endswith("/"):
            dname += "/"
        bname = os.path.basename(pkg_path)
        if dname not in dir_map:
            dir_map[dname] = len(dirnames)
            dirnames.append(dname)
        data = src_path.read_bytes()
        dirindexes.append(dir_map[dname])
        basenames.append(bname)
        filesizes.append(len(data))
        filemodes.append(mode)
        filemtimes.append(mtime)
        filedigests.append(hashlib.sha256(data).hexdigest())
        fileflags.append(0)
        filelinktos.append("")
        fileuser.append("root")
        filegroup.append("root")
        filelangs.append("")
        filedevs.append(1)
        fileinodes.append(ino)
        filerdevs.append(0)
        total_size += len(data)

    requires = [r for r in args.require if r]
    req_flags = [0] * len(requires)
    req_vers = [""] * len(requires)

    entries = [
        _str_array_entry(RPMTAG_HEADERI18NTABLE, ["C"]),
        _str_entry(RPMTAG_NAME, args.name),
        _str_entry(RPMTAG_VERSION, args.version),
        _str_entry(RPMTAG_RELEASE, args.release),
        _str_entry(RPMTAG_SUMMARY, args.summary, TYPE_I18NSTRING),
        _str_entry(RPMTAG_DESCRIPTION, args.description, TYPE_I18NSTRING),
        _int32_entry(RPMTAG_BUILDTIME, mtime),
        _int32_entry(RPMTAG_SIZE, total_size),
        _str_entry(RPMTAG_VENDOR, "Thoughtcrime Contributors"),
        _str_entry(RPMTAG_LICENSE, "PolyForm-Noncommercial-1.0.0"),
        _str_entry(RPMTAG_GROUP, "Applications/Multimedia", TYPE_I18NSTRING),
        _str_entry(RPMTAG_URL, "https://github.com/marcusehunter/thoughtcrime"),
        _str_entry(RPMTAG_OS, "linux"),
        _str_entry(RPMTAG_ARCH, args.arch),
        _int32_entry(RPMTAG_FILESIZES, filesizes),
        _int16_entry(RPMTAG_FILEMODES, filemodes),
        _int16_entry(RPMTAG_FILERDEVS, filerdevs),
        _int32_entry(RPMTAG_FILEMTIMES, filemtimes),
        _str_array_entry(RPMTAG_FILEDIGESTS, filedigests),
        _str_array_entry(RPMTAG_FILELINKTOS, filelinktos),
        _int32_entry(RPMTAG_FILEFLAGS, fileflags),
        _str_array_entry(RPMTAG_FILEUSERNAME, fileuser),
        _str_array_entry(RPMTAG_FILEGROUPNAME, filegroup),
        _int32_entry(RPMTAG_FILEDEVICES, filedevs),
        _int32_entry(RPMTAG_FILEINODES, fileinodes),
        _str_array_entry(RPMTAG_FILELANGS, filelangs),
        _int32_entry(RPMTAG_DIRINDEXES, dirindexes),
        _str_array_entry(RPMTAG_BASENAMES, basenames),
        _str_array_entry(RPMTAG_DIRNAMES, dirnames),
        _str_entry(RPMTAG_PAYLOADFORMAT, "cpio"),
        _str_entry(RPMTAG_PAYLOADCOMPRESSOR, "gzip"),
        _str_entry(RPMTAG_PAYLOADFLAGS, "9"),
        _int32_entry(RPMTAG_FILEDIGESTALGO, PGP_HASH_SHA256),
    ]
    if requires:
        entries.extend([
            _int32_entry(RPMTAG_REQUIREFLAGS, req_flags),
            _str_array_entry(RPMTAG_REQUIRENAME, requires),
            _str_array_entry(RPMTAG_REQUIREVERSION, req_vers),
        ])

    main_hdr = _pack_header_section(entries, region_tag=RPMTAG_HEADERIMMUTABLE, align_end=False)

    sig_size = len(main_hdr) + len(payload_gz)
    md5_digest = hashlib.md5(main_hdr + payload_gz).digest()
    sha1_hex = hashlib.sha1(main_hdr).hexdigest()
    sha256_hex = hashlib.sha256(main_hdr).hexdigest()

    sig_entries = [
        _str_entry(RPMSIGTAG_SHA1, sha1_hex),
        _str_entry(RPMSIGTAG_SHA256, sha256_hex),
        _int32_entry(RPMSIGTAG_SIZE, sig_size),
        _bin_entry(RPMSIGTAG_MD5, md5_digest),
        _int32_entry(RPMSIGTAG_PAYLOADSIZE, len(raw_cpio)),
    ]
    sig_hdr = _pack_header_section(sig_entries, region_tag=RPMTAG_HEADERSIGNATURES, align_end=True)

    nevra = f"{args.name}-{args.version}-{args.release}.{args.arch}"
    lead = _build_lead(nevra, args.arch)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("wb") as fp:
        fp.write(lead)
        fp.write(sig_hdr)
        fp.write(main_hdr)
        fp.write(payload_gz)
    print(f"wrote {out_path} ({out_path.stat().st_size} bytes)")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--release", required=True)
    parser.add_argument("--arch", required=True)
    parser.add_argument("--summary", required=True)
    parser.add_argument("--description", required=True)
    parser.add_argument("--require", action="append", default=[])
    build_rpm(parser.parse_args())


if __name__ == "__main__":
    main()
