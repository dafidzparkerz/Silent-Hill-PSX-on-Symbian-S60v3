/* The disc: the .bin of 2352 byte sectors, or the packed .cdz (cdz.h), told apart by what is inside. Included by hle.c.
   Of the packed one a block (16 sectors) is read in the background like the .bin, and unpacked by the game's thread when it is there: one at a time, so a picture never waits for more than one */
#include "cdz.h"
enum { DTAB = 16384, AHEAD = 32 };
static NOSAVED int s_disc = -1; static NOSAVE int s_discSec, s_isCdz; static NOSAVE Cdz s_cdz; static NOSAVE u32 s_dtab[DTAB];
static NOSAVE u8 s_dqB[CDZ_BSIZE + 16]; static NOSAVE struct { int on, id, len; } s_dp;          /* the packed block on its way */
static NOSAVE struct { int lba, n, at; u8 *b; } s_dq;                                             /* the sectors asked for; at: looked at so far */
NOSAVE unsigned s_dskUs, s_dskMax, s_dskN;                               /* for the log: time to unpack, the longest, blocks */
#ifdef PHONE
#define DCLOCK (unsigned)plat_us()
#else
#define DCLOCK 0                                                         /* tests: asking for the time moves the clock on */
#endif
/* 0 good, 1 no such file, 5 damaged */
static int d_open(const char *p) { int n; s_isCdz = 0; s_dp.on = 0; s_disc = p_open(p, 0); if (s_disc < 0) return 1; n = cdz_tabsize(p_read, s_disc); if (n < 0) { s_discSec = p_size(s_disc) / 2352; return 0; }
	if (n > (int)sizeof s_dtab || cdz_open(&s_cdz, p_read, s_disc, s_dtab) || (int)s_cdz.hd[12] != p_size(s_disc)) return 5; s_isCdz = 1; s_discSec = s_cdz.nsec; hle_log("disc: packed, %d sectors\n", s_discSec); return 0; }
static void dp_end(void) { unsigned t; int n; if (!s_dp.on) return; s_dp.on = 0; n = p_read_wait(); if (n != s_dp.len) return; t = DCLOCK; memset(s_dqB + n, 0, 8); cdz_give(&s_cdz, s_dp.id, s_dqB, n); t = DCLOCK - t; s_dskUs += t; s_dskN++; if (t > s_dskMax) s_dskMax = t; }     /* after an error the block is read again when its sector is used */
static int dp_begin(int lba) { int id, at, len; if (!cdz_need(&s_cdz, lba, &id, &at, &len)) return 0; s_dp.on = 1; s_dp.id = id; s_dp.len = len; p_read_start(s_disc, at, s_dqB, len); return 1; }
/* sectors in the background, one order at a time */
static void d_start(int lba, void *b, int n) { if (!s_isCdz) { p_read_start(s_disc, lba * 2352, b, n * 2352); return; } dp_end(); s_dq.lba = lba; s_dq.b = b; s_dq.n = n; s_dq.at = 0; while (s_dq.at < n && !dp_begin(lba + s_dq.at)) s_dq.at++; }
static int d_ready(void) { if (!s_isCdz) return p_read_ready(); while (s_dp.on) { if (!p_read_ready()) return 0; dp_end(); while (++s_dq.at < s_dq.n && !dp_begin(s_dq.lba + s_dq.at)) ; } return 1; }
static int d_wait(void) { if (!s_isCdz) return p_read_wait(); dp_end(); return cdz_read(&s_cdz, s_dq.lba * 2352, s_dq.b, s_dq.n * 2352); }
/* One sector of a running stream; of sound in other channels than ff/fc (< 0: all are wanted) only the head, their blocks are not touched. Then the next missing block within AHEAD sectors is sent for */
static int d_other(int lba, int ff, int fc) { const u8 *h = cdz_sub(&s_cdz, lba); return h && ff >= 0 && (h[2] & 0x44) == 0x44 && (h[0] != ff || h[1] != fc); }
static int d_stream(int lba, u8 *raw, int ff, int fc) { int i, id, at, len; if (d_other(lba, ff, fc)) memcpy(raw + 16, cdz_sub(&s_cdz, lba), 8); else {
		if (s_dp.on && cdz_need(&s_cdz, lba, &id, &at, &len) && id == s_dp.id) dp_end(); if (cdz_sector(&s_cdz, lba, raw) < 0) return 0; }
	if (s_dp.on && p_read_ready()) dp_end(); for (i = 1; !s_dp.on && i <= AHEAD && lba + i < s_discSec; i++) if (!d_other(lba + i, ff, fc) && dp_begin(lba + i)) break; return 1; }
