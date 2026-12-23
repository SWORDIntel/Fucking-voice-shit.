# Voice Input 6a Max — Operator Manual

`org.swordintel.voiceinput.pixel6a` (`v2.1-pixel6a-tpu-max`, versionCode 101) — side-by-side
FUTO Voice Input fork for the Pixel 6a (`bluejay`, GS101) with Google Tensor EdgeTPU
(`google-edgetpu` v2.0 / Darwinn AIDL) acceleration of Parakeet and Whisper EN-244 encoders,
4-thread `cpu4..cpu7` NEON tinyBLAS for everything else. Upstream (`org.futo.voiceinput.pixel6`)
and `/home/john/futo` are untouched.

Full silicon evidence: [PIXEL_6A_BENCHMARKS.md](PIXEL_6A_BENCHMARKS.md).

## One-command cycle

```sh
scripts/pixel6a.sh all      # build -> install -r -> ART speed-profile compile
scripts/pixel6a.sh ime      # enable + select the keyboard
scripts/pixel6a.sh logs     # live [edgetpu:*] telemetry
scripts/pixel6a.sh status   # package version, model dir, TPU cache
```

Device defaults to serial `29191JEGR05709`; override with `PIXEL6A_SERIAL` or `ANDROID_SERIAL`.

Manual equivalent (see also benchmarks doc §3):

```sh
cd futo-voice-input && ANDROID_HOME=~/Android/Sdk ./gradlew --no-daemon --max-workers=30 :app:assembleFDroidRelease
adb -s 29191JEGR05709 install -r app/build/outputs/apk/fDroid/release/app-fDroid-release.apk
adb -s 29191JEGR05709 shell cmd package compile -m speed -f org.swordintel.voiceinput.pixel6a
```

## Models

Pre-provisioned GGUFs live in `/sdcard/Android/data/org.swordintel.voiceinput.pixel6a/files/`
(zero-root provisioning via `getExternalFilesDir(null)`; the downloader also honors
`customDownloadUrl`). Default English model: **Parakeet Unified-600** (`Q4_K_M`) — no 30-second
audio limit, `8.30× RT` short-clip / `4.82× RT` long-form with EdgeTPU. Whisper Large-v3-Turbo
(`Q5_0`) is unlocked in both pickers but deliberately runs on CPU only (see `MAX_DIM` below).

## Runtime knobs (environment, read by `ggml-edgetpu.cpp`)

| Variable | Default | Effect |
|---|---|---|
| `GGML_DISABLE_EDGETPU` | unset | Any non-`0` value disables the TPU backend entirely (pure-NEON comparison). |
| `TRANSCRIBE_EDGETPU_CACHE_DIR` | `codeCacheDir/edgetpu_nnapi_cache` | Persistent NNAPI compilation cache location. |
| `TRANSCRIBE_EDGETPU_TILE` | 160 | Time-axis `M_tile`; 160 tuned for Parakeet/EN-244 shapes. |
| `TRANSCRIBE_EDGETPU_MAX_DIM` | 4096 | Largest K/N dim allowed on TPU. `5120` (Large-v3-Turbo FFN) exceeds it → CPU, protecting accuracy. |
| `TRANSCRIBE_EDGETPU_MIN_KN` | 2097152 | Gate: skip tiny `K·N` ops whose tile/quant overhead exceeds the win. |
| `TRANSCRIBE_EDGETPU_MIN_M`, `_MIN_K`, `_MIN_N`, `_MIN_FLOPS` | per-shape | Additional per-op gates. |
| `TRANSCRIBE_EDGETPU_MAX_MB` | 440 | Cap on resident compiled-layer weight memory. |
| `TRANSCRIBE_EDGETPU_MIN_MEM_MB` | 180 | Refuse new compiles below this `MemAvailable`; layers fall back to NEON. |
| `TRANSCRIBE_EDGETPU_SY` | tuned per-op | Bilinear row/channel quantization scale override. |
| `TRANSCRIBE_EDGETPU_PRINT_STATS` | unset | Set to dump per-op TPU stats. |

Note: for the packaged app, set env via `adb shell` into the app process or wrap launches; the
`transcribe-cli` bench binary reads them directly.

## Telemetry

`voiceinput.cpp` logs to logcat per inference/stream call:

```
[edgetpu:infer] dev=... compiled=... hits=.../ops=... tiles=... fb=... exec=... quant=... dequant=...
[edgetpu:stream] ... same fields
```

The standalone `transcribe-cli` bench binary only prints its `[edgetpu]` summary when
`TRANSCRIBE_EDGETPU_PRINT_STATS=1` is set; the app's `voiceinput.cpp` telemetry is always on.
CLI caveat: `transcribe-cli` does not wire ADPF (`APerformanceHintManager`), so CLI encode
totals can read at parity with strict CPU where the in-app path (with ADPF boost on
`cpu4..7`) was measurably faster on the same model — re-baseline with an ADPF-aware bench
before quoting CLI numbers (2026-12-23: 33 s LibriSpeech, TPU `exec=516 ms` across 291
tiles, `cache_hits=96/97`, encode 7318 ms ≈ CPU 7240 ms).

- `hits`/`ops` — persistent-cache hits vs total compiled layers (expect `97/97` Parakeet).
- `fb` — per-layer NEON fallback count (0 expected; nonzero ⇒ memory pressure or shape gate).
- `exec` — total TPU execution ms (Parakeet 56s clip ≈ `793 ms` across 485 tiles).

## Behavior & troubleshooting

- **First model open** pays one lazy compile+cache load (~1.6 s Parakeet); subsequent sessions hit
  `97/97` cache. Closing/evicting idle models is normal (5.46 GiB RAM budget).
- **Automatic fallback:** if `CPU_ACCEL` open fails (`TRANSCRIBE_ERR_BACKEND`) the app retries pure
  CPU; any layer that fails at runtime falls back to 4-thread blocked NEON. TPU loss degrades speed,
  never accuracy or availability.
- **`MAX_DIM=4096` is an accuracy guard, not a bug:** Large-v3-Turbo has extreme channel outliers
  that 8-bit per-row amax crushes (garbled multilingual output despite `1.79×` encoder speedup).
- **NNAPI caveat:** never `dlclose` `libneuralnetworks.so` (internal Binder worker threads).
- **SELinux:** Darwinn rejects `memfd_create`; the backend uses `ASharedMemory_create` — do not
  "simplify" it back to memfd.

## Rebuilding after upstream changes

The fork is a local clone of `futo-org/voice-input` at `cfdd409` with our patches on top. To
re-apply after a fresh clone:

```sh
git clone https://github.com/futo-org/voice-input futo-voice-input
git -C futo-voice-input am ../docs/patches/futo-voice-input-6a-max.mbox
cd futo-voice-input/app/src/main/cpp/transcribe.cpp
git am ../../../../../docs/patches/transcribe-cpp-edgetpu.mbox   # submodule base 2763a3e
```

Apply the submodule mbox first (the parent mbox records the submodule pointer).
