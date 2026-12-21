# Pixel 6a (`bluejay`, GS101) On-Device Speech Silicon Benchmarks

Measured directly on physical hardware: **Google Pixel 6a (`bluejay`)**, Serial `29191JEGR05709`, Android `17` / API `37`, security patch `2026-12-05`, kernel `6.1.194-android14-11-g514632557abd`, `5.46 GiB` RAM (`MemTotal: 5,723,276 kB`).

## CPU & Accelerator Topology

| Unit | Hardware | Details |
|---|---|---|
| Little cores (`cpu0..3`) | 4× Cortex-A55 (`0xd05`) | Max `1.803 GHz` — excluded from inference barriers |
| Mid cores (`cpu4..5`) | 2× Cortex-A76 (`0xd0b`) | Max `2.253 GHz` — `asimddp`, `fphp`/`asimdhp` |
| Big cores (`cpu6..7`) | 2× Cortex-X1 (`0xd44`) | Max `2.802 GHz` — `asimddp`, `fphp`/`asimdhp` (no `i8mm`/`bf16`) |
| GPU | Arm Mali-G78 | `Vulkan 1.4.305`, `uma: 1`, `fp16: 1`, `warp size: 16`, `int dot: 0`, `matrix cores: none` |
| EdgeTPU | `google-edgetpu` v2.0 | Darwinn AIDL (`android.hardware.neuralnetworks@service-darwinn-aidl`), feature level `1000008`, `QUANT8` only |

---

## 1. EdgeTPU (`google-edgetpu` v2.0) Architecture Probe (`org.swordintel.pixelprobe`)

Source: [native/probe.c](../native/probe.c) (`-O3 -march=armv8.2-a+dotprod+fp16`).

### Key Darwinn Discoveries
1. **Shared memory transport:** SELinux denies `hal_neuralnetworks_darwinn` access to raw `memfd_create` (`appdomain_tmpfs`), blocking `ANeuralNetworksBurst`. Switching to **`ASharedMemory_create`** (`libandroid.so`) unblocked zero-copy `ANeuralNetworksBurst` + `ANeuralNetworksExecution_setReusable(true)` + `ANeuralNetworksModel_setOperandValueFromMemory`.
2. **`CONV_2D 1×1` (`QUANT8_SYMM_PER_CHANNEL`) beats `FULLY_CONNECTED`:** `CONV_2D 1×1` compiles cleanly across every tested shape (including `K=4096` and `K=5120`, where `FC` returned `GENERAL_FAILURE`), runs **`~2.5×` faster than `FC`**, and is **`3.6×` faster than dynamic-weight `FC`** (`4.056 ms` / `265 GOPS`).
3. **Persistent caching (`ANeuralNetworksCompilation_setCaching`):** `CONV1x1 [256,1024]×[4096,1024]` dropped from **`249.0 ms` cold** to **`12.6 ms` warm (`19.7×` faster)**.
4. **Multi-layer RAM footprint:** `32/32` simultaneous `[256,1024]×[4096,1024]` compilations (`128 MB` raw int8 weights) compiled and executed with **`+125 MB` `VmRSS` delta** (~1:1 with raw weights).
5. **Bilinear Row+Channel Normalization accuracy:** Factoring `amax_w[n]` per output channel and `amax_x[m]` per input row (`S_x = 1/127`, `S_y = 0.200`) achieved:
   - `LN+Outlier(FF1) [256,1024]×[4096,1024]`: **`cos = 0.999454`**, `rel_rmse = 0.0331`, **`0/131,072` clips**.
   - `SiLU+Outlier(FF2) [256,4096]×[1024,4096]`: **`cos = 0.999174`**, `rel_rmse = 0.0407`, **`0/32,768` clips**.

### `CONV_2D 1×1` (`QUANT8_SYMM_PER_CHANNEL`) + `ashmem` + `Burst` + `setReusable` vs. 4t `cpu4..7` NEON

| Shape `[M, K] × [N, K]` | Model Op | `1shot` ms | `burst` ms | `reuse` ms | NEON 4t ms | Speedup | Throughput |
|---|---|---:|---:|---:|---:|---:|---:|
| `[128, 1280] × [5120, 1280]` | Whisper-L3-T FF1 | 2.670 | 1.625 | **`1.538`** | 34.78 | **`22.61×`** | **`1,091 GOPS`** |
| `[128, 5120] × [1280, 5120]` | Whisper-L3-T FF2 | 2.783 | 1.602 | **`1.569`** | 32.06 | **`20.44×`** | **`1,069 GOPS`** |
| `[160, 1024] × [4096, 1024]` | Parakeet FF1 | 2.313 | 1.309 | **`1.283`** | 26.45 | **`20.61×`** | **`1,046 GOPS`** |
| `[128, 4096] × [1024, 4096]` | Parakeet FF2 | 2.175 | 1.156 | **`1.130`** | 20.61 | **`18.24×`** | **`950 GOPS`** |
| `[128, 1024] × [4096, 1024]` | Parakeet FF1 | 1.959 | 1.131 | **`1.112`** | 18.41 | **`16.55×`** | **`965 GOPS`** |
| `[256, 4096] × [1024, 4096]` | Parakeet FF2 | 3.768 | 2.009 | **`2.003`** | 32.06 | **`16.01×`** | **`1,072 GOPS`** |
| `[256, 1024] × [4096, 1024]` | Parakeet FF1 | 3.875 | 2.321 | **`2.347`** | 33.61 | **`14.48×`** | **`925 GOPS`** |
| `[256, 1024] × [2048, 1024]` | Parakeet PW1 | 1.942 | 1.256 | **`1.272`** | 18.47 | **`14.71×`** | **`855 GOPS`** |
| `[128, 1024] × [2048, 1024]` | Parakeet PW1 | 1.347 | 0.758 | **`0.767`** | 9.46 | **`12.47×`** | **`708 GOPS`** |
| `[256, 1024] × [1024, 1024]` | Parakeet QKV/O | 1.462 | 0.854 | **`0.754`** | 8.99 | **`11.92×`** | **`712 GOPS`** |
| `[128, 1024] × [1024, 1024]` | Parakeet QKV/O | 0.994 | 0.545 | **`0.554`** | 4.84 | **`8.88×`** | **`493 GOPS`** |
| `[64, 1024] × [4096, 1024]` | Parakeet FF1 (short) | 1.264 | 0.750 | **`0.726`** | 10.47 | **`14.42×`** | **`739 GOPS`** |
| `[64, 4096] × [1024, 4096]` | Parakeet FF2 (short) | 1.277 | 0.743 | **`0.706`** | 10.79 | **`15.28×`** | **`760 GOPS`** |
| `[64, 1024] × [1024, 1024]` | Parakeet QKV (short) | 0.783 | 0.466 | **`0.411`** | 2.30 | **`5.60×`** | **`326 GOPS`** |

---

## 2. End-to-End `transcribe-cli` Benchmarks: `ggml-edgetpu` + `cpu4..7` NEON vs. Pure CPU

Backend: [ggml-edgetpu.cpp](../futo-voice-input/app/src/main/cpp/transcribe.cpp/ggml/src/ggml-edgetpu.cpp) (`GGML_BACKEND_DEVICE_TYPE_ACCEL`, `M_tile=160`, `MIN_KN=2,097,152`, `MAX_DIM=4096`, `MAX_MB=440`, `ashmem` + `Burst` + `setReusable` + `setCaching` + post-compile `unmap_host()` + 4-thread blocked NEON fallback).

All runs pinned to `cpu4..cpu7` (`taskset f0`), `--threads 4`, `-march=armv8.2-a+dotprod+fp16`, `GGML_LTO=ON`.

### `jfk.wav` (`11.000s`, 16 kHz mono)

| Model | Backend | Cache Hits | Compile ms | Encode ms | Decode ms | Total ms | Speed (`×RT`) | TPU Exec / Tiles |
|---|---|---:|---:|---:|---:|---:|---:|---|
| **`Parakeet Unified 0.6B`** | **EdgeTPU + NEON** | `97/97` | `1,589` (warm) | **`1,205.2`** | **`76.8`** | **`1,326.0`** | **`8.30× RT`** | `181.9 ms` / 97 ops (1 tile/op) |
| `Parakeet Unified 0.6B` | CPU 4t tinyBLAS | — | — | `1,736.7` | `107.6` | `1,883.3` | `5.84× RT` | — |
| `Whisper EN-244` (`Q8_0`) | EdgeTPU + NEON | `24/24` | `159` (warm) | `3,923.9` | `1,816.0` | `5,787.5` | `1.90× RT` | `263.0 ms` / 24 ops (10 tiles/op) |
| `Whisper EN-244` (`Q8_0`) | CPU 4t tinyBLAS | — | — | `4,073.3` | `1,549.2` | `5,673.7` | `1.94× RT` | — |
| `Whisper L3-Turbo` (`Q5_0`) | EdgeTPU (UNGATED test) | `63/64` | `1,953` (warm) | `35,998.8` | `37,842.2` | `73,946.1` | `0.15× RT` | **GARBLED** — gated off via `MAX_DIM=4096` |
| `Whisper L3-Turbo` (`Q5_0`) | CPU 4t tinyBLAS | — | — | `64,373` | `2,773` | `67,268` | `0.16× RT` | Clean (`0.91%` WER) |

*(Note: On `Parakeet Unified 0.6B` `jfk.wav`, the `1,326.0 ms` run was the 2nd repeat after cold compile in the same session, isolating steady-state runtime without lazy cache load; first-call warm reload adds `~1.59 s` once per model open.)*

### Long Form (>30s): `product-names.wav` (`56.104s`, 16 kHz mono)

| Model | Backend | Cache Hits | Compile ms | Encode ms | Decode ms | Total ms | Speed (`×RT`) | Accuracy vs. CPU |
|---|---|---:|---:|---:|---:|---:|---:|---|
| **`Parakeet Unified 0.6B`** | **EdgeTPU + NEON** | **`97/97`** | `1,602` | **`10,842.0`** *(~9.24s steady)* | `597.2` | **`11,628.9`** *(~10.03s steady)* | **`4.82× RT`** *(5.60× steady)* | **WER `1.75%` vs CPU** (1 comma + fixed `"RAP Z"` → `"RAPZ"`; 485 TPU tiles in `793.5 ms`) |
| `Parakeet Unified 0.6B` | CPU 4t tinyBLAS | — | — | `12,607.4` | `603.5` | `13,365.1` | `4.20× RT` | Reference (all proper nouns intact, zero 30s chunking) |
| `Whisper EN-244` (`Q8_0`) | EdgeTPU + NEON | **`24/24`** | `207` | `3,748.0` | `13,496.7` | `17,351.3` | `3.23× RT` | **WER `2.63%` vs Parakeet CPU** (caught `"Personalize"` at 30s seam; `"Quark"` on 2nd `"Quirk"`) |

### Earlier CPU / Vulkan Shootout Reference (`transcribe-bench`)

| Model | Backend | `jfk.wav` (`11.0s`) | `product-names.wav` (`56.1s`) |
|---|---|---:|---:|
| `Nemotron Streaming 0.6B` (`Q4_K_M`) | CPU 4t KleidiAI | `2,650 ms` (`4.15× RT`) | `21,043 ms` (`2.67× RT`, `35.45%` WER) |
| `Nemotron Streaming 0.6B` (`Q4_K_M`) | CPU 4t tinyBLAS | `3,417 ms` (`3.22× RT`) | `18,837 ms` (`2.98× RT`, `35.45%` WER) |
| `Whisper EN-244` (`Q8_0` ACFT) | Vulkan (Mali-G78) | `20,286 ms` (`0.54× RT`) | — (`3.25×` slower than CPU) |
| `Parakeet Unified 0.6B` (`Q4_K_M`) | Vulkan (Mali-G78) | **ABORT** | `GGML_ASSERT` `ggml-vulkan.cpp:7388` |

### Why `MAX_DIM = 4096` Protects Whisper `Large-v3-Turbo`
- Whisper `Large-v3-Turbo` (`d_model=1280`, `d_ff=5120`) exhibits extreme emergent channel outliers across its 32 encoder blocks; 8-bit per-row `amax` quantization crushes non-outlier channels to zero, producing multilingual gibberish even though its encoder sped up `1.79×` (`64.4s → 36.0s`).
- Setting `kDefaultMaxDim = 4096` (`TRANSCRIBE_EDGETPU_MAX_DIM`) keeps `Large-v3-Turbo` (`5120 > 4096`) safely on 4-thread `cpu4..7` NEON `tinyBLAS` (`0.91%` WER, `0 MB` TPU RAM overhead) while giving **`Parakeet Unified 0.6B`** (`<= 4096`, `97` layers / `388 MB`) and **`Whisper EN-244`** (`<= 3072`, `24` layers / `54 MB`) full `google-edgetpu` v2.0 acceleration.

---

## 3. Production Build: Voice Input 6a Max (`org.swordintel.voiceinput.pixel6a`, `v2.1-pixel6a-tpu-max`)

Built side-by-side (leaving `org.futo.voiceinput.pixel6` and `/home/john/futo` untouched) from `futo-voice-input` (`master` / `cfdd409`, `transcribe.cpp` @ `2763a3e`):

- **Version:** `versionCode 101`, `versionName "2.1-pixel6a-tpu-max"`.
- **Engine flags:** `-DGGML_NATIVE=OFF -DGGML_CPU_ARM_ARCH=armv8.2-a+dotprod+fp16 -DGGML_LTO=ON -DTRANSCRIBE_VULKAN=OFF -DGGML_CPU_KLEIDIAI=OFF -DFUTO_INFERENCE_THREADS=4 -DFUTO_INFERENCE_AFFINITY=1 -Wl,-z,max-page-size=16384`.
- **Hybrid Compute Path:** `TRANSCRIBE_BACKEND_CPU_ACCEL` layers `ggml-edgetpu` (`google-edgetpu` v2.0, `M_tile=160`, `MIN_KN=2,097,152`, `MAX_DIM=4096`, `MAX_MB=440`, `codeCacheDir/edgetpu_nnapi_cache`) directly ahead of 4-thread `cpu4..7` NEON `tinyBLAS` + Android ADPF (`APerformanceHintManager`).
- **Automatic Safety Fallback:** Retries `TRANSCRIBE_BACKEND_CPU` if `CPU_ACCEL` open ever returns `TRANSCRIBE_ERR_BACKEND`, checks live `MemAvailable >= 180 MB` before compiling new layers, and uses a 4-thread blocked NEON fallback if any layer fails at runtime.
- **Telemetry:** `voiceinput.cpp` logs `[edgetpu:infer]` and `[edgetpu:stream]` metrics (`dev`, `compiled`, `hits`, `weights`, `ops`, `tiles`, `fb`, `exec`, `quant`, `dequant`) to `logcat`.
- **Default English model:** **`Parakeet Unified-600`** (`parakeet-unified-en-0.6b-Q4_K_M.gguf`). Zero 30-second audio limit; all 4 pre-provisioned models live in `/sdcard/Android/data/org.swordintel.voiceinput.pixel6a/files/`.
- **ART compilation:** `cmd package compile -m speed -f org.swordintel.voiceinput.pixel6a`.

### Rebuild Command

```sh
cd "/home/john/Fucking-voice-shit./futo-voice-input"
ANDROID_HOME=/home/john/Android/Sdk ./gradlew --no-daemon --max-workers=30 :app:assembleFDroidRelease
adb -s 29191JEGR05709 install -r app/build/outputs/apk/fDroid/release/app-fDroid-release.apk
adb -s 29191JEGR05709 shell cmd package compile -m speed -f org.swordintel.voiceinput.pixel6a
```
