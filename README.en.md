# SourceSystem

[![Source2Mod](https://img.shields.io/badge/Source2Mod-C%2B%2B20-blue.svg)](https://github.com/Source2Mod/source2mod-sdk)
[![Language](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](https://en.cppreference.com/w/cpp/20)
[![Game](https://img.shields.io/badge/CS2-Dedicated%20Server-orange.svg)](https://www.counter-strike.net/)
[![GitHub](https://img.shields.io/badge/GitHub-surfevo%2Fsourcesystem-181717.svg?logo=github)](https://github.com/surfevo/sourcesystem)

[Türkçe](README.md) | **English**

Map-aware **Counter-Strike 2 / Source2Mod (C++20)** plugin for weapon rules, VData & damage overrides, spawn loadouts, utility mechanics, parachute, anti-spam/ground cleaner, and interactive weapon & admin menus.

> **AI-Assisted Development Note:** This plugin was developed with AI assistance (LLMs used for architecture, C++20 implementation, unit test scaffolding, and documentation), then tested and refined in-game.

---

## Screenshots & Media

> Replace the placeholder image paths below by placing your screenshots inside `docs/images/` (or paste GitHub issue/PR image URLs directly).

| Weapon Menu (Panorama HUD) | Admin Menu & Live Presets |
| :---: | :---: |
| ![SourceSystem Weapon Menu](docs/images/sourcesystem-weapon-menu.png) | ![SourceSystem Admin Menu](docs/images/sourcesystem-admin-menu.png) |
| *`CustomhudManager_s2m` (`HudMenu`) with `CenterHtmlMenu` fallback* | *In-game admin menu, live presets & `sm_ss_info`* |

| Custom VData & Combat Rules | Parachute & Utility Effects |
| :---: | :---: |
| ![VData & Combat Overrides](docs/images/sourcesystem-combat.png) | ![Parachute & Smoke Color](docs/images/sourcesystem-utility.png) |
| *Runtime `CCSWeaponBaseVData`, hitgroup & headshot-only rules* | *`IN_USE` parachute & custom `SmokeColor` utility mechanics* |

---

## Features

- **Layered Map Rules (`maps/*.jsonc` & `presets/*.jsonc`)**:
  - Pattern matching by exact map name, prefix (`aim_*`), substring (`_word_`), ECMAScript regex (`regex:`), or Workshop ID (`workshop:<id>`) with priority ordering.
  - Supports `InheritGlobal`, reset tokens, and automatic warmup preset (`Settings.WarmupPreset`).
  - Live runtime preset switching (`sm_ss_preset <name|off>`).
- **Weapon VData & Combat Overrides**:
  - Runtime `CCSWeaponBaseVData` overrides (clip/reserve ammo, price, kill award, cycle time, max speed, headshot multiplier, armor ratio, penetration, spread/inaccuracy, full-auto toggle, etc.), automatically restored on map shutdown and plugin unload.
  - Damage formulas (`*1.5`, `/2`, `+10`, `=100`), hitgroup overrides (`HeadDamage`, `ChestDamage`, `StomachDamage`, `LimbDamage`), distance damage (`DistanceDamage`), `OnlyHeadshot` / `OneTapHeadshot`, and scope rules (`NoScopeOnly`, `RequireScope`, `NoScopeDamage`).
  - Kill rewards: clip/ammo refill, heal/armor on kill, and killstreak speed bonus + announcements.
- **Acquisition, Quotas & Drops**:
  - Per-weapon and weapon-group team/global/map quotas (`WeaponQuota`, `GlobalQuota`, `MapSpecificQuota`, `WeaponGroupQuotas`) with permission bypass.
  - Block buy/pickup/use/drop rules + timed auto-removal of dropped weapons.
- **Loadouts & Utility**:
  - Spawn strip & per-team (`T`, `CT`, `All`, `VIP`) weapon loadouts, custom health, armor, helmet, defuser, gravity scale, and fall damage multiplier.
  - Anti-team-flash / anti-self-flash, flash duration multiplier, custom `SmokeColor`, throw velocity, timed grenade refill, and per-team grenade quotas (`Utility.GrenadeQuotas`).
- **Weapon & Admin Menu (`CustomhudManager_s2m` + `CenterHtmlMenu` Fallback)**:
  - Uses `CustomhudManager_s2m` (`HudMenu`, configurable `left`/`center`/`right` position) when loaded, and falls back gracefully to Source2Mod's built-in `CenterHtmlMenu`.
  - `Full`, `PistolOnly`, and `PrimaryOnly` menu modes, keep previous / random loadout, auto-open toggle, and personal parachute toggle.
  - Player choices persisted across sessions with `ISource2ModCookies`.
- **Parachute, Anti-Spam & Shared API**:
  - Linear or smooth-deceleration `IN_USE` parachute (`sv_parachute` ConVar, optional `.vmdl` prop model, auto-disabled when carrying hostages).
  - Sliding-window drop/buy spam limiter and ground weapon/decoy cleaner.
  - Shared C++ interface (`public/sourcesystem_api.h` — `ISourceSystemAPI`) and SourcePawn include (`scripting/include/sourcesystem.inc`).

---

## Installation

1. Download `sourcesystem-linux.tar.gz` or `sourcesystem-windows.zip` from [GitHub Releases](https://github.com/surfevo/sourcesystem/releases).
2. Extract `addons/` into your server's `game/csgo/` directory.
3. *(Optional)* Install `CustomhudManager_s2m` for Panorama HUD menus; otherwise `CenterHtmlMenu` is used automatically.
4. Customize files under `addons/source2mod/configs/sourcesystem/` (`config.jsonc`, `maps/*.jsonc`, `presets/*.jsonc`, `translations/*.jsonc`).

---

## Commands (`sm_*`)

### Player Commands
| Command | Chat Triggers | Description |
| --- | --- | --- |
| `sm_guns [weapon]` | `!guns`, `!silah`, `!weapons`, `!weapon`, `!pistol` | Opens the weapon menu or equips a weapon by short alias (e.g. `!guns ak`). |
| `sm_parachute` | `!parachute`, `!parasut` | Toggles your personal parachute preference. |
| *(Quick Aliases)* | `!ak`, `!m4`, `!m4a1`, `!awp`, `!deagle`, `!usp`, `!glock`, `!ssg` vb. | Equips weapons directly from chat when `EnableQuickWeaponShortcuts` is enabled. |

### Admin Commands
| Command | Permission | Description |
| --- | --- | --- |
| `sm_sourcesystem`, `sm_ss` | `sourcesystem.admin` | Opens the admin menu in-game or prints status/subcommands in console. |
| `sm_ss_reload` | `sourcesystem.reload` | Reloads all `.jsonc` configs and translations from disk. |
| `sm_ss_info` | `sourcesystem.info` | Displays active map, applied layers, active preset, rule counts, and round state. |
| `sm_ss_preset <name\|off>` | `sourcesystem.admin` | Activates or clears a live preset override. |
| `sm_ss_simulate <map> [weapon]` | `sourcesystem.info` | Dry-runs rule resolution for a given map and optional weapon. |
| `sm_ss_validate` | `sourcesystem.admin` | Validates all config files and prints warnings/errors. |
| `sm_ss_stats` | `sourcesystem.info` | Prints runtime statistics (kills, headshots, refills, blocks, cleaned items). |
| `sm_cleanweapons` | `sourcesystem.admin` | Immediately cleans unprotected dropped weapons and projectiles. |
| `sm_antispam [clean\|toggle]` | `sourcesystem.admin` | Shows or toggles anti-spam/ground cleaner status. |

---

## Permissions (`permissions.json`)

- `sourcesystem.admin` — Full admin access and admin menu
- `sourcesystem.reload` — Configuration reload command
- `sourcesystem.info` — Status, stats, and simulation commands
- `sourcesystem.bypass` — Weapon restriction & quota bypass

---

## Developer API

- **C++**: `public/sourcesystem_api.h` (`ISourceSystemAPI`, `SOURCESYSTEM_INTERFACE_VERSION = "ISourceSystemAPI001"`)
- **SourcePawn**: `scripting/include/sourcesystem.inc` (`SourceSystem_GetCurrentMap`, `SourceSystem_IsWeaponBlocked`, `SourceSystem_OpenWeaponMenu`, `SourceSystem_ReloadConfig`, `SourceSystem_SetPreset`, `SourceSystem_GetActivePreset`)
