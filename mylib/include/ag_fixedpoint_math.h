/**
 * @file ag_fixedpoint_math.h
 * @brief AG Fixed-Point Arithmetic Library - Arithmetic operations
 *
 * Integer-only building blocks for fixed-point calculations: widening
 * multiplication, scaled products with explicit rounding, integer square root,
 * ratio of two 64-bit values, sine, cosine and arctangent.
 *
 * The functions work on plain integers: the caller chooses the Q format and
 * passes the number of fractional bits where it matters. For two values in the
 * same `Qm.n` format, for example, the product in that format is
 * `ag_fixedpoint_mul_s32_round(a, b, n)`.
 *
 * No function uses floating point, and results are identical on every platform.
 *
 * @note Included by ag_fixedpoint.h: applications do not need to include it directly.
 */

#ifndef AG_FIXEDPOINT_MATH_H
#define AG_FIXEDPOINT_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*/
/* INCLUDES                                                                   */
/*============================================================================*/

#include <stdint.h>

#include "ag_fixedpoint_config.h"

/* Configuration files written before this option existed do not define it */
#ifndef AG_FIXEDPOINT_ENABLE_SPLIT_MUL
#define AG_FIXEDPOINT_ENABLE_SPLIT_MUL 0
#endif

/*============================================================================*/
/* ANGLE TYPES                                                                */
/*============================================================================*/

/**
 * @defgroup AG_FIXEDPOINT_ANGLE Binary angles
 * @brief Angles as a fraction of a turn
 *
 * A binary angle stores the fraction of a full turn in an unsigned integer, so
 * that the integer overflow coincides with the wrap at 360 degrees: sums and
 * differences need no range check.
 * @{
 */

/**
 * @brief Angle with 2^32 units per turn
 *
 * - Resolution: 360 / 2^32 degrees (about 8.4e-8 degrees)
 * - 0x40000000 is a quarter turn (90 degrees), 0x80000000 is half a turn
 */
typedef uint32_t ag_fixedpoint_turn32_t;

/**
 * @brief Angle with 2^64 units per turn
 *
 * - Resolution: 360 / 2^64 degrees
 * - 0x4000000000000000 is a quarter turn (90 degrees)
 */
typedef uint64_t ag_fixedpoint_turn64_t;

/** @} */ /* end of AG_FIXEDPOINT_ANGLE */

/*============================================================================*/
/* WIDENING MULTIPLICATION                                                    */
/*============================================================================*/

/**
 * @defgroup AG_FIXEDPOINT_MUL Multiplication
 * @brief 32 x 32 -> 64 bit products, plain and scaled
 * @{
 */

/**
 * @brief Unsigned 32 x 32 -> 64 bit product from 16-bit partial products
 *
 * Uses only 32-bit multiplications, additions and shifts. Meant for cores
 * without a long multiply instruction (for example Cortex-M0), where the
 * compiler otherwise calls a generic 64 x 64 bit helper.
 *
 * @param[in] a First factor
 * @param[in] b Second factor
 * @return Exact product
 *
 * @see AG_FIXEDPOINT_ENABLE_SPLIT_MUL
 */
static inline uint64_t ag_fixedpoint_mul_u32_split(uint32_t a, uint32_t b) {
	const uint32_t al = a & 0xFFFFU;
	const uint32_t ah = a >> 16;
	const uint32_t bl = b & 0xFFFFU;
	const uint32_t bh = b >> 16;
	const uint32_t ll = al * bl;
	const uint32_t lh = al * bh;
	const uint32_t hl = ah * bl;
	const uint32_t mid = (ll >> 16) + (lh & 0xFFFFU) + (hl & 0xFFFFU);
	const uint32_t lo = (ll & 0xFFFFU) | (mid << 16);
	const uint32_t hi = (ah * bh) + (lh >> 16) + (hl >> 16) + (mid >> 16);

	return ((uint64_t)hi << 32) | lo;
}

/**
 * @brief Signed 32 x 32 -> 64 bit product from 16-bit partial products
 *
 * @param[in] a First factor
 * @param[in] b Second factor
 * @return Exact product
 *
 * @see ag_fixedpoint_mul_u32_split
 */
static inline int64_t ag_fixedpoint_mul_s32_split(int32_t a, int32_t b) {
	const uint32_t ua = (uint32_t)a;
	const uint32_t ub = (uint32_t)b;
	uint64_t p = ag_fixedpoint_mul_u32_split(ua, ub);

	/* Each negative factor was read as its value plus 2^32 */
	if (a < 0) {
		p -= (uint64_t)ub << 32;
	}
	if (b < 0) {
		p -= (uint64_t)ua << 32;
	}
	return (int64_t)p;
}

/**
 * @brief Unsigned 32 x 32 -> 64 bit product
 *
 * @param[in] a First factor
 * @param[in] b Second factor
 * @return Exact product
 */
static inline uint64_t ag_fixedpoint_mul_u32(uint32_t a, uint32_t b) {
#if AG_FIXEDPOINT_ENABLE_SPLIT_MUL
	return ag_fixedpoint_mul_u32_split(a, b);
#else
	return (uint64_t)a * b;
#endif
}

/**
 * @brief Signed 32 x 32 -> 64 bit product
 *
 * @param[in] a First factor
 * @param[in] b Second factor
 * @return Exact product (it always fits)
 */
static inline int64_t ag_fixedpoint_mul_s32(int32_t a, int32_t b) {
#if AG_FIXEDPOINT_ENABLE_SPLIT_MUL
	return ag_fixedpoint_mul_s32_split(a, b);
#else
	return (int64_t)a * b;
#endif
}

/**
 * @brief Divide by a power of two, rounding to the nearest integer
 *
 * Ties are rounded toward positive infinity: 2.5 becomes 3, -2.5 becomes -2.
 *
 * @param[in] value Value to scale; must not exceed INT64_MAX - 2^(shift-1)
 * @param[in] shift Number of bits, 0 to 62
 * @return value / 2^shift, rounded
 */
static inline int64_t ag_fixedpoint_shr_round_s64(int64_t value, unsigned shift) {
	if (shift == 0U) {
		return value;
	}
	return (value + (int64_t)(UINT64_C(1) << (shift - 1U))) >> shift;
}

/**
 * @brief Scaled signed product, rounded down
 *
 * @param[in] a First factor
 * @param[in] b Second factor
 * @param[in] shift Number of bits to drop, 0 to 63
 * @return floor(a * b / 2^shift)
 */
static inline int64_t ag_fixedpoint_mul_s32_floor(int32_t a, int32_t b, unsigned shift) {
	return ag_fixedpoint_mul_s32(a, b) >> shift;
}

/**
 * @brief Scaled signed product, rounded to the nearest integer
 *
 * This is the fixed-point multiplication: with `a` in `Qx.m` and `b` in `Qy.n`,
 * `shift = n` gives the product in `Qx.m`.
 *
 * @param[in] a First factor
 * @param[in] b Second factor
 * @param[in] shift Number of bits to drop, 0 to 62
 * @return a * b / 2^shift, rounded as in ag_fixedpoint_shr_round_s64()
 */
static inline int64_t ag_fixedpoint_mul_s32_round(int32_t a, int32_t b, unsigned shift) {
	return ag_fixedpoint_shr_round_s64(ag_fixedpoint_mul_s32(a, b), shift);
}

/** @} */ /* end of AG_FIXEDPOINT_MUL */

/*============================================================================*/
/* INTEGER HELPERS                                                            */
/*============================================================================*/

/**
 * @defgroup AG_FIXEDPOINT_INT Integer helpers
 * @brief Saturation, absolute value, leading zeros
 * @{
 */

/**
 * @brief Clamp a 64-bit value to the int32_t range
 *
 * @param[in] value Value to clamp
 * @return value limited to [INT32_MIN, INT32_MAX]
 */
static inline int32_t ag_fixedpoint_sat_s32(int64_t value) {
	if (value > INT32_MAX) {
		return INT32_MAX;
	}
	if (value < INT32_MIN) {
		return INT32_MIN;
	}
	return (int32_t)value;
}

/**
 * @brief Absolute value of a 64-bit value, as unsigned
 *
 * @param[in] value Any value, INT64_MIN included
 * @return |value|
 */
static inline uint64_t ag_fixedpoint_abs_s64(int64_t value) {
	return (value < 0) ? (UINT64_C(0) - (uint64_t)value) : (uint64_t)value;
}

/**
 * @brief Count the leading zero bits of a 32-bit value
 *
 * @param[in] value Value to examine
 * @return Number of zero bits above the most significant one; 32 for 0
 */
unsigned ag_fixedpoint_clz_u32(uint32_t value);

/**
 * @brief Count the leading zero bits of a 64-bit value
 *
 * @param[in] value Value to examine
 * @return Number of zero bits above the most significant one; 64 for 0
 */
unsigned ag_fixedpoint_clz_u64(uint64_t value);

/** @} */ /* end of AG_FIXEDPOINT_INT */

/*============================================================================*/
/* SQUARE ROOT AND RATIO                                                      */
/*============================================================================*/

/**
 * @defgroup AG_FIXEDPOINT_SQRT Square root and ratio
 * @brief Integer square root and ratio of two 64-bit values
 * @{
 */

/**
 * @brief Integer square root of a 32-bit value
 *
 * @param[in] value Radicand
 * @return floor(sqrt(value)), at most 65535
 */
uint32_t ag_fixedpoint_sqrt_u32(uint32_t value);

/**
 * @brief Integer square root of a 64-bit value
 *
 * Takes the root of the upper 32 bits and completes it with one 32-bit
 * division, which is faster than producing one result bit per iteration.
 *
 * @param[in] value Radicand
 * @return floor(sqrt(value))
 *
 * @note For a value with `2n` fractional bits the result has `n` fractional bits.
 */
uint32_t ag_fixedpoint_sqrt_u64(uint64_t value);

/**
 * @brief Ratio of two 64-bit values as a fraction with 32 fractional bits
 *
 * @param[in] num Numerator
 * @param[in] den Denominator
 * @return num / den in UQ0.32, rounded down; UINT32_MAX when num >= den, which
 *         includes den == 0
 *
 * @note Exact when den < 2^32. For larger denominators both values are first
 *       reduced to 32 significant bits, and the result is within 4 units
 *       (2^-30) of the exact ratio.
 */
uint32_t ag_fixedpoint_ratio_uq32(uint64_t num, uint64_t den);

/** @} */ /* end of AG_FIXEDPOINT_SQRT */

/*============================================================================*/
/* TRIGONOMETRY                                                               */
/*============================================================================*/

/**
 * @defgroup AG_FIXEDPOINT_TRIG Trigonometry
 * @brief Sine, cosine and arctangent without floating point
 *
 * Both functions use CORDIC with 64-bit accumulators: 40 iterations of
 * additions and shifts, no multiplication and no division. They are meant for
 * set-up calculations rather than inner loops.
 * @{
 */

/** Number of fractional bits of the results of ag_fixedpoint_sincos() */
#define AG_FIXEDPOINT_SINCOS_FRAC_BITS 30

/** Value 1.0 in the format of the results of ag_fixedpoint_sincos() */
#define AG_FIXEDPOINT_SINCOS_ONE (INT32_C(1) << AG_FIXEDPOINT_SINCOS_FRAC_BITS)

/**
 * @brief Sine and cosine of an angle
 *
 * @param[in] angle Angle, 2^64 units per turn
 * @param[out] sin_q30 Sine in Q1.30, from -2^30 to +2^30; may be NULL
 * @param[out] cos_q30 Cosine in Q1.30, from -2^30 to +2^30; may be NULL
 *
 * @note Maximum error: 1 unit of Q1.30 (about 9.3e-10).
 */
void ag_fixedpoint_sincos(ag_fixedpoint_turn64_t angle, int32_t* sin_q30, int32_t* cos_q30);

/**
 * @brief Angle of the vector (x, y), counter-clockwise from the positive x axis
 *
 * @param[in] y Component along the y axis, any scale
 * @param[in] x Component along the x axis, same scale as y
 * @return Angle, 2^32 units per turn; 0 when both components are 0
 *
 * @note Maximum error: 1 unit of the result (about 8.4e-8 degrees).
 */
ag_fixedpoint_turn32_t ag_fixedpoint_atan2(int32_t y, int32_t x);

/** @} */ /* end of AG_FIXEDPOINT_TRIG */

#ifdef __cplusplus
}
#endif

#endif /* AG_FIXEDPOINT_MATH_H */
