# Compatibility patch for the Windows CD

This build patches the retail `SSMWIN32.EXE`, copies its Windows game data
into a playable folder, and converts the original WinHelp books to HTML. For
the static recompilation and its in-game Window menu, use the
[recomp setup instructions](../README.md#build-from-source).

## Build and launch

1. From the repository root, create a Python environment and install Pillow.
   You can skip the first command if you already created `build\venv` for the
   recomp.

   ```powershell
   py -3 -m venv build\venv
   $python = (Resolve-Path .\build\venv\Scripts\python.exe).Path
   & $python -m pip install Pillow
   ```

2. Use an ISO image of your own version 1.0 Windows CD. If you have a mounted
   CD or an extracted folder, you can create the ISO with Windows `tar.exe`.
   The command below places the contents of `..\think-cd` at the ISO root.
   If you already have an ISO, supply its path in step 3.

   ```powershell
   tar.exe -c --format iso9660 -f .\MISSION_CD.iso -C ..\think-cd .
   ```

3. Build into a **fresh output folder**. The builder copies the disc's
   `MISSION.DAT` and configuration files into the destination on each run.
   To keep an existing installation and its saves, choose a new destination.

   ```powershell
   & $python .\tools\build_game.py .\MISSION_CD.iso .\game
   ```

4. Launch the game with the batch file. For later sessions, double-click
   `Play.bat` in the game folder. It sets the working directory for the
   portable settings and game data.

   ```powershell
   .\game\Play.bat
   ```

## Window size, help, and disc detection

The startup dialog offers 640×480, 800×600, 1024×768, 1280×960, and 1600×1200.
It remembers your last choice. To start at 1280×960 and skip the picker, set
the following in `game\tlc.ini`. Set `Ask=1` to show the picker again.

```ini
[Display]
Width=1280
Ask=0
```

In-game help opens the Contents page of the relevant book in your browser.
You can also open `mission.htm`, `twoplay.htm`, or `credits.htm` from
`game\DATA\WIN\`.

If the game asks for the CD, start it with `Play.bat`. If the prompt persists,
set `CDDrive` in `game\SSMWINCD.INI` to the full path of the copied
`game\DATA` directory.

## Verification

The builder prints both executable hashes. For the
[supported original](../README.md#supported-disc-and-verification), the patched
`SSMWIN32.EXE` has SHA-256
`fce713fa6d4a6dc798e9740a91234d172cb23e911b9321d372b09986889e0d17`.
Windows 11 testing reached the splash, title card, and intro at 1280×960 and
verified button hover across the play area.
