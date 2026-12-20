# Offline voice models on a 6 GB Pixel 6a

**Best known for this use:** FUTO 1.3.7-family + EN244. **Best larger model to try first:** upstream whisper.cpp + quantized Whisper large-v3-turbo. **Best direct English-only comparison above EN244:** medium.en. These are recommendations, not scores from this handset.

| Model | Size / language | Runtime to test | Why choose it, and what could go wrong |
|---|---|---|---|
| Whisper base.en (EN74) | 74M; English | FUTO or whisper.cpp | Fast control for short clips. Use it to check whether latency or audio handling, rather than raw accuracy, is the issue. |
| FUTO EN244 | Whisper small.en class, 244M; English | Old FUTO CPU baseline | Familiar dictation; FUTO uses ACFT for variable-length short inputs. The stock OpenAI small.en model is not identical to FUTO's fine-tune. |
| Whisper medium.en | 769M; English; upstream unquantized GGML about 1.5 GiB | Recent whisper.cpp; try a quantized build if necessary | The direct larger English-only step. Autoregressive decoder can make it slow on mobile; measure instead of assuming a larger model wins. |
| Whisper large-v3-turbo Q5_0 | About 0.8B; multilingual; 547 MiB GGML file | Recent whisper.cpp CPU first, then a separate Vulkan test | Strong larger-model candidate for offline paragraph dictation. Force English to avoid language selection as a confounder. Faster architecture than full large-v3, not guaranteed realtime or more accurate for this speaker. |
| Whisper large-v3 Q5_0 | ~1.55B; multilingual; ~1.1 GiB GGML file | Recent whisper.cpp, ceiling experiment | Could load, but decoding, RAM headroom, shared GPU allocations and sustained heat can make it a poor daily keyboard. Don't buy hardware or alter the OS based on loadability alone. |
| asr4all Medium / Large | 55.6M / 96.8M including punctuation/error-correction model; English in FUTO's published mobile lineup | FUTO standalone v2, manual English, mid streaming tier | Low-latency estimates while speaking. Test final versus partial output separately; selecting a higher streaming tier also changes latency without changing weights. |
| Parakeet TDT v2 / v3 | ~0.6B; v2 English, v3 25 European languages | FUTO v2 options / compatible ONNX Android app | Different recognizer family and worthwhile accuracy comparator. Parakeetype uses a Parakeet-derived variant, not necessarily the exact same v3 checkpoint. In FUTO, TDT is non-streaming. |
| Nemotron 3.5 streaming / Labs Unified | ~0.6B variants | Use a runtime specifically supporting the exact checkpoint | Streaming and controllable lookahead, but don't infer that a new Unified checkpoint is supported by the stable FUTO build simply because both have Nemotron in the name. |
| Qwen3-ASR 0.6B | ~0.6B; multilingual | Separate transcribe.cpp port; documented Q8_0 file 811 MB | Research candidate for accents/code-switching, not a confirmed daily-device build. Avoid the 1.7B option until the small version has measured headroom. |

Sources: [OpenAI model classes](https://github.com/openai/whisper#available-models-and-languages), [whisper.cpp weights](https://github.com/ggml-org/whisper.cpp/blob/master/models/README.md), [FUTO ACFT](https://github.com/futo-org/whisper-acft), [FUTO supported model families](https://docs.keyboard.futo.tech/improvements/voice-input-nightly-september-2026), [asr4all Medium](https://huggingface.co/futo-org/asr4all-m) / [Large](https://huggingface.co/futo-org/asr4all-l), [Parakeet v3](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3), [Nemotron Labs Unified](https://huggingface.co/nvidia/nemotron-labs-unified-asr-0.6b), [Qwen3-ASR port](https://gitlab.futo.org/keyboard/transcribe.cpp/-/blob/main/docs/models/qwen3-asr.md).

## What it takes to fit

- **Disk isn't memory.** Live usage includes decoder/encoder buffers, model state, caches, audio, Android, keyboard and shared GPU allocations. A downloaded 547 MiB model is not a 547 MiB runtime. A 6 GB phone does not give one foreground app all 6 GB.
- **Quantization is not a new speech model.** Q5 reduces the storage footprint versus the larger representation but it can affect results and speed. Compare with the same input and decoding parameters. FUTO's ACFT support and custom-model packaging are separate compatibility constraints.
- **Long input is not a bigger Whisper window.** Keep the recording alive independently of the inference window, and track duplicate or missing words at chunk joins. Keep the known-good short path for one-line messages. For GPU, test a build that exposes its actual backend and report CPU fallback honestly.
- **Accuracy is local.** Vendor word-error scores are not a head-to-head for your microphone, speech or terminology. No Turbo, Parakeet or TPU claim is verified on your phone yet.

## Suggested acceptance test

Record a private corpus once: ten short sentences with terms such as “would a smaller model be better”, “thumb”, “EN two four four”, “solder the SMD pad”; a paragraph of normal speech; and a 90-second dictation with sentences and pauses near 30 and 60 seconds. Copy the same WAVs to every runtime that supports file input. Normalize case and punctuation only for WER; separately record raw readability, technical identifiers, language switches and omissions. See [the scoring tool](../scripts/score_asr.py). Measure stop-to-final latency, cold initialization, peak memory if available and thermal behaviour after several back-to-back sessions. Keep the source recordings and any sensitive transcripts out of the public repository.
