# AVSMeter

AVSMeter is a command-line tool for benchmarking AviSynth scripts and
diagnosing AviSynth installations and plugins. Originally developed by
**Groucho2004** for Windows, it measures how quickly a script delivers video
frames and/or audio samples without encoding them, helping identify slow
filters, bottlenecks, and crashes. This continuation runs on Windows (x86, x64)
and Linux (x86_64, aarch64); Windows on ARM64 (llvm-mingw) and macOS (universal) builds are provided
but untested.

It reports clip information, minimum/maximum/average processing speed, audio
speed relative to realtime, CPU and memory usage, and optional GPU/VPU sensor
data (Windows: GPU-Z or the Windows GPU counters; Linux: NVIDIA, and
experimentally AMD and Intel).
It can inspect the installed AviSynth environment and plugin dependencies, and
export logs and CSV data.

## History and resurrection

The preserved releases span **2012 to 2021**, from version 1.21 to
**3.0.9.0**. Groucho2004's Doom9 announcement for the latest release was last
updated on **2021-03-31**. This release history does not establish the project's
exact start or final development date.

The original project had **no Git or SVN repository**. Groucho2004 packaged the
executables and sources into release archives, uploaded them to his MediaFire
folder, and announced releases on Doom9.

This continuation by Ferenc Pintér ([pinterf](https://github.com/pinterf)) began on
**2026-11-13**. This repository's historical sequence was **rebuilt from the
public releases' sources**, replaying the packaged snapshots in release order.
It is a reconstruction of release history, not Groucho2004's development history.

Of 125 collected archives, 123 contain source. Each source-bearing release has
an import commit and an annotated release tag containing release notes
and provenance. Versions 2.7.6 and 2.7.7 contain no source and have no invented
source tags. Tagged snapshots preserve original paths, file bytes, bundled
headers, and notices; distributed `.exe`, `.lib`, and `.exp` files are deliberately
excluded.

Historical commits credit Groucho2004 as Author and the actual importer as
Committer. Groucho2004's email is unknown; `groucho2004@users.invalid` is an
explicit, reserved-domain placeholder, not a verified contact or GitHub account.
See [doc/SOURCE-HISTORY.md](doc/SOURCE-HISTORY.md) for the release manifest, hashes,
attribution policy, and known gaps.

**Current status:** historical imports are complete. The working tree now has a
Visual Studio solution (`.slnx`, VS2022 17.13+ or VS2026) using **v143**, with matching libcpuid 0.8.2 headers
and prebuilt static libraries. Debug and Release builds for x86/x64 run on the
development machine. XP build support has been dropped: libcpuid requires
Windows 7 or later since 0.6.0 (September 2022), which introduced the processor
group APIs (`GetActiveProcessorCount`, `GetActiveProcessorGroupCount`,
`SetThreadGroupAffinity`); the bundled version is 0.8.2. libcpuid 0.5.1 did not
use them. In addition, the prebuilt libcpuid 0.8.2 libraries could not be linked
with the `v141_xp` linker (IL mismatch), and the maintainer, Ferenc Pintér (pinterf), did not
want to build libcpuid from source.

Since then, AVSMeter builds with CMake as well and runs natively on Linux
x86_64 and aarch64 against AviSynth+ (`libavisynth.so`), and on macOS (Apple
silicon and Intel, `libavisynth.dylib`); see
[Building with CMake](#building-with-cmake-windows-linux-macos),
[Linux notes](#linux-notes) and [macOS](#macos). Audio can be benchmarked with `-audio` / `-av`; see
[Audio benchmarking](#audio-benchmarking). GPU sensors work on Linux too; see
[GPU sensors on Linux](#gpu-sensors-on-linux). The current release is **v4.2
(20261209)** (two-part version numbers since v4.0); see
[CHANGELOG.md](CHANGELOG.md).

## Links and documentation

- [Original Doom9 announcement and discussion](https://forum.doom9.org/showthread.php?t=174797)
- [Groucho2004's MediaFire download folder](https://www.mediafire.com/folder/x6f7yqjufdg7c/Groucho%27s_Avisynth_Stuff)
- [Manual](doc/AVSMeter.html), [changelog](CHANGELOG.md) and
  [original changelog up to 3.0.9.0](doc/history.txt)
- [Source history](doc/SOURCE-HISTORY.md): imported releases, hashes, attribution
- [AviSynth+](https://github.com/AviSynth/AviSynthPlus)
- [GPU-Z](https://www.techpowerup.com/download/gpu-z/)
- [libcpuid](https://github.com/anrieff/libcpuid)

The original HTML manual can be opened locally in a browser. Its changelog is
preserved as supplied, but later releases pruned old entries; the latest
file alone is not the complete historical record.

## Running AVSMeter

Historical Windows builds were distributed through Groucho2004's MediaFire
folder linked above. From v4.0, Windows binaries (x86, x64, ARM64) are published
on the [GitHub Releases](https://github.com/pinterf/AVSMeter/releases) page, from
v4.1 also a macOS archive (`-macOS.tar.gz`, universal); the archives contain no
source. Linux users build from source, see below.

```text
AVSMeter.exe script.avs -log
AVSMeter.exe -avsinfo -log
AVSMeter64.exe script.avs -csv
AVSMeter64.exe script.avs -gpu
AVSMeter64.exe script.avs -av
./avsmeter script.avs -audio -chunk=1 -log
```

Use the executable matching the **AviSynth DLL and plugins' architecture**:
`AVSMeter.exe` is x86; `AVSMeter64.exe` is x64. A 64-bit Windows installation
can run the x86 executable, but that process still needs x86 AviSynth/plugins.
`-avsinfo` names plugins built for another CPU (e.g. ARM64 DLLs next to x64
ones) instead of trying to load them. On Linux the executable is `avsmeter`.

Groucho2004 specified AviSynth 2.6.x or AviSynth+. By default AVSMeter
loads `avisynth.dll` through Windows DLL search rules. The `AVSDLL` entry in
`AVSMeter.ini` / `AVSMeter64.ini` can select a fully qualified DLL path. AviSynth
and individual script plugins may require additional runtime DLLs of their own.

GPU monitoring is optional. On Windows, `-gpu` reads GPU-Z's `GPUZShMem`
shared-memory interface when GPU-Z is running (it also gives the power draw),
otherwise the GPU performance counters of Windows (Windows 10 1709+, any GPU,
also ARM64; GPU usage is engine busy time as in Task Manager, no power reading).
`-gpu=nvidia|amd|intel|qualcomm|n` selects the GPU, `-gpu=gpuz` requires GPU-Z.
**There is no GPU library to copy or link**, and AVSMeter itself does not
require a CUDA/OpenCL SDK. Filters used
by a script can have separate GPU requirements. On Linux GPU-Z is not needed; see
[GPU sensors on Linux](#gpu-sensors-on-linux).

Groucho2004's Doom9 announcement recommends administrative rights for full diagnostic
functionality. Be aware that script/plugin checks load third-party DLLs; use
trusted scripts and plugins, and elevate only when necessary.

### Audio benchmarking

By default only video frames are requested (`GetFrame`), as in the original
releases. Audio needs one of these switches:

| Switch | Requests | Unit |
|---|---|---|
| `-audio` | `GetAudio` only | frame, or 1000-sample chunk for clips without video |
| `-av` | `GetFrame`, then `GetAudio` for the same frame | frame |
| `-chunk=n` | at most n samples per `GetAudio` call (1..1000000); with `-audio` / `-av` only | chunk for clips without video |

For each frame, the samples belonging to exactly that frame are requested, as
ffmpeg does: no gaps or overlaps, even at NTSC rates. `-chunk=1` requests every
sample separately, a stress test for audio filters. The results add the samples
processed (first - last) and the audio speed relative to realtime; the clip info
shows the channel layout when the clip has a channel mask (AviSynth+ interface
v10.1 or later; e.g. `SetChannelMask("5.1")`). Clips without video report chunks
(CPS, TPC) instead of frames, also in the log and CSV. Fast audio filters often
finish under the 0.5 s minimum runtime; then a hint and an imprecise realtime
factor are shown. Details: [manual](doc/AVSMeter.html).

### Operating systems

The original releases were **Windows-only, x86 and x64**. This continuation
also supports Linux x86_64 and aarch64 (see [Linux notes](#linux-notes)) and macOS
(see [macOS](#macos)); the
rest of this section describes the original executables.

Static inspection of the original 3.0.9.0 executables found these PE targets:

| Executable | Architecture | PE subsystem version | Historical target |
|---|---|---|---|
| `AVSMeter.exe` | x86 | 5.1 | Windows XP generation |
| `AVSMeter64.exe` | x64 | 5.2 | Windows XP x64 / Server 2003 x64 generation |

The makefiles also define `WINVER` / `_WIN32_WINNT` as `0x0501`. These establish
historical targeting intent, **not verified minimum service packs or a tested
compatibility matrix**. For current builds, see [Windows targeting](#windows-targeting).

### Executable dependencies

Both original 3.0.9.0 executables directly import only Windows system DLLs:
`KERNEL32.dll`, `USER32.dll`, `ADVAPI32.dll`, `PSAPI.dll`, `imagehlp.dll`, and
`VERSION.dll`. No delay-import dependencies were found.

There are no direct MSVC runtime, libcpuid, or AviSynth DLL imports. Together with
the makefiles' `/MT` setting, this is consistent with a statically linked C/C++
runtime and libcpuid: the original executables do not directly require a separate
Visual C++ Redistributable. **This does not mean they have no dependencies:**
AviSynth is loaded dynamically with `LoadLibraryEx` / `GetProcAddress`, GPU-Z is
needed for `-gpu`, and plugins can require their own redistributables or DLLs.
New builds may have different dependencies.

## Building with Visual Studio 2022 / 2026

Open **`msvc\AVSMeter.slnx`**, select `Release` and `Win32` or `x64`, then
**Build Solution**. All four `Debug` / `Release` configurations use **v143**
and the downloaded static libcpuid libraries. There is no separate dependency
project, external source checkout, or XP-toolset configuration.

All four configurations were built and each processed a 64-frame `BlankClip`
script with the installed AviSynth+ 3.7.6. This is a build/smoke-test baseline, not a performance result
or legacy Windows compatibility certification.

### Prerequisites

Install Visual Studio 2022 or its Build Tools with **Desktop development with
C++**, the **MSVC v143 x86/x64 tools**, and a **Windows 10/11 SDK**, including
`rc.exe` and `winres.h`. No XP support components or Windows 7.1A SDK are needed.
Compiler downloads are available from
[Microsoft](https://visualstudio.microsoft.com/downloads/).

Download the official libcpuid 0.8.2
[x86](https://github.com/anrieff/libcpuid/releases/download/v0.8.2/libcpuid-0.8.2-windows-ix86.zip)
and [x64](https://github.com/anrieff/libcpuid/releases/download/v0.8.2/libcpuid-0.8.2-windows-x86_64.zip)
packages and extract their static libraries to `source\cpuid`:

| Package | Library inside ZIP | Destination filename |
|---|---|---|
| x86 | `lib\Release\libcpuid.lib` | `libcpuid32.lib` |
| x64 | `lib\Release\libcpuid.lib` | `libcpuid64.lib` |
| x86 | `lib\Debug\libcpuid.lib` | `libcpuid32d.lib` |
| x64 | `lib\Debug\libcpuid.lib` | `libcpuid64d.lib` |

Release libraries use `/MT`; Debug libraries use `/MTd`. Do not select the
`ReleaseDLL` / `DebugDLL` import libraries. Matching public headers are already
under `source\cpuid`; their package locations are described below. All four
libraries are already present locally and ignored by Git.

### Outputs and command-line builds

Release outputs:

```text
msvc\bin\Win32\Release\AVSMeter.exe
msvc\bin\x64\Release\AVSMeter64.exe
```

Debug outputs use the corresponding `Debug` directory; intermediate files are
under `msvc\obj`. Release uses `/MT`, `/EHa`, and `/O2`; Debug uses `/MTd`,
`/EHa`, and `/Od`. Both use **Whole Program Optimization = No (`/GL-`)** and
**Link Time Code Generation = Default**. The linker automatically enables LTCG
for the Release library's own `/GL` objects, but AVSMeter is not compiled to
LTCG intermediate code.

From a VS2022/VS2026 Developer Command Prompt, at the repository root:

```bat
msbuild msvc\AVSMeter.slnx /m /p:Configuration=Release /p:Platform=Win32
msbuild msvc\AVSMeter.slnx /m /p:Configuration=Release /p:Platform=x64
msbuild msvc\AVSMeter.slnx /m /p:Configuration=Debug /p:Platform=x64
```

Use `Configuration=Debug` for development builds. The linker can warn about
missing libcpuid debugging information (LNK4099/LNK4204): the official binary
ZIPs contain no PDB files. This limits
libcpuid source-level debugging, not executable linking or operation.
The supplied x86 Debug library also requests Edit and Continue; LNK4075 notes
that this is ignored because incremental linking is disabled.

### Release package

`build_release.bat` (repository root) does the following:

- rebuilds Release x86 and x64 with MSBuild;
- cross-builds Windows ARM64 with llvm-mingw (`LLVM_MINGW_ROOT`, CMake, Ninja);
- cross-builds macOS arm64 and x86_64 and joins them into a universal binary (see [macOS](#macos));
- runs the characterization tests on the x86 and x64 exes;
- writes `build\release\<version>\` and `build\release\AVSMeter-<version>-<YYYYMMDD>.7z`,
  and for macOS `build\release\<version>-macOS\` and `AVSMeter-<version>-<YYYYMMDD>-macOS.tar.gz`.

The version comes from `VERSION_STR` in `source\version.h`. The archive contains
no source:

```text
x86\AVSMeter.exe
x64\AVSMeter64.exe
ARM64\AVSMeter64.exe      (llvm-mingw; for llvm-mingw built AviSynth+)
doc\AVSMeter.html, *.png, history.txt
CHANGELOG.md, LICENSE
```

`BUILD_MSVC=0`, `BUILD_ARM64=0`, `BUILD_MACOS=0` and `RUN_TESTS=0` skip a step; `VER`, `BUILD_DATE`
and `DEST_ROOT` can be overridden.

### Windows targeting

Both architectures target Windows 7 (`WINVER` / `_WIN32_WINNT = 0x0601`,
PE subsystem 6.01). XP is not supported. **Not yet tested on Windows 7.**

Build with the **v143 toolset, MSVC 14.44** (VS2022 17.14, also selectable in
VS2026); any 14.44 build number will do. It is the last toolset that targets
Windows 7. From **14.50** (VS2026, v145) the minimum target is Windows 10 /
Server 2016, and the STL calls Windows 8+ APIs such as
`GetSystemTimePreciseAsFileTime` and `WaitOnAddress` unconditionally
([STL #5432](https://github.com/microsoft/STL/pull/5432)). Static CRT linking
does not help: the OS API imports remain.

#### Runtime for AviSynth and plugins

AVSMeter links the CRT statically, but AviSynth and most plugins need the
Visual C++ Redistributable. On Windows 7 SP1 / Server 2008 R2 install:

- [KB2999226](https://support.microsoft.com/en-us/servicing/os/windows/2020/04/update-for-universal-c-runtime-in-windows)
  (Universal C Runtime);
- the **14.44** Redistributable (e.g. 14.44.35211.0) from the VS2022 17.14
  permalinks `https://aka.ms/vs/17/release/vc_redist.x86.exe` / `.x64.exe`,
  or the [abbodi1406 AIO v0.92.0](https://github.com/abbodi1406/vcredist/releases/tag/v0.92.0)
  package. The latest Redistributable (14.50+) does not run on Windows 7.

**Mutex crash:** since 14.40 (VS2022 17.10) `std::mutex` has a `constexpr`
constructor. A DLL built with 14.40 or newer crashes with an access violation
at its first mutex lock if the loaded `msvcp140.dll` is older than 14.40
([STL #4730](https://github.com/microsoft/STL/issues/4730)). An older DLL on a
newer runtime is fine. Either update the runtime (on Windows 7: the 14.44 one),
or rebuild the affected DLL (AviSynth or the plugin, not AVSMeter) with
`/D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR`, which makes it work with older
runtimes too.

To see which runtime is loaded, check the `msvcp140.dll` file version in
`System32` (x64 runtime on x64 Windows), `SysWOW64` (x86 runtime) and next to
the application: an app-local copy is not updated by the Redistributable
installer.

### libcpuid versions, headers, and binary packages

The latest original release's tagged snapshot contains **0.5.1** headers.
The current working tree's `source\cpuid` headers and notice have been updated
to **0.8.2**. All configurations use the downloaded 0.8.2 static libraries,
not Groucho2004's historical libraries.

Matching public headers are available in the
[versioned source directory](https://github.com/anrieff/libcpuid/tree/v0.8.2/libcpuid)
and inside the official [x86](https://github.com/anrieff/libcpuid/releases/download/v0.8.2/libcpuid-0.8.2-windows-ix86.zip)
and [x64](https://github.com/anrieff/libcpuid/releases/download/v0.8.2/libcpuid-0.8.2-windows-x86_64.zip)
binary ZIPs, under `windows-ix86\include` / `windows-x86_64\include`:
`libcpuid.h`, `libcpuid_constants.h`, and `libcpuid_types.h`. All three must be
updated together. Their contents were identical between architectures.

The binary packages' `lib\Release\libcpuid.lib` is a `/MT` static library;
`lib\ReleaseDLL\libcpuid.lib` is a DLL import library and is not interchangeable.
The downloaded static libraries are ignored local inputs at
`source\cpuid\libcpuid32.lib` / `libcpuid64.lib` for Release, and
`libcpuid32d.lib` / `libcpuid64d.lib` for Debug. The Release libraries link
successfully with
**v143 14.44 when AVSMeter uses `/GL-` and the linker setting is Default**.
The earlier `/GL` application builds failed with C1047/LNK1257 because their
LTCG intermediate code differed from the library's. Disabling `/GL` for the
application fixes that tested combination; it does not turn off LTCG inside
the prebuilt library or guarantee compatibility with arbitrary toolchains.

Never combine 0.8.2 libraries with 0.5.1 headers: `CPU_FLAGS_MAX` grew from 128 to
384, and raw-data structures grew too, risking memory corruption. For historical
reproduction instead, start with [libcpuid v0.5.1](https://github.com/anrieff/libcpuid/tree/v0.5.1)
and compare against the original bundled headers; the exact original library
revision was not established. Compiled libraries must not be committed.

### Historical compiler evidence

The supplied NMAKE files use Microsoft's `cl.exe`, `link.exe`, and `rc.exe`.
Static analysis of both original 3.0.9.0 executables found linker version
**10.0** and Rich-header tool records with build **40219**, pointing to
**Visual C++ 2010 SP1 / v100**. This is binary evidence, not a recovered build
log or proof of every linked object's origin. Version 1.21 reports linker 7.10,
consistent with Visual C++ .NET 2003.

VC6 references in old libcpuid filenames/header compatibility code do not
establish AVSMeter 3.0.9.0's compiler. VC++ 6.0 is not the indicated compiler
for that release.

MinGW is not a drop-in replacement. In addition to Windows and MSVC-specific
exception handling, AVSMeter calls the **AviSynth C++ API**; dynamically loading
the DLL does not remove calling-convention, object-layout, or C++ ABI requirements.
Alternative compilers need an explicitly validated combination of AVSMeter,
AviSynth, and dependency builds.

### AviSynth and GPU build inputs

Keep the supplied SDK under `source\avs_headers` for the initial baseline.
**The latest release does not need `avisynth.lib`:** it resolves AviSynth's
entry point dynamically. Some older historical releases did use import
libraries; that is not the latest build's requirement.

GPU-Z is a runtime companion only. Its shared-memory structures are already
declared in `source\GPUInfo.h`; no additional GPU headers or libraries need
to be placed in the tree.

### Historical NMAKE entry points

The original makefiles are retained unchanged and were not validated by the new
solution builds. They link libraries from `source\cpuid` rather than rebuilding
the dependency. With separately compatible inputs, their entry points run from
the **repository root**, not `source`:

```bat
rem In an x86 MSVC command prompt:
nmake /nologo /f source\AVSMeter32.mak

rem Separately, in an x64 MSVC command prompt:
nmake /nologo /f source\AVSMeter64.mak
```

Outputs are intended to be root `AVSMeter.exe` / `AVSMeter64.exe`, with objects
under `Intermediate32` / `Intermediate64`. The original x64 makefile names its
target `AVSMeter.exe` while the linker produces `AVSMeter64.exe`; this known
inconsistency must be corrected before relying on incremental builds. These
commands describe the supplied entry points, not successful builds.

## Building with CMake (Windows, Linux, macOS)

CMake 3.22 or later, C++17. Presets are in `CMakePresets.json`. On Linux
(Ubuntu) install `sudo apt install build-essential cmake ninja-build git`, plus
`clang` for the Clang preset:

```sh
# Linux (GCC or Clang, Ninja): build/linux-gcc/avsmeter
cmake --preset linux-gcc && cmake --build --preset linux-gcc
cmake --preset linux-clang && cmake --build --preset linux-clang
```

Cross builds for Linux aarch64 use the toolchain files in `cmake/toolchains`
(Ubuntu: `sudo apt install g++-aarch64-linux-gnu qemu-user`, plus `clang lld` for
the Clang variant):

```sh
cmake --preset linux-aarch64-gcc && cmake --build --preset linux-aarch64-gcc
cmake --preset linux-aarch64-clang && cmake --build --preset linux-aarch64-clang
# run on x86_64 with an aarch64 libavisynth.so:
qemu-aarch64 -L /usr/aarch64-linux-gnu -E LD_LIBRARY_PATH=<dir of libavisynth.so> build/linux-aarch64-gcc/avsmeter -avsinfo
```

```bat
rem Windows (Visual Studio 2026): build\vs64\Release\AVSMeter64.exe, build\vs32\Release\AVSMeter.exe
cmake --preset vs64 && cmake --build --preset vs64
cmake --preset vs32 && cmake --build --preset vs32
```

MSVC links the prebuilt libcpuid libraries from `source\cpuid`. Other compilers
download the libcpuid 0.8.2 release archive at configure time (network access) and
build it as a static library; `-DAVSMETER_SYSTEM_LIBCPUID=ON` uses the system's
libcpuid via pkg-config instead. Linux needs AviSynth+ (`libavisynth.so`) at run time.

`cmake --install <build dir>` installs `avsmeter` into `bin` and the documentation
into `share/doc/avsmeter` (`CHANGELOG.md`, `LICENSE`, and `doc/` with
`AVSMeter.html`, `history.txt` and the images, the layout of the release packages);
`-DCMAKE_INSTALL_DOCDIR=...` changes the folder. `cmake --build <build dir> --target
uninstall` removes them again.

Windows on ARM64 is cross-compiled on x64 Windows with
[llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (UCRT flavour, plus Ninja), not
MSVC: the AviSynth+ ARM64 build uses llvm-mingw, and AVSMeter talks to it through
the C++ interface, which needs the same C++ ABI. CMake stops if MSVC targets ARM64.
This build is untested on real hardware. libcpuid cannot identify ARM CPUs on
Windows, so the CPU name, core counts and instruction sets come from Windows
instead (no code name). A hardware fault prints a crash report and ends AVSMeter,
as on Linux, because MinGW cannot turn it into a C++ exception. For the same ABI
reason, `-avsinfo` reports C++ plugins built with MSVC as errors without loading
them; C-Interface plugins work whichever compiler built them.

```bat
rem Windows on ARM64: build\windows-arm64-mingw\AVSMeter64.exe
set LLVM_MINGW_ROOT=C:\llvm-mingw-20261020-ucrt-x86_64
cmake --preset windows-arm64-mingw && cmake --build --preset windows-arm64-mingw
```

On Linux the settings file is `avsmeter.ini`: next to the executable if one exists
there (portable use), otherwise `$XDG_CONFIG_HOME/avsmeter/avsmeter.ini`
(default `~/.config/avsmeter/`). If the INI file cannot be created, AVSMeter warns and
uses the defaults.

### Linux notes

- AviSynth+ is loaded as `libavisynth.so` through the normal library search
  (`LD_LIBRARY_PATH`, system paths); `AVSDLL` in the INI selects a specific file.
- `-avsinfo` reads plugin details from ELF headers: architecture, version from
  the `.so` name, dependencies. Plugins built for another CPU are named, not loaded.
- Memory usage is the resident set size (RSS) from `/proc/self/statm`; CPU usage
  comes from `/proc/self/stat` and `/proc/stat` in clock ticks (typically 10 ms),
  so values differ from Windows.
- `-gpu` on Linux: see [GPU sensors on Linux](#gpu-sensors-on-linux). On Windows,
  `-gpu=...` is ignored with a warning: GPU-Z reports the card selected in its window.
- A crash in a plugin prints a short signal report and exits with a nonzero code.

### GPU sensors on Linux

`-gpu` uses NVIDIA if usable, then AMD, then Intel; `-gpu=nvidia`, `-gpu=amd` and
`-gpu=intel` select the vendor, `-gpu=n` an NVIDIA GPU by index (NVML/nvidia-smi
order, which can differ from the CUDA device order). The libraries and files are
read at run time; there is no build dependency. GPUs are found in `/sys/class/drm`,
names come from `pci.ids`. The "Video card" line shows the PCI bus ID (and the
index for NVIDIA) to tell identical cards apart. With several GPUs a warning lists
the ones not measured; unsupported drivers (e.g. `radeon`, `nouveau`) are marked.

| | NVIDIA | AMD (`amdgpu`) | Intel (`i915`, `xe`) |
|---|---|---|---|
| Interface | NVML (`libnvidia-ml.so.1`, proprietary driver; also in WSL2) | sysfs, hwmon, DRM fdinfo | DRM fdinfo, hwmon, RAPL |
| GPU usage | whole GPU | whole GPU (`gpu_busy_percent`) | AVSMeter's own process only (`/proc/self/fdinfo`, kernel 5.19+); the system-wide i915/xe PMU needs `perf_event_paranoid` <= 0 |
| VPU usage | whole GPU, higher of NVENC and NVDEC | own process's decoder/encoder engines | own process's video engines |
| Memory | VRAM size and used | VRAM size and used (`mem_info_vram_*`) | iGPU: "shared (system memory)"; used: own process |
| Power | NVML | hwmon `power1_average` or `power1_input` | hwmon energy counter (discrete cards); iGPU: RAPL `uncore`, usually root-only, otherwise "n/a" |
| Versions | driver, CUDA (no OpenCL) | kernel driver/release | kernel driver/release |
| Status | tested (GTX 1660 Ti, WSL2) | experimental, untested on hardware | experimental, untested on hardware |

WSL2 passes all GPUs through `/dev/dxg` without DRM devices: only NVIDIA (NVML)
works there.

### macOS

A universal `avsmeter` (Apple silicon arm64, macOS 11+; Intel x86_64, macOS 10.15+), for
AviSynth+ 3.7.3 or later. It was tested on GitHub's macOS 15 runners (Apple silicon, Intel,
Rosetta 2) with the official AviSynth+ 3.7.3, 3.7.5 and 3.7.6 packages; see
[tests/macos](tests/macos/README.md). Example outputs are in [doc/examples](doc/examples).

- **Building on Windows (cross):** the same toolchain as the AviSynth+ macOS build:
  llvm-mingw's clang, Apple's `MacOSX.sdk` (from "Command Line Tools for Xcode"; Apple's
  licence keeps it out of any toolchain) and lld as `ld64.lld`. The paths are in
  `cmake/toolchains/clang-macos.cmake` (`LLVM_MINGW_ROOT`, `MACOS_SDK`, `MACOS_LD`; defaults
  under `C:\avsplus_build_deps`). `scripts/macos_universal.py` joins the two builds
  (llvm-mingw has no `lipo`):

  ```bat
  cmake --preset macos-arm64 && cmake --build --preset macos-arm64
  cmake --preset macos-x86_64 && cmake --build --preset macos-x86_64
  python -I scripts\macos_universal.py lipo build\avsmeter build\macos-arm64\avsmeter build\macos-x86_64\avsmeter
  ```

  `build_release.bat` does this too and writes `AVSMeter-<version>-<YYYYMMDD>-macOS.tar.gz`
  (a `.tar.gz`: it keeps the executable mode). lld signs the arm64 binary ad hoc, without which
  macOS refuses to run it.
- **Building on a Mac:** `cmake --preset macos && cmake --build --preset macos` (Apple clang,
  universal).
- **C++ runtime:** AVSMeter and AviSynth+ for macOS use the system's libc++. `-avsinfo` reports
  C++ plugins linked with GCC's libstdc++ (Homebrew GCC) as errors without loading them;
  C-Interface plugins work whichever compiler built them.
- **Loading:** `libavisynth.dylib` is searched in `DYLD_LIBRARY_PATH`, then
  `DYLD_FALLBACK_LIBRARY_PATH` or its default (`~/lib`, `/usr/local/lib`, `/usr/lib`), then
  `/opt/homebrew/lib`, and loaded by that full path. The AviSynth+ packages install into
  `/usr/local`. `-avsinfo` reads Mach-O headers, also universal files, and takes the version
  from the file name (`libavisynth.3.7.7.dylib`).
- **CPU:** on Apple silicon libcpuid cannot read the CPU registers, so the brand, the
  performance/efficiency core counts and the instruction sets come from `sysctl`. Intel Macs
  are identified by libcpuid.
- **Usage figures:** memory is the resident size and CPU usage comes from the Mach task and
  host statistics. `-gpu` is not supported on macOS.
- **The unsigned download:** a browser download is quarantined, and macOS then refuses to run
  the binary ("cannot be verified"). Run `xattr -d com.apple.quarantine avsmeter` once, or
  use "Open Anyway" in System Settings > Privacy & Security after the first attempt.
- The settings file is found as on Linux (`~/.config/avsmeter/avsmeter.ini`).

## Tests

`tests\run-characterization.ps1` (PowerShell 7) runs the executable on the
scripts in `tests\scripts` and compares normalized console output, logs, CSV and
INI files with `tests\golden`. It needs AviSynth+ installed; volatile values
(times, rates, memory) are masked.

```bat
pwsh -File tests\run-characterization.ps1
pwsh -File tests\run-characterization.ps1 -Exe msvc\bin\Win32\Release\AVSMeter.exe
pwsh -File tests\run-characterization.ps1 -Case audio_only -UpdateGolden
```

Do not run another AVSMeter instance at the same time. The runner currently
targets Windows; Linux builds are checked by hand.

## License

AVSMeter's project sources are licensed under **GPL-3.0-or-later**. See
[LICENSE](LICENSE) and the original source notices. Bundled third-party headers
and libcpuid notices retain their own licensing and interface exceptions.
