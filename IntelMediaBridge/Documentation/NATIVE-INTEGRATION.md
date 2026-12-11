# Native decoder integration and application scope

Investigated 2026-12-11 against public Apple documentation and the pinned FFmpeg
source. IntelMediaBridge currently registers no new system decoder. Its existing
NativeVideoToolbox backend remains an explicitly named consumer of native VP9
support, with its own admission and output checks.

## Public MediaExtension route

Apple's `MEVideoDecoderExtension` factory creates `MEVideoDecoder` instances for
VideoToolbox. A factory must reject a codec or format it cannot actually decode.
The extension needs the public
`com.apple.developer.mediaextension.videodecoder` entitlement, an appropriate
provisioning profile and a matching extension dictionary. The public
`EXAppExtensionAttributes`/`CodecInfo` registration describes implemented formats;
it is not a mechanism to manufacture hardware capability. Sources:
[protocol](https://developer.apple.com/documentation/mediaextension/mevideodecoder),
[entitlement](https://developer.apple.com/documentation/mediaextension/video-decoder-entitlement),
[registration dictionary](https://developer.apple.com/documentation/mediaextension/video-decoder-property-list-dictionary).

The framework provides serialized frame entry for synchronous decoders and an
explicit readiness contract for asynchronous work. Format changes are negotiated
with `canAccept`; unsupported changes require a new instance. The decoder
reports actual output or an error through its completion handler. These
contracts fit a future adapter around IntelMediaCore and a real authorized
executor; they do not provide the executor itself.

The extension runs in a sandbox without general filesystem, network or other
kernel-resource access. **It is not established that a MediaExtension process
may open this project's DriverKit user client or a future graphics-owner
service.** An entitlement in a normal app, or a reachable service outside the
sandbox, does not establish that transport. That question must be demonstrated
with the signed extension and the public authorization model before adding the
target. No sandbox escape or privileged proxy is proposed.

## Output contract

[`MEVideoDecoderPixelBufferManager`](https://developer.apple.com/documentation/mediaextension/mevideodecoderpixelbuffermanager)
combines decoder output requirements with VideoToolbox/client requirements and
allocates the session's pixel buffers. A future Intel backend must either import
those authorized buffers under the owner's documented rules, or perform an
explicit valid copy into them. The second path would not be zero-copy. A generic
IOSurface-backed pool cannot be assumed equivalent to the framework's negotiated
pool or to a VDBox-compatible allocation.

[`IOSurface`](https://developer.apple.com/documentation/iosurface) supports image
sharing, and [CoreVideo](https://developer.apple.com/documentation/corevideo)
provides image buffers/pools. Neither by itself establishes media-engine binding,
DMA coherency, execution completion or permission to recover an owner context.
The existing Surface component retains and validates completed native buffers;
that functionality is reusable, but does not supply those missing operations.

A future adapter must preserve NV12/P010 plane geometry, color range and
attachments, timestamps, output suppression for hidden frames, reference-picture
lifetime, queue bounds and error propagation. A hidden frame can be required for
future references even when the application requests no displayed output. The
independent pixel comparator remains part of qualification, not decoder logic.

## Discovery is opt-in

Apps opt into MediaExtension decoders with
[`VTRegisterProfessionalVideoWorkflowVideoDecoders`](https://developer.apple.com/documentation/videotoolbox/vtregisterprofessionalvideoworkflowvideodecoders()).
Apple describes this facility for professional workflows and does not recommend
it for network-facing applications such as browsers. Registering an extension
also does not enable it: the signed installation must be enabled through the
system's Media Extensions control. Apple's current
[sample](https://developer.apple.com/documentation/mediaextension/supporting-custom-media-formats-and-decoders)
demonstrates opted-in playback and notes QuickTime Player/Quick Look use of these
extensions. It demonstrates its sample formats, not IntelMediaBridge VP9/AV1.

| Consumer | Evidence / potential route | IntelMediaBridge status |
| --- | --- | --- |
| Signed IntelMediaBridge client | Existing authorized dext preparation followed by explicitly selected NativeVideoToolbox | Implemented conditional route; target runtime/physical qualification still required |
| QuickTime Player / Quick Look | Public Apple sample describes use of enabled MediaExtensions | Potential future consumers after a real extension/backend; not tested with this product |
| An application we control using VideoToolbox | Can explicitly opt in and handle extension errors and format negotiation | No new player is added; future integration can reuse the existing client/libraries |
| Safari | AMD reference reports playback through its private registration route | No demonstrated public MediaExtension adoption or IntelMediaBridge execution; no compatibility claim |
| Chrome | AMD reference reports playback and evolving session/accelerator issues | Same limitation; codec enumeration does not establish the selected decoder or correct output |
| Firefox | Current AMD reference documents a cross-process surface-transport problem and an AMD-specific remedy | No authorized Intel surface-transport path demonstrated; global surface lookup is not imported |
| FFmpeg | Existing VideoToolbox hardware acceleration supports selected codecs, subject to build flags and runtime support | Not automatically a consumer of this future MediaExtension; exact application path requires verification |

For FFmpeg specifically, the already pinned
[`libavcodec/videotoolbox.c`](https://github.com/FFmpeg/FFmpeg/blob/894da5ca7d742e4429ffb2af534fcda0103ef593/libavcodec/videotoolbox.c)
calls professional decoder registration in its ProRes branch. VP9/AV1 format
selection and `VTRegisterSupplementalVideoDecoderIfAvailable` appear separately.
The latter does not establish adoption of this project's future MediaExtension.
This is a source observation at `894da5ca...`, not a statement about every
FFmpeg build or future revision.

## Backend selection and blocked integration

Keep preparation capabilities, native decoder availability and custom iHD
availability separate in diagnostics. A prepared AV1 header or a VP9 probability
plan does not mean the product may register that codec. Missing owner services
must preserve an explicit blocker, and a caller requesting hardware must not
silently receive a software decode.

A MediaExtension that calls NativeVideoToolbox again for its own codec would
still consume existing support and can introduce recursive decoder selection.
It does not close the iHD gap. Consequently this phase supplies the compatibility
and resource contracts first, preserves the native reference backend, and adds
no placeholder extension target, capability claim or Info.plist codec entry.

The unresolved work is concrete:

1. Demonstrate an authorized executor that accepts the prepared codec workload
   and produces correct completed pixels on `8086:46A3`.
2. Demonstrate its availability inside the signed MediaExtension sandbox, with
   a permitted transport and lifecycle.
3. Negotiate the framework's output buffers with that executor, explicitly
   identifying any copy and preserving client access rights.
4. Implement the factory/session adapter and then qualify each application,
   format change, hidden/reference frame, drain, seek and failure path.

No current browser support, zero-copy claim, new system VP9/AV1 capability or
physical performance result follows from this investigation.

## Acer qualification of the preserved native backend

When legitimate signing and activation are available, retain an exact source/
artifact identity and record the installed macOS build, native graphics-stack
revision and observed accelerator registry identity. The following stages are
distinct:

| Stage | Required observation |
| --- | --- |
| Authorization | Signed host/driver/client, matching granted entitlements, completed normal dext activation |
| Transport/preparation | Actual service receives the full immutable VP9 P0 key frame; expected dimensions and transaction are returned |
| Native selection | Hardware-required session accepts the observed target accelerator; selected GPU/hardware properties agree |
| Operation/output | The actual submitted operation completes, with accepted timestamp/status and a valid retained NV12 output |
| Correctness | Active rows agree with the independently generated reference for the same exact compressed frame |
| Physical attribution | Owner/engine evidence is correlated with that operation and target, beyond isolated VideoToolbox properties |
| Regression/stability | H.264/HEVC and normal graphics remain operational; later sustained sessions, seek, sleep/wake and energy need separate measurements |

Use the existing `decode-vp9`, reference helper and frame comparator documented
in [INSTALLATION.md](INSTALLATION.md); do not replace them with another player.
Record this path as `NativeVideoToolbox`. Even a successful Acer result on that
path would not qualify DarwinMediaKPI/iHD execution. The current artifacts remain
SDK_ONLY; this document performs no installation or runtime test.
