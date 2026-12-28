# ag-fixedpoint

A small fixed-point arithmetic library for C, using standard Q-format names
such as `Qm.n` and `UQm.n`. It provides fixed-width integer types, integer and
floating-point conversions, compile-time constants, and basic arithmetic
operations for embedded systems.

## Supported formats

| Format | Storage | Range |
|---|---:|---:|
| `UQ12.4` | `uint16_t` | 0 to 4095.9375 |
| `UQ10.6` | `uint16_t` | 0 to 1023.984375 |
| `UQ6.10` | `uint16_t` | 0 to 63.9990234375 |
| `UQ4.12` | `uint16_t` | 0 to 15.999755859375 |
| `Q4.11` | `int16_t` | -16 to 15.99951171875 |
| `Q3.12` | `int16_t` | -8 to 7.999755859375 |
| `Q3.28` | `int32_t` | -8 to 7.99999999627471 |
| `Q8.23` | `int32_t` | -256 to 255.999999880791 |
| `Q25.6` | `int32_t` | -33554432 to 33554431.984375 |
| `UQ16.0`, `Q15.0`, `UQ8.0`, `Q7.0`, `UQ32.0`, `Q31.0` | Integer widths | Integer-only Q formats |

In `Qm.n` the sign bit is not counted in `m`: `Q8.23` is 1 sign bit, 8 integer bits and 23
fractional bits, 32 bits in total. `UQm.n` has no sign bit.

Each format is represented by an aliased fixed-width C integer type, for example
`ag_fixedpoint_uq12_4_t` or `ag_fixedpoint_q4_11_t`.

## Quick example

```c
#include "ag_fixedpoint.h"

ag_fixedpoint_q4_11_t temperature =
    AG_FIXEDPOINT_Q4_11_CONST(12, 5000); /* 12.5 */

ag_fixedpoint_q4_11_t offset =
    ag_fixedpoint_q4_11_from_int(-2);

/* Values in the same format use normal integer arithmetic. */
ag_fixedpoint_q4_11_t result = temperature + offset;

int32_t whole = ag_fixedpoint_q4_11_to_int(result);
```

For a format `Qm.n` or `UQm.n`, the raw integer stores the value multiplied by
`2^n`. Use the conversion functions instead of treating the value as an ordinary
decimal value.

## Conversions

Integer conversions are available for every format:

```c
ag_fixedpoint_uq12_4_t value =
    ag_fixedpoint_uq12_4_from_int(25);

int32_t integer = ag_fixedpoint_uq12_4_to_int(value);
```

Optional floating-point conversions are also provided:

```c
ag_fixedpoint_uq12_4_t value =
    ag_fixedpoint_uq12_4_from_float(25.5f);

ag_fixedpoint_float_t decimal =
    ag_fixedpoint_uq12_4_to_float(value);
```

Floating-point support is controlled by
`AG_FIXEDPOINT_ENABLE_FLOAT`. Disable it for targets without an FPU to avoid
floating-point code and reduce size.

## Arithmetic

Addition and subtraction of values in the same format are the normal C operators. The other
operations are functions on plain integers: the caller chooses the Q format and passes the number
of fractional bits where it matters. None of them uses floating point, and the results are
identical on every platform.

```c
/* Product of two Q3.28 values, in Q3.28 */
ag_fixedpoint_q3_28_t product =
    (ag_fixedpoint_q3_28_t)ag_fixedpoint_mul_s32_round(a, b, 28);

/* Length of a vector: with 4 fractional bits in the components, 4 in the result */
uint32_t length = ag_fixedpoint_sqrt_u64(
    (uint64_t)ag_fixedpoint_mul_s32(x, x) + (uint64_t)ag_fixedpoint_mul_s32(y, y));

/* Sine and cosine of 30 degrees (1/12 of a turn), in Q1.30 */
int32_t sine, cosine;
ag_fixedpoint_sincos(UINT64_MAX / 12, &sine, &cosine);
```

| Function | Result |
|---|---|
| `ag_fixedpoint_mul_s32`, `ag_fixedpoint_mul_u32` | Exact 32 x 32 -> 64 bit product |
| `ag_fixedpoint_mul_s32_round`, `ag_fixedpoint_mul_s32_floor` | Product divided by `2^shift`, rounded to nearest or down |
| `ag_fixedpoint_shr_round_s64` | 64-bit value divided by `2^shift`, rounded to nearest |
| `ag_fixedpoint_sat_s32`, `ag_fixedpoint_abs_s64` | Clamp to `int32_t`; absolute value as unsigned |
| `ag_fixedpoint_clz_u32`, `ag_fixedpoint_clz_u64` | Number of leading zero bits |
| `ag_fixedpoint_sqrt_u32`, `ag_fixedpoint_sqrt_u64` | Integer square root, rounded down |
| `ag_fixedpoint_ratio_uq32` | Ratio of two `uint64_t` in UQ0.32, saturated at 1 |
| `ag_fixedpoint_sincos` | Sine and cosine in Q1.30, error up to 1 unit (9.3e-10) |
| `ag_fixedpoint_atan2` | Angle of a vector, error up to 1 unit (8.4e-8 degrees) |

Angles are fractions of a turn: `ag_fixedpoint_turn32_t` has 2^32 units per turn and
`ag_fixedpoint_turn64_t` has 2^64, so they wrap at 360 degrees with the integer overflow.

The caller is responsible for overflow: products are returned in 64 bits and
`ag_fixedpoint_sat_s32` clamps them where needed. The full description of each function is in
`mylib/include/ag_fixedpoint_math.h`, which `ag_fixedpoint.h` includes.

### Cores without a long multiply instruction

On a Cortex-M0 the compiler computes a 32 x 32 -> 64 bit product with a generic 64-bit helper.
With `AG_FIXEDPOINT_ENABLE_SPLIT_MUL` set to 1 the library builds it from four 32-bit
multiplications instead. Cycles per call, modelled from the Arm manuals with the Arm GNU
toolchain 14.3 at `-O2` (not measured on silicon):

| Operation | Cortex-M0, compiler | Cortex-M0, split | Cortex-M3, compiler | Cortex-M3, split |
|---|---:|---:|---:|---:|
| Signed product | 76 | 60 | 7 | 35 |
| Unsigned product | 76 | 41 | 7 | 22 |
| Sum of two squares of scaled products (7 products) | 600 | 418 | 93 | 220 |

Enable it only on cores without a long multiply: on the others it is slower.

For reference, on the same model: `ag_fixedpoint_sqrt_u64` takes about 340 cycles on a Cortex-M0
and 190 on a Cortex-M3, `ag_fixedpoint_ratio_uq32` 760 and 150, `ag_fixedpoint_atan2` 3 500 and
1 600, `ag_fixedpoint_sincos` 3 900 and 1 900.

## Configuration

Copy `mylib/config/ag_fixedpoint_config.h.template` to an application-specific
configuration directory and set:

- `AG_FIXEDPOINT_ENABLE_FLOAT`
- `AG_FIXEDPOINT_ENABLE_SATURATION`
- `AG_FIXEDPOINT_ROUNDING_MODE`
- `AG_FIXEDPOINT_FLOAT_TYPE`
- `AG_FIXEDPOINT_ENABLE_SPLIT_MUL`

The arithmetic functions state their rounding in their name and do not depend on
`AG_FIXEDPOINT_ROUNDING_MODE` or `AG_FIXEDPOINT_ENABLE_SATURATION`.

The library does not require floating-point support for integer conversions,
fixed-point values and arithmetic.

## Build and test

The project uses CMake and Ninja.

```powershell
cmake -DRUN_TESTS=ON -P build.cmake
```

On Windows, the default preset is `ucrt64`. On Linux, it is `linux-gcc`.

The public headers are in `mylib/include/`, and unit tests are in `test/unit/`.
