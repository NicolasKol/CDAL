# {{NAME}}

A BSX plugin for Crimson Desert, built on [CDAL](https://github.com/cdal-dev/CDAL).

**Requires CDAL 0.8 or later and BSX 0.4 (API 3 or later).** Players install CDAL and BSX once from the CDAL releases page.

## Build

1. Install Visual Studio 2022 with "Desktop development with C++", and CMake.
2. Unzip `CDAL-SDK-<version>.zip` somewhere, for example `C:\CDAL-SDK`.
3. In this folder:
   ```
   cmake -S . -B build -A x64 -DCDAL_SDK="C:\CDAL-SDK"
   cmake --build build --config Release
   ```
4. Copy `build\Release\{{TARGET}}.dll` into the game's `bin64\BSX\plugins` folder.

## Test

Start the game. `bin64\BSX\bsx.log` says whether BSX loaded the plugin, or which CDAL ID it is missing.
