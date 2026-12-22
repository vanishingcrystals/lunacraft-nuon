/* 16.16 fixed point, angles are 2^32 per turn */
#ifndef FIX_H
#define FIX_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int fix;
typedef u32 ang;

#ifdef __nuon__
#include <nuon/mutil.h>
#include <nuon/bios.h>
/* a*b>>s, 64-bit intermediate; nops as in mutil.h */
#define MULS(a, b, s) FixMul(a, b, s)
extern void kprintf(const char *fmt, ...);
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MULS(a, b, s) ((int)(((long long)(a) * (b)) >> (s)))
#define kprintf printf
#endif

#define FIX(x) ((fix)((x) * 65536.0 + ((x) < 0 ? -0.5 : 0.5)))
#define FMUL(a, b) MULS(a, b, 16)
#define ANGDEG(d) ((ang)(int)((d) * 11930464.711)) /* 2^32/360 */
#define ABS(a) ((a) < 0 ? -(a) : (a))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLAMP(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))

typedef struct {
	fix x, y, z;
} vec3;

int sin30(ang a); /* 2.30 */
#define cos30(a) sin30((a) + 0x40000000u)
#define fx_sin(a) (sin30(a) >> 14)
#define fx_cos(a) (cos30(a) >> 14)
ang fx_atan2(fix y, fix x);
fix fx_sqrt(fix a);
fix fx_div(fix a, fix b);
fix vlen(vec3 v);
u32 isqrt64(u64 v);

/* mt19937_64, libstdc++ distributions */
typedef struct {
	u64 s[312];
	int i;
} mt64;
void mt_seed(mt64 *m, u64 seed);
u64 mt_next(mt64 *m);
int mt_int(mt64 *m, int lo, int hi);
u32 mt_frac(mt64 *m); /* 0.32 */

extern u32 rnd_state;
u32 rnd(void);
int rnd_int(int lo, int hi);
fix rnd_fix(fix lo, fix hi);
#define rnd_unit() ((fix)(rnd() >> 16))
#endif
