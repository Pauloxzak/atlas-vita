# Atlas Vita

Atlas Vita is a PS Vita homebrew app based on TropHAXSE. It discovers game sets from the Vita's local trophy data and configuration files, then reads trophy names, grades, and earned state through the Vita Trophy API after preparing the selected context. The game and trophy lists both use the same eight-row pagination and Atlas dashboard styling. Japanese names use the system font fallback; other interface text uses the bundled Noto Sans font. Timestamp editing and bulk/pattern actions are not exposed in the first pass.

## Build prerequisites

- VitaSDK with `vita.cmake`, `vita2d`, and taiHEN development libraries
- CMake and an ARM Vita compiler toolchain
- A supported homebrew-enabled PS Vita for runtime validation

Build in PowerShell after installing VitaSDK, CMake, Ninja, GNU Make, and Git for Windows:

```sh
./scripts/build.ps1
```

The script configures the Vita cross-compiler and works around the upstream VitaSDK stub generator's expectation of a POSIX shell. The VPK is produced at `build/app/AtlasVita.vpk`.

## Project map

- `app/src/main.c`: Atlas-branded menu and UI flow
- `app/src/trophy.c`: local trophy-set discovery and Trophy API operations
- `app/assets/fonts/`: bundled Noto Sans UI font and OFL license
- `user/` and `kernel/`: inherited support modules required by the existing flow
- `app/sce_sys/`: LiveArea assets and package metadata

The kernel component uses firmware-specific internal offsets and privileged interfaces inherited from the upstream project. Compatibility and runtime behavior have not yet been validated for this Atlas package.

## Attribution and license

This project is derived from TropHAXSE by SilicaAndPina and contributors. The upstream source is licensed under GNU GPL version 3; see `LICENSE`. Preserve the license and source attribution in redistributed derivatives, and provide the corresponding source under the GPLv3 terms.
