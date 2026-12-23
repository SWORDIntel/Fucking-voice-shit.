# Historical patch bundles

These archives preserve an earlier **v101-era snapshot**, based on
`futo-org/voice-input` at `cfdd409` and its `transcribe.cpp` submodule at `2763a3e`.
They are **not a complete v112 source export**: later cache, CPU-pool, routing and
replay-test changes still live in ignored local checkouts. See the
[current deployment record](../V112_DEPLOYMENT.md).

| File | Repository | Archived contents |
|---|---|---|
| `futo-voice-input-6a-max.mbox` | `futo-voice-input` | Four earlier commits: JNI EdgeTPU wiring/pinning/ADPF, fDroid flavor and provisioning, Parakeet default/eviction/telemetry, native submodule pointer. |
| `transcribe-cpp-edgetpu.mbox` | Native `transcribe.cpp` submodule | One earlier `ggml-edgetpu` NNAPI ACCEL backend commit. |

## Historical replay

Initialize the native submodule at the archived base before applying its patch;
apply the native archive before the parent archive that records a native commit
pointer. Replaying mail can produce different commit IDs, so reconcile the parent
pointer with the reconstructed native commit. Do not use these historical bundles
as a v112 clean-clone recipe or expect a clone to fetch unpublished local commits.

## Preparing a future current export

Review and commit the intended native changes first, then the app changes and
native pointer in their local repositories. Merely running `format-patch` excludes
all uncommitted working-tree changes and therefore does not currently capture v112.
Do not push those repositories' upstream remotes as a side effect of a docs update.

After the reviewed changes are committed, the archive commands from this wrapper
repository root are:

```sh
git -C futo-voice-input format-patch cfdd409..HEAD --stdout > docs/patches/futo-voice-input-6a-max.mbox
git -C futo-voice-input/app/src/main/cpp/transcribe.cpp format-patch 2763a3e..HEAD --stdout > docs/patches/transcribe-cpp-edgetpu.mbox
```

A refreshed export still needs a clean-checkout application/build test, reconciled
submodule references and the release verification described in the deployment
record before it can be called a reproducible v112 source bundle. That work is
pending; this documentation commit does not change the mbox files.
