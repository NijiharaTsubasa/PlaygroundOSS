# PlaygroundOSS

An unofficial fork of [KLab's PlaygroundOSS](https://github.com/KLab/PlaygroundOSS) that aims to restore the engine used by Love Live! School Idol Festival (SIF) 9.11.

The engine itself should work out of the box. You'll need to provide the game files and a compatible server yourself.

While the primary goal is to restore the engine used by SIF 9.11, Playground remains a general-purpose 2D game engine.

## Server Configuration

The engine uses the NPPS4 public key by default. If your server uses a different key, update `RSAKEY` under `__NPPS` in `Engine/include/CommonDefine.h` **before building**.

The game's Lua scripts read the server address from `config/server_info.json`. The address is not hardcoded in the engine, so changing it does not require a rebuild.

## Building on Windows

The tested configuration is Visual Studio 2019 with the MSVC v142 toolset and `Debug | Win32` (x86). The renderer requires OpenGL 2.1 and GLSL 1.20.

1. Open [OSSGameLibraryWin32.sln](Engine/porting/Win32/OSSGameLibraryWin32.sln) in Visual Studio.
2. Select **Debug** and **Win32**, then build the solution.
3. Find `SampleProject.exe` in `Engine/porting/Win32/Output/Debug/`.

## Running on Windows

**Explicitly specify both the `install` and `external` directories** when launching `SampleProject.exe`. For example, from the directory containing the executable, run:

```powershell
.\SampleProject.exe -i "D:\SIF\install" -e "D:\SIF\external" -w 1420 -h 800
```

Replace the example paths with your own. If you launch from Visual Studio, put the arguments starting with `-i` in **SampleProject → Properties → Debugging → Command Arguments**.

| Argument | Description |
| --- | --- |
| `-i <path>` | Path to the game's `install` directory. |
| `-e <path>` | Path to the game's writable `external` directory. |
| `-w <pixels>` | Window width (default: `1024`). |
| `-h <pixels>` | Window height (default: `768`). |
| `-fullscreen` | Run in borderless fullscreen at the screen resolution. |
| `-fullscreen-top` | Run in borderless fullscreen and keep the window on top. |

Use at most one fullscreen flag and place it **last**. The current argument parser skips the argument immediately following either flag.

## Current Status

Most features currently supported by NPPS4 have been tested and appear to work correctly.

This project aims to restore the functionality and behavior of the SIF 9.11 engine as faithfully as possible. It does **not** aim to reproduce the original `libGame.so` byte for byte. Bugs in the original engine will not be preserved unless required for compatibility.

Development currently focuses on Windows. Android and iOS support is planned, but the code is not guaranteed to compile or run on either platform yet.

## Future Plans

- Restore the remaining engine APIs, ~~including those not currently used by SIF.~~ Postponed due to the large number of them.
- Improve the user experience of the Windows port.
- Work on the Android port once the Windows version is stable.
- Update the documentation to reflect the latest engine APIs.
- Reimplement Toboggan, the original TEXB/FLSH packer and UI editor (possibly as a separate project).

Contributions to the Android, iOS and macOS ports are welcome.

The developer has no prior experience with mobile development, so any help with the Android port would be appreciated.

The iOS and macOS ports will depend on community contributions, as the developer has no Apple hardware to build or debug them.

---

The following is the original README from KLab's PlaygroundOSS repository.

# Playground OSS

This is the 'Playground' game engine and is released in open source under Apache License v2.0.

 * All the needed documentation is in the /Doc folder.
 * Source code are under the /Engine folder.
 * Tool to compile a sample project is under /Tools folder.
 * Sample showing the scripting APIs are available under the /Tutorial folder.

Other folders (CSharpVersion, SampleProject) are more related to prototype features or detailed implementations.

To get started, please read the /Doc/Project.md

The dev team.

## Build Status
[![Build Status](https://travis-ci.org/KLab/PlaygroundOSS.png?branch=master)](https://travis-ci.org/KLab/PlaygroundOSS)


## LICENSE
'Playground OSS' is released under Apache Software License, Version 2.0 (Apache 2.0). Please refer http://www.apache.org/licenses/LICENSE-2.0 file for detail.


---------------------------------------------------------------------------
