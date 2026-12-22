#include "fix.h"
#include "tables.h"

int sin30(ang a)
{
	int i = a >> 22, d = (int)(a & 0x3fffff), s = sin_table[i], c = sin_table[i + 256], r;
	r = MULS(d, 1686629713, 30); /* fraction of a table step to radians, 2.30 */
	return s + MULS(c, r, 30) - MULS(MULS(s, r, 30), r, 31);
}

u32 isqrt64(u64 v)
{
	u32 r = 0, b;
	u64 rem = v;
	if (!(v >> 32)) {
		u32 w = (u32)v, bit = 1u << 30, res = 0;
		while (bit > w)
			bit >>= 2;
		while (bit) {
			if (w >= res + bit) {
				w -= res + bit;
				res = (res >> 1) + bit;
			} else
				res >>= 1;
			bit >>= 2;
		}
		return res;
	}
	for (b = 0x80000000u; b; b >>= 1) {
		u64 t = (((u64)r << 1) | b) * b;
		if (rem >= t) {
			rem -= t;
			r |= b;
		}
	}
	return r;
}

fix fx_sqrt(fix a)
{
	return a <= 0 ? 0 : (fix)isqrt64((u64)(u32)a << 16);
}

fix fx_div(fix a, fix b)
{
	if (b == 0)
		return a < 0 ? -0x7fffffff : 0x7fffffff;
	if (ABS(a) < 32768)
		return (a << 16) / b;
	return (fix)(((long long)a << 16) / b);
}

fix vlen(vec3 v)
{
	/* keeps the squares inside 64 bits */
	int x = v.x >> 4, y = v.y >> 4, z = v.z >> 4;
	return (fix)(isqrt64((long long)x * x + (long long)y * y + (long long)z * z) << 4);
}

ang fx_atan2(fix y, fix x)
{
	fix ax = ABS(x), ay = ABS(y), t, t2;
	int r;
	if (!ax && !ay)
		return 0;
	t = ax > ay ? fx_div(ay, ax) : fx_div(ax, ay);
	t2 = FMUL(t, t);
	r = FMUL(t, 65535 + FMUL(t2, -21799 + FMUL(t2, 12684 + FMUL(t2, -7631 + FMUL(t2, 3451 + FMUL(t2, -768))))));
	r = MULS(r, 683565276, 16);
	if (ay > ax)
		r = 0x40000000 - r;
	if (x < 0)
		r = (int)(0x80000000u - (u32)r);
	return y < 0 ? 0u - (u32)r : (u32)r;
}

void mt_seed(mt64 *m, u64 seed)
{
	int i;
	m->s[0] = seed;
	for (i = 1; i < 312; i++)
		m->s[i] = 6364136223846793005ULL * (m->s[i - 1] ^ (m->s[i - 1] >> 62)) + i;
	m->i = 312;
}

#define UM 0xFFFFFFFF80000000ULL
#define LM 0x7FFFFFFFULL
#define TW(a, b)                                                 \
	{                                                            \
		u64 x = (a & UM) | (b & LM);                             \
		y = (x >> 1) ^ ((u32)x & 1 ? 0xB5026F5AA96619E9ULL : 0); \
	}
u64 mt_next(mt64 *m)
{
	u64 y;
	if (m->i >= 312) {
		int k;
		for (k = 0; k < 156; k++) {
			TW(m->s[k], m->s[k + 1]);
			m->s[k] = m->s[k + 156] ^ y;
		}
		for (; k < 311; k++) {
			TW(m->s[k], m->s[k + 1]);
			m->s[k] = m->s[k - 156] ^ y;
		}
		TW(m->s[311], m->s[0]);
		m->s[311] = m->s[155] ^ y;
		m->i = 0;
	}
	y = m->s[m->i++];
	y ^= (y >> 29) & 0x5555555555555555ULL;
	y ^= (y << 17) & 0x71D67FFFEDA60000ULL;
	y ^= (y << 37) & 0xFFF7EEE000000000ULL;
	return y ^ (y >> 43);
}

/* Lemire multiply, as libstdc++; the rejection step is left out */
int mt_int(mt64 *m, int lo, int hi)
{
	u64 v = mt_next(m);
	u32 range = (u32)(hi - lo) + 1;
	return lo + (int)(((u64)(u32)(v >> 32) * range + (((u64)(u32)v * range) >> 32)) >> 32);
}

u32 mt_frac(mt64 *m)
{
	return (u32)(mt_next(m) >> 32);
}

u32 rnd_state = 0x2545F491;
u32 rnd(void)
{
	u32 x = rnd_state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return (rnd_state = x) * 0x9E3779B1u;
}
int rnd_int(int lo, int hi)
{
	return lo + (int)((rnd() >> 16) * (u32)(hi - lo + 1) >> 16);
}
fix rnd_fix(fix lo, fix hi)
{
	return lo + FMUL(hi - lo, (int)(rnd() >> 16));
}
