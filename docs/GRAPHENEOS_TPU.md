# GrapheneOS Pixel 6a: proving TPU access

This document establishes the evidence ladder and validation methodology for evaluating Google Tensor EdgeTPU hardware acceleration on the Pixel 6a (GS101 "bluejay") running GrapheneOS.

> **Implementation Note:** The current repository implements diagnostic NNAPI/Vulkan capability probes (`native/probe.c`, `app/src/main/java/org/swordintel/pixelprobe/MainActivity.java`), system inventory tools (`scripts/inventory.sh`, `scripts/tpu-shell.sh`), and ASR evaluation scripts (`scripts/score_asr.py`). It does not contain an audio capture pipeline or speech recognition engine. The goal is to determine whether on-device TPU acceleration is viable before investing in complex ASR graph lowering, maintaining Arm64 NEON CPU as the reliable baseline.

The daily-driver route does not require root, bootloader changes, OS downgrade, alternate SELinux settings, proprietary ioctl calls, or changes to app identity. On a debug build you control, instrumenting your own supported HAL/NNAPI code and logging backend selection represents a separate research environment, not evidence of production-app access.

## Evidence ladder

| Method | A positive means | It does not mean |
|---|---|---|
| GS101 manifest / vendor source | Google shipped an EdgeTPU/DarwiNN implementation for a GS101 build. | Your current GrapheneOS release registers the same service. |
| Filtered ADB service list or HIDL inventory (`scripts/tpu-shell.sh`) | The shell can see a service name. | Termux or your APK can call it, or that accelerators are active. |
| NNAPI enumeration in Termux and the APK | That specific package can see the named device through the public API. | The driver accepts your graph; another package sees the same devices. |
| Single selected device, correct output (`Compilation_createForDevices`) | That driver accepted and executed this graph with no NNAPI CPU fallback (`nnapi-reference`). | The driver could not execute work internally on CPU, or Whisper/ASR graphs are compatible. |
| Positive `ON_HARDWARE` timing on that graph | The selected driver self-reported hardware execution time. | Independent proof of physical TPU dispatch or meaningful speech speedup. Timing is often unavailable or zero. |
| Exclusive Whisper-sized quantized op benchmark vs. NEON CPU | Measurable warm wall-clock performance comparison on handset silicon. | Sustained end-to-end ASR speedup unless multi-op graphs, buffer transfers, and decoders are also measured. |
| Representative encoder subgraph, reference output and sustained benchmark | The tested encoder stage works on this release and its cost is measurable. | End-to-end ASR is faster unless you also measure transfers, decoder and audio handling. |

The GrapheneOS **Special access to hardware accelerators for Google apps** settings entry, where present, is for eligible Google apps and separate from generic NNAPI access. Pixel Camera functioning with that option is not a positive result for an arbitrary third-party package. Don't use it as proof or change it to test this repository. See the [GrapheneOS project issue tracker](https://github.com/GrapheneOS/os-issue-tracker/issues/7953) and [GrapheneOS device support](https://grapheneos.org/faq#supported-devices).

## Critical Technical Distinctions

1. **Driver Visibility vs. Physical TPU Execution:** Enumerating an accelerator device (historically `google-edgetpu`) confirms linker and namespace visibility. Even compiling and executing a graph exclusively on that device via `Compilation_createForDevices` only guarantees that NNAPI's CPU reference (`nnapi-reference`) was not called. A proprietary driver may internally execute work on another processor without reporting an NNAPI-level fallback.
2. **Current Probe Scope vs. Real ASR Requirements:** The tests in `native/probe.c` only execute three minimal fixed graphs (4-element `QUANT8 ADD`, 4-element `FP32 ADD`, and a 1×4 → 1×2 `FP32 FULLY_CONNECTED` layer). These toy graphs do not validate multi-layer graphs, activations common in speech models (such as `GELU` or `LayerNorm`), dynamic time dimensions, or Whisper-sized matrix multiplications.
3. **Driver-Reported Durations Are Not Independent Proof:** Durations queried via `ANeuralNetworksExecution_getDuration` (`ANEURALNETWORKS_DURATION_ON_HARDWARE` / `IN_DRIVER`) are driver-self-reported values. They are frequently unsupported (returning error or 0 ns) and cannot independently verify physical TPU execution.
4. **TFLite / LiteRT Delegation Pitfall:** When using the TFLite NNAPI Delegate, setting `disallow_nnapi_cpu=true` only prevents fallback to NNAPI's `nnapi-reference`. TFLite will still silently execute unsupported operations on its own built-in CPU runtime unless the application explicitly validates 100% single-partition delegation.
5. **No Direct GGML-to-NNAPI Path:** Whisper GGML models cannot be passed directly to NNAPI. Lowering requires starting from PyTorch/ONNX checkpoints, freezing static shapes, applying integer post-training quantization (PTQ) calibrated on speech audio Mel spectrograms, and exporting to TFLite or assembling the graph using NDK `ANeuralNetworksModel_*` C APIs.
6. **API Deprecation and SDK Boundaries:** NNAPI is deprecated as of Android 15. Google's Tensor ML SDK beta explicitly begins with the Pixel 10 family; there is no official Tensor ML SDK path for the Pixel 6a (GS101). Production voice transcription should treat GS101 Arm64 NEON CPU as the primary, dependable engine.

## Practical Validation Order

1. **Device Inventory & Enumeration:**
   - Run `sh scripts/inventory.sh` and the native probe in Termux:
     ```sh
     clang -std=c11 -O2 -Wall -Wextra -Werror native/probe.c -ldl -o nnapi-probe
     ./nnapi-probe
     sh scripts/inventory.sh
     ```
   - Build and run the standalone debug APK (`sh scripts/build-android.sh`, `adb install -r app/build/outputs/apk/debug/app-debug.apk`) to compare application sandbox permissions against Termux.
2. **Optional Service Inspection:**
   - If an authorized ADB session exists, run `adb shell sh < scripts/tpu-shell.sh`. Empty output is not proof of missing silicon: shell access to AIDL/HIDL services varies across GrapheneOS security policies.
3. **Falsifiable Handset Hardware Gate (Milestone 1):**
   - Before writing full encoder subgraphs, benchmark a Whisper-sized quantized operation (e.g., `FULLY_CONNECTED` with 300 frames flattened to input `[300, 768]` and weights `[3072, 768]`) compiled exclusively for the accelerator via `Compilation_createForDevices`.
   - Measure 20 warm wall-clock runs (including host-to-device buffer copy) against an Arm64 NEON CPU reference with identical weights and inputs.
   - **Stop / Go Decision:**
     - **GO:** The accelerator driver enumerates, compiles, and executes the operation without fallback, delivering a sustained warm wall-clock speedup over NEON CPU without thermal throttling. (Candidate speedup figures such as 1.5× serve as evaluation heuristics to be confirmed on handset data, not established specifications.)
     - **STOP:** The accelerator is absent, exclusive compilation fails, or execution is slower than/equal to NEON CPU. In this case, discontinue NNAPI TPU lowering and focus exclusively on the Arm64 NEON CPU (and Mali Vulkan) engines.
4. **Power Counter Tracing (Optional):**
   - If the shell advertises `android.power` and the board exposes a useful rail, an optional [Perfetto power-counter trace](https://perfetto.dev/docs/data-sources/battery-counters) can support comparisons between idle, CPU and exclusive-device runs. Expect possible missing data and confounders such as the display and thermals. Inspect traces locally; broad traces can identify running apps.

Sources: [GS101 Android 14 HAL manifest](https://android.googlesource.com/device/google/gs101/+/refs/tags/android-14.0.0_r64/manifest_64.xml), [GS101 Android 16 GrapheneOS build recipe](https://github.com/GrapheneOS-Archive/device_google_gs101/blob/16/device.mk), [NNAPI device assignment and timing](https://developer.android.com/ndk/guides/neuralnetworks/), [Tensor ML SDK device scope](https://developers.googleblog.com/google-tensor-sdk-beta-with-litert/).
