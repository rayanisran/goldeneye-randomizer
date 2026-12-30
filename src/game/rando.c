/*
 * GoldenEye randomizer runtime. See rando.h for the hook map.
 *
 * Seed file  ($S/rando/seed.bin, little-endian, written by randomizer/seedfile.py)
 *   0   "GERS"            4   u16 version      6  u8 difficulty   7 u8 options
 *   8   u32 seed lo       12  u32 seed hi      16 u32 start-level mask (SP_LEVEL bits)
 *   20  u8 aztec parent   21  u8 egypt parent  (SP level that unlocks it, 0xFF none)
 *   22  u16 item count    24  u16 loadout count 26 u16 top-up count
 *   28  u16 start pad[20]
 *   68  items, RANDO_ITEM_BYTES each:
 *       0 home  1 rectype  2 u16 homerec  4 s16 model  6 s8 weaponnum  7 kind
 *       8 place 9 mode     10 u16 ref     12 u32 flags 16 u32 flags2   20 name[40]
 *       60 u8 ammo type   61 key bit / level / letter   62 u16 ammo amount (given on
 *       pickup; body armor: its amount in percent)
 *   ..  loadout, 4 bytes each: u8 kind (0 weapon, 1 ammo), u8 id, u16 amount
 *   ..  top-ups, 6 bytes each: u8 level, u8 weapon, u8 ammo type, u8 reserved, u16 minimum
 *   ..  (optional) u16 n + new locks, 4 bytes each: u8 level, u8 key bit, u16 door record
 *   ..  (optional) u16 n + handovers, 4 bytes each: u8 level, u8 tag, u16 item index
 *       (the level's script gives Bond the object with that tag - Mishkin's safe
 *        key - so the item placed on that guard takes over the tag)
 *   ..  (optional) u8 rounds in a gun a guard drops (0 or missing: 5)
 *   ..  (optional) u32 mirrored SP levels (options bit 0x80)
 *   ..  (optional) u8 more options (OPT2_*; missing: 0)
 *   modes: 0 pad, 1 guard, 2 inside a container, 3 inside a safe (ref = the
 *   safe-link record), 4 handed over when play starts (like Q's gadgets)
 *       (entering `level` while owning `weapon` raises that ammo to `minimum`, so a
 *        gadget used up elsewhere can't leave the level it belongs to unwinnable)
 *
 * Save ($S/rando/save-<seed>.bin): RandoSave below, written whole.
 */

#include <ultra64.h>
#include <string.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include <memp.h>
#include "rando.h"
#include "bondinv.h"
#include "bondview.h"
#include "bondview_r.h"
#include "front.h"
#include "gun.h"
#include "loadobjectmodel.h"
#include "lv.h"
#include "player.h"
#include "propobj.h"
#include "objective_status.h"
#include "chr.h"
#include "model.h"
#ifdef PORT
#include <stdlib.h>
#include <time.h>
#else
/* libultra's memset is bzero(ptr, len) under another name, so memset(p, 0, n)
 * cleared nothing on the N64 (a blank EEPROM's 0xFF read as every item found).
 * Every memset here is a zero-fill. */
void bzero(void *ptr, int len);
#define memset(ptr, c, len) bzero((ptr), (len))
#endif

#ifdef GE_RANDOMIZER

int bondinvHasInvItem(ITEM_IDS item);                      /* bondinv.c, not in bondinv.h */
bool bondinvHasDualWeapon(ITEM_IDS right, ITEM_IDS left);  /* bondinv.c, not in bondinv.h */
void add_ammo_to_inventory(AMMOTYPE ammotype, int amount, int doplaysound, int dodisplaytext); /* propobj.c */
s32 get_ammo_type_for_weapon(ITEM_IDS weapon);                                               /* gunfire.c */
ITEM_IDS get_next_weapon_in_cycle_for_hand(GUNHAND hand, s32 direction);                     /* gun.c */

/* Progress log: every run appends to $S/rando/log-<seed>.txt (level entries
 * and exits, pickups, deaths, unlocks) so a stuck run can be diagnosed from
 * the file alone. Hiding places are logged as item numbers only, never
 * described. GE_RANDOLOG=1 also echoes each line to the console. */
static void randoLog(const char *fmt, ...);
#define RANDOLOG randoLog

static const char *s_levelNames[] = {
    "Dam", "Facility", "Runway", "Surface 1", "Bunker 1", "Silo", "Frigate", "Surface 2",
    "Bunker 2", "Statue", "Archives", "Streets", "Depot", "Train", "Jungle", "Control",
    "Caverns", "Cradle", "Aztec", "Egyptian",
};
/* seed difficulty byte: 0-2 as the game, 3 LTK and 4 DLTK (both the game's 007) */
#define SEEDDIFF_LTK  3
#define SEEDDIFF_DLTK 4
static const char *s_diffNames[] = { "Agent", "Secret Agent", "00 Agent", "LTK", "DLTK" };

#define RANDO_VERSION       1   /* seed file */
#define RANDO_SAVE_VERSION  5   /* 5: run timer; 4: best times (older saves load without them) */
#define RANDO_LEVELS        20
#define RANDO_MAX_ITEMS     256
#define RANDO_MAX_LOADOUT   32
#define RANDO_ITEM_BYTES    64
#define RANDO_NAME_LEN      40
#define RANDO_MAX_TOPUP     32
#define RANDO_MAX_RECORDS   1024
#define RANDO_AMMO_SLOTS    32
#define RANDO_ITEM_SLOTS    96

/* item kinds */
#define KIND_RECORD   0   /* key / objective prop: lives as a setup record */
#define KIND_INVENTORY 1  /* weapon or gadget ITEM_ID: carried in the weapon inventory */
#define KIND_CRADLEKEY 2  /* the GoldenEye Key that opens Cradle */
#define KIND_NEWKEY    3  /* key for a new lock: opens its level's locked door(s) */
#define KIND_PICKUP    4  /* a level's own body armor or floor gun: used up, never carried */
#define KIND_CLEARANCE 5  /* mission clearance: opens level `keybit` */
#define KIND_LETTER    6  /* code letter `keybit` of the code word (satellite-code goal) */

#define CODE_WORD      "JANUS"
#define CODE_LETTERS   5

#define RANDO_MAX_LOCKS 32
#define RANDO_MAX_TAGS  8
#define RANDO_MAX_SAFES 8

/* seed option bits */
#define OPT_BONUS_LEVELS   0x01
#define OPT_SHOW_HANDOVER  0x02   /* announce items handed over at level start */
#define OPT_GLOW_ITEMS     0x04   /* items still to find pulse gold, seen from afar */
#define OPT_CARRIER_GREYER 0x08   /* guards holding one are drawn slightly greyer */
#define OPT_MIRROR         0x20   /* (older seeds) each level entry randomly mirrors the level */
#define OPT_MIRROR_ALL     0x40   /* (older seeds) every level is always mirrored */
#define OPT_MIRROR_SET     0x80   /* the levels in mirrorMask are always mirrored */

#define DROP_AMMO_DEFAULT  5      /* rounds in a gun a guard drops, when the seed doesn't say */

/* more option bits (the u8 after the mirror mask) */
#define OPT2_KEEP_AMMO     0x08   /* a level left without beating it gives back the ammo used there */
#define OPT2_ARMOR_RESPAWN 0x01   /* body armor already picked up is back on every entry */
#define OPT2_JP_AUTOAIM    0x04   /* the Japanese version's wider auto-aim (lv.c) */
#define OPT2_JP_ARMOR      0x02   /* the Japanese version's rule: body armor on every difficulty (the
                                    * generator makes all of it items; placed items load on any difficulty) */
#define OPT_GOAL_CODES     0x10   /* the code letter keycards open Cradle, not beating
                                   * every level (older seeds: plus the GoldenEye Key) */

/* placement modes */
#define MODE_PAD     0
#define MODE_GUARD   1
#define MODE_INSIDE  2
#define MODE_SAFE    3
#define MODE_START   4

#define NO_PLACE     0xFF   /* place: left out of the run (original locations, no room) */

#define NOLOAD_ALL   0x000000F0  /* PROPFLAG2 don't load on Agent/SA/00/007 */
#define PLACE_FLAGS  (PROPFLAG_ASSIGNEDTOCHR | PROPFLAG_INSIDEANOTHEROBJ | PROPFLAG_UNCOLLECTABLE | PROPFLAG_00080000)
/* how an object sits on its pad: fall to ground, upside-down / rotated, scale
 * to pad bounds, absolute position */
#define SAFE_POS_FLAGS (PROPFLAG_RENDERPOSTBG | PROPFLAG_ONSCREEN | PROPFLAG_ENABLED | PROPFLAG_00000010 \
                        | PROPFLAG_00000020 | PROPFLAG_00000040 | PROPFLAG_00000080 | PROPFLAG_00001000)

typedef struct RandoItem {
    u8   home;
    u8   rectype;
    u16  homerec;
    s16  model;
    s8   weaponnum;
    u8   kind;
    u8   place;
    u8   mode;
    u16  ref;
    u32  flags;
    u32  flags2;
    char name[RANDO_NAME_LEN];
    u8   ammotype;
    u8   keybit;   /* KIND_NEWKEY: door bit it opens on its home level; KIND_CLEARANCE:
                    * the level it opens; KIND_LETTER: its place in the code word */
    u16  ammo;
} RandoItem;

typedef struct RandoLock {
    u8  level;
    u8  bit;
    u16 door;      /* door record index in that level */
} RandoLock;

typedef struct RandoTag {
    u8  level;
    u8  tag;
    u16 item;
} RandoTag;

typedef struct RandoLoadout {
    u8  kind;
    u8  id;
    u16 amount;
} RandoLoadout;

typedef struct RandoTopup {
    u8  level;
    u8  weapon;
    u8  ammotype;
    u16 minimum;
} RandoTopup;

typedef struct RandoSave {
    char magic[4];
    u32  version;
    u32  seedlo, seedhi;
    u32  beaten;                      /* SP_LEVEL bits */
    u32  found[RANDO_MAX_ITEMS / 32];
    f32  health, armour;
    u32  weapons[RANDO_ITEM_SLOTS / 32];
    s32  ammo[RANDO_AMMO_SLOTS];
    u32  duals[RANDO_ITEM_SLOTS / 32];  /* dual-wield pairs owned (same gun both hands) */
    s8   equipped[2];                   /* right, left held at the end of the last level */
    u8   pad[2];
    u16  besttime[RANDO_LEVELS];        /* seconds, 0 = not finished yet (version 4) */
    u32  runms;                         /* run timer, ms (version 5) */
    u32  runflags;                      /* RUN_* */
} RandoSave;

/* Run timer: starts when the run's first level starts, counts real time while
 * the game is open (menus included, game closed not), stops when Cradle is
 * beaten. RUN_NOTIMER: a run from before the timer existed, none to show. */
#define RUN_STARTED   0x01
#define RUN_FINISHED  0x02
#define RUN_NOTIMER   0x04

static struct {
    s32 tried, loaded;
    u8  difficulty, options;
    u32 seedlo, seedhi;
    u32 startmask;
    u8  bonusparent[2];
    u16 startpad[RANDO_LEVELS];
    s32 nitems, nloadout, ntopup, nlocks;
    RandoItem items[RANDO_MAX_ITEMS];
    RandoLoadout loadout[RANDO_MAX_LOADOUT];
    RandoTopup topup[RANDO_MAX_TOPUP];
    RandoLock locks[RANDO_MAX_LOCKS];
    s32 ntags;
    RandoTag tags[RANDO_MAX_TAGS];
    u8  dropAmmo;                       /* rounds in a gun a guard drops */
    u32 mirrorMask;                     /* OPT_MIRROR_SET: SP levels always mirrored */
    u8  options2;                       /* OPT2_* */
} s_seed;

static RandoSave s_save;

/* live state for the level being played */
static s32 s_level = -1;              /* SP_LEVEL being played, -1 none */
static s32 s_completed;
static s32 s_died;
static u8 *s_propBase, *s_propEnd;    /* this level's setup records (vanilla + added) */
static u32 s_offsets[RANDO_MAX_RECORDS];  /* byte offset of each record from s_propBase */
static s32 s_nrec;
static struct { s32 link; s16 pad; } s_safes[RANDO_MAX_SAFES];   /* where each safe's contents sit */
static s32 s_nsafes;
static s32 s_playStarted;             /* intro over: handed-over items may be collected */
static s32 s_mirror;                  /* this entry into the level is mirrored */
static s32 s_cradleOpenAtEntry;       /* Cradle's fanfare plays on the completion that opened it */
static ObjectRecord *s_dropFollower;  /* dropped wherever the script drops its object (isScriptDrop) */

/* Tags a level's script moves into reach (Statue's flight recorder, dropped
 * at one of nine pads when Natalya's timer runs out). The item placed at that
 * object's spot goes with it; the tag itself stays, objectives check it. */
static s32 isScriptDrop(s32 lvl, s32 tag)
{
    return lvl == SP_LEVEL_STATUE && tag == 1;
}

ObjectRecord *randoScriptDropFollower(s32 tag)
{
    return s_level >= 0 && isScriptDrop(s_level, tag) ? s_dropFollower : NULL;
}

s32 g_randoHighlightMsg;
s32 g_randoSilentPickup;
static s32 s_snapValid;
static u32 s_snapWeapons[RANDO_ITEM_SLOTS / 32];
static u32 s_snapDuals[RANDO_ITEM_SLOTS / 32];
static s8  s_held[2];                 /* right, left: the guns in hand the last time Bond was in control */
static s32 s_heldValid;
static s32 s_snapAmmo[RANDO_AMMO_SLOTS];

/* OPT2_KEEP_AMMO: until the level is beaten, the save never holds less ammo
 * than s_entryAmmo: what Bond came in with, plus what came with the items
 * found on this visit (they are gone for good, so dying after using up mines
 * found here would lose them). Ammo from guards and crates isn't added: it is
 * there again next time. */
static s32 s_entryAmmo[RANDO_AMMO_SLOTS];
static s32 s_foundAmmoFrom[RANDO_AMMO_SLOTS];   /* held just before this frame's finds */
static s32 s_foundAmmo;                         /* an item was found this frame */
static f32 s_snapHealth, s_snapArmour;
static s32 s_tickCount;

static struct {
    ObjectRecord *rec;
    s16 item;
    s16 appended;   /* record added by the randomizer (not the level's own) */
    s16 carried;    /* already found: handed over silently when play starts */
    s16 atstart;    /* MODE_START: handed over when play starts, like Q's gadgets */
    s32 recindex;   /* its record number in this level */
} s_tracked[RANDO_MAX_ITEMS];
static s32 s_ntracked;
static char s_invNames[RANDO_MAX_ITEMS][RANDO_NAME_LEN];   /* watch names of added records */

static s32 randoIoLoadSeed(u8 *buf, s32 max);
#ifndef PORT
static s32 s_logOn;                  /* test ROM token -rlog */
static s32 s_ramLog;                 /* test ROM token -rram: the log goes to RAM_LOG (emulators without IS-Viewer) */
static s32 s_unlockAll;              /* test ROM token -runlock: every level open */
static s32 s_savePending;            /* something changed since the last write */
static s32 s_leaving;                /* a level is being left: one more frame of it is coming */
static s32 s_listAll;                /* test ROM token -rlistall: item list open on every screen */
static void ramLogBeat(s32 where);
#define RAM_LOG       0x807F0000     /* -rram: 64 KB at the top of the Expansion Pak */
#define RAM_LOG_SIZE  0x10000
#define RAM_LOG_TEXT  0x40
#endif
static s32 randoIoLoadSave(RandoSave *save);
static void randoIoWriteSave(const RandoSave *save);
#ifdef PORT
static void randoIoSaveTimer(u32 runms, u32 runflags);
#endif

/* ------------------------------------------------------------ run timer */

static u64 s_timerBase;   /* clock (us) up to which s_save.runms is counted */
static s32 s_timerLive;   /* counting this session */

static u64 nowUs(void)
{
#ifdef PORT
    return (u64)osGetTime();                    /* the port's clock is in microseconds */
#else
    return OS_CYCLES_TO_USEC(osGetTime());
#endif
}

/* add the time since the last fold to s_save.runms */
static void timerFold(void)
{
    u64 now, ms;

    if (!s_timerLive)
    {
        return;
    }
    now = nowUs();
    ms = (now - s_timerBase) / 1000;
    s_save.runms += (u32)ms;
    s_timerBase += ms * 1000;
}

static void timerStart(void)
{
    s_timerBase = nowUs();
    s_timerLive = TRUE;
}

#ifdef PORT
static void timerAtExit(void)
{
    /* closing the game: keep the time counted since the last save write */
    if (s_timerLive)
    {
        timerFold();
        randoIoSaveTimer(s_save.runms, s_save.runflags);
    }
}
#endif

#define saveNow() (timerFold(), randoIoWriteSave(&s_save))

/* A find. On the N64 it is only written when the watch is opened or the level
 * is left: writing it at once froze the game for 0.1 to 0.3 s at every pickup. */
#ifdef PORT
#define saveFind() saveNow()
#else
#define saveFind() (s_savePending = TRUE)
#endif

/* ------------------------------------------------------------ helpers */

static u16 rd16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static u32 rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

static s32 bitGet(const u32 *bits, s32 i) { return (bits[i >> 5] >> (i & 31)) & 1; }
static void bitSet(u32 *bits, s32 i) { bits[i >> 5] |= 1u << (i & 31); }

static s32 itemFound(s32 i) { return bitGet(s_save.found, i); }

/* Is item i gone from where it was placed? Found items are, except body armor
 * with OPT2_ARMOR_RESPAWN: it lies there again on every entry (it still counts
 * as found, and picking it up again just gives the armor). */
static s32 itemTaken(s32 i)
{
    if ((s_seed.options2 & OPT2_ARMOR_RESPAWN) && s_seed.items[i].kind == KIND_PICKUP
        && s_seed.items[i].rectype == PROPDEF_ARMOUR)
    {
        return FALSE;
    }
    return itemFound(i);
}

/* Ammo types that carry between levels: ordinary ammo (9mm..golden bullets)
 * AND gadget charges past AMMOTYPE_GLOBAL_MAX: laser/magnet watch energy,
 * camera film, bugs, plastique. Only the GoldenEye-key, tank and token
 * pseudo-ammo stay out. (Gadget ammo used to reset to 0 on every level:
 * laser watch empty on Aztec, 10-30 playtest.) */
static s32 carriedAmmo(s32 type)
{
    return type >= 1 && type < AMMOTYPE_MAX && type < RANDO_AMMO_SLOTS
        && type != AMMO_GEKEY && type != AMMO_TANK && type != AMMO_TOKEN;
}

static void appendNum(char *buf, s32 n)
{
    char tmp[12];
    s32 len = 0;

    if (n < 0)
    {
        strcat(buf, "-");
        n = -n;
    }
    do
    {
        tmp[len++] = '0' + n % 10;
        n /= 10;
    } while (n > 0 && len < 11);
    buf += strlen(buf);
    while (len > 0)
    {
        *buf++ = tmp[--len];
    }
    *buf = '\0';
}

/* "weapons 4 8 38 | ammo 1:21 5:10 | holding 8/0 | health 0.75 armour 0.00" */
static void logInventory(const char *what)
{
    /* static and sized for every slot full: 384 bytes on the stack could
     * overflow with a big inventory */
    static char inv[1100];
    s32 i;

#ifndef PORT
    if (!s_logOn)
    {
        return;   /* the cartridge only logs on test ROMs */
    }
#endif
    inv[0] = '\0';
    strcat(inv, "weapons");
    for (i = ITEM_KNIFE; i < RANDO_ITEM_SLOTS; i++)
    {
        if (bitGet(s_save.weapons, i))
        {
            strcat(inv, " ");
            appendNum(inv, i);
            if (bitGet(s_save.duals, i))
            {
                strcat(inv, "x2");
            }
        }
    }
    strcat(inv, " | ammo");
    for (i = 1; i < RANDO_AMMO_SLOTS; i++)
    {
        if (s_save.ammo[i] != 0)
        {
            strcat(inv, " ");
            appendNum(inv, i);
            strcat(inv, ":");
            appendNum(inv, s_save.ammo[i]);
        }
    }
    strcat(inv, " | holding ");
    appendNum(inv, s_save.equipped[0]);
    strcat(inv, "/");
    appendNum(inv, s_save.equipped[1]);
#ifdef PORT
    RANDOLOG("    %s: %s | health %.2f armour %.2f\n", what, inv, s_save.health, s_save.armour);
#else
    RANDOLOG("    %s: %s | health %d%% armour %d%%\n", what, inv, (int)(s_save.health * 100), (int)(s_save.armour * 100));
#endif
}

static s32 levelEnabled(s32 lvl)
{
    if (lvl == SP_LEVEL_AZTEC || lvl == SP_LEVEL_EGYPT)
    {
        return (s_seed.options & OPT_BONUS_LEVELS) != 0;
    }
    return lvl >= SP_LEVEL_DAM && lvl < SP_LEVEL_AZTEC;
}

/* Only older seeds have a GoldenEye Key; without one Cradle needs no key. */
static s32 hasCradleKey(void)
{
    s32 i, any = FALSE;

    for (i = 0; i < s_seed.nitems; i++)
    {
        if (s_seed.items[i].kind == KIND_CRADLEKEY)
        {
            if (itemFound(i))
            {
                return TRUE;
            }
            any = TRUE;
        }
    }
    return !any;
}

/* Found items of a kind, by key bit: letters of the code word, clearances. */
static u32 foundKeybitsNow(s32 kind)
{
    u32 bits = 0;
    s32 i;

    for (i = 0; i < s_seed.nitems; i++)
    {
        if (s_seed.items[i].kind == kind && s_seed.items[i].keybit < 32 && itemFound(i))
        {
            bits |= 1u << s_seed.items[i].keybit;
        }
    }
    return bits;
}

/* The level screen asks for every level several times a frame, and going
 * through all the items each time is slow on the N64: only done again when an
 * item was found. */
static u32 foundKeybits(s32 kind)
{
    static RandoSave at;
    static u32 letters, clearances;
    static s32 valid;
    s32 i, same = valid && at.seedlo == s_save.seedlo && at.seedhi == s_save.seedhi;

    for (i = 0; same && i < RANDO_MAX_ITEMS / 32; i++)
    {
        same = at.found[i] == s_save.found[i];
    }
    if (!same)
    {
        letters = foundKeybitsNow(KIND_LETTER);
        clearances = foundKeybitsNow(KIND_CLEARANCE);
        at = s_save;
        valid = TRUE;
    }
    return kind == KIND_LETTER ? letters : clearances;
}

static s32 lettersFound(void)
{
    u32 bits = foundKeybits(KIND_LETTER);
    s32 n = 0;

    while (bits)
    {
        n += bits & 1;
        bits >>= 1;
    }
    return n;
}

/* Cradle needs no GoldenEye Key any more (11-15, his call), older seeds included:
 * a key found there is just a key. */
static s32 cradleUnlocked(void)
{
    s32 lvl;

    if (s_seed.options & OPT_GOAL_CODES)
    {
        return lettersFound() == CODE_LETTERS;
    }
    for (lvl = 0; lvl < RANDO_LEVELS; lvl++)
    {
        if (lvl != SP_LEVEL_CRADLE && levelEnabled(lvl) && !bitGet(&s_save.beaten, lvl))
        {
            return FALSE;
        }
    }
    return TRUE;
}

static s32 levelUnlocked(s32 lvl)
{
    if (!levelEnabled(lvl))
    {
        return FALSE;
    }
#ifndef PORT
    if (s_unlockAll)
    {
        return TRUE;
    }
#endif
    if (lvl == SP_LEVEL_CRADLE)
    {
        return cradleUnlocked();
    }
    if ((s_seed.startmask & (1u << lvl)) || (foundKeybits(KIND_CLEARANCE) & (1u << lvl)))
    {
        return TRUE;   /* open from the start, or its clearance found */
    }
    if (lvl == SP_LEVEL_AZTEC || lvl == SP_LEVEL_EGYPT)
    {
        u8 parent = s_seed.bonusparent[lvl - SP_LEVEL_AZTEC];
        return parent < RANDO_LEVELS && bitGet(&s_save.beaten, parent);
    }
    return lvl > SP_LEVEL_DAM && bitGet(&s_save.beaten, lvl - 1);
}

static s32 currentSoloLevel(void)
{
    if (briefingpage < 0 || getPlayerCount() != 1)
    {
        return -1;
    }
    return mission_folder_setup_entries[briefingpage].mission_num;
}

/* ------------------------------------------------------------ load */

static void randoLoad(void)
{
    static u8 buf[68 + RANDO_MAX_ITEMS * RANDO_ITEM_BYTES + RANDO_MAX_LOADOUT * 4 + RANDO_MAX_TOPUP * 6
                  + 2 + RANDO_MAX_LOCKS * 4 + 2 + RANDO_MAX_TAGS * 4 + 4];
    s32 len, i, off;

    s_seed.tried = TRUE;
    len = randoIoLoadSeed(buf, sizeof(buf));

    if (len < 68 || memcmp(buf, "GERS", 4) != 0 || rd16(buf + 4) != RANDO_VERSION)
    {
        return;
    }

    s_seed.difficulty = buf[6];
    s_seed.options = buf[7];
    s_seed.seedlo = rd32(buf + 8);
    s_seed.seedhi = rd32(buf + 12);
    s_seed.startmask = rd32(buf + 16);
    s_seed.bonusparent[0] = buf[20];
    s_seed.bonusparent[1] = buf[21];
    s_seed.nitems = rd16(buf + 22);
    s_seed.nloadout = rd16(buf + 24);
    s_seed.ntopup = rd16(buf + 26);

    if (s_seed.nitems > RANDO_MAX_ITEMS || s_seed.nloadout > RANDO_MAX_LOADOUT || s_seed.ntopup > RANDO_MAX_TOPUP
        || len < 68 + s_seed.nitems * RANDO_ITEM_BYTES + s_seed.nloadout * 4 + s_seed.ntopup * 6)
    {
        return;
    }

    for (i = 0; i < RANDO_LEVELS; i++)
    {
        s_seed.startpad[i] = rd16(buf + 28 + i * 2);
    }

    off = 68;
    for (i = 0; i < s_seed.nitems; i++, off += RANDO_ITEM_BYTES)
    {
        RandoItem *it = &s_seed.items[i];
        const u8 *p = buf + off;

        it->home = p[0];
        it->rectype = p[1];
        it->homerec = rd16(p + 2);
        it->model = (s16)rd16(p + 4);
        it->weaponnum = (s8)p[6];
        it->kind = p[7];
        it->place = p[8];
        it->mode = p[9];
        it->ref = rd16(p + 10);
        it->flags = rd32(p + 12);
        it->flags2 = rd32(p + 16);
        memcpy(it->name, p + 20, RANDO_NAME_LEN);
        it->name[RANDO_NAME_LEN - 1] = '\0';
        it->ammotype = p[60];
        it->keybit = p[61];
        it->ammo = rd16(p + 62);
    }

    for (i = 0; i < s_seed.nloadout; i++, off += 4)
    {
        s_seed.loadout[i].kind = buf[off];
        s_seed.loadout[i].id = buf[off + 1];
        s_seed.loadout[i].amount = rd16(buf + off + 2);
    }

    for (i = 0; i < s_seed.ntopup; i++, off += 6)
    {
        s_seed.topup[i].level = buf[off];
        s_seed.topup[i].weapon = buf[off + 1];
        s_seed.topup[i].ammotype = buf[off + 2];
        s_seed.topup[i].minimum = rd16(buf + off + 4);
    }

    /* new locks (optional section: older seed files end before it) */
    s_seed.nlocks = 0;
    if (off + 2 <= len)
    {
        s32 n = rd16(buf + off);

        off += 2;
        for (i = 0; i < n && i < RANDO_MAX_LOCKS && off + 4 <= len; i++, off += 4)
        {
            s_seed.locks[i].level = buf[off];
            s_seed.locks[i].bit = buf[off + 1];
            s_seed.locks[i].door = rd16(buf + off + 2);
            s_seed.nlocks++;
        }
        off += (n - i) * 4;   /* skip any beyond the table */
    }

    /* scripted handovers (optional section) */
    s_seed.ntags = 0;
    if (off + 2 <= len)
    {
        s32 n = rd16(buf + off);

        off += 2;
        for (i = 0; i < n && i < RANDO_MAX_TAGS && off + 4 <= len; i++, off += 4)
        {
            s_seed.tags[i].level = buf[off];
            s_seed.tags[i].tag = buf[off + 1];
            s_seed.tags[i].item = rd16(buf + off + 2);
            s_seed.ntags++;
        }
        off += (n - i) * 4;   /* skip any beyond the table */
    }

    /* settings (optional section): u8 rounds in a gun a guard drops. Older
     * seed files end before it; the N64 reads zeros past the seed. */
    s_seed.dropAmmo = DROP_AMMO_DEFAULT;
    if (off + 1 <= len && buf[off] != 0)
    {
        s_seed.dropAmmo = buf[off];
    }
    off += 1;
    /* u32 mask of the levels mirror mode always mirrors (options bit 0x80) */
    s_seed.mirrorMask = 0;
    if (off + 4 <= len)
    {
        s_seed.mirrorMask = (u32)buf[off] | ((u32)buf[off + 1] << 8) | ((u32)buf[off + 2] << 16) | ((u32)buf[off + 3] << 24);
    }
    off += 4;
    /* u8 more options (OPT2_*): the options byte at 7 is full */
    s_seed.options2 = 0;
    if (off + 1 <= len)
    {
        s_seed.options2 = buf[off];
    }
    off += 1;

    if (!randoIoLoadSave(&s_save) || memcmp(s_save.magic, "GERV", 4) != 0
        || (s_save.version != RANDO_SAVE_VERSION && s_save.version != 4 && s_save.version != 3)
        || s_save.seedlo != s_seed.seedlo || s_save.seedhi != s_seed.seedhi)
    {
        /* new run: starting loadout from the seed, full health, no armour */
        memset(&s_save, 0, sizeof(s_save));
        memcpy(s_save.magic, "GERV", 4);
        s_save.version = RANDO_SAVE_VERSION;
        s_save.seedlo = s_seed.seedlo;
        s_save.seedhi = s_seed.seedhi;
        s_save.health = 1.0f;
        s_save.equipped[0] = ITEM_NOTHING;
        s_save.equipped[1] = ITEM_NOTHING;

        for (i = 0; i < s_seed.nloadout; i++)
        {
            RandoLoadout *l = &s_seed.loadout[i];

            if (l->kind == 0 && l->id < RANDO_ITEM_SLOTS)
            {
                bitSet(s_save.weapons, l->id);
            }
            else if (l->kind == 1 && l->id < RANDO_AMMO_SLOTS)
            {
                s_save.ammo[l->id] += l->amount;
            }
        }

        saveNow();
    }
    if (s_save.version != RANDO_SAVE_VERSION)
    {
        /* a run saved before the run timer: no time to show for it */
        s_save.runms = 0;
        s_save.runflags = (s_save.beaten || s_save.found[0] || s_save.found[1]) ? RUN_NOTIMER : 0;
    }
    s_save.version = RANDO_SAVE_VERSION;   /* a run saved before best times: none yet */
    if ((s_save.runflags & (RUN_STARTED | RUN_FINISHED | RUN_NOTIMER)) == RUN_STARTED)
    {
        timerStart();   /* a run in progress: the clock runs while the game is open */
    }
#ifdef PORT
    atexit(timerAtExit);
#endif

    s_seed.loaded = TRUE;
    {
        char open[256] = "", done[256] = "";
        s32 nfound = 0, nplaced = 0;

        for (i = 0; i < RANDO_LEVELS; i++)
        {
            if (bitGet(&s_save.beaten, i))
            {
                strcat(done, s_levelNames[i]);
                strcat(done, ", ");
            }
            else if (levelUnlocked(i))
            {
                strcat(open, s_levelNames[i]);
                strcat(open, ", ");
            }
        }
        for (i = 0; i < s_seed.nitems; i++)
        {
            /* left out of the run (original locations): listed only so its own
             * record stays unloaded */
            if (s_seed.items[i].place != NO_PLACE)
            {
                nplaced++;
                nfound += itemFound(i);
            }
        }
        RANDOLOG("=== seed %08x%08x loaded (%s, %d items). Items found %d/%d. Beaten: %s Unlocked: %s\n",
                 s_seed.seedhi, s_seed.seedlo, s_diffNames[s_seed.difficulty <= SEEDDIFF_DLTK ? s_seed.difficulty : 0], nplaced,
                 nfound, nplaced, done[0] ? done : "none. ", open[0] ? open : "none");
        RANDOLOG("    guards' dropped guns hold %d rounds; mirror mode %s; body armor %s\n", s_seed.dropAmmo,
                 (s_seed.options & OPT_MIRROR_SET) ? "on (seeded levels)" : (s_seed.options & OPT_MIRROR_ALL) ? "every level"
                 : (s_seed.options & OPT_MIRROR) ? "random" : "off",
                 (s_seed.options2 & OPT2_ARMOR_RESPAWN) ? "respawns" : "is gone once taken");
        if (s_seed.options2 & OPT2_JP_ARMOR)
        {
            RANDOLOG("    Japanese version body armor: every armor on every difficulty\n");
        }
        if (s_seed.options2 & OPT2_JP_AUTOAIM)
        {
            RANDOLOG("    Japanese version auto-aim\n");
        }
        if (s_seed.options2 & OPT2_KEEP_AMMO)
        {
            RANDOLOG("    ammo used in a level comes back if it isn't beaten\n");
        }
    }
}

s32 randoActive(void)
{
    if (!s_seed.tried)
    {
        randoLoad();
    }
    return s_seed.loaded;
}

/* An item is being found for the first time: what it gives counts as ammo Bond
 * came in with. The ammo comes from the game's own pickup or from the item's
 * record, after this, so foundAmmoTick counts it on the next frame. */
static void foundAmmoStart(void)
{
    s32 i;

    if (s_foundAmmo)
    {
        return;   /* a second find in the same frame: counted together */
    }
    for (i = 0; i < RANDO_AMMO_SLOTS; i++)
    {
        s_foundAmmoFrom[i] = carriedAmmo(i) ? currentPlayerGetAmmoCount(i) : 0;
    }
    s_foundAmmo = TRUE;
}

static void foundAmmoTick(void)
{
    s32 i;

    if (!s_foundAmmo)
    {
        return;
    }
    s_foundAmmo = FALSE;
    for (i = 0; i < RANDO_AMMO_SLOTS; i++)
    {
        s32 gained = carriedAmmo(i) ? currentPlayerGetAmmoCount(i) - s_foundAmmoFrom[i] : 0;

        if (gained > 0)
        {
            s_entryAmmo[i] += gained;
        }
    }
}

/* ------------------------------------------------------------ level load */

static s32 recordBytes(s32 type)
{
    PropDefHeaderRecord hdr;

    memset(&hdr, 0, sizeof(hdr));
    hdr.type = type;
    return sizepropdef(&hdr) * 4;
}

/* Record length as the randomizer numbers records (the setup files and the PC
 * port). The N64 game's own sizepropdef takes an objective "copy item" record
 * (Bunker 1's GoldenEye key copy) as 1 word and its other 2 words as a record
 * of their own, so on the cartridge every later Bunker 1 record was one off:
 * a moved-away key's "don't load" flags went into the next record's header,
 * the level's teardown walk then lost its place and quitting Bunker 1 crashed
 * (11-30). Only the randomizer's own numbering changes; the game still walks
 * the records its way, and records after this one shift alike in both. */
static s32 recordWords(PropDefHeaderRecord *p)
{
#ifndef PORT
    if (p->type == PROPDEF_OBJECTIVE_COPY_ITEM)
    {
        return 3;
    }
#endif
    return sizepropdef(p);
}

/* MODE_SAFE: the item sits where the safe's own contents were, and the safe's
 * link record points at it instead, so it stays locked in until the safe is
 * opened. Returns the pad. */
static s32 safeLink(s32 link, s32 recindex)
{
    s32 i;

    for (i = 0; i < s_nsafes; i++)
    {
        if (s_safes[i].link == link)
        {
            ((struct SafeObjectRecord *)(s_propBase + s_offsets[link]))->Index1 = recindex - link;
            RANDOLOG("    safe (link %d) now holds record %d\n", link, recindex);
            return s_safes[i].pad;
        }
    }
    return 0;
}

static void placeRecord(ObjectRecord *rec, const RandoItem *it, s32 recindex)
{
    rec->flags &= ~PLACE_FLAGS;
    rec->flags2 &= ~NOLOAD_ALL;
    if (rec->type == PROPDEF_PROP)
    {
        /* Objective props need the "can be picked up" flag to be collected by
         * walking over them. Statue's flight recorder has none (a Statue script
         * hands it over), so away from Statue it could not be picked up. */
        rec->flags |= PROPFLAG_00040000;
    }

    switch (it->mode)
    {
        case MODE_GUARD:
            rec->flags |= PROPFLAG_ASSIGNEDTOCHR;
            /* Mishkin never drops the Archives safe key (a script hands it over):
             * any other guard has to */
            rec->flags &= ~PROPFLAG_AIUNDROPPABLE;
            rec->flags2 |= NOLOAD_ALL;   /* randoGiveToGuards creates it */
            rec->pad = it->ref;
            break;
        case MODE_INSIDE:
            rec->flags |= PROPFLAG_INSIDEANOTHEROBJ;
            rec->pad = (s16)(it->ref - recindex);
            break;
        case MODE_SAFE:
            /* held in place at the pad like every vanilla safe's contents ("in
             * air"); an item's own "fall to ground" dropped it onto the top of
             * the safe instead (Depot safe key, 10-31) */
            rec->flags &= ~SAFE_POS_FLAGS;
            rec->flags |= PROPFLAG_00000008;
            rec->pad = safeLink(it->ref, recindex);
            break;
        case MODE_START:
            rec->pad = s_seed.startpad[s_level];
            break;
        default:
            rec->pad = it->ref;
            break;
    }
}

static void buildRecord(ObjectRecord *rec, const RandoItem *it, s32 recindex, s32 bytes)
{
    u32 damagebits = 1000u << 16; /* what every vanilla collectable carries in this slot */

    memset(rec, 0, bytes);
    rec->extrascale = 256;
    rec->type = it->rectype;
    rec->obj = it->model;
    rec->flags = it->flags;
    rec->flags2 = it->flags2;
    memcpy(&rec->damage, &damagebits, sizeof(damagebits));

    if (it->rectype == PROPDEF_COLLECTABLE)
    {
        WeaponObjRecord *w = (WeaponObjRecord *)rec;

        w->weaponnum = it->weaponnum;
        w->LinkedWeaponType = -1;
        w->timer = -1;
    }
    else if (it->rectype == PROPDEF_ARMOUR)
    {
        /* raw as in a setup: level load turns 65536 into 1.0 */
        *(s32 *)&((BodyArmourRecord *)rec)->initialamount = it->ammo * 65536 / 100;
    }
    else if (it->rectype == PROPDEF_KEY)
    {
        /* a key away from home opens nothing; a new-lock key opens its level's door */
        ((KeyRecord *)rec)->keyflags = (it->kind == KIND_NEWKEY && it->home == s_level) ? it->keybit : 0;
    }

    placeRecord(rec, it, recindex);
}

static void track(ObjectRecord *rec, s32 item, s32 appended, s32 carried, s32 recindex)
{
    if (s_ntracked < RANDO_MAX_ITEMS)
    {
        s_tracked[s_ntracked].rec = rec;
        s_tracked[s_ntracked].item = item;
        s_tracked[s_ntracked].appended = appended;
        s_tracked[s_ntracked].carried = carried;
        s_tracked[s_ntracked].atstart = !carried && s_seed.items[item].mode == MODE_START;
        s_tracked[s_ntracked].recindex = recindex;
        s_ntracked++;
    }
}

/* Does this level get an added record for item i? *carried = it is a copy of
 * something already found, handed over at the start so everything collected
 * shows in the inventory on every level (keys from elsewhere open nothing). */
static s32 appendWanted(const RandoItem *it, s32 i, s32 lvl, s32 *carried)
{
    *carried = FALSE;
    if (!itemTaken(i))
    {
        return it->place == lvl && !((it->kind == KIND_RECORD || it->kind == KIND_PICKUP) && it->home == lvl);
    }
    if (it->rectype == PROPDEF_COLLECTABLE)
    {
        /* a found weapon (the Golden Gun) is already carried in by the weapon
         * inventory; force-picking up a copy freed its prop under the handover
         * and crashed on entering the next level (10-31) */
        return FALSE;
    }
    if ((it->kind == KIND_RECORD && it->home != lvl)
        || it->kind == KIND_NEWKEY                                    /* no vanilla record: always a copy */
        || (it->kind == KIND_CRADLEKEY && lvl != SP_LEVEL_BUNKER1))   /* Bunker 1 checks for a GoldenEye Key */
    {
        *carried = TRUE;
        return TRUE;
    }
    return FALSE;
}

/* Short watch-inventory name from the pickup text: "Picked up the clearance
 * A keycard." -> "Clearance A keycard\n". Game text ends every entry with a
 * newline and the watch list stops drawing there; without it the next name
 * in memory ran onto the same line (10-30 playtest). */
static void shortName(char *out, const char *pickup)
{
    const char *s = pickup;
    s32 n;

    if (strncmp(s, "Picked up ", 10) == 0) s += 10;
    if (strncmp(s, "the ", 4) == 0) s += 4;
    else if (strncmp(s, "a ", 2) == 0) s += 2;
    else if (strncmp(s, "an ", 3) == 0) s += 3;
    strncpy(out, s, RANDO_NAME_LEN - 2);
    out[RANDO_NAME_LEN - 2] = '\0';
    n = strlen(out);
    if (n > 0 && out[n - 1] == '.') out[--n] = '\0';
    if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 'a' - 'A';
    out[n] = '\n';
    out[n + 1] = '\0';
}

/* Mirror mode: the levels the seed picked are mirrored every time. (Older
 * seeds: "every level", or "random", decided afresh on every entry.)
 * GE_RANDO_MIRROR=0/1 forces it (tests). */
static s32 rollMirror(void)
{
#ifdef PORT
    static u32 state;
    const char *force = getenv("GE_RANDO_MIRROR");

    if (force)
    {
        return force[0] == '1';
    }
    if (s_seed.options & OPT_MIRROR_SET)
    {
        return s_level >= 0 && s_level < 32 && ((s_seed.mirrorMask >> s_level) & 1);
    }
    if (s_seed.options & OPT_MIRROR_ALL)
    {
        return TRUE;
    }
    if (!(s_seed.options & OPT_MIRROR))
    {
        return FALSE;
    }
    if (state == 0)
    {
        state = (u32)time(NULL) ^ ((u32)clock() << 12) ^ 0x9E3779B9u;
    }
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (state >> 16) & 1;
#else
    return FALSE;   /* the N64 build has no mirror path */
#endif
}

void randoPatchSetup(s32 stageId)
{
    u32 *offsets = s_offsets;
    PropDefHeaderRecord *p;
    u8 *base, *newbase;
    s32 nrec, used, endbytes, extra, lvl, i, appendidx;

    s_ntracked = 0;
    s_level = -1;
    s_mirror = FALSE;
    s_completed = FALSE;
    s_snapValid = FALSE;
    s_heldValid = FALSE;
    s_tickCount = 0;
    s_propBase = s_propEnd = NULL;
    s_dropFollower = NULL;
    s_playStarted = FALSE;

    lvl = currentSoloLevel();
    if (getPlayerCount() == 1 && (briefingpage < 0 || mission_folder_setup_entries[briefingpage].stage_id != stageId))
    {
        /* booted straight into the stage (N64 test ROMs: -level_NN): the
         * developer boot looks the stage id up as a mission number, so the
         * page is missing or another level's (Bunker 1, stage 9, got
         * Statue's): find the stage's solo level by its id */
        lvl = -1;
        for (i = 0; mission_folder_setup_entries[i].folder_text_preset != 0; i++)
        {
            if (mission_folder_setup_entries[i].stage_id == stageId && mission_folder_setup_entries[i].type == MISSION_PART)
            {
                lvl = mission_folder_setup_entries[i].mission_num;
                break;
            }
        }
    }
    s_cradleOpenAtEntry = randoActive() && cradleUnlocked();
    if (!randoActive() || lvl < 0 || g_CurrentSetup.propDefs == NULL)
    {
        return;
    }
    s_level = lvl;
    s_mirror = rollMirror();

    base = (u8 *)g_CurrentSetup.propDefs;
    nrec = 0;
    for (p = (PropDefHeaderRecord *)base; p->type != PROPDEF_END; p = (PropDefHeaderRecord *)((u32 *)p + recordWords(p)))
    {
        if (nrec < RANDO_MAX_RECORDS)
        {
            offsets[nrec] = (u8 *)p - base;
        }
        nrec++;
    }
    used = (u8 *)p - base;
    endbytes = sizepropdef(p) * 4;

    if (nrec > RANDO_MAX_RECORDS)
    {
        return;
    }

    /* items the randomizer adds to this level: placed here, not found yet,
     * and not simply a vanilla record of this level being moved */
    extra = 0;
    for (i = 0; i < s_seed.nitems; i++)
    {
        s32 carried;

        if (appendWanted(&s_seed.items[i], i, lvl, &carried))
        {
            extra += recordBytes(s_seed.items[i].rectype);
        }
    }

    newbase = base;
    if (extra > 0)
    {
        /* the bump allocator doesn't round: an odd size left every later
         * allocation of the level misaligned for DMA (the N64 hung) */
        newbase = mempAllocBytesInBank((used + extra + endbytes + 15) & ~15, MEMPOOL_STAGE);
        memcpy(newbase, base, used);
        memcpy(newbase + used + extra, base + used, endbytes);
        g_CurrentSetup.propDefs = (void *)newbase;
    }
    s_propBase = newbase;
    s_propEnd = newbase + used + extra + endbytes;
    s_nrec = nrec;

    /* where each safe's contents sit, read before any record moves */
    s_nsafes = 0;
    for (i = 0; i < nrec && s_nsafes < RANDO_MAX_SAFES; i++)
    {
        struct SafeObjectRecord *link = (struct SafeObjectRecord *)(newbase + offsets[i]);

        if (link->type == PROPDEF_SAFE_ITEM && i + link->Index1 >= 0 && i + link->Index1 < nrec)
        {
            s_safes[s_nsafes].link = i;
            s_safes[s_nsafes].pad = ((ObjectRecord *)(newbase + offsets[i + link->Index1]))->pad;
            s_nsafes++;
        }
    }

    /* new locks: normally-open doors that now need this level's new key */
    for (i = 0; i < s_seed.nlocks; i++)
    {
        RandoLock *lk = &s_seed.locks[i];

        if (lk->level == lvl && lk->door < nrec)
        {
            DoorRecord *door = (DoorRecord *)(newbase + offsets[lk->door]);

            if (door->type == PROPDEF_DOOR)
            {
                door->keyflags |= lk->bit;
                RANDOLOG("    new lock: record %d now needs key bit %d\n", lk->door, lk->bit);
            }
        }
    }

    /* vanilla records of shuffled items that belong to this level */
    for (i = 0; i < s_seed.nitems; i++)
    {
        RandoItem *it = &s_seed.items[i];
        ObjectRecord *rec;

        if (it->home != lvl || it->homerec >= nrec)
        {
            continue;
        }
        rec = (ObjectRecord *)(newbase + offsets[it->homerec]);

        if (it->kind == KIND_RECORD && itemFound(i))
        {
            /* carried in from another level: hand it over at the start pad */
            RandoItem given = *it;
            given.mode = MODE_PAD;
            given.ref = s_seed.startpad[lvl];
            placeRecord(rec, &given, it->homerec);
            track(rec, i, FALSE, TRUE, it->homerec);
        }
        else if ((it->kind == KIND_RECORD || (it->kind == KIND_PICKUP && !itemTaken(i))) && it->place == lvl)
        {
            placeRecord(rec, it, it->homerec);
            track(rec, i, FALSE, FALSE, it->homerec);
        }
        else
        {
            rec->flags2 |= NOLOAD_ALL;
        }
    }

    /* items from elsewhere (or inventory items) hidden in this level */
    appendidx = nrec;
    for (i = 0; i < s_seed.nitems; i++)
    {
        RandoItem copy = s_seed.items[i];
        s32 bytes, carried;

        if (!appendWanted(&copy, i, lvl, &carried))
        {
            continue;
        }
        if (carried)
        {
            copy.mode = MODE_PAD;
            copy.ref = s_seed.startpad[lvl];
        }
        bytes = recordBytes(copy.rectype);
        buildRecord((ObjectRecord *)(newbase + used), &copy, appendidx, bytes);
        if (s_ntracked < RANDO_MAX_ITEMS)
        {
            shortName(s_invNames[s_ntracked], copy.name);
        }
        track((ObjectRecord *)(newbase + used), i, TRUE, carried, appendidx);
        used += bytes;
        appendidx++;
    }

    /* scripted handovers: the item now on that guard takes over the tag */
    for (i = 0; i < s_seed.ntags; i++)
    {
        RandoTag *tg = &s_seed.tags[i];
        s32 k, r;

        if (tg->level != lvl)
        {
            continue;
        }
        for (k = 0; k < s_ntracked; k++)
        {
            if (s_tracked[k].item == tg->item && !s_tracked[k].carried)
            {
                break;
            }
        }
        if (k == s_ntracked)
        {
            continue;   /* found already: it comes in with Bond, nothing to hand over */
        }
        if (isScriptDrop(lvl, tg->tag))
        {
            /* the tag stays on the script's own object (Statue's "find flight
             * recorder" objective checks it); the item is dropped along with it */
            s_dropFollower = s_tracked[k].rec;
            RANDOLOG("    item #%d drops with the script's tag %d\n", tg->item, tg->tag);
            continue;
        }
        for (r = 0; r < nrec; r++)
        {
            TagObjectRecord *tag = (TagObjectRecord *)(newbase + offsets[r]);

            if (tag->type == PROPDEF_TAG && tag->ID == tg->tag)
            {
                tag->OffsetToObj = (s16)(s_tracked[k].recindex - r);
                RANDOLOG("    handover: tag %d now gives item #%d\n", tg->tag, tg->item);
            }
        }
    }

    {
        char handed[192] = "", hidden[192] = "";

        for (i = 0; i < s_ntracked; i++)
        {
            s32 item = s_tracked[i].item;
            char *buf = s_tracked[i].carried ? handed : hidden;   /* respawned armor is "hidden here" */

            strcat(buf, "#");
            appendNum(buf, item);
            strcat(buf, " ");
        }
        RANDOLOG("--> Enter %s (%s). Items hidden here: %s. Carried in and handed over: %s. [%d records, %d bytes added]\n",
                 s_levelNames[lvl], (lvlGetSelectedDifficulty() == DIFFICULTY_007 && randoModeName() ? randoModeName() : s_diffNames[lvlGetSelectedDifficulty() & 3]), hidden[0] ? hidden : "none",
                 handed[0] ? handed : "none", nrec, extra);
        if (s_seed.options & (OPT_MIRROR | OPT_MIRROR_ALL | OPT_MIRROR_SET))
        {
            RANDOLOG("    mirror mode: %s this time\n", s_mirror ? "MIRRORED" : "normal");
        }
    }
}

void domakedefaultobj(s32 stageId, ObjectRecord *obj, s32 cmdindex);         /* prop.c */
void weaponAssignToHome(s32 stageId, WeaponObjRecord *weapon, s32 cmdindex);

/* The guard record nearest to a guard who isn't in the level, for the item he
 * should have carried: present, killable, without a randomizer item, and the
 * same kind of soldier if there is one. */
static GuardRecord *standInGuard(s32 chrnum)
{
    PropDefHeaderRecord *p;
    GuardRecord *gone = NULL, *best = NULL;
    f32 bestdist = 0.0f;
    s32 i;

    for (p = g_CurrentSetup.propDefs; p->type != PROPDEF_END; p = (PropDefHeaderRecord *)((u32 *)p + recordWords(p)))
    {
        if (p->type == PROPDEF_GUARD && ((GuardRecord *)p)->chrnum == chrnum)
        {
            gone = (GuardRecord *)p;
        }
    }
    if (gone == NULL)
    {
        return NULL;
    }
    for (p = g_CurrentSetup.propDefs; p->type != PROPDEF_END; p = (PropDefHeaderRecord *)((u32 *)p + recordWords(p)))
    {
        GuardRecord *g = (GuardRecord *)p;
        coord3d *a, *b;
        f32 dist;

        if (p->type != PROPDEF_GUARD || (g->bitflags & GUARD_SETUP_FLAG_CHR_INVINCIBLE) || chrFindByLiteralId(g->chrnum) == NULL)
        {
            continue;
        }
        for (i = 0; i < s_ntracked; i++)
        {
            if (!s_tracked[i].carried && s_seed.items[s_tracked[i].item].mode == MODE_GUARD && s_tracked[i].rec->pad == g->chrnum)
            {
                break;
            }
        }
        if (i < s_ntracked)
        {
            continue;
        }
        a = &g_CurrentSetup.pads[gone->PadID].pos;
        b = &g_CurrentSetup.pads[g->PadID].pos;
        dist = (a->f[0] - b->f[0]) * (a->f[0] - b->f[0]) + (a->f[1] - b->f[1]) * (a->f[1] - b->f[1])
             + (a->f[2] - b->f[2]) * (a->f[2] - b->f[2]);
        if (g->BodyID != gone->BodyID)
        {
            dist += 1.0e12f;
        }
        if (best == NULL || dist < bestdist)
        {
            best = g;
            bestdist = dist;
        }
    }
    return best;
}

/* Called once every guard of the level exists. The game creates a level's
 * records in order and skips an item whose guard isn't there: one of the
 * level's own items listed before the guard who carries it now, or any item on
 * a guard the game leaves out (a few start inside a wall). */
void randoGiveToGuards(s32 stageId)
{
    s32 i;

    for (i = 0; i < s_ntracked && s_level >= 0; i++)
    {
        ObjectRecord *rec = s_tracked[i].rec;

        if (s_tracked[i].carried || s_seed.items[s_tracked[i].item].mode != MODE_GUARD)
        {
            continue;
        }
        rec->flags2 &= ~NOLOAD_ALL;
        if (chrFindByLiteralId(rec->pad) == NULL)
        {
            GuardRecord *g = standInGuard(rec->pad);

            RANDOLOG("    guard %d isn't here: item #%d goes to guard %d\n", rec->pad, s_tracked[i].item, g ? g->chrnum : -1);
            if (g == NULL)
            {
                continue;
            }
            rec->pad = g->chrnum;
        }
        if (rec->type == PROPDEF_COLLECTABLE)
        {
            weaponAssignToHome(stageId, (WeaponObjRecord *)rec, s_tracked[i].recindex);
        }
        else
        {
            if (rec->type == PROPDEF_ARMOUR)
            {
                BodyArmourRecord *armour = (BodyArmourRecord *)rec;

                armour->initialamount = *(s32 *)&armour->initialamount / 65536.0f;
                armour->amount = armour->initialamount;
            }
            domakedefaultobj(stageId, rec, s_tracked[i].recindex);
        }
    }
}

/* ------------------------------------------------------------ loadout */

s32 randoSkipVanillaLoadout(void)
{
    return randoActive() && s_level >= 0;
}

static const s8 s_preferredStart[] = {
    ITEM_WPPKSIL, ITEM_WPPK, ITEM_MP5KSIL, ITEM_MP5K, ITEM_TT33, ITEM_SKORPION, ITEM_UZI,
    ITEM_SPECTRE, ITEM_FNP90, ITEM_AK47, ITEM_M16, ITEM_SHOTGUN, ITEM_AUTOSHOT, ITEM_RUGER,
    ITEM_SNIPERRIFLE, ITEM_SILVERWPPK, ITEM_GOLDWPPK, ITEM_LASER, ITEM_GOLDENGUN, ITEM_KNIFE,
};

static s32 owned(s32 item)
{
    return item == ITEM_UNARMED || item == ITEM_FIST
        || (item > ITEM_FIST && item < RANDO_ITEM_SLOTS && bitGet(s_save.weapons, item));
}

void randoApplyLoadout(s32 *startright, s32 *startleft, s32 *setstarting)
{
    s32 i;
    s32 right = s_save.equipped[0];
    s32 left = s_save.equipped[1];

    if (!randoSkipVanillaLoadout())
    {
        return;
    }

    for (i = ITEM_KNIFE; i < RANDO_ITEM_SLOTS && i < ITEM_IDS_MAX; i++)
    {
        if (bitGet(s_save.weapons, i))
        {
            weaponLoadProjectileModels(i);
            bondinvAddInvItem(i);
        }
        if (bitGet(s_save.duals, i))
        {
            bondinvAddDoublesInvItem(i, i);
        }
    }
    if (bitGet(s_save.weapons, ITEM_REMOTEMINE))
    {
        bondinvAddInvItem(ITEM_TRIGGER);
    }

    memcpy(s_entryAmmo, s_save.ammo, sizeof(s_entryAmmo));
    s_foundAmmo = FALSE;
    for (i = 1; i < RANDO_AMMO_SLOTS; i++)
    {
        if (carriedAmmo(i) && s_save.ammo[i] > 0)
        {
            give_cur_player_ammo(i, s_save.ammo[i]);
        }
    }

    /* Q-Branch resupply: gadgets this level needs come back to their
     * original count, however many were spent elsewhere. */
    for (i = 0; i < s_seed.ntopup; i++)
    {
        RandoTopup *t = &s_seed.topup[i];

        if (t->level == s_level && owned(t->weapon))
        {
            s32 have = currentPlayerGetAmmoCount(t->ammotype);

            if (have < t->minimum)
            {
                /* give_cur_player_ammo SETS the count (clamped to the max) */
                give_cur_player_ammo(t->ammotype, t->minimum);
            }
        }
    }

    if (right != ITEM_NOTHING && owned(right))
    {
        /* whatever was in hand when the last level ended */
        *startright = right;
        *setstarting = 1;
        if (left != ITEM_NOTHING && left == right && bitGet(s_save.duals, right))
        {
            *startleft = left;
        }
    }
    else
    {
        /* first level of the run: best starting gun owned */
        for (i = 0; i < (s32)(sizeof(s_preferredStart) / sizeof(s_preferredStart[0])); i++)
        {
            if (bitGet(s_save.weapons, s_preferredStart[i]))
            {
                *startright = s_preferredStart[i];
                *setstarting = 1;
                break;
            }
        }
    }

    RANDOLOG("    spawn holding %d/%d\n", *startright, *startleft);
    logInventory("carried in");
    g_CurrentPlayer->bondhealth = s_save.health;
    g_CurrentPlayer->oldhealth = s_save.health;
    g_CurrentPlayer->apparenthealth = s_save.health;
    g_CurrentPlayer->bondarmour = s_save.armour;
    g_CurrentPlayer->oldarmour = s_save.armour;
    g_CurrentPlayer->apparentarmour = s_save.armour;
}

/* ------------------------------------------------------------ pickups */

char *randoInvName(ObjectRecord *obj)
{
    s32 i;

    for (i = 0; i < s_ntracked; i++)
    {
        if (s_tracked[i].rec == obj && s_tracked[i].appended && s_invNames[i][0])
        {
            return s_invNames[i];
        }
    }
    return NULL;
}

int randoMenuItemNames(const char **names, int max)
{
    /* Menu item list (port optionsoverlay.c, N64 randoMenuListRender): short
     * names of every item found so far, alphabetical, no levels. -1 when not
     * on the menus of a seed. */
    static char buf[RANDO_MAX_ITEMS][RANDO_NAME_LEN];
    s32 i, j, n = 0, all = FALSE;

    if (!randoActive() || s_level >= 0)
    {
        return -1;
    }
#ifndef PORT
    all = s_listAll;   /* test ROMs (-rlistall): every item, to see a full list */
#endif
    for (i = 0; i < s_seed.nitems && n < max; i++)
    {
        if ((!itemFound(i) && !all) || s_seed.items[i].kind == KIND_PICKUP || s_seed.items[i].kind == KIND_LETTER)
        {
            continue;   /* code letters have their own section (randoMenuCodeLetters) */
        }
        shortName(buf[n], s_seed.items[i].name);
        for (j = 0; buf[n][j] != '\0'; j++)   /* first line only (no strcspn in the N64 libc) */
        {
            if (buf[n][j] == '\n')
            {
                buf[n][j] = '\0';
                break;
            }
        }
        names[n] = buf[n];
        n++;
    }
    for (i = 1; i < n; i++)   /* insertion sort, alphabetical */
    {
        for (j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--)
        {
            const char *tmp = names[j];
            names[j] = names[j - 1];
            names[j - 1] = tmp;
        }
    }
    return n;
}

static u32 shownRunMs(void);

#ifdef PORT
int randoRunTimer(char *out, int size)
{
    /* the run timer as "1:02:03.4" / "2:03.4": 0 = nothing to show, 1 running,
     * 2 finished (port optionsoverlay.c draws it) */
    u32 ms, h, m, sec, tenth;

    if (!randoActive() || !(s_save.runflags & RUN_STARTED) || (s_save.runflags & RUN_NOTIMER))
    {
        return 0;
    }
    timerFold();
    ms = shownRunMs();
    h = ms / 3600000u;
    m = ms / 60000u % 60u;
    sec = ms / 1000u % 60u;
    tenth = ms / 100u % 10u;
    if (h)
    {
        sprintf(out, "%u:%02u:%02u.%u", h, m, sec, tenth);
    }
    else
    {
        sprintf(out, "%u:%02u.%u", m, sec, tenth);
    }
    return (s_save.runflags & RUN_FINISHED) ? 2 : 1;
}

#endif

int randoMenuCodeLetters(char *code)
{
    /* Menu item list: the code word with the letters found so far and '_'
     * for the rest ("JA__S", CODE_LETTERS characters + NUL); returns how many
     * are found, or -1 when this seed has no code letters (or not on the menus). */
    u32 bits;
    s32 i, any = FALSE;

    if (!randoActive() || s_level >= 0)
    {
        return -1;
    }
    for (i = 0; i < s_seed.nitems; i++)
    {
        any |= s_seed.items[i].kind == KIND_LETTER;
    }
    if (!any)
    {
        return -1;
    }
    bits = foundKeybits(KIND_LETTER);
    for (i = 0; i < CODE_LETTERS; i++)
    {
        code[i] = (bits & (1u << i)) ? CODE_WORD[i] : '_';
    }
    code[CODE_LETTERS] = '\0';
    return lettersFound();
}

void randoLogEvent(const char *line)
{
    if (s_seed.loaded)
    {
        RANDOLOG("%s", line);
    }
}

void randoNoteHeldGadget(ObjectRecord *obj, s32 chrnum)
{
    static ObjectRecord *s_noted;

    if (s_seed.loaded && obj != s_noted)
    {
        s_noted = obj;
        RANDOLOG("    guard %d carries model %d concealed (no in-hand pose)\n", chrnum, obj->obj);
    }
}

s32 randoExtraInvSlots(void)
{
    /* room for everything the run can carry, on top of the level's own 30 */
    return randoActive() && s_level >= 0 ? RANDO_MAX_ITEMS : 0;
}

s32 randoBlockPickup(ObjectRecord *obj)
{
    s32 i;

    if (s_level < 0 || s_playStarted)
    {
        return FALSE;
    }
    for (i = 0; i < s_ntracked; i++)
    {
        if (s_tracked[i].rec == obj && (s_tracked[i].carried || s_tracked[i].atstart))
        {
            return TRUE;   /* handed over on the first frame of play instead */
        }
    }
    return FALSE;
}

/* "Code letter N:  J A N _ _", "GoldenEye Key. Code: J A _ _ _", and once
 * that opens Cradle, "Code complete: JANUS. Cradle is open!". At most ~40
 * characters: the bottom message runs off the screen past that. */
static char *codeProgress(const RandoItem *it)
{
    static char msg[64];
    u32 bits = foundKeybits(KIND_LETTER);
    s32 n, len;

    if (cradleUnlocked())
    {
        return it->kind == KIND_LETTER ? "Code complete: " CODE_WORD ". Cradle is open!"
                                       : "GoldenEye Key. Cradle is open!";
    }
    if (it->kind == KIND_LETTER && lettersFound() == CODE_LETTERS)
    {
        return "Code complete: " CODE_WORD ". Find the key.";
    }
    if (it->kind == KIND_LETTER)
    {
        strcpy(msg, "Code letter keycard ");
        len = strlen(msg);
        msg[len++] = CODE_WORD[it->keybit % CODE_LETTERS];
        msg[len++] = ':';
        msg[len++] = ' ';
    }
    else
    {
        strcpy(msg, "GoldenEye Key. Code:");
        len = strlen(msg);
    }
    for (n = 0; n < CODE_LETTERS; n++)
    {
        msg[len++] = ' ';
        msg[len++] = (bits & (1u << n)) ? CODE_WORD[n] : '_';
    }
    msg[len] = '\0';
    return msg;
}

/* Is item `item` what this level's script hands over (Dr. Doak, Mishkin)? */
static s32 isHandover(s32 item)
{
    s32 i;

    for (i = 0; i < s_seed.ntags; i++)
    {
        if (s_seed.tags[i].level == s_level && s_seed.tags[i].item == item)
        {
            return TRUE;
        }
    }
    return FALSE;
}

void display_text_for_weapon_in_lower_left_corner(ITEM_IDS weaponid);   /* propobj.c */

char *randoOnPickup(ObjectRecord *obj)
{
    s32 i;

    g_randoSilentPickup = FALSE;
    if (s_level < 0)
    {
        return NULL;
    }

    for (i = 0; i < s_ntracked; i++)
    {
        if (s_tracked[i].rec == obj)
        {
            RandoItem *it = &s_seed.items[s_tracked[i].item];

            if (s_tracked[i].carried)
            {
                /* handing over what you already carry: silent unless the seed
                 * asks for it (announcing it would hint which level needs it) */
                s32 show = (s_seed.options & OPT_SHOW_HANDOVER) != 0;

                RANDOLOG("    handed over #%d (camera mode %d)\n", s_tracked[i].item, g_CameraMode);
                g_randoHighlightMsg = show;
                g_randoSilentPickup = !show;   /* every carried key beeping at once was one loud beep */
                return show && s_tracked[i].appended && it->name[0] ? it->name : NULL;
            }

            if (it->kind == KIND_PICKUP)
            {
                /* armor and guns: the game's own message, and gone for good
                 * (armor comes back with OPT2_ARMOR_RESPAWN: see itemTaken) */
                if (!itemFound(s_tracked[i].item))
                {
                    foundAmmoStart();
                    bitSet(s_save.found, s_tracked[i].item);
                    saveFind();
                    RANDOLOG("    picked up #%d on %s (%s%.2f)\n", s_tracked[i].item, s_levelNames[s_level],
                             obj->type == PROPDEF_ARMOUR ? "armor " : "gun ",
                             obj->type == PROPDEF_ARMOUR ? ((BodyArmourRecord *)obj)->amount : 0.0f);
                    if (isHandover(s_tracked[i].item))
                    {
                        /* the script hands it over without the game's message */
                        if (obj->type == PROPDEF_ARMOUR)
                        {
                            hudmsgBottomShow("Picked up some body armor.");
                        }
                        else
                        {
                            display_text_for_weapon_in_lower_left_corner(it->weaponnum);
                        }
                        return "";   /* picked up normally (dropped when Mishkin dies): not the game's too */
                    }
                }
                else
                {
                    RANDOLOG("    picked up #%d on %s again (respawned armor %.2f)\n", s_tracked[i].item,
                             s_levelNames[s_level],
                             obj->type == PROPDEF_ARMOUR ? ((BodyArmourRecord *)obj)->amount : 0.0f);
                }
                return NULL;
            }

            g_randoHighlightMsg = TRUE;   /* this pickup's message is drawn in yellow */

            if (!itemFound(s_tracked[i].item))
            {
                foundAmmoStart();
                bitSet(s_save.found, s_tracked[i].item);
                if (it->kind == KIND_INVENTORY && it->weaponnum > 0 && it->weaponnum < RANDO_ITEM_SLOTS)
                {
                    bitSet(s_save.weapons, it->weaponnum);
                    if (it->weaponnum == ITEM_REMOTEMINE)
                    {
                        bondinvAddInvItem(ITEM_TRIGGER);
                    }
                }
                if (it->ammotype != 0 && it->ammo != 0)
                {
                    /* add to what's held (give_cur_player_ammo would replace it) */
                    add_ammo_to_inventory(it->ammotype, it->ammo, FALSE, FALSE);
                }
                saveFind();
                timerFold();
                RANDOLOG("    FOUND item #%d on %s: %s [run %d s]\n", s_tracked[i].item, s_levelNames[s_level], it->name,
                         (int)(s_save.runms / 1000));
                if (it->kind == KIND_CRADLEKEY || it->kind == KIND_LETTER)
                {
                    RANDOLOG("    (GoldenEye Key %s, %d of %d code letters; Cradle %s)\n",
                             hasCradleKey() ? "found" : "not found", lettersFound(), CODE_LETTERS,
                             cradleUnlocked() ? "is now UNLOCKED" : "still locked");
                }
                if (isHandover(s_tracked[i].item))
                {
                    /* The script's "Bond collects object" picks it up without a
                     * message, so what Dr. Doak or Mishkin gave went unnoticed
                     * (a Golden Gun from Doak, 11-01): show it here. Killed,
                     * Mishkin drops it instead and it is picked up normally:
                     * "" keeps the game's own "Picked up a key." from following
                     * (01-3). */
                    char *text = (it->kind == KIND_LETTER || (it->kind == KIND_CRADLEKEY && (s_seed.options & OPT_GOAL_CODES)))
                                 ? codeProgress(it) : it->name;

                    if (text != NULL && text[0] != '\0')
                    {
                        hudmsgBottomShow(text);
                    }
                    return "";
                }
                if (it->kind == KIND_LETTER || (it->kind == KIND_CRADLEKEY && (s_seed.options & OPT_GOAL_CODES)))
                {
                    return codeProgress(it);
                }
            }
            return s_tracked[i].appended && it->name[0] ? it->name : NULL;
        }
    }
    if (isScriptDrop(s_level, 1) && obj == objFindByTagId(1))
    {
        /* Statue's original flight recorder: it stays for the "find flight
         * recorder" objective and is dropped beside the seed's item, but it
         * has no name any more, so the game said "Picked up something." */
        return "";
    }
    return NULL;
}

/* What Bond throws is a record of its own, never one of these. */
s32 randoPlacedItem(ObjectRecord *obj)
{
    s32 i;

    if (s_level < 0)
    {
        return FALSE;
    }
    for (i = 0; i < s_ntracked; i++)
    {
        if (s_tracked[i].rec == obj)
        {
            return TRUE;
        }
    }
    return FALSE;
}

/* The level script's own words that the seed makes wrong. Mishkin hands
 * over whatever the seed put on him and the script then says "Got safe key"
 * (Archives text 0x0823); it is never the safe key (an item never goes back
 * to its own carrier), and randoOnPickup already names what it is. */
#define RANDO_TXT_GOT_SAFE_KEY 0x0823

s32 randoHideScriptText(s32 txt)
{
    return s_level == SP_LEVEL_ARCHIVES && txt == RANDO_TXT_GOT_SAFE_KEY;
}

/* ------------------------------------------------------------ progress */

static void snapshot(void)
{
    InvItem *first, *item;
    s32 i;

    if (g_CurrentPlayer == NULL)
    {
        return;
    }

    memset(s_snapWeapons, 0, sizeof(s_snapWeapons));
    memset(s_snapDuals, 0, sizeof(s_snapDuals));
    /* once through the inventory, not once for every weapon there is */
    first = item = g_CurrentPlayer->ptr_inventory_first_in_cycle;
    while (item != NULL)
    {
        s32 dual = item->type == INV_ITEM_DUAL;

        i = -1;
        if (item->type == INV_ITEM_WEAPON)
        {
            i = item->type_inv_item.type_weap.weapon;
        }
        else if (dual && item->type_inv_item.type_dual.weapon_right == item->type_inv_item.type_dual.weapon_left)
        {
            i = item->type_inv_item.type_dual.weapon_right;
        }
        /* The Cradle key is tracked by its found bit only: carried as a
         * watch item it would meet Bunker 1's copy-the-key objective. */
        if (i >= ITEM_KNIFE && i < RANDO_ITEM_SLOTS && i < ITEM_IDS_MAX && (dual || i != ITEM_GOLDENEYEKEY))
        {
            bitSet(dual ? s_snapDuals : s_snapWeapons, i);
        }
        item = item->next;
        if (item == first)
        {
            break;
        }
    }
    for (i = 0; i < RANDO_AMMO_SLOTS; i++)
    {
        s_snapAmmo[i] = carriedAmmo(i) ? currentPlayerGetAmmoCount(i) : 0;
    }
    s_snapHealth = g_CurrentPlayer->bondhealth;
    s_snapArmour = g_CurrentPlayer->bondarmour;
    s_snapValid = TRUE;
}

static s32 emptyGun(s32 hand, s32 item)
{
    return item != ITEM_UNARMED && get_ammo_type_for_weapon(item) != 0
        && get_ammo_in_hands_magazine(hand) <= 0 && get_ammo_count_for_weapon(item) <= 0;
}

/* The guns in hand while Bond is in control, every frame: this is what the
 * next level starts with. Not while dead (the game lowers the gun to
 * unarmed), not after the level is complete or in a cutscene (Archives' exit
 * puts a PP7 in hand), not in the tank, not holding a gadget (the gun from
 * before it is kept). Mid-switch counts as the gun being switched to. */
static void trackHeld(void)
{
    s32 right, left;

    if (g_CurrentPlayer->bonddead || s_completed || g_CameraMode != CAMERAMODE_FP || g_PlayerIsInTank)
    {
        return;
    }
    right = get_next_weapon_in_cycle_for_hand(GUNRIGHT, 0);
    left = get_next_weapon_in_cycle_for_hand(GUNLEFT, 0);
    if (right < ITEM_UNARMED || right >= ITEM_BOMBCASE || left < ITEM_UNARMED || left >= ITEM_BOMBCASE)
    {
        return;
    }
    if (emptyGun(GUNRIGHT, right) && (left == ITEM_UNARMED || emptyGun(GUNLEFT, left)))
    {
        /* Out of ammo with the trigger still held: the game switches on the
         * next pull, so keep the gun it would switch to
         * (autoadvance_on_deplete_all_ammo, without starting the switch). */
        s32 nr = right, nl = left;

        if (right == ITEM_REMOTEMINE && bondinvItemAvailable(ITEM_TRIGGER))
        {
            right = ITEM_TRIGGER;
            left = ITEM_UNARMED;
        }
        else
        {
            bondinvCycleForward(&right, &left, TRUE);
            if (right < nr || (right == nr && nl >= left))
            {
                right = nr;
                left = nl;
                bondinvCycleBackward(&right, &left, TRUE);
            }
        }
    }
    s_held[0] = (s8)right;
    s_held[1] = (s8)left;
    s_heldValid = TRUE;
}

static void commit(s32 withhealth);

/* The run's first level: the timer starts as the level begins loading, the
 * black screen after it is picked on the menus. */
static void runStart(void)
{
    if (!(s_save.runflags & (RUN_STARTED | RUN_NOTIMER)))
    {
        s_save.runflags |= RUN_STARTED;
        s_save.runms = 0;
        timerStart();
        RANDOLOG("    run timer started\n");
    }
}

/* Cradle beaten: the run ends as the screen fades into the ending, not after
 * the ending cinema and the credits, when the level is left. The script
 * starts that fade on the frame it pauses the game's own mission time
 * (is_timer_active), and a run only ends there with every objective done and
 * Bond alive. The time shown stops there; the run's time is cut back to it
 * when the game counts Cradle as completed (randoStageCompleted). Play coming
 * back (Bond climbing back up) undoes it. */
static s32 s_cradleEnd;          /* the ending has begun */
static u32 s_cradleEndMs;        /* ...at this run time */
static s32 s_missionTimeWas;     /* is_timer_active last frame */

static void cradleEndCheck(void)
{
    if (s_level != SP_LEVEL_CRADLE || !s_timerLive || !s_playStarted)
    {
        s_cradleEnd = FALSE;
        s_missionTimeWas = is_timer_active;
        return;
    }
    if (!is_timer_active && s_missionTimeWas && !s_cradleEnd && !g_CurrentPlayer->bonddead && objectiveIsAllComplete())
    {
        timerFold();
        s_cradleEnd = TRUE;
        s_cradleEndMs = s_save.runms;
        RANDOLOG("    Cradle ending begins: run time %d.%d s\n", (int)(s_cradleEndMs / 1000), (int)(s_cradleEndMs / 100 % 10));
    }
    else if (is_timer_active && s_cradleEnd)
    {
        s_cradleEnd = FALSE;
        RANDOLOG("    Cradle ending undone (play resumed)\n");
    }
    s_missionTimeWas = is_timer_active;
}

/* the run time to show: stopped where Cradle's ending began */
static u32 shownRunMs(void)
{
    return s_cradleEnd ? s_cradleEndMs : s_save.runms;
}

void randoTick(void)
{
    RandoSave before;

    g_randoHighlightMsg = FALSE;   /* a pickup sets and uses it within one call */
#ifndef PORT
    ramLogBeat(1);
#endif

    if (s_level < 0 || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL)
    {
        return;
    }
    if (g_CurrentPlayer->bonddead && !s_died)
    {
        s_died = TRUE;
        RANDOLOG("    DIED on %s\n", s_levelNames[s_level]);
    }
    foundAmmoTick();
    runStart();   /* (normally done when the level began loading: test ROMs boot straight in) */
    cradleEndCheck();
#ifndef PORT
    /* (No "No 16K EEPROM" message any more: on a cart without one it showed
     * on every level, his ask 11-30. The run still works within a session.) */
#endif
    if (s_tickCount == 300 && g_CameraMode == CAMERAMODE_FP)
    {
        /* Five seconds into play: are the items we handed over really held? */
        s32 i, held = 0, carried = 0;

        for (i = 0; i < s_ntracked; i++)
        {
            ObjectRecord *rec = s_tracked[i].rec;

            if (!s_tracked[i].carried
                || (rec->type == PROPDEF_COLLECTABLE && !(rec->runtime_bitflags & RUNTIMEBITFLAG_TAGGED)))
            {
                continue;   /* collectables become weapon-inventory items, not props (a tagged one is both) */
            }
            carried++;
            if (rec->prop && bondinvHasPropInInv(rec->prop))
            {
                held++;
                if (rec->type == PROPDEF_KEY && ((KeyRecord *)rec)->keyflags != 0)
                {
                    RANDOLOG("    check #%d (key for this level): %s\n", s_tracked[i].item,
                             bondinvCheckHasKeyFlags(((KeyRecord *)rec)->keyflags) ? "opens its locks" : "locks NOT opened");
                }
            }
            else
            {
                RANDOLOG("    check #%d: NOT in inventory (prop %s)\n", s_tracked[i].item, rec->prop ? "present" : "none");
            }
        }
        RANDOLOG("    check: %d of %d carried items in the inventory\n", held, carried);
#ifndef PORT
        {
            extern MemoryPool g_mempPools[];
            MemoryPool *st = &g_mempPools[MEMPOOL_STAGE];
            MemoryPool *pm = &g_mempPools[MEMPOOL_PERMANENT];

            RANDOLOG("    heap: level %d of %d KB, permanent %d of %d KB, memory %d MB\n",
                     (s32)(st->pos - st->start) >> 10, (s32)(st->end - st->start) >> 10,
                     (s32)(pm->pos - pm->start) >> 10, (s32)(pm->end - pm->start) >> 10, (s32)(osMemSize >> 20));
        }
#endif
    }
    if (g_CameraMode != CAMERAMODE_FP && s_tickCount < 300)
    {
        return;   /* count play time from the end of the intro */
    }
    if (s_tickCount == 0 && g_ClockTimer != 0)
    {
        /* First frame of play: put items carried in from other levels straight
         * into the inventory, the way the game's own "Bond collects object" AI
         * command does. Leaving them at the start pad meant they could be
         * picked up during the intro cinema and not stick (Facility keycards,
         * 10-30 playtest). */
        s32 i;

        s_playStarted = TRUE;
        for (i = 0; i < s_ntracked; i++)
        {
            ObjectRecord *rec = s_tracked[i].rec;

            /* weapons, gadgets and body armor handed out at the start lie at
             * Bond's feet and are picked up the normal way once play starts:
             * forcing a pickup that uses the object up frees its prop under us
             * (a weapon crashed, 10-31; body armor too, 11-01). Only keys and
             * documents, which go into the inventory, are put there.
             * Exception: a level's own TAGGED weapon carried back home (the
             * Golden Gun on Egyptian, a collect objective). A tagged object
             * is never freed by the pickup (TICKOP_GIVETOPLAYER, its prop
             * joins the inventory), and the objective checks exactly that
             * prop: lying at the start pad it was never picked up, so the
             * objective stayed open and Egyptian never ended (11-21). */
            if ((s_tracked[i].carried || s_tracked[i].atstart)
                && (rec->type == PROPDEF_KEY || rec->type == PROPDEF_PROP
                    || (rec->type == PROPDEF_COLLECTABLE && !s_tracked[i].appended
                        && (rec->runtime_bitflags & RUNTIMEBITFLAG_TAGGED)))
                && rec->prop != NULL && !bondinvHasPropInInv(rec->prop))
            {
                /* a new find is always announced; what's carried in only if the
                 * seed asks (it would hint which level needs it) */
                TICKOP op = propPickupByPlayer(rec->prop, s_tracked[i].atstart
                                                          || (s_seed.options & OPT_SHOW_HANDOVER) != 0);

                propExecuteTickOperation(rec->prop, op);
            }
        }
    }
    trackHeld();
    if ((s_tickCount++ % 15) != 0)
    {
        return;
    }

    snapshot();

    /* Weapons, ammo and the gun in hand persist through death and quitting
     * too. Health only moves on completion. */
    before = s_save;
    commit(FALSE);
#ifdef PORT
    if (memcmp(&before, &s_save, sizeof(s_save)) != 0)
    {
        saveNow();
    }
#else
    /* A write stops the game for a few frames (fights and pickups lagged, on
     * the console), so nothing is written in play: only with the watch open or
     * when the level is left. Switched off before that, the finds are undone
     * along with the guns and ammo that came with them. */
    if (memcmp(&before, &s_save, sizeof(s_save)) != 0)
    {
        s_savePending = TRUE;
    }
    if (s_savePending && g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5)
    {
        s_savePending = FALSE;
        saveNow();
    }
#endif
}

static void commit(s32 withhealth)
{
    s32 i;

    if (!s_snapValid)
    {
        return;
    }

    /* weapons only ever accumulate: a gadget the level took away stays owned */
    for (i = 0; i < RANDO_ITEM_SLOTS / 32; i++)
    {
        s_save.weapons[i] |= s_snapWeapons[i];
        s_save.duals[i] |= s_snapDuals[i];
    }
    memcpy(s_save.ammo, s_snapAmmo, sizeof(s_save.ammo));
    if ((s_seed.options2 & OPT2_KEEP_AMMO) && !s_completed)
    {
        for (i = 0; i < RANDO_AMMO_SLOTS; i++)
        {
            if (s_save.ammo[i] < s_entryAmmo[i])
            {
                s_save.ammo[i] = s_entryAmmo[i];
            }
        }
    }
    if (s_heldValid)
    {
        s_save.equipped[0] = s_held[0];
        s_save.equipped[1] = s_held[1];
    }

    if (withhealth)
    {
        s_save.health = s_snapHealth > 0.0f ? s_snapHealth : 0.01f;
        s_save.armour = s_snapArmour;
    }
}

void randoStageLoad(s32 stage)
{
    RANDOLOG("--- stage load %d (from level %d)\n", stage, s_level);
#ifndef PORT
    ramLogBeat(2);
#endif
    if (s_level >= 0)
    {
        /* health and armour carry over on completion and on quitting;
         * dying returns you with what you came in with */
        commit(s_completed || !s_died);
        RANDOLOG("    leave: committed\n");
        saveNow();
        RANDOLOG("    leave: saved\n");
        /* [N s]: the game's own mission timer for the visit (the launcher's stats) */
        RANDOLOG("<-- Leave %s: %s [%d s]\n", s_levelNames[s_level],
                 s_completed ? "COMPLETED" : s_died ? "died (health stays as it was on entry)"
                                                    : "left without completing (health and armour kept)",
                 (int)(getMissiontimer() / 60));
        logInventory("kept");
        RANDOLOG("    leave: done\n");
    }
    s_level = -1;
#ifndef PORT
    s_leaving = FALSE;
#endif
    s_cradleEnd = FALSE;
    if (randoActive() && getPlayerCount() == 1 && briefingpage >= 0
        && mission_folder_setup_entries[briefingpage].stage_id == stage)
    {
        runStart();   /* a level of the run is loading */
    }
    s_mirror = FALSE;
    s_died = FALSE;
    s_ntracked = 0;
    s_snapValid = FALSE;
    s_heldValid = FALSE;
}

#ifndef PORT
static u32 timerInk(void);
#endif

s32 randoStageCompleted(s32 levelid)
{
    s32 before;

    if (!randoActive() || levelid < 0 || levelid >= RANDO_LEVELS)
    {
        return FALSE;
    }

    before = levelid == s_level ? s_cradleOpenAtEntry : cradleUnlocked();
    if (levelid == SP_LEVEL_CRADLE && s_timerLive)
    {
        timerFold();
        if (s_cradleEnd && levelid == s_level)
        {
            RANDOLOG("    run time %d s, ended at the ending's fade: %d s\n", (int)(s_save.runms / 1000),
                     (int)(s_cradleEndMs / 1000));
            s_save.runms = s_cradleEndMs;
        }
        s_cradleEnd = FALSE;
        s_timerLive = FALSE;                  /* the run is done: the timer stops */
        s_save.runflags |= RUN_FINISHED;
#ifndef PORT
        g_randoLoad.ms = s_save.runms;        /* ...on the loading screen too (Cradle being left) */
        g_randoLoad.ink = timerInk();
        g_randoLoad.live = FALSE;
#endif
    }
    if (levelid == s_level)
    {
        snapshot();
        s_completed = TRUE;
        commit(TRUE);
    }
    bitSet(&s_save.beaten, levelid);
    saveNow();

    {
        char open[256] = "";
        s32 lvl, nbeaten = 0, nlevels = 0;

        for (lvl = 0; lvl < RANDO_LEVELS; lvl++)
        {
            if (!levelEnabled(lvl))
            {
                continue;
            }
            nlevels++;
            nbeaten += bitGet(&s_save.beaten, lvl);
            if (!bitGet(&s_save.beaten, lvl) && levelUnlocked(lvl))
            {
                strcat(open, s_levelNames[lvl]);
                strcat(open, ", ");
            }
        }
        RANDOLOG("*** MISSION COMPLETE: %s (%d/%d levels beaten). Unlocked now: %s\n",
                 s_levelNames[levelid], nbeaten, nlevels, open[0] ? open : "none");
        if (!before && levelid != SP_LEVEL_CRADLE && cradleUnlocked())
        {
            RANDOLOG("*** CRADLE UNLOCKED (fanfare)\n");
        }
        if (levelid == SP_LEVEL_CRADLE)
        {
            RANDOLOG("*** CRADLE BEATEN: seed finished [run %d s]\n", (int)(s_save.runms / 1000));
        }
    }

    return !before && levelid != SP_LEVEL_CRADLE && cradleUnlocked();
}

s32 randoSkipEmptyWeapon(s32 right, s32 left)
{
    s32 rtype, ltype;

    if (!randoActive() || s_level < 0 || right <= ITEM_FIST)
    {
        return FALSE;
    }
    rtype = get_ammo_type_for_weapon(right);
    if (rtype == 0 || currentPlayerGetAmmoCount(rtype) > 0)
    {
        return FALSE;
    }
    if (left > ITEM_FIST)
    {
        ltype = get_ammo_type_for_weapon(left);
        if (ltype == 0 || currentPlayerGetAmmoCount(ltype) > 0)
        {
            return FALSE;
        }
    }
    return TRUE;
}

s32 randoGuardDropAmmo(WeaponObjRecord *weapon, s32 qty)
{
    u8 *p = (u8 *)weapon;
    s32 onfloor;

    if (!randoActive() || s_level < 0 || qty <= 1)
    {
        return qty;   /* mines, grenades and other single pickups are unchanged */
    }

    /* A gun from the level's own records that no guard was carrying is a floor
     * pickup. Guard-carried guns keep PROPFLAG_ASSIGNEDTOCHR after they drop,
     * and guns scripts spawn on guards are allocated outside the records. */
    onfloor = p >= s_propBase && p < s_propEnd && !(weapon->flags & PROPFLAG_ASSIGNEDTOCHR);
    return onfloor ? qty : s_seed.dropAmmo;
}

/* ------------------------------------------------------------ easy to spot */

#ifdef PORT   /* N64: see rando.h */

#define GLOW_PERIOD  80        /* ticks (60 a second) per pulse */
#define GLOW_SIGHT   100.0f    /* model size the distance fade uses for glowing items: a guard's */
#define GLOW_MAX_SIZE 20.0f    /* only items smaller than this glow: keys, keycards, mines, bugs
                                * (12-15); briefcases and guns (26-40) are plain to see */
#define TINT_GOLD    ((255u << 24) | (200u << 16) | (40u << 8))
#define TINT_SAT     0xFFFFFF00u   /* white = saturation mode, alpha 128 = unchanged */
#define SAT_GREYER   83            /* about a third less colour */

/* 0 -> 255 -> 0 over GLOW_PERIOD ticks */
static s32 glowWave(void)
{
    s32 t = g_GlobalTimer % GLOW_PERIOD;

    return (t < GLOW_PERIOD / 2 ? t : GLOW_PERIOD - t) * 255 / (GLOW_PERIOD / 2);
}

static u32 itemTint(void)
{
    return TINT_GOLD | (u32)(80 + glowWave() * 120 / 255);
}

static u32 carrierTint(void)
{
    return (s_seed.options & OPT_CARRIER_GREYER) ? TINT_SAT | SAT_GREYER : 0;
}

/* Small items still to find on this level (and a crate holding one) pulse
 * gold, so a room can be checked from the doorway instead of walked. A guard
 * carrying one can be drawn slightly greyer (a setting), no glow. Found
 * from the live props every call, so it follows items guards drop. */
u32 randoGlow(PropRecord *prop)
{
    s32 i;

    if (s_level < 0 || prop == NULL || !(s_seed.options & (OPT_GLOW_ITEMS | OPT_CARRIER_GREYER)))
    {
        return 0;
    }
#ifdef PORT
    {
        /* GE_RANDO_GLOWALL=1: every prop and guard gets its tint (checks it renders) */
        static s32 all = -1;

        if (all < 0)
        {
            all = getenv("GE_RANDO_GLOWALL") != NULL;
        }
        if (all && (prop->type == PROP_TYPE_OBJ || prop->type == PROP_TYPE_WEAPON || prop->type == PROP_TYPE_CHR))
        {
            return prop->type == PROP_TYPE_CHR ? carrierTint() : itemTint();
        }
    }
#endif
    for (i = 0; i < s_ntracked; i++)
    {
        ObjectRecord *rec = s_tracked[i].rec;
        PropRecord *p = rec->prop;

        if (s_tracked[i].carried || itemFound(s_tracked[i].item) || p == NULL || p->obj != rec
            || s_seed.items[s_tracked[i].item].kind == KIND_PICKUP)
        {
            continue;
        }
        if (p == prop && rec->model != NULL && getinstsize(rec->model) >= GLOW_MAX_SIZE)
        {
            return 0;   /* briefcases, guns: easy enough to see as they are */
        }
        if (p == prop || (p->parent == prop && prop->type != PROP_TYPE_CHR))
        {
            return (s_seed.options & OPT_GLOW_ITEMS) ? itemTint() : 0;
        }
        if (p->parent == prop)
        {
            return carrierTint();
        }
    }
    return 0;
}

/* Wrap a model's display list in the PC renderer's tint (fast3d's otherwise
 * unused grayscale extension, see gfx_opengl.cpp): a colour mixes the model
 * toward bright gold by its alpha; white changes its saturation instead. The
 * model's shade colour can't do this: level fog and room lighting decide how
 * much of it shows. N64 builds draw it unchanged. */
#define GLOW_SETGRAYSCALE_EXT  0x39   /* port/fast3d/gbiex.h G_SETGRAYSCALE_EXT */
#define GLOW_SETINTENSITY_EXT  0x40   /* G_SETINTENSITY_EXT: tint colour and amount */

Gfx *randoGlowBegin(Gfx *gdl, u32 tint)
{
#ifdef PORT
    if (tint != 0)
    {
        gDma0p(gdl++, GLOW_SETINTENSITY_EXT, tint, 0);
        gDma0p(gdl++, GLOW_SETGRAYSCALE_EXT, 1, 0);
    }
#endif
    return gdl;
}

Gfx *randoGlowEnd(Gfx *gdl, u32 tint)
{
#ifdef PORT
    if (tint != 0)
    {
        gDma0p(gdl++, GLOW_SETGRAYSCALE_EXT, 0, 0);
    }
#endif
    return gdl;
}

/* Small models fade out at short range (keycards vanish across a room). */
f32 randoSightSize(PropRecord *prop, f32 size)
{
    return (size < GLOW_SIGHT && randoGlow(prop) != 0) ? GLOW_SIGHT : size;
}

#endif

/* ------------------------------------------------------------ mirror mode */

#define MIRROR_EXT 0x48   /* port/fast3d/gfx_pc.cpp G_MIRROR_EXT */

s32 randoMirrorOn(void)
{
    return s_level >= 0 && s_mirror;
}

s32 randoMirrorInputOn(void)
{
    return randoMirrorOn() && g_CurrentPlayer != NULL && g_CurrentPlayer->watch_animation_state == 0;
}

Gfx *randoMirrorBegin(Gfx *gdl)
{
#ifdef PORT
    if (randoMirrorOn())
    {
        gDma0p(gdl++, MIRROR_EXT, 1, 0);
    }
#endif
    return gdl;
}

Gfx *randoMirrorEnd(Gfx *gdl)
{
#ifdef PORT
    if (randoMirrorOn())
    {
        gDma0p(gdl++, MIRROR_EXT, 0, 0);
    }
#endif
    return gdl;
}

s32 randoStageStatus(s32 levelid, s32 difficulty, s32 *status)
{
    if (!randoActive())
    {
        return FALSE;
    }

    if (levelid < 0 || levelid >= RANDO_LEVELS || difficulty != randoDifficulty())
    {
        *status = STAGESTATUS_LOCKED;
    }
    else if (bitGet(&s_save.beaten, levelid))
    {
        *status = STAGESTATUS_COMPLETED;
    }
    else if (levelUnlocked(levelid))
    {
        *status = STAGESTATUS_UNLOCKED;
    }
    else
    {
        *status = STAGESTATUS_LOCKED;
    }
    return TRUE;
}

s32 randoJpAutoAim(void)
{
    return randoActive() && (s_seed.options2 & OPT2_JP_AUTOAIM);
}

s32 randoDifficulty(void)
{
    if (!randoActive())
    {
        return -1;
    }
    return s_seed.difficulty >= SEEDDIFF_LTK ? DIFFICULTY_007 : (s32)s_seed.difficulty;
}

const char *randoModeName(void)
{
    if (!randoActive() || s_seed.difficulty < SEEDDIFF_LTK || s_seed.difficulty > SEEDDIFF_DLTK)
    {
        return NULL;
    }
    return s_diffNames[s_seed.difficulty];
}

/* 007 sliders, as {reaction, health, accuracy, damage}; the menu's maximum is
 * 100% reaction and 1000% for the others.
 * LTK ("License to Kill"): enemies die in one hit, everything else maxed.
 * DLTK: everything maxed, enemies too. */
s32 randoLtkSetting(s32 which, f32 *value)
{
    static const f32 ltk[2][4] = {
        { 1.0f, 0.0f, 10.0f, 10.0f },    /* LTK */
        { 1.0f, 10.0f, 10.0f, 10.0f },   /* DLTK */
    };

    if (randoModeName() == NULL || which < 0 || which > 3)
    {
        return FALSE;
    }
    *value = ltk[s_seed.difficulty - SEEDDIFF_LTK][which];
    return TRUE;
}

s32 randoQuietObjectives(void)
{
    /* the level is loading or play has only just started (about two seconds):
     * an objective whose item is in another level flips to failed here */
    s32 quiet = s_level >= 0 && (!s_playStarted || s_tickCount < 120);

    if (s_level >= 0)
    {
        RANDOLOG("    an objective failed%s\n", quiet ? " as the level loaded (not announced)" : "");
    }
    return quiet;
}

s32 randoBestTime(s32 levelid)
{
    if (!randoActive())
    {
        return -1;
    }
    return levelid >= 0 && levelid < RANDO_LEVELS ? s_save.besttime[levelid] : 0;
}

void randoRecordTime(s32 levelid, s32 seconds)
{
    if (!randoActive() || levelid < 0 || levelid >= RANDO_LEVELS || seconds <= 0)
    {
        return;
    }
    if (s_save.besttime[levelid] == 0 || seconds < s_save.besttime[levelid])
    {
        s_save.besttime[levelid] = (u16)(seconds > 0xFFFF ? 0xFFFF : seconds);
        saveNow();
    }
}

/* ------------------------------------------------------------ platform I/O */

#ifdef PORT
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include "system.h"
#include "fs.h"

static void randoLog(const char *fmt, ...)
{
    static char path[64];
    char line[512];
    char stamp[32];
    time_t now = time(NULL);
    va_list ap;
    FILE *f;

    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);

    if (getenv("GE_RANDOLOG"))
    {
        osSyncPrintf("RANDO: %s", line);
    }
    if (!s_seed.tried)
    {
        return;
    }

    snprintf(path, sizeof(path), "$S/rando/log-%08x%08x.txt", s_seed.seedhi, s_seed.seedlo);
    f = fopen(sysResolvePath(path), "a");
    if (f != NULL)
    {
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", localtime(&now));
        fprintf(f, "%s  %s", stamp, line);
        fclose(f);
    }
}

static s32 randoIoLoadSeed(u8 *buf, s32 max)
{
    FSFile *f = fsOpen(sysResolvePath("$S/rando/seed.bin"), "rb");
    s32 n;

    if (f == NULL)
    {
        return 0;
    }
    n = fsRead(f, buf, max);
    fsClose(f);
    return n;
}

static const char *savePath(void)
{
    static char name[64];

    snprintf(name, sizeof(name), "$S/rando/save-%08x%08x.bin", s_seed.seedhi, s_seed.seedlo);
    return sysResolvePath(name);
}

static s32 randoIoLoadSave(RandoSave *save)
{
    FSFile *f = fsOpen(savePath(), "rb");
    s32 n;

    if (f == NULL)
    {
        return FALSE;
    }
    memset(save, 0, sizeof(*save));
    n = fsRead(f, save, sizeof(*save));
    fsClose(f);
    /* a version 3 save ends where the best times begin, a version 4 one where the timer does */
    return n == (s32)sizeof(*save)
        || (n == (s32)((u8 *)&save->runms - (u8 *)save) && save->version == 4)
        || (n == (s32)((u8 *)save->besttime - (u8 *)save) && save->version == 3);
}

static void randoIoSaveTimer(u32 runms, u32 runflags)
{
    RandoSave disk;

    if (randoIoLoadSave(&disk) && disk.seedlo == s_save.seedlo && disk.seedhi == s_save.seedhi)
    {
        disk.version = RANDO_SAVE_VERSION;
        disk.runms = runms;
        disk.runflags = runflags;
        randoIoWriteSave(&disk);
    }
}

static void randoIoWriteSave(const RandoSave *save)
{
    FSFile *f = fsOpen(savePath(), "wb");

    if (f != NULL)
    {
        fsWrite(f, save, sizeof(*save));
        fsClose(f);
    }
}

/* PC: the same as the N64's Expansion Pak case (randoTexturePoolBytes below).
 * Here it's needed even more: a texture's pool record is 24 bytes instead of
 * 16 (the widened data pointer) and a longer draw distance loads more rooms'
 * textures, so Dam's pool is already 92% full at the start of the original
 * level. The level heap has megabytes to spare. */
s32 randoTexturePoolBytes(s32 bytes)
{
    return bytes + 512 * 1024;
}
#else
/* N64: the seed sits in the ROM at RANDO_SEED_ROM (randomizer/n64/patch_rom.py
 * puts it there). Progress goes into the 4K EEPROM the game always had, next
 * to its own saves ("the save chip" below). */
#include <stdarg.h>
#include <PR/rcp.h>
#include "joy.h"
#include "token.h"

#define RANDO_SEED_ROM   0xFF0000   /* randomizer/n64rom.py SEED_ROM */
#define RANDO_TOKEN_ROM  0xFFB000   /* n64rom.py TOKEN_ROM (where dev carts kept the token string) */
#define RANDO_DEFAULTS_ROM 0xFFC000 /* n64rom.py DEFAULTS_ROM: "GEDF", u16 options, u8 music, u8 sfx */
#include "file2.h"

static struct
{
    s32 loaded;
    u16 options;
    u8 music, sfx;
    u8 timer;       /* flags byte 0x01: show the run timer */
} s_defaults;

static void romRead(u8 *dst, u32 rom, s32 len)
{
    /* Our own DMA request and queue, independent of the game's. The DMA lands
     * in a whole-cache-line buffer of ours (the cache over it is invalidated)
     * and is copied out. */
    static u64 chunkw[256 / 8 + 2];
    static OSIoMesg iomsg;
    static OSMesgQueue queue;
    static OSMesg msg;
    u8 *chunk = (u8 *)(((u32)chunkw + 15) & ~15);
    s32 off;

    osCreateMesgQueue(&queue, &msg, 1);
    for (off = 0; off < len; off += 256)
    {
        s32 n = len - off < 256 ? len - off : 256;

        osInvalDCache(chunk, 256);
        osPiStartDma(&iomsg, OS_MESG_PRI_NORMAL, OS_READ, rom + off, chunk, 256, &queue);
        osRecvMesg(&queue, NULL, OS_MESG_BLOCK);
        memcpy(dst + off, chunk, n);
    }
}

static s32 randoIoLoadSeed(u8 *buf, s32 max)
{
    romRead(buf, RANDO_SEED_ROM, max);
    return max;
}

static s32 s_expansionHeap;   /* the level heap is in the Expansion Pak */

/* Each level's texture pool (boss.c's -mt) is sized for the original game.
 * The items the randomizer adds bring their own textures, and once the pool
 * is full the game points whatever loads next at the start of the pool
 * (texLoad): the sky on Surface 1, Streets and Depot, an ammo icon on the HUD
 * drawn from garbage. With the Expansion Pak the level heap has room to spare. */
#define RANDO_EXTRA_TEXTURES (512 * 1024)

s32 randoTexturePoolBytes(s32 bytes)
{
    return s_expansionHeap ? bytes + RANDO_EXTRA_TEXTURES : bytes;
}

void randoUseExpansionPak(void)
{
    /* The randomizer's data and each level's added items and their models
     * need more than the stock 4 MB leaves (Dam ran out and the allocator
     * spins forever). With an Expansion Pak the level heap moves to its 4 MB,
     * which the game never uses, and the permanent heap grows into the level
     * heap's old place. Without one nothing changes. */
    extern MemoryPool g_mempPools[];

    if (osMemSize < 0x800000)
    {
        return;
    }
    s_expansionHeap = TRUE;
    g_mempPools[MEMPOOL_PERMANENT].start = g_mempPools[MEMPOOL_STAGE].start;
    g_mempPools[MEMPOOL_STAGE].start = (u8 *)0x80400000;
    g_mempPools[MEMPOOL_STAGE].pos = (u8 *)0x80400000;
    g_mempPools[MEMPOOL_STAGE].end = (u8 *)(s_ramLog ? RAM_LOG : 0x80800000);
}

void randoBootTokens(void)
{
    /* The retail game ignores the cartridge's developer token string and sets
     * its default memory tokens: a test ROM's own tokens (-level_NN -hardN
     * -rlog, at RANDO_TOKEN_ROM) are added after them. Empty on normal ROMs. */
    static char rom[640];
    static char str[64 + 640];
    u8 d[9];
    s32 i, n;

    /* the launcher's default settings (every ROM it makes has them) */
    romRead(d, RANDO_DEFAULTS_ROM, sizeof(d));
    if (d[0] == 'G' && d[1] == 'E' && d[2] == 'D' && d[3] == 'F')
    {
        s_defaults.loaded = TRUE;
        s_defaults.options = (d[4] << 8) | d[5];
        s_defaults.music = d[6];
        s_defaults.sfx = d[7];
        s_defaults.timer = d[8] & 0x01;   /* 0 in ROMs made before r6.5 */
    }

    romRead((u8 *)rom, RANDO_TOKEN_ROM, sizeof(rom));
    if (rom[0] == '\0')
    {
        return;
    }
    strcpy(str, "          -ml0 -me0 -mgfx100 -mvtx50 -mt700 -ma400 ");
    n = strlen(str);
    for (i = 0; i < (s32)sizeof(rom) - 1 && rom[i] != '\0'; i++)
    {
        str[n++] = rom[i];
    }
    str[n] = '\0';
    tokenSetString(str);
    /* noted now: every level load replaces the token string with its memory settings */
    s_logOn = tokenFind(1, "-rlog") != NULL;
    s_unlockAll = tokenFind(1, "-runlock") != NULL;
    s_listAll = tokenFind(1, "-rlistall") != NULL;
    s_ramLog = tokenFind(1, "-rram") != NULL && osMemSize >= 0x800000;
    if (s_ramLog)
    {
        u32 *h = (u32 *)RAM_LOG;

        memset((void *)RAM_LOG, 0, RAM_LOG_SIZE);
        h[0] = 0x4745524C;   /* "GERL" */
        h[1] = 0x4F473031;   /* "OG01" */
        s_logOn = TRUE;
    }
}

void *randoDefaultSettings(void *vsave, void *vscratch)
{
    save_data *save = (save_data *)vsave;
    save_data *out = (save_data *)vscratch;

    /* a save the player changed in the watch keeps its own settings */
    if (!s_defaults.loaded || save == NULL || save->options != DEFAULT_OPTIONS
        || save->music_vol != 0xFF || save->sfx_vol != 0xFF)
    {
        return save;
    }
    if (out != save)
    {
        *out = *save;
    }
    out->options = s_defaults.options;
    out->music_vol = s_defaults.music;
    out->sfx_vol = s_defaults.sfx;
    return out;
}

/* ------------------------------------------------------------ N64 item list
 *
 * L or R on the menus (mode select to briefing; file select uses L/R for its
 * delete prompt) shows every item found so far on a dark card, like the PC
 * overlay: the JANUS keycards' word, then the names in one or two columns.
 * While it is open: A or Z next page (closes after the last), B previous
 * (closes on the first), L or R close. */
#include "textrelated.h"
#include "fr.h"

/* the card fills the menu screen (440x330 on the menus, 320x240 on others) less a margin */
#define LIST_X0     (viGetX() / 11)
#define LIST_Y0     (viGetY() / 10)
#define LIST_X1     (viGetX() - viGetX() / 11)
#define LIST_Y1     (viGetY() - viGetY() / 10)
#define LIST_LINE   12
#define LIST_CHARS  26          /* a name's longest run in a two-column page */

static s32 s_listPage;          /* 1-based page shown, 0 = closed */
static s32 s_listPages = 1;     /* pages at the last draw */

static s32 listMenuAllowed(s32 menu)
{
    return s_listAll || menu == MENU_MODE_SELECT || menu == MENU_MISSION_SELECT || menu == MENU_DIFFICULTY
        || menu == MENU_007_OPTIONS || menu == MENU_BRIEFING;
}

s32 randoMenuListUpdate(s32 menu)
{
    const char *probe[1];
    u16 toggle, next, prev;

    if (!listMenuAllowed(menu) || randoMenuItemNames(probe, 0) < 0)
    {
        s_listPage = 0;
        return FALSE;
    }
    if (s_listAll && s_listPage == 0)
    {
        s_listPage = 1;   /* test ROMs: open on every screen */
    }
    toggle = joyGetButtonsPressedThisFrame(PLAYER_1, L_TRIG | R_TRIG);
    if (s_listPage == 0)
    {
        if (toggle)
        {
            s_listPage = 1;
            return TRUE;
        }
        return FALSE;
    }
    next = joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG);
    prev = joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON);
    if (toggle)
    {
        s_listPage = 0;
    }
    else if (next)
    {
        s_listPage = s_listPage < s_listPages ? s_listPage + 1 : 0;
    }
    else if (prev)
    {
        s_listPage--;   /* from page 1: closed */
    }
    return TRUE;   /* this frame's buttons were the list's */
}

/* A filled rectangle between text. The game's own helper switches the RDP to
 * fills and back to text with no pipe sync, which emulators forgive but the
 * console doesn't: the glyph still being drawn can come out as a block, or the
 * fill textured with a glyph. */
static Gfx *listRect(Gfx *gdl, s32 x0, s32 y0, s32 x1, s32 y1, u32 colour)
{
    gDPPipeSync(gdl++);
    gdl = microcode_constructor_related_to_menus(gdl, x0, y0, x1, y1, colour);
    gDPPipeSync(gdl++);
    gDPSetRenderMode(gdl++, G_RM_AA_XLU_SURF, G_RM_AA_XLU_SURF2);   /* back to microcode_constructor's text mode */
    return gdl;
}

static Gfx *listText(Gfx *gdl, s32 x, s32 y, const char *text, u32 colour)
{
    return textRender(gdl, &x, &y, (char *)text, ptrFontZurichBoldChars, ptrFontZurichBold, colour,
                      viGetX(), viGetY(), 0, 0);
}

Gfx *randoMenuListRender(Gfx *gdl, s32 menu)
{
    static const char *names[128];
    static char line[64];
    char code[8];
    s32 n, letters, rows, cols, per, first, i, k, colW, top;

    if (s_listPage == 0 || !listMenuAllowed(menu))
    {
        return gdl;
    }
    n = randoMenuItemNames(names, 128);
    if (n < 0)
    {
        return gdl;
    }
    letters = randoMenuCodeLetters(code);

    gdl = microcode_constructor(gdl);
    gdl = listRect(gdl, LIST_X0, LIST_Y0, LIST_X1, LIST_Y1, 0x000000D8);
    gdl = listRect(gdl, LIST_X0, LIST_Y0 + 17, LIST_X1, LIST_Y0 + 18, 0x40FF60A0);
    strcpy(line, "ITEMS FOUND: ");
    appendNum(line, n + (letters > 0 ? letters : 0));
    gdl = listText(gdl, LIST_X0 + 8, LIST_Y0 + 4, line, 0xFFE066FF);
    top = LIST_Y0 + 24;

    if (letters >= 0)
    {
        strcpy(line, "JANUS KEYCARDS: ");
        appendNum(line, letters);
        strcat(line, "/5");
        gdl = listText(gdl, LIST_X0 + 8, top, line, 0xFFE066FF);
        top += LIST_LINE + 2;
        for (k = 0; code[k] != '\0'; k++)
        {
            s32 sx = LIST_X0 + 14 + k * 18;

            /* a line under each letter's slot (the font has no '_') */
            gdl = listRect(gdl, sx, top + LIST_LINE, sx + 11, top + LIST_LINE + 1,
                                                         code[k] == '_' ? 0x808080DC : 0xFFE066DC);
            if (code[k] != '_')
            {
                char one[2];

                one[0] = code[k];
                one[1] = '\0';
                gdl = listText(gdl, sx + 2, top, one, 0xFFE066FF);
            }
        }
        top += LIST_LINE + 6;
        gdl = listRect(gdl, LIST_X0 + 8, top, LIST_X1 - 8, top + 1, 0x606060A0);
        top += 6;
    }

    rows = (LIST_Y1 - top - LIST_LINE - 8) / LIST_LINE;
    if (rows < 1)
    {
        rows = 1;
    }
    cols = n > rows ? 2 : 1;
    per = rows * cols;
    s_listPages = n > 0 ? (n + per - 1) / per : 1;
    if (s_listPage > s_listPages)
    {
        s_listPage = s_listPages;   /* the list shrank */
    }
    first = (s_listPage - 1) * per;
    colW = (LIST_X1 - LIST_X0 - 16) / cols;

    if (n == 0)
    {
        gdl = listText(gdl, LIST_X0 + 8, top, letters >= 0 ? "No other items yet." : "Nothing yet.", 0xD0D0D0FF);
    }
    for (i = 0; i < per && first + i < n; i++)
    {
        const char *name = names[first + i];

        if (cols == 2 && (s32)strlen(name) > LIST_CHARS)
        {
            memcpy(line, name, LIST_CHARS - 2);
            strcpy(line + LIST_CHARS - 2, "..");
            name = line;
        }
        gdl = listText(gdl, LIST_X0 + 8 + (i / rows) * colW, top + (i % rows) * LIST_LINE, name, 0xF0F0F0FF);
    }

    if (s_listPages > 1)
    {
        strcpy(line, "PAGE ");
        appendNum(line, s_listPage);
        strcat(line, "/");
        appendNum(line, s_listPages);
        gdl = listText(gdl, LIST_X1 - 60, LIST_Y0 + 4, line, 0xA0A0A0FF);
        gdl = listText(gdl, LIST_X0 + 8, LIST_Y1 - LIST_LINE - 4, "A/Z: Next Page   B: Previous Page   L/R: Close", 0xA0A0A0FF);
    }
    else
    {
        gdl = listText(gdl, LIST_X0 + 8, LIST_Y1 - LIST_LINE - 4, "L/R: Close", 0xA0A0A0FF);
    }
    return gdl;
}

/* ------------------------------------------------------------ N64 run timer
 *
 * The PC overlay's timer (randoRunTimer), for the cartridge: top-left on the
 * menus and in levels, white while the run goes, green once Cradle is beaten. */
static s32 s_timerShown;   /* the timer is on the last frame drawn */

/* the font's glyph for timer character i: '0'-'9', ':', '.' */
static struct fontchar *timerChar(s32 i)
{
    return &ptrFontZurichBoldChars[(i == 10 ? ':' : i == 11 ? '.' : '0' + i) - 0x21];
}

static u32 timerInk(void)
{
    return (s_save.runflags & RUN_FINISHED) ? 0x40FF60FF : 0xF4F4F4FF;
}

static s32 timerWanted(void)
{
    return s_defaults.timer && s_listPage == 0 && randoActive() && (s_save.runflags & RUN_STARTED)
        && !(s_save.runflags & RUN_NOTIMER);
}

/* the timer's characters in one colour, each a textured rectangle scaled by
 * `scale` (/1024): the game's text code only draws the font at its own size */
static Gfx *timerPass(Gfx *gdl, const RandoTimerPos *pos, s32 n, s32 dx, s32 y, s32 scale, u32 colour)
{
    s32 i, step = (1 << 20) / scale;   /* texels per screen pixel, s5.10 */

    gDPPipeSync(gdl++);
    gDPSetPrimColor(gdl++, 0, 0, colour >> 24, (colour >> 16) & 0xFF, (colour >> 8) & 0xFF, colour & 0xFF);
    for (i = 0; i < n; i++)
    {
        struct fontchar *g = timerChar(pos[i].glyph);
        s32 x = pos[i].x + dx, top = y + randoTimerPx(g->baseline, scale);

        gDPLoadTextureBlock(gdl++, g->pixeldata, G_IM_FMT_I, G_IM_SIZ_8b, (g->width + 7) & ~7, g->height, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
        gSPTextureRectangle(gdl++, x << 2, top << 2, (x + randoTimerPx(g->width, scale)) << 2,
                            (top + randoTimerPx(g->height, scale)) << 2, G_TX_RENDERTILE, 0, 0, step, step);
    }
    return gdl;
}

Gfx *randoTimerRender(Gfx *gdl)
{
    static char text[24];
    RandoTimerPos pos[RANDO_TIMER_CHARS];
    s32 widths[12];
    s32 i, n, x, y, scale;

    g_randoLoad.state = 0;   /* frames are being drawn again */
    if (s_leaving)
    {
        /* the level's last frame: black, like the loading screen after it.
         * The save can take long enough for the screen to be black already,
         * and the level would flash up again (seen on the console). */
        gdl = microcode_constructor(gdl);
        gdl = listRect(gdl, 0, 0, viGetX(), viGetY(), 0x000000FF);
    }
    if (!timerWanted())
    {
        s_timerShown = FALSE;
        return gdl;
    }
    timerFold();
    randoTimerText(text, shownRunMs());
    x = viGetX() / 16;   /* rando_load.c draws it in the same place */
    y = viGetY() / 16;
    scale = randoTimerScale(viGetX());
    for (i = 0; i < 12; i++)
    {
        widths[i] = timerChar(i)->width;
    }
    n = randoTimerLayout(text, widths, x, scale, pos);
    s_timerShown = TRUE;
    gdl = microcode_constructor(gdl);
    gdl = timerPass(gdl, pos, n, 1, y + 1, scale, 0x000000D0);   /* shadow: readable on snow and sky */
    gdl = timerPass(gdl, pos, n, -1, y, scale, 0x000000D0);
    gdl = timerPass(gdl, pos, n, 0, y, scale, timerInk());
    gDPPipeSync(gdl++);
    return gdl;
}

/* A stage has drawn its last frame, or a level is being left. If the timer
 * was on that frame, everything the loading screen needs goes into
 * g_randoLoad (rando_load.c): the font lives on the stage heap, which the
 * load frees and refills, so the twelve glyphs are copied while they are
 * still there. Without a frame drawn since the last call this changes
 * nothing: the loading screen already has what it needs, or there is no
 * timer to keep (menus, intro, timer off; the font may not even be loaded). */
/* The menus' last frame is out and the level picked on them loads next (the
 * briefing's mission, solo, on a seed). */
static s32 runLevelLoadsNext(void)
{
    return s_level < 0 && current_menu == MENU_RUN_STAGE && get_selected_num_players() < 2 && randoActive()
        && briefingpage >= 0 && mission_folder_setup_entries[briefingpage].stage_id == selected_stage;
}

static void loadScreenArm(s32 menu)
{
    RandoLoadScreen *L = &g_randoLoad;
    s32 i, k, bytes;

    if (!menu && !(s_save.runflags & (RUN_STARTED | RUN_NOTIMER)) && runLevelLoadsNext())
    {
        /* the run's first level: the run starts as its black screen does
         * (randoStageLoad would start it a moment later, as the load begins),
         * and the black screen shows the timer from 0 like every later level's,
         * instead of it first appearing with the intro. The menus' font is
         * still loaded. */
        runStart();
        s_timerShown = timerWanted();
    }
    if (!s_timerShown)
    {
        if (!menu && L->state == 1 && L->menu)
        {
            /* a menu page's init started a stage with no frame drawn since:
             * the load reuses the stage heap (the menus' buffer included),
             * so it becomes a stage's loading screen */
            L->menu = FALSE;
            L->cleared = FALSE;
            L->drawnW = 0;
        }
        return;
    }
    s_timerShown = FALSE;   /* the next stage must draw it again before this copies again */
    L->state = 0;
    L->lineH = 0;
    for (i = 0; i < 12; i++)
    {
        struct fontchar *g = timerChar(i);
        RandoLoadGlyph *c = &L->font[i];

        c->baseline = g->baseline;
        c->height = g->height;
        c->width = g->width;
        bytes = ((g->width + 7) & ~7) * g->height;
        if (bytes > RANDO_LOAD_GLYPH_BYTES || bytes < 0)
        {
            c->height = 0;   /* not expected for these glyphs; drawn as nothing */
            bytes = 0;
        }
        for (k = 0; k < bytes; k++)
        {
            c->pix[k] = g->pixeldata[k];
        }
        if (g->baseline + g->height > L->lineH)
        {
            L->lineH = g->baseline + g->height;
        }
    }
    timerFold();
    L->w = viGetX();
    L->h = viGetY();
    L->ink = timerInk();
    L->live = s_timerLive && !s_cradleEnd;
    L->ms = shownRunMs();
    L->since = osGetTime();   /* timerFold left under a millisecond uncounted */
    L->wait = 0;
    L->menu = menu;
    L->menuFb = (u32)ptr_menu_videobuffer & 0x1FFFFFFF;
    L->cleared = menu;   /* a menu page keeps its picture: only the timer is redrawn */
    L->drawnW = 0;
    L->state = 1;
}

void randoStageEnding(void)
{
    loadScreenArm(FALSE);
}

/* boss.c bossRunTitleStage: quitting, dying or done, back to the menus after
 * the frame being made now. */
void randoLevelLeaving(void)
{
    s_leaving = s_level >= 0 && randoActive();
}

/* front.c menu_init, before a menu page's init: some load from the cartridge
 * for a second or more (the folder, Bond's picture, the briefing), and the
 * game draws no frames meanwhile. The timer keeps counting on the picture
 * already on screen (usually the black between pages) instead of freezing
 * there; the next frame drawn takes over again. */
void randoMenuLoading(void)
{
    loadScreenArm(TRUE);
}

/* ---- the save chip ----
 *
 * GoldenEye's own chip: a 4K EEPROM, 64 blocks of 8 bytes. Flash carts pick
 * the chip by the game's ID, so the ROM keeps GoldenEye's ID and can't count
 * on a bigger one. The game fills it all, mostly with best times: 76 bytes in
 * each of its 5 folder slots. Here the folders share one set of times, which
 * leaves room for the run:
 *
 *   blocks 0-3     the game's own header
 *   blocks 4-18    5 folder slots, 3 blocks each: all but the times
 *   blocks 19-61   EepRun
 */
#define EEP_FOLDERS      4
#define EEP_FOLDER_SIZE  24
#define EEP_RUN          19

typedef struct EepRun {
    RandoSave run;
    char timesMagic[4];         /* "TIM1" */
    u8   times[sizeof(((save_data *)0)->times)];
} EepRun;

#define EEP_RUN_BLOCKS (sizeof(EepRun) / 8)
typedef char eepRunFits[EEP_RUN + EEP_RUN_BLOCKS <= 64 && sizeof(EepRun) % 8 == 0 ? 1 : -1];

void fileGenerateCRC(u8 *addressA, u8 *addressB, save_data *retval);   /* crc.c */

static EepRun s_eep;
static EepRun s_eepShadow;      /* what the EEPROM holds: only changed blocks are written */
static s32 s_eepOk = -1;
static save_data s_times;       /* only its times are used */

static s32 eepReady(void)
{
    s32 i;

    if (s_eepOk < 0)
    {
        /* one bad answer must not cost the run: the next save would write over it */
        s_eepOk = FALSE;
        for (i = 0; i < 8 && !s_eepOk; i++)
        {
            s_eepOk = joyGamePakProbe() != 0
                && joyGamePakLongRead(EEP_RUN, (u8 *)&s_eepShadow, sizeof(s_eepShadow)) == 0;
        }
        if (s_eepOk)
        {
            s_eep = s_eepShadow;
            if (memcmp(s_eep.timesMagic, "TIM1", 4) == 0)
            {
                memcpy(s_times.times, s_eep.times, sizeof(s_eep.times));
            }
        }
    }
    return s_eepOk;
}

static s32 eepWriteBlock(s32 b, const u8 *data)
{
    u64 buf;
    s32 i;

    memcpy(&buf, data, 8);
    for (i = 0; i < 3; i++)
    {
        if (joyGamePakLongWrite(EEP_RUN + b, (u8 *)&buf, 8) == 0)
        {
            memcpy((u8 *)&s_eepShadow + b * 8, data, 8);
            return TRUE;
        }
    }
    return FALSE;
}

/* Writes the changed blocks (each stalls ~15 ms), the last one first: guns and
 * ammo are in the chip before the items they came with count as found, and
 * those before the seed. Switched off at any point, an item is at worst still
 * there to be found again, never gone without its gun. */
static void eepStore(void)
{
    static const u8 zero[8];
    s32 b;

    if (!eepReady())
    {
        return;
    }
    memcpy(s_eep.timesMagic, "TIM1", 4);
    memcpy(s_eep.times, s_times.times, sizeof(s_eep.times));
    if (s_eepShadow.run.seedlo != s_eep.run.seedlo || s_eepShadow.run.seedhi != s_eep.run.seedhi)
    {
        /* another seed's run is replaced: void until the new one is complete */
        if (memcmp(&s_eepShadow, zero, 8) != 0 && !eepWriteBlock(0, zero))
        {
            s_savePending = TRUE;
            return;
        }
    }
    for (b = EEP_RUN_BLOCKS - 1; b >= 0; b--)
    {
        if (memcmp((u8 *)&s_eep + b * 8, (u8 *)&s_eepShadow + b * 8, 8) != 0
            && !eepWriteBlock(b, (u8 *)&s_eep + b * 8))
        {
            s_savePending = TRUE;   /* the order matters: the next save goes on from here */
            return;
        }
    }
}

static s32 randoIoLoadSave(RandoSave *save)
{
    if (!eepReady())
    {
        return FALSE;
    }
    *save = s_eep.run;
    return TRUE;
}

static void randoIoWriteSave(const RandoSave *save)
{
    s_eep.run = *save;
    eepStore();
}

save_data *randoTimes(void)
{
    eepReady();
    return &s_times;
}

void randoFoldersRead(save_data *saves)
{
    u64 buf[EEP_FOLDER_SIZE / 8];
    s32 i;

    for (i = 0; i < 5; i++)
    {
        joyGamePakLongRead(EEP_FOLDERS + i * (EEP_FOLDER_SIZE / 8), (u8 *)buf, sizeof(buf));
        bzero(&saves[i], sizeof(save_data));
        memcpy(&saves[i], buf, sizeof(buf));
    }
}

/* the folder, then its new time if it has one */
void randoFolderWrite(save_data *save, s32 slot)
{
    s32 head = (s32)(save->times - (u8 *)save);
    u64 buf[EEP_FOLDER_SIZE / 8];

    bzero(save->times, sizeof(save_data) - head);
    fileGenerateCRC(&save->completion_bitflags, (u8 *)(save + 1), save);
    memcpy(buf, save, sizeof(buf));
    joyGamePakLongWrite(EEP_FOLDERS + slot * (EEP_FOLDER_SIZE / 8), (u8 *)buf, sizeof(buf));
    eepStore();
}

/* ---- end of the save chip ---- */

/* Test ROMs only (token -rlog): the progress log goes to the IS-Viewer port,
 * which emulators print. Never written on a normal ROM. */
int _Printf(char *(*prout)(char *, const char *, u32), char *arg, const char *fmt, va_list args);

static char *s_isvEnd;

static char *isvOut(char *dst, const char *src, u32 n)
{
    while (n-- > 0 && dst < s_isvEnd)
    {
        *dst++ = *src++;
    }
    return dst;
}

/* Test ROMs only (token -rram): a 64 KB log at the top of the Expansion Pak.
 * Header words: magic "GERLOG01", bytes written so far, heartbeat (ticks),
 * last place (1 tick, 2 stage load), current stage. Text follows at +0x40,
 * wrapping. Read out of the emulator's memory by a tool. */

static void ramLogBeat(s32 where)
{
    extern s32 g_CurrentStageToLoad;
    u32 *h = (u32 *)RAM_LOG;

    if (!s_ramLog)
    {
        return;
    }
    h[3]++;
    h[4] = where;
    h[5] = g_CurrentStageToLoad;
}

static void ramLogWrite(const char *s, s32 n)
{
    u32 *h = (u32 *)RAM_LOG;
    u8 *text = (u8 *)RAM_LOG + RAM_LOG_TEXT;
    s32 room = RAM_LOG_SIZE - RAM_LOG_TEXT, i;

    for (i = 0; i < n; i++)
    {
        text[(h[2] + i) % room] = s[i];
    }
    h[2] += n;
}

static void randoLog(const char *fmt, ...)
{
    static char line[256];
    va_list ap;
    s32 n, i;

    if (!s_logOn)
    {
        return;
    }
    s_isvEnd = line + sizeof(line) - 4;
    va_start(ap, fmt);
    n = _Printf(isvOut, line, fmt, ap);
    va_end(ap);
    if (n > (s32)sizeof(line) - 4)
    {
        n = sizeof(line) - 4;
        line[n - 1] = '\n';   /* cut short: still a whole line */
    }
    if (s_ramLog)
    {
        ramLogWrite(line, n);
        return;
    }
    for (i = 0; i < n; i += 4)
    {
        while (IO_READ(PI_STATUS_REG) & (PI_STATUS_DMA_BUSY | PI_STATUS_IO_BUSY))
        {
        }
        IO_WRITE(0x13FF0020 + i, ((u32)(u8)line[i] << 24) | ((u32)(u8)line[i + 1] << 16)
                                 | ((u32)(u8)line[i + 2] << 8) | (u8)line[i + 3]);
    }
    while (IO_READ(PI_STATUS_REG) & (PI_STATUS_DMA_BUSY | PI_STATUS_IO_BUSY))
    {
    }
    /* Mupen64Plus 2.6 never rewinds its line buffer after printing (every later
     * line came out empty): an oversized length trips its overflow reset first */
    IO_WRITE(0x13FF0014, 0x10000);
    while (IO_READ(PI_STATUS_REG) & (PI_STATUS_DMA_BUSY | PI_STATUS_IO_BUSY))
    {
    }
    IO_WRITE(0x13FF0014, n);
}
#endif

#endif /* GE_RANDOMIZER */
