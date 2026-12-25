# Voice Input 6a Max v112 patch bundles

These archives export the reviewed local Voice Input 6a Max changes as of the
v112 deployment: **five app commits** on `futo-org/voice-input` base `cfdd409`
and **two native `transcribe.cpp` commits** on base `2763a3e`. They were generated
from local commit trees `66a2c41` (app) and `097d658` (native).

| File | Repository | Exported commits |
|---|---|---|
| `futo-voice-input-6a-max.mbox` | `futo-voice-input` | EdgeTPU JNI integration/pinning/ADPF; fDroid flavor; Parakeet default/eviction/telemetry; native submodule updates; v112 cache, replay harness, strict-CPU debug arm and metadata. |
| `transcribe-cpp-edgetpu.mbox` | Native `transcribe.cpp` submodule | NNAPI ACCEL backend; hybrid CPU-pool/fallback/routing fixes, model-scoped weight-budget hook and focused tests. |

For byte-for-byte source preservation, the patch exports exclude ignored build
products, APKs, model weights, recordings, logs and device screenshots. The app
series preserves the obsolete feature-extractor test snapshot as a rename inside
`app/legacy-tests/`.

The public SWORDIntel repository carries these patch exports; the upstream FUTO
repositories are read-only upstreams and were not pushed. Local checkouts may
contain retained benchmark assets not present here.

## Clean-clone replay (verified for v112)

Run from the wrapper repository root after cloning it. This initializes the
native submodule at its base, applies both series, and reconciles the replayed
native commit into the superproject:

```sh
git clone https://github.com/futo-org/voice-input.git futo-voice-input
git -C futo-voice-input checkout cfdd409
git -C futo-voice-input submodule update --init app/src/main/cpp/transcribe.cpp

git -C futo-voice-input/app/src/main/cpp/transcribe.cpp am --committer-date-is-author-date "$PWD/docs/patches/transcribe-cpp-edgetpu.mbox"
git -C futo-voice-input am --committer-date-is-author-date "$PWD/docs/patches/futo-voice-input-6a-max.mbox"

# Replayed commits can receive new IDs/signatures. Point the final app commit at
# the newly replayed native commit.
git -C futo-voice-input add app/src/main/cpp/transcribe.cpp
git -C futo-voice-input commit --amend --no-edit
```

`git am` requires a configured Git identity. `--committer-date-is-author-date`
keeps author/committer timestamps aligned when reproducing the source; replayed
commit IDs still differ when signing or committer identity differs from the
original commits. The amends step is therefore required even if all patches apply.

The 2026-12-25 clean-clone check applied both mboxes without source conflicts,
reconciled the submodule link, and verified the replayed native tree equals the
reviewed native tree. Every tracked app tree entry except the replayed gitlink
matched the reviewed app tree, and the reconciled gitlink (and native submodule
tree) matched the replayed native commit. A full Android APK rebuild was not rerun
for that export check; the deployed v112 APK and its native unit/smoke evidence
were verified separately.

## Regenerating the exports

After committing reviewed native changes first and then the app change recording
the new submodule pointer, regenerate from the wrapper root:

```sh
git -C futo-voice-input/app/src/main/cpp/transcribe.cpp format-patch --binary 2763a3e..HEAD --stdout > docs/patches/transcribe-cpp-edgetpu.mbox
git -C futo-voice-input format-patch --binary cfdd409..HEAD --stdout > docs/patches/futo-voice-input-6a-max.mbox
```

Use `--binary` so added/removed binary fixtures remain applicable. Re-run the
clean-clone check and update the recorded commit IDs after any new export.
