# FV1SDK Repository Migration

Initial source: Spin-FV-1-Emulator commit `c85e6702b1392cf609aec4e22ad0985e4a4cc534`.

## Stage 0 — standalone SDK

- [x] Extract virtual-chip implementation.
- [x] Extract native SpinASM compiler.
- [x] Extract public SDK headers/package metadata.
- [x] Extract SDK ABI/export/consumer tests.
- [x] Keep private source-level core/compiler targets non-installed.
- [ ] Validate Debug and Release builds.
- [ ] Validate installed-package consumer.
- [ ] Validate cross-language consumers.
- [ ] Push standalone FV1SDK repository.

## Stage 1 — FV1PluginCore consumer migration

- [ ] Point source-development override at sibling FV1SDK checkout.
- [ ] Keep `find_package(FV1SDK CONFIG REQUIRED)` as installed-package path.
- [ ] Re-run FV1PluginCore v0.1 validation matrix.
- [ ] Re-run external installed-package consumer gate.

## Stage 2 — Spin-FV-1-Emulator consumer migration

- [ ] Add an FV1SDK source dependency mode.
- [ ] Stop defining local `fv1-core`, `fv1-spinasm`, and `fv1-sdk` targets.
- [ ] Use FV1SDK source-tree internal targets only for legacy development tools.
- [ ] Keep Windows and Apple product frontends on public `FV1SDK::sdk`.
- [ ] Run full Linux/Windows/Apple/release gates.

## Stage 3 — ownership cleanup

Only after Stages 1 and 2 pass:

- [ ] Remove SDK-owned engine/compiler/SDK implementation files from Spin.
- [ ] Move canonical SDK docs/tests to FV1SDK.
- [ ] Leave migration notes/links in Spin.
- [ ] Remove temporary `FV1::*` compatibility aliases when no longer needed.

## Stage 4 — stable family dependency

- [ ] Ratify/tag FV1SDK release.
- [ ] Set minimum compatible FV1SDK version in FV1PluginCore.
- [ ] Set minimum compatible FV1SDK version in Spin-FV-1-Emulator.
- [ ] Begin FV1PluginCore SRC/HostRateAdapter phase.
