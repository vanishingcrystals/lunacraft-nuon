/* Replaces ___mulsf3 from libgcc, which has packets crossing 32-byte cache lines.
 * Round to nearest even, denormals flushed. */
#include "fix.h"
#ifdef __GNUC__
u32 fmul_bits(u32 a, u32 b) __asm__("___mulsf3");
#endif
u32 fmul_bits(u32 a, u32 b)
{
	u32 sign = (a ^ b) & 0x80000000u, hi, lo;
	int ea = (a >> 23) & 255, eb = (b >> 23) & 255, e;
	unsigned long long p;
	if (!ea || !eb)
		return sign;
	p = (unsigned long long)((a & 0x7fffff) | 0x800000) * (((b & 0x7fffff) | 0x800000) << 8);
	e = ea + eb - 127;
	hi = (u32)(p >> 32);
	lo = (u32)p; /* hi holds 23 or 24 bits */
	if (hi & 0x800000)
		e++;
	else {
		hi = (hi << 1) | (lo >> 31);
		lo <<= 1;
	}
	if (lo > 0x80000000u || (lo == 0x80000000u && (hi & 1))) {
		if (++hi == 0x1000000) {
			hi >>= 1;
			e++;
		}
	}
	if (e <= 0)
		return sign;
	if (e >= 255)
		return sign | 0x7f800000;
	return sign | ((u32)e << 23) | (hi & 0x7fffff);
}
