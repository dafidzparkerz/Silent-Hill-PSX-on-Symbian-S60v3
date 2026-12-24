// kmath.c: the rotation matrices of the game's own assembler file. Its inner functions hand their results over in t0-t8, so they are written out here.
/* OWN: Math_RotMatrixXyz Math_RotMatrix0 Math_RotMatrix1 Math_RotMatrixZxy Math_RotMatrixZxyNeg Math_RotMatrixXyzGte Math_RotMatrixGte Math_RotMatrixZxyNegGte */
extern short g_SineTable[];
#define S(a) g_SineTable[(a) & 0xfff]
#define C(a) g_SineTable[((a) & 0xfff) + 1024]
// o: sin b, then the four mixed terms, then cos c cos b, -sin c cos b, -sin a cos b, cos a cos b
static void rot(int a, int b, int c, short *o)
{
	int s = S(b), k = C(b), p = S(a + c) * (s + 4096) >> 12, q = C(a + c) * (s + 4096) >> 12, r = -C(a - c) * (s - 4096) >> 12, t = S(a - c) * (s - 4096) >> 12;
	o[0] = s; o[1] = (p + t) / 2; o[2] = (r + q) / 2; o[3] = (r - q) / 2; o[4] = (p - t) / 2;
	o[5] = C(c) * k >> 12; o[6] = -S(c) * k >> 12; o[7] = -S(a) * k >> 12; o[8] = C(a) * k >> 12;
}
void *Math_RotMatrixXyz(short *v, short *m)
{
	short o[9]; rot(v[0], v[1], v[2], o);
	m[2] = o[0]; m[3] = o[1]; m[4] = o[2]; m[6] = o[3]; m[7] = o[4]; m[0] = o[5]; m[1] = o[6]; m[5] = o[7]; m[8] = o[8]; return m;
}
void *Math_RotMatrixZxy(short *v, short *m)
{
	short o[9]; rot(v[2], v[0], v[1], o);
	m[7] = o[0]; m[2] = o[1]; m[0] = o[2]; m[5] = o[3]; m[3] = o[4]; m[8] = o[5]; m[6] = o[6]; m[1] = o[7]; m[4] = o[8]; return m;
}
void *Math_RotMatrixZxyNeg(short *v, short *m)
{
	short o[9]; rot(-v[2], -v[0], -v[1], o);
	m[5] = o[0]; m[6] = o[1]; m[0] = o[2]; m[7] = o[3]; m[1] = o[4]; m[8] = o[5]; m[2] = o[6]; m[3] = o[7]; m[4] = o[8]; return m;
}
void *Math_RotMatrixXyzGte(short *v, short *m) { return Math_RotMatrixXyz(v, m); }
void *Math_RotMatrixZxyNegGte(short *v, short *m) { return Math_RotMatrixZxyNeg(v, m); }
