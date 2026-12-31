# Changelog

All notable changes to the GoldenEye 007 Randomizer, newest first.
Downloads are on the [releases page](https://github.com/rayanisran/goldeneye-randomizer/releases).

**Versions.** Releases are named **rMAJOR** or **rMAJOR.MINOR**:

- **r6, r7, …** Normal releases. Race codes may change, so everyone in a race
  needs the same major number. The first number of a race code (`16-e978-…`)
  is the logic version, which changes whenever a code would make a different
  seed.
- **r6.1, r6.2, …** Hotfixes. They keep every race code and save working, so
  r6.1 can race r6.

## [r7.4](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r7.4) (2026-12-30)

Race codes and saves from r7.3 keep working, and a run already started gets the
fix too. For an N64 ROM, build the base ROM again (`randomizer/n64/build_base.sh`).

**Fixed (PC and N64):** some seeds couldn't be finished, because a needed item
on a guard could never be picked up. Thanks to TheRealDarXnes for the report.

- A guard carrying the Archives safe key never dropped it.
- A few guards never appear in their level, and the item they carried was
  missing. The nearest guard like them now has it.
- An item hidden on a guard of its own level could be missing.

**Launcher:** *Dump log* saves the version, seed, settings and logs in one
file, in the *logs* folder, and copies it, ready to paste.

## [r7.3](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r7.3) (2026-12-29)

Race codes and saves from r7.2 keep working. For an N64 ROM, build the base ROM
again (`randomizer/n64/build_base.sh`).

- **Picking up an item no longer freezes the game (N64).** Every find was
  written to the save chip at once, which stopped the game for 0.1 to 0.3
  seconds (measured in an emulator). Nothing is written during play anymore:
  the game saves when you open the watch and when you leave a level (completed,
  died or quit).
- If the console is switched off in the middle of a level, the items found since
  the last save are back in their spots. An item never counts as found
  without its gun, even if the power goes out while saving.
- **A hidden bug or mine no longer counts as one you threw (PC and N64).** The
  levels look for any copy lying around, so one hidden there by the randomizer
  set them off:
  - Dam: "Covert modem incorrectly installed" at the start (on 00 Agent the
    objective failed). Frigate and Surface 2 did the same with their bugs and
    mines.
  - Silo: hidden plastique started the 6-minute countdown by itself.
- **Detonating remote mines no longer blows up the ones still hidden in the
  level** (PC and N64).

## [r7.2](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r7.2) (2026-12-26)

Race codes are the same as r7 and r7.1, and the N64 base ROM from r7.1 still
works.

- **Launcher:** the option that makes keys and gadgets glow now says
  *(PC only)*, like mirror mode: items don't glow on the N64.

## [r7.1](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r7.1) (2026-12-12)

Race codes are the same as r7.

N64 ROM changes need a fresh base ROM: run `randomizer/n64/build_base.sh`
again, then make the ROM with this version's *Save Seed as ROM*. A run already
started on the N64 starts over.

- **Fixed (N64):** progress was lost at power-off on flash carts that pick the
  save type from the game's ID. The ROM now keeps GoldenEye's own ID and saves
  in the same chip as the original game.
  Some carts only write saves to the SD card after a reset: press Reset before
  switching the console off. Ammo used in a level is saved when the watch is
  opened, an item is found, or the level ends.
- **Faster levels (N64).** Every frame, the game looked up whether each object
  should glow, though nothing glows on the N64. Measured in an emulator while
  standing still, Archives goes from 23 to 30 frames a second, like the
  original, and Facility from 38 to 43. Other levels gain less or nothing. The
  mission list is faster too.
- **Fixed (N64):** quitting a level showed it again for a moment after the
  screen had gone black.
- **Shorter names** for the guns that come with their ammo: "a grenade
  launcher" instead of "a grenade launcher, 6 rounds". You still get the ammo.

## [r7](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r7) (2026-12-06)

New race codes (logic version 17): everyone in a race needs r7. The game itself
is unchanged, so an N64 base ROM made for r6.6 still works.

- **More items shuffled:**
  - Runway's two boxes of 5 grenades and its box of 5 timed mines. They are
    listed with the other items, like Control's remote mines. The logic never
    counts on them.
  - Archives' PP7 on the interrogation table, with its magazine.
  - The gun in Train's crate: the RC-P90 on Agent, the DD44 on Secret Agent
    (there is none on 00 Agent, as in the original game).
- **Guns and the ammo beside them are one item.** The two grenade launchers
  were found empty, their 6 rounds left behind in Surface and Streets, and so
  was Depot's rocket launcher without its 3 rockets. Gun and ammo now move
  together and are shown in the item list. Other ammo stays where it is.
- **Fixed (original locations):** in about 1 seed in 30 a few items were
  placed nowhere and stayed where the original game has them. Bunker 2's pile
  of six throwing knives counted as six places instead of one.

## [r6.6](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6.6) (2026-12-06)

Race codes and saves are the same as r6: r6.6 races every r6 release, except
codes with the new handicap on, which need r6.6.

N64 ROM changes need a fresh base ROM: run `randomizer/n64/build_base.sh`
again, then make the ROM with *Save Seed as ROM*.

- **New handicap:** *Restart a level with the ammo you entered with* (off by
  default, part of the race code). Die in a level or quit it, and the ammo,
  mines and grenades you used there come back, so using up Control's mines and
  then dying no longer ends the run. Ammo that came with items found on that
  visit is kept too. Beating the level makes it final.

## [r6.5](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6.5) (2026-12-06)

Race codes and saves are the same as r6: r6.5 races every r6 release.

N64 ROM changes need a fresh base ROM: run `randomizer/n64/build_base.sh`
again, then make the ROM with *Save Seed as ROM*.

- **New (N64):** the run timer, top-left on the menus and in levels, like on
  PC: white while the run goes, green once Cradle is beaten. It follows the
  launcher's *Display seed timer in game*, written into the ROM by *Save Seed
  as ROM*. It stays on screen and keeps counting between stages too: while
  the next level or the menus load, the screen goes black with the timer on
  it, instead of the last frame freezing with the time stopped, and that
  includes the pause while the game saves after a level is cleared, quit or
  lost. It is the same size everywhere, in levels, on the menus and in
  between (the menus' higher resolution used to make it smaller there). Its
  digits keep a fixed width, so the time no longer wobbles as it counts, and
  the thin "1"s no longer run into their neighbours (most visible in the
  pause menu).
- **Changed:** the run timer starts as the first level begins loading (the
  black screen after picking it, where it now shows from 0:00.0 on N64 too,
  instead of first appearing with the intro), not when Bond can first move, and it stops
  as the screen fades into Cradle's ending, not after the ending and the
  credits. It only stops there with every objective done and Bond alive; the
  run is cut back to that moment once the game counts Cradle as completed.
  On PC as well, so times from both compare.
- **New (PC):** the menus show "I or L/R: Items found" in the bottom-right
  corner, and the list's own hints name the keyboard and mouse: I closes it,
  a click turns the page, a right-click goes back.
- **Fixed (PC):** the sky and other textures could draw as garbage further
  into a level (seen on Dam). r6.4's bigger texture memory was N64-only; the PC
  version needs it more (a PC texture takes more room to track, and a longer
  draw distance loads more of the level at once), so it now gets the same
  512 KB on every level.
- **Fixed:** Mishkin said "Got safe key" whatever he handed over. He gives
  the item the seed put on him (never the safe key itself), and only its name
  is shown now. Killed, he drops it instead, and picking it up showed its name
  and then the game's "Picked up a key." too; now only its name.
- **Fixed (N64):** after a level, the timer stood still on the black screen
  until the folder appeared, then jumped ahead. Between the level and the
  folder the game draws a few black frames, then loads the folder page (Bond's
  picture, the briefing) for a second or more without drawing anything, and
  the timer only kept going while a level loaded. It now keeps counting
  whenever a menu page loads, on the black screen and between folder pages.
- **Fixed (N64):** opening the item list on the mission screen (and the mode
  screen) drew a white bar across it and past its right edge. While the list
  was open, the screen underneath skipped its own update, and that update
  rebuilds the folder's stage pictures every frame, the selected one in white;
  the folder then drew them from memory the next frames had reused. The
  screen now updates as usual with the controller ignored.
- **Fixed:** on Statue, picking up the item dropped when Natalya's timer runs
  out also said "Picked up something." for the original flight recorder lying
  with it.
- **Fixed:** the *Seed stats* window and the launcher's progress line counted
  more items found than the game's own list ("ITEMS FOUND"): they included
  the body armor and floor guns the randomizer moves around. They now count
  the same items as the game, so the numbers match; body armor still shows on
  each level's row.
- **Fixed:** the *Seed stats* window drew text and icons on top of each other
  when the system font was bigger than expected (Linux, display scaling), or
  when things happened close together. It now lays out from the real text
  sizes. Code letters found seconds apart no longer hide each other on the
  timeline, and the times move above the line when crowded. Pickups close
  together in a level share one icon per kind with a count (such as "×6"), and
  hovering an icon lists each item with the time it was picked up.
- **Docs:** *START HERE.txt* explains the items list; the README's N64
  section is up to date.

## [r6.4](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6.4) (2026-12-05)

Race codes and saves are the same as r6: r6.4 races r6, r6.1, r6.2 and r6.3.

N64 ROM changes need a fresh base ROM: run `randomizer/n64/build_base.sh`
again, then make the ROM with *Save Seed as ROM*.

- **Fixed:** after dying, the next level started with no gun out. When Bond
  dies the game puts his gun away, and the randomizer kept saving the gun in
  hand during the death screen. It now keeps the gun from the last moment
  you were in control, also when a level ends mid-switch or in a cutscene
  (Archives' exit no longer leaves a PP7 in hand). Out of ammo with the
  trigger held, it keeps the gun the game would switch to next.
- **Fixed (N64):** the sky on Surface 1, Streets and Depot, and sometimes the
  ammo icon on the HUD, drew as garbage. Each level's texture memory is sized
  for the original game, and the items the randomizer adds filled it; the game
  then draws whatever loads next from the start of the pool. With an
  Expansion Pak every level now gets 512 KB more texture memory.
- **Fixed (N64):** License to Kill and Dead License to Kill seeds showed no
  missions on the mission menu, and going back and forth between menus
  crashed. The difficulty screen now shows the seed's mode only, and the 007
  screen shows the seed's fixed settings, locked, like on PC.

## [r6.3](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6.3) (2026-11-30, Linux)

Race codes and saves are the same as r6: r6.3 races r6, r6.1 and r6.2.

N64 ROM changes need a fresh base ROM: run `randomizer/n64/build_base.sh`
again, then make the ROM with *Save Seed as ROM*.

- **New (N64):** the item list on the menus. Press L or R on the mode,
  mission, difficulty or briefing screen to see every item you've found and
  the JANUS keycards, like on PC. A or Z: next page, B: previous page, L or
  R: close.
- **Removed (N64):** the "No 16K EEPROM" message at the start of every level.
- **Fixed (N64):** on a cartridge without a save chip, folder 1 ignored the
  *N64 Controller Settings* and started with every option off (control style
  1.1, full screen, no sight or ammo) and the music and sound muted. With no
  EEPROM the game's save table stays zeroed and folder 1 matched it; every
  folder now gets the settings.
- **Fixed (N64):** *N64 Controller Settings* had look up/down the wrong way
  round: Reverse made a ROM that started on Upright. The window now says
  Upright and Reverse, like the watch.

## [r6.2](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6.2) (2026-11-30, Windows)

Race codes and saves are the same as r6: r6.2 races r6 and r6.1.

N64 ROM changes need a fresh base ROM: run `randomizer/n64/build_base.sh`
again, then make the ROM with *Save Seed as ROM*.

- **Fixed (N64):** quitting Bunker 1 froze the console. The cartridge counts
  Bunker 1's records one higher than the PC version from an objective record
  onwards, so the randomizer set up that level's items one record off; a key
  moved to another level broke the record next to it, and the level's cleanup
  crashed on it.
- **New:** *N64 Controller Settings…* sets the options an N64 ROM starts with:
  control style, screen, ratio, aim control, look up/down, auto-aim, sight
  and ammo on screen, look ahead. Music and sound are always full. A save you
  change in the watch keeps its own settings. On a cartridge without a save
  chip, every level starts with them.
- **Changed:** N64 defaults are control style 1.2, wide screen, look
  up/down reversed and look ahead off.
- **Changed:** *Load N64 ROM* is now *Save Seed as ROM*, next to *PLAY*.

## [r6.1](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6.1) (2026-11-22, Windows and Linux)

Race codes and saves are the same as r6: r6.1 races r6.

- **Changed:** *Item locations* starts on *Original locations only*.

## [r6](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r6) (2026-11-22, Windows and Linux)

**Race codes changed:** r5 codes (starting `15-e978-`) don't load in r6, and
r6 codes start with `16-e978-`. A run you already started keeps working:
copy your `data/rando` folder into the r6 folder.

### New

- **LTK and DLTK difficulties.** The game's 007 mode on 00 Agent's levels,
  with fixed settings so every racer plays the same. LTK: enemy health 0
  (one shot kills), enemy damage, accuracy and reaction speed at maximum.
  DLTK: all four at maximum.
- **Handicaps** (all off by default, all part of the race code):
  - *Body armors respawn when you re-enter a level* (moved here from Items).
  - *Use JP BAs:* the Japanese release loads every body armor on every
    difficulty. 00 Agent goes from 19 to 50 armors (Agent has 50, Secret
    Agent 34).
  - *Use JP auto-aim:* the Japanese release's wider auto-aim lock-on on the
    harder difficulties: x1.1 on Secret Agent (US x0.75), x0.75 on 00 Agent
    (US x0.2). Agent and 007 are the same in both.
- **Mirror mode: Off / 50% of levels / Every level.**
- **Seed timer in game.** A timer in the top-left corner, in levels and on
  the menus. It starts when your first level starts, pauses while the game
  is closed and stops (in green) when Cradle is beaten. Turn it off with
  *Display seed timer in game*. It replaces the WSplit option.
- **Stats.** The *Stats* button (and, by itself, closing the game after
  beating Cradle) shows your time, deaths, item percentage, levels beaten,
  when you found each JANUS letter on a timeline, and time per level with an
  icon for each item found there and a dot for each death.
- **Updates.** The launcher checks for a newer release when it starts. If
  there is one, the bottom-right corner turns red; one click downloads it,
  checks it and replaces this copy in the same folder, keeping your ROM,
  saves, settings and seeds. Updating is off while the game is running.
  This starts with r6: older copies need r6 downloaded once by hand.
- **Found-items list:** the JANUS keycards get their own section at the top,
  filling in as you find them.

### Changed

- **The difficulty page only offers the seed's difficulty.**
- **Logic: Easy / Advanced.** Normal and Advanced were the same, since every
  trick in the logic is a Normal one. Codes that say Normal still load.
- Wording: *Extra locks on normally open doors*; no description line under
  the difficulties.

### Fixed

- Playing a seed on a different difficulty than its own (the difficulty page
  allowed it) loaded that difficulty's own body armor and objectives.

## [r5](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r5) (2026-11-22, Linux)

**Race codes changed:** r4 codes (`13-e978-`) don't load in r5; r5 codes start
with `15-e978-`.

- **New:** *Body armor respawns when you re-enter a level* (off by default):
  armor you picked up lies there again on every entry. Guns don't come back.
- **Changed:** the explosive floppy is now called the Guidance Data.
- **Changed:** found-items list paging: L, R or I open and close it from any
  page, A or Z next page, B previous page.
- **Fixed:** Egyptian ends again when you bring the Golden Gun in from
  another level.
- **Fixed:** no more crash in the end credits after beating Cradle.

## [r4](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r4) (2026-11-21, Linux)

**Race codes changed:** r3 codes (`11-e978-`) don't load in r4; r4 codes start
with `13-e978-`.

- **New:** the first Linux download (64-bit x86, glibc 2.34 or newer).
- **New:** mirror mode (Off / On): the seed mirrors about half the levels,
  the same ones every time.
- **New:** *Ammo in dropped guns* (1–30, default 5).
- **Changed:** the JANUS code letters are code letter keycards, and the
  GoldenEye Key is no longer an item: Cradle opens with the five letters, or
  once every level is beaten.
- **Changed:** the launcher's settings are in two columns of boxes; clearer
  wording; *Load N64 ROM* button (experimental).
- **Fixed:** beating Caverns no longer lets you walk into a locked Cradle.
- **Fixed:** the launcher won't start a second copy of the game.

## [r3](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r3) (2026-11-01, Windows)

**Race codes changed:** r2 codes (`9-5339-`) don't load in r3; r3 codes start
with `11-e978-`.

- **New goal:** find the code word JANUS. Five code letters are hidden across
  the levels; *Beat every level* is still available.
- **New:** every level except Cradle has a clearance that opens it. Starting
  levels are fully random, and every seed makes you visit at least 10 levels.
- **New:** body armor, the guns lying in the open and Aztec's DAT are
  shuffled too.
- **Changed:** *Original locations* uses only places where the original game
  has an item; spare armor and guns that don't fit are left out of the run.
- **Fixed:** a crash in Facility's labs when Dr. Doak held a gadget; Bunker 2's
  safe and Statue's flight recorder drop now hold their replacement items
  correctly; best times belong to the seed.

## [r2](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r2) (2026-11-01, Windows)

**Race codes changed:** r1 codes (`8-2029-`) don't load in r2; r2 codes start
with `9-5339-`.

- **Fixed:** a crash when entering any level after finding the Golden Gun.
- **Fixed:** the loud beep at the start of levels.
- **Fixed:** items placed in safes sit inside them, and no key is ever locked
  inside the safe it opens.
- **Fixed:** Dr. Doak and Mishkin always hand you a shuffled item.

## [r1](https://github.com/rayanisran/goldeneye-randomizer/releases/tag/r1) (2026-11-01, Windows)

The first release. Keys, keycards, gadgets and objective items are shuffled
between levels, every seed is checked to be beatable, and race codes let
everyone play the same seed.
