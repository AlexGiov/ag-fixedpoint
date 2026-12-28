/**
 * @file test_ag_fixedpoint_math.c
 * @brief Unit tests for the arithmetic operations of the AG Fixed-Point library
 *
 * Integer results are checked against exact values. Trigonometric results are
 * checked against the C library in long double, with the documented error bound.
 */

#include <cmocka.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "ag_fixedpoint.h"

#define RANDOM_CASES 200000
#define PI_L 3.14159265358979323846264338327950288L

/*============================================================================*/
/* HELPERS                                                                    */
/*============================================================================*/

static uint64_t rng_state;

/* SplitMix64: deterministic, so a failure can be reproduced */
static uint64_t rng_next(void) {
	uint64_t z = (rng_state += UINT64_C(0x9E3779B97F4A7C15));

	z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
	z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
	return z ^ (z >> 31);
}

/* Random value with a random number of significant bits, to cover all magnitudes */
static uint64_t rng_any_width(void) { return rng_next() >> (rng_next() % 64U); }

static int setup(void** state) {
	(void)state;
	rng_state = 1;
	return 0;
}

static const int32_t edge_s32[] = {INT32_MIN, INT32_MIN + 1, -65537, -65536, -65535,		-2,		  -1, 0, 1, 2,
								   65535,	  65536,		 65537,	 46341,	 INT32_MAX - 1, INT32_MAX};
#define EDGE_S32_COUNT (sizeof(edge_s32) / sizeof(edge_s32[0]))

/*============================================================================*/
/* MULTIPLICATION                                                             */
/*============================================================================*/

static void test_mul_split_matches_exact_product(void** state) {
	(void)state;

	for (size_t i = 0; i < EDGE_S32_COUNT; i++) {
		for (size_t j = 0; j < EDGE_S32_COUNT; j++) {
			const int32_t a = edge_s32[i];
			const int32_t b = edge_s32[j];

			assert_true(ag_fixedpoint_mul_s32_split(a, b) == (int64_t)a * b);
			assert_true(ag_fixedpoint_mul_u32_split((uint32_t)a, (uint32_t)b) == (uint64_t)(uint32_t)a * (uint32_t)b);
		}
	}
	for (int n = 0; n < RANDOM_CASES; n++) {
		const uint64_t r = rng_next();
		const int32_t a = (int32_t)(uint32_t)r;
		const int32_t b = (int32_t)(uint32_t)(r >> 32);

		assert_true(ag_fixedpoint_mul_s32_split(a, b) == (int64_t)a * b);
		assert_true(ag_fixedpoint_mul_u32_split((uint32_t)a, (uint32_t)b) == (uint64_t)(uint32_t)a * (uint32_t)b);
	}
}

static void test_mul_configured_implementation(void** state) {
	(void)state;

	assert_true(ag_fixedpoint_mul_s32(INT32_MIN, INT32_MIN) == INT64_C(0x4000000000000000));
	assert_true(ag_fixedpoint_mul_s32(INT32_MIN, INT32_MAX) == -INT64_C(0x3FFFFFFF80000000));
	assert_true(ag_fixedpoint_mul_s32(-3, 7) == -21);
	assert_true(ag_fixedpoint_mul_u32(UINT32_MAX, UINT32_MAX) == UINT64_C(0xFFFFFFFE00000001));
}

static void test_shr_round(void** state) {
	(void)state;

	assert_true(ag_fixedpoint_shr_round_s64(5, 0) == 5);
	assert_true(ag_fixedpoint_shr_round_s64(5, 1) == 3);   /* 2.5 -> 3 */
	assert_true(ag_fixedpoint_shr_round_s64(-5, 1) == -2); /* -2.5 -> -2 */
	assert_true(ag_fixedpoint_shr_round_s64(-7, 2) == -2); /* -1.75 -> -2 */
	assert_true(ag_fixedpoint_shr_round_s64(7, 2) == 2);   /* 1.75 -> 2 */
	assert_true(ag_fixedpoint_shr_round_s64(-1, 4) == 0);
	assert_true(ag_fixedpoint_shr_round_s64(INT64_C(0x4000000000000000), 62) == 1);
}

static void test_mul_scaled(void** state) {
	(void)state;

	/* 1.5 * 2.25 in Q3.28 */
	const int32_t a = INT32_C(3) << 27;
	const int32_t b = INT32_C(9) << 26;

	assert_true(ag_fixedpoint_mul_s32_round(a, b, 28) == (INT64_C(27) << 25));
	assert_true(ag_fixedpoint_mul_s32_floor(a, b, 28) == (INT64_C(27) << 25));

	/* Rounding and flooring differ on the dropped half */
	assert_true(ag_fixedpoint_mul_s32_round(3, 1, 1) == 2);
	assert_true(ag_fixedpoint_mul_s32_floor(3, 1, 1) == 1);
	assert_true(ag_fixedpoint_mul_s32_round(-3, 1, 1) == -1);
	assert_true(ag_fixedpoint_mul_s32_floor(-3, 1, 1) == -2);

	/* Extremes do not overflow */
	assert_true(ag_fixedpoint_mul_s32_round(INT32_MIN, INT32_MIN, 62) == 1);
	assert_true(ag_fixedpoint_mul_s32_round(INT32_MIN, INT32_MAX, 31) == -INT64_C(2147483647));
	assert_true(ag_fixedpoint_mul_s32_floor(INT32_MIN, INT32_MIN, 63) == 0);
	assert_true(ag_fixedpoint_mul_s32_round(INT32_MAX, INT32_MAX, 0) == INT64_C(0x3FFFFFFF00000001));
}

/*============================================================================*/
/* INTEGER HELPERS                                                            */
/*============================================================================*/

static void test_saturation_and_abs(void** state) {
	(void)state;

	assert_int_equal(ag_fixedpoint_sat_s32(0), 0);
	assert_int_equal(ag_fixedpoint_sat_s32(INT32_MAX), INT32_MAX);
	assert_int_equal(ag_fixedpoint_sat_s32((int64_t)INT32_MAX + 1), INT32_MAX);
	assert_int_equal(ag_fixedpoint_sat_s32(INT64_MAX), INT32_MAX);
	assert_int_equal(ag_fixedpoint_sat_s32(INT32_MIN), INT32_MIN);
	assert_int_equal(ag_fixedpoint_sat_s32((int64_t)INT32_MIN - 1), INT32_MIN);
	assert_int_equal(ag_fixedpoint_sat_s32(INT64_MIN), INT32_MIN);

	assert_true(ag_fixedpoint_abs_s64(0) == 0);
	assert_true(ag_fixedpoint_abs_s64(-5) == 5);
	assert_true(ag_fixedpoint_abs_s64(INT64_MAX) == UINT64_C(0x7FFFFFFFFFFFFFFF));
	assert_true(ag_fixedpoint_abs_s64(INT64_MIN) == UINT64_C(0x8000000000000000));
}

static void test_count_leading_zeros(void** state) {
	(void)state;

	assert_int_equal(ag_fixedpoint_clz_u32(0), 32);
	assert_int_equal(ag_fixedpoint_clz_u64(0), 64);
	for (unsigned bit = 0; bit < 32; bit++) {
		assert_int_equal(ag_fixedpoint_clz_u32(UINT32_C(1) << bit), 31U - bit);
		assert_int_equal(ag_fixedpoint_clz_u32(UINT32_MAX >> (31U - bit)), 31U - bit);
	}
	for (unsigned bit = 0; bit < 64; bit++) {
		assert_int_equal(ag_fixedpoint_clz_u64(UINT64_C(1) << bit), 63U - bit);
		assert_int_equal(ag_fixedpoint_clz_u64(UINT64_MAX >> (63U - bit)), 63U - bit);
	}
}

/*============================================================================*/
/* SQUARE ROOT                                                                */
/*============================================================================*/

/* True when root == floor(sqrt(value)), without overflowing on (root + 1)^2 */
static int is_floor_sqrt(uint64_t value, uint32_t root) {
	const uint64_t square = (uint64_t)root * root;

	return (square <= value) && ((value - square) <= (2U * (uint64_t)root));
}

static void test_sqrt_u32(void** state) {
	(void)state;

	assert_int_equal(ag_fixedpoint_sqrt_u32(0), 0);
	assert_int_equal(ag_fixedpoint_sqrt_u32(UINT32_MAX), 65535);

	/* Every perfect square and its two neighbours */
	for (uint32_t root = 1; root <= 65535U; root++) {
		const uint32_t square = root * root;

		assert_int_equal(ag_fixedpoint_sqrt_u32(square - 1U), root - 1U);
		assert_int_equal(ag_fixedpoint_sqrt_u32(square), root);
		assert_int_equal(ag_fixedpoint_sqrt_u32(square + 1U), root);
	}
}

static void test_sqrt_u64(void** state) {
	(void)state;

	static const uint64_t edges[] = {0,
									 1,
									 2,
									 3,
									 4,
									 UINT64_C(0xFFFFFFFF),
									 UINT64_C(0x100000000),
									 UINT64_C(0x100000001),
									 UINT64_C(0x3FFFFFFFFFFFFFFF),
									 UINT64_C(0x4000000000000000),
									 UINT64_C(0x7FFFFFFFFFFFFFFF),
									 UINT64_C(0x8000000000000000),
									 UINT64_C(0xFFFFFFFE00000000),
									 UINT64_C(0xFFFFFFFE00000001),
									 UINT64_C(0xFFFFFFFE00000002),
									 UINT64_MAX};

	for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); i++) {
		assert_true(is_floor_sqrt(edges[i], ag_fixedpoint_sqrt_u64(edges[i])));
	}
	assert_true(ag_fixedpoint_sqrt_u64(UINT64_MAX) == UINT32_MAX);
	assert_true(ag_fixedpoint_sqrt_u64(UINT64_C(0xFFFFFFFE00000001)) == UINT32_MAX);
	assert_true(ag_fixedpoint_sqrt_u64(UINT64_C(0xFFFFFFFE00000000)) == UINT32_MAX - 1U);

	for (int n = 0; n < RANDOM_CASES; n++) {
		const uint64_t value = rng_any_width();
		const uint64_t root = rng_next() >> (32U + (rng_next() % 32U));
		const uint64_t square = root * root;

		assert_true(is_floor_sqrt(value, ag_fixedpoint_sqrt_u64(value)));

		/* Perfect squares and their neighbours are where an off-by-one would show */
		assert_true(ag_fixedpoint_sqrt_u64(square) == root);
		if (root > 0U) {
			assert_true(ag_fixedpoint_sqrt_u64(square + 1U) == root);
			assert_true(ag_fixedpoint_sqrt_u64(square - 1U) == root - 1U);
		}
	}
}

/*============================================================================*/
/* RATIO                                                                      */
/*============================================================================*/

static void test_ratio_special_values(void** state) {
	(void)state;

	assert_true(ag_fixedpoint_ratio_uq32(0, 1) == 0);
	assert_true(ag_fixedpoint_ratio_uq32(0, UINT64_MAX) == 0);
	assert_true(ag_fixedpoint_ratio_uq32(1, 2) == UINT32_C(0x80000000));
	assert_true(ag_fixedpoint_ratio_uq32(1, 4) == UINT32_C(0x40000000));
	assert_true(ag_fixedpoint_ratio_uq32(3, 4) == UINT32_C(0xC0000000));
	assert_true(ag_fixedpoint_ratio_uq32(1, 3) == UINT32_C(0x55555555));
	assert_true(ag_fixedpoint_ratio_uq32(UINT64_C(1) << 62, UINT64_C(1) << 63) == UINT32_C(0x80000000));

	/* One or more saturates, and so does a zero denominator */
	assert_true(ag_fixedpoint_ratio_uq32(5, 5) == UINT32_MAX);
	assert_true(ag_fixedpoint_ratio_uq32(6, 5) == UINT32_MAX);
	assert_true(ag_fixedpoint_ratio_uq32(0, 0) == UINT32_MAX);
	assert_true(ag_fixedpoint_ratio_uq32(1, 0) == UINT32_MAX);
	assert_true(ag_fixedpoint_ratio_uq32(UINT64_MAX - 1U, UINT64_MAX) == UINT32_MAX);
}

static void test_ratio_exact_for_small_denominators(void** state) {
	(void)state;

	for (int n = 0; n < RANDOM_CASES; n++) {
		const uint64_t den = (rng_any_width() % UINT32_MAX) + 1U;
		const uint64_t num = rng_next() % den;
		const uint64_t q = ag_fixedpoint_ratio_uq32(num, den);

		/* q = floor(num * 2^32 / den), and num * 2^32 fits in 64 bits here */
		assert_true((q * den) <= (num << 32));
		assert_true(((num << 32) - (q * den)) < den);
	}
}

static void test_ratio_error_bound_for_large_denominators(void** state) {
	(void)state;

	long double worst = 0.0L;

	for (int n = 0; n < RANDOM_CASES; n++) {
		const uint64_t den = rng_any_width() | UINT64_C(0x100000000);
		const uint64_t num = rng_next() % den;
		const long double exact = ((long double)num / (long double)den) * 4294967296.0L;
		const long double error = fabsl((long double)ag_fixedpoint_ratio_uq32(num, den) - exact);

		if (error > worst) {
			worst = error;
		}
	}
	assert_true(worst <= 4.0L);
}

/*============================================================================*/
/* TRIGONOMETRY                                                               */
/*============================================================================*/

static void test_sincos_cardinal_angles(void** state) {
	(void)state;

	static const struct {
		uint64_t angle;
		int32_t sine;
		int32_t cosine;
	} cases[] = {
		{UINT64_C(0x0000000000000000), 0, AG_FIXEDPOINT_SINCOS_ONE},
		{UINT64_C(0x4000000000000000), AG_FIXEDPOINT_SINCOS_ONE, 0},
		{UINT64_C(0x8000000000000000), 0, -AG_FIXEDPOINT_SINCOS_ONE},
		{UINT64_C(0xC000000000000000), -AG_FIXEDPOINT_SINCOS_ONE, 0},
		{UINT64_C(0x1555555555555555), INT32_C(1) << 29, 929887697}, /* 30 degrees */
		{UINT64_C(0x2000000000000000), 759250125, 759250125},		 /* 45 degrees */
		{UINT64_C(0xE000000000000000), -759250125, 759250125},		 /* -45 degrees */
		{UINT64_C(0x6000000000000000), 759250125, -759250125},		 /* 135 degrees */
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		int32_t s = 0;
		int32_t c = 0;

		ag_fixedpoint_sincos(cases[i].angle, &s, &c);
		assert_int_equal(s, cases[i].sine);
		assert_int_equal(c, cases[i].cosine);
	}
}

static void test_sincos_accepts_null_outputs(void** state) {
	(void)state;

	int32_t s = 0;
	int32_t c = 0;

	ag_fixedpoint_sincos(UINT64_C(0x1555555555555555), &s, NULL);
	ag_fixedpoint_sincos(UINT64_C(0x1555555555555555), NULL, &c);
	ag_fixedpoint_sincos(UINT64_C(0x1555555555555555), NULL, NULL);
	assert_int_equal(s, INT32_C(1) << 29);
	assert_int_equal(c, 929887697);
}

static void test_sincos_error_bound(void** state) {
	(void)state;

	const long double unit = 2.0L * PI_L / 18446744073709551616.0L;
	long double worst = 0.0L;

	for (int n = 0; n < RANDOM_CASES; n++) {
		/* Half of the cases close to a quadrant boundary, where the mirroring happens */
		const uint64_t angle =
			((n & 1) != 0) ? rng_next() : ((rng_next() & UINT64_C(0xC000000000000000)) + (rng_next() >> 40) - 8388608U);
		const long double radians = (long double)angle * unit;
		int32_t s = 0;
		int32_t c = 0;
		long double error;

		ag_fixedpoint_sincos(angle, &s, &c);
		assert_true((s >= -AG_FIXEDPOINT_SINCOS_ONE) && (s <= AG_FIXEDPOINT_SINCOS_ONE));
		assert_true((c >= -AG_FIXEDPOINT_SINCOS_ONE) && (c <= AG_FIXEDPOINT_SINCOS_ONE));

		error = fabsl((long double)s - sinl(radians) * (long double)AG_FIXEDPOINT_SINCOS_ONE);
		if (error > worst) {
			worst = error;
		}
		error = fabsl((long double)c - cosl(radians) * (long double)AG_FIXEDPOINT_SINCOS_ONE);
		if (error > worst) {
			worst = error;
		}
	}
	assert_true(worst <= 1.0L);
}

static void test_atan2_axes_and_diagonals(void** state) {
	(void)state;

	assert_true(ag_fixedpoint_atan2(0, 0) == 0);
	assert_true(ag_fixedpoint_atan2(0, 1) == 0);
	assert_true(ag_fixedpoint_atan2(0, INT32_MAX) == 0);
	assert_true(ag_fixedpoint_atan2(1, 0) == UINT32_C(0x40000000));
	assert_true(ag_fixedpoint_atan2(INT32_MAX, 0) == UINT32_C(0x40000000));
	assert_true(ag_fixedpoint_atan2(0, -1) == UINT32_C(0x80000000));
	assert_true(ag_fixedpoint_atan2(0, INT32_MIN) == UINT32_C(0x80000000));
	assert_true(ag_fixedpoint_atan2(-1, 0) == UINT32_C(0xC0000000));
	assert_true(ag_fixedpoint_atan2(INT32_MIN, 0) == UINT32_C(0xC0000000));

	assert_true(ag_fixedpoint_atan2(1, 1) == UINT32_C(0x20000000));
	assert_true(ag_fixedpoint_atan2(1000000, -1000000) == UINT32_C(0x60000000));
	assert_true(ag_fixedpoint_atan2(INT32_MIN, INT32_MIN) == UINT32_C(0xA0000000));
	assert_true(ag_fixedpoint_atan2(-7, 7) == UINT32_C(0xE0000000));
}

static void test_atan2_error_bound(void** state) {
	(void)state;

	long double worst = 0.0L;

	for (int n = 0; n < RANDOM_CASES; n++) {
		/* Components of independent magnitude, down to a single bit */
		const int32_t y = (int32_t)(uint32_t)rng_next() >> (rng_next() % 31U);
		const int32_t x = (int32_t)(uint32_t)rng_next() >> (rng_next() % 31U);
		long double exact;
		long double error;

		if ((x == 0) && (y == 0)) {
			continue;
		}
		exact = atan2l((long double)y, (long double)x) / (2.0L * PI_L) * 4294967296.0L;
		if (exact < 0.0L) {
			exact += 4294967296.0L;
		}
		error = fabsl((long double)ag_fixedpoint_atan2(y, x) - exact);
		if (error > 2147483648.0L) {
			error = 4294967296.0L - error; /* results on either side of the wrap at 0 */
		}
		if (error > worst) {
			worst = error;
		}
	}
	assert_true(worst <= 1.0L);
}

/*============================================================================*/
/* MAIN TEST RUNNER                                                           */
/*============================================================================*/

int main(void) {
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup(test_mul_split_matches_exact_product, setup),
		cmocka_unit_test(test_mul_configured_implementation),
		cmocka_unit_test(test_shr_round),
		cmocka_unit_test(test_mul_scaled),
		cmocka_unit_test(test_saturation_and_abs),
		cmocka_unit_test(test_count_leading_zeros),
		cmocka_unit_test(test_sqrt_u32),
		cmocka_unit_test_setup(test_sqrt_u64, setup),
		cmocka_unit_test(test_ratio_special_values),
		cmocka_unit_test_setup(test_ratio_exact_for_small_denominators, setup),
		cmocka_unit_test_setup(test_ratio_error_bound_for_large_denominators, setup),
		cmocka_unit_test(test_sincos_cardinal_angles),
		cmocka_unit_test(test_sincos_accepts_null_outputs),
		cmocka_unit_test_setup(test_sincos_error_bound, setup),
		cmocka_unit_test(test_atan2_axes_and_diagonals),
		cmocka_unit_test_setup(test_atan2_error_bound, setup),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
