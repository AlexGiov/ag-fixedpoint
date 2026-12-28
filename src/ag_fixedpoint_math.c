/**
 * @file ag_fixedpoint_math.c
 * @brief AG Fixed-Point Arithmetic Library - Arithmetic operations
 *
 * @see ag_fixedpoint_math.h
 */

#include "ag_fixedpoint_math.h"

#include <stdbool.h>
#include <stddef.h>

/*============================================================================*/
/* COMPILE-TIME CHECKS                                                        */
/*============================================================================*/

/* C leaves these two behaviours to the implementation. The library relies on
 * the usual choice and refuses to compile where it does not hold. */
_Static_assert((-1 >> 1) == -1, "ag_fixedpoint needs an arithmetic right shift of negative values");
_Static_assert((int32_t)UINT32_C(0xFFFFFFFF) == -1, "ag_fixedpoint needs modular unsigned-to-signed conversion");

/*============================================================================*/
/* PRIVATE CONSTANTS                                                          */
/*============================================================================*/

/** Number of CORDIC iterations: the residual angle is below 2^-39 rad */
#define CORDIC_ITERATIONS 40

/** Reciprocal of the CORDIC gain after CORDIC_ITERATIONS iterations, in Q1.62 */
#define CORDIC_INV_GAIN_Q62 INT64_C(0x26DD3B6A10D7969A)

/** Half a turn in units of 2^-64 turn */
#define TURN64_HALF UINT64_C(0x8000000000000000)

/** atan(2^-i), in units of 2^-64 turn */
static const uint64_t cordic_atan[CORDIC_ITERATIONS] = {
	UINT64_C(0x2000000000000000), UINT64_C(0x12E4051D9DF30866), UINT64_C(0x09FB385B5EE39E8E),
	UINT64_C(0x051111D41DDD9A1B), UINT64_C(0x028B0D430E589AED), UINT64_C(0x0145D7E159046278),
	UINT64_C(0x00A2F61E5C28262A), UINT64_C(0x00517C5511D442AF), UINT64_C(0x0028BE5346D0C337),
	UINT64_C(0x00145F2EBB30AB38), UINT64_C(0x000A2F980091BA7B), UINT64_C(0x000517CC14A80CB7),
	UINT64_C(0x00028BE60CDFEC62), UINT64_C(0x000145F306C172F2), UINT64_C(0x0000A2F9836AE911),
	UINT64_C(0x0000517CC1B6BA7C), UINT64_C(0x000028BE60DB85FC), UINT64_C(0x0000145F306DC816),
	UINT64_C(0x00000A2F9836E4AE), UINT64_C(0x00000517CC1B726B), UINT64_C(0x0000028BE60DB938),
	UINT64_C(0x00000145F306DC9C), UINT64_C(0x000000A2F9836E4E), UINT64_C(0x000000517CC1B727),
	UINT64_C(0x00000028BE60DB94), UINT64_C(0x000000145F306DCA), UINT64_C(0x0000000A2F9836E5),
	UINT64_C(0x0000000517CC1B72), UINT64_C(0x000000028BE60DB9), UINT64_C(0x0000000145F306DD),
	UINT64_C(0x00000000A2F9836E), UINT64_C(0x00000000517CC1B7), UINT64_C(0x0000000028BE60DC),
	UINT64_C(0x00000000145F306E), UINT64_C(0x000000000A2F9837), UINT64_C(0x000000000517CC1B),
	UINT64_C(0x00000000028BE60E), UINT64_C(0x000000000145F307), UINT64_C(0x0000000000A2F983),
	UINT64_C(0x0000000000517CC2),
};

/*============================================================================*/
/* INTEGER HELPERS                                                            */
/*============================================================================*/

unsigned ag_fixedpoint_clz_u32(uint32_t value) {
	unsigned count = 0;

	if (value == 0U) {
		return 32;
	}
	if ((value & 0xFFFF0000U) == 0U) {
		count += 16;
		value <<= 16;
	}
	if ((value & 0xFF000000U) == 0U) {
		count += 8;
		value <<= 8;
	}
	if ((value & 0xF0000000U) == 0U) {
		count += 4;
		value <<= 4;
	}
	if ((value & 0xC0000000U) == 0U) {
		count += 2;
		value <<= 2;
	}
	if ((value & 0x80000000U) == 0U) {
		count += 1;
	}
	return count;
}

unsigned ag_fixedpoint_clz_u64(uint64_t value) {
	const uint32_t high = (uint32_t)(value >> 32);

	return (high != 0U) ? ag_fixedpoint_clz_u32(high) : (32U + ag_fixedpoint_clz_u32((uint32_t)value));
}

/*============================================================================*/
/* SQUARE ROOT AND RATIO                                                      */
/*============================================================================*/

uint32_t ag_fixedpoint_sqrt_u32(uint32_t value) {
	uint32_t root = 0;
	uint32_t bit;

	if (value == 0U) {
		return 0;
	}
	/* Highest power of four not above the value */
	bit = UINT32_C(1) << ((31U - ag_fixedpoint_clz_u32(value)) & ~1U);
	while (bit != 0U) {
		const uint32_t trial = root + bit;

		root >>= 1;
		if (value >= trial) {
			value -= trial;
			root += bit;
		}
		bit >>= 2;
	}
	return root;
}

uint32_t ag_fixedpoint_sqrt_u64(uint64_t value) {
	const uint32_t top = (uint32_t)(value >> 32);
	unsigned shift;
	uint32_t high;
	uint32_t low;
	uint32_t root_high;
	uint32_t rem_high;
	uint32_t numerator;
	uint32_t quotient;
	uint32_t rem;
	uint32_t root;

	if (top == 0U) {
		return ag_fixedpoint_sqrt_u32((uint32_t)value);
	}

	/* Normalise by an even shift so that the top two bits are not both zero */
	shift = ag_fixedpoint_clz_u32(top) & ~1U;
	value <<= shift;
	high = (uint32_t)(value >> 32);
	low = (uint32_t)value;

	/* Root of the upper half, then one division for the lower 16 bits of the root */
	root_high = ag_fixedpoint_sqrt_u32(high);
	rem_high = high - (root_high * root_high);
	numerator = (rem_high << 15) | (low >> 17);
	quotient = numerator / root_high;
	rem = ((numerator - (quotient * root_high)) << 1) | ((low >> 16) & 1U);
	root = (root_high << 16) + quotient;

	/* The estimate is exact or one too large */
	if ((((uint64_t)rem << 16) | (low & 0xFFFFU)) < ((uint64_t)quotient * quotient)) {
		root -= 1U;
	}
	return root >> (shift >> 1);
}

uint32_t ag_fixedpoint_ratio_uq32(uint64_t num, uint64_t den) {
	const uint32_t den_high = (uint32_t)(den >> 32);

	if (den_high != 0U) {
		const unsigned shift = 32U - ag_fixedpoint_clz_u32(den_high);

		num >>= shift;
		den >>= shift;
	}
	if (num >= den) {
		return UINT32_MAX;
	}
	return (uint32_t)((num << 32) / den);
}

/*============================================================================*/
/* TRIGONOMETRY                                                               */
/*============================================================================*/

void ag_fixedpoint_sincos(ag_fixedpoint_turn64_t angle, int32_t* sin_q30, int32_t* cos_q30) {
	/* Angles in the second and third quadrant are mirrored about the y axis:
	 * the sine is unchanged and the cosine changes sign */
	const bool mirrored = ((angle >> 63) != ((angle >> 62) & 1U));
	int64_t z = (int64_t)(mirrored ? (TURN64_HALF - angle) : angle);
	int64_t x = CORDIC_INV_GAIN_Q62;
	int64_t y = 0;
	unsigned i;

	for (i = 0; i < CORDIC_ITERATIONS; i++) {
		const int64_t dx = y >> i;
		const int64_t dy = x >> i;

		if (z >= 0) {
			x -= dx;
			y += dy;
			z -= (int64_t)cordic_atan[i];
		} else {
			x += dx;
			y -= dy;
			z += (int64_t)cordic_atan[i];
		}
	}

	if (sin_q30 != NULL) {
		*sin_q30 = (int32_t)ag_fixedpoint_shr_round_s64(y, 62 - AG_FIXEDPOINT_SINCOS_FRAC_BITS);
	}
	if (cos_q30 != NULL) {
		const int32_t c = (int32_t)ag_fixedpoint_shr_round_s64(x, 62 - AG_FIXEDPOINT_SINCOS_FRAC_BITS);

		*cos_q30 = mirrored ? -c : c;
	}
}

ag_fixedpoint_turn32_t ag_fixedpoint_atan2(int32_t y, int32_t x) {
	int64_t vx = x;
	int64_t vy = y;
	uint64_t angle = 0;
	uint64_t largest;
	unsigned i;

	if ((x == 0) && (y == 0)) {
		return 0;
	}

	/* Bring the vector into the right half-plane with a half-turn rotation */
	if (vx < 0) {
		vx = -vx;
		vy = -vy;
		angle = TURN64_HALF;
	}

	/* Scale the larger component into [2^59, 2^60): the rest is headroom for
	 * the vector length and the CORDIC gain */
	largest = ag_fixedpoint_abs_s64(vy);
	if ((uint64_t)vx > largest) {
		largest = (uint64_t)vx;
	}
	{
		const int64_t scale = (int64_t)(UINT64_C(1) << (28U + ag_fixedpoint_clz_u32((uint32_t)largest)));

		vx *= scale;
		vy *= scale;
	}

	/* Rotate the vector onto the x axis, accumulating the angle */
	for (i = 0; i < CORDIC_ITERATIONS; i++) {
		const int64_t dx = vy >> i;
		const int64_t dy = vx >> i;

		if (vy >= 0) {
			vx += dx;
			vy -= dy;
			angle += cordic_atan[i];
		} else {
			vx -= dx;
			vy += dy;
			angle -= cordic_atan[i];
		}
	}

	return (ag_fixedpoint_turn32_t)((angle + UINT64_C(0x80000000)) >> 32);
}
