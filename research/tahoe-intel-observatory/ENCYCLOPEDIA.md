# Graphics encyclopedia — experimental protocol
## Evidence grades
Installed metadata, runtime API availability, actual command completion and readback, and physical hardware observation are distinct. The VM is not the Acer. Run 2 proved virtual blit readback, CPU IOSurface readback, Core Image CPU rendering, and reported all four hardware decoder flags false.
## Metal
Matrix: MSL 2.0 through 2.4, 3.0 through 3.2, 4.0 offline AIR and metallib compile/link; runtime library/pipeline/compute/readback; mac2, common1-3, metal3, metal4 family queries. Runtime uses a legacy queue, so MSL 4 compile is not native Metal 4 execution. Apple documents Metal 4 hardware support on Apple silicon M1/A14 or newer, not Intel Macs. No feature spoofing.
## Protected media
FairPlay AVContentKeySession creation and AVFoundation MIME types; VideoToolbox encode/decode flags; browser EME configuration acceptance from localhost with temporary sessions and no key session creation, no license request, no encrypted asset or secrets. ClearKey is a control. A rejected configuration is not definitive absence of DRM; headless fresh profiles may not contain CDM. Safari and Firefox are recorded as untested. To prove playback, use licensed test media and supported normal browser on physical hardware; record player outcome/error and codec without logging keys or protected content.
## Boot / shutdown / red Apple
Runner: boot time, power capabilities, counts from recent WindowServer/kernel display logs and power history. No reboot or shutdown of hosted machine. These cannot capture pre-OS EFI or final framebuffer. Physical Acer: compare unchanged baseline vs one change at a time; photograph logo before login and during shutdown/restart; record OS build, boot args, display resolution/depth, panel vs external state (optional), timing, and ordinary graphics logs. Hypotheses: pixel format/stride mismatch, color LUT or gamma state, handoff display mode mismatch, stale scanout; none confirmed. Do not infer a register fix from the VM. Keep main branch unchanged.
## References
- https://developer.apple.com/documentation/metal/detecting-gpu-features-and-metal-software-versions
- https://developer.apple.com/documentation/metal/understanding-the-metal-4-core-api
- https://developer.apple.com/videos/play/wwdc2025/205/
- https://developer.apple.com/streaming/fps/
- https://developer.widevine.com/solutions/widevine-drm
- https://developer.mozilla.org/en-US/docs/Web/API/Navigator/requestMediaKeySystemAccess
- https://developer.apple.com/documentation/videotoolbox
## Reproducibility
Run the existing workflow on macos-26-intel. Extended unit tests run before collection. Optional runtime/build failures are recorded as failed steps, and all existing artifacts are uploaded with always(). No Apple binaries or private driver interfaces are exported. No production kext changes.
