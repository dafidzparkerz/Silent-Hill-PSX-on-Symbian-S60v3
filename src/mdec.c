/* The picture decoder: run-level codes to macroblocks */
#include "plat_api.h"
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32;
static const u8 s_zz[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
static const u8 s_q[64] = { 2,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83 };   /* by position */
static const u16 *s_in, *s_end; static int s_24, s_outDone, s_inPend; static void (*s_cbIn)(void), (*s_cbOut)(void);
int DecDCTReset(int m) { s_in = 0; s_outDone = s_inPend = 0; return 0; }
int DecDCTBufSize(u16 *b) { return b[0]; }
void DecDCTin(u32 *b, int mode) { s_24 = mode & 1; s_in = (const u16 *)(b + 1); s_end = s_in + (b[0] & 0xffff) * 2; s_inPend = 1; }
void *DecDCTinCallback(void (*f)(void)) { void *o = (void *)s_cbIn; s_cbIn = f; return o; }
void *DecDCToutCallback(void (*f)(void)) { void *o = (void *)s_cbOut; s_cbOut = f; return o; }
int DecDCToutSync(int m) { hle_poll(); return 0; }
int mdec_poll(void) { void (*f)(void); int r = 0; if (s_outDone) { s_outDone = 0; if ((f = s_cbOut) != 0) f(); r = 1; } if (s_inPend && (!s_in || s_in >= s_end)) { s_inPend = 0; if ((f = s_cbIn) != 0) f(); r = 1; } return r; }
/* 8 x 8 inverse transform, columns then rows, 12 bit constants */
#define W1 5681
#define W2 5352
#define W3 4816
#define W5 3218
#define W6 2217
#define W7 1130
#define ONE8(p, st, sh, rnd) { int a0 = p[0] * 4096 + rnd, a4 = p[4 * st] * 4096, x2 = p[2 * st], x6 = p[6 * st], x1 = p[st], x3 = p[3 * st], x5 = p[5 * st], x7 = p[7 * st], e0 = a0 + a4, e1 = a0 - a4, e2 = x2 * W2 + x6 * W6, e3 = x2 * W6 - x6 * W2, \
	s0 = e0 + e2, s3 = e0 - e2, s1 = e1 + e3, s2 = e1 - e3, o0 = x1 * W1 + x3 * W3 + x5 * W5 + x7 * W7, o1 = x1 * W3 - x3 * W7 - x5 * W1 - x7 * W5, o2 = x1 * W5 - x3 * W1 + x5 * W7 + x7 * W3, o3 = x1 * W7 - x3 * W5 + x5 * W3 - x7 * W1; \
	p[0] = (s0 + o0) >> sh; p[7 * st] = (s0 - o0) >> sh; p[st] = (s1 + o1) >> sh; p[6 * st] = (s1 - o1) >> sh; p[2 * st] = (s2 + o2) >> sh; p[5 * st] = (s2 - o2) >> sh; p[3 * st] = (s3 + o3) >> sh; p[4 * st] = (s3 - o3) >> sh; }
static void blk(int *b) { int n = 0, q, v, i, ac = 0; int *p; for (i = 0; i < 64; i++) b[i] = 0; if (!s_in) return;
	while (s_in < s_end && *s_in == 0xfe00) s_in++; if (s_in >= s_end) return;
	v = *s_in++; q = v >> 10; b[0] = ((int)(v << 22) >> 22) * 2 * 8;                              /* 3 more bits than the coefficients */
	while (s_in < s_end) { v = *s_in++; n += (v >> 10) + 1; if (n > 63) break; v = (int)(v << 22) >> 22; i = s_zz[n]; b[i] = v * s_q[i] * q; if (b[i] > 8191 * 2) b[i] = 8191 * 2; else if (b[i] < -8192 * 2) b[i] = -8192 * 2; ac |= i; if (!i) ac = 1; }
	if (!ac) { v = b[0] >> 6; for (i = 0; i < 64; i++) b[i] = v; return; }
	for (i = 0, p = b; i < 8; i++, p++) { if (!(p[8] | p[16] | p[24] | p[32] | p[40] | p[48] | p[56])) { v = p[0]; if (v) p[8] = p[16] = p[24] = p[32] = p[40] = p[48] = p[56] = v; continue; } ONE8(p, 8, 12, 2048) }
	for (i = 0, p = b; i < 8; i++, p += 8) ONE8(p, 1, 18, (1 << 17)) }
static int s_b[6][64];
static __inline__ int c5(int v) { v = (v + 128 + 4) >> 3; return v < 0 ? 0 : v > 31 ? 31 : v; }
static __inline__ int c8(int v) { v += 128; return v < 0 ? 0 : v > 255 ? 255 : v; }
static void mb(u8 *o) { int i, x, y; for (i = 0; i < 6; i++) blk(s_b[i]);
	for (y = 0; y < 16; y++) for (x = 0; x < 16; x += 2) { int c = (y >> 1) * 8 + (x >> 1), cr = s_b[0][c], cb = s_b[1][c], r = (cr * 359) >> 8, g = -(cb * 88 + cr * 183) >> 8, b = (cb * 454) >> 8, *Y = s_b[2 + (y >> 3) * 2 + (x >> 3)] + (y & 7) * 8 + (x & 7);
		for (i = 0; i < 2; i++) { int l = Y[i]; if (s_24) { *o++ = c8(l + r); *o++ = c8(l + g); *o++ = c8(l + b); } else { *(u16 *)o = c5(l + r) | c5(l + g) << 5 | c5(l + b) << 10; o += 2; } } } }
void DecDCTout(u32 *b, int words) { u8 *o = (u8 *)b; int m = s_24 ? 768 : 512, n = words * 4; for (; n >= m; n -= m, o += m) mb(o); s_outDone = 1; }
