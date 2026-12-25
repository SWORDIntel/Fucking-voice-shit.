# Voice Input 6a Max v112 deployment

Signed **production v112** (`2.1-pixel6a-tpu-max-r12-routing160`) was deployed to the
Pixel 6a on 2026-12-23. It replaces the earlier v104 rollback. This is the release
APK, not the debug replay or strict-CPU benchmark build.

## Installed configuration and verification

- Package: `org.swordintel.voiceinput.pixel6a`; versionCode **112**, ARM64 only,
  non-debuggable, production acceleration enabled.
- Canonical Parakeet Unified TPU weight budget: **160 MiB**. Privately owned CPU
  pools use `poll=0`; caller-supplied pool settings and ownership are unchanged.
- Backend-instance capability narrowing sends already-rejected TPU weight keys
  directly to CPU on later graphs. Successful delegation and model precision
  are unchanged. Per-operation diagnostic kernel profiling was removed.
- NNAPI cache: `cacheDir/edgetpu_nnapi_cache/SHA256(Build.FINGERPRINT)`, retaining
  the v105 update-persistence fix. The OS can still reclaim this cache.
- The existing signer was retained. `adb install -r` preserved app data; no
  uninstall or data/cache clear was used. Parakeet selection and default LatinIME
  were unchanged; no instrumentation APK remained installed.
- Source checksums matched before and after the release build. All 155 inference
  translation units and JNI used effective `-O2` with `NDEBUG`. Seven native
  source/object/link/packed-ELF checks passed. Production backend and profiler
  absence were verified in the package.
- The installed APK was pulled back and matched the built release. Settings
  visibly showed r12; its captured startup log had no fatal exception, native
  fatal signal, JNI load error or ANR.

**Deployed APK SHA-256:**

```text
647c6ad22e6097ef788d3bdab740cb34683824d896de815d02b84a98da0afab4
```

**Existing signing-certificate SHA-256:**

```text
d85401ad8be8cf7a3aa81dd9a59176ecd678d0c50abb9aa6507318442aaf1213
```

These identify the retained deployed artifact; they do not promise byte-identical
APK output from a later rebuild. Formal independent signed promotion was
unavailable; operator-authorized deployment is not a claim that gate passed.

## Performance evidence and limits

The last full five-clip comparison with the retained 160 MiB/routing/sleeping-pool
policy was **v109**, before removal of diagnostic per-operation profiling:

| Model | Tuned warm median | Strict CPU warm median | Observed reduction |
|---|---:|---:|---:|
| Whisper EN-244 | 592.722 ms | 737.373 ms | 19.6% |
| Parakeet Unified | 576.110 ms | 614.846 ms | 6.3% |

Each round had 0/53 word errors and identical paired transcripts. This reused,
single-speaker sample is not independent-speech coverage or statistical proof.
Before/after thermal severity and big-CPU cooling states were zero; frequency
and unrelated background activity were not isolated.

The metric is **paced audio EOF to local editor commit**, not physical microphone
release. Detached `/foreground` CPU0–5 results must not be substituted for visible
`/top-app` CPU0–7 replay with worker masks4–7.

Final **v112** validation comprised four one-clip CPU/tuned model smoke tests,
6 focused normal checks and 3 ASAN/UBSAN checks. Text remained unchanged. This was
not a new full v112 performance comparison; release deployment ran no new
recognition benchmark. First-use compilation/model load are separate from warm
medians. The >=15% target for **both** models, physical AudioRecord/VAD and
cross-process IME-to-editor acceptance remain **open**.

A 256 MiB trial regressed Parakeet to 643.706 ms versus 615.288 ms CPU and was
rejected. A 352 MiB build was never exercised; 192 MiB was not tested. The deployed
release retains 160 MiB. No thermal or security controls were disabled.

See [the replay harness](APP_REPLAY_HARNESS.md) for boundaries and
[the operator manual](VOICE_INPUT_6A_MAX.md) for configuration.

## Source and patch scope

`futo-voice-input/`, `models/` and `bench-build/` are ignored local directories.
This repository does not publish APKs, model weights, recordings, transcripts,
screenshots or raw device logs.

Local retained paths, when present on the build workstation:

- `bench-build/futo-r12-routing160-20261223/apks/release/app.apk`
- `bench-build/futo-r12-routing160-20261223/deploy/DEPLOYMENT.md`
- The adjacent `release-validation.json`, `installed-validation.json`, source
  checksum receipts and pulled-APK/UI evidence.
- Earlier experiment results under `bench-build/futo-app-20261223/results/`.

The tracked [patch bundles](patches/README.md) now export the reviewed v112 source
series (five app commits and two native commits). Clean-clone replay was verified
on 2026-12-25 with submodule-pointer reconciliation; replayed commit IDs can differ
due to signatures or committer identity even when source trees match. The upstream
FUTO repositories were not pushed.
