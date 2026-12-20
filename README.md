# Pixel NNAPI Probe

Read-only, offline capability probe for normal Android app processes. No root, microphone, network, model download, or vendor-private APIs. Lists NNAPI devices and tries three fixed graphs (quantized ADD, float ADD, and float fully connected), compiling separately for each listed device with no other device in the selection list.

- [Pixel 6a hardware and backend guide](docs/PIXEL_6A.md)
- [Voice model matrix: EN244, medium.en, turbo and alternatives](docs/MODELS.md)
- [GrapheneOS TPU discovery and evidence ladder](docs/GRAPHENEOS_TPU.md)

## Quick run on the Pixel in Termux

Copy this directory into your Termux home or clone your new repository there:

```sh
pkg install clang
clang -std=c11 -O2 -Wall -Wextra -Werror native/probe.c -ldl -o nnapi-probe
./nnapi-probe
sh scripts/inventory.sh
```

If your Termux toolchain lacks the NDK NNAPI header, the local ABI declarations are also usable:
```sh
clang -std=c11 -O2 -Wall -Wextra -Werror -DPROBE_LOCAL_ABI native/probe.c -ldl -o nnapi-probe
./nnapi-probe
```

## Normal Android app check

Use JDK 17, Gradle 8.13, Android SDK platform 35, NDK 27.2.12479018 and CMake 3.22.1. Open the source folder in Android Studio, or use installed Gradle and ADB:

```sh
gradle :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Open **Pixel NNAPI Probe** and copy the selectable report. The APK also queries actual Vulkan devices and compute queue families through the Vulkan loader; it does not dispatch a GPU shader. Compare this result with Termux: the two app packages can see different things on a particular OS build. The v0.1 APK configuration targets arm64 Android 10 or later.

## Reading the result

- `nnapi-reference` is CPU. A CPU PASS does not show TPU availability.
- Look for a Google TPU driver, historically `google-edgetpu`. Its name and type may differ by OS version. Listing it only proves visibility.
- An exclusive-device graph PASS on that driver means the named driver accepted, compiled and returned the right output with no NNAPI CPU fallback. It is not proof the driver ran physical TPU kernels, supports Whisper, or is faster.
- An unsupported graph or failed execution does not prove all hardware workloads are unsupported. Report the exact device and error rather than guessing.
- NNAPI is deprecated. This repo probes it, it does not depend on it for production transcription.

Official reference: https://developer.android.com/ndk/guides/neuralnetworks/#device-assignment

## Compare voice models locally

```sh
python3 scripts/score_asr.py reference.txt en244.txt medium-en.txt turbo.txt
```

Use the same private recordings for each model. Keep recordings and sensitive transcripts outside this repository. Run the source checks with `sh tests/host-smoke.sh` and `sh tests/asr-smoke.sh`; build the Android app with `sh scripts/build-android.sh`. Test fixtures simulate a driver only; they do not validate phone hardware.
