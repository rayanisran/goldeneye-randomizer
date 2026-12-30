# GoldenEye 007 Randomizer

A randomizer for *GoldenEye 007* (N64), running on the native
[GoldenEye 007 PC port](https://github.com/jkdansereau/goldeneye-pc-port)
(built from the [007 decompilation](https://github.com/n64decomp/007); no
emulator). Every seed shuffles the campaign's keys, keycards, gadgets,
objective items, body armor and guns between levels, and hides a clearance
for each level, so any check can open new levels. The goal is to find the
five code letter keycards of the code word **JANUS**, which open Cradle.
Every seed is checked by the generator before you play it so it can
always be beaten. Seeds can be shared as short race codes, so two players
can race the same game.

What's new in each release: [CHANGELOG.md](CHANGELOG.md).

Plays on PC (Windows, Linux) and on a real N64 with a flash cart
(experimental): see [Playing on an N64](#playing-on-an-n64-everdrive---experimental).

No ROM and no game data are included. You need your own *GoldenEye 007*
**US (NTSC-U)** ROM, which the game converts on its first launch.

---

## How a run works

- **Start:** three random levels are open, never two next to each other,
  so the run spreads out. You start with a random light loadout (usually
  the PP7, sometimes a DD44, Klobb, ZMG or D5K, and maybe a second gun) and
  a supply of 9 mm.
- **Unlocking:** every other level (except Cradle) has a **clearance**
  hidden somewhere. Finding it opens that level right away. Beating a
  campaign level still opens the next one in the normal order too, so
  either way works. When Aztec and Egyptian are on, each one is also opened
  by beating a randomly chosen campaign level.
- **The goal (satellite codes, the default):** find the five code letters
  **J A N U S**. Together they open Cradle; beat Cradle to win. You don't
  have to play every level, only the ones your route needs. Picking up a letter shows your progress, like
  `Code letter N:  J A N _ _`. Letters can share a level, but all five in
  one level is very rare. The generator makes every seed take you through
  at least 10 of the 20 levels (about 14 to 16 on a typical seed).
- **The other goal (beat every level):** Cradle opens once every other
  level is beaten.
- The GoldenEye Key on the table in Bunker 1 is only for that level's "copy
  the key" objective. Cradle doesn't need it.
- **Items:** door decoders, keycards, keys, the plane ignition key, the bug
  and covert modem, the camera, the key analyser, the laser and magnet
  watches, the DAT, the black boxes, the circuit boards, the explosive
  floppy, the Golden Gun and so on (51 needed items), plus the clearances
  (16, or 14 without the bonus levels) and the code letters. Any of them
  can end up in any level.
- **Body armor and guns:** each level's own body armor and the guns lying
  in the open are shuffled too, so a sniper rifle can turn up in
  Facility. They're never required. There are about 74 on Agent, 58 on
  Secret Agent and 42 on 00 Agent (harder difficulties have less armor).
  Extra mine and grenade packs, and the launchers
  with their ammo, are placed as well. Grenades the levels' scripts use
  stay where they are.
- **Where items go:** at a hiding spot in a level, carried by a guard (kill
  them to get it), inside a safe, in your start loadout for that level (like
  Q's gadgets), or inside crates and barrels if that option is on. Characters
  who hand you something in the original game always still do: Dr. Doak in
  Facility and Mishkin in Archives each give you a shuffled item. On
  Surface 1 and 2, floor spots are only used inside huts and buildings, so
  you never have to sweep the open snowfield.
- **Every seed is beatable.** The generator uses an "assumed fill": each
  required item is placed only where it can be reached without it. It then
  plays the whole seed through on paper before writing it, so you can't get
  locked out by an item behind its own door. Every item can be collected,
  including the spare ones (no safe holds its own key). It also requires the run to
  unfold over at least four steps, so seeds don't fall open on the first
  level, and places the code letters before anything
  else so they can land anywhere in the game.
- **Items stay found.** An item counts the moment you pick it up, even if
  you then die or quit the level, so you can go in for one check and leave.
- **No resupply:** ammo and gadget charges are yours to manage. Mines and
  grenades you use up can be farmed back from guards. The *Restart a level
  with the ammo you entered with* handicap gives them back if you die.
- **Progress is saved per seed.** You can switch seeds and come back to one
  later.

Good to know: the covert modem (Dam) and the tracking bug (Frigate) are the
same game item, so finding either one works for both levels. The camera is
shared by Bunker 1 and Silo the same way.

## Settings

All settings are in the launcher and are part of the race code.

| Setting | Options | What it does |
|---|---|---|
| **Difficulty** | Agent / Secret Agent / 00 Agent / LTK / DLTK | The game difficulty. Harder difficulties have more objectives and so need more items (00 Agent Dam and Frigate each use up a bug, for example). **LTK** and **DLTK** are the game's 007 mode on 00 Agent's levels, with fixed enemy settings so every racer plays the same: LTK has enemy health 0 (one shot kills) and enemy damage, accuracy and reaction speed at maximum; DLTK has all four at maximum. The game's difficulty page only offers the seed's difficulty. |
| **Logic** | Easy / Advanced | Which tricks a seed is allowed to *require*. **Easy:** none. **Advanced:** known skips (Facility scientists opening keycard doors, guards opening the doors in Silo, Bunker 1 and Aztec, the Bunker 2 cell warp, Caverns blast doors A and B, Surface 2's comms objective done with any explosive, leaving the Archives interrogation room without the key, Train's door key). (Race codes from before this change may say Normal: it's the same logic.) Each seed relies on a random ~55% of its tier's tricks. The rest still work, the generator just never counts on them. The spoiler log lists which ones a seed may need. |
| **Goal** | Satellite codes / Beat every level | **Satellite codes:** the five letters J A N U S open Cradle. **Beat every level:** Cradle opens once every other level is beaten. Clearances are in both. |
| **Item locations** | Anywhere / Original locations only (default) | **Anywhere:** spots all over the level (dead ends, side rooms, interiors) and any armed guard. **Original:** items go only where the original game has an item: the keys, documents and gadgets, the guards who carry them, the safes, and every body armor and gun lying in the open (about 118 places on Agent, 101 on Secret Agent, 86 on 00 Agent). There are more items than places, since clearances and code letters have no place of their own: needed items always get one, and the spare body armor and guns that don't fit are left out of the run (listed at the end of the spoiler log). |
| **Include Aztec and Egyptian** | on / off | Adds the two bonus levels (and their items) to the run. |
| **Hide items inside crates and barrels (boxsanity)** | on / off | Crates and barrels can hold items too. Shoot them open. |
| **Rounds in a gun a guard drops** | 1-30 (default 5) | Ammo in a gun picked up from a guard, the same on every difficulty. Guns lying in the level keep their usual amount. |
| **Handicaps: Restart a level with the ammo you entered with** | on / off (default off) | Die in a level or quit it, and you get back the ammo, mines and grenades you used there, so spending Control's mines and dying doesn't end the run. Ammo that came with items you found on that visit is kept too. Once you beat the level, what you used is gone. |
| **Handicaps: Use JP BAs** | on / off (default off) | The Japanese release loads every body armor in a level on every difficulty (the level files are the same; its code skips the difficulty check for armor): 50 on every difficulty instead of 50 / 34 / 19 on Agent / Secret Agent / 00 Agent. This does the same on any difficulty. |
| **Handicaps: Use JP auto-aim** | on / off (default off) | The Japanese release's auto-aim locks on from further to the side on the harder difficulties: lock-on window x1.1 on Secret Agent (US x0.75) and x0.75 on 00 Agent (US x0.2). Agent and 007 are the same in both. |
| **Handicaps: Body armors respawn when you re-enter a level** | on / off (default off) | Body armor you already picked up lies in the same place again every time you enter that level (guns don't). Health still never comes back on its own, so this is the way to make long runs, and 00 Agent with its scarce armor, more forgiving. |
| **Announce carried items** | on / off | When a level starts, tells you which items it hands you. That hints at where they're used. |
| **Keys and gadgets glow gold** | on / off | Keys, keycards, mines and other small items still to find glow gold and stay visible from further away. Briefcases and guns are left as they are. |
| **Guards carrying an item** | Slightly greyer / Look the same | Whether a guard holding an item looks a little different. |
| **Extra locks** | 0-10 | Locks doors that are normally open. Each extra lock gets a new key, named after its level, hidden like any other item. |
| **Mirror mode** (PC only) | Off / 50% of levels / Every level | Flips the world left to right; your gun, the watch and the HUD stay as they are, and controls and sound follow the flipped view. **50% of levels:** the seed picks about half the levels, and those are mirrored every time. |
| **Display seed timer in game** | on / off (default on) | A timer in the top-left corner, on the menus and in levels. It starts when the run's first level starts, counts while the game is open (closing the game pauses it), and stops and turns green when Cradle is beaten. Saved with the run. A launcher preference, not part of the race code. |
| **Seed** | number, or blank | Blank picks a random seed. |

**Stats** (Current seed): play time or the run timer, deaths, item percentage,
levels beaten, the JANUS letters on a timeline, and time per level with
deaths. It opens by itself when you close the game after beating Cradle.

## In-game

- Picking up an item shows "Picked up ..." with the item's name, and it
  appears in Bond's watch inventory.
- **Found-items list:** on the menus, press **I** (keyboard) or **L / R**
  (controller) to show every item found so far, clearances and code letters
  included (body armor and guns aren't listed). **A**, **Z** or a click: next
  page; **B** or a right-click: previous page; **I**, **L** or **R**: close.
- The level select only lets you start levels the seed has opened. A
  clearance you find opens its level there straight away.
- Best times on the mission status screen belong to the seed: a new seed
  starts with none. The save folder's own times are left alone.
- Everything else (controls, video options, the F10 settings overlay,
  60 fps, mouse aim) is the PC port's. See [PC-PORT.md](PC-PORT.md).

---

## Playing (Windows)

Download `GoldenEye-Randomizer-<version>-win64.zip` from the releases, then:

1. Extract it somewhere with a short path, like the Desktop. Very long paths
   can make the first-run setup fail.
2. Put your own US ROM in the `data` folder, named exactly
   `ge007.ntsc-final.z64`.
3. Run **GoldenEye Randomizer.exe**. Windows SmartScreen may warn about an
   unsigned app: click *More info*, then *Run anyway*.
4. Generate a seed (or paste a race code), then press **PLAY**. The very
   first launch takes longer while the game builds its files from your ROM.

No Python and nothing else to install.

To check your ROM: `certutil -hashfile ge007.ntsc-final.z64 SHA1` should
print `abe01e4aeb033b6c0836819f549c791b26cfde83`.

## Playing (Linux)

Download `GoldenEye-Randomizer-<version>-linux.tar.gz` from the releases, then:

1. Extract it somewhere with a short path, like your home folder.
2. Put your own US ROM in the `data` folder, named exactly
   `ge007.ntsc-final.z64`.
3. Run **GoldenEye Randomizer** (`./GoldenEye\ Randomizer` in a terminal),
   then generate a seed and press **PLAY**, as on Windows.

## Playing on an N64 (EverDrive) - experimental

The randomizer also builds as a real N64 ROM, for a flashcart or an emulator.
It is the original game built from the decompilation with the randomizer
compiled in, so it plays like the cartridge.

> Played on a real N64 with a flashcart since r6.2. Cradle hasn't been
> played through on the N64 yet.

- **Needs an Expansion Pak.** The randomizer's items and their models don't
  fit in the stock 4 MB; with the Pak the level heap moves to its extra 4 MB.
- **Progress is saved on the cartridge**, for one seed at a time: starting
  another seed's ROM on the same save replaces it. The ROM uses the same save
  type as GoldenEye itself (4K EEPROM), so flash carts need no setup. The four
  folders share their best times.
  Some carts only write saves to the SD card after a reset: press Reset before
  switching the console off.
- **What is saved when:** everything, when you open the watch or leave the level
  (completed, died or quit). If you switch off in the middle of a level, the
  items found since then are back in their spots.
- **Found-items list:** on the menus (mode, mission, difficulty and briefing
  screens), press **L** or **R**. **A** or **Z**: next page, **B**: previous
  page, **L** or **R**: close.
- **N64 Controller Settings...** in the launcher sets the options every save
  starts with (control style, screen, look up/down, auto-aim, sight, ammo).
- Items don't glow on the N64 (that setting is switched off in the ROM); the
  other settings carry over.

Building it needs Linux or WSL (Ubuntu: `apt install binutils-mips-linux-gnu
build-essential python3 git curl`). Once, the base ROM from your own ROM:

```bash
bash randomizer/n64/build_base.sh ge007.ntsc-final.z64      # -> randomizer/n64/build/ge007-rando-base.z64
```

Then a ROM per seed: in the launcher, **Save Seed as ROM** under *Current seed*
saves the current seed as a `.z64` (it finds the base ROM in
`randomizer/n64/build/`, or asks for it). Or from the command line (any OS;
same settings flags as the generator, defaults original locations, satellite
codes, advanced logic, Agent):

```bash
python -m randomizer.n64rom --base randomizer/n64/build/ge007-rando-base.z64 --out rando.z64 --spoiler spoiler.txt
python -m randomizer.n64rom --base ... --out rando.z64 --race 17-4a46-A3-4FNP1QRP
```

`python -m randomizer.n64.validate --base ... --emulator <mupen64plus folder>`
boots every level of a few seeds in Mupen64Plus and checks each one runs.

## Racing

1. One player sets up a seed and presses **Copy race code**. A code looks like
   `17-4a46-A3-4FNP1QRP` and holds the randomizer version, the world-data
   fingerprint, all the settings and the seed.
2. The other players paste it under **Race** and press **Load race seed**.
3. Before you start, everyone compares the four **check words** (for
   example *Train Plastique Keycard Baron*). If they match, you're on the
   same seed.

The same code gives the same game on every machine (the generator uses its
own RNG, not Python's). A code from a different randomizer version is
refused rather than quietly giving a different seed, so **all racers need the
same release.**

The **Spoiler log...** button shows where every item is, for when you're
stuck. It asks you to confirm first.

---

## Running from source (testing)

Build the game first (see [docs/building.md](docs/building.md); on Windows
that's `./build-pc.sh` in the MSYS2 MINGW64 shell), put your ROM at
`data/ge007.ntsc-final.z64`, then from the repo root:

```sh
python -m randomizer.launcher
```

It needs Python 3 with tkinter (tested on 3.11), and it finds `build-pc/ge007.x86_64[.exe]`
and `data/` on its own. Seeds can also be made without the GUI:

```sh
python -m randomizer.generate --difficulty secret --logic normal --containers --goal codes
python -m randomizer.generate --race 17-4a46-A3-4FNP1QRP
```

Seed files land in `data/rando/` (`seed.bin` for the game,
`spoiler-<code>.txt`, and a per-seed save and log).

**Updates.** From r6 on, the launcher checks GitHub for a newer release when
it starts. If there is one, the bottom-right corner turns red: *New update
available*. One click on *Get rN* does the rest: a progress bar with the time
left while it downloads (checked against the release's checksum), then the
new version replaces the old one in the same folder and opens. The ROM,
saves, game settings and seeds stay; the game rebuilds its files from the ROM
on the next start (a few seconds). Close the game before updating. *Check for
updates* asks again at any time. Copies older than r6 don't have this:
download r6 by hand once.

## Building a Windows release

In the MSYS2 MINGW64 shell, from the repo root (needs Python with
`pip install pyinstaller`):

```sh
./build-pc.sh ntsc-final
tools_pc/bundle-win.sh rando-r6
python -m randomizer.package --platform win64
```

The release name comes from `randomizer/version.py` (`RELEASE = "r6"` here),
and the output is `dist/GoldenEye-Randomizer-r6-win64.zip`. If only the
randomizer's Python changed, the last command alone is enough. With
`pip install certifi` the launcher bundles it as the update check's fallback
for machines whose certificate store Python can't use.

### Publishing (one release, both platforms)

A release is one GitHub release (tag = `RELEASE`, e.g. `r6`) holding the
Windows zip and the Linux tar.gz, each with its `.sha256`. The two are built
on different machines from the same commit:

```sh
python -m randomizer.release --platform win64     # or linux; --dry-run first to see what it will do
```

It goes up as a **pre-release**, which players' launchers skip. A launcher with
test updates on (Ctrl+click on its version) offers it, so it can be tried
through the real update. Once it's good:

```sh
python -m randomizer.release --publish      # same files, now for everyone
```

If it isn't, fix it, build again and add `--replace`: the test launchers offer
the new build of the same version. `--withdraw` pulls a public
version: launchers that have it go back to the one before by themselves.

Whichever machine goes first creates the release: it tags the commit it was
built from and uses that version's `CHANGELOG.md` section as the release
notes. The second machine runs `git fetch --tags && git checkout r6`, builds,
and runs the same command, which adds its files to the existing release. The
script refuses a checkout with uncommitted changes or one that isn't the
tagged commit. It needs the GitHub CLI logged in to the repo's account
(`gh auth login`, or `GH_TOKEN`).

The launcher's update check takes the highest release that has a package for
its platform and refuses a download that doesn't match the `.sha256`, so a
release with only the Windows zip so far is simply not offered on Linux yet.

Before a release: bump `version.py` (r6 -> r7, or r6 -> r6.1 for a hotfix
that changes no race code or save) and give it a dated `CHANGELOG.md` section.

## Building a Linux release

This has to run on Linux, because PyInstaller can't cross-build. Without a
Linux PC, run the *Linux package* workflow on GitHub (Actions tab): it does
all of the steps below on Ubuntu 22.04. It's the same toolchain the PC port's
CI uses. On Debian / Ubuntu:

```sh
# 1. Dependencies
sudo apt install build-essential cmake git patchelf \
                 libsdl2-dev zlib1g-dev libgl1-mesa-dev \
                 python3 python3-tk python3-venv

# 2. Source, plus a Python environment for PyInstaller
git clone https://github.com/rayanisran/goldeneye-randomizer.git
cd goldeneye-randomizer
python3 -m venv .venv && . .venv/bin/activate
pip install pyinstaller

# 3. ROM-asset symbol file and the first-run ROM converter
python3 scripts/gen_romassets.py u
python3 -m PyInstaller --onefile --noconfirm --clean --name ge007-convert \
    --distpath tools_pc/dist/prepare-assets \
    --workpath build-pyinst --specpath build-pyinst \
    tools_pc/dist/prepare-assets/prepare-assets.py

# 4. The game, its bundle, and the randomizer package
./build-pc.sh ntsc-final
tools_pc/bundle-linux.sh rando-r6
python3 -m randomizer.package --platform linux
```

The output is `dist/GoldenEye-Randomizer-r6-linux.tar.gz` (the name from
`randomizer/version.py`). Players extract
it, put their ROM in `data/` as `ge007.ntsc-final.z64`, and run
`./GoldenEye\ Randomizer`. SDL2 is bundled. zlib and OpenGL come from the
system, which every desktop distro and SteamOS already has. A build made on
a new distro needs an equally new glibc on the player's machine, so build
on an older release (for example Ubuntu 22.04) if you want it to run in
more places.

To just play from source on Linux, steps 1 and 3 (without PyInstaller) plus
`./build-pc.sh ntsc-final` are enough. Then run `python3 -m randomizer.launcher`.

---

## How it's put together

| Part | Where | What it does |
|---|---|---|
| Generator | `randomizer/generate.py`, `logic.py`, `items.py`, `spots.py`, `rng.py` | Item pool, per-level requirements and tricks, hiding spots, assumed-fill placement, race codes, spoiler logs. |
| World data | `randomizer/data/world.json`, `survey.py`, `setupparse.py` | Each level's objects, guards, safes and containers, surveyed from the level setups. |
| Seed file | `randomizer/seedfile.py` | Writes `data/rando/seed.bin`, the binary format the game reads. |
| Launcher | `randomizer/launcher.py` | The tkinter GUI. `randomizer/package.py` freezes it into the release bundle. |
| Game runtime | `src/game/rando.c` / `rando.h` | Loads the seed, moves and creates items at level load, handles pickups, locks, level unlocks and the per-seed save. Hooks in the game code are under `#ifdef GE_RANDOMIZER`. |
| PC extras | `port/src/optionsoverlay.c`, `port/src/input.c`, `port/fast3d/gfx_opengl.cpp` | The found-items list, its buttons, and the gold item glow. |

## Roadmap

- **N64 ROM / patch:** an N64 version of the glow, and a `.bps` patch so each
  player applies it to their own ROM.
- **Perfect Dark:** now its own project,
  [perfectdark-randomizer](https://github.com/rayanisran/perfectdark-randomizer).

## Credits and license

Built on the [GoldenEye 007 PC port](https://github.com/jkdansereau/goldeneye-pc-port)
by jkdansereau and contributors, and the
[n64decomp/007](https://github.com/n64decomp/007) decompilation. The
original port documentation is in [PC-PORT.md](PC-PORT.md), and its build
guide is in [docs/building.md](docs/building.md).

The code is MIT licensed (see [LICENSE](LICENSE) and [NOTICE](NOTICE)).
*GoldenEye 007* is the property of its rights holders. This project
contains no ROM and no game assets, and none are distributed with it.
