/* Divisions and shifts of 64-bit numbers: the compiler calls these functions (they are usually in its own library) */
#include "n64.h"

u64 __udivmoddi4(u64 a, u64 b, u64* rest)
{
	u64 result = 0;
	u64 value = 0;
	for(int i = 63; i >= 0; i--) {
		value = value << 1 | ((a >> i) & 1);
		if(value >= b) {
			value -= b;
			result |= 1ull << i;
		}
	}
	if(rest) {
		*rest = value;
	}
	return result;
}

u64 __udivdi3(u64 a, u64 b)
{
	return __udivmoddi4(a, b, 0);
}

s64 __divdi3(s64 a, s64 b)
{
	u64 result = __udivmoddi4(a < 0 ? -(u64)a : (u64)a, b < 0 ? -(u64)b : (u64)b, 0);
	return (a < 0) != (b < 0) ? -(s64)result : (s64)result;
}
