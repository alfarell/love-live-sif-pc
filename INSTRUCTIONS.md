# Project Instructions: Love Live! SIF (PS4) PC Port

The one canonical set of instructions for anyone (person or agent) working in this folder. `CLAUDE.md` and `AGENTS.md` point here, and `README.md` is the short summary. Change rules here, not in those files.

## 1. Goal and approach

- **Goal:** a native PC version of the PS4 game **Love Live! School Idol Festival ~after school ACTIVITY~ Wai-Wai!Home Meeting!!** (CUSA24620). It reads the game's data from the user's own dump at run time.
- **The reference:** **pt-pc**, an existing PS4-to-PC port of the game "P.T.".
- **The approach** (decision record `plan/202610311813-port-approach-decision/`):
  - **A, a native rewrite like pt-pc:** our own engine and game code in `repository/`, with `eboot.bin` studied as the reference for the game's behaviour, not run;
  - the fallback is **C, a hybrid on shadPS4**.
- **Status and next steps:** the roadmap `plan/202610311831-sif-port-roadmap/202610311831-plan.md`.

## 2. Folders

Everything the project uses lives inside this folder (the project root, wherever it is cloned). The game and the references sit under `work/`, which git ignores, so nothing depends on one PC's drive letters. `repository/docs/SETUP.md` says how to set them up.

| Path (from the project root) | Role | Access |
|---|---|---|
| `.` (this folder) | Main project: instructions, analysis, plans, our code | Read/write |
| `work/game/` | Game assets: the game dump with `eboot.bin` under `CUSA24620`, the DLC folder `DLC`, extracted DLC under `Extracted`, `savedata`, and optionally the PKG `Love.Live.School.Idol.Festival-CUSA24620.v1.02.pkg` | **Read-only** |
| `work/ref/pt-pc-engine/` | Reference repository: the P.T. port to PC | **Read-only** |
| `work/ref/pt-pc-game/` | The user's own P.T. copy (pt-pc's input): PKG `PS4_P.T._Playable_Teaser_Silent_Hills_Demo_CUSA01127.pkg` and dump `CUSA01127` with `eboot.bin`. Used to compare against SIF and to check pt-pc's docs | **Read-only** |
| `work/ref/shadPS4/` | shadPS4 emulator source (GPL-2.0): the reference for PS4 system-library behaviour and NID names (`src/core/aerolib/aerolib.inl`) | **Read-only** |
| `work/ref/shadPS4/Build/x64-Clang-Release/shadps4.exe` | The user's own shadPS4 build (VS 2026), which renders the game's 3D models correctly. Used for every shadPS4 run (section 7) | **Read-only** (run only) |

Analysis and plan files written before 2026-12-10 name the old places: `D:\Games\PS4\Love Live School Idol Festival` is now `work/game`; `D:\Games\PS4\PT\*` and `D:\Games\PS4\shadPS4` are now under `work/ref`.

Inside the main folder:

| Folder | Content |
|---|---|
| `analysis/` | Findings: pt-pc, SIF (formats, eboot, behaviour), comparisons |
| `plan/` | Roadmap, milestone plans, decision records |
| `repository/` | Our code and tools (the git-tracked port). Its `README.md` maps the code; `docs/` holds `BUILD.md`, `PLAY.md`, `CHECKLIST.md` and the format specs |
| `work/` | Not committed: the game and references (`work/game/`, `work/ref/`), builds, extracted and derived files, test output. Only the helper scripts in `work/scripts/` are committed |

## 3. Rules

1. Never modify, move or delete files in `work/game/` or `work/ref/` (the game, pt-pc, the P.T. game folder, shadPS4). In the pt-pc and shadPS4 git checkouts use only read commands (`git --no-optional-locks` with `log`, `show`, `ls-files`).
2. **Evidence over assumption.** Read the actual files before drawing conclusions; use general PS4 knowledge only to decide where to look. Cite file paths (and the function or line where useful). Label guesses as guesses, and state blockers and open questions plainly.
3. Work on the files in place on the user's computer. Don't copy large binaries around.
4. Put findings in `analysis/`, plans and decisions in `plan/`, code and tools in `repository/`. Large derived or extracted files go in `work/`, never in `repository/` and never next to the originals.
5. Keep game-specific code apart from generic code (`engine/` for PS4 and PC things, `formats/` for SIF's file formats, `game/` for SIF's rules).
6. Ask before bulk extraction, anything that writes outside this folder, or installing heavy toolchains. Use paths relative to the project root in scripts and docs, never one PC's absolute paths.
7. **Legal:** no game assets, `eboot.bin`, keys or other proprietary material in the repository or any shared output; the port loads data from the user's own dump at run time. Work only with the user's own legally obtained dumps. No help obtaining or sharing pirated content, keys or firmware, and no circumventing online services, anti-cheat or licensing checks; online features stay offline. No shadPS4 (GPL) code in `repository/` while on approach A.

Prefer small tools that give reproducible output (for example a script that lists the eboot's imports) over one-off manual inspection, and keep them in `repository/tools/`.

## 4. `analysis/` and `plan/` naming

1. Every new analysis or plan topic gets its own folder.
2. Folder name: `<timestamp>-<topic>`, where the timestamp is `YYYYMMDDHHmm` in the user's local time (Asia/Jakarta) and the topic is lowercase kebab-case. Example: `202610311300-analyze-game`.
3. Inside the topic folder, each result is a markdown file named `<timestamp>-analysis.md` (in `analysis/`) or `<timestamp>-plan.md` (in `plan/`), timestamped when the file was created.
4. Follow-up work on the same topic goes in the same folder as a new timestamped file; earlier files are not overwritten. Start a new folder only for a new topic.
5. Get the real current time (for example with `date`) instead of guessing it.

```
analysis/
└── 202610311300-analyze-game/
    ├── 202610311300-analysis.md
    └── 202610311422-analysis.md
plan/
└── 202610311300-build-the-port-version/
    └── 202610311300-plan.md
```

## 5. Git commits

1. Commit only when the user asks.
2. Before every commit, run `py -3.14 -I repository/tools/no_assets_check.py . --all` (rule 7). Without `--all` it checks only the staged files.
3. One commit per topic or section (one analysis part, one tool set, one engine module, one plan step), not one commit for everything.
4. The message is a single line: no body, and no co-author or other trailer lines (no `Co-Authored-By`), even if a tool's default asks for one.

## 6. Building and testing

- **Building:** the user's steps are in `repository/docs/BUILD.md`. In sessions, `work/scripts/build_debug.bat` and `work/scripts/build_release.bat`, run from `repository/`.
- **Rebuild Release too.** The user tests `work/build/release/sif.exe`, so after code changes rebuild both builds before asking for a test. Each build logs to `<exe folder>/data/sif.log` unless `--data` is given.
- **Tests:**
  - **unit tests:** `work/build/debug/sif_*_test.exe work/game/CUSA24620`;
  - **routes:** scripted runs of the game, `py -3.14 -I repository/tools/routes.py --exe ... [--game ...] [--only ...] [--shots] --out ...` (`--game` defaults to `work/game/CUSA24620`). A hidden window does not draw, so use `--shots` when drawing matters.
- **The full suite** (all unit tests, and all routes in Debug and Release) runs once, at a plan's close step, not after every step. During steps, build both and run only the test or capture the change needs, and note in the step's analysis that the full suite is left for the close.
- **Always preset the game folder** for test runs, so the first-run folder dialog never appears. Use `sh work/scripts/run_sif.sh DATA_DIR [args]` (it uses `work/game/CUSA24620`); `routes.py` does this already.

## 7. shadPS4 runs (the reference for the game's real behaviour)

- **Approval:** each session needs the user's approval first.
- **How to run it:** use only the user's build (section 2), started through `work/scripts/shadpost.ps1`, with `work/shadps4-run` as the working folder.
  - `work/shadps4-run/user/` must exist first. Without it shadPS4 writes to the user's real `%APPDATA%\shadPS4` (their own config and saves).
  - The old `work/shadps4-build` draws the 3D models black, so don't use it.
- **The emulator's save:** back up `work/shadps4-run/user/home` before a run that changes the save, and restore it after.
- **While it runs:** send keys only to its window and take pictures only of its window. Ask the user to turn off the PC's other audio before audio sweeps.
- **Stopping it:** use `shadpost.ps1 stop`, never by killing processes.

## 8. Session workflow

1. At session start, read the roadmap and the newest files in `plan/` and `analysis/` (highest timestamps) for the current status.
2. Continue from the next unchecked item in the current plan. The user usually drives it step by step ("Commit, start W3").
3. After meaningful findings, update `analysis/` and `plan/` before ending.
4. A milestone is marked done in the roadmap only after the user has checked it with `repository/docs/CHECKLIST.md`.

## 9. Style

- Reply in the user's language (English or Indonesian). Write project docs in English unless asked otherwise.
- The user is a student: briefly explain reverse-engineering terms the first time they appear.
- Keep chat replies short: the conclusion and where the details are. Put the detail in files.

## 10. History: phases and stages

- **The phases** (done): (1) understand pt-pc, (2) analyze SIF, (3) gap analysis and plan, (4) implement milestone by milestone (ongoing).
- **Stages of done:**
  1. analysis complete;
  2. boot;
  3. first frames;
  4. playable (input, audio and files good enough to use the main screens);
  5. polish (stable, configurable, documented, so others can build and run it with their own dump).
- The analysis plan is `plan/202610311331-pt-pc-analysis-and-sif-port/`; the gap list is `analysis/202610311820-gap-analysis/`.
