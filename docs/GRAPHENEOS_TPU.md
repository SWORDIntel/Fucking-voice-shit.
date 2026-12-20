# GrapheneOS Pixel 6a: proving TPU access

This is a capability test on your own device. The daily-driver route does not require root, bootloader changes, OS downgrade, alternate SELinux settings, proprietary ioctl calls, or changes to app identity. On a debug build you control, instrument your own supported HAL/NNAPI code and log backend selection; that is a separate research environment, not evidence of production-app access.

## Evidence ladder

| Method | A positive means | It does not mean |
|---|---|---|
| GS101 manifest / vendor source | Google shipped an EdgeTPU/DarwiNN implementation for a GS101 build. | Your current GrapheneOS release registers the same service. |
| Filtered ADB service list or HIDL inventory | The shell can see a service name. | Termux or your APK can call it, or that accelerators are active. |
| NNAPI enumeration in Termux and the APK | That specific package can see the named device through the public API. | The driver accepts your graph; another package sees the same devices. |
| Single selected device, correct output | That driver accepted and executed this graph with no NNAPI CPU fallback. | The driver couldn't do work internally on another processor, or Whisper is compatible. |
| Positive ON_HARDWARE timing on that graph | The selected driver reported hardware execution time for it. | Independent proof of the exact block or meaningful speedup on speech workloads. Timing may be unavailable. |
| Representative encoder subgraph, reference output and sustained benchmark | The tested encoder stage works on this release and its cost is measurable. | End-to-end ASR is faster unless you also measure transfers, decoder and audio handling. |

The GrapheneOS **Special access to hardware accelerators for Google apps** settings entry, where present, is for eligible Google apps and separate from generic NNAPI access. Pixel Camera functioning with that option is not a positive result for an arbitrary third-party package. Don't use it as proof or change it to test this repository. See the [GrapheneOS project issue tracker](https://github.com/GrapheneOS/os-issue-tracker/issues/7953) and [GrapheneOS device support](https://grapheneos.org/faq#supported-devices).

## Practical order

1. Run `sh scripts/inventory.sh` and the native probe in Termux. Compare against the standalone APK on the same Android version and patch level.
2. If a normal USB-debugging ADB session is already authorized, run `adb shell sh < scripts/tpu-shell.sh` from a computer. Blank output is not a denial or evidence that silicon is missing: shell visibility and AIDL/HIDL surfaces vary.
3. Compare the three strict graph results. A positive quantized test and negative FP32 tests would favour starting with a quantized encoder subgraph, not porting the full Whisper graph. Try short, fixed input shapes first; compare the output with a CPU reference and measure the cost of moving intermediates. If no TPU appears, keep the standard CPU/GPU routes instead of treating a vendor service as a public interface.
4. If the shell advertises `android.power` and the board exposes a useful rail, an optional [Perfetto power-counter trace](https://perfetto.dev/docs/data-sources/battery-counters) can support comparisons between idle, CPU and exclusive-device runs. Expect possible missing data and confounders such as the display and thermals. Inspect traces locally; broad traces can identify running apps.

The app log reports one wall-clock execution per tiny graph (including dispatch overhead) and, if supported, the two NNAPI duration counters separately. Do not rank backends by those one-off tiny-graph timings. Use a compatible representative encoder graph and a proper warm/cold comparison for that.

Sources: [GS101 Android 14 HAL manifest](https://android.googlesource.com/device/google/gs101/+/refs/tags/android-14.0.0_r64/manifest_64.xml), [GS101 Android 16 GrapheneOS build recipe](https://github.com/GrapheneOS-Archive/device_google_gs101/blob/16/device.mk), [NNAPI device assignment and timing](https://developer.android.com/ndk/guides/neuralnetworks/), [Tensor ML SDK device scope](https://developers.googleblog.com/google-tensor-sdk-beta-with-litert/).
