/* The console around the game: interrupts, clock, pads, events, disc drive, memory cards and the change from one program to the next.
   Nothing here runs by itself: interrupts are looked for (hle_poll) wherever the game waits or lets them in again. */
#include "plat_api.h"
#include "spad.h"
#include "state.h"
NOSAVE char g_dir[256];
#include <kernel.h>
#include <stdarg.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef long long s64;
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); int memcmp(const void *, const void *, __SIZE_TYPE__);
unsigned g_scratch[256] __attribute__((aligned(1024))); 

/* ---- small library ---- */
static int fmt(char *o, int cap, const char *f, const u32 *a) { int n = 0;
#define PUT(c) { if (n < cap - 1) o[n] = c; n++; }
	for (; *f; f++) { int w = 0, z = 0, left = 0, i = 0, neg = 0; char t[16]; u32 v; if (*f != '%') { PUT(*f); continue; } f++; if (*f == '-') { left = 1; f++; } if (*f == '0') z = 1; while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0'; while (*f == 'l' || *f == 'h') f++;
		if (*f == '%') { PUT('%'); continue; } if (*f == 'c') { PUT((char)*a++); continue; }
		if (*f == 's') { const char *s = (const char *)*a++; int l = 0; if (!s) s = "(null)"; while (s[l]) l++; if (!left) for (i = l; i < w; i++) PUT(' '); for (i = 0; i < l; i++) PUT(s[i]); if (left) for (; i < w; i++) PUT(' '); continue; }
		v = *a++; if (*f == 'd' || *f == 'i') { if ((int)v < 0) { neg = 1; v = -v; } } else if (*f != 'u' && *f != 'x' && *f != 'X' && *f != 'p') continue;
		if (*f == 'x' || *f == 'X' || *f == 'p') do t[i++] = "0123456789abcdef"[v & 15]; while (v >>= 4); else do t[i++] = '0' + v % 10; while (v /= 10);
		if (neg) { if (z) { PUT('-'); w--; } else t[i++] = '-'; } if (!left) for (; w > i; w--) PUT(z ? '0' : ' '); neg = i; while (i) PUT(t[--i]); if (left) for (; w > neg; w--) PUT(' '); }
	o[n < cap ? n : cap - 1] = 0; return n; }
void hle_log(const char *f, ...) { char b[300]; va_list a; va_start(a, f); fmt(b, sizeof b, f, (const u32 *)a); plat_log(b); }
int hle_printf(const char *f, ...) { char b[300]; va_list a; va_start(a, f); fmt(b, sizeof b, f, (const u32 *)a); plat_log(b); return 0; }
int hle_sprintf(char *o, const char *f, ...) { va_list a; va_start(a, f); return fmt(o, 240, f, (const u32 *)a); }
/* null pointers: address 0 could be read on the console */
int hle_strcmp(const char *a, const char *b) { if (!a) a = ""; if (!b) b = ""; while (*a && *a == *b) a++, b++; return (u8)*a - (u8)*b; }
int hle_strncmp(const char *a, const char *b, int n) { if (!a) a = ""; if (!b) b = ""; for (; n > 0; n--, a++, b++) { if (*a != *b) return (u8)*a - (u8)*b; if (!*a) break; } return 0; }
char *hle_strcpy(char *d, const char *s) { char *r = d; if (!s) s = ""; while ((*d++ = *s++)) ; return r; }
int hle_strlen(const char *s) { int n = 0; if (!s) return 0; while (s[n]) n++; return n; }
char *hle_strcat(char *d, const char *s) { hle_strcpy(d + hle_strlen(d), s); return d; }
char *hle_strncpy(char *d, const char *s, int n) { int i = 0; if (!s) s = ""; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
int hle_abs(int v) { return v < 0 ? -v : v; }
int hle_toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
void bzero(void *p, int n) { memset(p, 0, n); }

/* ---- interrupts ---- */
/* the clock of the game: it stands still while the save state window is open, and goes on from the time of a loaded state */
static NOSAVE s64 s_off; static NOSAVE int s_stop; static NOSAVE u64 s_held; static u64 now(void) { return s_stop ? s_held : plat_us() + s_off; }
u64 hle_now(void) { return now(); } void hle_setNow(u64 t) { s_held = t; } void hle_away(int begin) { if (begin) { s_held = now(); s_stop = 1; } else if (s_stop) { s_off = s_held - plat_us(); s_stop = 0; } }
static NOSAVE int in_irq; static int crit; static int s_got; static u32 s_polls;
#define VB_US 16718
static u64 s_next; static int s_vb, s_seen; static void (*vb_cb)(void);
static void pad_put(void); static int cd_poll(void); static int ev_poll(void);
static u32 s_rc2; static void sequencer(void);
static void vblank(void) { s_vb++; pad_put(); if (vb_cb) vb_cb(); sequencer(); spu_sync(); }
void hle_quit(void);
void hle_poll(void) { u64 n; int k = 0;
	if (in_irq || crit) return; if (plat_quit()) hle_quit();
	in_irq = 1; s_polls++; n = now(); if (!s_next) s_next = n + VB_US;
	if (n > s_next + 30 * VB_US) s_next = n;                              /* the phone was busy elsewhere */
	while (n >= s_next) { vblank(); s_next += VB_US; s_got = 1; }
	while (k++ < 64 && (cd_poll() | ev_poll() | mdec_poll())) s_got = 1;
	gpu_vblank(); in_irq = 0; }
static unsigned cd_wait(u64 n);
/* an empty waiting loop of the game */
void hle_wait(void) { s_got = 0; hle_poll(); if (!s_got && !in_irq) { u64 n = now(); unsigned w = n < s_next ? (unsigned)(s_next - n) : 0, c = cd_wait(n); if (c < w) w = c; if (w) plat_sleep_us(w); hle_poll(); } }
int EnterCriticalSection(void) { int r = !crit; if (!in_irq) crit = 1; return r; }
void ExitCriticalSection(void) { if (in_irq) return; crit = 0; hle_poll(); }
int VSync(int mode) { int t; if (mode < 0) { hle_poll(); return s_vb; } if (mode == 1) return (int)((now() / 64) & 0xffff);
	hle_poll(); if (mode == 0) t = s_vb + 1; else { t = s_seen + mode; if (t <= s_vb) t = s_vb; }
	if (in_irq) return 0; crit = 0; while (s_vb < t) hle_wait(); s_seen = s_vb; return 0; }
void *VSyncCallback(void (*f)(void)) { void *o = (void *)vb_cb; vb_cb = f; return o; }
int ResetCallback(void) { return 0; }
int StopCallback(void) { vb_cb = 0; return 0; }
void FlushCache(void) {}
/* counters: 1 counts picture lines, 2 (system clock / 8) drives the music: smf_timer, 577 times a second, taken in one go after each picture tick */
static u64 s_line0; static u32 s_rc2t = 7328; static int s_rc2on;
int GetRCnt(int s) { hle_poll(); return (s & 0xffff) == 1 ? (int)((now() - s_line0) * 15734 / 1000000) & 0xffff : 0; }
int ResetRCnt(int s) { if ((s & 0xffff) == 1) s_line0 = now(); return 1; }
int SetRCnt(int s, u16 t, int m) { if ((s & 0xffff) == 2) { s_rc2t = t ? t : 65536; s_rc2 = 0; } else ResetRCnt(s); return 1; }
int StartRCnt(int s) { if ((s & 0xffff) == 2) s_rc2on = 1; return 1; } int StopRCnt(int s) { if ((s & 0xffff) == 2) s_rc2on = 0; return 1; }
int SetSp(int v) { return v; }                                          /* the game puts its stack into the scratchpad for some calculations */
int SetIntrMask(int v) { return 0; } void *DMACallback(int c, void *f) { return 0; } void _patch_gte(void) {}

/* ---- pads: port 1 a digital pad, port 2 empty ---- */
static u8 *s_pad[2]; static int s_padOn;
static NOSAVE u8 h0[16], r0[16]; static NOSAVE unsigned carry, last;
/* what was pressed in the save state window is not for the game */
static void pad_forget(void) { int i; const volatile u8 *n = plat_key_counts(); for (i = 0; n && i < 16; i++) { h0[i] = n[i]; r0[i] = n[16 + i]; } carry = last = 0; }
static void pad_put(void) { const volatile u8 *n = plat_key_counts(); unsigned hit = 0, rel = 0, b, again; int i;
	if (!s_padOn || !s_pad[0]) return;
	for (i = 0; n && i < 16; i++) { u8 h = n[i], r = n[16 + i]; if ((signed char)(h - h0[i]) > 0) hit |= 1u << i; if (r != r0[i]) rel |= 1u << i; h0[i] = h; r0[i] = r; }
	b = plat_buttons() | hit | carry; again = last & rel & hit; b &= ~again; carry = again; last = b; b = ~b;      /* a short press still lasts one picture */
	s_pad[0][0] = 0; s_pad[0][1] = 0x41; s_pad[0][2] = b; s_pad[0][3] = b >> 8; if (s_pad[1]) s_pad[1][0] = 0xff; }
void PadInitDirect(u8 *a, u8 *b) { s_pad[0] = a; s_pad[1] = b; if (a) a[0] = 0xff; if (b) b[0] = 0xff; }
void PadStartCom(void) { s_padOn = 1; }
void PadStopCom(void) { s_padOn = 0; }
int PadGetState(int port) { return port == 0 ? 6 : 0; }
int PadInfoMode(int p, int t, int o) { return p == 0 && t == 1 ? 4 : 0; } int PadSetMainMode(int p, int o, int l) { return 1; } int PadChkVsync(void) { return 1; }
void PadSetAct(int p, u8 *t, int n) {}
int PadSetActAlign(int p, u8 *t) { return 1; }

/* ---- events ---- */
static struct { u32 desc; int spec, mode, on, got; int (*fn)(void); } s_ev[32]; static struct { u32 desc; int spec; } s_evq[8]; static int s_evn;
int OpenEvent(u32 desc, int spec, int mode, int (*fn)(void)) { int i; for (i = 0; i < 32; i++) if (!s_ev[i].desc) { s_ev[i].desc = desc; s_ev[i].spec = spec; s_ev[i].mode = mode; s_ev[i].fn = fn; s_ev[i].on = s_ev[i].got = 0; return i; } return -1; }
int CloseEvent(int e) { if ((u32)e < 32) s_ev[e].desc = 0; return 1; }
int EnableEvent(int e) { if ((u32)e < 32) s_ev[e].on = 1; return 1; }
int DisableEvent(int e) { if ((u32)e < 32) s_ev[e].on = 0; return 1; }
static void deliver(u32 desc, int spec) { if (s_evn < 8) { s_evq[s_evn].desc = desc; s_evq[s_evn++].spec = spec; } }
static int ev_poll(void) { int i, q; if (!s_evn) return 0; for (q = 0; q < s_evn; q++) for (i = 0; i < 32; i++) if (s_ev[i].desc == s_evq[q].desc && s_ev[i].spec == s_evq[q].spec && s_ev[i].on) { s_ev[i].got = 1; if (s_ev[i].fn) s_ev[i].fn(); } s_evn = 0; return 1; }
int TestEvent(int e) { if ((u32)e >= 32 || !s_ev[e].got) return 0; s_ev[e].got = 0; return 1; }
int WaitEvent(int e) { return 1; }
static void sequencer(void) { int i; if (!s_rc2on) return; s_rc2 += (u32)((u64)VB_US * 42336 / 10000 * 1);
	for (i = 0; i < 32; i++) if (s_ev[i].desc == RCntCNT2 && s_ev[i].on && s_ev[i].fn) { while (s_rc2 >= s_rc2t && s_rc2on) { s_rc2 -= s_rc2t; s_ev[i].fn(); } return; } s_rc2 = 0; }

/* ---- memory card: one image in port 1, the usual 128 KB format of the emulators ---- */
#define SW(e) deliver(SwCARD, e)
#define HW(e) deliver(HwCARD, e)
static NOSAVE u8 s_card[0x20000]; static NOSAVE char s_cardPath[256]; static NOSAVE int s_cardOk;
#define DIR(b) (s_card + (b) * 128)
#define RD32(p) ((p)[0] | (p)[1] << 8 | (p)[2] << 16 | (p)[3] << 24)
static void wr32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void sum(u8 *f) { int i, x = 0; for (i = 0; i < 127; i++) x ^= f[i]; f[127] = x; }
static void freeBlock(int b) { u8 *d = DIR(b); memset(d, 0, 128); d[0] = 0xa0; d[8] = d[9] = 0xff; sum(d); }
static void cardFormat(void) { int i; memset(s_card, 0, sizeof s_card); s_card[0] = 'M'; s_card[1] = 'C'; sum(s_card); for (i = 1; i < 16; i++) freeBlock(i); for (i = 16; i < 36; i++) { memset(DIR(i), 0xff, 128); memset(DIR(i) + 4, 0, 4); DIR(i)[127] = 0; sum(DIR(i)); } memcpy(DIR(63), s_card, 128); }
static void cardSave(int pos, int n) { int h = p_open(s_cardPath, 2), r; if (h < 0) { h = p_open(s_cardPath, 1); pos = 0; n = sizeof s_card; } if (h < 0) { hle_log("memory card file cannot be written: %s\n", s_cardPath); return; }
	r = p_write(h, pos, s_card + pos, n); p_close(h); if (r != n) hle_log("memory card file: write failed\n"); }
static void cardLoad(void) { int h = p_open(s_cardPath, 0); if (h >= 0 && p_read(h, 0, s_card, sizeof s_card) == (int)sizeof s_card) s_cardOk = 1; else cardFormat(); if (h >= 0) p_close(h); s_cardOk = 1; }
static NOSAVED int s_newCard = 1;
void _bu_init(void) {} void InitCARD(int v) {} int StartCARD(void) { return 1; } int StopCARD(void) { return 1; }
int _card_info(int ch) { if (ch >> 4) SW(EvSpTIMOUT); else if (s_newCard) SW(EvSpNEW); else SW(EvSpIOE); return 1; }
int _card_clear(int ch) { s_newCard = 0; HW(EvSpIOE); return 1; }
int _card_load(int ch) { if (ch >> 4) SW(EvSpTIMOUT); else if (s_card[0] != 'M' || s_card[1] != 'C') SW(EvSpNEW); else SW(EvSpIOE); return 1; }
int _card_read(int ch, int b, u8 *d) { if (ch >> 4 || (u32)b >= 1024) { HW(EvSpTIMOUT); return 1; } memcpy(d, s_card + b * 128, 128); HW(EvSpIOE); return 1; }
int _card_write(int ch, int b, u8 *d) { if (ch >> 4 || (u32)b >= 1024) { HW(EvSpTIMOUT); return 1; } if (d) { memcpy(s_card + b * 128, d, 128); cardSave(b * 128, 128); } HW(EvSpIOE); return 1; }
/* files on it: "bu00:NAME" */
static const char *cardName(const char *p) { if (p[0] != 'b' || p[1] != 'u' || p[2] != '0') return 0; while (*p && *p != ':') p++; return *p ? p + 1 : 0; }
static int s_scan; static char s_pat[24];
static int match(const char *p, const char *n) { for (; *p; p++, n++) { if (*p == '*') { p++; do if (match(p, n)) return 1; while (*n++); return 0; } if (*p == '?' ? !*n : *p != *n) return 0; } return !*n; }
static int cardFind(const char *n) { int i; if (n) for (i = 1; i < 16; i++) if (DIR(i)[0] == 0x51 && !hle_strncmp((char *)DIR(i) + 10, n, 20)) return i; return 0; }
struct DIRENTRY *nextfile(struct DIRENTRY *e) { for (; s_scan < 16; s_scan++) { u8 *d = DIR(s_scan); if (d[0] == 0x51 && match(s_pat, (char *)d + 10)) { memset(e, 0, sizeof *e); memcpy(e->name, d + 10, 20); e->attr = 0;                       /* a name of 20 letters runs on into it */ e->size = RD32(d + 4); e->head = s_scan; s_scan++; return e; } } return 0; }
struct DIRENTRY *hle_firstfile(char *path, struct DIRENTRY *e) { const char *n = cardName(path); int i; if (!n) return 0; for (i = 0; i < 23 && n[i]; i++) s_pat[i] = n[i]; s_pat[i] = 0; s_scan = 1; return nextfile(e); }
static NOSAVE struct { int used, blk, pos, size, nowait; } s_fd[4];
int hle_open(const char *path, int mode) { const char *n = cardName(path); int b, i; if (!n) return -1; b = cardFind(n);
	if (mode & 0x200) { int want = (u32)mode >> 16, fr = 0, prev = 0, first = 0; if (b) return -1; if (want < 1) want = 1; for (i = 1; i < 16; i++) if ((DIR(i)[0] & 0xf0) == 0xa0) fr++; if (fr < want) return -1;
		for (i = 1, fr = 0; fr < want; i++) if ((DIR(i)[0] & 0xf0) == 0xa0) { u8 *d = DIR(i); memset(d, 0, 128); d[0] = fr == 0 ? 0x51 : fr == want - 1 ? 0x53 : 0x52; d[8] = d[9] = 0xff; if (!fr) { int k; first = i; wr32(d + 4, want * 8192); for (k = 0; k < 20 && n[k]; k++) d[10 + k] = n[k]; } else { DIR(prev)[8] = i - 1; DIR(prev)[9] = 0; sum(DIR(prev)); } sum(d); prev = i; fr++; }
		cardSave(0, 2048); b = first; }
	if (!b) return -1; for (i = 0; i < 4; i++) if (!s_fd[i].used) { s_fd[i].used = 1; s_fd[i].blk = b; s_fd[i].pos = 0; s_fd[i].size = RD32(DIR(b) + 4); s_fd[i].nowait = mode & 0x8000; return i; } return -1; }
int hle_close(int f) { if ((u32)f >= 4 || !s_fd[f].used) return -1; s_fd[f].used = 0; return f; }
int hle_lseek(int f, int o, int w) { if ((u32)f >= 4 || !s_fd[f].used) return -1; return s_fd[f].pos = w == 1 ? s_fd[f].pos + o : o; }
static int cardIo(int f, u8 *p, int n, int wr) { int done = 0; if ((u32)f >= 4 || !s_fd[f].used) return -1; if (n > s_fd[f].size - s_fd[f].pos) { SW(EvSpERROR); return -1; }
	while (done < n) { int b = s_fd[f].blk, k = s_fd[f].pos >> 13, o = s_fd[f].pos & 8191, m = 8192 - o; while (k-- > 0) b = DIR(b)[8] + 1; if (b < 1 || b > 15) { SW(EvSpERROR); return -1; } if (m > n - done) m = n - done;
		if (wr) { memcpy(s_card + b * 8192 + o, p, m); cardSave(b * 8192 + o, m); } else memcpy(p, s_card + b * 8192 + o, m); p += m; done += m; s_fd[f].pos += m; }
	SW(EvSpIOE); return s_fd[f].nowait ? 0 : n; }
int hle_read(int f, void *p, int n) { return cardIo(f, p, n, 0); }
int hle_write(int f, void *p, int n) { return cardIo(f, p, n, 1); }
int hle_erase(const char *path) { int b = cardFind(cardName(path)), k; if (!b) { HW(EvSpERROR); return 0; } for (k = 0; k < 15 && b >= 1 && b < 16; k++) { int nx = DIR(b)[9] == 0xff ? 0 : DIR(b)[8] + 1; freeBlock(b); b = nx; } cardSave(0, 2048); HW(EvSpIOE); return 1; }
int hle_rename(const char *a, const char *c) { int b = cardFind(cardName(a)), k; const char *n = cardName(c); if (!b || !n || cardFind(n)) { HW(EvSpERROR); return 0; } memset(DIR(b) + 10, 0, 21); for (k = 0; k < 20 && n[k]; k++) DIR(b)[10 + k] = n[k]; sum(DIR(b)); cardSave(0, 2048); HW(EvSpIOE); return 1; }
int hle_format(const char *path) { if (!cardName(path)) { HW(EvSpTIMOUT); return 0; } cardFormat(); cardSave(0, sizeof s_card); HW(EvSpIOE); return 1; }
/* the console's font has only Japanese characters */
u16 *Krom2RawAdd2(int code) { static u16 blank[16]; return blank; }

/* ---- disc drive ---- */
typedef struct { u8 minute, second, sector, track; } Loc; 
#define BCD(v) ((v) / 10 << 4 | (v) % 10)
#define UNB(v) (((v) >> 4) * 10 + ((v) & 15))
#include "disc.h"
/* Music and films are read 16 sectors at a time, and the next 16 already while the game goes on: waiting for the card takes 5-10 ms, nine times a second. s_ra[0] the ones in use, s_ra[1] the next */
#define RAN 16
static NOSAVE u8 s_raB[2][RAN][2352]; static NOSAVED struct { int at, n; } s_ra = { -1, 0 }; static NOSAVE int s_raCur; static NOSAVED int s_raNext = -1;            /* s_raNext: first sector on its way */
int s_dropped; static void ovl_loaded(int lba, u8 *to);
static struct { int mode, ff, fc, set, lba, reading, video; u64 t0; int n, xa; u32 began; } cd; static NOSAVE u8 s_sec[2352];
int disc_read(int lba, u8 *raw) { if (lba < 0 || lba >= s_discSec) return 0; if (s_isCdz) return d_stream(lba, raw, cd.mode & 8 ? cd.ff : -1, cd.fc);
	if (s_ra.at < 0 || lba < s_ra.at || lba >= s_ra.at + s_ra.n) { int seq = s_ra.at >= 0 && lba == s_ra.at + s_ra.n, n; 
		if (s_raNext >= 0) { n = p_read_wait() / 2352; if (s_raNext == lba && n > 0) { s_raCur ^= 1; s_ra.n = n; } else s_raNext = -1; }
		if (s_raNext < 0) { n = p_read(s_disc, lba * 2352, s_raB[s_raCur], (seq ? RAN : 4) * 2352) / 2352; s_ra.n = n; if (n <= 0) { s_ra.at = -1; return 0; } }
		s_ra.at = lba; s_raNext = -1; if (seq && lba + s_ra.n < s_discSec) { s_raNext = lba + s_ra.n; p_read_start(s_disc, s_raNext * 2352, s_raB[s_raCur ^ 1], RAN * 2352); } }
	memcpy(raw, s_raB[s_raCur][lba - s_ra.at], 2352); return 1; }
/* a file: 16 sectors at a time in the background */
static struct { int lba, left, start; u8 *to, *base; } s_rd; static NOSAVE u8 s_rdB[RAN][2352]; static int s_dead;
static void raStop(void) { if (s_isCdz) dp_end(); if (s_raNext >= 0) { p_read_wait(); s_raNext = -1; } s_ra.at = -1; }
static void rdGo(void) { int n = s_rd.left < RAN ? s_rd.left : RAN; d_start(s_rd.lba, s_rdB, n); }
static void rdStop(void) { if (s_rd.left) { if (s_isCdz) dp_end(); else p_read_wait(); s_rd.left = 0; } }
static int rd_poll(void) { int i, n = s_rd.left < RAN ? s_rd.left : RAN; if (!s_rd.left || !d_ready()) return 0;
	if (d_wait() < n * 2352) { hle_log("disc: read error at %d\n", s_rd.lba); s_rd.left = 0; s_dead = 1; return 1; }
	for (i = 0; i < n; i++) memcpy(s_rd.to + i * 2048, s_rdB[i] + 24, 2048); s_rd.to += n * 2048; s_rd.lba += n; s_rd.left -= n; if (s_rd.left) rdGo(); else ovl_loaded(s_rd.start, s_rd.base); return 1; }
Loc *CdIntToPos(int i, Loc *p) { i += 150; p->sector = BCD(i % 75); i /= 75; p->second = BCD(i % 60); p->minute = BCD(i / 60); return p; }
int CdPosToInt(Loc *p) { return (UNB(p->minute) * 60 + UNB(p->second)) * 75 + UNB(p->sector) - 150; }
static void cd_stopread(void) { cd.reading = 0; if (cd.xa) { cd.xa = 0; xa_stop(); } }
int CdInit(void) { cd_stopread(); rdStop(); return 1; }
int CdReset(int m) { cd_stopread(); rdStop(); return 1; }
int CdMix(u8 *v) { return 1; }
void *CdSearchFile(void *f, char *n) { return 0; }
static int cd_stat(void) { return 2 | (cd.reading ? 0x20 : 0); }
static void cd_go(void) { rdStop(); cd_stopread(); cd.lba = cd.set; cd.reading = 1; cd.t0 = now(); cd.n = 0; cd.began = s_polls; cd.video = 0; }
int CdControl(int com, u8 *p, u8 *res) { com &= 255; if (p && (com == 2 || com == 6 || com == 0x1b || com == 0x15 || com == 0x16)) cd.set = CdPosToInt((Loc *)p);
	switch (com) {
	case 6: case 0x1b: cd_go(); break;
	case 7: case 8: case 9: case 0x15: case 0x16: cd_stopread(); break;
	case 0x0d: cd.ff = p[0]; cd.fc = p[1]; break;
	case 0x0e: cd.mode = p[0]; break;
	case 1: case 2: case 0xb: case 0xc: break;
	default: hle_log("cd: command %x\n", com); }
	if (res) { memset(res, 0, 8); res[0] = cd_stat(); } return 1; }
int CdControlB(int com, u8 *p, u8 *res) { return CdControl(com, p, res); }
int CdSync(int m, u8 *res) { hle_poll(); if (res) res[0] = cd_stat(); return 2; }
int CdRead(int n, u8 *to, int mode) { if (n <= 0) return 0; cd_stopread(); rdStop(); raStop(); s_dead = 0; s_rd.start = s_rd.lba = cd.set; s_rd.left = n; s_rd.to = s_rd.base = to; rdGo(); return 1; }
int CdReadSync(int m, u8 *res) { do hle_poll(); while (m == 0 && s_rd.left && (hle_wait(), 1)); if (res) res[0] = 2; return s_dead ? -1 : s_rd.left; }
int CdRead2(int mode) { cd.mode = mode; cd_go(); return 1; }

/* films: a picture comes in up to ten sectors, 32 bytes of header in each */
#define FRS 4
static RAW struct { u32 head[8]; u32 data[16 * 504]; int state, no; } s_fr[FRS]; static int s_stOn, s_stGot, s_stWant, s_stCur = -1; int StCdIntrFlag;      /* state: 0 free, 1 filling, 2 ready, 3 in use */
void StSetRing(u32 *a, int n) { int i; for (i = 0; i < FRS; i++) s_fr[i].state = 0; s_stCur = -1; s_stOn = 1; } void StUnSetRing(void) { s_stOn = 0; cd_stopread(); }
void StSetStream(int mode, int a, int b, void *f, void *g) {} void StCdInterrupt(void) {}
int StGetBackloc(Loc *l) { CdIntToPos(cd.lba, l); return -1; }
static void st_sector(const u8 *s) { const u16 *h = (const u16 *)s; int k = h[2], n = h[3], no = *(const u32 *)(s + 8), i; if (h[0] != 0x0160 || h[1] != 0x8001 || n > 16 || k >= n) return;
	if (k == 0) { if (s_stCur >= 0) s_fr[s_stCur].state = 0; s_stCur = -1; for (i = 0; i < FRS; i++) if (!s_fr[i].state) { s_stCur = i; break; } if (s_stCur < 0) { s_dropped++; return; } s_fr[i].state = 1; s_fr[i].no = no; s_stWant = 0; memcpy(s_fr[i].head, s, 32); }
	if (s_stCur < 0 || k != s_stWant || s_fr[s_stCur].no != no) return; memcpy(s_fr[s_stCur].data + k * 504, s + 32, 2016); if (++s_stWant == n) { s_fr[s_stCur].state = 2; s_stCur = -1; } }
int StGetNext(u32 **a, u32 **h) { int i, b; for (;;) { b = -1; hle_poll(); for (i = 0; i < FRS; i++) if (s_fr[i].state == 2 && (b < 0 || s_fr[i].no < s_fr[b].no)) b = i; if (b >= 0) break; if (!cd.reading) return 1; hle_wait(); }
	s_fr[b].state = 3; *a = s_fr[b].data; *h = s_fr[b].head; return 0; }
int StFreeRing(u32 *a) { int i; for (i = 0; i < FRS; i++) if (a == s_fr[i].data) s_fr[i].state = 0; return 0; }
/* one sector of a running stream at the drive's speed (music up to half a second early: the sound buffer takes it) */
static u64 cd_due(void) { int per = cd.mode & 0x80 ? 6667 : 13333; u64 t = cd.t0 + (u64)cd.n * per; return cd.video ? t : t > 400000 ? t - 400000 : 0; }
static unsigned cd_wait(u64 n) { u64 d; if (s_rd.left) return d_ready() ? 0 : 1000; if (!cd.reading) return ~0u; d = cd_due(); return d <= n ? 0 : (unsigned)(d - n); }
static int cd_poll(void) { if (rd_poll()) return 1; if (!cd.reading || cd.began == s_polls) return 0; { u64 n = now(), d = cd_due(); if (n < d) return 0; }
	if (!disc_read(cd.lba, s_sec)) { cd_stopread(); hle_log("disc: end of stream at %d\n", cd.lba); return 1; }
	cd.lba++; cd.n++;
	if ((s_sec[18] & 0x44) == 0x44) { if (!(cd.mode & 8) || (s_sec[16] == cd.ff && s_sec[17] == cd.fc)) { if (!cd.xa) { cd.xa = 1; xa_start(cd.video || s_stOn); } xa_sector(s_sec); } return 1; }
	if (s_stOn) { cd.video = 1; st_sector(s_sec + 24); } return 1; }

/* ---- programs from the disc: the screens and the 43 maps. Their code is in here; when the game has read the file, the variables get their first values again ---- */
#include "ovl.h"
extern int game_main(void); void *g_mapHdr; static NOSAVE u32 s_noMap[1024];
static struct { int cur; u8 *copy; } s_slot[2] = { { -1 }, { -1 } }; static NOSAVE u8 s_copies[OVL_MAX0 + OVL_MAX1 + 64] __attribute__((aligned(16)));
const char *hle_program(int k) { return s_slot[k].cur < 0 ? "-" : s_ovl[s_slot[k].cur].name; }
static void activate(int i) { int k = s_ovl[i].slot, o = s_slot[k].cur; s_slot[k].copy = s_copies + (k ? (OVL_MAX0 + 15) & ~15 : 0);
	if (o >= 0) memcpy(s_ovl[o].d0, s_slot[k].copy, s_ovl[o].d1 - s_ovl[o].d0); memcpy(s_slot[k].copy, s_ovl[i].d0, s_ovl[i].d1 - s_ovl[i].d0); memset(s_ovl[i].b0, 0, s_ovl[i].b1 - s_ovl[i].b0); s_slot[k].cur = i;
	if (s_ovl[i].hdr) g_mapHdr = s_ovl[i].hdr; hle_log("program %s\n", s_ovl[i].name); }
static void ovl_loaded(int lba, u8 *to) { int i; for (i = 0; i < OVL_N; i++) if (ovl_sector(s_ovl[i].file) == lba) { activate(i); return; } }
static NOSAVE void *s_jmp[32]; int hle_setjmp(void **); void hle_longjmp(void **, int);
#ifdef __arm__
__asm__(".text\n.arm\n.align 2\n.global hle_setjmp\n.type hle_setjmp,%function\nhle_setjmp:\n stmia r0, {r4-r11, sp, lr}\n mov r0, #0\n bx lr\n"
	".global hle_longjmp\n.type hle_longjmp,%function\nhle_longjmp:\n ldmia r0, {r4-r11, sp, lr}\n mov r0, r1\n bx lr\n");
#endif
void hle_quit(void) { hle_longjmp(s_jmp, 2); }
static int run(const char *disc, const char *carddir) { char *c = s_cardPath;
	int e = d_open(disc); if (e) { hle_log(e == 1 ? "disc image missing: %s\n" : "disc: %s is damaged or not complete\n", disc); return e; } if (s_discSec < 1000) { hle_log("disc image too small\n"); return 2; }
	if (!disc_read(16, s_sec) || memcmp(s_sec + 25, "CD001", 5)) { hle_log("not a disc image with 2352 byte sectors\n"); return 3; }
	if (!disc_read(24, s_sec) || memcmp(s_sec + 24, "PS-X EXE", 8)) { hle_log("not the USA version 1.1 (SLUS-00707)\n"); return 4; }
	{ int i; for (i = 0; i < 255 && carddir[i]; i++) g_dir[i] = carddir[i]; } while (*carddir) *c++ = *carddir++; hle_strcpy(c, "/card1.mcr"); cardLoad(); gte_start(); gpu_init(); spu_init(); g_mapHdr = s_noMap;
	if (hle_setjmp(s_jmp)) { hle_log("end\n"); xa_stop(); rdStop(); raStop(); p_close(s_disc); return 0; }
	game_main(); hle_log("main returned\n"); hle_quit(); return 0; }
/* ---- save states, see state.c ---- */

void hle_idle(void) { while (s_rd.left) if (!rd_poll()) plat_sleep_us(1000); raStop(); pad_forget(); }
int hle_cardBusy(void) { int i; for (i = 0; i < 4; i++) if (s_fd[i].used) return 1; return s_evn != 0; }
void hle_unload(void) { int k; for (k = 0; k < 2; k++) { int o = s_slot[k].cur; if (o >= 0) memcpy(s_ovl[o].d0, s_slot[k].copy, s_ovl[o].d1 - s_ovl[o].d0); s_slot[k].cur = -1; } }
void hle_reload(void) { int k; for (k = 0; k < 2; k++) { int i = s_slot[k].cur; if (i >= 0) memcpy(s_slot[k].copy, s_ovl[i].d0, s_ovl[i].d1 - s_ovl[i].d0); } }
int hle_part(int k, char **a, char **b) { int i = s_slot[k >> 1].cur; if (i < 0) return 0; *a = k & 1 ? s_ovl[i].b0 : s_ovl[i].d0; *b = k & 1 ? s_ovl[i].b1 : s_ovl[i].d1; return 1; }
#ifdef PHONE
extern char st_c0[], st_c1[]; void hle_code(char **a, char **b) { *a = st_c0; *b = st_c1; }
#else
void hle_code(char **a, char **b) { *a = *b = 0; }
#endif
/* display lists may lie on the stack, and their links have only 24 bits: it must lie among our variables */
static NOSAVE u32 s_stack[0x40000 / 4] __attribute__((aligned(16))); static NOSAVE const char *s_a, *s_b; static NOSAVE int s_r;
static __attribute__((used)) void run2(void) { s_r = run(s_a, s_b); }
__attribute__((noinline)) int gt_run(const char *disc, const char *carddir, int z) { u32 *top = s_stack + sizeof s_stack / 4 - 8; s_a = disc; s_b = carddir; s_stack[0] = 0x51ac4;
#if defined(__arm__)
	__asm__ volatile("mov r4, sp\n mov sp, %0\n bl run2\n mov sp, r4" : : "r"(top) : "r0", "r1", "r2", "r3", "r4", "r12", "lr", "cc", "memory");
#else
	__asm__ volatile("mov %%esp, %%ebx\n mov %0, %%esp\n call run2\n mov %%ebx, %%esp" : : "r"(top) : "eax", "ebx", "ecx", "edx", "cc", "memory");
#endif
	if (s_stack[0] != 0x51ac4) hle_log("stack too small\n"); return s_r; }
/* where the stack is and the first and last address of our variables: display list links hold 24 bits, so all must lie in the same 16 MB */
void hle_stack(unsigned *low, unsigned *top, unsigned *first, unsigned *end) { int i; u32 a = (u32)g_ram, e = a + 0x200000; *low = (u32)s_stack; *top = *low + sizeof s_stack; if (*top > e) e = *top; if (*low < a) a = *low;
	for (i = 0; i < OVL_N; i++) { if ((u32)s_ovl[i].b1 > e) e = (u32)s_ovl[i].b1; if ((u32)s_ovl[i].d1 > e) e = (u32)s_ovl[i].d1; if ((u32)s_ovl[i].d0 < a) a = (u32)s_ovl[i].d0; } *first = a; *end = e; }
#ifdef PHONE
int printf(const char *f, ...) { return 0; }                         /* only the console library's own warnings come here */
#endif
