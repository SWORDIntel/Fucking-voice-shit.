# Roadmap — Pixel 6a Offline Voice

Status key: `[x]` done (implemented + verified on hardware), `[ ]` planned.
Hardware evidence for every done item: [docs/PIXEL_6A_BENCHMARKS.md](docs/PIXEL_6A_BENCHMARKS.md).

## Phase 1 — Silicon characterization (done)

- [x] NNAPI/Vulkan/Termux capability probes on `bluejay` (`native/probe.c`)
- [x] EdgeTPU Darwinn architecture probe: transport (ashmem vs memfd), `CONV_2D 1×1`
      `SYMM_PER_CHANNEL` vs `FULLY_CONNECTED`, dynamic-weight FC, compile caching, 32-layer
      RAM capacity, bilinear row/channel normalization accuracy
- [x] Engine shootout: Mali-G78 Vulkan (eliminated: 3.25× slower, crashes on Parakeet),
      KleidiAI (loses to tinyBLAS on Parakeet 0.6B), 4-thread `cpu4..7` NEON tinyBLAS
- [x] Model shootout: Parakeet Unified-600 (winner), Whisper EN-244, Nemotron Streaming-600
      (35% WER long-form), Whisper Large-v3-Turbo (0.16× RT, accuracy ok)

## Phase 2 — EdgeTPU acceleration (done)

- [x] `ggml-edgetpu` GGML `ACCEL` backend (upstreamed-in-repo at
      `futo-voice-input/app/src/main/cpp/transcribe.cpp` @ `6834e7d`): ashmem + Burst +
      `setReusable` + `setCaching`, `M_tile=160`, `MAX_DIM=4096` accuracy guard, memory guard,
      per-layer NEON fallback
- [x] End-to-end: Parakeet `8.30× RT` (jfk) / `4.82× RT` (56 s), `1.75%` WER vs CPU,
      `97/97` cache hits; EN-244 long-form `3.23× RT`
- [x] Voice Input 6a Max `v101` release build: install, ART speed-profile, live telemetry,
      zero-root provisioning, idle-model eviction, side-by-side with upstream
- [x] Operator docs, patch bundles, `scripts/pixel6a.sh` helper

## Phase 3 — v2 candidates (planned)

- [ ] **EN-244 smart gating:** TPU is net-slower on short clips (jfk `5787` vs `5674 ms`) because
      decode dominates; gate EN-244 TPU by clip length or tile decoder-cross FFNs for the
      56 s+ path (encode 3,748 → target <3,000 ms).
- [ ] **Large-v3-Turbo int8 path:** mixed-precision outlier handling (keep outlier channels in
      fp16 on CPU, int8 the rest) or QAT to beat the `MAX_DIM=4096` accuracy wall; encoder
      already showed `1.79×` when forced.
- [ ] **Install-time cache precompile:** walk all Parakeet shapes once after install/first open
      so first dictation skips the ~1.6 s lazy compile; ship warm cache under `code_cache`.
- [ ] **Automated WER harness:** wire `scripts/score_asr.py` to on-device transcript pulls;
      regression-gate every backend change on jfk + product-names refs.
- [ ] **Thermal/battery soak:** 30 min sustained dictation; verify ADPF boost behavior and
      `MemAvailable` guard under background load.
- [ ] **Upstream tracking:** rebase procedure against `futo-org/voice-input` master using
      [docs/patches](docs/patches/README.md); watch for upstream ggml/whisper.cpp changes that
      touch `ggml-backend-reg.cpp`.
- [ ] **Next-silicon port:** same `ggml-edgetpu` abstraction on Pixel 8/9 (G3/G4, NNAPI feature
      level ≥ 1000008+); re-run the probe suite before porting tiles.
- [ ] **Bench CLI ADPF + >30 s tile-gate analysis:** 2026-12-23 on-device revalidation passed
      (TPU engages, `cache_hits=96/97`, `fallback=0`, app boots clean, IME selected), but
      CLI `encode` read at parity with strict CPU on a 33 s LibriSpeech clip while pure TPU
      `exec` was only 516 ms — suspected missing ADPF clock boost in the bench CLI. Wire
      `APerformanceHint` into `transcribe-cli` and re-baseline before trusting CLI deltas.
- [ ] **Streaming partials:** Nemotron/Parakeet streaming decode path pinned to `cpu4..7` with
      partials displayed while EdgeTPU encoder runs; keep little cores (`cpu0..3`) for audio I/O.
