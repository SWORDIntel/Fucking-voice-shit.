# Offline Pixel 6a Speech-to-Text (Voice Probe & Roadmap)

Project objective: an offline speech-to-text (STT) application for the Google Pixel 6a (GS101 "bluejay" running GrapheneOS), delivering high-accuracy offline voice input with Arm64 NEON CPU as the dependable baseline, and exploring Tensor EdgeTPU hardware acceleration if demonstrably supported on-device.

> **Deployed voice app:** Signed production **v112** (`2.1-pixel6a-tpu-max-r12-routing160`) is installed on the Pixel 6a. See the [deployment record and measured limits](docs/V112_DEPLOYMENT.md). Parakeet's 15% target and physical microphone-to-editor acceptance remain open.
>
> **Repository layout:** The production FUTO fork is maintained in ignored local checkouts under `futo-voice-input/`. This tracked repository contains the standalone probe, documentation and the [refreshed v112 patch archives](docs/patches/README.md), verified by clean-clone patch application and submodule-pointer reconciliation.
>
> **Tracked probe scope:** This codebase currently implements an offline NNAPI and Vulkan capability probe (`native/probe.c`, `app/src/main/java/org/swordintel/pixelprobe/MainActivity.java`), Android build configuration (`scripts/build-android.sh`, `app/build.gradle`), hardware inventory scripts (`scripts/inventory.sh`, `scripts/tpu-shell.sh`), and an offline ASR scoring tool (`scripts/score_asr.py`). That standalone probe **does not include** audio capture (`AudioRecord`), a microphone pipeline, or a speech recognition engine.

- [Pixel 6a hardware and backend guide](docs/PIXEL_6A.md)
- [Voice model matrix: EN244, medium.en, turbo and alternatives](docs/MODELS.md)
- [GrapheneOS TPU discovery and evidence ladder](docs/GRAPHENEOS_TPU.md)
- [v112 production deployment and validation scope](docs/V112_DEPLOYMENT.md)
- [Voice Input 6a Max operator manual](docs/VOICE_INPUT_6A_MAX.md)
- [App replay diagnostic, not physical keyboard acceptance](docs/APP_REPLAY_HARNESS.md)
- [Current roadmap](ROADMAP.md) and [repository license](LICENSE)

## Handset Deployment & Hardware Report

To evaluate device capabilities and driver visibility on the physical Pixel 6a under GrapheneOS, obtain the diagnostic report using both the standalone debug APK and native Termux toolchain:

### 1. Standalone Debug APK

Build and install the debug APK using JDK 17, Gradle 8.13, Android SDK platform 35, NDK 27.2.12479018, and CMake 3.22.1:

```sh
# Build using Gradle or the helper script
gradle :app:assembleDebug
# or: sh scripts/build-android.sh

# Install onto connected Pixel 6a
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Open **Pixel NNAPI Probe** on the phone. The app executes `MainActivity.java`, capturing system inventory (Android/SDK version, security patch date, ABIs, available RAM, and storage) and running the native probe via JNI (`native/probe.c`). The APK queries NNAPI accelerator enumeration and tests three fixed graphs using single-device compilation (`Compilation_createForDevices`). It also probes actual Vulkan devices and compute queue families via `native/vulkan_probe.inc` without dispatching GPU shaders. Copy the selectable report from the screen.

### 2. Native Check in Termux

Run the native probe directly inside Termux to compare namespace/linker visibility against the standalone APK (packages can see different driver nodes):

```sh
pkg install clang
clang -std=c11 -O2 -Wall -Wextra -Werror native/probe.c -ldl -o nnapi-probe
./nnapi-probe
sh scripts/inventory.sh
```

If the Termux NDK headers lack NNAPI declarations, compile with the fallback ABI:
```sh
clang -std=c11 -O2 -Wall -Wextra -Werror -DPROBE_LOCAL_ABI native/probe.c -ldl -o nnapi-probe
./nnapi-probe
```

Optional ADB diagnostic (read-only service inspection from host):
```sh
adb shell sh < scripts/tpu-shell.sh
```

## Interpreting NNAPI Probe Results

- **CPU reference is not acceleration:** `nnapi-reference` is a CPU fallback runtime. A PASS on `nnapi-reference` proves only that the software runtime functions; it provides no evidence of TPU capability.
- **Driver enumeration vs. physical execution:** Enumerating an accelerator driver (e.g., `google-edgetpu`) confirms that the driver is visible to the calling process. Even an exclusive-device `PASS` via `Compilation_createForDevices` only proves that the driver accepted, compiled, and executed the graph without falling back to `nnapi-reference`. It does **not** prove that kernels ran on physical TPU silicon (proprietary drivers may execute internally on CPU), nor does it establish throughput or efficiency gains.
- **Timing metrics are self-reported:** Driver durations queried via `ANeuralNetworksExecution_getDuration` (`ON_HARDWARE` / `IN_DRIVER`) are vendor-self-reported, frequently unavailable or zero, and do not substitute for end-to-end wall-clock benchmarking.
- **Probe scope vs. ASR graph complexity:** The current probe tests only three minimal graphs: 4-element `QUANT8 ADD`, 4-element `FP32 ADD`, and a 1×4 → 1×2 `FP32 FULLY_CONNECTED` layer. Passing these toy operations does not prove support for speech recognition graphs, non-linear activations (e.g. GELU, LayerNorm), realistic tensor dimensions, or multi-layer execution.
- **API lifecycle and SDK scope:** NNAPI is deprecated as of Android 15. Furthermore, Google's Tensor ML SDK beta targets the Pixel 10 family; there is no verified official Tensor ML SDK TPU path for the Pixel 6a (GS101). Production transcription must not rely on unverified vendor driver internals.

## Implementation Roadmap

The four milestones below describe the standalone probe workstream. Current FUTO fork progress and remaining acceptance gates are tracked in [ROADMAP.md](ROADMAP.md); do not interpret the probe's scope as the deployed voice app's feature set.

1. **Milestone 1: Measured Handset Hardware Gate** (`native/probe.c`, candidate gate; validated by `tests/host-smoke.sh` and on-device execution).
   - Implement an exclusive-device microbenchmark in `native/probe.c` running a Whisper-sized quantized operation (e.g., `FULLY_CONNECTED` with 300 frames flattened to input `[300, 768]` and weights `[3072, 768]`) compiled exclusively for the accelerator via `Compilation_createForDevices`.
   - Measure 20 warm wall-clock runs (including buffer copy and dispatch overhead) against an Arm64 NEON CPU reference with identical weights and inputs.
   - Establish an empirical STOP/GO decision gate: proceed to TPU subgraph implementation only if the accelerator driver accepts the operation without fallback and demonstrates a sustained wall-clock advantage over NEON CPU without thermal degradation. Otherwise, stop TPU work and focus on the CPU/Vulkan engine. (Performance ratio thresholds serve as candidate evaluation criteria, not existing measurements or specifications.)

2. **Milestone 2: Offline AudioRecord + whisper.cpp NEON CPU Baseline** (`app/` `AudioRecord` + JNI, `native/` CPU engine).
   - Implement native 16 kHz 16-bit mono PCM microphone capture using Android `AudioRecord`.
   - Integrate `whisper.cpp` optimized for GS101 Arm64 NEON CPU as the primary offline transcription engine.
   - Acceptance: offline transcription of a standardized test corpus (10 short command phrases and a 90-second sustained dictation passage) scored via `scripts/score_asr.py` to establish reference WER.

3. **Milestone 3: Gated Representative Quantized Encoder Subgraph** (executed only if Milestone 1 yields a GO decision).
   - Construct a fixed-shape representative Whisper encoder block (e.g., the Feed-Forward Network block or 2-layer Conv1D Mel stem) using 8-bit quantized tensors (`INT8`/`UINT8`).
   - Conversion path: do not attempt direct GGML-to-NNAPI conversion. Export from PyTorch/ONNX checkpoints to TFLite/LiteRT using full-integer post-training quantization (PTQ) calibrated on speech Mel spectrograms, or assemble the op graph directly via NDK `ANeuralNetworksModel_*` C APIs.
   - Verify delegation: when using TFLite delegates, `disallow_nnapi_cpu=true` only disables `nnapi-reference`; verify 100% single-partition delegation to ensure unsupported ops do not silently fall back to TFLite's internal CPU runtime.
   - Validate tensor accuracy (RMSE, cosine similarity, max absolute error against float CPU reference) and total warm latency including host-to-device buffer transfers.

4. **Milestone 4: Tested Fallback Hardening & UI Integration** (`tests/asr-smoke.sh`, `tests/host-smoke.sh`, `app/` UI).
   - Ensure the runtime detects missing accelerators, compilation rejections, or execution failures gracefully, falling back to the CPU/NEON baseline with zero dropped audio or transcription divergence.
   - Validate fallback behavior across device reboots and thermal throttling states.

## Testing & Verification

- **Host Smoke Tests:** Run `sh tests/host-smoke.sh` to compile `native/probe.c` against a simulated NNAPI runtime (`tests/fake_nnapi.c`) and verify missing-symbol handling, output checks, and scripts.
- **ASR Scoring Smoke:** Run `sh tests/asr-smoke.sh` to verify `scripts/score_asr.py` with exact and hypothesis test cases.
- **Model Evaluation:**
  ```sh
  python3 scripts/score_asr.py reference.txt en244.txt medium-en.txt turbo.txt
  ```
  Test audio and transcripts should remain outside version control.
