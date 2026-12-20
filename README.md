# FV1SDK

Portable FV-1 emulation SDK and native SpinASM compiler.

FV1SDK is the authoritative virtual-chip layer for the Roth Amplification
FV-1 software family. It is deliberately independent of GUI frameworks,
operating-system audio APIs, plugin APIs, host-rate SRC libraries and product
frontends.

## Provenance

This standalone repository was extracted from:

- source repository: `Roth-Amplification-Ltd/Spin-FV-1-Emulator`
- source commit: `c85e6702b1392cf609aec4e22ad0985e4a4cc534`
- source commit subject: `Complete macOS Phase 8D release gate`

The extraction changes repository ownership/layout, not emulator semantics.

## Public installed contract

Installed consumers receive:

- `FV1SDK::sdk`
- `<fv1/sdk.h>`
- `<fv1/sdk_debug.h>`
- `<fv1/sdk.hpp>`
- `<fv1/module.modulemap>`

The installed ABI remains the narrow `fv1_sdk_*` C surface.

The fixed-point LOG/EXP tables in `src/core/log_exp_tables.h` are generated
with the pinned SN dependency in `tools/log-exp-tables`. The SDK compiles
the checked-in tables directly. See the [hardware emulation contract](docs/HARDWARE-EMULATION-CONTRACT.md)
for the mathematical model, its precision and the regeneration command.

## Source-tree development targets

For migration/testing only, a source checkout also exposes:

- `FV1SDK::core_internal`
- `FV1SDK::spinasm_internal`

These C++ targets are not installed and are not stable API/ABI promises.

## Build

```bash
cmake -S . -B build   -DCMAKE_BUILD_TYPE=Release   -DFV1SDK_BUILD_TESTS=ON

cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Install

```bash
cmake --install build --prefix "$PWD/_install"
```

External CMake consumers:

```cmake
find_package(FV1SDK CONFIG REQUIRED)
target_link_libraries(MyHost PRIVATE FV1SDK::sdk)
```

## Family architecture

```text
                         FV1SDK
                       /        \
                      /          \
                     v            v
        Spin-FV-1-Emulator    FV1PluginCore
                                   |
                                   v
                           Native plugin family
```

FV1SDK owns the virtual chip and compiler. Host audio, sample-rate conversion,
DAW integration, UI and product behavior belong above this boundary.
