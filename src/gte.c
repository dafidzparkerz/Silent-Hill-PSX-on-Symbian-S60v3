/* The geometry coprocessor's commands. Registers as in gte.h: 16 bit ones are kept extended to 32 bit. */
#include "gte.h"
typedef long long s64; typedef unsigned u32; typedef unsigned char u8;
GteRegs g_gte; int mips_hi, mips_lo;
#define D g_gte.d
#define C g_gte.c
#define FE 0x80000000u
#if defined(__arm__)
GI s64 row(u32 m, u32 xy, int c, int z) { s64 a = (s64)c * z; int lo = (int)a, hi = (int)(a >> 32); __asm__("smlald %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(m), "r"(xy)); return ((s64)hi << 32) | (u32)lo; }
#else
GI s64 row(u32 m, u32 xy, int c, int z) { return (s64)((short)m * (short)xy) + (s64)((short)(m >> 16) * (short)(xy >> 16)) + (s64)c * z; }
#endif
static u8 s_divt[258];
void gte_start(void) { int i; for (i = 0; i < 257; i++) { int q = (0x40000 / (i + 0x100) + 1) / 2 - 0x101; s_divt[i] = q < 0 ? 0 : q; } }
GI u32 divi(u32 n, u32 d) { int sh, r1, r2, r3; u32 q; if (n >= d * 2) return 0x1ffff;
	sh = __builtin_clz(d) - 16; r1 = (d << sh) & 0x7fff; r2 = s_divt[(r1 + 0x40) >> 7] + 0x101; r3 = ((0x80 - (r2 * (r1 + 0x8000))) >> 8) & 0x1ffff;
	q = (u32)((((unsigned long long)(u32)(((u32)(r2 * r3) + 0x80) >> 8) * (n << sh)) + 0x8000) >> 16); return q > 0x1ffff ? 0x1ffff : q; }
GI void push(u32 *f, int z) { if (z & ~0xffff) { z = z < 0 ? 0 : 0xffff; *f |= FE | 1 << 18; } D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = z; }
GI int lim(u32 *f, int v, int lo, int hi, u32 bit) { if (v < lo) { *f |= bit; return lo; } if (v > hi) { *f |= bit; return hi; } return v; }
GI u32 persp(u32 xy, int z, u32 *flag) { u32 f = *flag, h, hh; int m1, m2, m3, sz, sx, sy, t, hi; s64 px, py;
	m1 = (int)C[5] + (int)(row(C[0], xy, (short)C[1], z) >> 12); m2 = (int)C[6] + (int)(row(C[1] >> 16 | C[2] << 16, xy, (int)C[2] >> 16, z) >> 12); m3 = (int)C[7] + (int)(row(C[3], xy, (short)C[4], z) >> 12);
	D[25] = m1; D[26] = m2; D[27] = m3;
	if (m1 != (short)m1) { m1 = m1 < 0 ? -0x8000 : 0x7fff; f |= FE | 1 << 24; }
	if (m2 != (short)m2) { m2 = m2 < 0 ? -0x8000 : 0x7fff; f |= FE | 1 << 23; }
	sz = m3; if (sz & ~0xffff) { sz = sz < 0 ? 0 : 0xffff; f |= FE | 1 << 18; }
	if (m3 != (short)m3) { m3 = m3 < 0 ? -0x8000 : 0x7fff; f |= 1 << 22; }
	D[9] = m1; D[10] = m2; D[11] = m3; D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = sz;
	hh = C[26] & 0xffff; if (hh >= (u32)sz * 2) { f |= FE | 1 << 17; h = 0x1ffff; } else h = divi(hh, sz);
	px = (s64)(int)C[24] + (s64)m1 * (int)h; py = (s64)(int)C[25] + (s64)m2 * (int)h;
	if (px != (int)px) f |= px > 0 ? FE | 1 << 16 : FE | 1 << 15;
	if (py != (int)py) f |= py > 0 ? FE | 1 << 16 : FE | 1 << 15;
	hi = (int)(px >> 32); t = (int)(px >> 16); if (hi > 32767) t = 0x7fffffff; if (t > 0x3ff || t < -0x400) { t = t < 0 ? -0x400 : 0x3ff; f |= FE | 1 << 14; } sx = t;
	hi = (int)(py >> 32); t = (int)(py >> 16); if (hi > 32767) t = 0x7fffffff; if (t > 0x3ff || t < -0x400) { t = t < 0 ? -0x400 : 0x3ff; f |= FE | 1 << 13; } sy = t;
	D[12] = D[13]; D[13] = D[14]; D[14] = (sx & 0xffff) | (u32)sy << 16; *flag = f; return h; }
GI void depthq(u32 h, u32 f) { s64 a = (s64)(int)C[28] + (s64)(short)C[27] * (int)h; int v; if (a != (int)a) f |= a > 0 ? FE | 1 << 16 : FE | 1 << 15; D[24] = (u32)a;
	v = (int)(a >> 12); if (v < 0 || v > 0x1000) { f |= 1 << 12; v = v < 0 ? 0 : 0x1000; } D[8] = v; C[31] = f; }
#define NOI __attribute__((noinline))
static NOI void rtpsLong(void) { u32 f = 0, h = persp(D[0], (short)D[1], &f); depthq(h, f); }
static NOI void rtptLong(void) { u32 f = 0, h; persp(D[0], (short)D[1], &f); persp(D[2], (short)D[3], &f); h = persp(D[4], (short)D[5], &f); depthq(h, f); }
/* The same for a point with nothing out of range (no flag to set): about a third of the work. Anything unusual: nothing is written yet, and the long way does it all again */
#if defined(__arm__)
GI int row12(int t, u32 m, u32 xy, int c, int z) { int lo, hi; __asm__("smull %0, %1, %2, %3" : "=&r"(lo), "=&r"(hi) : "r"(c), "r"(z)); __asm__("smlald %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(m), "r"(xy)); t += (u32)lo >> 12; return t + (int)((u32)hi << 20); }
GI int smlaw(int a, int b, int s) { int r; __asm__("smlawb %0, %1, %2, %3" : "=r"(r) : "r"(b), "r"(s), "r"(a)); return r; }
#else
GI int row12(int t, u32 m, u32 xy, int c, int z) { return t + (int)(row(m, xy, c, z) >> 12); }
GI int smlaw(int a, int b, int s) { return a + (int)((s64)b * (short)s >> 16); }
#endif
typedef struct { int m1, m2, m3; u32 xy, h; } Pt;
#define CAM u32 a0 = C[0], a2 = C[2], ma = C[1] >> 16 | a2 << 16, a3 = C[3], hh = C[26] & 0xffff; int c1 = (short)C[1], c2 = (int)a2 >> 16, c4 = (short)C[4], ox = C[24], oy = C[25]; if ((ox | oy) & 0xffff) goto slow; ox >>= 16; oy >>= 16;
#define POINT(o, vxy, vz) { u32 xy = vxy, d, r1, r2, r3, n; int z = (short)(vz), sh, sx, sy; o.m1 = row12(C[5], a0, xy, c1, z); o.m2 = row12(C[6], ma, xy, c2, z); o.m3 = row12(C[7], a3, xy, c4, z); \
	if ((((u32)o.m1 + 0x8000) | ((u32)o.m2 + 0x8000) | (u32)o.m3 << 1) >> 16 || o.m3 < 0) goto slow; d = o.m3; if (hh >= d * 2) goto slow; \
	sh = __builtin_clz(d) - 16; r1 = d << sh; r2 = s_divt[(r1 - 0x8000 + 0x40) >> 7] + 0x101; r3 = ((0x80 - r2 * r1) >> 8) & 0x1ffff; n = (r2 * r3 + 0x80) >> 8; \
	{ unsigned long long w_ = (unsigned long long)n * (hh << sh) + 0x8000; o.h = (u32)(w_ >> 16); } if (o.h > 0x1ffff) o.h = 0x1ffff; \
	sx = smlaw(ox, o.h, o.m1); sy = smlaw(oy, o.h, o.m2); if (((u32)(sx + 0x400) | (u32)(sy + 0x400)) >> 11) goto slow; o.xy = (sx & 0xffff) | (u32)sy << 16; }
GI void ptEnd(const Pt *o) { int v; s64 a = (s64)(int)C[28] + (s64)(short)C[27] * (int)o->h; u32 f = 0; D[25] = D[9] = o->m1; D[26] = D[10] = o->m2; D[27] = D[11] = o->m3; if (a != (int)a) f = a > 0 ? FE | 1 << 16 : FE | 1 << 15; D[24] = (u32)a;
	v = (int)(a >> 12); if ((u32)v > 0x1000) { f |= 1 << 12; v = v < 0 ? 0 : 0x1000; } D[8] = v; C[31] = f; }
void gte_0x0180001(void) { Pt o; CAM POINT(o, D[0], D[1]) D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = o.m3; D[12] = D[13]; D[13] = D[14]; D[14] = o.xy; ptEnd(&o); return;
slow: rtpsLong(); }
void gte_0x0280030(void) { Pt o, p, q; CAM POINT(o, D[0], D[1]) POINT(p, D[2], D[3]) POINT(q, D[4], D[5]) D[16] = D[19]; D[17] = o.m3; D[18] = p.m3; D[19] = q.m3; D[12] = o.xy; D[13] = p.xy; D[14] = q.xy; ptEnd(&q); return;
slow: rtptLong(); }
void gte_0x1400006(void) { int x0 = (short)D[12], y0 = (int)D[12] >> 16, x1 = (short)D[13], y1 = (int)D[13] >> 16, x2 = (short)D[14], y2 = (int)D[14] >> 16; s64 a = (s64)x0 * (y1 - y2) + (s64)x1 * (y2 - y0) + (s64)x2 * (y0 - y1);
	C[31] = a == (int)a ? 0 : a > 0 ? FE | 1 << 16 : FE | 1 << 15; D[24] = (u32)a; }
/* results of three rows into MAC and IR */
GI void irs(u32 *f, int m1, int m2, int m3, int lm) { int lo = lm ? 0 : -0x8000; D[25] = m1; D[26] = m2; D[27] = m3;
	D[9] = lim(f, m1, lo, 0x7fff, FE | 1 << 24); D[10] = lim(f, m2, lo, 0x7fff, FE | 1 << 23); D[11] = lim(f, m3, lo, 0x7fff, 1 << 22); }
GI u32 ovf(s64 a, int k) { return a > 0x7ffffffffffLL ? FE | 1 << (30 - k) : a < -0x80000000000LL ? FE | 1 << (27 - k) : 0; }
GI void mvmva(int sf, int mx, int v, int cv, int lm) { const u32 *m = C + mx * 8; u32 xy, f = 0; int z, sh = sf * 12; s64 a, b, c;
	if (v == 3) { xy = (D[9] & 0xffff) | D[10] << 16; z = (short)D[11]; } else { xy = D[v * 2]; z = (short)D[v * 2 + 1]; }
	a = row(m[0], xy, (short)m[1], z); b = row(m[1] >> 16 | m[2] << 16, xy, (int)m[2] >> 16, z); c = row(m[3], xy, (short)m[4], z);
	if (cv != 3) { const u32 *t = C + 5 + cv * 8; a += (s64)(int)t[0] << 12; b += (s64)(int)t[1] << 12; c += (s64)(int)t[2] << 12; f = ovf(a, 0) | ovf(b, 1) | ovf(c, 2); }
	irs(&f, (int)(a >> sh), (int)(b >> sh), (int)(c >> sh), lm); C[31] = f; }
#define MV(op) void gte_##op(void) { mvmva(op >> 19 & 1, op >> 17 & 3, op >> 15 & 3, op >> 13 & 3, op >> 10 & 1); }
MV(0x0480012) MV(0x0486012) MV(0x0498012) MV(0x049e012) MV(0x041e012) MV(0x04a6412) MV(0x04da412)
/* MAC to the colour FIFO */
GI void rgb(u32 *f) { u32 r = lim(f, (int)D[25] >> 4, 0, 255, 1 << 21), g = lim(f, (int)D[26] >> 4, 0, 255, 1 << 20), b = lim(f, (int)D[27] >> 4, 0, 255, 1 << 19); D[20] = D[21]; D[21] = D[22]; D[22] = r | g << 8 | b << 16 | (D[6] & 0xff000000u); }
GI void dpc(u32 *f, u32 c) { int i0 = D[8], m[3], k; for (k = 0; k < 3; k++) { int v = (int)(c >> 8 * k & 255) << 16; int t = lim(f, (int)((((s64)(int)C[21 + k] << 12) - v) >> 12), -0x8000, 0x7fff, k == 0 ? FE | 1 << 24 : k == 1 ? FE | 1 << 23 : 1 << 22); m[k] = (int)((v + (s64)t * i0) >> 12); }
	irs(f, m[0], m[1], m[2], 0); rgb(f); }
void gte_0x0780010(void) { u32 f = 0; dpc(&f, D[6]); C[31] = f; }
/* the colour times light, plain or with the fog; m: the three results before the shift */
GI void ccol(u32 *f) { u32 c = D[6]; irs(f, (int)((c & 255) * D[9]) >> 8, (int)((c >> 8 & 255) * D[10]) >> 8, (int)((c >> 16 & 255) * D[11]) >> 8, 1); rgb(f); }
GI void fog(u32 *f, const int *v, int lm) { int i0 = D[8], m[3], k; for (k = 0; k < 3; k++) { int t = lim(f, (int)((((s64)(int)C[21 + k] << 12) - v[k]) >> 12), -0x8000, 0x7fff, k == 0 ? FE | 1 << 24 : k == 1 ? FE | 1 << 23 : 1 << 22); m[k] = (int)((v[k] + (s64)t * i0) >> 12); } irs(f, m[0], m[1], m[2], lm); rgb(f); }
GI void cfog(u32 *f, int lm) { u32 c = D[6]; int v[3], k; for (k = 0; k < 3; k++) v[k] = (int)(c >> 8 * k & 255) * (int)D[9 + k] << 4; fog(f, v, lm); }
#define NCOL(op, n, last) void gte_##op(void) { u32 f = 0; int k; for (k = 0; k < n; k++) { mvmva(1, 1, k, 3, 1); mvmva(1, 2, 3, 1, 1); last; } C[31] = f; }
NCOL(0x0c8041e, 1, irs(&f, D[25], D[26], D[27], 1); rgb(&f)) NCOL(0x0d80420, 3, irs(&f, D[25], D[26], D[27], 1); rgb(&f)) NCOL(0x108041b, 1, ccol(&f)) NCOL(0x118043f, 3, ccol(&f)) NCOL(0x0e80413, 1, cfog(&f, 1)) NCOL(0x0f80416, 3, cfog(&f, 1))
void gte_0x138041c(void) { u32 f = 0; mvmva(1, 2, 3, 1, 1); ccol(&f); C[31] = f; }
void gte_0x1280414(void) { u32 f = 0; mvmva(1, 2, 3, 1, 1); cfog(&f, 1); C[31] = f; }
void gte_0x0680029(void) { u32 f = 0; cfog(&f, 0); C[31] = f; }
void gte_0x0980011(void) { u32 f = 0; int v[3], k; for (k = 0; k < 3; k++) v[k] = (int)D[9 + k] << 12; fog(&f, v, 0); C[31] = f; }
GI void avsz(int s, int w) { s64 a = (s64)s * (short)w; int v = (int)(a >> 12); D[24] = (u32)a; C[31] = 0; if (v < 0 || v > 0xffff) { C[31] = FE | 1 << 18; v = v < 0 ? 0 : 0xffff; } D[7] = v; }
void gte_0x158002d(void) { avsz(D[17] + D[18] + D[19], C[29]); }
void gte_0x168002e(void) { avsz(D[16] + D[17] + D[18] + D[19], C[30]); }
void gte_0x0f8002a(void) { u32 f = 0; dpc(&f, D[20]); dpc(&f, D[20]); dpc(&f, D[20]); C[31] = f; }
GI void sqr(int sh) { u32 f = 0; int a = (short)D[9], b = (short)D[10], c = (short)D[11]; irs(&f, a * a >> sh, b * b >> sh, c * c >> sh, 1); C[31] = f; }
void gte_0x0a00428(void) { sqr(0); }
void gte_0x0a80428(void) { sqr(12); }
GI void op(int sh) { u32 f = 0; int a = (short)D[9], b = (short)D[10], c = (short)D[11], d1 = (short)C[0], d2 = (short)C[2], d3 = (short)C[4]; irs(&f, (c * d2 - b * d3) >> sh, (a * d3 - c * d1) >> sh, (b * d1 - a * d2) >> sh, 0); C[31] = f; }
void gte_0x170000c(void) { op(0); }
void gte_0x178000c(void) { op(12); }
GI void gp(int sf, int add) { u32 f = 0; int i0 = (short)D[8], sh = sf * 12; s64 a = (short)D[9] * i0, b = (short)D[10] * i0, c = (short)D[11] * i0; if (add) { a += (s64)(int)D[25] << sh; b += (s64)(int)D[26] << sh; c += (s64)(int)D[27] << sh; } irs(&f, (int)(a >> sh), (int)(b >> sh), (int)(c >> sh), 0); rgb(&f); C[31] = f; }
void gte_0x190003d(void) { gp(0, 0); }
void gte_0x198003d(void) { gp(1, 0); }
void gte_0x1a0003e(void) { gp(0, 1); }
void gte_0x1a8003e(void) { gp(1, 1); }

/* OWN: VectorNormal VectorNormalS VectorNormalSS MatrixNormal */
/* a vector of length 4096 in the same direction, with the library's table of 1 / square root */
extern unsigned char libgte_msc02_data[];
GI u32 normal(int x, int y, int z, int *o) { u32 v; int k, s; GTE_D9(x); GTE_D10(y); GTE_D11(z); GTE_CMD(0x0a00428); v = GTE_RD25() + GTE_RD26() + GTE_RD27(); GTE_D30(v); k = GTE_RD31() & ~1; s = (31 - k) >> 1; if (k == 32) { k = 31; s = 0; }
	k = k >= 24 ? (int)(v << (k - 24)) : (int)v >> (24 - k); k -= 64; if (k < 0) k = 0; GTE_D8(*(short *)(libgte_msc02_data + 20 + k * 2)); GTE_D9(x); GTE_D10(y); GTE_D11(z); GTE_CMD(0x190003d); o[0] = (int)GTE_RD25() >> s; o[1] = (int)GTE_RD26() >> s; o[2] = (int)GTE_RD27() >> s; return v; }
u32 VectorNormal(int *a, int *o) { int r[3]; u32 v = normal(a[0], a[1], a[2], r); o[0] = r[0]; o[1] = r[1]; o[2] = r[2]; return v; }
u32 VectorNormalS(int *a, short *o) { int r[3]; u32 v = normal(a[0], a[1], a[2], r); o[0] = r[0]; o[1] = r[1]; o[2] = r[2]; return v; }
u32 VectorNormalSS(short *a, short *o) { int r[3]; u32 v = normal(a[0], a[1], a[2], r); o[0] = r[0]; o[1] = r[1]; o[2] = r[2]; return v; }
