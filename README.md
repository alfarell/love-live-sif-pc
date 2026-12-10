# Love Live! School Idol Festival (PS4): PC port

A reverse-engineering project that makes a native PC version of the PS4 game **Love Live! School Idol Festival ~after school ACTIVITY~ Wai-Wai!Home Meeting!!** (CUSA24620). The port is our own engine and game code, modeled on **pt-pc** (a PS4-to-PC port of "P.T."). It reads the game's data from your own dump at run time. No game files are included.

## Status

The game is playable: the boot flow and menus, song select, lives with notes, judgement, score, skills and the finale, results, member cards and skills, the 3D members in their rooms, events, medleys and more.

- Milestones up to M20 are done, with a few early follow-ups still open.
- M21 (voice and faces) is in its final user check.

The roadmap `plan/202610311831-sif-port-roadmap/202610311831-plan.md` has the details and what comes next.

## Try it

- [repository/docs/SETUP.md](repository/docs/SETUP.md): set up the whole project folder on a PC, including where the game and the references go (`work/game/`, `work/ref/`).
- [repository/docs/BUILD.md](repository/docs/BUILD.md): build `sif.exe` on Windows.
- [repository/docs/PLAY.md](repository/docs/PLAY.md): what you need (your own CUSA24620 dump), controls, settings, the command line, and what is not built yet.

## Where things are

| Folder | Content |
|---|---|
| `repository/` | The port's code, tools and docs ([repository/README.md](repository/README.md)) |
| `analysis/` | Findings: how pt-pc works, the game's formats and behaviour, comparisons |
| `plan/` | Roadmap, milestone plans, decisions |
| `work/` | Not committed: the game (`work/game/`), the references (`work/ref/`), local builds and extracted data. Only `work/scripts/` is committed |

## Documents

- [INSTRUCTIONS.md](INSTRUCTIONS.md): the full project instructions, the one canonical source. It covers the folders, rules, naming, commits, testing and workflow.
- [CLAUDE.md](CLAUDE.md) and [AGENTS.md](AGENTS.md): entry points for AI agents; both lead to `INSTRUCTIONS.md`.

## Legal

The project's own code is MIT-licensed (`repository/LICENSE`). It contains no game assets, `eboot.bin` or keys. It is for use with your own legally obtained dump, and the game's online features stay offline.
