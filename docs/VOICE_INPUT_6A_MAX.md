# Voice Input 6a Max — Operator Manual

`org.swordintel.voiceinput.pixel6a` (`2.1-pixel6a-tpu-max-r12-routing160`, installed release versionCode 112) — side-by-side
FUTO Voice Input fork for the Pixel 6a (`bluejay`, GS101) with Google Tensor EdgeTPU
(`google-edgetpu` v2.0 / Darwinn AIDL) acceleration of Parakeet and Whisper EN-244 encoders,
4-thread `cpu4..cpu7` NEON tinyBLAS for everything else. Upstream (`org.futo.voiceinput.pixel6`)
and `/home/john/futo` are untouched.

Current installed release, APK identity and measured limits:
[V112_DEPLOYMENT.md](V112_DEPLOYMENT.md). Raw `bench-build/` paths below refer to
ignored local evidence, not files published in this repository.

Historical backend evidence: [PIXEL_6A_BENCHMARKS.md](PIXEL_6A_BENCHMARKS.md).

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
| `TRANSCRIBE_EDGETPU_CACHE_DIR` | explicit app path / backend fallback | Installed v112 retains the v105 `cacheDir/edgetpu_nnapi_cache/SHA256(Build.FINGERPRINT)` fix; persistence across signed debug APK switches was verified. Earlier v104 used `codeCacheDir`, cleared on app updates. |
| `TRANSCRIBE_EDGETPU_TILE` | 160 | Time-axis `M_tile`; 160 tuned for Parakeet/EN-244 shapes. |
| `TRANSCRIBE_EDGETPU_MAX_DIM` | 4096 | Largest K/N dim allowed on TPU. `5120` (Large-v3-Turbo FFN) exceeds it → CPU, protecting accuracy. |
| `TRANSCRIBE_EDGETPU_MIN_KN` | 2097152 | Gate: skip tiny `K·N` ops whose tile/quant overhead exceeds the win. |
| `TRANSCRIBE_EDGETPU_MIN_M`, `_MIN_K`, `_MIN_N`, `_MIN_FLOPS` | per-shape | Additional per-op gates. |
| `TRANSCRIBE_EDGETPU_MAX_MB` | 440 backend / 160 Unified policy | v102 caps the canonical `parakeet` / `unified-en-0.6b` backend instance at 160 MiB; nonempty CLI override takes precedence. Other models retain 440. |
| `TRANSCRIBE_EDGETPU_MIN_MEM_MB` | 180 | Refuse new compiles below this `MemAvailable`; layers fall back to NEON. |
| `TRANSCRIBE_EDGETPU_SY` | tuned per-op | Bilinear row/channel quantization scale override. |
| `TRANSCRIBE_EDGETPU_PRINT_STATS` | unset | Set to dump per-op TPU stats. |

These environment knobs are directly usable in `transcribe-cli`. An `adb shell` environment
change does not change the environment of an already running or normally launched app.
The v102 app uses the model-scoped policy instead; benchmark backend selection is debug-only.

## Telemetry

`voiceinput.cpp` logs to logcat per inference/stream call:

```
[edgetpu:infer] dev=... compiled=... hits=.../ops=... tiles=... fb=... exec=... quant=... dequant=...
[edgetpu:stream] ... same fields
```

The standalone `transcribe-cli` bench binary only prints its `[edgetpu]` summary when
`TRANSCRIBE_EDGETPU_PRINT_STATS=1` is set; the app's `voiceinput.cpp` telemetry is always on.
The CLI does not wire ADPF. The earlier 7318 vs 7240 ms encode comparison does **not**
establish that ADPF caused parity. In later runs the memory guard skipped layers and the
old NEON fallback dominated some hybrid runs (344 fallbacks in four transcriptions).

The v102 candidate implements ggml's quantized CPU fallback and a model-scoped 160 MiB
budget for Parakeet Unified (matching the CLI test with `TRANSCRIBE_EDGETPU_MAX_MB=160`).
These changes were included in v104 and remain in deployed v112; physical app
performance acceptance remains incomplete.
On the 12 bundled LibriSpeech clips, strict CPU / candidate elapsed times to final JSONL
record were 128.982 / 102.830 s and, in reverse order, 115.180 / 95.859 s. Times include
model load; both used four threads pinned to cores 4–7. Each pass scored 24 word errors
against 906 reference words. The 440 MiB candidate scored 26 errors; do not substitute it
for the 160 MiB configuration. This is CLI timing with an existing driver cache, not IME
latency or a claim about unseen speech. Raw records: `bench-build/parity-20261223-020919/`.

- `hits`/`ops` — cache/operation counters; the historical `97/97` configuration is not the
  v102 160 MiB policy. Expect fewer compiled layers, with the rest routed to CPU.
- `fb` — per-layer CPU fallback count. Nonzero is intentional when the budget is reached;
  v102 uses the normal quantized CPU kernel where supported, then the older NEON fallback.
- `exec` — total TPU execution ms (Parakeet 56s clip ≈ `793 ms` across 485 tiles).

## Earlier v104/v105 validation (historical)

Earlier detached replay ran in Android's `/foreground` CPU group (0–5), unlike
actual FUTO IME `/top-app` (0–7, observed native masks 4–7). Do not compare those
old timings to keyboard use. See [APP_REPLAY_HARNESS.md](APP_REPLAY_HARNESS.md).

The corrected v104 replay has five short clips and 53 unique reference words.
EN-244 warm tails were 570/566 ms versus 707 ms strict CPU (~20%); Parakeet
616/633 ms versus 712/701 ms (~12% pooled), **below the 15% target**. Completed
short passes had zero word errors. Synthetic 57.85 s EN-244 v104 warm tail was
11.351 s versus v102's 12.395 s, identical text and 1/159 errors each. This is
paced replay to a local editor, not physical mic/VAD/cross-process IME acceptance.

v105 was tested on-device: its platform-namespaced OS-managed cache survived
signed debug APK switches (EN-244 23/24 and Parakeet 40/40 initial cache hits).
Warm medians were EN-244 590 ms versus 698 ms CPU (15.4%), Parakeet 717 ms versus
697 ms CPU (-2.8%); all short paired transcripts match with zero word errors.
Thermal cooling states differed, so these small replay runs do not establish a
`poll=1` benefit or physical acceptance. Long synthetic EN-244 warm tail was
11.570 s, unchanged text and 1/159 errors. The signed **v104 release** was restored at that stage,
verified non-debuggable with matching pulled APK hash and visible r4 Settings UI;
LatinIME remains default and the instrumentation APK was removed. v105 release
was not deployed. Evidence: `bench-build/futo-r5-20261223/DEVICE-VALIDATION.md`.

## Behavior & troubleshooting

- **First use:** model load and lazy layer compilation are separate costs. Missing driver caches
  can add tens of seconds; do not quote a warm-cache load time as cold-start dictation latency.
  Closing/evicting idle models is normal (5.46 GiB RAM budget).
- **Automatic fallback:** if `CPU_ACCEL` open fails (`TRANSCRIBE_ERR_BACKEND`) the app retries pure
  CPU; failed accelerator layers first use the quantized CPU kernel when supported, retaining
  the older blocked NEON path as a last fallback. Speed and transcript accuracy still require
  measurement; this is not an availability or accuracy guarantee.
- **`MAX_DIM=4096` is an accuracy guard, not a bug:** Large-v3-Turbo has extreme channel outliers
  that 8-bit per-row amax crushes (garbled multilingual output despite `1.79×` encoder speedup).
- **NNAPI caveat:** never `dlclose` `libneuralnetworks.so` (internal Binder worker threads).
- **SELinux:** Darwinn rejects `memfd_create`; the backend uses `ASharedMemory_create` — do not
  "simplify" it back to memfd.

### Final profiling/dispatch closeout

On the operator's subsequent deployment request, signed production v112 was built
and installed data-preserving, retaining 160 MiB, private `poll=0` and direct CPU
routing for known TPU rejects. The installed hash, non-debuggable flags, r12 UI
and unchanged LatinIME were verified. Diagnostic kernel profiling was removed.
The 256 MiB trial regressed Parakeet and was rejected; 352 MiB was never exercised.
The last full retained-policy replay (v109) showed 19.6% EN-244 and 6.3% Parakeet
reductions against strict CPU; v112 received focused smoke checks, not a new full
performance pass. See [the tracked deployment summary](V112_DEPLOYMENT.md).
Neither result establishes physical microphone acceptance. Detailed captures stay
local under `bench-build/futo-r12-routing160-20261223/`.

## Rebuilding after upstream changes

The complete deployed v112 source currently lives in the ignored local FUTO and
native checkouts. The tracked [patch bundles](patches/README.md) capture an earlier
v101-era snapshot based on `cfdd409` / `2763a3e`; they omit later changes and are
not a clean-clone v112 reconstruction recipe.

The build commands above assume an already prepared, verified local checkout.
Before publishing reproducible v112 rebuild instructions, export the reviewed
current source changes, reconcile the native submodule pointer, and verify the
archives in a clean checkout. This documentation-only update does not modify or
push those upstream repositories.
