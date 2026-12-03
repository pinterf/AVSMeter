# macOS packaging for the Windows-hosted cross build (llvm-mingw has no lipo, Windows no tar with Unix modes).
#
#   python -I macos_universal.py lipo <universal output> <thin file> <thin file> ...
#       joins thin Mach-O files (arm64, x86_64) into one universal file, like Apple's "lipo -create"
#   python -I macos_universal.py info <file>
#   python -I macos_universal.py tar <output .tar.gz> <top folder name> <source folder>
#       packs a folder; "avsmeter" gets mode 755, everything else 644 (a .7z made on Windows has no Unix modes)
#
# A universal file is a big-endian header (magic 0xCAFEBABE, one entry per architecture: CPU type and subtype,
# offset, size, alignment) followed by the thin files, each unchanged at an aligned offset. The slices are not
# modified, so their code signatures stay valid (lld signs arm64 output ad hoc; macOS refuses an unsigned arm64
# executable). Alignment and order as Apple's lipo: 2^14 (16 KB pages) for arm64, 2^12 for x86_64, x86_64 first.
# The same format as AviSynth+'s avisynth-build-win/helpers/macho_lipo.py.
import os
import struct
import sys
import tarfile

FAT_MAGIC = 0xCAFEBABE
MH_MAGIC_64 = 0xFEEDFACF
CPU_NAMES = {0x01000007: "x86_64", 0x0100000C: "arm64"}
ALIGN_LOG2 = {0x01000007: 12, 0x0100000C: 14}
EXECUTABLES = {"avsmeter"}


def thin_header(path, data):
    if len(data) < 32:
        sys.exit("%s: too short for a Mach-O file" % path)
    magic, cputype, cpusubtype = struct.unpack_from("<III", data, 0)
    if magic != MH_MAGIC_64:
        if struct.unpack_from(">I", data, 0)[0] == FAT_MAGIC:
            sys.exit("%s: already a universal file" % path)
        sys.exit("%s: not a 64-bit little-endian Mach-O file" % path)
    return cputype, cpusubtype


def lipo(output, inputs):
    slices = []
    for path in inputs:
        with open(path, "rb") as f:
            data = f.read()
        cputype, cpusubtype = thin_header(path, data)
        if any(s[0] == cputype for s in slices):
            sys.exit("%s: a second %s slice" % (path, CPU_NAMES.get(cputype, hex(cputype))))
        slices.append((cputype, cpusubtype, data))
    slices.sort(key=lambda s: s[0])
    header = struct.pack(">II", FAT_MAGIC, len(slices))
    offset = len(header) + 20 * len(slices)
    entries, body = [], []
    for cputype, cpusubtype, data in slices:
        align = ALIGN_LOG2.get(cputype, 14)
        aligned = (offset + (1 << align) - 1) & ~((1 << align) - 1)
        body.append(b"\0" * (aligned - offset))
        entries.append(struct.pack(">IIIII", cputype, cpusubtype, aligned, len(data), align))
        body.append(data)
        offset = aligned + len(data)
    with open(output, "wb") as f:
        f.write(header + b"".join(entries) + b"".join(body))
    print("%s: universal %s" % (output, ", ".join(CPU_NAMES.get(s[0], hex(s[0])) for s in slices)))


def info(path):
    with open(path, "rb") as f:
        data = f.read()
    if struct.unpack_from(">I", data, 0)[0] == FAT_MAGIC:
        n = struct.unpack_from(">I", data, 4)[0]
        archs = [struct.unpack_from(">IIIII", data, 8 + 20 * i) for i in range(n)]
        print("universal: " + ", ".join("%s (offset %d, size %d)" % (CPU_NAMES.get(a[0], hex(a[0])), a[2], a[3])
                                        for a in archs))
    else:
        print("thin: " + CPU_NAMES.get(thin_header(path, data)[0], "?"))


def tar(output, top, folder):
    def fix(ti):
        ti.uid = ti.gid = 0
        ti.uname = ti.gname = ""
        if ti.isdir() or os.path.basename(ti.name) in EXECUTABLES:
            ti.mode = 0o755
        else:
            ti.mode = 0o644
        return ti

    with tarfile.open(output, "w:gz", format=tarfile.PAX_FORMAT) as t:
        t.add(folder, arcname=top, filter=fix)
    print("%s: %s/" % (output, top))


def main():
    a = sys.argv[1:]
    if len(a) >= 4 and a[0] == "lipo":
        lipo(a[1], a[2:])
    elif len(a) == 2 and a[0] == "info":
        info(a[1])
    elif len(a) == 4 and a[0] == "tar":
        tar(a[1], a[2], a[3])
    else:
        sys.exit("usage: macos_universal.py lipo <out> <thin>... | info <file> | tar <out.tar.gz> <top> <folder>")


if __name__ == "__main__":
    main()
