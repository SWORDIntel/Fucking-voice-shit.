# Roadmap — Pixel 6a Offline Voice

Status key: `[x]` done (implemented + verified on hardware), `[ ]` planned.
Historical backend evidence: [docs/PIXEL_6A_BENCHMARKS.md](docs/PIXEL_6A_BENCHMARKS.md).
Current deployment and validation scope: [v112 summary](docs/V112_DEPLOYMENT.md).
`bench-build/` references are ignored local evidence paths, not published artifacts.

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
- [x] **Beat strict CPU in the Parakeet CLI without raising measured WER:** ggml CPU
      fallback + 160 MiB TPU budget. Two 12-clip passes saved 16.8–20.3% total wall time;
      all four passes scored 24 errors / 906 reference words. See the operator manual.
- [ ] **App acceptance:** apply the measured budget to Parakeet only, verify stop-to-text
      latency on short dictations and held-out speech, including first use after eviction.
      ADPF's contribution has not been isolated.
- [ ] **Streaming partials:** Nemotron/Parakeet streaming decode path pinned to `cpu4..7` with
      partials displayed while EdgeTPU encoder runs; keep little cores (`cpu0..3`) for audio I/O.

## EN-244 app validation

- [x] Archive earlier detached EN-244 ACFT/offline diagnostics: warm medians
      1.70–1.76 s versus 2.48–2.53 s, unchanged 0/53 errors. Their `/foreground`
      CPU0–5 placement differs from keyboard use; these are not current speed results.
- [x] Add a bounded 60 s replay fixture and exact-limit/one-extra-sample unit test;
      preserve the complete 57.85 s synthetic seam-test audio and full reference.
- [ ] Establish a robust incremental EN-244 improvement beyond its existing tuned
      backend. Interrupted v103 output was recovered; detached CPU0–5 timings are
      not keyboard metrics. v105 polling benefit remains unproven under differing
      thermal states; current evidence: `bench-build/futo-r5-20261223/DEVICE-VALIDATION.md`.
- [x] Separate fresh NNAPI compilation, model reload and warm inference; v105 cache
      primes show 0 hits, signed-update restores show EN-244 23/24 and Parakeet 40/40.
- [ ] Complete Parakeet/EN-244 physical mic-release-to-real-editor acceptance.
      Replay is not this gate; no end-to-end speed claim yet.
- [x] Restore verified v104 signed release after v105 tests, preserve main app data,
      remove only instrumentation APK, and verify release hash/UI/default LatinIME.

## Corrected CPU placement / remaining acceptance

- [x] Verify actual FUTO IME uses `/top-app` (0–7) with native worker masks 4–7;
      require matching placement in visible-host replay and restore original IME.
- [x] Complete corrected v104 short and long replay: EN-244 warm ~20% faster than
      strict CPU; unchanged short/long text. Older detached CPU0–5 timings do not
      establish keyboard performance.
- [ ] Meet Parakeet's 15% warm target: earlier corrected v104 was ~12%; the latest
      full retained-policy replay (v109) was 6.3%. v112 only had focused smoke checks.
- [x] Verify v105 OS-managed cache survives signed debug APK switches and uses the
      actual platform fingerprint namespace: EN-244 23/24 and Parakeet 40/40 initial
      restore hits. One EN-244 miss remains; OS cache reclamation is still possible.
      Cache pass is not v105 performance acceptance; v104 release was restored.

## Hybrid dispatch closeout (2026-12-23)

- [x] Route already-rejected EdgeTPU weight keys directly to CPU on later graphs;
      preserve instance isolation, successful delegation and numerical parity.
      Observed fallback forwarding 342 → 57 with 240 TPU operations unchanged;
      not a 15% speed claim.
- [x] Profile the top-app encoder bottleneck, reject the 256 MiB regression,
      restore 160 MiB/private `poll=0`, remove the diagnostic kernel profiler
      and verify both-model smokes.
- [x] Restore signed non-debuggable v104 release, verify pulled hash/UI/LatinIME,
      retain user data and remove only instrumentation package after final tests.
      Evidence: `bench-build/futo-r12-routing160-20261223/REPORT.md`.
      Parakeet's 15% target and physical microphone acceptance remain open.

- [x] Build and deploy signed production v112 on explicit operator request;
      preserve app data/default LatinIME, verify signer/ABI/native optimization,
      non-debuggable v112 package, pulled APK hash and visible r12 Settings UI.
      `bench-build/futo-r12-routing160-20261223/deploy/DEPLOYMENT.md`.

- [x] Document v112 deployment and validation scope without raw phone data.
- [x] Export the reviewed v112 app/native commits into refreshed binary-capable
      patch bundles, verify clean-clone application and reconciled source-tree
      equality, and publish them in the SWORDIntel repo (upstream FUTO remotes
      untouched). Replayed commit IDs can differ when signatures/committers differ.

## Host package preparation (not hardware acceptance)

- [x] Reuse one lazily owned default CPU backend pool with private `poll=0`; real host numerical/lifecycle
      checks and ASAN/UBSAN cover direct/saved plans, 2→4→2 resizing, borrowed external pools,
      cancellation/retry and exact teardown. No handset speedup claimed; see
      `bench-build/futo-poll0-20261223/evidence.md` (v104 sleeping-pool followup).
- [x] Prepare v105/r5 with private bounded `poll=1` and OS-managed, fingerprint-isolated
      NNAPI cache; focused real-backend normal/ASAN/UBSAN checks and all five signed APKs
      verified. Phone cache persistence subsequently passed; warm performance and
      physical mic acceptance did not pass. v105 release was not installed.
      Evidence: `bench-build/futo-r5-20261223/EVIDENCE.md`.

- [x] Archive obsolete JVM extractor test/fixtures with explicit coverage gap; pass focused native
      mel test; build checksummed strictCpu/tuned debug app+test pairs and v102 release with
      production acceleration preserved. Evidence: `bench-build/futo-app-20261223/package-validation.md`.
- [x] Refresh only strictCpu/tuned instrumentation APKs after the test harness native-init fix;
      preserve prior test APKs and app APKs, verify signatures/checksums. Host packaging only;
      earlier device replay failures remain failures until coordinator rerun. Same evidence above.
- [x] Repackage strictCpu/tuned replay app+test pairs with effective `-O2` matching release;
      archive unoptimized pairs, verify native section equivalence/signatures and unchanged
      release/fixtures. Host packaging only; package-validation addendum records evidence.
