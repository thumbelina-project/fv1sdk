# FV-1 Hardware Emulation Contract

## Purpose

This document defines what the **Spin FV-1 Emulator** attempts to reproduce and, just as importantly,
what it does **not** yet claim to reproduce. The contract follows the project research methodology:
fidelity is multidimensional, state and simulated time are explicit, reference and production models
are kept separate, and undocumented behavior is labeled rather than guessed.

The observer for this project is software or test equipment interacting with an FV-1 program through
its program image, audio inputs/outputs, POT controls, virtual clock, architectural state and delay/LFO
behavior. Electrical pin drive, converter analog transfer functions and physical jitter are outside the
current software-only observer and remain future silicon-validation work.

## Fidelity classes used here

| Class | Meaning in this project |
|---|---|
| Functional | The same program/input/state produces the same intended logical DSP behavior. |
| State | ACC/PACC/LR, registers, delay state, LFOs, RUN state and program flow evolve consistently. |
| Event/order | Observable state transitions occur in one explicit virtual-sample/instruction order. |
| Timing | Behavior scales from the configured virtual FV-1 sample clock rather than host audio rate. |
| Quantization | 24-bit datapath, encoded coefficients, POT codes and selected delay precision are represented. |
| Reset/startup | Reset, first-run behavior and initial state are deterministic and testable. |
| Failure/pathological | Boundary values, malformed programs and unusual legal instruction sequences are regression targets. |
| Electrical/analog | **Deferred:** ADC/DAC analog response, pin thresholds, loading, oscillator jitter and board effects require hardware. |

## Oracle status vocabulary

Every fidelity claim should be classifiable as one of the following:

- **DOCUMENTED** — stated directly in primary Spin Semiconductor material.
- **SPEC-DERIVED** — a direct implementation consequence of documented encodings/equations.
- **PROJECT ASSUMPTION** — a deliberate executable interpretation used consistently but not proven as exact silicon behavior.
- **SILICON-PENDING** — cannot responsibly be called exact until compared with a physical FV-1.

Agreement between `fv1-reference` and `fv1-core` proves that two implementations agree with the
project contract. It does **not** by itself prove that the contract matches undocumented silicon.

## External inputs

- one 128-word / 512-byte external FV-1 program image;
- stereo ADC sample values, represented at the emulator boundary as normalized floating-point input;
- POT0, POT1 and POT2 normalized control values;
- configured virtual sample rate / FV-1 clock-derived processing rate;
- reset/load/control operations exposed by the library API.

## External outputs

- stereo DACL/DACR sample values;
- deterministic architectural snapshots for inspection/debugging;
- deterministic delay-memory inspection;
- instruction traces with virtual sample/instruction coordinates;
- diagnostic state digests used only for conformance/regression tests.

## Architectural state

Hardware measurements published in [ndf-zz/fv1testing](https://github.com/ndf-zz/fv1testing)
(commit `1d84db242113b672f6935ddba98cbc7634eae056`) provide additional
instruction-level evidence. Verified in this fork on 2026-12-19:

- Bank C, tests 1 and 3: SKP combines all selected conditions by logical AND.
- Bank H, tests 5–7: SOF, RDAX and RDFX saturate after their final addition,
  preserving intermediate guard bits.
- Bank D, tests 5–7: DAC and ADDR_PTR latches read as zero on the instruction
  bus. Writing the ADC input does not affect its latched value.
- Banks E and F: unassigned register addresses read the current ACC.

Register snapshots retain the individual latch state for inspection. The
corresponding regression cases in `tests/test_instruction_contract.cpp`
use independently documented instruction encodings and the measured
arithmetic and access results. The test vectors do not establish silicon
equivalence for the remaining precision and timing uncertainties.

The executable contract explicitly tracks:

- ACC, PACC and LR;
- the 64-entry exposed register space, including special registers and REG0..REG31;
- 32K delay-memory addresses and the current circular delay pointer;
- SIN0/SIN1 and RMP0/RMP1 generator state;
- program counter and first-run/RUN state;
- whether an instruction-stepped sample is active;
- completed virtual-sample count and current executed-instruction count.

## Virtual-time model

`fv1_process_sample()` and instruction-debug execution use the **same internal instruction-step state
machine**. This is a Phase-5C invariant: normal rendering, realtime processing and debugger stepping
must not implement different instruction semantics.

The current executable sample order is:

1. begin a virtual sample and latch/quantize software-visible ADC/POT inputs;
2. execute the loaded program, instruction by instruction, up to the 128-word program boundary;
3. publish DACL/DACR for that completed sample;
4. advance end-of-sample delay/LFO state and clear first-run state;
5. increment the virtual sample counter.

The fact that the project uses this order is **PROJECT ASSUMPTION / SPEC-DERIVED** where Spin's public
material is not explicit enough to prove a sub-cycle ordering detail. A future silicon test that
contradicts this model changes the machine model and its regression vectors; it must never produce an
effect-specific compatibility hack.

## Numeric contract and evidence status

| Area | Current contract | Status |
|---|---|---|
| Register/converter datapath | signed 24-bit two's-complement fractional values | DOCUMENTED |
| Saturation | processed arithmetic clamps to the signed 24-bit range | DOCUMENTED / SPEC-DERIVED |
| External program size | 128 × 32-bit words = 512 bytes | DOCUMENTED |
| RDA/WRA/WRAP coefficient | signed 11-bit encoded coefficient | DOCUMENTED |
| Register arithmetic coefficients | signed 16-bit field interpreted as Q-format used by SpinASM-compatible encoding | SPEC-DERIVED |
| WRHX/WRLX | write the original ACC, use the previous PACC and preserve the difference/product guard bits until final saturation | DOCUMENTED / SPEC-DERIVED |
| MAXX/ABSA | maximum of the two magnitudes, final signed saturation | DOCUMENTED; exact sub-LSB and minimum-negative rounding SILICON-PENDING |
| MULX | signed 24-bit ACC multiplied by signed upper 16 bits of the selected register (S.15) | DOCUMENTED; exact negative rounding SILICON-PENDING |
| POT range | three independent 9-bit ADC codes from 0 through 511, represented as code/512 | DOCUMENTED; normalized voltage calibration PROJECT ASSUMPTION |
| POT filtering | clocked conversion at Fs, 4096-clock time constant (125 ms at 32.768 kHz); deterministic first-order approximation | DOCUMENTED time constant / PROJECT ASSUMPTION for filter shape |
| POT hysteresis | stateful thresholds displaced by a quarter code from each nominal rounding boundary | DOCUMENTED hysteresis / PROJECT ASSUMPTION for exact width |
| Delay memory | 32K words of 14-bit compressed floating-point data, expanded to signed 24-bit values | DOCUMENTED |
| `FV1_DELAY_FLOAT_14` | signed mantissa with implicit leading bit, amplitude-dependent truncation | DOCUMENTED / SPEC-DERIVED; error bounds match published hardware observations |
| `FV1_DELAY_REFERENCE_16` | historical upper-16-bit model, retained for existing SDK callers and comparisons | PROJECT DIAGNOSTIC |
| `FV1_DELAY_FULL_24` | diagnostic model preserving all 24 bits | PROJECT DIAGNOSTIC; not a silicon claim |
| LOG/EXP scaling and range | S4.19 logarithmic side, S.23 linear side, LOG floor at 2^-16 and EXP saturation at nonnegative input | DOCUMENTED |
| LOG/EXP coefficient and offset | bounded raw conversion, wide product, final saturation after adding the offset | DOCUMENTED / SPEC-DERIVED |
| LOG/EXP internal approximation | deterministic interpolated Q30 tables, generated with SN; at most one code from nearest mathematical conversion | PROJECT ASSUMPTION / SILICON-PENDING |
| SIN/RAMP generators | rates/ranges are clock-dependent stateful generators, with documented rate/range bit fields and full 14-bit ramp fractional phase | DOCUMENTED / SPEC-DERIVED |
| exact LFO recurrence/update edge | current executable recurrence and end-of-sample update | PROJECT ASSUMPTION / SILICON-PENDING |
| CHO | persistent captured LFO outputs, integer-address complement, fractional coefficient complement, half-range second pointer, ramp crossfade | DOCUMENTED / SPEC-DERIVED; see evidence below |
| CHO raw LFO scale | sine amplitude follows SIN_RANGE; full-range ramp RDAL spans 0..0.5 | Published hardware observations / DOCUMENTED |
| CHO internal address/fraction partition/corners | sine Ka/4 address scale, full ramp phase fraction, complementary coefficients up to unity | PROJECT ASSUMPTION / SILICON-PENDING |
| RMPA indirect addressing | ADDR_PTR[22:8], unsigned 15-bit offset in the common circular delay RAM, no interpolator; LR receives the expanded sample even at zero coefficient | DOCUMENTED / physical Bank D1; exact timing SILICON-PENDING |
| RMPA instruction encoding | signed S1.9 coefficient in bits 31:21; decode opcode 1 with either middle field used by asfv1 or depicted in the manual | DOCUMENTED / hardware-test assembler; other noncanonical encodings SILICON-PENDING |
| ADC/DAC analog response and latency | not modeled as a silicon-equivalent analog path | SILICON-PENDING |
| crystal/clock rate scaling | virtual sample rate is explicit/configurable | SPEC-DERIVED; physical clock/analog behavior SILICON-PENDING |

## LFO and CHO evidence (2026-12-19)

The manufacturer [AN-0001](https://www.spinsemi.com/Products/appnotes/spn1001/AN-0001.pdf)
specifies sine rate `Kf/2^17` radians per sample, SIN rate bits ACC[22:14],
SIN range bits ACC[22:8], and signed ramp rate bits ACC[23:8]. For an
octave up the ramp delay decreases by one sample per sample period at
rate 16384; for an octave down it increases by half a sample at -8192.
The ramp accumulator therefore retains 14 fractional bits, with modulo
4096, 2048, 1024 or 512 delay samples. The range code is 0, 1, 2 or 3
respectively, verified using the hardware assembler asfv1 and the
factory pitch program. The knowledge-base WLDR bit-code list is
reversed. The raw ramp LFO signal converts to Q1.23 by shifting the
14-bit fractional phase four bits right (4096 samples correspond to 0.5).
This agrees with C4 of [ndf-zz/fv1testing](https://github.com/ndf-zz/fv1testing)
and [Frank Thomson's 2013 confirmation](https://spinsemi.com/forum/viewtopic.php?t=110).

AN-0001 p.7 illustrates the ramp crossfade as a trapezoid. A physical
FV-1 user [identified the outer zero eighths](https://www.spinsemi.com/forum/viewtopic.php?p=1505).
The implementation uses zero through the first eighth, a rising quarter,
a central unity quarter, a falling quarter and a final zero eighth.
The exact multiplier quantization is pending physical measurements.

The [SpinASM manual, CHO RDA and SOF](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=55)
and [manufacturer clarification on REG](https://spinsemi.com/forum/viewtopic.php?t=952)
describe retaining the captured output until another REG. The core
retains a capture per generator across sample periods, including the
selected sine/cosine component and the ramp range at capture. This
per-generator organization follows the manufacturer's guidance to REG
each LFO, but the exact internal latch topology is not measured. RPTR2
wraps a half-range offset; NA selects the primary pointer's crossfade
without an address offset. COMPA complements the integer address only,
and COMPC complements the fractional coefficient. This is required by
the [manufacturer's mirrored chorus examples](https://www.spinsemi.com/knowledge_base/coding_examples.html).
The coefficient representation models mathematical unity exactly.

The canonical CHO RDAL encoding always sets REG. RDAL reads the live
generator and ignores COMPA, COMPC, RPTR2 and NA (Bank D2/D3), and its
REG capture also updates the corresponding retained output in this
model. A raw instruction with REG cleared produces no LFO output in
the D2 test (the test clears ACC first); the exact effect on a nonzero
ACC is a project assumption (currently zero). The snapshot reports raw Q1.23 ramp
values, while the architectural state digest also includes full ramp
phase and the REG captures. Reset clears all the captures.

The exact sine-to-address scaling is contradictory in Spin's materials.
AN-0001's worked `WLDS` example and the SpinASM `WLDS` example imply
peak Ka/4 delay samples, while other examples describe different spans.
The existing Ka/4 (ten-bit fraction) interpretation is retained; RDAL
retains the independent measured raw amplitude scale. Ramp interpolation
uses the full mathematical 14-bit phase fraction, which is not yet a
claim about the physical multiplier's bit width. The coupled sine
integrator and end-of-sample update are retained. The manufacturer
confirmed that physical LFOs update at differing times inside a sample,
without publishing instruction-cycle offsets or exact recurrence precision.

`tests/test_instruction_contract.cpp` now exercises all four ramp
lengths, both signs of the minimum rate, raw out-of-range negative rate,
fractional interpolation, crossfade plateaux, persistent REG, COMPA,
RPTR2, JAM, raw LFO flags, SIN control fields and frequency, and the
two-tap octave transposition path. All cases use documented instruction
encodings and separate mathematical or observed expectations. This
does not establish bit-exact LFO behavior for undocumented cases.

## Delay RAM evidence (2026-12-19)

The [SpinASM manual, Delay RAM Memory](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=24)
describes conversion between the 24-bit datapath and 14-bit floating-point
delay words. Frank Thomson confirmed the [one sign, four exponent, nine
mantissa bit format](https://spinsemi.com/forum/viewtopic.php?p=304) and
[truncation at high amplitudes](https://spinsemi.com/forum/viewtopic.php?t=37).
The physical observations in Bank G0/G1 of [ndf-zz/fv1testing](https://github.com/ndf-zz/fv1testing/tree/1d84db242113b672f6935ddba98cbc7634eae056)
give about 0.1% quantization error at full scale, with a residual below
eight Q1.23 LSB after the second word is used to store the lost precision.
These bounds are consistent with nine stored mantissa bits plus the
implicit leading bit. The model uses signed two's-complement normalization
and drops the low bits, based on Keith Barr's description of this technique
in *ASIC Design in the Silicon Sandbox* (2004), pp. 202–204, figs. 8.7/8.8.
The exact negative rounding, small-value encoding and physical RAM bit
layout remain silicon-pending. The host encoding is internal; readers,
the LR latch, snapshots and delay digests use expanded Q1.23 values.

With `FV1_DELAY_FLOAT_14`, values from -1024 through 1023 are exact;
at full scale the quantization step is 8192 Q1.23 LSB. The error from one
write is at most 8191 LSB and writing the residual in a second word reduces
it to at most seven LSB. On 131072 samples of the original G0 and G1
programs assembled by asfv1, the greatest positive error signals were
0.999877930 and 0.875 respectively, with no error-signal clipping.
The old upper-16-bit model gave 0.031127930 and 0.999999881 respectively,
with 126974 clipped G1 samples. G1 also exposed early saturation of
the product in RDA at a compressed delay value of -1. RDA, RMPA and WRAP
now preserve the product's guard bits until the sum is saturated, as
already established for RDAX by the H6 hardware test. RMPA and WRAP share
the same multiply-add model; their guard-bit behavior is spec-derived.
The original SDK default and existing enumerator values remain stable;
MSXBox selects `FV1_SDK_DELAY_FLOAT_14` explicitly.

## LOG and EXP evidence (2026-12-20)

The [SpinASM manual, LOG and EXP](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=37)
specifies S4.19 for the logarithmic operand/result. Frank Thomson confirms
the placement of the binary point in [log/exp exact coefficients](https://www.spinsemi.com/forum/viewtopic.php?p=4207).
The documented LOG range begins at 2^-16 (128 S.23 codes); the raw
conversion clamps to -16 below that level, including zero and either
sign. EXP at -16 produces 2^-16, and all nonnegative operands produce
0x7fffff. The normalized assembler convention for the offset is S.10,
also for LOG, consistent with [Thomson's clarification](https://www.spinsemi.com/forum/viewtopic.php?p=2738).
The coefficient and offset operate on the bounded conversion result with
guard bits in the product until the final sum is saturated, as in SOF.
The final-sum behavior is spec-derived from the instruction formula and
the common MAC, with H5/H6 measuring the analogous SOF/RDAX cases.

Keith Barr, *ASIC Design in the Silicon Sandbox* (McGraw-Hill, 2004),
p. 204, describes normalization and a correction ROM for LOG, with
the analogous expansion and inverse correction for EXP. The [manufacturer's
programming guide](https://spinsemi.com/knowledge_base/pgm_quick.html)
describes the approximate functions and their limited range. The specific
FV-1 ROM contents, width and rounding details remain unpublished; the
[precision question in 2009](https://www.spinsemi.com/forum/viewtopic.php?t=106)
received no numerical error bound. Bank I of [ndf-zz/fv1testing](https://github.com/ndf-zz/fv1testing/tree/1d84db242113b672f6935ddba98cbc7634eae056)
confirms the qualitative behavior of LOG/EXP cancellation, variable gain,
roots and reciprocal saturation. It does not provide raw digital error
vectors for the conversion ROM. Following the agreed model, the core uses
deterministic Q30 approximation tables for the mathematical curves.

Both fractional tables have 1024 linear-interpolation intervals. Their
samples are `log2(1+i/1024)` and `2^(i/1024)`, rounded to Q30 by SN
v0.6.94. `tools/log-exp-tables` is a separate pinned Go module for
regeneration. Normal SDK builds use the checked-in header and require
no Go toolchain. To reproduce it, run from the SDK checkout:

```sh
cd tools/log-exp-tables
go run -mod=readonly . > ../../src/core/log_exp_tables.h
```

LOG normalizes the magnitude into [1,2), adds the exact integral exponent,
and rounds to S4.19. EXP separates its integral and fractional exponent,
interpolates and scales to S.23. The former mathematical model's
nearest rounding is retained; the physical ROM's error and rounding are
silicon-pending. An exhaustive comparison of all 8388609 magnitudes and
all 8388609 distinct nonpositive exponential inputs with the mathematical
formula showed monotonic output and at most one code difference from a
nearest-rounded reference. Maximum continuous errors were 0.590 S4.19
LSB for LOG and 0.979 S.23 LSB for EXP. Tests cover each normalized table
interval, the exact powers of two, signs, endpoints and MAC saturation.

## Filter arithmetic and MULX evidence (2026-12-20)

The [SpinASM manual, ALU diagram](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=26)
shows a 25-bit first-adder result, a 25 × 16-bit multiplier and a wide
product entering the second adder. Saturation to 24 bits follows that
adder. The documented [WRLX](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=46)
and [WRHX](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=47)
instructions save the incoming ACC to the addressed register and compute
`PACC+(PACC-ACC)*C` and `PACC+ACC*C`, respectively, using the old PACC.
The next PACC receives the original ACC. Both operations now retain
guard bits in their intermediate arithmetic. This is derived from the
common datapath and the instruction equations, with analogous physical
guard-bit observations for SOF/RDAX/RDFX in Bank H.

In [MULX data resolution? (June 2025)](https://www.spinsemi.com/forum/viewtopic.php?t=988),
Frank Thomson specifies the 24-bit multiplicand, 16-bit register
coefficient and the register code 256 corresponding to coefficient code
one. Thus the register contributes its signed upper 16 bits in S.15
format. This agrees with the 16-bit multiplier operand in the ALU
diagram. The engine now discards the low eight coefficient bits before
multiplication; the ACC retains its 24-bit precision. Signed truncation
of the product is the same model used by the other MAC instructions.
The exact low-bit rounding of negative products remains silicon-pending.
Internal LFO and CHO arithmetic retains its own precision model.

The [MAXX instruction equation](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=43)
compares the magnitudes of ACC and the scaled register. The scaled
operand remains wide through the comparison, then the result saturates
to the signed 24-bit range. ABSA uses MAXX with a zero coefficient.
This retains the previous mathematically defined behavior at the
minimum negative value and the previous signed-product truncation before
absolute value. The exact silicon behavior at sub-LSB magnitudes and
the minimum negative code has no independent digital measurement here.

Regression vectors exercise both signs of intermediate overflow,
full-scale cancellation, original ACC writes, PACC in instruction
traces, MAXX coefficient signs and ABSA, and 78 combinations of MULX
register coefficients and 24-bit operands around code boundaries.
The original WRHX regression demonstrates the premature saturation
with a 0.25 result instead of 0.375.

## Indirect delay addressing evidence (2026-12-20)

The [SpinASM manual, Delay SRAM](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=24)
describes the full 32K-word circular buffer and the down counter shared
by the delay instructions. The [RMPA instruction](https://www.spinsemi.com/Products/datasheets/spn1001-dev/SPINAsmUserManual.pdf#page=49)
uses ADDR_PTR (register 0x18) and the signed 11-bit S1.9 coefficient.
Frank Thomson confirms that [bits 22:8 select the address (2018)](https://www.spinsemi.com/forum/viewtopic.php?t=745)
and that [RMPA has integer addressing (2025)](https://www.spinsemi.com/forum/viewtopic.php?p=5228).
Bank D1 of [ndf-zz/fv1testing](https://github.com/ndf-zz/fv1testing/tree/1d84db242113b672f6935ddba98cbc7634eae056)
observes the same behavior for negative ADDR_PTR. The sign and low
eight bits are ignored by address generation. D6 confirms that
instruction-bus reads of ADDR_PTR return zero.

The previous implementation already obtained the correct physical
address by masking the sum of the signed pointer shift and the common
delay counter. The core now explicitly extracts the documented unsigned
15-bit field before adding it to the counter modulo 32768. The register
latch remains visible in full to the existing debugger API. The
[instruction notes](https://www.spinsemi.com/knowledge_base/inst_syntax.html)
specify the simultaneous update of LR and PACC during RMPA. The scaled
sample is accumulated in ACC with final saturation, while LR keeps the
expanded, unscaled sample, including when C is zero. A subsequent WRAP
uses that value. These operations already follow the documented model.

The manual's RMPA encoding depicts 0x18 in bits 20:5, whereas asfv1 1.2.7
emits a zero field, including for the physically tested D1 program.
For coefficient 1.0, these produce 0x40000301 and 0x40000001 respectively.
The existing decoder accepts both and the SDK assembler emits the
asfv1 form. This preserves the hardware-test and factory program binaries.
The behavior of arbitrary noncanonical middle-field values has no
independent physical measurement; the existing permissive decoding is
retained. Address, LR/PACC, read/write ordering and both encodings are
covered by regression vectors.

The new tests traverse all 32768 offsets in both signs and exhaust all
256 fractional values at five boundary addresses in each of the three
delay storage modes. They also verify pointer persistence, zero-
coefficient reads, the unscaled LR consumed by WRAP, and the shared
sample counter across a full revolution. Assembler vectors for two
adjacent buffers filling the entire memory and RMPA coefficient
boundaries agree with asfv1 1.2.7. The published D1 and D6 firmware
programs passed model checks across all 512 POT0 codes. D1 yielded
256 positive and 256 negative read results, and D6 returned zero from
ADDR_PTR at every code. Both programs and the two factory programs
using RMPA (Flange-reverb and Pitch-echo) produced identical observed
outputs before and after the extraction change.

## POT conversion and clocking evidence (2026-12-20)

The [FV-1 architecture overview](https://www.spinsemi.com/knowledge_base/arch.html)
specifies nine-bit quantization and hysteresis on the three control inputs.
In [Pot-resolution? (November 2006)](https://spinsemi.com/forum/viewtopic.php?t=15),
Frank Thomson confirms separate ADCs updated at Fs and a clocked
filter/hysteresis time constant of 125 ms at the nominal 32 kHz clock.
This corresponds to 4096 sample periods at 32768 Hz. The [2008 discussion
of pot tracking speed](https://spinsemi.com/forum/viewtopic.php?t=72)
also confirms the roughly 100 ms response. The [programming guide](https://spinsemi.com/knowledge_base/pgm_quick.html)
and the 2006 clarification establish the nine-bit range. The [2012
linearity discussion](https://www.spinsemi.com/forum/viewtopic.php?t=350)
indicates that actual input-voltage endpoints differ from the supply
rails. Existing normalized SDK values 0..1 continue to map to the
0..511 code range; the external voltage calibration is an assumption.

The previous implementation performed an immediate nearest-code
conversion every sample. The approved approximate model applies a
first-order filter in code units with 22 fractional bits. Each native
clock moves the filtered position by (target - position)/4096, with a
snap of a residual smaller than 1/1024 code to guarantee convergence.
The output changes from code k to k+1 at k+0.75, and reverses at k+0.25.
The physical filter topology, bit width, threshold displacement and
exact initial-state behavior are unpublished. The quarter-code
displacement on either side of the nominal rounding threshold is an
explicit project assumption; no analog noise is synthesized.
The clocked time constant scales with native Fs, independently of host
wall time and processing block boundaries. Endpoint codes remain 0 and
511, stored in the register as code << 14. Steady controls skip the
filter recurrence entirely. Host conversion happens only on setter calls.

On the first sample after creation or explicit reset, the ADCs are
initialized to their settled current targets. Program changes preserve
the targets, filtered positions and hysteresis codes, following the
agreed independent-converter interpretation. The additive
`fv1_sdk_engine_advance_pots` API advances only these controls during
native-clock intervals when instruction execution is suspended; the
DSP sample counter, delay RAM, LFO and other registers do not advance.
An active instruction-stepped sample keeps its latched POT inputs
until the next sample. The state digest includes target, position, code
and initialization state. Exact behavior of physical POT filters during
program change remains silicon-pending.

Numeric tests verify all 512 initial codes on each channel, monotonic
and independent opposite-direction steps, the 4096-clock response
(codes 323 and 188 for the two full-range transitions), both endpoints,
approach-dependent transitions and rejection of repeated midpoint
noise. POT-only clock advancement matches normal execution at both
32768 and 48000 Hz for the same number of native clocks, persists across
program selection, and leaves DSP time fixed. The previous digital
tests at constant settings remain applicable.

## Primary FV-1 documentation used as specification evidence

- Spin Semiconductor, **FV-1 Architecture Overview**: <https://spinsemi.com/knowledge_base/arch.html>
- Spin Semiconductor, **FV-1 Instructions and Syntax**: <https://www.spinsemi.com/knowledge_base/inst_syntax.html>
- Spin Semiconductor, **Programming the FV-1**: <https://spinsemi.com/knowledge_base/pgm_quick.html>
- Spin Semiconductor, **FV-1 Design Philosophy**: <https://www.spinsemi.com/knowledge_base/FV-1_philosophy.html>
- Spin Semiconductor, **Coding Examples**: <https://www.spinsemi.com/knowledge_base/coding_examples.html>

Primary documentation is the preferred written oracle. The independent executable model is a second
oracle for implementation divergence. Physical FV-1 measurements will become the final oracle for
undocumented or ambiguous silicon behavior.

## Model separation

### Model A — `fv1-reference`

A deliberately simple C++ reference implementation. It does not link `FV1::core` and does not reuse
the production decoder or production arithmetic helpers. Readability and auditability are preferred
over speed.

### Model B — `fv1-core`

The production emulator used by the runtime, debugger, CLI and GUI. It may be optimized, but must
conform to the same contract and pass differential tests against Model A.

### Model C — physical Spin FV-1

Deferred until a board and capture rig are available. The same deterministic conformance/validation
vectors should be reused rather than inventing a separate hardware-only test methodology.

## Project rule: fix the machine, not the effect

If a real program exposes a mismatch, the project must identify the architectural/numeric/timing
semantic responsible and fix that semantic. No code path may special-case `55 Gallon Saint`,
`Gravity Clerk`, another bundled demo, or any third-party FV-1 program to obtain compatibility.

## Definition of done for a fidelity claim

A claim is considered hardened when it has:

1. a declared oracle/status in this contract;
2. deterministic stimulus/vector coverage;
3. a regression test at the lowest useful level (numeric primitive/instruction/state sequence);
4. differential coverage between reference and production models where applicable;
5. later, physical-capture evidence for anything marked SILICON-PENDING.
