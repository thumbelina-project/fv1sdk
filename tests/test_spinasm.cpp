#include <fv1/spinasm.hpp>

#include <array>
#include <cstdint>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}
}

int main() {
    const std::string source = R"(
; exercise labels, MEM/EQU, aliases and expression forms
BUF MEM 32
GAIN EQU 0.5
start:
RDAX ADCL, 1.0
SOF GAIN, 0.0
WRA BUF, 0.0
RDA BUF#, 0.25
WRAX DACL, 0
LDAX ADCR
WRAX DACR, 0
SKP RUN, done
NOP
done:
)";

    const auto result = fv1::spinasm::compile(source);
    check(result.image.size() == 512, "compiler must emit exactly 512 bytes");
    check(result.instruction_count == 9, "instruction count");
    check(result.highest_delay_address == 32, "highest delay address");
    check(result.image[0] != 0 || result.image[1] != 0 || result.image[2] != 0 || result.image[3] != 0x11,
          "first instruction should not be NOP padding");
    check(result.image[508] == 0 && result.image[509] == 0 && result.image[510] == 0 && result.image[511] == 0x11,
          "last word should be NOP padding");

    // Two adjacent buffers occupy the entire 32K ring, including both
    // endpoints. Use the same address scaling as Spin's delay examples.
    // These words match the hardware-test assembler asfv1 -s.
    const auto indirect = fv1::spinasm::compile(R"(
MEM FIRST 7
MEM SECOND 32759
OR SECOND*256
WRAX ADDR_PTR,0
RMPA 1.0
OR SECOND#*256
WRAX ADDR_PTR,0
RMPA -2.0
RMPA 0.001953125
RMPA 1.998046875
)");
    constexpr std::array<std::uint32_t, 8> expected{
        0x0008000fu, 0x00000306u, 0x40000001u,
        0x7fff000fu, 0x00000306u, 0x80000001u, 0x00200001u, 0x7fe00001u,
    };
    check(indirect.highest_delay_address == 32767, "full 32K delay buffer");
    for (std::size_t i = 0; i < expected.size(); ++i) {
        std::uint32_t word = 0;
        for (std::size_t b = 0; b < 4; ++b) word = (word << 8) | indirect.image[i * 4 + b];
        check(word == expected[i], "RMPA indirect address and coefficient encoding");
    }

    try {
        (void)fv1::spinasm::compile("RDAX ADCL, 1.0\nNOPE REG0, 1.0\n");
        check(false, "invalid mnemonic must throw");
    } catch (const fv1::spinasm::CompileError& error) {
        check(error.line() == 2, "compile diagnostic must preserve line number");
        check(std::string(error.what()).find("unsupported mnemonic NOPE") != std::string::npos,
              "compile diagnostic should name invalid mnemonic");
    }

    try {
        (void)fv1::spinasm::compile("SKP RUN, backwards\nbackwards:\nNOP\n");
    } catch (...) {
        check(false, "forward zero-offset label should compile");
    }

    if (failures == 0) std::cout << "fv1-spinasm native compiler tests passed\n";
    return failures == 0 ? 0 : 1;
}
