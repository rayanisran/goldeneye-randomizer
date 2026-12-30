#ifndef _RANDO_H_
#define _RANDO_H_

/*
 * GoldenEye randomizer runtime (feature/randomizer).
 *
 * A seed file written by `python -m randomizer.generate` says where every
 * shuffled item lives. Vanilla setup data is never edited on disk: items are
 * moved, hidden or added to the level's propDefs in RAM at load time, so the
 * same code works for the PC port and a future N64 build (only the seed/save
 * I/O at the bottom of rando.c is platform-specific).
 *
 * Inactive (every hook is a no-op) unless a seed is present.
 */

#include <ultra64.h>
#include <bondtypes.h>

#ifdef GE_RANDOMIZER

/* TRUE when a seed is loaded. Loads seed + save on first call. */
s32  randoActive(void);

/* prop.c setupLoad: after the setup file is rebased, before props spawn. */
void randoPatchSetup(s32 stageId);
void randoGiveToGuards(s32 stageId);

/* bondview_r.c: TRUE = skip the level's own start weapons/ammo. */
s32  randoSkipVanillaLoadout(void);
/* bondview_r.c: give the carried inventory, health and armour, and start
 * with whatever was in hand when the last level ended. */
void randoApplyLoadout(s32 *startright, s32 *startleft, s32 *setstarting);

/* propobj.c propPickupByPlayer: TRUE = refuse this pickup for now (items carried
 * in from other levels are handed over when play starts, not during the intro). */
s32  randoBlockPickup(ObjectRecord *obj);

/* propobj.c propPickupByPlayer: marks shuffled items found. Returns the
 * pickup message for items the randomizer added, else NULL. */
char *randoOnPickup(ObjectRecord *obj);

/* lv.c lvlManageMpGame: once per frame. */
void randoTick(void);

/* lv.c lvlStageLoad: commit the finished level's inventory to the save. */
void randoStageLoad(s32 stage);

/* file.c end_of_mission_briefing: level beaten. TRUE = Cradle just unlocked
 * (play the "new cheat unlocked" fanfare). */
s32  randoStageCompleted(s32 levelid);

/* file2.c fileIsStageUnlockedAtDifficulty: TRUE = *status was decided. */
s32  randoStageStatus(s32 levelid, s32 difficulty, s32 *status);

/* The seed's difficulty as the game's (DIFFICULTY_AGENT..DIFFICULTY_007), or
 * -1 with no seed. front.c's difficulty page offers only this one. 007 is
 * "LTK" or "DLTK": 00 Agent's objects with fixed 007 settings. */
s32  randoDifficulty(void);

/* "LTK" / "DLTK" for those seeds, else NULL. */
const char *randoModeName(void);

/* lv.c: TRUE = the Japanese version's auto-aim (its wider lock-on window on
 * Secret Agent and 00 Agent). */
s32  randoJpAutoAim(void);

/* file.c get_007_*: TRUE = an LTK/DLTK seed, *value is the fixed setting
 * (0 reaction, 1 health, 2 accuracy, 3 damage). */
s32  randoLtkSetting(s32 which, f32 *value);

/* chrai.c AI_MoveObject: an object the randomizer placed with the script's
 * tagged object, to be moved along with it (Statue's flight recorder), or NULL. */
ObjectRecord *randoScriptDropFollower(s32 tag);

/* objective_status.c display_objective_status_text_on_status_change: TRUE =
 * don't announce an objective failing (the level is just loading). */
s32  randoQuietObjectives(void);

/* Best times belong to the seed (a new seed starts with none); the save
 * folder's own times are left alone. front.c mission status: this level's best
 * in seconds, 0 = none yet, -1 = no seed loaded (use the folder's).
 * file2.c, a level's time saved: it was finished in `seconds`. */
s32  randoBestTime(s32 levelid);
void randoRecordTime(s32 levelid, s32 seconds);

/* bondinv.c watch inventory: name for a record the randomizer added, else NULL. */
char *randoInvName(ObjectRecord *obj);

/* port optionsoverlay.c: found items' short names for the menu list; -1 when
 * not on the menus of a randomizer seed. */
int  randoMenuItemNames(const char **names, int max);
/* ...and the code word section: "JA__S" into code (6 bytes), letters found or -1. */
int  randoMenuCodeLetters(char *code);
/* ...and the run timer, formatted: 0 = none to show, 1 running, 2 finished. */
int  randoRunTimer(char *out, int size);

/* port input.c: note controller drops/returns in the progress log. */
void randoLogEvent(const char *line);

/* propobj.c chrEquipWeapon: a guard is given a model that can't be held in
 * a hand (carried concealed instead); logged once per object. */
void randoNoteHeldGadget(ObjectRecord *obj, s32 chrnum);

/* prop.c setupLoad: extra inventory slots for the carried items. */
s32  randoExtraInvSlots(void);

/* gun.c weapon cycling: TRUE = skip this weapon (it uses ammo and none is left). */
s32  randoSkipEmptyWeapon(s32 right, s32 left);

/* TRUE = the randomizer put this object in the level. The checks for a gadget
 * Bond threw (Dam and Frigate's bug, Silo's plastique, Surface 2's mine) find
 * any copy in the level: one hidden there isn't a throw. Nor does Bond's
 * detonator set off the remote mines still hidden. propobj.c, chrai.c. */
s32  randoPlacedItem(ObjectRecord *obj);

/* chrai.c TextPrintBottom: TRUE = don't show this script text (Mishkin's "Got safe key"). */
s32  randoHideScriptText(s32 txt);
s32  randoTexturePoolBytes(s32 bytes);   /* each level's texture pool, enlarged (set_mt_tex_alloc) */
#ifndef PORT
/* N64 boss.c, after the default memory tokens: a test ROM's own tokens
 * (boot straight into a level, log to the IS-Viewer port). */
void randoBootTokens(void);
/* N64 boss.c, after the heap is split into pools: with an Expansion Pak the
 * level heap moves to its extra 4 MB. */
void randoUseExpansionPak(void);
/* N64 file2.c fileLoadSettingsForFolder: a save still on the game's default
 * settings gets the launcher's N64 settings instead (written into the ROM by
 * n64rom.py); `scratch` (a save_data) holds the result. Returns the save to
 * load the settings from. */
void *randoDefaultSettings(void *save, void *scratch);
/* N64, file2.c: the folders without their best times, and the one set of times
 * they share. Makes room for the run in the game's own 4K EEPROM. */
struct save_data;
void randoFoldersRead(struct save_data *saves);
void randoFolderWrite(struct save_data *save, s32 slot);
struct save_data *randoTimes(void);
/* N64 front.c: the item list on the menus (L/R, like the PC overlay's).
 * Update returns TRUE while it is open: the menu underneath still runs its
 * frame, with the controllers reading idle (g_joyRandoMute, joy.c); Render
 * draws it over the menu. */
s32  randoMenuListUpdate(s32 menu);
Gfx *randoMenuListRender(Gfx *gdl, s32 menu);
/* N64 lv.c, last thing in a frame: the run timer, top-left, when the
 * launcher's "Display seed timer in game" was on for this ROM. */
Gfx *randoTimerRender(Gfx *gdl);
/* boss.c: a stage has drawn its last frame and the next one loads, or a level
 * is being left (bossReturnTitleStage, before the game saves). With the timer
 * on the last frame, fills in g_randoLoad so it stays on screen. */
void randoStageEnding(void);
/* N64, boss.c: back to the menus after the frame being made, which is drawn black */
void randoLevelLeaving(void);
/* front.c menu_init, before a menu page's init (which can load for a while
 * with no frames drawn): the same, over the page's picture. */
void randoMenuLoading(void);

/* The timer while a stage loads: randomizer/n64/rando_load.c, linked with the
 * boot code because the scheduler thread runs it (sched.c, every video
 * retrace) from power-on, before the game code is mapped, and must never page
 * game code in. It reads only this; `state` is written last. */
#define RANDO_TIMER_CHARS 12
#define RANDO_LOAD_GLYPH_BYTES (8 * 16)
typedef struct
{
    s32 baseline, height, width;
    u8 pix[RANDO_LOAD_GLYPH_BYTES];   /* I8, rows (width + 7) & ~7 wide */
} RandoLoadGlyph;
typedef struct
{
    volatile s32 state;   /* 1: a stage is loading, draw the timer */
    s32 wait;             /* retraces since */
    s32 cleared;          /* the screen has been blanked */
    s32 drawnW;           /* ...at this width */
    s32 menu;             /* a menu page loading: no blanking or buffer swaps, later start */
    u32 menuFb;           /* the menus' own framebuffer (physical), drawn into then too */
    s32 w, h;             /* the last stage's screen size */
    s32 lineH;            /* the glyphs' height below y */
    u32 ink;
    s32 live;             /* the clock runs */
    u32 ms;               /* the run time at `since` */
    u64 since;            /* osGetTime() */
    RandoLoadGlyph font[12];   /* '0'-'9', ':', '.' */
} RandoLoadScreen;
extern RandoLoadScreen g_randoLoad;
void randoLoadRetrace(void);
/* the time as "1:02.3" / "1:02:03.4" */
void randoTimerText(char *text, u32 ms);
/* The timer's size on a 320-wide screen, /1024 of the font's: halfway between
 * the font in levels (1024) and on the 440-wide menus (745 there). */
#define RANDO_TIMER_SIZE 884
/* ...for a framebuffer this wide (/1024), a length in font pixels at that
 * scale, and where each character goes (glyph: '0'-'9' 0-9, ':' 10, '.' 11). */
typedef struct
{
    s32 glyph, x;
} RandoTimerPos;
s32  randoTimerScale(s32 fbw);
s32  randoTimerPx(s32 texels, s32 scale);
s32  randoTimerLayout(const char *text, const s32 *widths, s32 x, s32 scale, RandoTimerPos *out);
#endif

/* propobj.c ammo_collected_from_weapon: guns dropped by guards give 5 rounds. */
s32  randoGuardDropAmmo(WeaponObjRecord *weapon, s32 qty);

/* propobj.c / chr.c rendering: the tint for this prop this frame (an item
 * still to find glows gold; a guard carrying one gets a saturation change),
 * 0 = none. */
#ifndef PORT
/* The N64 draws no tints. Looking for them went through the level's items for
 * every object, every frame: Archives ran at 23 fps instead of 30 (emulator). */
#define randoGlow(prop)           0
#define randoGlowBegin(gdl, tint) (gdl)
#define randoGlowEnd(gdl, tint)   (gdl)
#define randoSightSize(prop, size) (size)
#else
u32  randoGlow(PropRecord *prop);
/* Around a model's draw: apply randoGlow's tint (0 emits nothing). */
Gfx *randoGlowBegin(Gfx *gdl, u32 tint);
Gfx *randoGlowEnd(Gfx *gdl, u32 tint);
/* propobj.c distance fade and culling: glowing items stay visible as far as a guard. */
f32  randoSightSize(PropRecord *prop, f32 size);
#endif

/* Mirror mode (a seed setting, PC only): each time a level is entered it is
 * randomly mirrored or not. lv.c / bondview2.c wrap the world and the sight in
 * Begin/End; the gun, watch, text and gauges are drawn normally. */
Gfx *randoMirrorBegin(Gfx *gdl);
Gfx *randoMirrorEnd(Gfx *gdl);
/* This level is mirrored right now: audio.c swaps left and right. */
s32  randoMirrorOn(void);
/* ...and the player is controlling Bond, not the watch: input.c flips turning
 * and strafing so left is still left on screen. */
s32  randoMirrorInputOn(void);

/* Set when a randomizer item is picked up; bondview2.c draws the next bottom
 * message in yellow and clears it. randoTick clears a stale flag each frame. */
extern s32 g_randoHighlightMsg;

/* Set by randoOnPickup for a silent handover of a carried item: propobj.c
 * skips the pickup sound. */
extern s32 g_randoSilentPickup;

#endif /* GE_RANDOMIZER */

#endif /* _RANDO_H_ */
