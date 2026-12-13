/*
 * The run timer while a stage loads (N64 only).
 *
 * Between stages the game draws no frames for a second or two: the TV keeps
 * the last one (the timer frozen on it), then goes black. When a stage ends,
 * rando.c's randoStageEnding fills in g_randoLoad; from then on the scheduler
 * thread (sched.c, every video retrace) blanks the screen and draws the
 * running timer straight into the framebuffer, the same glyphs at the same
 * place, until the next stage draws its first frame (randoTimerRender clears
 * g_randoLoad.state).
 *
 * build_base.sh copies this file to the decomp's src/, and game.patch links it
 * with the boot code, next to sched.c. It must stay there and call nothing in
 * src/game: the scheduler runs from power-on, before the game code is mapped,
 * and the game code is paged in from the cartridge on demand, which must not
 * happen on the scheduler thread while a stage is loading from it. So this
 * uses only libultra and the copies in g_randoLoad.
 */
#ifdef GE_RANDOMIZER

#include <ultra64.h>
#include <PR/rcp.h>
#include "game/rando.h"

RandoLoadScreen g_randoLoad;

/* the game's two framebuffers (cfb.c); the 440x330 menus also draw every
 * other frame into a buffer on the stage heap, which the next stage's load
 * reuses: the CPU only ever writes in here */
extern u8 cfb_16[2][320 * 240 * 2];

#define K1(p) ((u16 *)(((u32)(p) & 0x1FFFFFFF) | 0xA0000000))   /* uncached: what the VI reads */

static void putNum(char **p, u32 v, s32 width)
{
    char tmp[12];
    s32 n = 0;

    do
    {
        tmp[n++] = '0' + v % 10;
        v /= 10;
    } while (v > 0 && n < 11);
    while (n < width)
    {
        tmp[n++] = '0';
    }
    while (n > 0)
    {
        *(*p)++ = tmp[--n];
    }
}

/* the time as "1:02.3" / "1:02:03.4" from ms; rando.c uses it too */
void randoTimerText(char *text, u32 ms)
{
    u32 h = ms / 3600000u, m = ms / 60000u % 60u, sec = ms / 1000u % 60u;
    char *p = text;

    if (h)
    {
        putNum(&p, h, 1);
        *p++ = ':';
        putNum(&p, m, 2);
    }
    else
    {
        putNum(&p, m, 1);
    }
    *p++ = ':';
    putNum(&p, sec, 2);
    *p++ = '.';
    putNum(&p, ms / 100u % 10u, 1);
    *p = '\0';
}

/* The timer's size, /1024 of the font's pixels, for a framebuffer `fbw`
 * pixels wide: the TV shows the 320-wide levels and the 440-wide menus at the
 * same width, so the font alone looks bigger in levels than on the menus. The
 * timer is scaled to look the same everywhere, halfway between the two. */
s32 randoTimerScale(s32 fbw)
{
    return RANDO_TIMER_SIZE * fbw / 320;
}

/* The glyph's size on screen. */
s32 randoTimerPx(s32 texels, s32 scale)
{
    return (texels * scale + 512) >> 10;
}

/* Where each character goes, from `x`: digits centred in cells as wide as the
 * widest digit, so the time doesn't wobble as it counts and the thin "1"s
 * don't run into their neighbours, one font pixel apart. widths[] are the
 * font's: '0'-'9', ':', '.'. Returns the character count. */
s32 randoTimerLayout(const char *text, const s32 *widths, s32 x, s32 scale, RandoTimerPos *out)
{
    s32 cell = 0, i, n = 0, at = x << 10, w;

    for (i = 0; i < 10; i++)
    {
        cell = widths[i] > cell ? widths[i] : cell;
    }
    for (i = 0; text[i] != '\0' && n < RANDO_TIMER_CHARS; i++, n++)
    {
        s32 c = text[i] == ':' ? 10 : text[i] == '.' ? 11 : text[i] - '0';

        out[n].glyph = c;
        w = widths[c];
        if (c < 10)
        {
            out[n].x = (at + (cell - w) * scale / 2 + 512) >> 10;
            at += (cell + 1) * scale;
        }
        else
        {
            out[n].x = (at + 512) >> 10;
            at += (w + 1) * scale;
        }
    }
    return n;
}

/* A glyph's coverage at (u, v), in 1/1024 texels: bilinear, clamped at the
 * edges (what the RDP does with the in-game timer's textured rectangles). */
static s32 texel(const RandoLoadGlyph *g, s32 stride, s32 u, s32 v)
{
    s32 u0 = u >> 10, v0 = v >> 10, fu = u & 1023, fv = v & 1023, u1, v1, top, bot;

    u0 = u0 >= stride ? stride - 1 : u0;
    v0 = v0 >= g->height ? g->height - 1 : v0;
    u1 = u0 + 1 >= stride ? u0 : u0 + 1;
    v1 = v0 + 1 >= g->height ? v0 : v0 + 1;
    top = g->pix[v0 * stride + u0] * (1024 - fu) + g->pix[v0 * stride + u1] * fu;
    bot = g->pix[v1 * stride + u0] * (1024 - fu) + g->pix[v1 * stride + u1] * fu;
    return ((top >> 10) * (1024 - fv) + (bot >> 10) * fv) >> 10;
}

static void fbGlyph(u16 *fb, s32 w, s32 h, const RandoLoadGlyph *g, s32 x, s32 y, s32 scale, u32 colour)
{
    s32 stride = (g->width + 7) & ~7;
    s32 r = colour >> 24, gr = (colour >> 16) & 0xFF, b = (colour >> 8) & 0xFF, a = colour & 0xFF;
    s32 gw = randoTimerPx(g->width, scale), gh = randoTimerPx(g->height, scale);
    s32 top = y + randoTimerPx(g->baseline, scale);
    s32 step = (1 << 20) / scale;   /* texels per screen pixel, /1024 */
    s32 row, col;

    if (g->height <= 0)
    {
        return;
    }
    for (row = 0; row < gh; row++)
    {
        s32 py = top + row;

        if (py < 0 || py >= h)
        {
            continue;
        }
        for (col = 0; col < gw; col++)
        {
            s32 px = x + col, k, pr, pg, pb;
            u16 *dst;

            if (px < 0 || px >= w)
            {
                continue;
            }
            k = texel(g, stride, col * step, row * step) * a / 255;   /* coverage x the colour's alpha */
            if (k == 0)
            {
                continue;
            }
            dst = &fb[py * w + px];
            pr = (*dst >> 11) & 0x1F;
            pg = (*dst >> 6) & 0x1F;
            pb = (*dst >> 1) & 0x1F;
            pr = (pr * (255 - k) + (r >> 3) * k) / 255;
            pg = (pg * (255 - k) + (gr >> 3) * k) / 255;
            pb = (pb * (255 - k) + (b >> 3) * k) / 255;
            *dst = (u16)((pr << 11) | (pg << 6) | (pb << 1) | 1);
        }
    }
}

static void fbClear(u16 *fb, s32 count)
{
    u32 *p = (u32 *)fb;
    s32 i;

    for (i = 0; i < count / 2; i++)
    {
        p[i] = 0x00010001;   /* black, opaque */
    }
}

void randoLoadRetrace(void)
{
    /* the scheduler thread's stack is 512 bytes: nothing big on it */
    static char text[24];
    static RandoTimerPos pos[RANDO_TIMER_CHARS];
    static s32 widths[12];
    static u32 blanked;   /* the framebuffer last cleared */
    RandoLoadScreen *L = &g_randoLoad;
    void *cur;
    u16 *fb;
    u32 phys, lo, ms;
    s32 w, h, i, n, x0, y0, x1, y1, x, y, row, scale, ours;

    if (L->state != 1)
    {
        return;
    }
    /* the stage's last frame is still being shown; a menu page's init is
     * usually quick, and the game's next frame then takes over by itself */
    if (++L->wait < (L->menu ? 10 : 3))
    {
        return;
    }
    cur = osViGetCurrentFramebuffer();
    if (cur == NULL)
    {
        return;
    }
    /* draw into the picture on screen, even with a buffer swap pending: the
     * game has stopped drawing, so nothing else writes there (12-05: this
     * waited for no swap to be pending, and on the console the timer froze) */
    phys = (u32)cur & 0x1FFFFFFF;
    lo = (u32)cfb_16 & 0x1FFFFFFF;
    ours = phys >= lo && phys < lo + sizeof(cfb_16);
    /* the width the TV is showing now: the next stage's buffers can be set
     * up while it loads (both screen sizes are 4:3) */
    w = IO_READ(VI_WIDTH_REG) & 0xFFF;
    h = w == L->w ? L->h : w * 3 / 4;
    if (w < 64 || h <= 0 || (u32)(w * h * 2) > sizeof(cfb_16))
    {
        return;
    }
    if (w != L->drawnW)   /* new size: everything goes black again (not on a menu page) */
    {
        L->cleared = L->menu;
        L->drawnW = w;
    }
    if (L->menu)
    {
        /* a menu page loading: the stage heap stays as it is, so the menus'
         * own buffer is drawn into as well, and nothing is blanked or swapped */
        if (ours ? phys + (u32)(w * h * 2) > lo + sizeof(cfb_16) : phys != L->menuFb)
        {
            return;
        }
    }
    else if (!ours || phys + (u32)(w * h * 2) > lo + sizeof(cfb_16))
    {
        /* showing a stage-heap buffer: blank one of ours and show that instead */
        fbClear(K1(cfb_16[0]), w * h);
        L->cleared = TRUE;
        blanked = lo;
        osViSwapBuffer(cfb_16[0]);
        return;
    }
    fb = K1(cur);
    x = w / 16;   /* rando.c randoTimerRender's place */
    y = h / 16;
    scale = randoTimerScale(w);
    ms = L->ms;
    if (L->live)
    {
        ms += (u32)(OS_CYCLES_TO_USEC(osGetTime() - L->since) / 1000);
    }
    randoTimerText(text, ms);
    for (i = 0; i < 12; i++)
    {
        widths[i] = L->font[i].width;
    }
    n = randoTimerLayout(text, widths, x, scale, pos);

    /* the first time the whole screen goes black, and again if a frame that was
     * still being drawn has come up since */
    if (!L->cleared || (!L->menu && phys != blanked))
    {
        fbClear(fb, w * h);
        L->cleared = TRUE;
        blanked = phys;
    }
    else   /* afterwards: only behind the timer */
    {
        x0 = x - 3;
        y0 = y - 2;
        x1 = (n ? pos[n - 1].x + randoTimerPx(L->font[pos[n - 1].glyph].width, scale) : x) + 4;
        y1 = y + randoTimerPx(L->lineH, scale) + 3;
        x0 = x0 < 0 ? 0 : x0;
        y0 = y0 < 0 ? 0 : y0;
        x1 = x1 > w ? w : x1;
        y1 = y1 > h ? h : y1;
        for (row = y0; row < y1; row++)
        {
            for (i = x0; i < x1; i++)
            {
                fb[row * w + i] = 0x0001;
            }
        }
    }
    for (i = 0; i < n; i++)
    {
        fbGlyph(fb, w, h, &L->font[pos[i].glyph], pos[i].x, y, scale, L->ink);
    }
}

#endif /* GE_RANDOMIZER */
