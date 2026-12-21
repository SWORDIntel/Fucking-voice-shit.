# Patch Bundles

Durable export of the local Voice Input 6a Max patch set (upstream base: `futo-org/voice-input`
`cfdd409`, `transcribe.cpp` submodule base `2763a3e`). The canonical copies live in the local
commits; these mboxes are the re-clone insurance.

| File | Repo | Contents |
|---|---|---|
| `futo-voice-input-6a-max.mbox` | `futo-voice-input` | 4 commits: JNI EdgeTPU wiring/pinning/ADPF, fDroid flavor + provisioning, Parakeet default + eviction + telemetry, submodule pointer bump. |
| `transcribe-cpp-edgetpu.mbox` | `futo-voice-input/app/src/main/cpp/transcribe.cpp` | 1 commit: `ggml-edgetpu` NNAPI ACCEL backend. |

Apply:

```sh
git clone https://github.com/futo-org/voice-input futo-voice-input
git -C futo-voice-input am /path/to/futo-voice-input-6a-max.mbox
cd futo-voice-input/app/src/main/cpp/transcribe.cpp
git am /path/to/transcribe-cpp-edgetpu.mbox
```

Refresh after new commits:

```sh
git -C futo-voice-input format-patch cfdd409..HEAD --stdout > docs/patches/futo-voice-input-6a-max.mbox
git -C futo-voice-input/app/src/main/cpp/transcribe.cpp format-patch 2763a3e..HEAD --stdout > docs/patches/transcribe-cpp-edgetpu.mbox
```
