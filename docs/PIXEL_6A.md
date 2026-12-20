# Pixel 6a (bluejay): hardware and app-access matrix

This document details hardware capabilities and inference backends for an offline speech-to-text (STT) application on the Google Pixel 6a (GS101 "bluejay" running GrapheneOS).

> **Implementation Note:** The current repository implements diagnostic NNAPI/Vulkan capability probes (`native/probe.c`, `app/src/main/java/org/swordintel/pixelprobe/MainActivity.java`) and scoring tooling (`scripts/score_asr.py`). It does not currently contain microphone input (`AudioRecord`) or an offline ASR inference engine; these are structured under the implementation roadmap in [README.md](../README.md).

## Published baseline, not measurements of your handset

| Area | Pixel 6a baseline | What to verify on the phone |
|---|---|---|
| CPU and RAM | First-generation Google Tensor (GS101), Arm64, 6 GB LPDDR5. | ABI, kernel-visible SIMD flags and available RAM. Arm64 NEON is the reliable baseline for offline speech inference; benchmark on the actual phone. |
| GPU | Tensor's integrated Arm Mali GPU. | The app enumerates the actual Vulkan device, driver API version and compute queues. An advertised feature is weaker evidence than enumeration, and neither proves acceptable shader performance. |
| TPU | GS101 vendor files have listed an NNAPI driver named `google-edgetpu`. | Look for an accelerator in both Termux and the APK. Run an exclusive graph and check the output. Note: Google's Tensor ML SDK beta explicitly targets the Pixel 10 family; no official Tensor ML SDK TPU path has been verified for Pixel 6a. |
| Storage and display | 128 GB UFS 3.1; 6.134-inch 1080×2400 OLED at up to 60 Hz. | Free space in `/data`, not advertised flash capacity, governs models and test recordings. |
| Connectivity | Wi-Fi 6E availability varies by region; USB-C, Bluetooth 5.2 LE, NFC, cellular variant-dependent. | OS features don't certify a specific adapter, radio mode or region. No network traffic is needed for these probes. |
| OS and security | GrapheneOS lists bluejay as a production target and July 2027 as the OEM minimum support end. | Check patch date and actual driver exposure. Do not root, downgrade or disable protections to pursue an inference speedup. |

Sources: [Google Pixel specs](https://support.google.com/pixelphone/answer/7158570?hl=en-GB#pixel_6a), [GS101 device source](https://android.googlesource.com/device/google/gs101/+/refs/tags/android-14.0.0_r64/manifest_64.xml), [GrapheneOS device support](https://grapheneos.org/faq#supported-devices).

## Best first backend for each goal

1. **Best known accuracy for this user:** retain FUTO 1.3.7's Whisper EN244 on CPU and measure it before changing anything. For long dictation, turn off silence auto-stop and record 90 seconds first; 1.3.6 already added support past 30 seconds. Preserve the short-clip path. [FUTO changelog](https://github.com/futo-org/voice-input/blob/master/CHANGELOG.md)
2. **Same model, potentially faster:** benchmark upstream whisper.cpp CPU/NEON versus Vulkan using the same weights, audio and decoding settings. Test cold start and after several minutes of sustained use. A Vulkan compute queue is not a speed claim. [whisper.cpp](https://github.com/ggml-org/whisper.cpp)
3. **Faster partials:** compare asr4all Medium with the accuracy baseline, especially technical words, accented speech and brief pauses. Parakeet is an alternative recognizer, not a GPU/TPU backend. [FUTO model notes](https://docs.keyboard.futo.tech/improvements/voice-input-nightly-september-2026)
4. **TPU experiment & hardware gate:**
   - **Handset Gate First:** Before building complex ASR subgraphs, run a single-device benchmark of a Whisper-sized quantized operation (e.g., `FULLY_CONNECTED` with 300 frames flattened to input `[300, 768]` and weights `[3072, 768]`) exclusively via `Compilation_createForDevices` in `native/probe.c`. Compare 20 warm wall-clock runs (including buffer transfers) against Arm64 NEON CPU.
   - **Stop / Go Decision:** Proceed only if the accelerator driver accepts the operation without fallback and demonstrates a sustained wall-clock advantage over NEON CPU without thermal throttling. (Speedup targets serve as evaluation heuristics rather than existing requirements or measured figures.)
   - **No Direct GGML Conversion:** Do not attempt direct GGML-to-NNAPI conversion. Export from PyTorch/ONNX checkpoints to TFLite with integer post-training quantization (PTQ) or construct NDK `ANeuralNetworksModel_*` C graphs.
   - **Verify Delegation:** In TFLite NNAPI delegates, `disallow_nnapi_cpu=true` only blocks `nnapi-reference`; verify 100% single-partition delegation to ensure unsupported ops do not silently fall back to TFLite's internal CPU runtime.
   - **API Lifecycle:** NNAPI is deprecated as of Android 15, and Google's Tensor ML SDK beta starts with Pixel 10. Keep Arm64 NEON CPU as the production baseline. [NNAPI](https://developer.android.com/ndk/guides/neuralnetworks/) · [Tensor SDK](https://developers.googleblog.com/google-tensor-sdk-beta-with-litert/)

## How to compare

Use the same 10 short phrases and a 90-second paragraph on each backend. Record word errors, misses at chunk boundaries, time from Stop to final text, and cold versus warm runs. Report oscillation/heat or slowed repeated runs, not only a single best time. Keep personal recordings out of the public repository.
