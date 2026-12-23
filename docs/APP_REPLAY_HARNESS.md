# App replay diagnostic (not the keyboard acceptance gate)

`futo-voice-input/app/src/androidTest/java/org/futo/voiceinput/RecognitionReplayTest.kt`
feeds complete, checksummed PCM16 mono 16 kHz WAVs through the production
`ModelManager -> MultiModelRunner -> WhisperGGML -> JNI` pipeline. It commits the
result on the main thread into an actual local `EditText` `InputConnection` and
checks the inserted text. No production activity, receiver or replay API is added;
the IME service itself is unchanged.

Current production deployment: [v112 release record](V112_DEPLOYMENT.md). The
commands below install debug diagnostics over the same application ID; they are
not needed to use the deployed release. Run only with renewed device access and
exclusive coordination, then restore a signed release.

## Build and run (coordinator owns device serialization)

From `futo-voice-input`, with `ANDROID_HOME` set, prepare each arm separately:

```sh
./gradlew --max-workers=30 -PfutoTestBackend=strictCpu :app:assembleFDroidDebug :app:assembleFDroidDebugAndroidTest
# Preserve both APKs before rebuilding this same output directory:
./gradlew --max-workers=30 -PfutoTestBackend=tuned :app:assembleFDroidDebug :app:assembleFDroidDebugAndroidTest
```

Only `strictCpu` and `tuned` are accepted. The property selects a compile-time JNI
backend in **debug** builds; release builds retain production acceleration. There is
no runtime backend Intent override. Native logcat emits `[replay] compiled_backend=`;
retain the native backend/fallback logs as proof of actual accelerator use (the
compiled label alone does not prove accelerator execution). Both arms keep the same
thread/affinity, ADPF, model and decoding configuration. This is a backend A/B, not
an isolation of ADPF's contribution. With the property present, debug native C/C++
flags match release (`-O2 -g -DNDEBUG`). Verify the last optimization flag in every
inference translation unit in `compile_commands.json`, not just the JNI target.
Earlier debug runs with unoptimized C kernels are invalid performance evidence;
their artifacts remain under `apks/unoptimized-*` and `results/cpuA4-*`.

## CPU placement prerequisite

On this Pixel 6a, a detached instrumentation process runs in `/foreground`
(cores 0–5), but the real visible FUTO keyboard runs in `/top-app` (cores 0–7)
and native workers were observed on 4–7. Those are different resource limits.
Earlier detached timings must not be presented as actual keyboard performance.

The current test opens the existing FUTO Settings activity, keeps its window
awake only for the test, and requires `/top-app` before and during measurement.
It records `executionContext`, `processCpuset`, and post-timing `threadCpuMasks`.
The activity is finished in `finally`; no lock timeout, USB policy, or persistent
power setting is changed. This matches measured CPU eligibility, not the actual
microphone, VAD, service lifecycle, or cross-process editor boundary.

## Fixture staging

Install/run only after coordinating exclusive phone access. Debug uses the same
fDroid application ID as production: save existing artifacts/data as appropriate
before replacement. In the target app's private `files/replay/`, stage:

* `manifest.tsv`: one row `id<TAB>filename.wav<TAB>sha256<TAB>full reference`;
  optional `#` comments, no header. 1–32 unique files/ids, ASCII safe filenames.
* Complete PCM16 mono 16 kHz RIFF WAVs, 1 sample–60 s each. `LIST`/other
  metadata chunks are skipped with validated sizes/padding; file size is capped at
  1920044 + 65536 bytes. No truncation, resampling or inference-time downloads.
  SHA-256 is verified before inference. The exact 60 s limit and one-extra-sample
  rejection have focused unit coverage. A 57.85 s concatenation fixture exercises
  the >30 s boundary; it is not independent held-out speech.

The coordinator originally prepared five full 1.91–4.63 s clips under
`bench-build/futo-app-20261223/heldout/`; `manifest.jsonl` and `source-rows.json`
retain their references and provenance; `manifest.tsv` is prepared alongside them
without altering WAVs or references. These are a **small single-speaker validation
set**. They have since been reused in profiling and candidate comparisons and
must no longer be described as fresh held-out data. The earlier twelve LibriSpeech
clips, JFK and product-names are not fresh held-out data either; independent speech
coverage remains a separate requirement.

For a debug app, stage private fixtures directly; `run-as` does not inherit the
app's scoped external-storage mount on this device:

```sh
PKG=org.swordintel.voiceinput.pixel6a
adb shell run-as "$PKG" mkdir -p files/replay
for file in fixtures/manifest.tsv fixtures/*.wav; do
  adb exec-in run-as "$PKG" dd "of=files/replay/$(basename "$file")" bs=65536 < "$file" >/dev/null
done
```

Do not use `tee` here: `exec-in` does not drain stdout, so the transfer can stop
early. Fixture hashes are checked before inference. Use the application model
manager initialization path to load JNI; direct construction skips that loader.

Example device command after staging and installing the matched app/test APKs:

```sh
adb shell am instrument -w \
  -e class org.futo.voiceinput.RecognitionReplayTest#replayToLocalEditor \
  -e replayModel parakeet-unified-en -e replayRounds 4 -e replayTier 1 \
  org.swordintel.voiceinput.pixel6a.test/androidx.test.runner.AndroidJUnitRunner
```

`replayTier` defaults to **1**, matching the production setting. Optional tier 3 is
an offline-only comparison and must remain separately labeled. Round 0 of each
clip follows `ModelManager.cleanUp()`; later rounds reuse the loaded model. This
is **model-object eviction**, not OS page-cache eviction or NNAPI disk-cache
clearing. Startup/load and first-after-eviction results must remain separate from
warm medians. Do not delete NNAPI caches unless deliberately testing compilation.

## What the timestamps mean

An independent `Dispatchers.Default` producer schedules 320-sample (20 ms) blocks
against a monotonic clock. Its channel cannot drop blocks; its maximum queued
content is bounded by the validated 60 s clip. It stamps EOF after sending the
complete final block and before closing the channel, independent of the inference
collector. JNI feed/finalization backlog therefore remains inside the tail metric.

`files/replay-results.ndjson` is append-only, with a status bundle per successful
sample. Pull/retain it separately for each arm/run. Each row records backend,
model key/id, tier, WAV digest, reference, transcript, edit count/reference words,
load state, load/feed/tail/commit durations. English word scoring lowercases and
ignores punctuation while keeping contractions. All failures fail the test;
inference/editor failures also append an error row (no synthetic timing or silently
successful inference).

* `eofToCommitNs`: **paced producer EOF to local editor commit**, including queued
  inference and main-thread result delivery. This is not microphone release.
* `startToCommitNs`: before model preload to commit, including paced audio duration.
* `loadNs`, `feedNs`, `eofToResultNs`, `resultToCommitNs`: distinct boundaries.

The final harness also records runtime `appVersionCode` from `PackageInfo` and
post-commit `memoryAfter` fields: `processVmHwmKiB`, `processRssKiB`,
`processPssKiB` and `systemMemAvailableKiB`. Sampling occurs after the committed
timestamp, but can affect inter-round timing. These snapshots are not continuous
pressure monitoring and app memory excludes external NNAPI HAL allocations.

The harness does **not** exercise `AudioRecord`, focus/routing, VAD, permission
flow, `AudioRecognizer` lifecycle, `RecognizerView`, the actual IME listener, Binder
or a remote application's editor. It is a reproducible app/JNI diagnostic, **not**
proof of >=15% lower physical mic-release-to-inserted-text latency or acceptance.
The coordinator must still perform that real keyboard A/B, with no added word
errors and separate first use after eviction.

### v105 validation outcome (2026-12-23)

Signed debug APK switches preserved the new platform-namespaced NNAPI cache:
EN-244 initially restored 23/24 entries and Parakeet 40/40. Short warm medians
were EN-244 590 ms versus 698 ms CPU, Parakeet 717 ms versus 697 ms CPU; paired
text matched and every short round had 0/53 errors. Thermal cooling states varied
between arms, so no causal polling improvement or physical acceptance is claimed.
The prior signed v104 release was restored with data retained, pulled hash and
non-debuggable/UI state verified, LatinIME unchanged, and only the test package
removed. Raw `r5_*` runs remain under `bench-build/futo-app-20261223/results/`;
checked report: `bench-build/futo-r5-20261223/DEVICE-VALIDATION.md`.

### Final dispatch closeout

V112 non-profiled one-clip smokes passed for both models and both CPU/tuned arms,
with identical text and post-commit memory/runtime-version records. These are
smoke tests, not a new five-clip acceptance pass. The 256 MiB policy was rejected;
final source uses 160 MiB/private `poll=0`. The closeout initially restored v104;
a subsequent explicit deployment installed signed production v112 and removed the
test APK. [Deployment evidence and performance scope](V112_DEPLOYMENT.md) are
summarized in the tracked docs; raw captures remain local under
`bench-build/futo-r12-routing160-20261223/`. Physical mic/VAD/remote-editor
acceptance and Parakeet's 15% target remain open.

## Focused checks

```sh
./gradlew --max-workers=30 :app:testFDroidDebugUnitTest --tests org.futo.voiceinput.ReplayFixtureTest
./gradlew --max-workers=30 :app:compileFDroidDebugAndroidTestKotlin
```

Host tests cover manifest paths/bounds/duplicates, WAV hash/header/rate/length,
PCM normalization, edit-distance scoring and monotonic/missing timestamp errors.
The device test checks real JNI execution, editor insertion and error propagation.
