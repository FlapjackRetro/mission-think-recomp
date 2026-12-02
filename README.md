# Mission: T.H.I.N.K. for Windows

A static recompilation of The Learning Company's *Mission: T.H.I.N.K.* for Windows.
The build uses pcrecomp to translate the original 32-bit game executable into C,
then compiles it into `thinkrecomp.exe`. The host runs the translated code with
pcrecomp's `native32` runtime, uses the CD's game data and Smacker DLL, and
embeds the original application icons.

**Already built it?** Double-click `build\run\Release\thinkrecomp.exe`, or run
the following from the repository root. Keep the executable with the other files
in its Release folder.

```powershell
.\build\run\Release\thinkrecomp.exe
```

## What you need

- Your own **version 1.0 Windows CD**, mounted or extracted. Point the build at
  the folder containing `SSMWIN32.EXE`, `SMACKW32.DLL`, `MISSION.DAT`,
  `LICENSE.TXT`, and the complete `DATA\` directory. The examples use a folder
  named `think-cd` next to the repository.
- **Visual Studio 2022 or Build Tools 2022** with the **Desktop development with C++**
  workload, MSVC x86 build tools, and a Windows SDK with the resource compiler.
- **CMake 3.26 or newer**, Git, and Python 3.10 or newer with pip. Run the setup
  commands in **Developer PowerShell for VS 2022** with `cmake`, `ctest`, and
  `git` on your path. The examples use the Windows Python launcher (`py -3`).

## Build from source

1. Clone the project and enter its folder. If you already have the repository,
   open Developer PowerShell in its root and continue with step 2.

   ```powershell
   git clone https://github.com/FlapjackRetro/mission-think-recomp.git
   cd mission-think-recomp
   ```

2. Get the pcrecomp revision the build expects. You can reuse an existing
   checkout at this commit.

   ```powershell
   git clone --no-checkout https://github.com/sp00nznet/pcrecomp.git ..\pcrecomp
   git -C ..\pcrecomp checkout --detach d1790149efe5e0608374c0e65b78893d0f26d6cc
   ```

3. Install the disassembler in a local Python environment. Use the same
   interpreter for CMake so the build can find Capstone.

   ```powershell
   py -3 -m venv build\venv
   $python = (Resolve-Path .\build\venv\Scripts\python.exe).Path
   & $python -m pip install capstone==5.0.9
   ```

4. Configure a **Win32** build and compile the Release version. Set `$disc`
   to the root of your CD or extracted folder. For example, use `'D:/'` for
   a CD mounted as drive D. If pcrecomp is elsewhere, add
   `"-DPCRECOMP_DIR=C:/path/to/pcrecomp"` to the configure command.

   ```powershell
   $disc = (Resolve-Path ..\think-cd).Path
   cmake -S . -B build -G "Visual Studio 17 2022" -A Win32 "-DPython3_EXECUTABLE=$python" "-DDISC_DIR=$disc"
   cmake --build build --config Release
   ```

   The build checks the retail executable and toolchain pins, generates the C
   sources in `build\gen`, and puts the playable folder in `build\run\Release`.
   To rebuild after pulling changes, close the game and rerun the build command.

5. Run the startup test, then start the game.

   ```powershell
   ctest --test-dir build -C Release --output-on-failure
   .\build\run\Release\thinkrecomp.exe
   ```

   The test exits after the translated startup code passes the game's memory
   and free-disk checks. Launching the executable without flags continues into
   the game. If the game asks whether to show its 256-color reminder again,
   answer the dialog to continue to the title screen.

## Window controls and saves

Drag the title bar to move the window. Use the **Window** menu to change the
size of the 4:3 play area. The game starts at **1x** each time.

| Window menu | Play area |
| --- | --- |
| 1x | 640×480 |
| 2x | 1280×960 |
| 3x | 1920×1440 |
| 4x | 2560×1920 |

The picture fills the play area, and mouse coordinates scale with it. You can
select 3x and 4x even if part of the image extends off-screen. The Window
menu stays in reach so you can switch back.

Progress is stored in `build\run\Release\MISSION.DAT`. Rebuilding preserves
that file. Back it up before deleting the build directory or replacing the
playable folder.

## Supported disc and verification

The supported `SSMWIN32.EXE` is **1,617,607 bytes** with SHA-256
`5e6a08f7306e70d7fb9298bceed854382bcbae052548312d3375ef61791b52d1`.
If the build rejects your copy, check the executable on the original disc.

```powershell
Get-FileHash -Algorithm SHA256 (Join-Path $disc 'SSMWIN32.EXE')
```

To record the translated calls through the capacity checks, close the game
and run the command below. It writes `startup-trace.txt` beside
`thinkrecomp.exe`. Use `--verify-startup` in place of `--verify-capacity`
to stop earlier at `WinMain`.

```powershell
.\build\run\Release\thinkrecomp.exe --verify-capacity --calltrace startup-trace.txt
```

Windows CD testing verified the title screen, moving the window at 1x through
4x, and clicking the **New Player** and **Cancel** sign-in controls at 1x and
2x. A player completed the first strategy game on the earlier fullscreen
build. A full playthrough remains unverified.

## Compatibility patch

The project also includes a patch for the retail `SSMWIN32.EXE` with a startup
size picker and browser-based help. To build and launch that version, follow
the [compatibility patch guide](docs/compatibility-patch.md). The original
README is preserved in the [archived patch development notes](NOTES.md).
