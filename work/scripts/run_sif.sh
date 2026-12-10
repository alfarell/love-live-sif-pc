#!/bin/sh
# Starts sif.exe for a test with the game folder already set, so the first-run "choose the game folder" dialog never
# appears. Usage (from the project root): sh work/scripts/run_sif.sh DATA_DIR [sif.exe arguments ...]
# DATA_DIR gets a settings.ini naming the dump (volume 0) if it has none. SIF_EXE picks another build (default Release);
# SIF_GAME another dump (default work/game/CUSA24620, see repository/docs/SETUP.md).
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd -W)"   # project root as a Windows path
GAME="${SIF_GAME:-$ROOT/work/game/CUSA24620}"
EXE="${SIF_EXE:-./work/build/release/sif.exe}"
DATA="$1"
shift
[ -n "$DATA" ] || { echo "usage: run_sif.sh DATA_DIR [args ...]" >&2; exit 2; }
mkdir -p "$DATA"
if [ ! -f "$DATA/settings.ini" ]; then
    printf '[audio]\nvolume = 0\n\n[game]\nfolder = "%s"\ndlc_folder = ""\n' "$GAME" > "$DATA/settings.ini"
fi
exec "$EXE" --data "$DATA" --game "$GAME" "$@"
