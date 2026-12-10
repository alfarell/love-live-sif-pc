# Setting up the project on a PC

This guide sets up the whole project folder on any PC. That includes the game and the reference material that the research, the tests and the helper scripts need. To only build and play the port, [BUILD.md](BUILD.md) and [PLAY.md](PLAY.md) are enough, and the dump can be anywhere.

The rule: **everything lives inside the project folder.** The game and the references go under `work/`, which git ignores. Scripts and docs name them by paths relative to the project folder, never by one PC's drive letters.

## 1. Get the code and the tools

1. Install the tools in BUILD.md's "What you need" table: Visual Studio 2026 with Clang, the Vulkan SDK, Git and Python 3.14.
2. Clone the project:

   ```powershell
   git clone https://github.com/alfarell/love-live-sif-pc.git
   ```

   The clone is the project folder. Every path below starts there.

## 2. The `work/` layout

```
work/
├── game/                      the game (your own copy; read-only)
│   ├── CUSA24620/             the game dump: eboot.bin, sce_sys, common, sound, live, ...
│   ├── DLC/                   the add-on PKGs (Love.Live.School.Idol.Festival-DLC-*.pkg)
│   ├── Extracted/             the add-ons unpacked, one folder per PKG (each with sce_sys)
│   ├── savedata/CUSA24620/    a save from the console (research only)
│   └── Love.Live.School.Idol.Festival-CUSA24620.v1.02.pkg   optional
├── ref/                       references (read-only)
│   ├── pt-pc-engine/          the P.T. PC port (git clone)
│   ├── pt-pc-game/CUSA01127/  your own P.T. dump (pt-pc's input)
│   └── shadPS4/               shadPS4 source, and its build in Build/x64-Clang-Release/shadps4.exe
├── scripts/                   helper scripts (the only committed part of work/)
└── build/, routes/, ...       made by the build and the tests
```

Only `work/game/CUSA24620` is needed to build, run the port and pass the tests. The rest serves research and shadPS4 comparisons.

## 3. Put the game in `work/game/`

Use only your own legally obtained copy of the game (CUSA24620, v1.02) and its add-ons. The project does not help to obtain dumps, keys or firmware.

| Folder | What it is | Needed for |
|---|---|---|
| `CUSA24620/` | The game dump: the folder with `eboot.bin`, `sce_sys`, `common`, `sound`, `live` and the other game folders | **Everything:** the port, the unit tests, the routes, shadPS4 runs |
| `DLC/` | The add-on PKG files | Research only (the port reads `Extracted/`) |
| `Extracted/` | The add-ons unpacked, one folder per PKG | The add-on costumes in the port. By default the port looks for `Extracted` and `DLC` next to `CUSA24620` (PLAY.md) |
| `savedata/` | A save copied from the console | Research only (save format) |
| the `.pkg` | The game's install package | Optional; nothing reads it |

Check that `work\game\CUSA24620\eboot.bin` exists.

## 4. Put the references in `work/ref/` (research and shadPS4 runs only)

```powershell
git clone https://github.com/LoreanXavier/pt-pc.git work\ref\pt-pc-engine
```

```powershell
git clone https://github.com/shadps4-emu/shadPS4.git work\ref\shadPS4
```

- **shadPS4's build:** open `work\ref\shadPS4` in Visual Studio 2026 and build the `x64-Clang-Release` configuration with the output folder `Build\x64-Clang-Release`. `work/scripts/shadpost.ps1` starts `work\ref\shadPS4\Build\x64-Clang-Release\shadps4.exe`.
- **Before the first shadPS4 run:** create `work\shadps4-run\user`. Without it, shadPS4 writes into your real `%APPDATA%\shadPS4`.
- **`work/ref/pt-pc-game/`:** your own P.T. dump, as `CUSA01127`, used only to compare against SIF.

shadPS4 is GPL-2.0. It stays in `work/ref/` as a reference, and none of its code goes into `repository/` (INSTRUCTIONS.md rule 7).

## 5. Moving from an older layout

Older notes and some analysis files name `D:\Games\PS4\Love Live School Idol Festival`, `D:\Games\PS4\PT` and `D:\Games\PS4\shadPS4`. To move those folders in, run these commands from the project folder. Change the source paths to wherever your copies are.

`robocopy /MOVE` deletes each source after copying it. Use `/E` without `/MOVE` to copy instead.

```powershell
robocopy "D:\Games\PS4\Love Live School Idol Festival" work\game /E /MOVE
```

```powershell
robocopy "D:\Games\PS4\PT\pt-pc-engine" work\ref\pt-pc-engine /E /MOVE
```

```powershell
robocopy "D:\Games\PS4\PT\pt-pc-game" work\ref\pt-pc-game /E /MOVE
```

```powershell
robocopy "D:\Games\PS4\shadPS4" work\ref\shadPS4 /E /MOVE
```

Moving shadPS4 makes its build folder's CMake cache point at the old path. Running the built `shadps4.exe` still works. To rebuild it, delete `work\ref\shadPS4\Build` and build again.

The emulator's own data in `work/shadps4-run/user` does not move.

## 6. Build and check

1. Build as in BUILD.md, or in a session run `work\scripts\build_debug.bat` and `work\scripts\build_release.bat` from `repository\` (both find Visual Studio themselves).
2. Check that the dump is found:

   ```powershell
   work\build\debug\sif_vfs_test.exe work\game\CUSA24620
   ```

3. Run the routes (`--game` defaults to `work\game\CUSA24620`):

   ```powershell
   py -3.14 -I repository/tools/routes.py --exe work\build\release\sif.exe
   ```

4. Start the port with the game folder already set: `sh work/scripts/run_sif.sh work/run`. Set `SIF_GAME` to use a dump somewhere else.

## 7. Keep the game out of git

`work/` is git-ignored except `work/scripts/`. Before every commit, run:

```powershell
py -3.14 -I repository/tools/no_assets_check.py . --all
```

It fails if game files or other proprietary material were staged.
