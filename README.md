<p align="center"><img src="docs/chiev-vi-logo-dark.png" alt="Chiev VI mod menu" width="420"></p>

<h1 align="center">Chiev VI</h1>

<p align="center">
  <b>A free, open-source story-mode trainer (mod menu) for <a href="https://github.com/modpapi/scripthook-vi">ScriptHook VI</a>.</b><br>
  For an Xbox Series title run on Windows by the Darner, larp or VIctory layer. You supply your own legally obtained copy of the title.
  Keyboard (numpad) and controller. Menu in English, French, Spanish, Portuguese, Chinese and Arabic.
</p>

<p align="center">
  <img alt="status" src="https://img.shields.io/badge/status-v0.3%20early%20access-orange">
  <img alt="scope" src="https://img.shields.io/badge/scope-story%20mode%20only-green">
  <a href="LICENSE"><img alt="license" src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue"></a>
  <img alt="PRs welcome" src="https://img.shields.io/badge/PRs-welcome-brightgreen">
</p>

> [!IMPORTANT]
> **Rule #1: nothing from any game is ever stored in this repository** ([docs/asset-policy.md](docs/asset-policy.md)):
> no game files, code, assets, screenshots or footage. You supply your own legally obtained copy of the title,
> and we don't say where to get one. Chiev VI is an independent fan project, not affiliated with or endorsed
> by the title's publisher, any platform holder or any other company. Every trademark belongs to its owner.
>
> **Story mode only.** ScriptHook VI switches every plugin off in any online mode, and we will not help
> with online use.

## Contents

- [What it does](#what-it-does)
- [What you need](#what-you-need)
- [Install](#install)
- [Controls](#controls)
- [Build](#build)
- [Known bugs](#known-bugs)
- [Contributing](#contributing)
- [Credits and license](#credits-and-license)

## What it does

| Page | What's on it |
| --- | --- |
| **Vehicles** | Every vehicle in the game: all vehicles, cars by class (super, sports, muscle, classics, SUVs, vans, emergency, military…), by type, with search and favourites. A spawned vehicle lands on its wheels and is yours: not stolen, no tracker. |
| **Weapons** | Weapons sorted by type (pistols, SMGs, rifles, shotguns, snipers, heavy, launchers, thrown, melee…), given straight to your hands and loaded. Give every weapon, empty your weapon slots, refill or keep all ammo full, raise one ammo type. |
| **Player** | Invincible, heal, keep vitals full, no ragdoll; wanted level (clear, never, set, max, off); special ability charge and keep charged; infinite stamina and breath; move rate, jump, freeze, no collision, invisible; cash and bank. |
| **Appearance** | Read, save and wear outfits; collect outfits of the story characters. |
| **Vehicle** | Repair, auto repair, indestructible, wash; engine power, top speed, boost, burnout, set on wheels; tyres; lights; doors and locks. |
| **Teleport** | Map waypoint, saved positions, coordinates, steps, no-clip. |
| **Time and weather** | Hour and minute, presets, freeze clock, game speed, follow the PC clock; weather type, hold, random. |
| **World** | Traffic and pedestrian density; no random police, trains or boats; clear area; nearby people and vehicles; explosions. |
| **Settings** | Language, menu size, keyboard handling, status line. |

Options not yet confirmed in the game are marked **EXP** and may do nothing. Every option shows its
result at the bottom left of the screen.

## What you need

- **Windows 10 or 11, 64-bit.**
- **Your own legally obtained copy of the title**, run on PC by the **Darner**, **larp** or **VIctory** layer.
- **Darner or larp built from source with our loader patch.** The ready-made `darner.exe` and `larp.exe`
  can't load mods (see [Install](#install) and [Chiev VI on larp](#chiev-vi-on-larp-the-cnf-build)).
- **[ScriptHook VI](https://github.com/modpapi/scripthook-vi)** 1.7 or later.
- **A keyboard with a numpad, or a controller.**

## Install

> [!WARNING]
> **The ready-made `darner.exe` from Darner's releases page can't load Chiev VI.** Darner has no setting of its
> own for loading mods, so you need a Darner you build yourself with our small loader patch (one setting,
> `SHVI_LOAD_DLLS`, about 60 lines). Step 1 below shows how. The patch is checked against **Darner
> v2026.12.04.01** (commit `3b61e3f`). After a Darner update, pull, re-apply the patch and build again.

`<game>` is the folder of your copy, the one with the title's executable in it.

1. **Darner with the loader.** Get the game running with Darner on its own first, using
   [Darner's guide](https://github.com/tyr0nsur/Darner). Then build Darner from source with the patch
   (you need [Rust](https://rustup.rs) and Git):

   ```powershell
   git clone https://github.com/tyr0nsur/Darner
   cd Darner
   git apply <path to chiev-vi>\hosts\darner\shvi-loader.patch
   cargo build --release -p darner
   ```

   Your new `darner.exe` is in `target\release\`. Use it in place of the downloaded one.
   If `git apply` fails after a Darner update, open an issue here and say which Darner version you have.

   **VIctory:** apply [`hosts/victory/load_host_dlls.patch`](hosts/victory) instead, which adds `VICTORY_LOAD_DLLS`.
2. **Chiev VI.** The easy way: download the zip from the [latest release](../../releases/latest) and copy
   everything in it into `<game>`. Or [build](#build) this repository yourself, then copy:

   ```
   <game>\shvi\shvi_core.dll           from build\Release\
   <game>\shvi\plugins\trainer.asi     from build\shvi\plugins\
   <game>\shvi\natives\1794606036.json nativedb\db\1794606036\native_table_full.json, renamed
   <game>\shvi\lang\                   fr.txt, es.txt, pt.txt, zh.txt, ar.txt (see below)
   ```

   The language files come from `python samples/trainer/lang/make_lang.py <game>\shvi\lang`.
3. **Start.** Put `Play-Chiev-VI.cmd` (in the zip, or make it) next to your patched `darner.exe` and
   double-click it:

   ```bat
   @echo off
   set "SHVI_LOAD_DLLS=%~dp0shvi\shvi_core.dll"
   set "SHVI_EXPERIMENTAL_ITEM=1"
   "%~dp0darner.exe" %*
   ```

   `SHVI_LOAD_DLLS` must point at `<game>\shvi\shvi_core.dll`; change the path if `darner.exe` is not in
   `<game>`. `SHVI_EXPERIMENTAL_ITEM=1` turns on weapon giving. For VIctory, set `VICTORY_LOAD_DLLS` the same way.
4. **Open the menu.** Load your story save and press **F4**.

To check that it loaded, open `<game>\shvi\shvi.log`: it should have `trainer: started, F4 opens the menu`.

To uninstall, delete `<game>\shvi\`. Your game files are never changed.

### Chiev VI on larp (the CNF build)

[larp](https://github.com/gamingwithhomie/larp) is a modified VIctory with DLSS frame generation, ray tracing and
its own settings menu (F10). Its ready-made `larp.exe` can't load Chiev VI either: build it with our loader patch.
Checked against larp commit `c36328d` (v1.1.5).

1. **Get larp running on its own first**, with its own guide (`configure.cmd`, then `series-s.cmd` or
   `series-x.cmd`). Do the NVIDIA shader heap step in its guide too.
2. **Build `larp.exe` with the loader** (you need [Rust](https://rustup.rs), Git and Visual Studio's C++ tools):

   ```powershell
   git clone https://github.com/gamingwithhomie/larp
   cd larp
   git apply <path to chiev-vi>\hosts\larp\shvi-loader.patch
   cargo build --release -p larp
   ```

   Copy `target\release\larp.exe` over `Larp\bin\larp.exe`. Keep the old one if you want to go back.
3. **Install Chiev VI** in your game folder, as in step 2 above (the `shvi` folder from the release zip).
4. **Start with `Play-Chiev-VI-larp.cmd`** (in the zip): put it in your `Larp` folder, next to `series-s.cmd`.
   It reads your game folder from `game-dir.txt`, sets `SHVI_LOAD_DLLS` and starts `series-s.cmd`.
   For `series-x.cmd`, run `Play-Chiev-VI-larp.cmd series-x`.
5. Load your story save. **F4** opens Chiev VI, **F10** opens larp's menu, **F9** larp's FPS overlay.
   Use the numpad for Chiev VI, so the two menus don't share the arrow keys.

To check that it loaded: `<game>\shvi\shvi.log` says `hosted start` and then `trainer: started, F4 opens the menu`.
After a larp update, pull, re-apply the patch and build again.

## Controls

| Key | Does |
| --- | --- |
| **F4** | Open and close the menu |
| **Numpad 8 / 2** | Up and down |
| **Numpad 4 / 6** | Change a value |
| **Numpad 5** | Select |
| **Numpad 0** | Back |
| **Right** on a vehicle | Add it to favourites, or remove it |
| **Controller** | RB + D-pad left opens it; D-pad moves, A selects, B goes back |

## Build

You need Visual Studio 2022 or 2026 (MSVC), CMake 3.24 or later and Python 3.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

The menu's code is in [`samples/trainer/`](samples/trainer). Translations are one table,
[`samples/trainer/lang/translations.txt`](samples/trainer/lang/translations.txt): one line per text, in all six
languages.

## Known bugs

- **Give every weapon** may give only some of them: the game holds a limited number of weapons. Use
  **Empty my weapon slots** first.
- **A big vehicle** (truck, plane) spawned while you are on foot can land on you. It now appears further
  away, but stay clear.
- **Changing your character model** doesn't work: the game ignores it from a plugin. Outfits work.
- **Reveal the whole map** is not confirmed to do anything yet.
- **Second character options** need that point of the story.
- **Title updates** can move what the menu relies on. Wait for an update here after a title update.
- The menu banner still reads "CHIEF VI".

Found another one? [Open an issue](../../issues/new). Say which option, what you expected and what happened,
and attach `<game>\shvi\shvi.log` from that run. Never attach game files, saves, screenshots or recordings.

## Contributing

Pull requests are welcome: fixes, new options, translations. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the
[asset policy](docs/asset-policy.md) first. For translations, fix or add a line in `translations.txt`, and run the tests.

## Credits and license

- [ScriptHook VI](https://github.com/modpapi/scripthook-vi): the hook, the SDK and the trainer this menu is built on.
- [FRO Trainer](https://github.com/fraustiz/fro-trainer): where ScriptHook VI's trainer started.
- [Darner](https://github.com/tyr0nsur/Darner), [larp](https://github.com/gamingwithhomie/larp) and [VIctory](https://github.com/Marvisak/VIctory): the layers that run the game on PC.

Chiev VI is free software under the **GNU General Public License v3.0 or later**, like ScriptHook VI.
See [LICENSE](LICENSE). What comes from which project: [NOTICE](NOTICE). Security issues: [SECURITY.md](SECURITY.md).

