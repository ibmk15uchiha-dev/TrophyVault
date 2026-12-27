# TrophyVault Payload (`TrophyVault.elf`)

Native PS5 payload port of **TrophyVault** built with `ps5-payload-sdk`.

## Output

- **`../TrophyVault.elf`** — Send to a jailbroken PS5 payload loader (e.g. `elfldr` on port `9021`).

## Highlights

- **Embedded Web UI on port `8088`** — Opens automatically in the PS5 browser and is reachable on your LAN at `http://<PS5_IP>:8088/`.
- **Media Tab Shortcut (`TRVT00001`)** — Embeds a minimal stub `eboot.bin` (`app_eboot.h`) and registers a Media-tab tile (`applicationCategoryType: 65536`, `deeplinkUri: http://127.0.0.1:8088/`) via `libSceAppInstUtil`.
- **Real User Display Names & PSN Safety Detection** — Uses `libSceUserService` to resolve profile names and flag PSN-linked accounts (console-only unlocks when PSN trophies are present).
- **Game Covers, Trophy Icons, Multi-Language & Hidden Spoilers** — Served directly from `appmeta` and `TROPHY.UCP` via `/api/icon`.
- **Randomized & Custom Per-Trophy Dates** — Modal checkbox + date range on **Unlock all / Unlock selected**, plus inline **`Rand date`** buttons on every locked trophy row (Platinum always unlocked last).
- **Backup Snapshot Manager, USB & Transfer** — SHA-256 verification, protected `originals/`, game-named `before_<game>_<ts>` folders with `meta.json` + `GAME_INFO.txt`, USB `/mnt/usb0–7` export/import, download/inspect/upload `.DAT`, and **JSON / CSV** exports.
- **Gamepad & Diagnostics** — DualSense Web Gamepad navigation, running-game detection via `sysctl`, and live log viewer.

## Rebuild

```powershell
powershell -ExecutionPolicy Bypass -File ".\build.ps1"
```

## Regenerate Web UI Header

```powershell
python ".\gen_web_ui.py"
```

## Host Unit Tests

```powershell
gcc -O2 -Wall -Wextra test_core.c sha256.c json_util.c trophy_file.c catalog.c -o test_core.exe
.\test_core.exe
```

## License

GPL-3.0-or-later (see `../LICENSE`).
