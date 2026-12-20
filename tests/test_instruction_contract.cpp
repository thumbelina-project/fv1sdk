#include <fv1/fv1.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <string>

namespace {
[[noreturn]] void fail(const std::string& text) { std::cerr << "FAIL: " << text << "\n"; std::exit(1); }
void check(bool ok, const std::string& text) { if (!ok) fail(text); }

std::uint32_t q14(double v) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::llround(v * 16384.0))) & 0xffffu; }
std::uint32_t q10(double v) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::llround(v * 1024.0))) & 0x7ffu; }
std::uint32_t enc_rdax(unsigned reg, double c) { return (q14(c) << 16u) | ((reg & 0x3fu) << 5u) | 0x04u; }
std::uint32_t enc_rdfx(unsigned reg, double c) { return (q14(c) << 16u) | ((reg & 0x3fu) << 5u) | 0x05u; }
std::uint32_t enc_wrax(unsigned reg, double c) { return (q14(c) << 16u) | ((reg & 0x3fu) << 5u) | 0x06u; }
std::uint32_t enc_wrhx(unsigned reg, double c) { return (q14(c) << 16u) | ((reg & 0x3fu) << 5u) | 0x07u; }
std::uint32_t enc_wrlx(unsigned reg, double c) { return (q14(c) << 16u) | ((reg & 0x3fu) << 5u) | 0x08u; }
std::uint32_t enc_maxx(unsigned reg, double c) { return (q14(c) << 16u) | ((reg & 0x3fu) << 5u) | 0x09u; }
std::uint32_t enc_mulx(unsigned reg) { return ((reg & 0x3fu) << 5u) | 0x0au; }
std::uint32_t enc_log(double c, double d) { return (q14(c) << 16u) | (q10(d) << 5u) | 0x0bu; }
std::uint32_t enc_exp(double c, double d) { return (q14(c) << 16u) | (q10(d) << 5u) | 0x0cu; }
std::uint32_t enc_sof(double c, double d) { return (q14(c) << 16u) | (q10(d) << 5u) | 0x0du; }
std::uint32_t enc_skp(unsigned flags, unsigned count) { return (flags << 27u) | (count << 21u) | 0x11u; }
constexpr std::uint32_t enc_clr() { return 0x0eu; }
std::uint32_t enc_or(unsigned bits) { return ((bits & 0xffffffu) << 8u) | 0x0fu; }
std::uint32_t enc_wra(unsigned address) { return ((address & 0x7fffu) << 5u) | 0x02u; }
std::uint32_t enc_wlds(unsigned lfo, unsigned rate, unsigned range) {
    return (lfo << 29u) | (rate << 20u) | (range << 5u) | 0x12u;
}
std::uint32_t enc_wldr(unsigned lfo, int rate, unsigned range_code) {
    return 0x40000000u | (lfo << 29u) | ((static_cast<unsigned>(rate) & 0xffffu) << 13u) |
           (range_code << 5u) | 0x12u;
}
std::uint32_t enc_cho(unsigned type, unsigned lfo, unsigned flags, unsigned operand = 0) {
    return (type << 30u) | (flags << 24u) | (lfo << 21u) | ((operand & 0xffffu) << 5u) | 0x14u;
}

constexpr unsigned cho_rda = 0, cho_sof = 2, cho_rdal = 3;
constexpr unsigned cho_cos = 1, cho_reg = 2, cho_compc = 4, cho_compa = 8, cho_rptr2 = 16, cho_na = 32;
constexpr double lsb = 1.0 / (1u << 23);

std::array<std::uint32_t, FV1_PROGRAM_WORDS> program(std::initializer_list<std::uint32_t> code) {
    std::array<std::uint32_t, FV1_PROGRAM_WORDS> words{};
    words.fill(0x11u); // canonical zero-count NOP
    std::size_t n = 0;
    for (auto word : code) words[n++] = word;
    return words;
}

fv1_engine* load(const std::array<std::uint32_t, FV1_PROGRAM_WORDS>& words) {
    fv1_config cfg{32768.0, FV1_DELAY_FULL_24};
    fv1_engine* e = fv1_create(&cfg);
    check(e != nullptr, "engine allocation");
    check(fv1_load_words(e, words.data(), words.size()) == FV1_OK, "program load");
    return e;
}

std::array<float, 2> sample(fv1_engine* e, float l = 0.0f, float r = 0.0f) {
    std::array<float, 2> out{};
    check(fv1_process_sample(e, l, r, &out[0], &out[1]) == FV1_OK, "sample execution");
    return out;
}

float run_left(const std::array<std::uint32_t, FV1_PROGRAM_WORDS>& words, float l, float r) {
    fv1_engine* e = load(words);
    const auto out = sample(e, l, r);
    fv1_destroy(e);
    return out[0];
}

void near(float actual, double expected, double tol, const char* label) {
    if (std::abs(static_cast<double>(actual) - expected) > tol) {
        std::cerr << label << ": actual=" << actual << " expected=" << expected << "\n";
        fail(label);
    }
}

void test_rdax_and_register_coefficient() {
    const auto words = program({
        enc_rdax(FV1_REG_ADCL, 1.0),
        enc_wrax(FV1_REG0, 0.0),
        enc_clr(),
        enc_rdax(FV1_REG0, 0.5),
        enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(words, 0.5f, 0.0f), 0.25, 2.0 / (1u << 23), "RDAX Q coefficient semantics");
}

void test_rdfx_documented_filter_form() {
    const auto words = program({
        enc_rdax(FV1_REG_ADCL, 1.0),       // 0.25
        enc_wrax(FV1_REG0, 0.0),           // reg0=0.25, ACC=0
        enc_rdax(FV1_REG_ADCR, 1.0),       // ACC=0.75
        enc_rdfx(FV1_REG0, 0.5),           // reg + (ACC-reg)*0.5 = 0.5
        enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(words, 0.25f, 0.75f), 0.5, 3.0 / (1u << 23), "RDFX filter form");
}

void test_mulx_fractional_product() {
    const auto words = program({
        enc_rdax(FV1_REG_ADCL, 1.0),
        enc_wrax(FV1_REG0, 0.0),           // reg0=+0.5
        enc_rdax(FV1_REG_ADCR, 1.0),       // ACC=-0.5
        enc_mulx(FV1_REG0),                // -0.25
        enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(words, 0.5f, -0.5f), -0.25, 3.0 / (1u << 23), "MULX fractional product");
}

void test_filter_write_guard_bits() {
    // SpinASM manual, ALU diagram and WRHX/WRLX descriptions:
    // the difference and product retain guard bits until the final sum.
    const auto verify = [](uint32_t opcode, float previous, float input,
                           double expected, const char* label) {
        const auto words = program({
            enc_rdfx(FV1_REG_ADCL, 0), enc_rdfx(FV1_REG_ADCR, 0),
            opcode, enc_wrax(FV1_REG_DACL, 0),
            enc_rdfx(FV1_REG0, 0), enc_wrax(FV1_REG_DACR, 0),
        });
        fv1_engine* e = load(words);
        const auto out = sample(e, previous, input);
        near(out[0], expected, 0, label);
        near(out[1], input, 0, "filter writes original ACC");
        check(fv1_debug_begin_sample(e, previous, input) == FV1_OK, "filter debug begin");
        fv1_trace trace{};
        for (int i = 0; i < 3; ++i) {
            check(fv1_debug_step_instruction(e, &trace) == FV1_OK, "filter debug step");
        }
        near(static_cast<float>(trace.pacc_after * lsb), input, 0, "filter updates PACC with original ACC");
        near(static_cast<float>(trace.acc_after * lsb), expected, 0, "filter debug result");
        fv1_destroy(e);
    };
    verify(enc_wrhx(FV1_REG0, 1.5), -0.75f, 0.75f, 0.375, "WRHX positive product guard bits");
    verify(enc_wrhx(FV1_REG0, 1.5), 0.75f, -0.75f, -0.375, "WRHX negative product guard bits");
    verify(enc_wrhx(FV1_REG0, -2), -0.75f, -0.75f, 0.75, "WRHX -2 coefficient");
    verify(enc_wrhx(FV1_REG0, 1.5), 0.75f, 0.75f, 1.0 - lsb, "WRHX final saturation");
    verify(enc_wrlx(FV1_REG0, -0.5), 0.75f, -0.75f, 0, "WRLX positive difference guard bits");
    verify(enc_wrlx(FV1_REG0, -0.5), -0.75f, 0.75f, 0, "WRLX negative difference guard bits");
    verify(enc_wrlx(FV1_REG0, -1.5), 0.75f, -0.25f, -0.75, "WRLX product guard bits");
    verify(enc_wrlx(FV1_REG0, -1), 1.0f - static_cast<float>(lsb), -1.0f, -1, "WRLX full positive difference");
    verify(enc_wrlx(FV1_REG0, -1), -1.0f, 1.0f - static_cast<float>(lsb), 1.0 - lsb, "WRLX full negative difference");
    verify(enc_wrlx(FV1_REG0, 1), -0.75f, 0.75f, -1, "WRLX final saturation");
}

void test_mulx_register_precision() {
    // Frank Thomson, "MULX data resolution?", June 2025:
    // the multiplier's coefficient is the register's high 16 bits.
    constexpr int32_t one = 1 << 23;
    const auto words = program({
        enc_rdfx(FV1_REG_ADCL, 0), enc_wrax(FV1_REG0, 0),
        enc_rdfx(FV1_REG_ADCR, 0), enc_mulx(FV1_REG0), enc_wrax(FV1_REG_DACL, 0),
    });
    fv1_engine* e = load(words);
    for (int32_t coefficient : {0, 1, 255, 256, 257, 511, 512, -1, -255, -256, -257, one - 1, -one}) {
        // Independent floor division for extraction and multiplication.
        const int32_t code = coefficient / 256 - (coefficient % 256 < 0);
        for (int32_t input : {one - 1, -one, 1, 1234567, -1234567, one / 2}) {
            const int64_t product = static_cast<int64_t>(input) * code;
            const int64_t scaled = product / 32768 - (product % 32768 < 0);
            const auto expected = std::clamp(scaled, -static_cast<int64_t>(one), static_cast<int64_t>(one - 1));
            const auto out = sample(e, static_cast<float>(coefficient * lsb), static_cast<float>(input * lsb));
            near(out[0], static_cast<double>(expected) * lsb, 0, "MULX 24-bit operand, 16-bit coefficient");
        }
    }
    fv1_destroy(e);
}

void test_maxx_magnitude() {
    const auto verify = [](double coefficient, float reg, float input, double expected) {
        const auto words = program({
            enc_rdfx(FV1_REG_ADCL, 0), enc_wrax(FV1_REG0, 0),
            enc_rdfx(FV1_REG_ADCR, 0), enc_maxx(FV1_REG0, coefficient),
            enc_wrax(FV1_REG_DACL, 0),
        });
        near(run_left(words, reg, input), expected, 0, "MAXX magnitude comparison");
    };
    verify(-1.5, 0.5f, -0.25f, 0.75);
    verify(1.5, -0.5f, -0.25f, 0.75);
    verify(0.5, 0.5f, -0.75f, 0.75);
    verify(-2, -0.75f, 0.25f, 1.0 - lsb);
    verify(-2, 0.75f, 0.25f, 1.0 - lsb);
    // ABSA is MAXX REG0,0. Preserve the final signed saturation.
    verify(0, 0.75f, -1.0f, 1.0 - lsb);
    verify(0, -1.0f, -static_cast<float>(lsb), lsb);
    // The existing signed-product truncation precedes magnitude selection.
    // Hardware rounding for this sub-LSB case is still unmeasured.
    verify(-0.5, static_cast<float>(lsb), 0, lsb);
    verify(0.5, static_cast<float>(lsb), 0, 0);
}

void test_log_exp_documented_scaling() {
    const auto words = program({
        enc_rdax(FV1_REG_ADCL, 1.0),       // 0.25 = 2^-2
        enc_log(1.0, 0.0),                 // log2(0.25)/16 = -0.125
        enc_exp(1.0, 0.0),                 // 2^(-0.125*16) = 0.25
        enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(words, 0.25f, 0.0f), 0.25, 8.0 / (1u << 23), "LOG/EXP /16 reciprocal scaling");
}

void test_log_exp_range_and_precision() {
    constexpr int32_t one = 1 << 23;
    constexpr int32_t octave = 1 << 19;
    const auto words = program({
        enc_rdfx(FV1_REG_ADCL, 0), enc_log(1.0, 0.0), enc_wrax(FV1_REG_DACL, 0.0),
        enc_rdfx(FV1_REG_ADCR, 0), enc_exp(1.0, 0.0), enc_wrax(FV1_REG_DACR, 0.0),
    });
    fv1_engine* e = load(words);
    auto raw = [&](int32_t log_input, int32_t exp_input) {
        const auto out = sample(e, static_cast<float>(log_input) / one, static_cast<float>(exp_input) / one);
        return std::array<int32_t, 2>{static_cast<int32_t>(out[0] * one), static_cast<int32_t>(out[1] * one)};
    };

    // The documented S4.19 range is [-16,0] after taking the magnitude.
    // 2^-16 is 128 S.23 codes and the floor applies before C and D.
    for (int32_t input : {-128, -127, -1, 0, 1, 127, 128}) {
        check(raw(input, -one)[0] == -one, "LOG floor at -16");
    }
    check(raw(-one, 0) == std::array<int32_t, 2>{0, one - 1}, "LOG/EXP full-scale endpoints");
    check(raw(one - 1, one - 1) == std::array<int32_t, 2>{0, one - 1}, "EXP positive saturation");
    for (int n = 1; n <= 16; ++n) {
        const int32_t value = one >> n;
        const std::array<int32_t, 2> expected{-n * octave, value};
        check(raw(value, -n * octave) == expected, "exact powers of two");
        check(raw(-value, -n * octave) == expected, "LOG uses absolute input");
    }

    // Independent mathematical reference. Probe every table interval in
    // every octave, including its endpoints and both signs. The interpolation
    // error is bounded to one stored code for each individual operation.
    for (int bit = 7; bit < 23; ++bit) {
        const int32_t base = 1 << bit;
        const int32_t step = std::max(1, base / 1024);
        for (int32_t start = base; start < 2 * base; start += step) {
            for (int32_t value : {start, start + step - 1}) {
                const int32_t want = static_cast<int32_t>(std::llround(std::log2(static_cast<double>(value) / one) * octave));
                const int32_t got = raw(value, 0)[0];
                check(std::abs(got - want) <= 1, "LOG table accuracy");
                check(raw(-value, 0)[0] == got, "LOG sign symmetry");
            }
        }
    }
    for (int n = -16; n < 0; ++n) {
        for (int32_t fraction = 0; fraction < octave; fraction += octave / 1024) {
            for (int32_t offset : {0, octave / 2048, octave / 1024 - 1}) {
                const int32_t value = n * octave + fraction + offset;
                const int32_t want = static_cast<int32_t>(std::llround(std::exp2(static_cast<double>(value) / octave) * one));
                check(std::abs(raw(0, value)[1] - want) <= 1, "EXP table accuracy");
            }
        }
    }
    fv1_destroy(e);
}

void test_log_exp_final_saturation() {
    // The documented C*LOG/EXP+D form uses the same MAC as SOF.
    // Only the raw LOG/EXP result is range-limited before multiplication;
    // an out-of-range product can be brought back by the offset.
    const auto check_result = [](uint32_t operation, float input, double expected, const char* label) {
        const auto words = program({enc_rdfx(FV1_REG_ADCL, 0), operation, enc_wrax(FV1_REG_DACL, 0)});
        near(run_left(words, input, 0), expected, 0, label);
    };
    check_result(enc_log(-1.5, -0.75), 0, 0.75, "LOG floor and positive product guard bits");
    check_result(enc_log(1.5, 0.75), 0, -0.75, "LOG negative product guard bits");
    check_result(enc_exp(1.5, -0.75), 0, 6291454.0 / (1 << 23), "EXP positive product guard bits");
    check_result(enc_exp(-1.5, 0.75), 0.5f, -6291455.0 / (1 << 23), "EXP negative product guard bits");
    check_result(enc_log(-2.0, 0), 0, 1.0 - lsb, "LOG final positive saturation");
    check_result(enc_exp(-2.0, 0), 0, -1.0, "EXP final negative saturation");
}

// Physical FV-1 observations: ndf-zz/fv1testing, Bank C (1 and 3),
// Bank H (5-7) and Bank D (5-7), commit 1d84db242113b672f6935ddba98cbc7634eae056.
void test_hardware_skip_conditions() {
    for (unsigned flags : {0x1fu, 0x05u, 0x03u}) {
        const auto words = program({
            enc_rdax(FV1_REG_ADCL, 1.0), enc_skp(flags, 1), enc_wrax(FV1_REG_DACL, 0.0),
        });
        for (float input : {-0.25f, 0.25f}) {
            near(run_left(words, input, 0.0f), input, 1.0 / (1u << 23), "all SKP flags must hold");
        }
    }
    const auto zero_and_nonnegative = program({
        enc_rdax(FV1_REG_ADCL, 1.0), enc_skp(0x06u, 1), enc_sof(0.0, 0.5), enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(zero_and_nonnegative, 0.0f, 0.0f), 0.0, 0.0, "ZRO|GEZ skips zero");
    near(run_left(zero_and_nonnegative, 0.25f, 0.0f), 0.5, 0.0, "ZRO|GEZ does not skip positive");
}

void test_hardware_guard_bits() {
    const auto sof = program({
        enc_rdax(FV1_REG_ADCL, 1.0), enc_sof(-2.0, -1.0), enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(sof, -0.75f, 0.0f), 0.5, 0.0, "SOF saturates after offset");
    const auto rdax = program({
        enc_rdax(FV1_REG_ADCL, 1.0), enc_wrax(FV1_REG0, 0.0),
        enc_sof(0.0, 0.5), enc_rdax(FV1_REG0, -2.0), enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(rdax, 0.75f, 0.0f), -1.0, 0.0, "RDAX saturates after accumulate");
    const auto rdfx = program({
        enc_rdax(FV1_REG_ADCL, 1.0), enc_wrax(FV1_REG0, 0.0),
        enc_sof(0.0, -0.5), enc_rdfx(FV1_REG0, 0.75), enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(rdfx, 0.75f, 0.0f), -0.1875, 0.0, "RDFX retains guard bits in difference");

    // Delay MAC has the same final saturation: in G1 the product of -1
    // and a delay sample rounded to -1 must reach the adder as +1.
    const auto subtract_delay = program({
        enc_rdax(FV1_REG_ADCL, 1.0), enc_wra(0), enc_rdax(FV1_REG_ADCL, 1.0),
        0xc0000000u, enc_wrax(FV1_REG_DACL, 0.0), // RDA 0,-1
    });
    near(run_left(subtract_delay, -1.0f, 0.0f), 0.0, 0.0, "RDA cancels negative full scale exactly");
    for (uint32_t read : {0x80000000u, 0x80000001u}) { // RDA 0,-2; RMPA -2 (ADDR_PTR=0)
        const auto delay_mac = program({
            enc_rdax(FV1_REG_ADCL, 1.0), enc_wra(0), enc_rdax(FV1_REG_ADCL, 1.0),
            read, enc_wrax(FV1_REG_DACL, 0.0),
        });
        near(run_left(delay_mac, -0.75f, 0.0f), 0.75, 0.0, "delay read MAC saturates after addition");
    }
    const auto wrap = program({
        enc_rdax(FV1_REG_ADCL, 1.0), enc_wra(0), 0x00000000u, // RDA 0,0 loads LR
        enc_rdax(FV1_REG_ADCL, 1.0), 0x80000023u, // WRAP 1,-2
        enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(wrap, -0.75f, 0.0f), 0.75, 0.0, "WRAP saturates after adding LR");
}

void test_hardware_register_access() {
    for (unsigned reg : {FV1_REG_DACR, FV1_REG_ADDR_PTR}) {
        const auto words = program({
            enc_rdax(FV1_REG_ADCL, 1.0), enc_wrax(reg, 0.0),
            enc_rdax(reg, 1.0), enc_wrax(FV1_REG_DACL, 0.0),
        });
        near(run_left(words, 0.5f, 0.0f), 0.0, 0.0, "write-only register reads zero");
    }
    const auto adc = program({
        enc_rdax(FV1_REG_ADCR, 1.0), enc_wrax(FV1_REG_ADCL, 0.0),
        enc_rdax(FV1_REG_ADCL, 1.0), enc_wrax(FV1_REG_DACL, 0.0),
    });
    near(run_left(adc, 0.25f, 0.75f), 0.25, 0.0, "ADC latch is read-only");
    // Bank E/F: undocumented register indices return ACC, rather than a
    // separate scratch word. Read them using a multiply/accumulate.
    for (unsigned reg : {0x08u, 0x0fu, 0x13u, 0x19u, 0x1fu}) {
        const auto words = program({
            enc_rdax(FV1_REG_ADCL, 1.0), enc_rdax(reg, 1.0), enc_wrax(FV1_REG_DACL, 0.0),
        });
        near(run_left(words, 0.25f, 0.0f), 0.5, 0.0, "undocumented register reads ACC");
    }
}

void test_rmpa_address_field() {
    // Bank D1 and Thomson's 2018/2025 explanations: bits [22:8]
    // select an integer tap in the shared circular delay RAM.
    // asfv1 emits the zero middle field; the manual depicts 0x18.
    const auto words = program({
        enc_rdfx(FV1_REG_ADCL, 0), enc_wra(0),
        enc_rdfx(FV1_REG_ADCR, 0), enc_wrax(FV1_REG_ADDR_PTR, 0),
        0x40000001u, enc_wrax(FV1_REG_DACL, 0),
        0x40000301u, enc_wrax(FV1_REG_DACR, 0),
    });
    constexpr unsigned size = FV1_DELAY_WORDS;
    constexpr int32_t one = 1 << 23;
    // Exactly representable in all three delay modes, with high sample
    // index bits mixed in to distinguish widely separated taps.
    const auto signal = [](unsigned n) {
        return (static_cast<int32_t>(((n * 7919u) ^ (n >> 9u) ^ (n >> 15u)) & 511u) - 256) * 256;
    };
    for (auto mode : {FV1_DELAY_REFERENCE_16, FV1_DELAY_FULL_24, FV1_DELAY_FLOAT_14}) {
        fv1_config cfg{32768.0, mode};
        fv1_engine* e = fv1_create(&cfg);
        check(e != nullptr, "RMPA engine allocation");
        check(fv1_load_words(e, words.data(), words.size()) == FV1_OK, "RMPA program load");
        unsigned n = 0;
        const auto verify = [&](unsigned offset, unsigned fraction, bool negative) {
            const int32_t pointer = static_cast<int32_t>(offset * 256 + fraction) - (negative ? one : 0);
            const auto out = sample(e, static_cast<float>(signal(n) * lsb), static_cast<float>(pointer * lsb));
            const float expected = static_cast<float>(signal(n - offset) * lsb);
            check(out[0] == expected && out[1] == expected, "RMPA integer tap, sign, fraction and encoding");
            ++n;
        };
        // Fill the complete ring and check the wrap of its sample counter.
        for (unsigned i = 0; i < size; ++i) verify(0, 0, false);
        fv1_snapshot snapshot{};
        fv1_get_snapshot(e, &snapshot);
        check(snapshot.delay_pointer == 0, "RMPA circular pointer at full period");
        // Visit all 32768 offsets in both signs, varying the fractional byte.
        for (bool negative : {false, true}) {
            for (unsigned i = 0; i < size; ++i) {
                verify((i * 7919u) % size, i & 255u, negative);
            }
        }
        // Exhaust the fractional byte at the endpoints and sign boundary.
        for (unsigned offset : {0u, 1u, 0x3fffu, 0x4000u, 0x7fffu}) {
            for (bool negative : {false, true}) {
                for (unsigned fraction = 0; fraction < 256; ++fraction) {
                    verify(offset, fraction, negative);
                }
            }
        }
        fv1_destroy(e);
    }
}

void test_rmpa_latches() {
    const auto words = program({
        enc_rdfx(FV1_REG_ADCL, 0), enc_wra(0),       // memory[0] = 0.25
        enc_rdfx(FV1_REG_ADCR, 0), enc_wra(1),       // memory[1] = -0.5
        0x20u,                                     // RDA 1,0, LR = -0.5
        enc_or(0x8000ff), enc_wrax(FV1_REG_ADDR_PTR, 0),
        enc_sof(0, 0.0625),
        0x20000301u,                               // RMPA 0.5, ACC = 0.1875
        0x40000042u,                               // WRA 2,1, LR unchanged
        0x63u,                                     // WRAP 3,0, ACC = LR
        enc_wrax(FV1_REG_DACL, 0),
        0x20u,                                     // RDA 1,0, LR = -0.5
        0x00000001u,                               // RMPA 0 still replaces LR
        0x63u, enc_wrax(FV1_REG_DACR, 0),
    });
    fv1_engine* e = load(words);
    check(fv1_debug_begin_sample(e, 0.25f, -0.5f) == FV1_OK, "RMPA debug begin");
    fv1_trace trace{};
    do {
        check(fv1_debug_step_instruction(e, &trace) == FV1_OK, "RMPA debug step");
        if (trace.pc_before == 8) {
            check(trace.pacc_after == (1 << 19), "RMPA preserves incoming ACC in PACC");
            check(trace.acc_after == (3 << 19), "RMPA coefficient and accumulate");
            check(trace.lr_after == (1 << 21), "RMPA LR contains unscaled delay data");
        }
        if (trace.pc_before == 13) {
            check(trace.acc_after == 0 && trace.lr_after == (1 << 21), "RMPA zero coefficient loads LR");
        }
    } while (!trace.sample_finished);
    float left = 0, right = 0;
    check(fv1_debug_finish_sample(e, &left, &right) == FV1_OK, "RMPA debug finish");
    near(left, 0.25, 0, "WRAP sees unscaled RMPA LR after WRA");
    near(right, 0.25, 0, "WRAP sees LR from zero-coefficient RMPA");
    fv1_destroy(e);
}

// AN-0001: C=16384 changes the delay by one sample per sample period.
// The measured full-range ramp RDAL signal spans 0..0.5 (Bank C4).
void test_ramp_rate_and_range() {
    for (unsigned range_code = 0; range_code < 4; ++range_code) {
        const unsigned length = 4096u >> range_code;
        auto* e = load(program({
            enc_skp(0x10, 1), enc_wldr(0, -16384, range_code),
            enc_cho(cho_rdal, 2, cho_reg), enc_wrax(FV1_REG_DACL, 0),
        }));
        for (unsigned i = 0; i <= length; ++i) {
            near(sample(e)[0], static_cast<double>(i % length) / 8192.0, lsb, "ramp range and rate");
        }
        fv1_destroy(e);
    }
    // Both signs of the finest documented rate must keep their fractional
    // phase, even when RDAL cannot expose the lowest four phase bits yet.
    for (int rate : {-1, 1}) {
        auto* e = load(program({
            enc_skp(0x10, 1), enc_wldr(1, rate, 0),
            enc_cho(cho_rdal, 3, cho_reg), enc_wrax(FV1_REG_DACL, 0),
        }));
        near(sample(e)[0], 0, 0, "ramp starts at zero");
        for (unsigned i = 1; i <= 32; ++i) {
            const auto out = sample(e)[0];
            const unsigned pos = rate < 0 ? i : (4096u << 14u) - i;
            near(out, static_cast<double>(pos >> 4u) * lsb, 0, "ramp preserves low rate bits");
        }
        fv1_destroy(e);
    }

    auto* fine = load(program({enc_skp(0x10, 1), enc_wldr(0, -1, 0),
        enc_sof(0, 0.5), enc_cho(cho_sof, 2, cho_reg), enc_wrax(FV1_REG_DACL, 0)}));
    for (unsigned i = 0; i < 32; ++i) {
        near(sample(fine)[0], static_cast<double>(i) / 32768.0, lsb, "fractional ramp interpolation");
    }
    fv1_destroy(fine);

    // Bank D4: the raw -32768 rate code is accepted, even though the
    // documented pitch-down range normally stops at -16384.
    auto* e = load(program({enc_skp(0x10, 1), enc_wldr(0, -32768, 3),
        enc_cho(cho_rdal, 2, cho_reg), enc_wrax(FV1_REG_DACL, 0)}));
    for (unsigned i = 0; i <= 256; ++i) {
        near(sample(e)[0], static_cast<double>((i * 2u) % 512u) / 8192.0, lsb, "raw negative ramp rate");
    }
    fv1_destroy(e);
}

// The manufacturer illustrates a trapezoid in AN-0001 p.7, and hardware
// observations on the Spin forum place the zero portions at each outer 1/8.
void test_ramp_crossfade() {
    auto* e = load(program({
        enc_skp(0x10, 1), enc_wldr(0, -16384, 0),
        enc_sof(0, 0.5), enc_cho(cho_sof, 2, cho_reg | cho_na), enc_wrax(FV1_REG_DACL, 0),
        enc_sof(0, 0.5), enc_cho(cho_sof, 2, cho_na | cho_compc), enc_wrax(FV1_REG_DACR, 0),
    }));
    for (unsigned i = 0; i <= 4096; ++i) {
        const double phase = static_cast<double>(i) / 4096.0;
        const double distance = std::min(phase, 1.0 - phase);
        const double mix = std::clamp((distance - 0.125) * 4.0, 0.0, 1.0);
        const auto out = sample(e);
        near(out[0], mix * 0.5, lsb, "ramp crossfade trapezoid");
        near(out[1], (1.0 - mix) * 0.5, lsb, "complementary crossfade");
    }
    fv1_destroy(e);
}

// Frank Thomson's 2022 clarification: a CHO RDA/SOF access without REG
// retains the captured output until another REG, across sample boundaries.
void test_cho_capture() {
    auto* e = load(program({
        enc_skp(0x10, 1), enc_wldr(0, -8192, 0),
        enc_rdfx(FV1_REG_ADCL, 0), enc_skp(1, 3),
        enc_sof(0, 0.5), enc_cho(cho_sof, 2, cho_reg), enc_skp(0, 2),
        enc_sof(0, 0.5), enc_cho(cho_sof, 2, 0), enc_wrax(FV1_REG_DACL, 0),
    }));
    near(sample(e, 0.25f)[0], 0, lsb, "capture initial ramp");
    near(sample(e, 0.25f)[0], 0.25, lsb, "capture half-sample ramp");
    near(sample(e, -0.25f)[0], 0.25, lsb, "capture persists across sample boundary");
    near(sample(e, -0.25f)[0], 0.25, lsb, "capture stays fixed");
    near(sample(e, 0.25f)[0], 0, lsb, "new REG replaces captured ramp");
    fv1_reset(e, 1);
    near(sample(e, -0.25f)[0], 0, lsb, "capture cleared by reset");
    fv1_destroy(e);

    // Capturing COS selects the waveform before the register. A later
    // access with no REG must continue to use that captured value.
    e = load(program({enc_wlds(0, 0, 3),
        enc_sof(0, 0.5), enc_cho(cho_sof, 0, cho_cos | cho_reg), enc_wrax(FV1_REG_DACL, 0),
        enc_sof(0, 0.5), enc_cho(cho_sof, 0, 0), enc_wrax(FV1_REG_DACR, 0)}));
    const auto frame = sample(e);
    check(frame[0] != 0 && frame[0] == frame[1], "REG retains selected sine/cosine component");
    fv1_destroy(e);
}

void test_cho_pointer_and_flags() {
    // Two interpolations over distinct memory cells, using the ramp
    // half-range pointer and the direct pointer respectively.
    const auto words = program({
        enc_wldr(0, 0, 3),
        enc_sof(0, 0.25), enc_wra(100), enc_sof(0, 0.75), enc_wra(356),
        enc_cho(cho_rda, 2, cho_rptr2 | cho_reg | cho_compc, 100), enc_wrax(FV1_REG_DACL, 0),
        enc_cho(cho_rda, 2, cho_compc, 100), enc_wrax(FV1_REG_DACR, 0),
    });
    auto* e = load(words);
    auto out = sample(e);
    near(out[0], 0.75, lsb, "second ramp pointer");
    near(out[1], 0.25, lsb, "first ramp pointer retained");
    fv1_destroy(e);

    // COMPA is one's complement of the integer address. Its coefficient
    // is unchanged; the complementary weight belongs on the second tap
    // (Spin Semiconductor Coding Examples, Chorus).
    const auto sine = program({
        enc_wlds(0, 0, 3),
        enc_sof(0, 0.25), enc_wra(100), enc_sof(0, 0.75), enc_wra(101),
        enc_cho(cho_rda, 0, cho_cos | cho_reg | cho_compa, 100),
        enc_cho(cho_rda, 0, cho_cos | cho_compa | cho_compc, 101), enc_wrax(FV1_REG_DACL, 0),
    });
    near(run_left(sine, 0, 0), 0.625, 2 * lsb, "COMPA mirrors fractional delay");

    const auto sof = program({enc_wldr(0, 0, 3), enc_sof(0, 0.25),
        enc_cho(cho_sof, 2, cho_reg | cho_compc, 0xc000), enc_wrax(FV1_REG_DACL, 0)});
    near(run_left(sof, 0, 0), -0.25, lsb, "CHO SOF signed offset");
}

void test_ramp_jam() {
    auto* e = load(program({enc_skp(0x10, 2), enc_wldr(0, -16384, 3), enc_wldr(1, -16384, 3),
        enc_rdfx(FV1_REG_ADCL, 0), enc_skp(1, 1), 0x000000d3u, // JAM RMP1
        enc_cho(cho_rdal, 2, cho_reg), enc_wrax(FV1_REG_DACL, 0),
        enc_cho(cho_rdal, 3, cho_reg), enc_wrax(FV1_REG_DACR, 0)}));
    sample(e, -0.25f);
    auto out = sample(e, -0.25f);
    near(out[0], 1.0 / 8192.0, lsb, "first ramp advances");
    check(out[0] == out[1], "both ramps advance independently");
    out = sample(e, 0.25f);
    near(out[0], 2.0 / 8192.0, lsb, "JAM preserves other ramp");
    near(out[1], 0, 0, "JAM resets selected ramp");
    out = sample(e, -0.25f);
    near(out[1], 1.0 / 8192.0, lsb, "jammed ramp resumes");
    fv1_destroy(e);
}

void test_sine_control_bits() {
    // AN-0001 maps rate to ACC[22:14] and amplitude to ACC[22:8].
    auto* e = load(program({
        enc_or(0x8000ff), enc_wrax(FV1_REG_SIN0_RATE, 0),
        enc_or(0xffffff), enc_wrax(FV1_REG_SIN0_RANGE, 0),
        enc_cho(cho_rdal, 0, cho_reg), enc_wrax(FV1_REG_DACL, 0),
        enc_cho(cho_rdal, 0, cho_cos | cho_reg), enc_wrax(FV1_REG_DACR, 0),
    }));
    for (int i = 0; i < 10; ++i) {
        const auto out = sample(e);
        near(out[0], 0, lsb, "unused SIN rate bits ignored");
        near(out[1], -32767.0 / 32768.0, lsb, "unused SIN range bits ignored");
    }
    fv1_destroy(e);
}

void test_raw_lfo_flags() {
    // Bank D2: the ordinary RDAL encoding includes REG. COMPA and COMPC
    // must not change the raw SIN/COS output; only COS selects quadrature.
    const auto words = program({
        enc_wlds(0, 0, 32767),
        enc_cho(cho_rdal, 0, cho_cos | cho_reg | cho_compa | cho_compc), enc_wrax(FV1_REG_DACL, 0),
        enc_cho(cho_rdal, 0, cho_cos | cho_reg), enc_wrax(FV1_REG_DACR, 0),
    });
    auto* e = load(words);
    const auto out = sample(e);
    check(out[0] == out[1] && std::abs(out[0]) > 0.99f, "RDAL cosine ignores unrelated flags");
    fv1_destroy(e);

    // Bank D2 tested this raw machine word with an initially cleared ACC.
    // Its external output must be zero even though a live cosine exists.
    const auto no_reg = program({enc_wlds(0, 0, 32767),
        enc_cho(cho_rdal, 0, cho_cos), enc_wrax(FV1_REG_DACL, 0)});
    near(run_left(no_reg, 0, 0), 0, 0, "RDAL without REG does not output the LFO");
    const auto no_reg_nonzero = program({enc_wlds(0, 0, 32767), enc_sof(0, 0.25),
        enc_cho(cho_rdal, 0, cho_cos), enc_wrax(FV1_REG_DACL, 0)});
    near(run_left(no_reg_nonzero, 0, 0), 0, 0, "noncanonical RDAL approximation clears ACC");

    // Bank D3: unrelated flags on a ramp RDAL do not select XFADE or the
    // second ramp. Both output channels read the same live phase.
    e = load(program({enc_skp(0x10, 1), enc_wldr(1, -16384, 0),
        enc_cho(cho_rdal, 3, cho_reg | cho_compa | cho_compc | cho_rptr2 | cho_na), enc_wrax(FV1_REG_DACL, 0),
        enc_cho(cho_rdal, 3, cho_reg), enc_wrax(FV1_REG_DACR, 0)}));
    for (unsigned i = 0; i < 4096; ++i) {
        const auto frame = sample(e);
        near(frame[0], static_cast<double>(i) / 8192.0, lsb, "RDAL ramp flags ignored");
        check(frame[0] == frame[1], "RDAL reads the same live ramp phase");
    }
    fv1_destroy(e);
}

// AN-0001's two-integrator sine frequency formula, independent of the
// undocumented exact integrator rounding and within-sample update slot.
void test_sine_frequency() {
    for (unsigned rate : {125u, 500u}) {
        auto* e = load(program({enc_skp(0x10, 1), enc_wlds(0, rate, 32767),
            enc_cho(cho_rdal, 0, cho_reg), enc_wrax(FV1_REG_DACL, 0)}));
        const double period = 2.0 * std::numbers::pi * 131072.0 / rate;
        unsigned previous_crossing = 0;
        unsigned crossings = 0;
        float previous = 0, low = 1, high = -1;
        for (unsigned i = 0; i < unsigned(4 * period); ++i) {
            const float value = sample(e)[0];
            low = std::min(low, value);
            high = std::max(high, value);
            if (previous <= 0 && value > 0) {
                if (crossings != 0) {
                    near(static_cast<float>(i - previous_crossing), period, 4.0, "SIN rate formula");
                }
                previous_crossing = i;
                ++crossings;
            }
            previous = value;
        }
        check(crossings >= 3 && low < -0.99f && high > 0.99f, "SIN oscillates at full range");
        fv1_destroy(e);
    }
}

// The pitch-transposition sequence from AN-0001, also exercised on silicon
// by Bank G7. Use a tone whose period divides the half-range offset so the
// two independently interpolated taps have coherent phase.
void test_pitch_transposition() {
    for (const int rate : {-8192, 16384}) {
        auto* e = load(program({
            enc_skp(0x10, 1), enc_wldr(0, rate, 0),
            enc_rdfx(FV1_REG_ADCL, 0), enc_wra(0),
            enc_cho(cho_rda, 2, cho_reg | cho_compc, 0), enc_cho(cho_rda, 2, 0, 1), enc_wra(4096),
            enc_cho(cho_rda, 2, cho_rptr2 | cho_compc, 0), enc_cho(cho_rda, 2, cho_rptr2, 1),
            enc_cho(cho_sof, 2, cho_na | cho_compc), enc_cho(cho_rda, 2, cho_na, 4096),
            enc_wrax(FV1_REG_DACL, 0),
        }));
        float previous = 0;
        unsigned crossings = 0;
        double energy = 0;
        constexpr unsigned warmup = 8192, frames = 8192;
        for (unsigned i = 0; i < warmup + frames; ++i) {
            const float input = static_cast<float>(0.25 * std::sin(2.0 * std::numbers::pi * (i % 64u) / 64.0));
            const float output = sample(e, input)[0];
            if (i >= warmup) {
                if (previous <= 0 && output > 0) ++crossings;
                energy += double(output) * output;
            }
            previous = output;
        }
        const unsigned expected = rate > 0 ? 256u : 64u;
        check(crossings >= expected - 1u && crossings <= expected + 1u, "octave pitch ratio");
        near(static_cast<float>(energy / frames), 0.25 * 0.25 / 2.0, 0.001, "pitch crossfade signal energy");
        fv1_destroy(e);
    }
}
}

int main() {
    test_rdax_and_register_coefficient();
    test_rdfx_documented_filter_form();
    test_mulx_fractional_product();
    test_filter_write_guard_bits();
    test_mulx_register_precision();
    test_maxx_magnitude();
    test_log_exp_documented_scaling();
    test_log_exp_range_and_precision();
    test_log_exp_final_saturation();
    test_hardware_skip_conditions();
    test_hardware_guard_bits();
    test_hardware_register_access();
    test_rmpa_address_field();
    test_rmpa_latches();
    test_ramp_rate_and_range();
    test_ramp_crossfade();
    test_cho_capture();
    test_cho_pointer_and_flags();
    test_ramp_jam();
    test_sine_control_bits();
    test_raw_lfo_flags();
    test_sine_frequency();
    test_pitch_transposition();
    std::cout << "Phase 5C specification-derived instruction contract tests: PASS\n";
    return 0;
}
