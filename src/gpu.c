// The PS1 graphics chip in software. Whole numbers only. Everything is drawn into VRAM as on the console; the shown part is brought to the phone's size.
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include "plat_api.h"
#include "state.h"
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); void *memmove(void *, const void *, __SIZE_TYPE__);
typedef short s16; typedef long long s64;
#define VW 1024
#define VH 512
#define CIN static inline __attribute__((always_inline))
static RAW u16 s_vram[VW * VH + 2048] __attribute__((aligned(32)));
// The same texels for reading, one block of 128 bytes x 256 lines for every 64 words of VRAM. In VRAM itself the lines of a texture are 2048 bytes
// apart, so that a 16 KB cache with 4 ways holds only 8 of them. Uploads are repeated here at once, drawn parts (s_dirty, one bit a block) when they are used.
static NOSAVE u8 s_tex[36 * 32768] __attribute__((aligned(32)));
static u32 s_dirty; static int s_drawn;
static DISPENV s_disp; static DRAWENV activeDrawEnv; static int s_dispOn; NOSAVE int s_skipDraw, s_noShow;
struct GpuStats { unsigned tris, rects, px, texpx, semipx, gpx, spans, skipped; } g_gs;

// ---- target ------------------------------------------------------------------------------------------------------
static struct { u16 *base; int stride, x0, y0, x1, y1;       // clip, x1/y1 exclusive
	int ofx, ofy, kx, ky; u32 pages; } T;                      // a corner lies at ((x + ofx) * kx >> 8, ...) in 1/16 pixels
// The 3D part of a race can be drawn smaller, g_optW x g_optH: into s_lo, up to the list entry s_lowEnd where the instruments begin. Then it is stretched
// into its place in VRAM (lowEnd) and the instruments are drawn over it in full size. y0, y1: the lines in use (two players have half a picture each)
NOSAVED int g_optW = 320, g_optH = 240; int g_lowWorld, g_lowFlat, g_lowStat[4]; static int s_lowWant; u32 s_lowEnd; static NOSAVE u16 s_lo[320 * 240] __attribute__((aligned(32))); static struct { int on, x, y, y0, y1; } s_low;
static struct { const u8 *tex; const u16 *clut, *cl0; u32 key, mask; int solid, solid0; int mode, uand, uor, vand, vor, win; u32 mset, mchk; int dith; } X;   // mset, mchk: 0x8000 = pixels get the mask bit / pixels that have it stay as they are
// dithering, as the console does it with every lit or shaded polygon: -4..3 of 255 is added before the colour is cut to 5 bits. One word a line, the pixel's own number times 32 in the top byte
#define D4(a, b, c, d) ((u32)((a) * 32 & 255) << 24 | (u32)((b) * 32 & 255) << 16 | (u32)((c) * 32 & 255) << 8 | (u32)((d) * 32 & 255))
static const u32 s_dit[2][4] = { { 0, 0, 0, 0 }, { D4(-4, 0, -3, 1), D4(2, -2, 3, -1), D4(-3, 1, -4, 0), D4(3, -1, 2, -2) } }; static const u32 *s_dw = s_dit[0]; static u16 s_pat[16] __attribute__((aligned(8))); static u32 s_patOr;
#define DITX(d) ((u32)(d) >> 1 & 3)
#define DITW(d) ({ const u16 *d_ = (d); u32 o_ = d_ - T.base, w_ = s_dw[(T.stride == VW ? o_ / VW : o_ / (u32)T.stride) & 3], k_ = DITX(d_) * 8; k_ ? w_ << k_ | w_ >> (32 - k_) : w_; })
#define DNEXT(w) (w = w << 8 | w >> 24)
NOSAVED int s_ditherOn = 1; static int s_dirtyEnv = 1; static u16 s_clutMod[256];
static void setupTarget(void) {
	const RECT *c = &activeDrawEnv.clip; int i; s_dirtyEnv = 0; T.ofx = activeDrawEnv.ofs[0]; T.ofy = activeDrawEnv.ofs[1]; T.base = s_vram; T.stride = VW;
	T.x0 = c->x < 0 ? 0 : c->x; T.y0 = c->y < 0 ? 0 : c->y; T.x1 = c->x + c->w; T.y1 = c->y + c->h; if (T.x1 > VW) T.x1 = VW; if (T.y1 > VH) T.y1 = VH;
	T.pages = 0; for (i = T.x0 >> 6; i * 64 < T.x1; i++) { if (T.y0 < 256) T.pages |= 1u << i; if (T.y1 > 256) T.pages |= 0x10000u << i; }
	T.kx = T.ky = 4096;
	if (s_low.on) { int w = g_optW, h = g_optH, a = T.y0 - s_low.y, b = T.y1 - s_low.y; T.base = s_lo; T.stride = w; T.pages = 0; T.ofx -= s_low.x; T.ofy -= s_low.y; T.kx = w * 4096 / 320; T.ky = h * 4096 / 240;
		T.x0 = (T.x0 - s_low.x) * w; T.x0 = T.x0 < 0 ? 0 : (T.x0 + 319) / 320; T.x1 = ((T.x1 - s_low.x) * w + 319) / 320; if (T.x1 > w) T.x1 = w; if (a < 0) a = 0; if (b > 240) b = 240; if (b < a) b = a;
		T.y0 = (a * h + 239) / 240; T.y1 = (b * h + 239) / 240; if (a < s_low.y0) s_low.y0 = a; if (b > s_low.y1) s_low.y1 = b; }
	X.win = (activeDrawEnv.tw.w | activeDrawEnv.tw.h) != 0;
	X.uand = ~(activeDrawEnv.tw.w * 8) & 255; X.uor = (activeDrawEnv.tw.x & activeDrawEnv.tw.w) * 8;
	X.vand = ~(activeDrawEnv.tw.h * 8) & 255; X.vor = (activeDrawEnv.tw.y & activeDrawEnv.tw.h) * 8;
}
#define tx(x) ((x) * 16)
#define ty(y) ((y) * 16)
static void texSync(int x, int y, int w, int h) {
	int j; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > VW) w = VW - x; if (y + h > VH) h = VH - y;
	while (w > 0) { int k = 64 - (x & 63); if (k > w) k = w;
		for (j = y; j < y + h; j++) memcpy(s_tex + ((j >> 8) * 16 + (x >> 6)) * 32768 + (j & 255) * 128 + (x & 63) * 2, s_vram + j * VW + x, k * 2);
		x += k; w -= k; } }

// ---- colour arithmetic ---------------------------------------------------------------------------------------------
CIN u32 addSat(u32 b, u32 f) {
	u32 t = (b & 0x7c1f) + (f & 0x7c1f), g = (b & 0x3e0) + (f & 0x3e0), m = t & 0x8020; t |= m - (m >> 5); m = g & 0x400; g |= m - (m >> 5);
	return (t & 0x7c1f) | (g & 0x3e0);
}
CIN u32 blend(int k, u32 b, u32 f) {
	if (k == 0) return ((b & 0x7bde) >> 1) + ((f & 0x7bde) >> 1);
	if (k == 1) return addSat(b, f);
	if (k == 3) return addSat(b, (f >> 2) & 0x1ce7);
	{ u32 t = ((b & 0x7c1f) | 0x8020) - (f & 0x7c1f), g = ((b & 0x3e0) | 0x400) - (f & 0x3e0), m = t & 0x8020; t &= m - (m >> 5); m = g & 0x400; g &= m - (m >> 5);
	  return (t & 0x7c1f) | (g & 0x3e0); }
}
CIN u32 sat5(u32 v) { return v > 31 ? 31 : v; }
CIN u32 modc(u32 c, u32 r, u32 g, u32 b) {                            // r,g,b 0..255, 128 = unchanged
	return sat5(((c & 31) * r) >> 7) | sat5((((c >> 5) & 31) * g) >> 7) << 5 | sat5((((c >> 10) & 31) * b) >> 7) << 10 | (c & 0x8000);
}

CIN u32 clamp5(int v) { return v < 0 ? 0 : v > 255 ? 31 : v >> 3; }
CIN u32 modd(u32 c, u32 r, u32 g, u32 b, int d) { return clamp5((int)((c & 31) * r >> 4) + d) | clamp5((int)((c >> 5 & 31) * g >> 4) + d) << 5 | clamp5((int)((c >> 10 & 31) * b >> 4) + d) << 10 | (c & 0x8000); }
CIN u32 shade(int r, int g, int b, int d) { return clamp5((r >> 16) + d) | clamp5((g >> 16) + d) << 5 | clamp5((b >> 16) + d) << 10; }
// ---- spans ---------------------------------------------------------------------------------------------------------
// TM 0 none 1: 4 bit 2: 8 bit 3: 15 bit; GS gouraud; SM -1 opaque else blend mode
typedef struct { int u, v, r, g, b, du, dv, dr, dg, db; } Grad;
typedef void (*SpanFn)(u16 *d, int n, const Grad *g, u32 flat);
CIN u32 texel(int tm, const u8 *t, const u16 *cl, u32 u, u32 v) {     // u,v 16.16
	u32 o = (v >> 9) & (255 << 7);
	if (tm == 1) { u32 b = t[o + ((u >> 17) & 127)]; return cl[(b >> ((u >> 14) & 4)) & 15]; }
	if (tm == 2) return cl[t[o + ((u >> 16) & 127) + ((u >> 8) & 32768)]];
	return *(const u16 *)(t + o + ((u >> 15) & 126) + ((u >> 7) & (3 << 15)));
}
CIN void span(u16 *d, int n, const Grad *G, u32 flat, int tm, int gs, int sm, int win) {
	int u = G->u, v = G->v, du = G->du, dv = G->dv, r = G->r, g = G->g, b = G->b, dr = G->dr, dg = G->dg, db = G->db;
	const u8 *t = X.tex; const u16 *cl = X.clut; u16 *e = d + n; u32 dw = gs ? DITW(d) : 0;
	do {
		u32 c;
		if (tm) {
			u32 uu = u, vv = v;
			if (win) { uu = ((((u >> 16) & X.uand) | X.uor) << 16) | (u & 0xffff); vv = (((v >> 16) & X.vand) | X.vor) << 16; }
			c = texel(tm, t, cl, uu, vv); u += du; v += dv;
			if (c) {
				if (gs) c = modd(c, (u32)r >> 16, (u32)g >> 16, (u32)b >> 16, (int)dw >> 29);
				if (sm >= 0 && (c & 0x8000)) c = blend(sm, *d, c) | 0x8000;
				*d = c;
			}
		} else {
			c = gs ? shade(r, g, b, (int)dw >> 29) : flat;
			if (sm >= 0) c = blend(sm, *d, c);
			*d = c;
		}
		if (gs) { r += dr; g += dg; b += db; DNEXT(dw); }
	} while (++d < e);
}
// one colour: eight words at a time (the phone writes a run of words much faster than single halves)
static void fillRow(u16 *d, int n, u32 c) { c |= c << 16; if ((u32)d & 2) { *d++ = c; if (!--n) return; }
#if defined(__arm__)
	if (n >= 24) { int k = -((u32)d >> 1) & 15; n -= k; for (; k > 0; k -= 2, d += 2) *(u32 *)d = c;
		__asm__ volatile("mov r4, %2\n mov r5, r4\n mov r6, r4\n mov r7, r4\n mov r8, r4\n mov r9, r4\n mov r12, r4\n mov lr, r4\n subs %1, %1, #16\n1: stmiage %0!, {r4-r9, r12, lr}\n subsge %1, %1, #16\n bge 1b\n add %1, %1, #16\n" : "+&r"(d), "+&r"(n) : "r"(c) : "r4", "r5", "r6", "r7", "r8", "r9", "r12", "lr", "cc", "memory"); }
#endif
	for (; n >= 2; n -= 2, d += 2) *(u32 *)d = c; if (n) *d = c; }
// sprites: 4 bit, one texel a pixel, two pixels from every byte
static void sp_spr(u16 *d, int n, const Grad *G, u32 f) { const u8 *t = X.tex + (G->v >> 9 & (255 << 7)); const u16 *cl = X.clut; u32 u = G->u >> 16 & 255, b, c;
	if (u & 1) { c = cl[t[u >> 1] >> 4]; if (c) *d = c; d++; n--; u++; }
	for (u >>= 1; n >= 2; n -= 2, d += 2, u++) { b = t[u & 127]; if (!b && !cl[0]) continue; c = cl[b & 15]; if (c) d[0] = c; c = cl[b >> 4]; if (c) d[1] = c; }
	if (n > 0) { c = cl[t[u & 127] & 15]; if (c) *d = c; } }
static void sp_01x(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, 0, 1, -1, 0); }
// a run of colours without a texture (the sky): one colour for two pixels, at most one step of 32 beside the exact one
static void sp_grad(u16 *d, int n, const Grad *G, u32 f) { if (s_dw != s_dit[0]) { sp_01x(d, n, G, f); return; } u32 r = G->r, g = G->g, b = G->b, dr = G->dr, dg = G->dg, db = G->db, c;
	if ((u32)d & 2) { *d++ = r >> 19 | (g >> 19) << 5 | (b >> 19) << 10; r += dr; g += dg; b += db; n--; } dr *= 2; dg *= 2; db *= 2;
	for (; n >= 2; n -= 2, d += 2, r += dr, g += dg, b += db) { c = r >> 19 | (g >> 19) << 5; c |= (b >> 19) << 10; *(u32 *)d = c | c << 16; } if (n > 0) *d = r >> 19 | (g >> 19) << 5 | (b >> 19) << 10; }
// the same with the mask bit (the fog lies on every pixel once: what it has covered is marked). Any kind of surface, the window included
// light of strength nothing, with the mask: only marks the pixels
static void markRow(u16 *d, int n) { u32 m = 0x80008000u; if ((u32)d & 2) { *d++ |= 0x8000; n--; }
#if defined(__arm__)
	if (n >= 16) __asm__ volatile("sub %1, %1, #16\n1: pld [%0, #64]\n ldmia %0, {r4-r9, r12, lr}\n orr r4, r4, %2\n orr r5, r5, %2\n orr r6, r6, %2\n orr r7, r7, %2\n orr r8, r8, %2\n orr r9, r9, %2\n orr r12, r12, %2\n orr lr, lr, %2\n subs %1, %1, #16\n stmia %0!, {r4-r9, r12, lr}\n bge 1b\n add %1, %1, #16\n" : "+&r"(d), "+&r"(n) : "r"(m) : "r4", "r5", "r6", "r7", "r8", "r9", "r12", "lr", "cc", "memory");
#endif
	for (; n >= 2; n -= 2, d += 2) *(u32 *)d |= m; if (n > 0) *d |= 0x8000; }
CIN void spanm(u16 *d, int n, const Grad *G, u32 flat, int tm, int gs, int sm) { if (!tm && !gs && sm > 0 && !(flat & 0x7fff) && X.mset) { markRow(d, n); return; } if (!tm && !gs && sm < 0 && !X.mchk) { fillRow(d, n, flat | X.mset); return; }
	int u = G->u, v = G->v, r = G->r, g = G->g, b = G->b, win = X.win; const u8 *t = X.tex; const u16 *cl = X.clut; u16 *e = d + n; u32 set = X.mset, chk = X.mchk, dw = gs ? DITW(d) : 0;
	do { u32 c, o = *d;
		if (tm) { u32 uu = u, vv = v; if (win) { uu = ((((u >> 16) & X.uand) | X.uor) << 16) | (u & 0xffff); vv = (((v >> 16) & X.vand) | X.vor) << 16; } c = texel(tm, t, cl, uu, vv); u += G->du; v += G->dv;
			if (c && !(o & chk)) { if (gs) c = modd(c, (u32)r >> 16, (u32)g >> 16, (u32)b >> 16, (int)dw >> 29); if (sm >= 0 && (c & 0x8000)) c = blend(sm, o, c) | 0x8000; *d = c | set; } }
		else if (!(o & chk)) { c = gs ? shade(r, g, b, (int)dw >> 29) : flat; if (sm >= 0) c = blend(sm, o, c); *d = c | set; }
		if (gs) { r += G->dr; g += G->dg; b += G->db; DNEXT(dw); } } while (++d < e); }
// one colour with its dither pattern (the sheets of fog)
CIN void spanp(u16 *d, int n, int sm, int m) { const u16 *q = s_pat + ((d - T.base) / T.stride & 3) * 4; u16 *e = d + n; u32 x = DITX(d), set = X.mset, chk = X.mchk; do { u32 o = *d, c = q[x++ & 3]; if (m && (o & chk)) continue; if (sm >= 0) c = blend(sm, o, c); *d = m ? c | set : c; } while (++d < e); }
// one colour (or its pattern, p0 for the pixels 0 and 1 of four, p1 for 2 and 3) over what is there, two pixels at a time
CIN u32 addSat2(u32 b, u32 f) { u32 t = b ^ f, s = b + f, m = (s ^ t) & 0x84208420u; s -= m; return s | (m - (m >> 5)); }
CIN u32 blend2(int k, u32 b, u32 f) { b &= 0x7fff7fff; if (k == 0) return ((b & 0x7bde7bde) >> 1) + ((f & 0x7bde7bde) >> 1); if (k == 1) return addSat2(b, f); if (k == 3) return addSat2(b, f >> 2 & 0x1ce71ce7); return addSat2(b ^ 0x7fff7fff, f) ^ 0x7fff7fff; }
// a little light added to everything: while no colour of 16 pixels is half bright, nothing can pass white and a plain sum does. Stops at the first 16 where that is not so; returns the pixels done
#if defined(__arm__)
int add16(u32 *d, int n, u32 p0, u32 p1);
__asm__(".text\n.arm\n.align 5\n.global add16\n.type add16,%function\nadd16:\n stmfd sp!, {r1, r4-r11, lr}\n subs r1, r1, #16\n blt 2f\n"
"1: pld [r0, #64]\n ldmia r0, {r4-r11}\n orr r12, r4, r5\n orr lr, r6, r7\n orr r12, r12, r8\n orr lr, lr, r9\n orr r12, r12, r10\n orr lr, lr, r11\n orr r12, r12, lr\n bic r12, r12, #0x80000000\n bic r12, r12, #0x8000\n ldr lr, 3f\n tst r12, lr\n bne 2f\n"
" pld [r0, #96]\n mov lr, #0x80000000\n orr lr, lr, #0x8000\n"
" bic r4, r4, lr\n bic r5, r5, lr\n bic r6, r6, lr\n bic r7, r7, lr\n bic r8, r8, lr\n bic r9, r9, lr\n bic r10, r10, lr\n bic r11, r11, lr\n"
" add r4, r4, r2\n add r5, r5, r3\n add r6, r6, r2\n add r7, r7, r3\n add r8, r8, r2\n add r9, r9, r3\n add r10, r10, r2\n add r11, r11, r3\n stmia r0!, {r4-r11}\n subs r1, r1, #16\n bge 1b\n"
"2: add r1, r1, #16\n ldr r0, [sp], #4\n sub r0, r0, r1\n ldmfd sp!, {r4-r11, pc}\n3: .word 0x42104210\n");
#else
static int add16(u32 *d, int n, u32 p0, u32 p1) { int k = n, i; for (; n >= 16; n -= 16, d += 8) { u32 o = 0; for (i = 0; i < 8; i++) o |= d[i]; if (o & 0x42104210) break; for (i = 0; i < 8; i++) d[i] = (d[i] & 0x7fff7fff) + (i & 1 ? p1 : p0); } return k - n; }
#endif
CIN void flat2(u16 *d, int n, u32 p0, u32 p1, int sm) { u32 *w; int k; p0 &= 0x7fff7fff; p1 &= 0x7fff7fff; if ((u32)d & 2) { *d = blend(sm, *d, ((u32)d & 4 ? p1 : p0) >> 16); d++; n--; } w = (u32 *)d; if ((u32)w & 4) { u32 x = p0; p0 = p1; p1 = x; }
	if (sm == 1 && !((p0 | p1) & 0x42104210)) while (n >= 16) { k = add16(w, n, p0, p1); w += k >> 1; n -= k; if (n < 16) break; for (k = 0; k < 4; k++, w += 2) { w[0] = blend2(1, w[0], p0); w[1] = blend2(1, w[1], p1); } n -= 16; }
	for (k = n >> 2; k > 0; k--, w += 2) { u32 a = w[0], b = w[1]; w[0] = blend2(sm, a, p0); w[1] = blend2(sm, b, p1); } if (n & 2) { *w = blend2(sm, *w, p0); w++; p0 = p1; } if (n > 0 && n & 1) *(u16 *)w = blend(sm, *(u16 *)w, p0 & 0xffff); }
// the sheet of fog behind everything: only where nothing is yet. Mostly there is something, sixteen pixels are looked at together
static void pm_o(u16 *d, int n, const Grad *G, u32 f) { const u16 *q = s_pat + ((d - T.base) / T.stride & 3) * 4; u32 set = X.mset, chk = X.mchk, p0 = q[0] | q[1] << 16 | set | set << 16, p1 = q[2] | q[3] << 16 | set | set << 16, *w; int i;
	if (!chk && p0 == p1 && !((p0 ^ p0 >> 16) & 0xffff)) { fillRow(d, n, p0 & 0xffff); return; }              // black behind everything
	if ((u32)d & 2) { if (!(*d & chk)) *d = ((u32)d & 4 ? p1 : p0) >> 16; d++; n--; } w = (u32 *)d; if ((u32)w & 4) { u32 x = p0; p0 = p1; p1 = x; }
	while (n >= 2) { if (n >= 16 && chk) { u32 a = w[0], b = w[1], c = w[2], e = w[3]; a &= b; c &= e; a &= w[4]; c &= w[5]; a &= w[6]; c &= w[7]; if ((a & c & 0x80008000u) == 0x80008000u) { w += 8; n -= 16; continue; } }
		for (i = 0; i < 8 && n >= 2; i++, w++, n -= 2) { u32 o = *w, p = i & 1 ? p1 : p0; if (chk) { u32 m = o & 0x80008000u; if (m) { if (m == 0x80008000u) continue; m = m >> 15; m *= 0xffff; p = (o & m) | (p & ~m); } } *w = p; } }
	if (n > 0 && !(*(u16 *)w & chk)) *(u16 *)w = p0; }
// one colour over what is not marked yet, two pixels at a time
CIN void maskp(u16 *d, int n, int sm) { const u16 *q = s_pat + ((d - T.base) / T.stride & 3) * 4; u32 set = X.mset, set2 = set | set << 16, p0 = (q[0] | q[1] << 16) & 0x7fff7fff, p1 = (q[2] | q[3] << 16) & 0x7fff7fff, *w; int k;
	if (sm > 0 && !(p0 | p1) && set) { markRow(d, n); return; } if (!X.mchk) { spanp(d, n, sm, 1); return; } if ((u32)d & 2) { if (!(*d & 0x8000)) *d = blend(sm, *d, ((u32)d & 4 ? p1 : p0) >> 16) | set; d++; n--; } w = (u32 *)d; if ((u32)w & 4) { u32 x = p0; p0 = p1; p1 = x; }
	for (k = n >> 1; k > 0; k--, w++) { u32 o = *w, m = o & 0x80008000u, x;
#if defined(__arm__)
		if (!((u32)w & 31)) __asm__("pld [%0, #64]" : : "r"(w));
#endif
		if (m != 0x80008000u) { x = blend2(sm, o, p0) | set2; if (m) { m = (m >> 15) * 0xffff; x = (o & m) | (x & ~m); } *w = x; } x = p0; p0 = p1; p1 = x; }
	if (n & 1 && !(*(u16 *)w & 0x8000)) *(u16 *)w = blend(sm, *(u16 *)w, p0 & 0xffff) | set; }
#define PF(sm, nm) static void pp_##nm(u16 *d, int n, const Grad *G, u32 f) { const u32 *q = (const u32 *)s_pat + ((d - T.base) / T.stride & 3) * 2; flat2(d, n, q[0], q[1], sm); } static void pm_##nm(u16 *d, int n, const Grad *G, u32 f) { maskp(d, n, sm); } \
	static void sf_##nm(u16 *d, int n, const Grad *G, u32 f) { f |= f << 16; flat2(d, n, f, f, sm); }
static void pp_o(u16 *d, int n, const Grad *G, u32 f) { spanp(d, n, -1, 0); }
PF(0, a) PF(1, b) PF(2, c) PF(3, d)
static const SpanFn s_patFn[2][5] = { { pp_o, pp_a, pp_b, pp_c, pp_d }, { pm_o, pm_a, pm_b, pm_c, pm_d } };
static void sp_flat(u16 *d, int n, const Grad *G, u32 c) { fillRow(d, n, c); }
#define F(tm, gs, sm, nm) static void sp_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, tm, gs, sm, 0); } \
	static void sw_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, tm, gs, sm, 1); } \
	static void sm_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { spanm(d, n, G, f, tm, gs, sm); }
#define F5(tm, gs) F(tm, gs, -1, o) F(tm, gs, 0, a) F(tm, gs, 1, b) F(tm, gs, 2, c) F(tm, gs, 3, d)
F5(0,0) F5(0,1) F5(1,0) F5(1,1) F5(2,0) F5(2,1) F5(3,0) F5(3,1)
#define R5(p, tm, gs) { p##_##tm##gs##o, p##_##tm##gs##a, p##_##tm##gs##b, p##_##tm##gs##c, p##_##tm##gs##d }
static const SpanFn s_spans[3][4][2][5] = {
	{ { { sp_flat, sf_a, sf_b, sf_c, sf_d }, { sp_grad, sp_01a, sp_01b, sp_01c, sp_01d } }, { { sp_spr, sp_10a, sp_10b, sp_10c, sp_10d }, R5(sp,1,1) }, { R5(sp,2,0), R5(sp,2,1) }, { R5(sp,3,0), R5(sp,3,1) } },
	{ { { sp_flat, sf_a, sf_b, sf_c, sf_d }, { sp_grad, sp_01a, sp_01b, sp_01c, sp_01d } }, { R5(sw,1,0), R5(sw,1,1) }, { R5(sw,2,0), R5(sw,2,1) }, { R5(sw,3,0), R5(sw,3,1) } },
	{ { R5(sm,0,0), R5(sm,0,1) }, { R5(sm,1,0), R5(sm,1,1) }, { R5(sm,2,0), R5(sm,2,1) }, { R5(sm,3,0), R5(sm,3,1) } } };
#define SPW (X.mset | X.mchk ? 2 : X.win)

// ---- fast rows: 4 bit texture on a picture page, no texture window ---------------------------------------------------
// uv: v 8.8 high, u 8.8 low; rb: b 8.7 high, r 8.7 low; g 8.7. Colour steps never leave 0..255 inside a triangle (+ a margin, see tri).
typedef struct { int xl, xr, dl, dr, n; u16 *row; int u, v, du, dv, uy, vy, r, g, b, dr_, dg_, db_, ry, gy, by; } Rows;
typedef void (*RowFn)(Rows *w);
#if defined(__arm__)
CIN u32 us5(int v) { u32 r; __asm__("usat %0, #5, %1, asr #14" : "=r"(r) : "r"(v)); return r; }
#else
CIN u32 us5(int v) { v >>= 14; return v < 0 ? 0 : v > 31 ? 31 : v; }
#endif
CIN void rows(Rows *w, int gs, int sm) {
	const u8 *tex = X.tex; const u16 *cl = X.clut; int xl = w->xl, xr = w->xr, n = w->n, cx0 = T.x0, cx1 = T.x1; u16 *row = w->row;
	int U = w->u, V = w->v, R = w->r, Gc = w->g, B = w->b; u32 duv = ((u32)(w->dv >> 8) << 16) + (u32)(w->du >> 8), drb = ((u32)(w->db_ >> 9) << 16) + (u32)(w->dr_ >> 9); int dg = w->dg_ >> 9;
	do {
		int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16;
		if (p0 < cx0) p0 = cx0;
		if (p1 > cx1) p1 = cx1;
		while (p0 < p1) {
			u16 *d = row + p0, *e; int k = p1 - p0; u32 uv, rb = 0, dw = gs ? DITW(d) : 0; int g = 0;
			if (k > 64) k = 64;                                // start values are exact again every 64 pixels
			e = d + k; uv = ((u32)((V + p0 * w->dv) >> 8) << 16) + ((u32)((U + p0 * w->du) >> 8) & 0xffff);
			if (gs) { rb = ((u32)((B + p0 * w->db_) >> 9) << 16) + ((u32)((R + p0 * w->dr_) >> 9) & 0xffff); g = (Gc + p0 * w->dg_) >> 9; }
			p0 += k; g_gs.px += k;
			do {
				u32 c = tex[((uv >> 17) & (255 << 7)) + ((uv >> 9) & 127)]; if (uv & 0x100) c >>= 4;
				c = cl[c & 15]; uv += duv;
				if (c) {
					u32 q = c;
					if (gs) { int di = (int)dw >> 18; q = us5((int)(s16)(c & 31) * (s16)rb + di) | us5((int)(s16)((c >> 5) & 31) * (s16)g + di) << 5 | us5((int)(s16)((c >> 10) & 31) * (s16)(rb >> 16) + di) << 10; }
					if (sm >= 0 && (c & 0x8000)) q = blend(sm, *d, q);
					*d = q | (c & 0x8000);
				}
				if (gs) { rb += drb; g += dg; DNEXT(dw); }
			} while (++d < e);
		}
		xl += w->dl; xr += w->dr; row += T.stride; U += w->uy; V += w->vy; if (gs) { R += w->ry; Gc += w->gy; B += w->by; }
	} while (--n);
}
#if defined(__arm__)
void run_0s(u16 *d, int n, u32 uv, u32 duv, const u8 *tex, const u16 *clut); void run_0(u16 *d, int n, u32 uv, u32 duv, const u8 *tex, const u16 *clut); void run_1(u16 *d, u32 uv, const u32 *steps, u32 rb, u32 gg, u32 dw);   // below
static void rowsAsm(Rows *w, int gs) { const u8 *tex = X.tex; const u16 *cl = X.clut; int xl = w->xl, xr = w->xr, n = w->n, cx0 = T.x0, cx1 = T.x1, st = T.stride, sol = X.solid; u16 *row = w->row;
	int U = w->u, V = w->v, R = w->r, Gc = w->g, B = w->b; u32 s[5]; s[0] = ((u32)(w->dv >> 8) << 16) + (u32)(w->du >> 8); s[1] = ((u32)(w->db_ >> 9) << 16) + (u32)(w->dr_ >> 9); s[2] = ((u32)(w->dg_ >> 9) << 16) - 1; s[3] = (u32)tex; s[4] = (u32)cl;
	do { int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16; if (p0 < cx0) p0 = cx0; if (p1 > cx1) p1 = cx1;
		while (p0 < p1) { int k = p1 - p0; u32 uv = ((u32)((V + p0 * w->dv) >> 8) << 16) + ((u32)((U + p0 * w->du) >> 8) & 0xffff); if (k > 64) k = 64;
			if (gs) run_1(row + p0, uv, s, ((u32)((B + p0 * w->db_) >> 9) << 16) + ((u32)((R + p0 * w->dr_) >> 9) & 0xffff), ((u32)((Gc + p0 * w->dg_) >> 9) << 16) | k, DITW(row + p0)); else (sol ? run_0s : run_0)(row + p0, k, uv, s[0], tex, cl);
			p0 += k; }
		xl += w->dl; xr += w->dr; row += st; U += w->uy; V += w->vy; if (gs) { R += w->ry; Gc += w->gy; B += w->by; } } while (--n); }
static void ra_0(Rows *w) { rowsAsm(w, 0); } static void ra_1(Rows *w) { rowsAsm(w, 1); }
#else
#define ra_0 rw_0o
#define ra_1 rw_1o
#endif
// one colour times the texture, added, with dithering (the glow of the lamp: large sheets that change few pixels). The palette is made ready for the 4 x 4 places of the pattern
static u32 s_add[4][4][16] __attribute__((aligned(32)));
static int addTable(u32 col) { u32 any = 0; int i, x, y, r = col & 255, g = col >> 8 & 255, b = col >> 16 & 255; for (i = 0; i < 16; i++) { u32 c = X.clut[i]; int R = (c & 31) * r >> 4, G = (c >> 5 & 31) * g >> 4, B = (c >> 10 & 31) * b >> 4; if (c && !(c & 0x8000)) return -1;
		for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) { int d = (int)(s_dw[y] << x * 8) >> 29; any |= s_add[y][x][i] = clamp5(R + d) | clamp5(G + d) << 5 | clamp5(B + d) << 10; } } return any != 0; }
#if defined(__arm__)
void run_add(u16 *d, int n, u32 uv, u32 duv, const u8 *tex, const u32 *tab);
#else
static void run_add(u16 *d, int n, u32 uv, u32 duv, const u8 *tex, const u32 *tab) { for (; n > 0; n--, d++, uv += duv) { u32 c = tex[(uv >> 24) * 128 + (uv >> 9 & 127)]; c = tab[DITX(d) * 16 + (uv & 0x100 ? c >> 4 : c & 15)]; if (c) *d = addSat2(*d & 0x7fff, c) | 0x8000; } }
#endif
static void rw_add(Rows *w) { int xl = w->xl, xr = w->xr, n = w->n, y = (w->row - T.base) / T.stride, U = w->u, V = w->v; u16 *row = w->row; u32 duv = ((u32)(w->dv >> 8) << 16) + (u32)(w->du >> 8);
	do { int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16; if (p0 < T.x0) p0 = T.x0; if (p1 > T.x1) p1 = T.x1;
		while (p0 < p1) { int k = p1 - p0; if (k > 64) k = 64; run_add(row + p0, k, ((u32)((V + p0 * w->dv) >> 8) << 16) + ((u32)((U + p0 * w->du) >> 8) & 0xffff), duv, X.tex, s_add[y & 3][0]); p0 += k; }
		xl += w->dl; xr += w->dr; row += T.stride; y++; U += w->uy; V += w->vy; } while (--n); }
#define RF(gs, sm, nm) static void rw_##gs##nm(Rows *w) { rows(w, gs, sm); }
RF(0,-1,o) RF(0,0,a) RF(0,1,b) RF(0,2,c) RF(0,3,d) RF(1,-1,o) RF(1,0,a) RF(1,1,b) RF(1,2,c) RF(1,3,d)
static const RowFn s_rows[2][5] = { { ra_0, rw_0a, rw_0b, rw_0c, rw_0d }, { ra_1, rw_1a, rw_1b, rw_1c, rw_1d } };
static RowFn s_rowFn;

// ---- small opaque triangles (most of them): at most 64 x 64 pixels and inside the clip, everything stepped in packed form ------------------------
// uv as in Rows, relative to column 0 of the box; gg: green 8.7 high, pixels left low (its step also counts down). xl, xr: 16.16 + 0xffff from the box' left.
typedef struct { int xl, xr; u32 uv, rb, gg; u16 *row; int dl, dr; u32 uvy, rby, ggy; int stride; u32 duv, drb, dgg; const u8 *tex; const u16 *clut; int n, y; const u32 *dw; } Box;      // y - n: number of the line, for the dithering
void box_0(Box *w); void box_0s(Box *w); void box_1(Box *w);
typedef void (*BoxFn)(Box *w); static BoxFn s_boxFn;
#if defined(__arm__)
#define BOXROW " ldmia r0, {r1-r6}\n add r7, r0, #24\n ldmia r7, {r7-r12}\n"           /* xl xr uv rb gg row + their steps */ \
	" add r7, r1, r7\n add r8, r2, r8\n add r9, r3, r9\n add r10, r4, r10\n add r11, r5, r11\n add r12, r6, r12\n stmia r0, {r7-r12}\n mov r10, r1, asr #16\n mov r11, r2, asr #16\n cmp r10, r11\n bge 8f\n"
#define BOXEND "8: ldr r1, [r0, #68]\n subs r1, r1, #1\n str r1, [r0, #68]\n bne 1b\n ldmfd sp!, {r4-r11, pc}\n"
#define TX(uv, a, b) " uxtb " a ", " uv ", ror #8\n mov " b ", " uv ", lsr #24\n movs " a ", " a ", lsr #1\n add " b ", r8, " b ", lsl #7\n ldrb " b ", [" b ", " a "]\n"
__asm__(".text\n.arm\n.align 5\n.global box_1\n.type box_1,%function\nbox_1:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n add r12, r0, #48\n mov r2, r3\n mov r3, r4\n add r4, r5, r11\n mov lr, r10\n ldmia r12, {r5-r9}\n"            /* r1 dst r2 uv r3 rb r4 gg r5 duv r6 drb r7 dgg r8 texels r9 palette */
" mla r2, lr, r5, r2\n mla r3, lr, r6, r3\n mla r4, lr, r7, r4\n"
" ldr r12, [r0, #68]\n ldr lr, [r0, #72]\n ldr r11, [r0, #76]\n str r0, [sp, #-8]!\n sub r12, lr, r12\n and r12, r12, #3\n ldr r11, [r11, r12, lsl #2]\n and r12, r1, #6\n mov r12, r12, lsl #2\n rsb r12, r12, #32\n mov r0, r11, ror r12\n"        /* r0: dither */
"2:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n add r1, r1, #2\n cmp r11, #0\n beq 3f\n"
" and r10, r11, #0x1f\n and r12, r11, #0x3e0\n smulbb r10, r10, r3\n and lr, r11, #0x7c00\n smulbt r12, r12, r4\n smulbt lr, lr, r3\n add r10, r10, r0, asr #18\n add r12, r12, r0, asr #13\n add lr, lr, r0, asr #8\n usat r10, #5, r10, asr #14\n usat r12, #5, r12, asr #19\n usat lr, #5, lr, asr #24\n orr r10, r10, r12, lsl #5\n and r11, r11, #0x8000\n orr r10, r10, lr, lsl #10\n orr r10, r10, r11\n strh r10, [r1, #-2]\n"
"3: add r4, r4, r7\n add r3, r3, r6\n mov r0, r0, ror #24\n movs r10, r4, lsl #16\n bne 2b\n ldr r0, [sp], #8\n" BOXEND
".align 5\n.global box_0\n.type box_0,%function\nbox_0:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n mov lr, r10\n sub r6, r11, r10\n ldr r5, [r0, #48]\n ldr r8, [r0, #60]\n ldr r9, [r0, #64]\n mla r2, lr, r5, r3\n"           /* r6 pixels left */
" tst r6, #1\n beq 4f\n" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n sub r6, r6, #1\n cmp r11, #0\n strhne r11, [r1]\n add r1, r1, #2\n"
"4: subs r6, r6, #2\n bmi 8f\n"
"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n"
" cmp r11, #0\n strhne r11, [r1]\n cmp r12, #0\n strhne r12, [r1, #2]\n add r1, r1, #4\n subs r6, r6, #2\n bpl 5b\n" BOXEND
/* the same without holes: r1 pixels, r6 count, r2 uv, r5 step, r8 texels, r9 palette */
#define PX1 TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n strh r11, [r1], #2\n"
#define SOLID " tst r1, #2\n beq 4f\n" PX1 " sub r6, r6, #1\n4: subs r6, r6, #2\n bmi 6f\n" \
	"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n" \
	" subs r6, r6, #2\n orr r11, r11, r12, lsl #16\n str r11, [r1], #4\n bpl 5b\n6: tst r6, #1\n beq 8f\n" PX1
".align 5\n.global box_0s\n.type box_0s,%function\nbox_0s:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n mov lr, r10\n sub r6, r11, r10\n ldr r5, [r0, #48]\n ldr r8, [r0, #60]\n ldr r9, [r0, #64]\n mla r2, lr, r5, r3\n" SOLID BOXEND
".align 5\n.global run_0s\n.type run_0s,%function\nrun_0s:\n stmfd sp!, {r4-r11, lr}\n mov r5, r3\n mov r6, r1\n mov r1, r0\n ldr r8, [sp, #36]\n ldr r9, [sp, #40]\n" SOLID "8: ldmfd sp!, {r4-r11, pc}\n"
/* one row: r0 pixels, r1 count, r2 uv, r3 step, [sp] texels, palette */
".align 5\n.global run_0\n.type run_0,%function\nrun_0:\n stmfd sp!, {r4-r11, lr}\n mov r5, r3\n mov r6, r1\n mov r1, r0\n ldr r8, [sp, #36]\n ldr r9, [sp, #40]\n"
" tst r6, #1\n beq 4f\n" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n sub r6, r6, #1\n cmp r11, #0\n strhne r11, [r1]\n add r1, r1, #2\n"
"4: subs r6, r6, #2\n ldmfdmi sp!, {r4-r11, pc}\n"
"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n"
" cmp r11, #0\n strhne r11, [r1]\n cmp r12, #0\n strhne r12, [r1, #2]\n add r1, r1, #4\n subs r6, r6, #2\n bpl 5b\n ldmfd sp!, {r4-r11, pc}\n"
/* one lit row: r0 pixels, r1 uv, r2 steps (uv rb gg texels palette), r3 rb, [sp] gg with the count, dither */
".align 5\n.global run_1\n.type run_1,%function\nrun_1:\n stmfd sp!, {r4-r11, lr}\n ldmia r2, {r5-r9}\n mov r2, r1\n mov r1, r0\n ldr r4, [sp, #36]\n ldr r0, [sp, #40]\n"
"2:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n add r1, r1, #2\n cmp r11, #0\n beq 3f\n"
" and r10, r11, #0x1f\n and r12, r11, #0x3e0\n smulbb r10, r10, r3\n and lr, r11, #0x7c00\n smulbt r12, r12, r4\n smulbt lr, lr, r3\n add r10, r10, r0, asr #18\n add r12, r12, r0, asr #13\n add lr, lr, r0, asr #8\n usat r10, #5, r10, asr #14\n usat r12, #5, r12, asr #19\n usat lr, #5, lr, asr #24\n orr r10, r10, r12, lsl #5\n and r11, r11, #0x8000\n orr r10, r10, lr, lsl #10\n orr r10, r10, r11\n strh r10, [r1, #-2]\n"
"3: add r4, r4, r7\n add r3, r3, r6\n mov r0, r0, ror #24\n movs r10, r4, lsl #16\n bne 2b\n ldmfd sp!, {r4-r11, pc}\n"
/* one colour added: r0 pixels, r1 count, r2 uv, r3 step, [sp] texels, table of the line */
".align 5\n.global run_add\n.type run_add,%function\nrun_add:\n stmfd sp!, {r4-r9, r11, lr}\n mov r5, r3\n mov r6, r1\n mov r1, r0\n ldr r8, [sp, #32]\n ldr r9, [sp, #36]\n mov r7, #0x8400\n orr r7, r7, #0x20\n and r3, r1, #6\n"
"2:" " uxtb r12, r2, ror #8\n mov r11, r2, lsr #24\n movs r12, r12, lsr #1\n add r11, r8, r11, lsl #7\n ldrb r11, [r11, r12]\n" " add r2, r2, r5\n add r0, r9, r3, lsl #5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r3, r3, #2\n ldr r12, [r0, r11, lsl #2]\n and r3, r3, #6\n add r1, r1, #2\n cmp r12, #0\n beq 3f\n"
" ldrh r0, [r1, #-2]\n bic r0, r0, #0x8000\n eor lr, r0, r12\n add r0, r0, r12\n eor lr, lr, r0\n and lr, lr, r7\n sub r0, r0, lr\n sub lr, lr, lr, lsr #5\n orr r0, r0, lr\n orr r0, r0, #0x8000\n strh r0, [r1, #-2]\n"
"3: subs r6, r6, #1\n bne 2b\n ldmfd sp!, {r4-r9, r11, pc}\n");

/* light of one hue on a texture (see litPoly). r0 dither of the line r1 pixels r2 uv r3 s 8.8 high, pixels left low, r5 r6 their steps r7 mask r8 texels r9 palettes. LITS: without holes, two pixels at a time; LITH: with holes */
#define LA " uxtb r10, r2, ror #8\n mov r11, r2, lsr #24\n add r2, r2, r5\n movs r10, r10, lsr #1\n add r11, r8, r11, lsl #7\n ldrb r11, [r11, r10]\n mov r12, r3, lsr #25\n add r3, r3, r6\n add r12, r9, r12, lsl #6\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n ldr r12, [r12, r11, lsl #2]\n"
#define LONE LA " and r10, r1, #6\n ldr lr, [r0, r10, lsl #1]\n add r1, r1, #2\n cmp r12, #0\n add r12, r12, lr\n and lr, r7, r12, lsr #5\n and r12, r12, #0x7c000000\n orr lr, lr, r12, lsr #21\n strhne lr, [r1, #-2]\n"
#define LPAIR(a, b) LA " ldr lr, [r0, #" a "]\n uxtb r10, r2, ror #8\n mov r11, r2, lsr #24\n add r2, r2, r5\n add r12, r12, lr\n and r4, r7, r12, lsr #5\n and r12, r12, #0x7c000000\n movs r10, r10, lsr #1\n add r11, r8, r11, lsl #7\n ldrb r11, [r11, r10]\n orr r4, r4, r12, lsr #21\n mov r12, r3, lsr #25\n add r3, r3, r6\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r12, r9, r12, lsl #6\n ldr r12, [r12, r11, lsl #2]\n ldr lr, [r0, #" b "]\n mov r10, r3, lsl #16\n cmp r10, #0x20000\n add r12, r12, lr\n and lr, r7, r12, lsr #5\n and r12, r12, #0x7c000000\n orr lr, lr, r12, lsr #21\n orr r4, r4, lr, lsl #16\n str r4, [r1], #4\n"
#define LITS " tst r1, #2\n beq 2f\n" LONE "2: mov r10, r3, lsl #16\n cmp r10, #0x20000\n blo 5f\n tst r1, #4\n bne 4f\n3:" LPAIR("0", "4") " blo 5f\n4:" LPAIR("8", "12") " bhs 3b\n5: tst r3, #1\n beq 6f\n" LONE "6:\n"
#define LITH "2:" LONE " movs r10, r3, lsl #16\n bne 2b\n"
#define BOXL(name, body) ".align 5\n.global " name "\n.type " name ",%function\n" name ":\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW \
" add r1, r6, r10, lsl #1\n sub lr, r11, r10\n ldr r5, [r0, #48]\n ldr r6, [r0, #52]\n mla r2, r10, r5, r3\n mla r3, r10, r6, r4\n sub r6, r6, #1\n add r3, r3, lr\n ldr r12, [r0, #68]\n ldr r10, [r0, #72]\n ldr r11, [r0, #76]\n ldr r8, [r0, #60]\n ldr r9, [r0, #64]\n sub r12, r10, r12\n and r12, r12, #3\n str r0, [sp, #-8]!\n add r0, r11, r12, lsl #4\n mov r7, #0xfc00\n orr r7, r7, #0x1f\n" body " ldr r0, [sp], #8\n" BOXEND
#define RUNL(name, body) ".align 5\n.global " name "\n.type " name ",%function\n" name ":\n stmfd sp!, {r4-r11, lr}\n ldr r4, [sp, #36]\n ldmia r3, {r5, r6, r8, r9}\n mov r3, r2\n mov r2, r1\n mov r1, r0\n mov r0, r4\n mov r7, #0xfc00\n orr r7, r7, #0x1f\n" body " ldmfd sp!, {r4-r11, pc}\n"
__asm__(".text\n.arm\n" BOXL("box_l", LITH) BOXL("box_ls", LITS) RUNL("run_l", LITH) RUNL("run_ls", LITS));
#else
CIN void boxc(Box *w, int gs) { int i; u32 m; do { int p0 = w->xl >> 16, p1 = w->xr >> 16; u32 uv = w->uv + p0 * w->duv, rb = w->rb + p0 * w->drb, gg = w->gg + p0 * w->dgg;
		u32 dw = gs ? DITW(w->row + p0) : 0; for (i = p0; i < p1; i++, uv += w->duv, rb += w->drb, gg += w->dgg, DNEXT(dw)) { int di = (int)dw >> 18; u32 c = w->tex[(uv >> 24) * 128 + ((uv >> 9) & 127)]; c = w->clut[uv & 0x100 ? c >> 4 : c & 15]; if (!c) continue; m = c & 0x8000;
			if (gs) c = us5((int)(s16)(c & 31) * (s16)rb + di) | us5((int)(s16)((c >> 5) & 31) * (s16)(gg >> 16) + di) << 5 | us5((int)(s16)((c >> 10) & 31) * (s16)(rb >> 16) + di) << 10; w->row[i] = c | m; }
		w->xl += w->dl; w->xr += w->dr; w->uv += w->uvy; w->rb += w->rby; w->gg += w->ggy; w->row = (u16 *)((char *)w->row + w->stride); } while (--w->n); }
void box_0(Box *w) { boxc(w, 0); } void box_0s(Box *w) { boxc(w, 0); } void box_1(Box *w) { boxc(w, 1); }
#endif

// ---- reciprocals: rcp(n) ~ 2^30 / n for 1 <= n < 2^31, as mantissa and shift ------------------------------------------
static u32 s_rcp[1025];                                             // 2^30/(1024+i) << 0
static u32 s_rcpy[8193];                                            // 2^28 / n (dy in 1/16)
static void initTables(void) { int i; for (i = 0; i <= 1024; i++) s_rcp[i] = (1u << 31) / (1024 + i);
	for (i = 1; i <= 8192; i++) s_rcpy[i] = (1u << 28) / i; }

typedef struct { int x, y, u, v; u32 c; } Vtx;

static u32 flat15(u32 c) { return ((c >> 3) & 31) | ((c >> 11) & 31) << 5 | ((c >> 19) & 31) << 10; }

// a palette without the colour 0 has no holes: its pixels can be written two at a time
CIN int solid(const u16 *c) { const u32 *w = (const u32 *)c; u32 z = 0; int i; for (i = 0; i < 8; i++) z |= (w[i] - 0x10001) & ~w[i]; return !(z & 0x80008000u); }
static void setTexture(int tpage, int clut) {
	u32 key = (u32)tpage << 16 | (clut & 0xffff); if (key == X.key && !(s_dirty & X.mask)) { X.clut = X.cl0; X.solid = X.solid0; return; }
	int py = (tpage >> 4) & 1, px = tpage & 15, i; u32 m; X.mode = (tpage >> 7) & 3; if (X.mode == 3) X.mode = 2;
	m = (X.mode == 0 ? 1u : X.mode == 1 ? 3u : 15u) << px; m = (m & 0xffff) << py * 16; X.mask = m; X.key = key; m &= s_dirty; if (m) { s_dirty &= ~m; for (i = 0; i < 32; i++) if (m >> i & 1) texSync((i & 15) * 64, (i >> 4) * 256, 64, 256); }
	X.mode++; X.tex = s_tex + (py * 16 + px) * 32768; X.clut = X.cl0 = s_vram + ((clut >> 6) & 511) * VW + (clut & 0x3f) * 16; X.solid = X.solid0 = X.mode == 1 && solid(X.cl0);
}
// colour * texture for one colour over the whole surface: change the palette instead of every pixel. Nearly every polygon of the course has a colour of its own,
// but from one picture to the next they are the same ones, so the finished palettes are kept. palGone: this part of VRAM has changed
#define PALS 512
static u16 s_pal[PALS][16] __attribute__((aligned(32))); static struct { u32 clut, col; } s_palKey[PALS]; static u8 s_palSolid[PALS]; static int s_pals;              // clut: place in VRAM + 1
static void fogGone(int x, int y, int w, int h);
static void palGone(int x, int y, int w, int h) { int i; X.key = ~0u; fogGone(x, y, w, h); if (!s_pals) return; for (i = 0; i < PALS; i++) if (s_palKey[i].clut) { u32 k = s_palKey[i].clut - 1; int cx = k & 1023, cy = k >> 10; if (cx < x + w && cx + 16 > x && cy < y + h && cy >= y) s_palKey[i].clut = 0; } }
static void palMake(u16 *o, const u16 *s, int n, u32 col) { u32 r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255; int i; for (i = 0; i < n; i++) { u32 c = s[i]; if (c) { c = modc(c, r, g, b); if (!c) c = 1 << 10; } o[i] = c; } }
CIN void modPalette(u32 col) {
	if (X.mode == 1) { u32 k = X.clut - s_vram + 1, h = (col * 0x9E3779B1u + k * 0x85EBCA6Bu) >> 23; if (s_palKey[h].clut != k || s_palKey[h].col != col) { palMake(s_pal[h], X.clut, 16, col); s_palKey[h].clut = k; s_palKey[h].col = col; s_pals = 1; s_palSolid[h] = solid(s_pal[h]); } X.clut = s_pal[h]; X.solid = s_palSolid[h]; return; }
	palMake(s_clutMod, X.clut, 256, col); X.clut = s_clutMod; X.solid = 0;
}

CIN int gradOf(int num, u32 rc, int z) { s64 p = (s64)num * (int)rc; return (int)((u32)(p >> 32) << z | (u32)p >> (32 - z)); }          // (num * rc) >> (32 - z), z 1..31

static void tri(const Vtx *a, const Vtx *b, const Vtx *c, SpanFn fn, int tex, int gs, u32 flat) {
	const Vtx *t; int area, y, yb, yc, i; int xl, xr, dl, dr, x02, d02, d; u16 *row; Grad G, L; int neg = 0;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	y = (a->y + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0;
	if (yc > T.y1) yc = T.y1;
	if (y >= yc) return;
	{ int mn = a->x < b->x ? a->x : b->x, mx = a->x > b->x ? a->x : b->x; if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	  if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return; }
	area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);      // > 0: b is right of a-c
	if (!area) return;
	g_gs.tris++;
	if (tex || gs) {
		u32 aa = area < 0 ? -area : area; int z = __builtin_clz(aa), sh; u32 rc; int x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y;
		// 1/aa = s_rcp[mant] / 2^(31 + 21 - z) ; mant = top 11 bits
		u32 m = aa << z; rc = s_rcp[(m >> 21) - 1024]; { u32 lo = (m >> 11) & 1023, r2 = s_rcp[(m >> 21) - 1023]; rc -= ((rc - r2) * lo) >> 10; }
		sh = z; (void)neg;                                       // result 16.16 per pixel (num is in 1/16 px)
		if (area < 0) { x1 = -x1; y1 = -y1; x2 = -x2; y2 = -y2; }
#define GR(f, dxn, dyn, v0, v1, v2) { int e1 = (v1) - (v0), e2 = (v2) - (v0); L.dxn = gradOf(e1 * y2 - e2 * y1, rc, sh); L.dyn = gradOf(e2 * x1 - e1 * x2, rc, sh); }
		int gxu = 0, gyu = 0;
		(void)gxu; (void)gyu;
		if (tex) { GR(u, du, u, a->u, b->u, c->u); GR(v, dv, v, a->v, b->v, c->v); }
		if (gs) { GR(r, dr, r, a->c & 255, b->c & 255, c->c & 255); GR(g, dg, g, (a->c >> 8) & 255, (b->c >> 8) & 255, (c->c >> 8) & 255);
			GR(b, db, b, (a->c >> 16) & 255, (b->c >> 16) & 255, (c->c >> 16) & 255); }
	}
	// L.u .. L.b hold d/dy for now; value at pixel (px,py) = v0 + (px*16-ax)*dx/16 + (py*16-ay)*dy/16
#define V0(f, dxn, val) (((val) << 16) + 0x8000 - (int)(((s64)a->x * L.dxn + (s64)a->y * L.f) >> 4))
	{ int bu = tex ? V0(u, du, a->u) : 0, bv = tex ? V0(v, dv, a->v) : 0, br = 0, bg = 0, bb = 0; if (gs) { br = V0(r, dr, a->c & 255); bg = V0(g, dg, (a->c >> 8) & 255); bb = V0(b, db, (a->c >> 16) & 255); }
	int lim = 0xff0000, box = 0, bx = 0; Box k;
	if (!s_rowFn) G = L;
	if (s_boxFn && yc - y <= 64) { int mn = a->x < b->x ? a->x : b->x, mx = a->x > b->x ? a->x : b->x; if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x; bx = mn >> 4; box = mx - mn <= 63 * 16 && mn >= T.x0 * 16 + 16 && mx <= T.x1 * 16; }
	if (box) {
#define PK(hi, lo, s) (((u32)(((hi) + (1 << (s - 1))) >> s) << 16) + (u32)(((lo) + (1 << (s - 1))) >> s))
		k.duv = PK(L.dv, L.du, 8); k.uvy = PK(L.v, L.u, 8); k.stride = T.stride * 2; k.tex = X.tex; k.clut = X.clut; k.rb = k.gg = k.drb = k.dgg = k.rby = k.ggy = 0;
		if (gs) { k.drb = PK(L.db, L.dr, 9); k.rby = PK(L.b, L.r, 9); k.dgg = ((u32)((L.dg + 256) >> 9) << 16) - 1; k.ggy = (u32)((L.g + 256) >> 9) << 16; } }
	d = c->y - a->y; d02 = d > 0 && d <= 8192 ? (int)(((s64)(c->x - a->x) * s_rcpy[d]) >> 12) : 0;          // 16.16 per 1/1 line, x in 1/16 -> 16.16
	x02 = (a->x << 12) + (int)(((s64)d02 * (y * 16 - a->y)) >> 4);
	yb = (b->y + 15) >> 4; if (yb > yc) yb = yc;
	row = T.base + y * T.stride;
	for (i = 0; i < 2; i++) {
		int ye = i ? yc : yb; const Vtx *p = i ? b : a, *q = i ? c : b; int e, de;
		if (y >= ye) continue;
		d = q->y - p->y; de = d > 0 && d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0;
		e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4);
		if (area > 0) { xl = x02; dl = d02; xr = e; dr = de; } else { xl = e; dl = de; xr = x02; dr = d02; }
		if (box) { int n = ye - y; k.n = n; k.y = y + n; k.dw = s_dw; k.xl = xl + 0xffff - (bx << 16); k.xr = xr + 0xffff - (bx << 16); k.dl = dl; k.dr = dr; k.row = row + bx;
			{ int u = bu + bx * L.du + y * L.u, v = bv + bx * L.dv + y * L.v; k.uv = ((u32)(v >> 8) << 16) + ((u32)(u >> 8) & 0xffff); }
			if (gs) { int r = br + bx * L.dr + y * L.r, g = bg + bx * L.dg + y * L.g, b_ = bb + bx * L.db + y * L.b; k.rb = ((u32)(b_ >> 9) << 16) + ((u32)(r >> 9) & 0xffff); k.gg = (u32)(g >> 9) << 16; }
			s_boxFn(&k); x02 += d02 * n; row += n * T.stride; y = ye; continue; }
		if (s_rowFn) { Rows w; w.xl = xl; w.xr = xr; w.dl = dl; w.dr = dr; w.n = ye - y; w.row = row; w.du = L.du; w.dv = L.dv; w.uy = L.u; w.vy = L.v; w.u = bu + y * L.u; w.v = bv + y * L.v;
			if (gs) { w.r = br + y * L.r; w.g = bg + y * L.g; w.b = bb + y * L.b; w.dr_ = L.dr; w.dg_ = L.dg; w.db_ = L.db; w.ry = L.r; w.gy = L.g; w.by = L.b; }
			s_rowFn(&w); x02 += d02 * w.n; row += w.n * T.stride; y = ye; continue; }
		for (; y < ye; y++, row += T.stride, xl += dl, xr += dr) {
			int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16;
			if (p0 < T.x0) p0 = T.x0;
			if (p1 > T.x1) p1 = T.x1;
			if (p0 >= p1) continue;
			if (tex) { G.u = bu + p0 * L.du + y * L.u; G.v = bv + p0 * L.dv + y * L.v; }
			if (gs) {
				int w = p1 - p0 - 1, k;
				G.r = br + p0 * L.dr + y * L.r; G.g = bg + p0 * L.dg + y * L.g; G.b = bb + p0 * L.db + y * L.b;
#define CL(f, df) k = G.f + w * G.df; if (G.f < 0) G.f = 0; else if (G.f > lim) G.f = lim; if (k < 0 || k > 0xffffff) { if (k < 0) k = 0; else k = lim; G.df = w ? (k - G.f) / w : 0; }
				CL(r, dr) CL(g, dg) CL(b, db)
			}
			g_gs.spans++; g_gs.px += p1 - p0; if (tex) g_gs.texpx += p1 - p0; if (gs) g_gs.gpx += p1 - p0;
			fn(row + p0, p1 - p0, &G, flat);
			if (gs) { G.dr = L.dr; G.dg = L.dg; G.db = L.db; }
		}
		if (area > 0) x02 = xl; else x02 = xr;
	} }
}

// The way of nearly all triangles: 4 bit texture, opaque, at most 64 x 64 pixels, not cut at the sides. Same numbers as in tri(), without its detours. 0: not one of these
CIN int triFast(const Vtx *a, const Vtx *b, const Vtx *c, int gs) {
	const Vtx *t; int ax, ay, x1, y1, x2, y2, y, yb, yc, mn, mx, area, sh, i, bx; u32 rc, m, aa; Box k; int dl, dr, xl, xr, d02, d, e;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	ax = a->x; ay = a->y; y = (ay + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0; if (yc > T.y1) yc = T.y1; if (y >= yc) return 1;
	mn = ax; mx = b->x; if (mx < mn) { mn = mx; mx = ax; } if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return 1;
	if (yc - y > 64 || mx - mn > 63 * 16 || mn < T.x0 * 16 + 16 || mx > T.x1 * 16) return 0;
	x1 = b->x - ax; y1 = b->y - ay; x2 = c->x - ax; y2 = c->y - ay; area = x1 * y2 - x2 * y1; if (!area) return 1; g_gs.tris++;
	aa = area; if (area < 0) { aa = -area; x1 = -x1; x2 = -x2; y1 = -y1; } else y2 = -y2;                         // y2 has the other sign from here on: e1 * y2 - e2 * y1 = -(e1 * y2' + e2 * y1)
	sh = __builtin_clz(aa); m = aa << sh; { const u32 *q = s_rcp + (m >> 21) - 1024; u32 r = q[0]; rc = r - (((r - q[1]) * ((m >> 11) & 1023)) >> 10); }
	bx = mn >> 4;
	{ int gx, gy, v0, X0 = ax, u0 = a->u, w0 = a->v, e1 = b->u - u0, e2 = c->u - u0, f1 = b->v - w0, f2 = c->v - w0, dx, dy;
#define GF(val, e1, e2) { dx = gradOf(-(e1 * y2 + e2 * y1), rc, sh); dy = gradOf(e2 * x1 - e1 * x2, rc, sh); v0 = ((val) << 16) + 0x8000 - (int)(((s64)X0 * dx + (s64)ay * dy) >> 4) + bx * dx + y * dy; }
	int du, uy, u_, dv, vy, v_;
	GF(u0, e1, e2) du = dx; uy = dy; u_ = v0; GF(w0, f1, f2) dv = dx; vy = dy; v_ = v0;
	k.duv = PK(dv, du, 8); k.uvy = PK(vy, uy, 8); k.uv = ((u32)(v_ >> 8) << 16) + ((u32)(u_ >> 8) & 0xffff);
	// after the first part the values start anew from the exact ones
	e = b->y; yb = (e + 15) >> 4; if (yb > yc) yb = yc;
	d = c->y - ay; d02 = d <= 8192 ? (int)(((s64)(c->x - ax) * s_rcpy[d]) >> 12) : 0;
	{ int x02 = (ax << 12) + (int)(((s64)d02 * (y * 16 - ay)) >> 4) + 0xffff - (bx << 16); int r_ = 0, g_ = 0, b_ = 0, ry = 0, gy_ = 0, by = 0;
	k.stride = T.stride * 2; k.tex = X.tex; k.clut = X.clut; k.row = T.base + y * T.stride + bx; (void)gx; (void)gy;
	if (gs) { u32 ca = a->c, cb = b->c, cc = c->c; int c0, dr1, dr2, drx, dgx, dbx;
#define GC(s) c0 = ca >> s & 255; dr1 = (int)(cb >> s & 255) - c0; dr2 = (int)(cc >> s & 255) - c0; GF(c0, dr1, dr2)
		GC(0) drx = dx; ry = dy; r_ = v0; GC(8) dgx = dx; gy_ = dy; g_ = v0; GC(16) dbx = dx; by = dy; b_ = v0;
		k.drb = PK(dbx, drx, 9); k.rby = PK(by, ry, 9); k.dgg = ((u32)((dgx + 256) >> 9) << 16) - 1; k.ggy = (u32)((gy_ + 256) >> 9) << 16; }
	else k.rb = k.gg = k.rby = k.ggy = 0;
	for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, n = ye - y, de; if (n <= 0) continue;
		d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4) + 0xffff - (bx << 16);
		if (area > 0) { xl = x02; dl = d02; xr = e; dr = de; } else { xl = e; dl = de; xr = x02; dr = d02; }
		k.xl = xl; k.xr = xr; k.dl = dl; k.dr = dr; k.n = n; k.y = y + n; k.dw = s_dw; if (gs) { k.rb = ((u32)(b_ >> 9) << 16) + ((u32)(r_ >> 9) & 0xffff); k.gg = (u32)(g_ >> 9) << 16; }
		if (gs) box_1(&k); else if (X.solid) box_0s(&k); else box_0(&k);
		if (ye >= yc) break; { x02 += d02 * n; u_ += uy * n; v_ += vy * n; k.uv = ((u32)(v_ >> 8) << 16) + ((u32)(u_ >> 8) & 0xffff); k.row = T.base + ye * T.stride + bx; if (gs) { r_ += ry * n; g_ += gy_ * n; b_ += by * n; } y = ye; } } } }
	return 1;
}
static __attribute__((noinline)) int tri0(const Vtx *a, const Vtx *b, const Vtx *c) { return triFast(a, b, c, 0); }
static __attribute__((noinline)) int tri1(const Vtx *a, const Vtx *b, const Vtx *c) { return triFast(a, b, c, 1); }

// one colour, no texture: only the edges
static __attribute__((noinline)) void triFlat(const Vtx *a, const Vtx *b, const Vtx *c, SpanFn fn, u32 flat) {
	const Vtx *t; int y, yb, yc, i, area, d, d02, x02, st = T.stride; u16 *row; Grad G;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	y = (a->y + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0; if (yc > T.y1) yc = T.y1; if (y >= yc) return;
	area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y); if (!area) return; g_gs.tris++;
	d = c->y - a->y; d02 = d <= 8192 ? (int)(((s64)(c->x - a->x) * s_rcpy[d]) >> 12) : 0; x02 = (a->x << 12) + (int)(((s64)d02 * (y * 16 - a->y)) >> 4); yb = (b->y + 15) >> 4; if (yb > yc) yb = yc; row = T.base + y * st;
	for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, e, de; if (y >= ye) continue; d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4);
		for (; y < ye; y++, row += st, x02 += d02, e += de) { int p0 = ((area > 0 ? x02 : e) + 0xffff) >> 16, p1 = ((area > 0 ? e : x02) + 0xffff) >> 16; if (p0 < T.x0) p0 = T.x0; if (p1 > T.x1) p1 = T.x1; if (p0 < p1) fn(row + p0, p1 - p0, &G, flat); } } }

extern int s_litFast; static int litPoly(Vtx *v, int n);
static void poly(Vtx *v, int n, u32 code, int tpage, int clut) {
	s_dw = s_dit[X.dith];
	int one = 0, tex = (code & 4) != 0, gs = (code & 0x10) != 0, sm = (code & 2) ? (tpage >> 5) & 3 : -1, i, tm = 0; u32 flat = 0; SpanFn fn;
	for (i = 0; i < n; i++) { v[i].x = (v[i].x + T.ofx) * T.kx >> 8; v[i].y = (v[i].y + T.ofy) * T.ky >> 8; }
	if (tex) {
		setTexture(tpage, clut); tm = X.mode;
		if (code & 1) gs = 0;
		else if (!(code & 0x10) && tm == 1 && (X.dith || (sm == 1 && !SPW)) && (v[0].c & 0xf8f8f8) != 0x808080) { gs = X.dith; one = 1; for (i = 1; i < n; i++) v[i].c = v[0].c; }
		else {
			if (gs && ((v[0].c ^ v[1].c) & 0xf8f8f8) == 0 && ((v[0].c ^ v[2].c) & 0xf8f8f8) == 0 && (n == 3 || ((v[0].c ^ v[3].c) & 0xf8f8f8) == 0)) gs = 0;
			if (!gs) { if ((v[0].c & 0xf8f8f8) != 0x808080) { if (tm == 1 && !X.dith) modPalette(v[0].c); else gs = 1; } }
			if (!(code & 0x10)) for (i = 1; i < n; i++) v[i].c = v[0].c;
		}
	} else { if (gs && !((v[0].c ^ v[1].c) & 0xf8f8f8) && !((v[0].c ^ v[2].c) & 0xf8f8f8) && (n == 3 || !((v[0].c ^ v[3].c) & 0xf8f8f8))) gs = 0;
		if (!gs) flat = flat15(v[0].c); }
	fn = s_spans[SPW][tm][gs][sm + 1]; s_rowFn = tm == 1 && !SPW ? s_rows[gs][sm + 1] : 0; s_boxFn = s_rowFn && sm < 0 ? gs ? box_1 : box_0 : 0;
	if (s_rowFn && sm == 1 && one) { int x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0, k; if (!v[0].c) return;                       // adds nothing
		for (i = 1; i < n; i++) { if (v[i].x < x0) x0 = v[i].x; if (v[i].x > x1) x1 = v[i].x; if (v[i].y < y0) y0 = v[i].y; if (v[i].y > y1) y1 = v[i].y; }
		if (x1 - x0 > 24 * 16 && y1 - y0 > 24 * 16) { k = addTable(v[0].c); if (!k) return; if (k > 0) { s_rowFn = rw_add; gs = one = 0; } }
		if (one && !gs) modPalette(v[0].c); }
	if (s_rowFn && gs) for (i = 0; i < n; i++) { u32 c = v[i].c, k = c & 0xfcfcfc; if ((c & 0xff) > 252) c = (c & ~0xffu) | 252; if ((c & 0xff00) > 0xfc00) c = (c & ~0xff00u) | 0xfc00; if ((c & 0xff0000) > 0xfc0000) c = (c & ~0xff0000u) | 0xfc0000; v[i].c = c; (void)k; }
	if (gs && s_boxFn && s_litFast && litPoly(v, n)) { s_dirty |= T.pages; s_drawn = 1; return; }
	if (!tex && !gs && X.dith && (code & 0x10)) { u32 c = v[0].c; for (i = 0; i < 16; i++) s_pat[i] = shade((c & 255) << 16, (c >> 8 & 255) << 16, (c >> 16 & 255) << 16, (int)(s_dw[i >> 2] << (i & 3) * 8) >> 29) | s_patOr; fn = s_patFn[SPW == 2][sm + 1]; }
	if (!tex && !gs) { triFlat(&v[0], &v[1], &v[2], fn, flat); if (n == 4) triFlat(&v[1], &v[3], &v[2], fn, flat); s_dirty |= T.pages; s_drawn = 1; return; }
	for (i = 0; i < n - 2; i++) { const Vtx *a = &v[i], *b = &v[i ? 3 : 1]; if (!s_boxFn || !(gs ? tri1(a, b, &v[2]) : tri0(a, b, &v[2]))) tri(a, b, &v[2], fn, tex, gs, flat); }
	s_dirty |= T.pages; s_drawn = 1;
}
static __attribute__((noinline)) void triBig(const Vtx *a, const Vtx *b, const Vtx *c) { s_rowFn = s_rows[0][0]; s_boxFn = 0; tri(a, b, c, 0, 1, 0, 0); }
static void rectp(int x, int y, int w, int h, u32 col, u32 code, int u, int v, int clut) {
	s_dw = s_dit[0];
	if (s_low.on && !(code & 4) && w <= 4 && h <= 4) { int fx = x + T.ofx, fy = y + T.ofy, a = (fx * T.kx + 4095) >> 12, b = ((fx + w) * T.kx + 4095) >> 12, c = (fy * T.ky + 4095) >> 12, d = ((fy + h) * T.ky + 4095) >> 12, k = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1; Grad G; SpanFn fn = s_spans[SPW][0][0][k + 1];      // a point stays a point
		if (a >= b) { a = fx * T.kx >> 12; b = a + 1; } if (c >= d) { c = fy * T.ky >> 12; d = c + 1; } if (a < T.x0) a = T.x0; if (b > T.x1) b = T.x1; if (c < T.y0) c = T.y0; if (d > T.y1) d = T.y1; memset(&G, 0, sizeof G); g_gs.rects++; if (a < b) for (; c < d; c++) fn(T.base + c * T.stride + a, b - a, &G, flat15(col)); return; }
	if (s_low.on) { Vtx q[4]; int i; for (i = 0; i < 4; i++) { q[i].x = i & 1 ? x + w : x; q[i].y = i & 2 ? y + h : y; q[i].u = i & 1 ? u + w : u; q[i].v = i & 2 ? v + h : v; q[i].c = col; } poly(q, 4, code & 7, activeDrawEnv.tpage, clut); return; }
	int x0, x1, y0, y1, tex = (code & 4) != 0, sm = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1, tm = 0, gs = 0; Grad G; SpanFn fn; u16 *row; u32 flat = 0;
	x += T.ofx; y += T.ofy; x0 = (tx(x) + 15) >> 4; x1 = (tx(x + w) + 15) >> 4; y0 = (ty(y) + 15) >> 4; y1 = (ty(y + h) + 15) >> 4;
	memset(&G, 0, sizeof(G)); g_gs.rects++;
	if (tex) {
		Vtx q[2]; setTexture(activeDrawEnv.tpage, clut); tm = X.mode; q[0].u = u; q[0].v = v; q[1].u = (u + w - 1) & 255; q[1].v = (v + h - 1) & 255;
		if (q[1].u < u) { q[0].u = 0; q[1].u = 255; } if (q[1].v < v) { q[0].v = 0; q[1].v = 255; }
		if (!(code & 1) && (col & 0xf8f8f8) != 0x808080) { if (tm == 1) modPalette(col); else { gs = 1; G.r = (col & 255) << 16; G.g = ((col >> 8) & 255) << 16; G.b = ((col >> 16) & 255) << 16; } }
	} else flat = flat15(col);
	if (x1 > T.x1) x1 = T.x1;
	if (y1 > T.y1) y1 = T.y1;
	{ int cx = x0 < T.x0 ? T.x0 : x0, cy = y0 < T.y0 ? T.y0 : y0, du = 65536, dv = 65536;
	int un = (u << 16) + (cx - x0) * du + (du >> 2), vn = (v << 16) + (cy - y0) * dv + (dv >> 2);
	if (cx >= x1 || cy >= y1) return;
	fn = s_spans[SPW][tm][gs][sm + 1]; row = T.base + cy * T.stride; G.du = du;
	for (; cy < y1; cy++, row += T.stride, vn += dv) { G.u = un; G.v = vn; g_gs.px += x1 - cx; fn(row + cx, x1 - cx, &G, flat); } }
	s_dirty |= T.pages; s_drawn = 1;
}
static void line(int x0, int y0, u32 c0, int x1, int y1, u32 c1, u32 code) {
	s_dw = s_dit[X.dith];
	int dx, dy, n, i, sm = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1, X0, Y0; Grad G; SpanFn fn = s_spans[X.mset | X.mchk ? 2 : 0][0][1][sm + 1];
	x0 = (x0 + T.ofx) * T.kx >> 8 << 12; y0 = (y0 + T.ofy) * T.ky >> 8 << 12; x1 = (x1 + T.ofx) * T.kx >> 8 << 12; y1 = (y1 + T.ofy) * T.ky >> 8 << 12;
	dx = (x1 - x0) >> 16; dy = (y1 - y0) >> 16; if (dx < 0) dx = -dx; if (dy < 0) dy = -dy; n = dx > dy ? dx : dy;
	if (n > 2048) return;
	memset(&G, 0, sizeof(G)); { int k = n ? n : 1; dx = (x1 - x0) / k; dy = (y1 - y0) / k;
	int r = (c0 & 255) << 16, g = ((c0 >> 8) & 255) << 16, b = ((c0 >> 16) & 255) << 16, dr = ((int)(c1 & 255) - (int)(c0 & 255)) * 65536 / k,
	    dg = ((int)((c1 >> 8) & 255) - (int)((c0 >> 8) & 255)) * 65536 / k, db = ((int)((c1 >> 16) & 255) - (int)((c0 >> 16) & 255)) * 65536 / k;
	for (i = 0; i <= n; i++, x0 += dx, y0 += dy, r += dr, g += dg, b += db) { X0 = (x0 + 0x8000) >> 16; Y0 = (y0 + 0x8000) >> 16;
		if (X0 < T.x0 || X0 >= T.x1 || Y0 < T.y0 || Y0 >= T.y1) continue;
		G.r = r; G.g = g; G.b = b; fn(T.base + Y0 * T.stride + X0, 1, &G, 0); } }
	g_gs.px += n; s_dirty |= T.pages; s_drawn = 1;
}

// ---- packets -------------------------------------------------------------------------------------------------------
CIN void xy(Vtx *v, u32 w) { v->x = (int)(w << 21) >> 21; v->y = (int)(w << 5) >> 21; }
static int sext11(u32 v) { v &= 0x7ff; return (int)(v ^ 0x400) - 0x400; }
static void lowEnd(void);
static void fill(int x, int y, int w, int h, u32 c) { int i, j; if (s_low.on) { if (x <= s_low.x && x + w >= s_low.x + 320 && y <= s_low.y && y + h >= s_low.y + activeDrawEnv.clip.h) { fillRow(s_lo, g_optW * g_optH, c); return; } lowEnd(); }
	 if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > VW) w = VW - x; if (y + h > VH) h = VH - y; if (w <= 0 || h <= 0) return;
	for (j = 0; j < h; j++) fillRow(s_vram + (y + j) * VW + x, w, c); palGone(x, y, w, h);
	for (i = x >> 6; i * 64 < x + w; i++) { if (y < 256) s_dirty |= 1u << i; if (y + h > 256) s_dirty |= 0x10000u << i; } s_drawn = 1; }
// a texture that lies in the picture being drawn: it has to be there in full size
static void lowTex(int tp) { int px = (tp & 15) * 64, py = (tp >> 4 & 1) * 256; if (px < s_low.x + 320 && px + (64 << (tp >> 7 & 3)) > s_low.x && py < s_low.y + s_low.y1 && py + 256 > s_low.y + s_low.y0 && s_low.y1 - s_low.y0 > 0) { g_lowStat[1]++; lowEnd(); } }
static u32 col15(u32 w) { return (w >> 3 & 31) | (w >> 11 & 31) << 5 | (w >> 19 & 31) << 10; }
static int toobig(const Vtx *a, const Vtx *b) { int dx = a->x - b->x, dy = a->y - b->y; return dx > 1023 || dx < -1023 || dy > 511 || dy < -511; }
// ---- the world in fog -----------------------------------------------------------------------------------------------
// The game draws each polygon of the fogged world twice: the fog's colour, then the texture added to it. Here both in one go (command 0xC0, made in Gfx_MeshDraw, see tools/patches.py):
// pixel = texel * tint * s + fog * f; s (0..2) and f (0..1) run over the polygon. Two tables: the palette at 128 strengths of s, and the fog's colour at 128 strengths of f with the dithering in it.
// The console cuts each of the two to 5 bits, half a step lost on average each time: so half a step less in both tables.
// Their words: red 5.5 bits at 0, blue 5.4 at 11, the mask bit at 20, green 5.5 at 21, so that the sum only needs two masks to be a pixel.
int s_fogFast = 1; int g_fogStat[6];
#define FOGS 128
typedef struct { u32 clut, tint, have[4]; int used, bad; u16 ct[16][3], mx[3], fl; u32 t[128][16]; } FogPal; static NOSAVE FogPal s_fogPal[FOGS] __attribute__((aligned(32))); static int s_fogUse; static u32 s_fogT[4][128][4] __attribute__((aligned(32))), s_fogKey = ~0u; static NOSAVE int s_fogs;
static void fogGone(int x, int y, int w, int h) { int i; if (s_fogs) for (i = 0; i < FOGS; i++) if (s_fogPal[i].clut) { u32 k = s_fogPal[i].clut - 1; int cx = k & 1023, cy = k >> 10; if (cx < x + w && cx + 16 > x && cy < y + h && cy >= y) s_fogPal[i].clut = 0; } }
static void fogTable(u32 col) { int i, k, j, y; if (s_fogKey == (col | (u32)X.dith << 24)) return; s_fogKey = col | (u32)X.dith << 24;
	for (y = 0; y < 4; y++) for (j = 0; j < 4; j++) { int d = X.dith ? (((int)(s_dit[1][y] << j * 8) >> 29) + 4) * 4 : 16; for (i = 0; i < 128; i++) { u32 c[3]; for (k = 0; k < 3; k++) { int v = (int)((col >> k * 8 & 255) * (2 * i + 1) >> 6) + d - 16; c[k] = v < 0 ? 0 : v; } s_fogT[y][i][j] = c[0] | (c[2] >> 1) << 11 | c[1] << 21; } } }
// four places for each palette; the one not used for the longest time makes room. 1: it is there
CIN int fogFind(u32 k, u32 tint, FogPal **o) { FogPal *f = &s_fogPal[(tint * 0x9E3779B1u + k * 0x85EBCA6Bu) >> 27 << 2], *b = f; int i; s_fogUse++; for (i = 0; i < 4; i++) if (f[i].clut == k && f[i].tint == tint) { f[i].used = s_fogUse; *o = &f[i]; return 1; }
	for (i = 1; i < 4; i++) if (!f[i].clut ? b->clut != 0 : b->clut && f[i].used - b->used < 0) b = &f[i]; b->used = s_fogUse; *o = b; return 0; }
static FogPal *fogPal(u32 tint) { u32 k = X.clut - s_vram + 1; FogPal *f; int i, j; if (fogFind(k, tint, &f)) return f;
	g_fogStat[0]++; s_fogs = 1; f->clut = k; f->tint = tint; f->have[0] = f->have[1] = f->have[2] = f->have[3] = 0; f->bad = f->fl = 0; f->mx[0] = f->mx[1] = f->mx[2] = 0;
	for (i = 0; i < 16; i++) { u32 c = X.clut[i]; if (c && !(c & 0x8000)) f->bad = 1; if (c) f->fl |= 1 << i; for (j = 0; j < 3; j++) { f->ct[i][j] = (c >> j * 5 & 31) * (tint >> j * 8 & 255); if (f->ct[i][j] > f->mx[j]) f->mx[j] = f->ct[i][j]; } }
	return f; }
static void fogLevel(FogPal *f, int k) { u32 *o = f->t[k]; int i, m = 2 * k + 1; f->have[k >> 5] |= 1u << (k & 31); g_fogStat[1]++;
	for (i = 0; i < 16; i++) { int r = (f->ct[i][0] * m >> 9) - 16, g = (f->ct[i][1] * m >> 9) - 16, b = (f->ct[i][2] * m >> 9) - 16; if (r > 992) r = 992; if (g > 992) g = 992; if (b > 992) b = 992; if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0; o[i] = r | (b >> 1) << 11 | g << 21 | (u32)(f->fl >> i & 1) << 20; } }
typedef struct { u32 duv, dsf; const u8 *tex; const u32 *lit; } FogRun;
#if defined(__arm__)
void run_fog(u16 *d, int n, u32 uv, u32 sf, const FogRun *k, const u32 *fog);
/* r0 fog table of the line r1 pixels r2 uv r3 s and f r5 r6 their steps r7 mask r8 texels r9 palettes; [sp] the last place where two pixels fit */
#define FA "	uxtb r10, r2, ror #8\n	mov r11, r2, lsr #24\n	add r2, r2, r5\n	movs r10, r10, lsr #1\n	add r11, r8, r11, lsl #7\n	ldrb r11, [r11, r10]\n	mov r12, r3, lsr #25\n	and lr, r3, #0x7f00\n	add r12, r9, r12, lsl #6\n	movcs r11, r11, lsr #4\n	andcc r11, r11, #15\n	add lr, r0, lr, lsr #4\n	ldr r12, [r12, r11, lsl #2]\n"
#define FPAIR(a, b) FA "	ldr lr, [lr, #" a "]\n	add r3, r3, r6\n	uxtb r10, r2, ror #8\n	mov r11, r2, lsr #24\n	add r12, r12, lr\n	and r4, r7, r12, lsr #5\n	and r12, r12, #0x7c000000\n	movs r10, r10, lsr #1\n	add r11, r8, r11, lsl #7\n	ldrb r11, [r11, r10]\n	orr r4, r4, r12, lsr #21\n	mov r12, r3, lsr #25\n	and lr, r3, #0x7f00\n	movcs r11, r11, lsr #4\n	andcc r11, r11, #15\n	add r12, r9, r12, lsl #6\n	add lr, r0, lr, lsr #4\n	ldr r12, [r12, r11, lsl #2]\n	ldr lr, [lr, #" b "]\n	add r2, r2, r5\n	ldr r10, [sp]\n	add r12, r12, lr\n	and lr, r7, r12, lsr #5\n	and r12, r12, #0x7c000000\n	orr lr, lr, r12, lsr #21\n	add r3, r3, r6\n	orr r4, r4, lr, lsl #16\n	str r4, [r1], #4\n	cmp r1, r10\n"
#define FONE FA "	and r10, r1, #6\n	add lr, lr, r10, lsl #1\n	ldr lr, [lr]\n	add r3, r3, r6\n	add r12, r12, lr\n	and lr, r7, r12, lsr #5\n	and r12, r12, #0x7c000000\n	orr lr, lr, r12, lsr #21\n	strh lr, [r1], #2\n"
__asm__(".text\n.arm\n.align 5\n.global run_fog\n.type run_fog,%function\nrun_fog:\n	stmfd sp!, {r4-r11, lr}\n	add r12, sp, #36\n	ldmia r12, {r10, r11}\n	add r4, r0, r1, lsl #1\n	mov r1, r0\n	mov r0, r11\n	ldmia r10, {r5, r6, r8, r9}\n	mov r7, #0xfc00\n	orr r7, r7, #0x1f\n	sub r4, r4, #2\n	str r4, [sp, #-8]!\n	tst r1, #2\n	beq 1f\n" FONE
"1:	ldr r10, [sp]\n	cmp r1, r10\n	bhs 4f\n	tst r1, #4\n	bne 3f\n2:" FPAIR("0", "4") "	bhs 4f\n3:" FPAIR("8", "12") "	blo 2b\n4:	bne 5f\n" FONE "5:	add sp, sp, #8\n	ldmfd sp!, {r4-r11, pc}\n");
#else
static void run_fog(u16 *d, int n, u32 uv, u32 sf, const FogRun *k, const u32 *fog) { for (; n > 0; n--, d++, uv += k->duv, sf += k->dsf) { u32 c = k->tex[(uv >> 24) * 128 + (uv >> 9 & 127)], w; c = uv & 0x100 ? c >> 4 : c & 15; w = k->lit[(sf >> 25) * 16 + c] + fog[(sf >> 8 & 127) * 4 + DITX(d)]; *d = (w >> 5 & 0xfc1f) | (w >> 21 & 0x3e0); } }
#endif
// where the sum can pass white
static void run_fogs(u16 *d, int n, u32 uv, u32 sf, const FogRun *k, const u32 *fog) { for (; n > 0; n--, d++, uv += k->duv, sf += k->dsf) { u32 c = k->tex[(uv >> 24) * 128 + (uv >> 9 & 127)], w, m, q; c = uv & 0x100 ? c >> 4 : c & 15; w = k->lit[(sf >> 25) * 16 + c]; q = w & 1 << 20; w = (w ^ q) + fog[(sf >> 8 & 127) * 4 + DITX(d)]; m = w & 0x80100400; w |= m - (m >> 5); *d = (w >> 5 & 0x7c1f) | (w >> 21 & 0x3e0) | q >> 5; } }
// c of the corners: s * 256 + f, 8 bits each
static void fogTri(const Vtx *a, const Vtx *b, const Vtx *c, const u32 *lit, int sat) {
	const Vtx *t; int ax, ay, x1, y1, x2, y2, y, yb, yc, mn, mx, area, sh, i, dx, dy, v0, du, uy, u_, dv, vy, v_, ds, sy, s_, df, fy, f_, d, d02, x02; u32 rc, m, aa; FogRun k; u16 *row;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	ax = a->x; ay = a->y; y = (ay + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0; if (yc > T.y1) yc = T.y1; if (y >= yc) return;
	mn = ax; mx = b->x; if (mx < mn) { mn = mx; mx = ax; } if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return;
	x1 = b->x - ax; y1 = b->y - ay; x2 = c->x - ax; y2 = c->y - ay; area = x1 * y2 - x2 * y1; if (!area) return; g_gs.tris++;
	aa = area; if (area < 0) { aa = -area; x1 = -x1; x2 = -x2; y1 = -y1; } else y2 = -y2;
	sh = __builtin_clz(aa); m = aa << sh; { const u32 *q = s_rcp + (m >> 21) - 1024; u32 r = q[0]; rc = r - (((r - q[1]) * ((m >> 11) & 1023)) >> 10); }
#define GH(p0, p1, p2) { int e0 = p0, e1 = (p1) - e0, e2 = (p2) - e0; dx = gradOf(-(e1 * y2 + e2 * y1), rc, sh); dy = gradOf(e2 * x1 - e1 * x2, rc, sh); v0 = (e0 << 16) + 0x8000 - (int)(((s64)ax * dx + (s64)ay * dy) >> 4) + y * dy; }
	GH(a->u, b->u, c->u) du = dx; uy = dy; u_ = v0; GH(a->v, b->v, c->v) dv = dx; vy = dy; v_ = v0; GH((int)(a->c >> 8), (int)(b->c >> 8), (int)(c->c >> 8)) ds = dx; sy = dy; s_ = v0; GH((int)(a->c & 255), (int)(b->c & 255), (int)(c->c & 255)) df = dx; fy = dy; f_ = v0;
	k.duv = PK(dv, du, 8); k.dsf = PK(ds, df, 9) - ((u32)((ds + 256) >> 9) << 16) + ((u32)((ds + 128) >> 8) << 16); k.tex = X.tex; k.lit = lit;
	yb = (b->y + 15) >> 4; if (yb > yc) yb = yc; d = c->y - ay; d02 = d <= 8192 ? (int)(((s64)(c->x - ax) * s_rcpy[d]) >> 12) : 0; x02 = (ax << 12) + (int)(((s64)d02 * (y * 16 - ay)) >> 4) + 0xffff; row = T.base + y * T.stride;
	for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, de, e; if (y >= ye) continue;
		d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4) + 0xffff;
		for (; y < ye; y++, row += T.stride, x02 += d02, e += de, u_ += uy, v_ += vy, s_ += sy, f_ += fy) { int p0 = (area > 0 ? x02 : e) >> 16, p1 = (area > 0 ? e : x02) >> 16; if (p0 < T.x0) p0 = T.x0; if (p1 > T.x1) p1 = T.x1;
			while (p0 < p1) { int n = p1 - p0; u32 uv = ((u32)((v_ + p0 * dv) >> 8) << 16) + ((u32)((u_ + p0 * du) >> 8) & 0xffff), sf = ((u32)((s_ + p0 * ds) >> 8) << 16) + ((u32)((f_ + p0 * df) >> 9) & 0xffff); if (n > 64) n = 64; g_gs.px += n;
				(sat ? run_fogs : run_fog)(row + p0, n, uv, sf, &k, s_fogT[y & 3][0]); p0 += n; } } }
}
// ---- light of one hue --------------------------------------------------------------------------------------------------
// Lamps and dim rooms: the corners of a polygon are the same colour, only stronger or weaker. Then the palette is made ready at 128 strengths, as in the fog, and a pixel is one look-up and the dithering.
// Words as in the fog's palettes; never under 16 nor over 1011, so that the dithering (-16..12) stays inside a colour. 0: a hole.
int s_litFast = 1; int g_litStat[8]; static int s_pic; static struct { u32 h; int born, used; } s_hue[16]; static int s_hueLast; static u32 s_litD[2][4][4]; static int s_litInit;
typedef struct { u32 duv, ds; const u8 *tex; const u32 *lit; } LitRun;
#if defined(__arm__)
void box_l(Box *w); void box_ls(Box *w); void run_l(u16 *d, u32 uv, u32 s, const LitRun *k, const u32 *dit); void run_ls(u16 *d, u32 uv, u32 s, const LitRun *k, const u32 *dit);
#else
static void run_l(u16 *d, u32 uv, u32 s, const LitRun *k, const u32 *dit) { do { u32 c = k->tex[(uv >> 24) * 128 + (uv >> 9 & 127)], w = k->lit[(s >> 25) * 16 + (uv & 0x100 ? c >> 4 : c & 15)]; if (w) { w += dit[DITX(d)]; *d = (w >> 5 & 0xfc1f) | (w >> 21 & 0x3e0); } d++; uv += k->duv; s += k->ds; } while (s & 0xffff); }
#define run_ls run_l
static void box_l(Box *w) { LitRun k; k.duv = w->duv; k.ds = w->drb - 1; k.tex = w->tex; k.lit = (const u32 *)w->clut; do { int p0 = w->xl >> 16, p1 = w->xr >> 16; if (p0 < p1) run_l(w->row + p0, w->uv + p0 * w->duv, w->rb + p0 * w->drb + (p1 - p0), &k, w->dw + ((w->y - w->n) & 3) * 4);
		w->xl += w->dl; w->xr += w->dr; w->uv += w->uvy; w->rb += w->rby; w->row = (u16 *)((char *)w->row + w->stride); } while (--w->n); }
#define box_ls box_l
#endif
static FogPal *litPal(u32 hue) { u32 k = X.clut - s_vram + 1, tint = hue | 1u << 24; FogPal *f; int i, j; if (fogFind(k, tint, &f)) return f;
	g_litStat[0]++; s_fogs = 1; memset(f, 0, sizeof *f); f->used = s_fogUse; f->clut = k; f->tint = tint;
	for (i = 0; i < 16; i++) { u32 c = X.clut[i]; if (c) f->fl |= 1 << i; if (c & 0x8000) f->bad |= 1 << i; for (j = 0; j < 3; j++) { f->ct[i][j] = (c >> j * 5 & 31) * (hue >> j * 8 & 255); if (f->ct[i][j] > f->mx[j]) f->mx[j] = f->ct[i][j]; } }
	return f; }
static __attribute__((noinline)) void litLevel(FogPal *f, int k) { u32 *o = f->t[k]; int i, m = (2 * k + 1) * 257; f->have[k >> 5] |= 1u << (k & 31); g_litStat[1]++;                    // * 257 / 2^18 = / 1020
	for (i = 0; i < 16; i++) { int j, c[3]; if (!(f->fl >> i & 1)) { o[i] = 0; continue; } for (j = 0; j < 3; j++) { int q = (u32)f->ct[i][j] * m >> 18; c[j] = q < 16 ? 16 : q > 1011 ? 1011 : q; } o[i] = c[0] | (c[2] >> 1) << 11 | c[1] << 21 | (u32)(f->bad >> i & 1) << 20; } }
// the hue that all corners have (3 of 255 beside it are not seen: less than one of 32 steps, and it is dithered), 0: none or one not seen in the picture before (light that changes with every picture is not worth its tables)
static u32 hueOf(const Vtx *v, int n, int *s) { int i, j, k, m = 0, q; for (i = 0; i < n; i++) { u32 c = v[i].c; int a = c & 255, b = c >> 8 & 255, d = c >> 16 & 255; if (b > a) a = b; if (d > a) a = d; s[i] = a; if (a > s[m]) m = i; }
	for (k = 0; k < 16; k++) { u32 h; q = (s_hueLast + k) & 15; h = s_hue[q].h; if (!h) continue;
		for (i = 0; i < n; i++) { u32 c = v[i].c; for (j = 0; j < 24; j += 8) { int e = (int)(h >> j & 255) * s[i] - (int)(c >> j & 255) * 255; if (e > 765 || e < -765) goto next; } }
		s_hueLast = q; s_hue[q].used = s_pic; return s_hue[q].born < s_pic ? h : 0;
		next:; }
	if (s[m] < 48) return 0; for (k = 0, q = 0; k < 16; k++) if (s_hue[k].used < s_hue[q].used) q = k; if (s_hue[q].h && s_hue[q].used >= s_pic) return 0;
	{ u32 c = v[m].c, h = 0; for (j = 0; j < 24; j += 8) h |= (((c >> j & 255) * 255 + s[m] / 2) / s[m]) << j; for (k = 0; k < 16; k++) if (s_hue[k].h == h) return 0; s_hue[q].h = h; s_hue[q].born = s_hue[q].used = s_pic; } g_litStat[2]++; return 0; }
static __attribute__((noinline)) void litTri(const Vtx *a, const Vtx *b, const Vtx *c, const u32 *lit, int solid) {
	const Vtx *t; int ax, ay, x1, y1, x2, y2, y, yb, yc, mn, mx, area, sh, i, dx, dy, v0, du, uy, u_, dv, vy, v_, ds, sy, s_, d, d02, x02, bx = 0, box; u32 rc, m, aa; const u32 *dit = s_litD[X.dith != 0][0];
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	ax = a->x; ay = a->y; y = (ay + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0; if (yc > T.y1) yc = T.y1; if (y >= yc) return;
	mn = ax; mx = b->x; if (mx < mn) { mn = mx; mx = ax; } if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return;
	x1 = b->x - ax; y1 = b->y - ay; x2 = c->x - ax; y2 = c->y - ay; area = x1 * y2 - x2 * y1; if (!area) return; g_gs.tris++;
	box = yc - y <= 64 && mx - mn <= 63 * 16 && mn >= T.x0 * 16 + 16 && mx <= T.x1 * 16; if (box) bx = mn >> 4;
	aa = area; if (area < 0) { aa = -area; x1 = -x1; x2 = -x2; y1 = -y1; } else y2 = -y2;
	sh = __builtin_clz(aa); m = aa << sh; { const u32 *q = s_rcp + (m >> 21) - 1024; u32 r = q[0]; rc = r - (((r - q[1]) * ((m >> 11) & 1023)) >> 10); }
#define GL(p0, p1, p2) { int e0 = p0, e1 = (p1) - e0, e2 = (p2) - e0; dx = gradOf(-(e1 * y2 + e2 * y1), rc, sh); dy = gradOf(e2 * x1 - e1 * x2, rc, sh); v0 = (e0 << 16) + 0x8000 - (int)(((s64)ax * dx + (s64)ay * dy) >> 4) + y * dy + bx * dx; }
	GL(a->u, b->u, c->u) du = dx; uy = dy; u_ = v0; GL(a->v, b->v, c->v) dv = dx; vy = dy; v_ = v0; GL((int)a->c, (int)b->c, (int)c->c) ds = dx; sy = dy; s_ = v0 - 0x8000;
	yb = (b->y + 15) >> 4; if (yb > yc) yb = yc; d = c->y - ay; d02 = d <= 8192 ? (int)(((s64)(c->x - ax) * s_rcpy[d]) >> 12) : 0; x02 = (ax << 12) + (int)(((s64)d02 * (y * 16 - ay)) >> 4) + 0xffff - (bx << 16);
	if (box) { Box k; k.duv = PK(dv, du, 8); k.uvy = PK(vy, uy, 8); k.drb = (u32)((ds + 128) >> 8) << 16; k.rby = (u32)((sy + 128) >> 8) << 16; k.gg = k.ggy = 0; k.stride = T.stride * 2; k.tex = X.tex; k.clut = (const u16 *)lit; k.dw = dit;
		for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, n = ye - y, de, e; if (n <= 0) continue;
			d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4) + 0xffff - (bx << 16);
			if (area > 0) { k.xl = x02; k.dl = d02; k.xr = e; k.dr = de; } else { k.xl = e; k.dl = de; k.xr = x02; k.dr = d02; }
			k.uv = ((u32)(v_ >> 8) << 16) + ((u32)(u_ >> 8) & 0xffff); k.rb = (u32)(s_ >> 8) << 16; k.row = T.base + y * T.stride + bx; k.n = n; k.y = y + n; if (solid) box_ls(&k); else box_l(&k);
			x02 += d02 * n; u_ += uy * n; v_ += vy * n; s_ += sy * n; y = ye; }
		return; }
	{ LitRun k; u16 *row = T.base + y * T.stride; k.duv = PK(dv, du, 8); k.ds = ((u32)((ds + 128) >> 8) << 16) - 1; k.tex = X.tex; k.lit = lit;
	for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, de, e; if (y >= ye) continue;
		d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4) + 0xffff;
		for (; y < ye; y++, row += T.stride, x02 += d02, e += de, u_ += uy, v_ += vy, s_ += sy) { int p0 = (area > 0 ? x02 : e) >> 16, p1 = (area > 0 ? e : x02) >> 16; if (p0 < T.x0) p0 = T.x0; if (p1 > T.x1) p1 = T.x1;
			while (p0 < p1) { int n = p1 - p0; u32 uv = ((u32)((v_ + p0 * dv) >> 8) << 16) + ((u32)((u_ + p0 * du) >> 8) & 0xffff); if (n > 64) n = 64; g_gs.px += n;
				(solid ? run_ls : run_l)(row + p0, uv, ((u32)((s_ + p0 * ds) >> 8) << 16) + n, &k, dit + (y & 3) * 4); p0 += n; } } } }
}
// the corners in 1/16 pixels already. 0: not such light
static __attribute__((noinline)) int litPoly(Vtx *v, int n) { int s[4], i, j, lo = 255, hi = 0; u32 h = hueOf(v, n, s); FogPal *f; if (!h) { g_litStat[3]++; return 0; }
	if (!s_litInit) { s_litInit = 1; for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) { int d = (int)(s_dit[1][i] << j * 8) >> 29; s_litD[1][i][j] = (u32)(d * 4) + ((u32)(d * 2) << 11) + ((u32)(d * 4) << 21); } }
	f = litPal(h); for (i = 0; i < n; i++) { if (s[i] < 1) s[i] = 1; if (s[i] < lo) lo = s[i]; if (s[i] > hi) hi = s[i]; v[i].c = s[i]; } g_litStat[4]++;
	if (f->fl == 0xffff && (f->bad == 0xffff || !f->bad)) { for (j = 0; j < 3; j++) if (f->mx[j] * (hi + 2) >= 19 * 1020) break;
		if (j == 3) { u32 c = f->bad ? 0x8000 : 0; g_litStat[5]++; triFlat(&v[0], &v[1], &v[2], sp_flat, c); if (n == 4) triFlat(&v[1], &v[3], &v[2], sp_flat, c); return 1; } }                // too dark for any colour to show
	for (i = lo > 1 ? (lo - 1) >> 1 : 0; i <= (hi + 1) >> 1; i++) if (!(f->have[i >> 5] >> (i & 31) & 1)) litLevel(f, i);
	litTri(&v[0], &v[1], &v[2], f->t[0], f->fl == 0xffff); if (n == 4) litTri(&v[1], &v[3], &v[2], f->t[0], f->fl == 0xffff); return 1; }
static u32 mulcol(u32 c, int k, int s) { u32 r = (c & 255) * k >> s, g = (c >> 8 & 255) * k >> s, b = (c >> 16 & 255) * k >> s; return (r > 255 ? 255 : r) | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b) << 16; }
// p: 0xC0 | tint, the fog's colour, four s, four f, and for each corner its place and its texel (with palette and page as the console has them)
static __attribute__((noinline)) void fogQuad(const u32 *p) { Vtx v[4]; int i, n = 4, tp = p[7] >> 16, lo = 255, hi = 0, sat = 0, x0 = 1 << 20, x1 = -x0, y0 = x0, y1 = -x0; u32 tint = p[0] & 0xffffff, fog = p[1] & 0xffffff; FogPal *f;
	activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (tp & 0x9ff); if (s_skipDraw) return; if (s_dirtyEnv) setupTarget();
	for (i = 0; i < 4; i++) { u32 t = p[5 + i * 2]; int s = p[2] >> i * 8 & 255; xy(&v[i], p[4 + i * 2]); v[i].u = t & 255; v[i].v = t >> 8 & 255; v[i].c = s << 8 | (p[3] >> i * 8 & 255); if (s < lo) lo = s; if (s > hi) hi = s; }
	if (toobig(&v[0], &v[1]) || toobig(&v[1], &v[2]) || toobig(&v[0], &v[2])) { if (toobig(&v[1], &v[3]) || toobig(&v[2], &v[3]) || toobig(&v[1], &v[2])) return; v[0] = v[1]; v[1] = v[3]; n = 3; } else if (toobig(&v[1], &v[3]) || toobig(&v[2], &v[3])) n = 3;
	for (i = 0; i < 4; i++) { int x = v[i].x + T.ofx, y = v[i].y + T.ofy; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
	if (T.kx == 4096 && T.ky == 4096 && (x0 >= T.x1 || x1 <= T.x0 || y0 >= T.y1 || y1 <= T.y0)) return;
	if (hi <= 1 && !SPW) { g_fogStat[2]++; for (i = 0; i < 4; i++) v[i].c = mulcol(fog, (v[i].c & 255) + 1, 8); s_patOr = 0x8000; poly(v, n, 0x38, 0, 0); s_patOr = 0; return; }       // nothing left of the texture
	setTexture(tp, p[5] >> 16); f = X.mode == 1 && !SPW && s_fogFast ? fogPal(tint) : 0;
	if (!f || f->bad) { Vtx q[4]; g_fogStat[3]++; memcpy(q, v, sizeof q); for (i = 0; i < 4; i++) q[i].c = mulcol(fog, (v[i].c & 255) + 1, 8); poly(q, n, 0x38, 0, 0); for (i = 0; i < 4; i++) v[i].c = mulcol(tint, v[i].c >> 8, 7); poly(v, n, 0x3e, tp, p[5] >> 16); return; }
	fogTable(fog); for (i = lo >> 1; i <= hi >> 1; i++) if (!(f->have[i >> 5] >> (i & 31) & 1)) fogLevel(f, i);
	for (i = 0; i < 4; i++) { u32 s = v[i].c >> 8, g = v[i].c & 255; int j; for (j = 0; j < 3; j++) { u32 l = f->mx[j] * (s + 2) >> 9; if (l > 992) l = 992; if (l + ((fog >> j * 8 & 255) * (g + 2) >> 6) + 28 > 1022) sat = 1; } }
	for (i = 0; i < 4; i++) { v[i].x = (v[i].x + T.ofx) * T.kx >> 8; v[i].y = (v[i].y + T.ofy) * T.ky >> 8; }
	g_fogStat[4]++; g_fogStat[5] += sat; fogTri(&v[0], &v[1], &v[2], f->t[0], sat); if (n == 4) fogTri(&v[1], &v[3], &v[2], f->t[0], sat);
	s_dirty |= T.pages; s_drawn = 1; }
// a polygon. The usual one of the course has one colour and a texture, everything else takes the long way
static __attribute__((noinline)) int polyLong(const u32 *p, int left) { u32 w = p[0], code = w >> 24; Vtx v[4];
		int n = (code & 8) ? 4 : 3, tex = code & 4, gs = code & 0x10, i, k = 0, tp = activeDrawEnv.tpage, cl = 0, len = 1 + n + (tex ? n : 0) + (gs ? n - 1 : 0); u32 c = w & 0xffffff;
		if (len > left) return 0;
		for (i = 0; i < n; i++) {
			if (i == 0) k++; else if (gs) c = p[k++] & 0xffffff;
			v[i].c = c; xy(&v[i], p[k++]);
			if (tex) { u32 t = p[k++]; v[i].u = t & 255; v[i].v = (t >> 8) & 255; if (i == 0) cl = t >> 16; else if (i == 1) tp = t >> 16; } }
		if (tex) activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (tp & 0x9ff);
		if (s_dirtyEnv) setupTarget();
		if (s_skipDraw) return len;
		if (toobig(&v[0], &v[1]) || toobig(&v[1], &v[2]) || toobig(&v[0], &v[2])) { if (n == 3 || toobig(&v[1], &v[3]) || toobig(&v[2], &v[3]) || toobig(&v[1], &v[2])) return len; v[0] = v[1]; v[1] = v[3]; n = 3; }
		else if (n == 4 && (toobig(&v[1], &v[3]) || toobig(&v[2], &v[3]))) n = 3;
		poly(v, n, code, tp, cl); return len; }
CIN int polyFast(const u32 *p, u32 w, int n) { Vtx v[4]; int i, tp = p[4] >> 16, ox = T.ofx, oy = T.ofy, kx = T.kx, ky = T.ky; u32 far = 0, col = w & 0xffffff;
	setTexture(tp, p[2] >> 16); if (X.mode != 1) return 0;
	for (i = 0; i < n; i++) { u32 a = p[1 + i * 2], t = p[2 + i * 2]; int x = (int)(a << 21) >> 21, y = (int)(a << 5) >> 21; far |= (x + 512) | (y + 256) << 1; v[i].x = (x + ox) * kx >> 8; v[i].y = (y + oy) * ky >> 8; v[i].u = t & 255; v[i].v = t >> 8 & 255; }
	if (far & ~1023u) return 0;                                 // a side could be too long
	activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (tp & 0x9ff); if (!(w >> 24 & 1) && (col & 0xf8f8f8) != 0x808080) modPalette(col);
	if (!tri0(&v[0], &v[1], &v[2])) triBig(&v[0], &v[1], &v[2]); if (n == 4 && !tri0(&v[1], &v[3], &v[2])) triBig(&v[1], &v[3], &v[2]);
	s_dirty |= T.pages; s_drawn = 1; return 1; }
static __attribute__((noinline)) int polyCmd(const u32 *p, int left) { u32 w = p[0], c = w >> 24 & 0x16; int quad = w >> 27 & 1;
	if (c == 4 && left >= (quad ? 9 : 7)) { if (s_skipDraw) { activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (p[4] >> 16 & 0x9ff); return quad ? 9 : 7; } if (s_dirtyEnv) setupTarget(); if (!SPW && (!X.dith || (w >> 24 & 1) || (w & 0xf8f8f8) == 0x808080) && (quad ? polyFast(p, w, 4) : polyFast(p, w, 3))) return quad ? 9 : 7; }
	return polyLong(p, left); }
// one command; returns its length in words, 0 = unknown
static __attribute__((noinline)) int command(const u32 *p, int left) {
	u32 w = p[0], code = w >> 24;
	if (s_low.on) { if ((code >> 5) == 1 && (code & 4) && left >= 6) lowTex(p[code & 16 ? 5 : 4] >> 16); else if ((code >> 5) == 3 && (code & 4)) lowTex(activeDrawEnv.tpage); }
	switch (code >> 5) {
	case 0: if (code == 2) { if (!s_skipDraw) fill(p[1] & 0x3f0, p[1] >> 16 & 511, ((p[2] & 0x3ff) + 15) & ~15, p[2] >> 16 & 511, col15(w)); return 3; } return 1;
	case 1: return polyCmd(p, left);
	case 2: {
		int gs = code & 0x10, k = 1; u32 c0 = w & 0xffffff, c1 = c0, a, b; if (left < (gs ? 4 : 3)) return 0;
		if (s_dirtyEnv) setupTarget(); a = p[k++];
		for (;;) { if (k >= left || ((code & 8) && k > 2 && (p[k] & 0xf000f000) == 0x50005000)) { if (code & 8) k++; break; } if (gs) c1 = p[k++] & 0xffffff; b = p[k++];
			if (!s_skipDraw) line((int)(a << 21) >> 21, (int)(a << 5) >> 21, c0, (int)(b << 21) >> 21, (int)(b << 5) >> 21, c1, code); a = b; c0 = c1; if (!(code & 8)) break; }
		return k; }
	case 3: {
		int tex = code & 4, sz = (code >> 3) & 3, ww, hh, len = 2 + (tex ? 1 : 0) + (sz ? 0 : 1), k = 2, u = 0, vv = 0, cl = 0; if (len > left) return 0;
		if (tex) { u = p[k] & 255; vv = (p[k] >> 8) & 255; cl = p[k] >> 16; k++; }
		if (sz == 0) { ww = p[k] & 1023; hh = p[k] >> 16 & 511; } else ww = hh = sz == 1 ? 1 : sz == 2 ? 8 : 16;
		if (s_dirtyEnv) setupTarget();
		if (!s_skipDraw && ww > 0 && hh > 0) rectp((int)(p[1] << 21) >> 21, (int)(p[1] << 5) >> 21, ww, hh, w & 0xffffff, code, u, vv, cl);
		return len; }
	case 4: { RECT r; if (left < 4) return 0; r.x = p[1] & 1023; r.y = p[1] >> 16 & 511; r.w = p[3]; r.h = p[3] >> 16; MoveImage(&r, p[2] & 1023, p[2] >> 16 & 511); return 4; }
	case 5: { RECT r; int n; if (left < 3) return 0; r.x = p[1] & 1023; r.y = p[1] >> 16 & 511; r.w = p[2]; r.h = p[2] >> 16; n = 3 + (r.w * r.h + 1) / 2; if (n > left) return 0; LoadImage(&r, (u32 *)p + 3); return n; }
	case 6: if (left < 12) return 0; fogQuad(p); return 12;
	case 7: {
		DRAWENV *e = &activeDrawEnv;
		switch (code & 15) {
		case 1: e->tpage = w & 0x9ff; X.dith = w >> 9 & 1 & s_ditherOn; return 1;
		case 2: e->tw.w = w & 31; e->tw.h = (w >> 5) & 31; e->tw.x = (w >> 10) & 31; e->tw.y = (w >> 15) & 31; break;
		case 3: e->clip.w += e->clip.x; e->clip.h += e->clip.y; e->clip.x = w & 1023; e->clip.y = (w >> 10) & 1023; e->clip.w -= e->clip.x; e->clip.h -= e->clip.y; break;
		case 4: e->clip.w = (w & 1023) - e->clip.x + 1; e->clip.h = ((w >> 10) & 1023) - e->clip.y + 1; break;
		case 5: e->ofs[0] = sext11(w); e->ofs[1] = sext11(w >> 11); break;
		case 6: X.mset = w & 1 ? 0x8000 : 0; X.mchk = w & 2 ? 0x8000 : 0; return 1;
		default: return 1; }
		s_dirtyEnv = 1; return 1; }
	}
	return 0;
}
// the small picture into its place, nearest pixels
static void lowEnd(void) { int w = g_optW, h = g_optH, x, y; static u16 xm[320]; static int xw; if (!s_low.on) return; s_low.on = 0; s_dirtyEnv = 1;
	if (xw != w) { xw = w; for (x = 0; x < 320; x++) xm[x] = x * w / 320; }
	for (y = s_low.y0; y < s_low.y1; ) { int sy = y * h / 240, two = y + 1 < s_low.y1 && (y + 1) * h / 240 == sy; const u16 *s = s_lo + sy * w, *m = xm; u32 *q = (u32 *)(s_vram + (s_low.y + y) * VW + s_low.x), *e = q + 160;        // two lines from the same one: written together
		do {
#if defined(__arm__)
			register u32 c0 __asm__("r4") = s[m[0]] | s[m[1]] << 16, c1 __asm__("r5") = s[m[2]] | s[m[3]] << 16, c2 __asm__("r6") = s[m[4]] | s[m[5]] << 16, c3 __asm__("r8") = s[m[6]] | s[m[7]] << 16; __asm__("pld [%0]" : : "r"(s + m[0] + 48));
			if (two) { u32 *z = q + VW / 2; __asm__("stmia %0, {r4, r5, r6, r8}" : : "r"(z), "r"(c0), "r"(c1), "r"(c2), "r"(c3) : "memory"); } __asm__("stmia %0!, {r4, r5, r6, r8}" : "+r"(q) : "r"(c0), "r"(c1), "r"(c2), "r"(c3) : "memory"); m += 8;
#else
			u32 c = s[m[0]] | s[m[1]] << 16; q[0] = c; if (two) q[VW / 2] = c; q++; m += 2;
#endif
		} while (q < e); y += 1 + two; }
	for (x = s_low.x >> 6; x * 64 < s_low.x + 320; x++) s_dirty |= (s_low.y < 256 ? 1u : 0x10000u) << x; if (s_low.y < 256 && s_low.y + s_low.y1 > 256) s_dirty |= s_dirty << 16; s_drawn = 1; }
static void lowBegin(void) { const RECT *c = &activeDrawEnv.clip; if (g_optW >= 320 || s_skipDraw || c->w != 320 || (c->x & 1) || c->x < 0 || c->y < 0 || c->x + 320 > VW || c->y + 240 > VH) return;
	s_low.on = 1; s_low.x = c->x; s_low.y = c->y; s_low.y0 = 240; s_low.y1 = 0; s_dirtyEnv = 1; if (activeDrawEnv.isbg) memset(s_lo, 0, g_optW * g_optH * 2); }
int g_gpuBad;
// before and after the list with the 3D world. on: the game itself is running (not its menus, its map, a title)
void gpu_low(int on) { s_lowWant = on > 0 && g_lowWorld && !g_lowFlat; if (on < 0) g_lowWorld = g_lowFlat = 0; }
void DrawOTag(void *p_) { const u32 *p = p_, *low = (const u32 *)s_lowEnd;
	int guard = 0; const u32 hi = (u32)s_vram & 0xff000000u;             // the lists hold only 24 bits: all data of the program lies in one 16 MB block
	if (low || s_lowWant) { lowBegin(); g_lowStat[0] += s_low.on; }
	for (;;) { u32 t = *p, a; int n, i = 0; while (t < 0x1000000 && !(t & 3) && t && p != low && guard < 100000) { if (!(t & 28)) __builtin_prefetch((const char *)(hi | t) - 32); p = (const u32 *)(hi | t); guard++; t = *p; }        // the empty ones, four of five
		a = t & 0xffffff; n = t >> 24; if (p == low) lowEnd();
		if (n) { do { int k = command(p + 1 + i, n - i); if (!k) { if (g_gpuBad++ < 20) hle_log("gpu: command %08x at %x (%d of %d)\n", p[1 + i], (u32)p, i, n); break; } i += k; } while (i < n); }
		if (a & 3 || !a) { if (a != 0xffffff && g_gpuBad++ < 20) hle_log("gpu: broken list %x\n", a); break; }
		if (++guard > 100000) { hle_log("gpu: endless list\n"); break; }
		p = (const u32 *)(hi | a); }
	lowEnd(); }

// ---- libgpu --------------------------------------------------------------------------------------------------------
int ClearImage(RECT *r, u8 cr, u8 cg, u8 cb) { fill(r->x, r->y, r->w, r->h, (cr >> 3) | (cg >> 3) << 5 | (cb >> 3) << 10); return 0; }
int LoadImage(RECT *r, void *src) {
	const u8 *s = (const u8 *)src; int j, x = r->x, y = r->y, w = r->w, h = r->h, cw; if (!s || w <= 0 || h <= 0 || x < 0 || y < 0 || x >= VW) return 0;
	cw = x + w > VW ? VW - x : w; if (y + h > VH) h = VH - y;
	for (j = 0; j < h; j++) memcpy(s_vram + (y + j) * VW + x, s + j * w * 2, cw * 2);
	texSync(x, y, cw, h); palGone(x, y, cw, h); s_drawn = 1; return 0;
}
int MoveImage(RECT *r, int dx, int dy) {
	int j, w = r->w, h = r->h, k; if (s_low.on && w > 0 && h > 0 && r->x < s_low.x + 320 && r->x + w > s_low.x && r->y < s_low.y + 240 && r->y + h > s_low.y) {                  // out of the picture being drawn
		if (w * h > 256 || r->x < s_low.x || r->x + w > s_low.x + 320 || r->y < s_low.y || r->y + h > s_low.y + 240 || (dx < s_low.x + 320 && dx + w > s_low.x) || dx < 0 || dy < 0 || dx + w > VW || dy + h > VH) lowEnd();
		else { g_lowStat[2]++; for (j = 0; j < h; j++) for (k = 0; k < w; k++) s_vram[(dy + j) * VW + dx + k] = s_lo[(r->y - s_low.y + j) * g_optH / 240 * g_optW + (r->x - s_low.x + k) * g_optW / 320]; texSync(dx, dy, w, h); palGone(dx, dy, w, h); return 0; } }
	if (w <= 0 || h <= 0 || r->x < 0 || r->y < 0 || dx < 0 || dy < 0 || r->x + w > VW || dx + w > VW) return 0;
	if (r->y + h > VH) h = VH - r->y;
	if (dy + h > VH) h = VH - dy;
	for (j = 0; j < h; j++) { k = dy > r->y ? h - 1 - j : j; memmove(s_vram + (dy + k) * VW + dx, s_vram + (r->y + k) * VW + r->x, w * 2); }
	texSync(dx, dy, w, h); palGone(dx, dy, w, h); s_drawn = 1; return 0;
}
int StoreImage(RECT *r, u32 *p) { u8 *d = (u8 *)p; int j; for (j = 0; j < r->h && r->y + j < VH; j++) memcpy(d + j * r->w * 2, s_vram + (r->y + j) * VW + r->x, r->w * 2); return 0; }
int DrawSync(int mode) { hle_poll(); return 0; }
int ResetGraph(int mode) { return 0; }
void gpu_init(void) { initTables(); }
int GetVideoMode(void) { return 0; } int GetGraphDebug(void) { return 0; } int SetVideoMode(int m) { return 0; }
u32 *ClearOTagR(u32 *ot, int n) { int i; u32 t = (u32)ot & 0xffffff; ot[0] = 0xffffff; for (i = 1; i < n; i++, t += 4) ot[i] = t; return ot; }
static RECT s_frame; static DRAWENV s_env;                                                   // the picture being drawn; lists change the clip of activeDrawEnv
DRAWENV *PutDrawEnv(DRAWENV *e) { RECT w = e->tw; s_pic++; g_litStat[6]++; X.dith = e->dtd && s_ditherOn; s_env = activeDrawEnv = *e; s_frame = e->clip;                       // window in units of 8, as the command has it
	activeDrawEnv.tw.w = (256 - w.w) >> 3 & 31; activeDrawEnv.tw.h = (256 - w.h) >> 3 & 31; activeDrawEnv.tw.x = w.x >> 3 & 31; activeDrawEnv.tw.y = w.y >> 3 & 31;
	s_dirtyEnv = 1; if (e->isbg && !s_skipDraw) fill(e->clip.x, e->clip.y, e->clip.w, e->clip.h, (e->r0 >> 3) | (e->g0 >> 3) << 5 | (e->b0 >> 3) << 10); return e; }
DRAWENV *GetDrawEnv(DRAWENV *e) { *e = s_env; return e; }
void DrawPrim(void *p) { const u32 *q = p; int n = q[0] >> 24, i = 0; while (i < n) { int k = command(q + 1 + i, n - i); if (!k) break; i += k; } }
int ClearImage2(RECT *r, u8 cr, u8 cg, u8 cb) { return ClearImage(r, cr, cg, cb); }
int StoreImage2(RECT *r, u32 *p) { return StoreImage(r, p); } int LoadImage2(RECT *r, void *p) { return LoadImage(r, p); }
u32 DrawSyncCallback(void (*f)(void)) { return 0; }

// ---- showing a picture ---------------------------------------------------------------------------------------------
#define OW 320
#define OH 240
static NOSAVE u16 s_view[OW * OH]; static NOSAVE const u16 *s_shown; static NOSAVE int s_shW, s_shH, s_shSt;
const u16 *gpu_last(int *w, int *h, int *st) { *w = s_shW; *h = s_shH; *st = s_shSt; return s_shown; }
CIN void present(const u16 *p, int w, int h, int st) { s_shown = p; s_shW = w; s_shH = h; s_shSt = st; plat_present(p, w, h, st); } static int s_quiet;
CIN u32 avg(u32 a, u32 b) { return (a & b & 0x7fff) + (((a ^ b) & 0x7bde) >> 1); }
static void show(void) { int x = s_disp.disp.x, y = s_disp.disp.y, w = s_disp.disp.w, h = s_disp.disp.h, i, j; s_drawn = s_quiet = 0; if (!s_dispOn) { static int black; memset(s_view, 0, sizeof s_view); present(s_view, OW, OH, OW); (void)black; return; } if (w <= 0 || h <= 0) return;
	if (w == OW && h <= OH && !s_disp.isrgb24 && x + w <= VW && y + h <= VH) { present(s_vram + y * VW + x, OW, h, VW); return; }        // 224 lines: in the middle, not stretched
	for (j = 0; j < OH; j++) { int sy = y + j * h / OH; const u16 *s = s_vram + (sy & 511) * VW + x, *s2 = h > 256 ? s_vram + ((sy + 1) & 511) * VW + x : s; u16 *d = s_view + j * OW;
		if (s_disp.isrgb24) { for (i = 0; i < OW; i++) { const u8 *q = (const u8 *)s + i * w / OW * 3; d[i] = q[0] >> 3 | (q[1] >> 3) << 5 | (q[2] >> 3) << 10; } continue; }
		if (w == OW * 2) for (i = 0; i < OW; i++, s += 2, s2 += 2) d[i] = avg(avg(s[0], s2[1]), avg(s[1], s2[0]));
		else { int st = w * 256 / OW, p = 0; for (i = 0; i < OW; i++, p += st) { int a = p >> 8, f = p & 255; u32 c = avg(s[a], s2[a]); if (w > OW) { int e = (p + st - 1) >> 8; if (e < w && e != a) c = avg(c, avg(s[e], s2[e])); } d[i] = c; (void)f; } } }
	present(s_view, OW, OH, OW); }
void SetDispMask(int m) { if (s_dispOn != m) { s_dispOn = m; s_drawn = 1; s_quiet = 100; } }
DISPENV *PutDispEnv(DISPENV *e) { s_disp = *e; if (s_noShow) s_drawn = 0; else show(); return e; }
// a race: the picture just drawn, without waiting for the flip
void gpu_showNow(void) { if (s_frame.w == 320 && s_frame.h == 240) { s_disp.disp = s_frame; s_disp.isrgb24 = 0; } show(); }
// pictures that change without a page flip (films, stills)
void gpu_vblank(void) { static int last; int v = VSync(-1); if (v != last) { s_quiet += v - last; last = v; if (s_quiet > 5 && s_drawn) show(); } }
/* save states: before the picture memory changes, and after it */
void gpu_forget(void) { palGone(0, 0, VW, VH); }
void gpu_restored(void) { s_dirty = ~0u; s_dirtyEnv = 1; X.key = ~0u; s_low.on = 0; s_fogKey = ~0u; X.dith = s_env.dtd && s_ditherOn; s_drawn = 1; }
int gpu_dump(u16 *d) { memcpy(d, s_vram, VW * VH * 2); return 0; }
