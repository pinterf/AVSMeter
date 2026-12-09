# Changelog

Source, issues, updates: https://github.com/pinterf/AVSMeter

Maintained and further developed by Ferenc Pintér ([pinterf](https://github.com/pinterf));
originally written by Groucho2004.

Versions now have two parts (4.0, 4.1, ...). Releases up to 3.0.9.0 by
Groucho2004 are listed in the original [doc/history.txt](doc/history.txt).

## v4.2 (20261209)

### New

- AviSynth+ interface V15 headers: the 16 bit float (half precision) formats
  are shown by name in the clip info (`YUV420PH`, `YH`, `RGBPH`, `YUVA444PH`,
  `YAH`, ...) instead of "Unknown".
- `cmake --install` also installs the documentation (`share/doc/avsmeter`:
  `CHANGELOG.md`, `LICENSE`, `doc/AVSMeter.html`, `history.txt`, images), as
  laid out in the release packages.
- The documentation names the maintainer's GitHub page next to the project's.

### Fixes

- Linux on ARM: the physical core count comes from the kernel's lists of the
  CPUs sharing a core (`topology/thread_siblings_list`, as `lscpu`), no longer
  from the core numbers, which may restart on each die or cluster and then gave
  too few cores.

## v4.1 (20261203)

### New

- macOS build: a universal `avsmeter` (Apple silicon, macOS 11+; Intel, macOS
  10.15+) for AviSynth+ 3.7.3 and later. It is cross-compiled on Windows with
  llvm-mingw's clang and Apple's SDK (presets `macos-arm64`, `macos-x86_64`;
  `build_release.bat` writes a `-macOS.tar.gz`), or built on a Mac (preset
  `macos`). Tested on GitHub's macOS 15 runners (Apple silicon, Intel, Rosetta 2)
  with the official AviSynth+ 3.7.3, 3.7.5 and 3.7.6 packages
  (`tests/macos`). The binary is not signed: see the README for the quarantine.
  - `-avsinfo` reads Mach-O libraries, also universal ones, and reports C++ plugins
    built with GCC's libstdc++ as errors.
  - On Apple silicon the CPU brand, the core counts per performance level and the
    instruction sets come from `sysctl`.
  - `-gpu` is not supported on macOS.

- `-gpu` on Windows works without GPU-Z: when GPU-Z is not running, AVSMeter
  reads the GPU performance counters of Windows (as Task Manager; Windows 10
  1709+), for any GPU and also on Windows on ARM64. GPU usage is engine busy
  time, so it is usually higher than GPU-Z's GPU load; there is no power
  reading. `-gpu=nvidia|amd|intel|qualcomm|n` selects the GPU, `-gpu=gpuz`
  requires GPU-Z. The log names the sensor source ("GPU sensors").
- The memory line from GPU-Z's "Dynamic" reading is now labelled by source:
  "(Dynamic)" for GPU-Z, "(Shared)" for the Windows counters.

### Fixes

- Linux on ARM: the physical core count comes from the kernel's CPU topology.
  libcpuid reads it from MPIDR_EL1, which Linux hides from programs, so a
  Raspberry Pi 5 showed "1 physical cores / 4 logical cores" instead of 4 / 4.
- An unexpected exception is reported with its C++ type, not with an unrelated
  system error text.
- The log no longer copies a script's UTF-8 BOM into its [Script] section.
- `-avsinfo` lists an autoload folder only once. AviSynth+ (up to its 8b0088bb)
  repeats one when an `LD_LIBRARY_PATH` entry is the install's own `lib` folder.
- The library lines of the log keep a space after a long label
  ("libavisynth.dylib time stamp:").
- Linux on ARM was tested on real hardware (Raspberry Pi 5, Cortex-A76) for the
  first time; until now only under QEMU.
- Linux: AviSynth+ 3.7.7, whose core exports only the C API and
  `CreateScriptEnvironment` (`AVS_linkage` is hidden), was refused as "too
  old". The AviSynth 2.5/2.6 check by the `AVS_linkage` export is now
  Windows-only; on Linux the core must export `CreateScriptEnvironment`.
- An AviSynth+ core with the other C++ ABI (MSVC or MinGW) than AVSMeter is
  refused with an error instead of crashing in "Query Avisynth info", on every
  Windows architecture (the MinGW check was ARM64 only, the MSVC one missing).
  `-avsinfo` flags such C++ plugins in both directions.
- AviSynth+ UTF-8 support (`Import`, `LoadPlugin`, `ListAutoloadDirs` with
  `utf8=true`) is now detected from the function signatures, not from the
  version. Builds without a version resource (e.g. the official 3.7.6 ARM64
  package) now also get UTF-8 paths.
- The FFTW hint on Windows now names the right system folder for the
  architecture (x64: System32, x86: SysWOW64). On ARM64 it no longer points
  to fftw.org, which has x86/x64 binaries only.
- The OS line names ARM64 Windows "(ARM64)" instead of "(x64)", also for the
  x86 and x64 builds running emulated there.

## v4.0 (20261116)

First release of the continuation by Ferenc Pintér (pinterf), after 3.0.9.0
(2021).

### Compatibility changes

- Windows XP and Vista are no longer supported; Windows 7 is the minimum.
  libcpuid uses Windows 7 APIs since 0.6.0, and the last toolset that targets
  Windows 7 is MSVC 14.44. On XP use AVSMeter 3.0.9.0.
- INI, log, CSV and `avsinfo_<arch>.log` files are written in UTF-8 (no BOM).
  INI files in the ANSI code page are still read, but older AVSMeter versions
  misread non-ASCII paths in a file written by 4.0.

### New

- Linux (x86_64, aarch64) with AviSynth+ (`libavisynth.so`), Windows on ARM64
  (llvm-mingw build, untested on hardware).
- Audio benchmarking: `-audio`, `-av`, `-chunk`; speed relative to realtime,
  channel layout in the clip info.
- GPU sensors on Linux: NVIDIA through NVML; AMD (amdgpu) and Intel (i915, xe)
  experimental. `-gpu=sel` selects the GPU.
- ARM CPUs: features (NEON, SVE, SME, ...) and big.LITTLE core types.

### Improvements

- International text: command line, script paths, registry, plugin paths and
  messages are Unicode (UTF-8) throughout; non-ASCII script and plugin paths
  are passed to AviSynth+ with `utf8=true` (r2487+ / 3.7.6+).
- `-avsinfo` follows AviSynth+ plugin loading:
  - autoload directories in AviSynth+'s actual search order (`ListAutoloadDirs`);
  - plugins shadowed by an earlier one with the same name are marked;
  - a plugin that breaks autoloading no longer aborts the report;
  - the autoload runs once and is reported on its own; each plugin is then
    test-loaded alone (no autoload in the test environments), so a load error
    is reported against the plugin that caused it, and the test is faster;
  - C-Interface plugins classified by `avisynth_c_plugin_init` / `init2`;
  - plugins built for another CPU (e.g. ARM64 DLLs) are named, not loaded;
  - on ARM64, C++ plugins built by MSVC are flagged (ABI mismatch).
- Crash reports name the module that actually faulted, also when AviSynth
  rethrows a Prefetch worker's fault on the main thread; long module paths.
- OS detection: Windows 11 and Server 2016–2025 by build number, feature update
  and revision (e.g. "Windows 11 (x64) 26H2 (Build 26300.9974)"); Linux from
  `os-release`.
- The frame timer no longer pins the benchmark thread to CPU 0 (a workaround
  for unsynchronized TSCs on old hardware); timing uses a monotonic clock.
- libcpuid 0.8.2 (2026-09-13, was 0.5.1): current Intel and AMD CPUs.
- AviSynth+ headers updated to interface 14.1; older AviSynth versions still
  work. The interface version includes the bugfix level from V9 on (e.g. 14.1).
- `-hp` warns when the priority cannot be raised.
- An INI file that cannot be created is a warning; the defaults are used.

### Fixes

- GPU power consumption average was 0.5 W too high.
- Timing broke after 49.7 days of uptime (GetTickCount wrap).
- GPU-Z shared memory was not unmapped.
- Colorspace "n/a" was misaligned for clips without video.

### Build

- C++17, Visual Studio solution (v143) and CMake presets (MSVC, gcc, clang,
  llvm-mingw, aarch64 cross); characterization tests.
- Source history of all public releases since 1.21 imported to Git; see
  [doc/SOURCE-HISTORY.md](doc/SOURCE-HISTORY.md).

This version was developed with heavy AI assistance (Anthropic Claude Opus 5.5,
OpenAI GPT models, GitHub Copilot), directed, reviewed and tested by Ferenc
Pintér (pinterf).
