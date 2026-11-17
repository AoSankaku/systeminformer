# Building System Informer

General rule of thumb is to run `build_init.cmd` then `build_release.cmd` after cloning the repo.
After running `build_init.cmd` you generally don't need to run it again unless there are updates
to the tools or third party libraries. If you're having trouble, when in doubt, run
`build_init.cmd`. You may also build the solutions directly in Visual Studio.

For a Clang undefined behavior sanitizer build of the user-mode Debug targets, run
`build_ubsan.cmd` from this directory. It requires CMake, Ninja, and `clang-cl` in a
Visual Studio installation. The script configures and builds an isolated
`build-debug-ubsan-clang-msvc-64` tree, with binaries in `bin-cmake-ubsan`.
Pass `generate` or `build` to run only one step. Kernel targets are not part of
the CMake build. UBSan uses trap mode: a detected violation stops the process
without requiring the Clang UBSan reporting runtime.

## Errors, Problems, Gotchas

For a named portable build, set the main project's `TargetName` to
`sysinf-<branch-abbreviation>-<short-commit>` before linking, keeping the EXE
filename within 28 characters. Keep its import library named `SystemInformer.lib`
for the plugin build and rebuild all default plugins against that library. Plugins
import the main EXE by filename, so renaming an EXE after linking is insufficient.

Run `build/package_portable.ps1 -Configuration Debug` (or `Release`) from a Visual
Studio developer shell after building. It checks all 12 default plugins and their
imported EXE filename before copying the completed bundle and licenses into
`bin/distribution`. The branch abbreviation is the first word after `codex/`.
The bundle needs a shortcut in a shared executables folder because it includes
companion DLLs; do not copy its EXE there by itself.

Focused grouping regressions can be run from an x64 developer shell with
`python tools/tests/process-tree/test_grouping.py`. The `verify_live.c` test in
that directory additionally checks CPU and memory sorting in a task-owned hidden
instance, including a same-executable parent/child fixture. Use
`verify_live.exe --launch-hidden <EXE> <fixture-settings> --memory` to run it on a
private Windows desktop that is never displayed. The `--columns-set` and
`--columns-check` modes use the column editor's existing control APIs to check
visibility/order persistence across two launches with the same isolated settings
file. Neither the desktop nor any dialogs are switched to the input desktop.
Use a fresh copy of the EXE/plugins and name the settings file exactly
`<EXE-full-filename>.settings.xml` or `.settings.json` beside it. This enables
portable mode so UserNotes uses an empty fixture database rather than roaming
process policies. Do not copy user settings or plugin databases into the fixture.
The `--migrate-seed` mode saves a legacy-style layout with RAM hidden, plugin
columns and custom widths/sort. In the stopped fixture, reset
`ProcessTreeListRamColumnVersion` to `0`, then launch with `--migrate-check` to
verify the one-time insertion. `--migrate-hide` followed by `--migrate-hidden-check`
checks that later user choices are retained on restart.

This section contains common errors, problems, and gotchas when building System Informer.
If you're having trouble building then the information here is likely to resolve your problem.

### LINK : fatal error C1047 (thirdparty.lib)

TL;DR - run `build_thirdparty.cmd`

This error occurs because `thirdparty.lib` was built using a different compiler than the one
in the environment. To resolve this in your environment run `build_thirdparty.cmd`.

### Built plugins not loading with kernel driver enabled

It is possible to load built plugins with the driver enabled, but there is an intentional security
mitigation to protect the driver from abuse. Please refer to the
[kernel driver readme](../KSystemInformer/README.md) for more information. You may also disable
the advanced setting for image load denial, but access to the driver will be restricted with
unsigned plugins loaded.
