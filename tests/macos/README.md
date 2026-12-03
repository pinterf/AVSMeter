# One-off test of the macOS build on GitHub's macOS runners

AVSMeter for macOS is cross-compiled on Windows (see the README, section macOS). Before a release, run
the result once on real Macs: GitHub Actions runners, in a throwaway branch of
`pinterf/AVSMeter`. The same approach as AviSynth+'s `helper/macos_pkg_test`.

The branch `macos-test` holds only the test files: no history shared with `main` (an "orphan" commit).
GitHub runs the workflow that is on the pushed branch, so `main` is not touched.

## Steps

1. Build the release, or only its macOS part:

       set BUILD_MSVC=0 && set BUILD_ARM64=0 && set RUN_TESTS=0 && build_release.bat

2. Make the test repository (Git Bash):

       sh tests/macos/make_test_branch.sh build/release/AVSMeter-<ver>-<date>-macOS.tar.gz \
          <AviSynth+ build folder>/AviSynthPlus_<ver>_macOS_10.15+_universal.pkg

   Use an AviSynth+ package from a `build_release.bat` of AviSynth+ (its `current-dev-release` folder), or an
   official one. Packages per architecture (3.7.3: `_arm64.pkg` and `_x64.pkg`) are given both; each runner
   installs its own. `AVSMETER_MACOS_TEST_DIR` sets another folder for the test repository.
   The script creates a separate repository in `%TEMP%\avsmeter-macos-test` with one commit:
   `.github/workflows/avsmeter-macos-test.yml`, the two packages, `tests/scripts/*.avs` as `scripts/` and
   the source as it is now in `src/` (also uncommitted changes).
3. Push it (the script prints the command): `git -C <that folder> push https://github.com/pinterf/AVSMeter.git macos-test`.
   The **Actions** tab of the repository must be enabled.
4. Watch it in the Actions tab: two jobs, `macos-15` (Apple silicon) and `macos-15-intel` (Intel). The logs
   are kept as artifacts.
5. Afterwards delete the branch: `git push https://github.com/pinterf/AVSMeter.git --delete macos-test`,
   and the `%TEMP%\avsmeter-macos-test` folder.

## What the jobs check

* The binary: `lipo -info` (both halves), `codesign -dv` (the ad hoc signature), `otool -L` (only
  system libraries), the minimum macOS version, the executable mode from the `.tar.gz`.
* AviSynth+ installed with `sudo installer -pkg` into `/usr/local`.
* `-avsinfo -log`: the core found as `libavisynth.dylib`, its version, the plugins.
* Benchmarks with `tests/scripts`: video with `-log -csv`, `-audio`, `-av`, `-info`, `-range`; a script
  in a folder with non-ASCII characters.
* Syntax and runtime errors exit with an error (255), not a crash.
* The AviSynth error message reaches AVSMeter, and a small C++ host built on the runner catches the core's
  `IScriptEnvironment::NotFound` and `AvisynthError` by type. Both need an AviSynth+ from 5175cf45 or later
  (before it the core's type info was hidden and libc++ compares it by address); with older packages these
  steps fail but do not fail the job.
* `-gpu` says it is not supported on macOS.
* The crash report: a C plugin built on the runner (`libcrashtest.dylib`) writes to address 0; AVSMeter must
  print the report naming that library and exit with SIGSEGV/SIGBUS.
* On Apple silicon the x86_64 half under Rosetta 2 (allowed to fail: Rosetta may be missing).
* A native build from `src/` with Apple clang (preset `macos`), and a run of it.

Not checked: Gatekeeper and the quarantine of a browser download, GPU sensors.
