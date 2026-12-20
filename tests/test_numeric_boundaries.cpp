#include <fv1/fv1.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {

[[noreturn]] void fail(const std::string& text) {
    std::cerr << "FAIL: " << text << "\n";
    std::exit(1);
}
void check(bool condition, const std::string& text) { if (!condition) fail(text); }

std::uint32_t enc_rdax(unsigned reg, double coeff) {
    const int c = static_cast<int>(std::llround(coeff * 16384.0));
    return (static_cast<std::uint32_t>(c) & 0xffffu) << 16u |
           ((reg & 0x3fu) << 5u) | 0x04u;
}
std::uint32_t enc_wrax(unsigned reg, double coeff) {
    const int c = static_cast<int>(std::llround(coeff * 16384.0));
    return (static_cast<std::uint32_t>(c) & 0xffffu) << 16u |
           ((reg & 0x3fu) << 5u) | 0x06u;
}
std::uint32_t enc_wra(unsigned address, double coeff) {
    const int c = static_cast<int>(std::llround(coeff * 512.0));
    return (static_cast<std::uint32_t>(c) & 0x7ffu) << 21u |
           ((address & 0x7fffu) << 5u) | 0x02u;
}
std::uint32_t enc_sof(double coeff, double offset) {
    const int c = static_cast<int>(std::llround(coeff * 16384.0));
    const int d = static_cast<int>(std::llround(offset * 1024.0));
    return (static_cast<std::uint32_t>(c) & 0xffffu) << 16u |
           (static_cast<std::uint32_t>(d) & 0x7ffu) << 5u | 0x0du;
}
std::uint32_t enc_xor(std::uint32_t mask) { return ((mask & 0xffffffu) << 8u) | 0x10u; }

std::array<std::uint32_t, FV1_PROGRAM_WORDS> make_program(std::initializer_list<std::uint32_t> code) {
    std::array<std::uint32_t, FV1_PROGRAM_WORDS> words{};
    words.fill(0x00000011u);
    std::size_t i = 0;
    for (const auto word : code) words[i++] = word;
    return words;
}

fv1_engine* load(const std::array<std::uint32_t, FV1_PROGRAM_WORDS>& words, fv1_delay_model model) {
    fv1_config cfg{32768.0, model};
    fv1_engine* e = fv1_create(&cfg);
    check(e != nullptr, "create");
    check(fv1_load_words(e, words.data(), words.size()) == FV1_OK, "load");
    return e;
}

void test_time_coordinates_and_digest() {
    auto words = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_wrax(FV1_REG_DACL, 0.0)});
    fv1_engine* e = load(words, FV1_DELAY_FULL_24);
    check(fv1_debug_begin_sample(e, 0.25f, 0.0f) == FV1_OK, "begin");
    fv1_trace trace{};
    check(fv1_debug_step_instruction(e, &trace) == FV1_OK, "step");
    check(trace.sample_index == 0 && trace.instruction_index == 0, "first trace time coordinate");
    fv1_snapshot snap{};
    fv1_get_snapshot(e, &snap);
    check(snap.sample_counter == 0 && snap.instruction_counter == 1, "snapshot instruction coordinate");
    while (!trace.sample_finished) check(fv1_debug_step_instruction(e, &trace) == FV1_OK, "finish steps");
    fv1_get_snapshot(e, &snap);
    check(snap.sample_counter == 1 && snap.instruction_counter == 0, "sample counter increments exactly once");
    fv1_state_digest first{};
    check(fv1_get_state_digest(e, &first) == FV1_OK, "state digest");
    fv1_reset(e, 1);
    check(fv1_debug_begin_sample(e, 0.25f, 0.0f) == FV1_OK, "repeat begin");
    do { check(fv1_debug_step_instruction(e, &trace) == FV1_OK, "repeat step"); } while (!trace.sample_finished);
    fv1_state_digest second{};
    check(fv1_get_state_digest(e, &second) == FV1_OK, "repeat digest");
    check(first.architectural_hash == second.architectural_hash && first.delay_hash == second.delay_hash,
          "identical state/input is deterministic");
    fv1_destroy(e);
}

void test_delay_quantization_boundary() {
    auto words = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_wra(0, 0.0)});
    fv1_engine* reduced = load(words, FV1_DELAY_REFERENCE_16);
    fv1_engine* full = load(words, FV1_DELAY_FULL_24);
    float out_l = 0.0f, out_r = 0.0f;
    constexpr float input = 0.1234567f;
    check(fv1_process_sample(reduced, input, 0.0f, &out_l, &out_r) == FV1_OK, "reduced process");
    check(fv1_process_sample(full, input, 0.0f, &out_l, &out_r) == FV1_OK, "full process");
    std::int32_t reduced_word = 0, full_word = 0;
    check(fv1_read_delay_word(reduced, 0, &reduced_word) == FV1_OK, "reduced read");
    check(fv1_read_delay_word(full, 0, &full_word) == FV1_OK, "full read");
    check((reduced_word & 0xff) == 0, "reference delay model clears lower eight datapath bits");
    check(reduced_word != full_word, "diagnostic full-24 model preserves extra precision");
    fv1_destroy(reduced);
    fv1_destroy(full);
}

void test_compressed_delay() {
    // LDAX ADCL; WRA 0,0; RDA 0,1; WRAX DACL,0.
    const auto words = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_wra(0, 0.0),
                                     0x40000000u, enc_wrax(FV1_REG_DACL, 0.0)});
    fv1_engine* e = load(words, FV1_DELAY_FLOAT_14);
    constexpr int32_t scale = 1 << 23;
    float left = 0, right = 0;
    auto store = [&](int32_t input) {
        check(fv1_process_sample(e, static_cast<float>(input) / scale, 0, &left, &right) == FV1_OK,
              "compressed delay process");
        fv1_snapshot snap{};
        fv1_get_snapshot(e, &snap);
        const uint32_t address = (snap.delay_pointer + 1u) & (FV1_DELAY_WORDS - 1u);
        int32_t word = 0;
        check(fv1_read_delay_word(e, address, &word) == FV1_OK, "compressed delay inspection");
        check(word == snap.lr && word == static_cast<int32_t>(left * scale), "delay inspection agrees with RDA and LR");
        return word;
    };

    int32_t worst_error = 0, worst_corrected_error = 0;
    auto verify = [&](int32_t input) {
        // Independent expected quantization: find the smallest integer step
        // that fits the signed eleven-bit normalized value, then truncate.
        int32_t quantum = 1;
        while (input < -1024 * quantum || input >= 1024 * quantum) quantum *= 2;
        const int32_t remainder = ((input % quantum) + quantum) % quantum;
        const int32_t stored = store(input);
        check(stored == input - remainder, "compressed delay quantization");
        const int32_t error = input - stored;
        worst_error = std::max(worst_error, error);
        const int32_t corrected_error = error - store(error);
        worst_corrected_error = std::max(worst_corrected_error, corrected_error);
        check(corrected_error >= 0 && corrected_error < 8, "two-word delay precision");
    };

    // Cover every normalized mantissa for each exponent, both edges of each
    // quantization interval, the unnormalized range, and both Q1.23 extremes.
    for (int32_t quantum = 1; quantum <= 8192; quantum *= 2) {
        for (int32_t mantissa = -1024; mantissa < 1024; ++mantissa) {
            verify(mantissa * quantum);
            if (quantum > 1) verify(mantissa * quantum + quantum - 1);
        }
    }
    check(worst_error == 8191 && worst_corrected_error == 7, "measured delay precision bounds (G0/G1)");

    fv1_reset(e, 1);
    fv1_state_digest empty{};
    check(fv1_get_state_digest(e, &empty) == FV1_OK, "empty delay digest");
    check(store(1234567) == 1232896, "write compressed delay at address zero");
    fv1_state_digest written{};
    check(fv1_get_state_digest(e, &written) == FV1_OK && written.delay_hash != empty.delay_hash,
          "digest observes compressed delay write");
    fv1_reset(e, 0);
    int32_t word = 0;
    check(fv1_read_delay_word(e, 0, &word) == FV1_OK && word == 1232896, "reset preserves compressed delay");
    fv1_reset(e, 1);
    check(fv1_read_delay_word(e, 0, &word) == FV1_OK && word == 0, "reset clears compressed delay");
    check(fv1_get_state_digest(e, &written) == FV1_OK && written.delay_hash == empty.delay_hash,
          "cleared delay digest");
    fv1_destroy(e);

    // Bank G1's error cancellation, including the negative full-scale
    // expansion where early RDA saturation used to lose an extra LSB.
    const auto corrected = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_wra(0, 1.0),
                                         0xc0000000u, enc_wra(1, 0.0), // RDA 0,-1; WRA 1,0
                                         0x40000000u, 0x40000020u, // RDA 0,1; RDA 1,1
                                         enc_wrax(FV1_REG_DACL, 0.0)});
    e = load(corrected, FV1_DELAY_FLOAT_14);
    for (int32_t input : {-8388608, -8381592, -8381591, -1048577, -1025, 0, 1025, 8388607}) {
        check(fv1_process_sample(e, static_cast<float>(input) / scale, 0, &left, &right) == FV1_OK,
              "two-word delay process");
        const int32_t error = input - static_cast<int32_t>(left * scale);
        check(error >= 0 && error < 8, "two-word delay through the instruction path");
    }
    fv1_destroy(e);
}

void test_saturation_and_bitwise_edges() {
    auto positive = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_sof(1.9999, 0.0), enc_wrax(FV1_REG_DACL, 0.0)});
    fv1_engine* e = load(positive, FV1_DELAY_FULL_24);
    float left = 0.0f, right = 0.0f;
    check(fv1_process_sample(e, 0.75f, 0.0f, &left, &right) == FV1_OK, "positive saturation");
    fv1_snapshot snap{}; fv1_get_snapshot(e, &snap);
    check(snap.regs[FV1_REG_DACL] == 0x7fffff, "positive saturation clamps at Q1.23 maximum");
    fv1_destroy(e);

    auto negative = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_sof(1.9999, 0.0), enc_wrax(FV1_REG_DACL, 0.0)});
    e = load(negative, FV1_DELAY_FULL_24);
    check(fv1_process_sample(e, -0.75f, 0.0f, &left, &right) == FV1_OK, "negative saturation");
    fv1_get_snapshot(e, &snap);
    check(snap.regs[FV1_REG_DACL] == -0x800000, "negative saturation clamps at Q1.23 minimum");
    fv1_destroy(e);

    auto invert = make_program({enc_rdax(FV1_REG_ADCL, 1.0), enc_xor(0xffffffu), enc_wrax(FV1_REG_DACL, 0.0)});
    e = load(invert, FV1_DELAY_FULL_24);
    check(fv1_process_sample(e, 0.0f, 0.0f, &left, &right) == FV1_OK, "xor process");
    fv1_get_snapshot(e, &snap);
    check(snap.regs[FV1_REG_DACL] == -1, "XOR all ones is 24-bit ones-complement NOT");
    fv1_destroy(e);
}

void test_pot_code_endpoints() {
    auto words = make_program({0x00000205u, enc_wrax(FV1_REG_DACL, 0.0)}); // LDAX POT0
    fv1_engine* e = load(words, FV1_DELAY_FULL_24);
    float left = 0.0f, right = 0.0f;
    for (int32_t code = 0; code <= 511; ++code) {
        const int32_t other = (code * 73) % 512;
        fv1_reset(e, 1);
        fv1_set_pots(e, static_cast<float>(code) / 511.0f,
                     static_cast<float>(511 - code) / 511.0f,
                     static_cast<float>(other) / 511.0f);
        check(fv1_process_sample(e, 0.0f, 0.0f, &left, &right) == FV1_OK, "initial POT sample");
        fv1_snapshot snap{};
        fv1_get_snapshot(e, &snap);
        check(snap.regs[FV1_REG_POT0] == (code << 14) &&
              snap.regs[FV1_REG_POT1] == ((511 - code) << 14) &&
              snap.regs[FV1_REG_POT2] == (other << 14), "all 512 codes in each ADC");
        check(left == static_cast<float>(code) / 512.0f, "POT S.23 register read");
    }
    fv1_destroy(e);
}

void test_pot_filter_and_hysteresis() {
    const auto words = make_program({
        0x00000205u, enc_wrax(FV1_REG_DACL, 0), // LDAX POT0
        0x00000225u, enc_wrax(FV1_REG_DACR, 0), // LDAX POT1
    });
    const auto codes = [](const fv1_engine* e) {
        fv1_snapshot snap{};
        fv1_get_snapshot(e, &snap);
        return std::array<int32_t, 3>{
            snap.regs[FV1_REG_POT0] / 16384, snap.regs[FV1_REG_POT1] / 16384,
            snap.regs[FV1_REG_POT2] / 16384,
        };
    };
    constexpr size_t tau = 4096;
    fv1_engine* running = load(words, FV1_DELAY_FULL_24);
    // The control clock is independent of the configured sample rate
    // and may tick before any program has been loaded.
    fv1_config config{48000.0, FV1_DELAY_FULL_24};
    fv1_engine* idle = fv1_create(&config);
    check(idle != nullptr, "POT idle engine");
    for (auto* e : {running, idle}) {
        fv1_set_pots(e, 0, 1, 0.5f);
        check(fv1_advance_pots(e, 1) == FV1_OK, "settle initial POT values");
        check(codes(e) == std::array<int32_t, 3>{0, 511, 256}, "initial POT endpoints and midpoint");
        fv1_set_pots(e, 1, 0, 0.5f);
    }
    float left = 0, right = 0;
    std::array<int32_t, 3> previous{0, 511, 256};
    for (size_t i = 1; i <= 8 * tau; ++i) {
        check(fv1_process_sample(running, 0, 0, &left, &right) == FV1_OK, "POT dynamic process");
        const auto current = codes(running);
        check(current[0] >= previous[0] && current[0] <= previous[0] + 1 &&
              current[1] <= previous[1] && current[1] >= previous[1] - 1 &&
              current[2] == 256, "independent monotonic POT filters");
        check(left == static_cast<float>(current[0]) / 512.0f &&
              right == static_cast<float>(current[1]) / 512.0f, "POT latched outputs");
        previous = current;
        if (i % tau == 0) {
            check(fv1_advance_pots(idle, tau) == FV1_OK, "POT clocks without DSP execution");
            check(codes(idle) == current, "POT-only advancement agrees with normal execution");
            if (i == tau) {
                check(current == std::array<int32_t, 3>{323, 188, 256}, "one time constant, 63 percent response");
                check(fv1_load_words(idle, words.data(), words.size()) == FV1_OK, "POT program selection");
                check(codes(idle) == current, "POT converter state survives program change");
                check(fv1_load_words(running, words.data(), words.size()) == FV1_OK, "running program selection");
                check(codes(running) == current, "running POT history survives program change");
            }
        }
    }
    check(previous == std::array<int32_t, 3>{511, 0, 256}, "POT filters reach endpoints");
    fv1_snapshot snap{};
    fv1_get_snapshot(idle, &snap);
    check(snap.sample_counter == 0 && snap.delay_pointer == 0, "POT clock leaves DSP time and memory pointer fixed");
    fv1_destroy(idle);

    // Agreed hysteresis band: upward transition at k+0.75 and
    // downward transition at k+0.25, in units of one ADC code.
    fv1_set_pots(running, 100.0f / 511, 0, 0);
    fv1_reset(running, 1);
    check(fv1_advance_pots(running, 1) == FV1_OK, "reset to settled POT");
    const auto hold = [&](float target, int32_t expected) {
        fv1_set_pots(running, target / 511, 0, 0);
        check(fv1_advance_pots(running, 8 * tau) == FV1_OK, "settling around threshold");
        check(codes(running)[0] == expected, "POT hysteresis depends on approach direction");
    };
    hold(100.6f, 100);
    hold(100.8f, 101);
    hold(100.4f, 101);
    hold(100.2f, 100);
    // Repeated noise around the nominal midpoint cannot toggle the code.
    for (int i = 0; i < 128; ++i) {
        fv1_set_pots(running, (i % 2 ? 100.6f : 100.4f) / 511, 0, 0);
        check(fv1_advance_pots(running, 512) == FV1_OK && codes(running)[0] == 100, "POT noise rejection");
    }
    fv1_state_digest before{}, after{};
    check(fv1_get_state_digest(running, &before) == FV1_OK, "POT initial digest");
    fv1_set_pots(running, 1, 0, 0);
    check(fv1_get_state_digest(running, &after) == FV1_OK &&
          after.architectural_hash != before.architectural_hash, "digest includes pending POT target");
    check(fv1_debug_begin_sample(running, 0, 0) == FV1_OK, "POT debug sample");
    const auto latched = codes(running);
    fv1_set_pots(running, 0, 1, 1);
    check(fv1_advance_pots(running, tau) == FV1_ERROR_BAD_STATE, "POT advance during debug sample rejected");
    fv1_trace trace{};
    do {
        check(fv1_debug_step_instruction(running, &trace) == FV1_OK, "POT debug step");
        check(codes(running) == latched, "POT values fixed throughout sample");
    } while (!trace.sample_finished);
    fv1_destroy(running);
}

} // namespace

int main() {
    test_time_coordinates_and_digest();
    test_delay_quantization_boundary();
    test_compressed_delay();
    test_saturation_and_bitwise_edges();
    test_pot_code_endpoints();
    test_pot_filter_and_hysteresis();
    std::cout << "Phase 5C numeric/time/state boundary tests: PASS\n";
    return 0;
}
