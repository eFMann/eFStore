# eFStore

A native PS4 homebrew app for browsing a theme catalog directly on your console, built with the [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) and SDL2.

> **Status:** UI preview. Browsing and previews work; downloading and installing are not implemented yet.

## Building (Windows)

### Requirements
- [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) with the `OO_PS4_TOOLCHAIN` environment variable set
- [LLVM / Clang](https://github.com/llvm/llvm-project/releases)
- [.NET Core 3.1 runtime](https://dotnet.microsoft.com/download/dotnet/3.1) (used by OpenOrbis's PKG tool)
- Visual Studio 2022

### Steps
1. `git clone https://github.com/eFMann/eFStore.git`
2. Open `eFStore.sln`
3. Select **Debug / x64** and build (Ctrl + Shift + B)
4. Install the generated `.pkg` from the repo root on a jailbroken PS4

## Project structure

```
eFStore/
├── eFStore.sln
├── src/            Source code, build.bat, Visual Studio project
├── assets/fonts/   Fonts bundled into the PKG
├── sce_sys/        App icon and metadata
└── sce_module/     System modules bundled into the PKG
```

## Controls

| Button | Action |
|---|---|
| D-pad | Move around the grid (hold to scroll) |
| L1 / R1 | Previous / next page |
| Cross | Open a theme / select |
| Circle | Back |

## Configuration

The catalog address is `CATALOG_URL` in `src/catalog.h`.

## Credits
- [OpenOrbis](https://github.com/OpenOrbis) – PS4 toolchain and samples
- [SDL2](https://www.libsdl.org/), [FreeType](https://freetype.org/), [stb_image](https://github.com/nothings/stb), [cJSON](https://github.com/DaveGamble/cJSON)
- [Noto Sans JP](https://fonts.google.com/noto/specimen/Noto+Sans+JP) – SIL Open Font License