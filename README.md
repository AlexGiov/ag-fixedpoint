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

The fixed-point types can be used with normal C arithmetic operators for
same-format values. Addition and subtraction preserve the format, while
multiplication and division must account for the shared fractional scaling.
Applications should perform scaling and overflow checks explicitly.

## Configuration

Copy `mylib/config/ag_fixedpoint_config.h.template` to an application-specific
configuration directory and set:

- `AG_FIXEDPOINT_ENABLE_FLOAT`
- `AG_FIXEDPOINT_ENABLE_SATURATION`
- `AG_FIXEDPOINT_ROUNDING_MODE`
- `AG_FIXEDPOINT_FLOAT_TYPE`

The library does not require floating-point support for integer conversions and
fixed-point values.

## Build and test

The project uses CMake and Ninja.

```powershell
cmake -DRUN_TESTS=ON -P build.cmake
```

On Windows, the default preset is `ucrt64`. On Linux, it is `linux-gcc`.

The public header is in `mylib/include/ag_fixedpoint.h`, and unit tests are in
`test/unit/test_ag_fixedpoint.c`.
