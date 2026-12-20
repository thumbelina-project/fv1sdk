# FV-1 Instruction Conformance Matrix

This matrix tracks **implementation confidence**, not marketing-level silicon-equivalence. `Diff` means
the production and independent reference engines are compared instruction-by-instruction under random
and real-program vectors. `Silicon` identifies areas that still need a real chip to close ambiguity.

| Instruction/family | Production | Independent reference | Diff | Current oracle/confidence | Silicon work still useful |
|---|:---:|:---:|:---:|---|---|
| RDA | ✓ | ✓ | ✓ | documented syntax/11-bit coefficient + regression vectors | exact delay storage precision |
| RMPA | ✓ | ✓ | ✓ | documented ADDR_PTR[22:8], integer delay, LR/PACC, physical D1/D6, asfv1 encoding and boundary tests | exact timing, arbitrary noncanonical middle field |
| WRA | ✓ | ✓ | ✓ | documented syntax + regression vectors | exact delay storage precision |
| WRAP | ✓ | ✓ | ✓ | documented semantics + regression vectors | exact delay storage precision |
| RDAX | ✓ | ✓ | ✓ | documented register arithmetic | boundary/rounding confirmation |
| RDFX / LDAX | ✓ | ✓ | ✓ | documented filter/load semantics | boundary/rounding confirmation |
| WRAX | ✓ | ✓ | ✓ | documented register write/scale | boundary/rounding confirmation |
| WRHX | ✓ | ✓ | ✓ | documented high-pass form, wide product and final sum | hardware boundary/rounding confirmation |
| WRLX | ✓ | ✓ | ✓ | documented low-pass form, wide difference and product | hardware boundary/rounding confirmation |
| MAXX / ABSA | ✓ | ✓ | ✓ | documented absolute-value comparison with final saturation | sub-LSB and minimum-negative corners |
| MULX | ✓ | ✓ | ✓ | 24-bit ACC and upper 16 register bits, confirmed by designer | exact signed rounding corner |
| LOG | ✓ | ✓ | ✓ | documented LOG2/16 behavior; current approximation | **yes: transfer/edge map** |
| EXP | ✓ | ✓ | ✓ | documented paired exponent behavior; current approximation | **yes: transfer/edge map** |
| SOF | ✓ | ✓ | ✓ | documented scale+offset | rounding/saturation edges |
| AND / CLR | ✓ | ✓ | ✓ | direct 24-bit logical semantics | low risk |
| OR | ✓ | ✓ | ✓ | direct 24-bit logical semantics | low risk |
| XOR / NOT | ✓ | ✓ | ✓ | direct 24-bit logical semantics + explicit NOT test | low risk |
| SKP / JMP / NOP | ✓ | ✓ | ✓ | conditions/forward skip + RUN tests | event-order corner confirmation |
| WLDS | ✓ | ✓ | ✓ | documented SIN generator setup, masked control fields and frequency formula | **yes: exact recurrence/update timing and address scale** |
| WLDR | ✓ | ✓ | ✓ | documented RAMP generator setup, range and fractional rate; raw negative rate observed on hardware | exact sub-sample update timing |
| JAM | ✓ | ✓ | ✓ | ramp reset semantics, selected generator checked | exact phase/reset timing |
| CHO RDA | ✓ | ✓ | ✓ | documented flags, retained REG, mirrored integer address and half-range pointer; octave transposition checked | **yes: address/fraction/interpolation corners** |
| CHO SOF | ✓ | ✓ | ✓ | retained REG, complementary interpolation and ramp crossfade based on published observations | **yes: exact coefficient resolution** |
| CHO RDAL | ✓ | ✓ | ✓ | documented raw output, hardware C4/D2/D3/H0 | exact phase and noncanonical encoding behavior |

## Reading the matrix

Differential agreement catches implementation drift and many ordinary coding mistakes, but if both
models embody the same incorrect interpretation of an ambiguous document, both can still agree and be
wrong relative to silicon. That is why delay precision, LOG/EXP, CHO/LFO and remaining RMPA encoding corners stay visibly
marked for later hardware closure.

Any future hardware discrepancy must become a minimal failing vector in this matrix/test hierarchy
before the production model is changed.
