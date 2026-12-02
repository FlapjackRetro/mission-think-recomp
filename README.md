# Mission: T.H.I.N.K. for Windows

A static recompilation of The Learning Company's *Mission: T.H.I.N.K.* for
Windows. The build translates the original 32-bit executable to C with
pcrecomp and compiles it into `thinkrecomp.exe`. The host uses the original
game data and Smacker DLL from the Windows CD. The build embeds both sizes
of the retail executable's application icon in `thinkrecomp.exe`.

The recomp starts at **1x** (640×480). The **Window** menu offers **2x**
(1280×960), **3x** (1920×1440), and **4x** (2560×1920). If a preset is
larger than your desktop, part of the game extends off-screen. The menu
stays in reach so you can switch back. At each size, the 4:3 picture fills
the window and clicks track the image.
Testing with the version 1.0 Windows CD verified the title image and the
**New Player** and **Cancel** buttons on the sign-in screen at 1x and 2x.
A player completed the first strategy game without issues on the
earlier fullscreen build. A full playthrough remains unverified.
For the retail executable with browser help, see the
[compatibility patch](#compatibility-patch).

> **You need your own copy of the Windows CD.** Both builds use the original
> version 1.0 of `SSMWIN32.EXE`. The game files and the C generated from your
> copy stay on your machine.

## Build the recomp (Windows)

Use a Developer PowerShell for Visual Studio 2022 with the x86 C++ build
tools, a Windows SDK, CMake 3.26 or newer, Git, and Python 3.10 or newer.
Run these commands from the repository root with the extracted CD or
mounted disc available. The examples use `..\think-cd`.

1. Get the pinned pcrecomp checkout and install the disassembler in a local
   Python environment.

   ```powershell
   git clone --no-checkout https://github.com/sp00nznet/pcrecomp.git ..\pcrecomp
   git -C ..\pcrecomp checkout --detach d1790149efe5e0608374c0e65b78893d0f26d6cc
   py -3 -m venv build\venv
   .\build\venv\Scripts\python.exe -m pip install capstone==5.0.9
   ```

   An existing clean checkout at that revision also works. To use a checkout
   elsewhere, add `"-DPCRECOMP_DIR=C:\path\to\pcrecomp"` when configuring.

2. Configure for **Win32** and build. Replace the disc path if needed.

   ```powershell
   $python = (Resolve-Path .\build\venv\Scripts\python.exe).Path
   cmake -S . -B build -G "Visual Studio 17 2022" -A Win32 "-DPython3_EXECUTABLE=$python" "-DDISC_DIR=../think-cd"
   cmake --build build --config Release
   ```

   The build checks the retail executable's SHA-256, generates eight C
   source files and their dispatch table in `build\gen`, then stages the host
   and its game files in `build\run\Release`. The Windows host uses
   pcrecomp's `native32` runtime to call Windows APIs and the disc's Smacker DLL.

3. Verify startup, then run the host to continue beyond the checkpoint.

   ```powershell
   ctest --test-dir build -C Release --output-on-failure
   .\build\run\Release\thinkrecomp.exe
   ```

   On a true-color desktop, the game may ask whether to show its 256-color
   reminder again. Answer the prompt to continue to the splash and title.

### What the startup test verifies

The test traces the translated PE entry, the Borland array constructor,
`WinMain`, and both capacity checks. It stops when the game proceeds past
its 6,000,000-byte virtual-memory minimum and 10 MiB free-disk minimum.
The host caps large capacity reports at what the game's signed 32-bit
arithmetic can represent. The game still checks the actual amount when
memory or disk space is low.

To save the same trace beside the host, run the following command. Use
`--verify-startup` in place of `--verify-capacity` to stop earlier at
`WinMain`.

```powershell
.\build\run\Release\thinkrecomp.exe --verify-capacity --calltrace startup-trace.txt
```

## Compatibility patch

The patch build runs the retail Windows executable with selectable window
sizes, portable settings, and HTML help.

You'll need Python 3 with Pillow to build the game folder. From PowerShell in
the repository root, install Pillow with `py -3 -m pip install Pillow`.

1. Prepare an ISO image of your disc. If you already have an ISO, use its path
   in step 2. If you have the disc files in a folder such as `..\think-cd`,
   create the image from that folder. It should contain `SSMWIN32.EXE` and
   `DATA\` at the top level.

   ```powershell
   tar.exe -c --format iso9660 -f .\MISSION_CD.iso -C ..\think-cd .
   ```

2. Build a fresh game folder. This copies the Windows game files, patches the
   executable, and converts the three help books to HTML.

   ```powershell
   py -3 .\tools\build_game.py .\MISSION_CD.iso .\game
   ```

3. Launch the game and pick a window size.

   ```powershell
   .\game\Play.bat
   ```

For later sessions, double-click `Play.bat` in the game folder. The launcher
sets the working directory so the game can find its data and settings.

### Window size and help

The startup dialog offers 640×480 (the original resolution), 800×600,
1024×768, 1280×960, and 1600×1200. It remembers your last choice. To always
start at 1280×960, set these values in the game folder's `tlc.ini`:

```ini
[Display]
Width=1280
Ask=0
```

Set `Ask=1` to show the dialog again. In-game help opens the Contents page
of the relevant book. You can also open `mission.htm`, `twoplay.htm`, or
`credits.htm` directly from `game\DATA\WIN\`.

## Supported version

Both builds target `SSMWIN32.EXE` from the Windows CD, version 1.0
(1,617,607 bytes). To identify your copy, run
`Get-FileHash ..\think-cd\SSMWIN32.EXE` in PowerShell and compare the SHA-256
with the first row below. The patch builder prints both hashes.

| File | SHA-256 |
| --- | --- |
| Original executable | `5e6a08f7306e70d7fb9298bceed854382bcbae052548312d3375ef61791b52d1` |
| Patched executable | `fce713fa6d4a6dc798e9740a91234d172cb23e911b9321d372b09986889e0d17` |

## Compatibility patch testing

The patch build has been verified from the Windows CD files. Earlier Windows 11
testing confirmed that the splash screen, title card, and intro fill the
window at 1280×960 and that buttons respond to hover across the window.
A full playthrough is still unverified.

If the game asks for the CD, start it with `Play.bat`. If the prompt persists,
set `CDDrive` in the game folder's `SSMWINCD.INI` to the full path of the
copied `DATA` folder.

The original README is preserved in [the patch development notes](NOTES.md).
