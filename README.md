# TrophyVault — PS5 Trophy Studio (v3.6)

TrophyVault lets you inspect, back up, restore, export, and unlock PS5 (`trophy2`) trophies stored on your own jailbroken PS5 console — available as both a **Windows desktop app (`TrophyVault 3.6.exe`)** and a **native PS5 payload (`TrophyVault.elf`)**.

> **Safety Notice:** For users with trophies already synced on PSN, new unlocks are marked **console-only** (not queued for PSN). Originals are automatically saved before any edit (`Documents\PS5 Trophy Backups\originals` on Windows, `/data/ps5_trophy_unlocker_backups/originals` on PS5). Always close the game completely before modifying its trophy file, and restore originals before going online.

## Features

- **Real PS5 User Display Names & PSN Safety Detection** — Resolves profile display names (not just hex IDs), highlights the active console user, and warns when a profile has PSN trophies or an NP account.
- **Real Game Cover Art & Trophy Icons** — Loads `icon0.png` and individual trophy PNG icons directly from `TROPHY.UCP` / `appmeta`, with grade-colored fallback badges.
- **Multi-Language Trophy Metadata & Hidden Spoilers** — Switch dynamically between all languages available inside `TROPHY.UCP`, and toggle/reveal hidden trophy descriptions.
- **Trophy Level & Stats Bar** — Live Platinum / Gold / Silver / Bronze counts, overall completion %, and calculated PS5 Trophy Level.
- **Randomized & Custom Per-Trophy Unlock Dates** —
  - Check **Randomize unlock dates** (with `From:` / `To:` range) when clicking **Unlock all** or **Unlock selected**. Non-platinum trophies receive shuffled chronological dates; Platinum is always unlocked last.
  - Set or randomize dates **per trophy** (right-click context menu on Windows, inline `Rand date` button on every locked row in the PS5 Web UI).
- **Backup Snapshot Manager & Integrity Checks** — Protected `originals/`, game-named `before_<game>_<timestamp>` snapshots with `meta.json` + `GAME_INFO.txt`, SHA-256 verification, USB export/import (`/mnt/usb0–7`), download/inspect/upload `.DAT`, and **JSON / CSV** trophy report exports.
- **Full `TRPTITLE.DAT` Safety Verification** — Validates shape, SHA-256 block checksums, record layouts, and group masks before writing; re-parses and verifies byte-for-byte readback with automatic rollback on failure.
- **Media Tab Shortcut (`TrophyVault.elf`)** — Embeds a minimal stub `eboot.bin` and registers a **TrophyVault** tile (`TRVT00001`, `applicationCategoryType: 65536`) on the PS5 **Media** screen via `libSceAppInstUtil`, launching the embedded Web UI on port `8088`.
- **Search, Sort, Filter & Controller Navigation** — Filter by status, grade, and DLC group; sort by name, %, earned count, or backups; full DualSense/Gamepad navigation in the Web UI.

## Repository Layout

```text
TrophyVault/
├── Program.cs, Console.cs, Dialogs.cs, Ftp.cs, TrophyFile.cs, Backups.cs, Info.cs
├── TrophyVault.csproj       # .NET Framework 4.8 Windows Forms project
├── viewer.ico               # Application icon
├── ps5-payload/             # Native PS5 payload (ELF) source + build script
│   ├── build.ps1            # Builds ../TrophyVault.elf via ps5-payload-sdk
│   ├── test_core.c          # Host unit tests (SHA-256, JSON, UCP, TRPTITLE.DAT, random dates)
│   ├── gen_web_ui.py        # Generates web_ui.h from embedded HTML/CSS/JS
│   ├── gen_icon.py          # Icon helper
│   ├── app_eboot.h          # Embedded stub eboot.bin for Media tab tile
│   └── *.c / *.h            # C payload source
├── LICENSE                  # GPL-3.0-or-later
└── README.md
```

*(Pre-built binaries are not committed to Git history — upload `TrophyVault 3.6.exe` and `TrophyVault.elf` to **GitHub Releases**.)*

## Building

### Windows Desktop App (`.exe`)

Using the built-in .NET Framework 4.8 compiler (`csc.exe`, C# 5):

```powershell
C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe `
  /nologo /target:winexe /optimize+ /warn:3 /win32icon:viewer.ico `
  /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Web.Extensions.dll `
  /out:"TrophyVault 3.6.exe" `
  Program.cs Console.cs Ftp.cs TrophyFile.cs Backups.cs Dialogs.cs Info.cs
```

Or open `TrophyVault.csproj` in Visual Studio (.NET desktop development workload).

### Native PS5 Payload (`.elf`)

Requires `PS5_PAYLOAD_SDK` (with `clang` and `win\prospero-lld.exe`):

```powershell
powershell -ExecutionPolicy Bypass -File ".\ps5-payload\build.ps1"
```

### Host Unit Tests

```powershell
Set-Location ".\ps5-payload"
gcc -O2 -Wall -Wextra test_core.c sha256.c json_util.c trophy_file.c catalog.c -o test_core.exe
.\test_core.exe
```

## Push to GitHub

1. Create a new empty repository named **`TrophyVault`** at https://github.com/ibmk15uchiha-dev?tab=repositories.
2. From this folder, run:

```powershell
git remote add origin https://github.com/ibmk15uchiha-dev/TrophyVault.git
git push -u origin main
```

3. Optionally create a GitHub Release (`v3.6`) and attach `release\TrophyVault 3.6.exe` and `release\TrophyVault.elf`.

## License & Attribution

Licensed under **GPL-3.0-or-later** (see [LICENSE](LICENSE)).  
The `TRPTITLE.DAT` file layout is based on [Trophy Manager](https://github.com/kauansilvalopes/trophy) by Kauan Silva Lopes (GPL-3.0-or-later).
