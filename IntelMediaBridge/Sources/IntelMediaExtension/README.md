# IntelMediaExtension integration status

No MediaExtension decoder is registered in this revision. `MEVideoDecoder`
requires a real decoder, the supplied pixel-buffer manager, entitlement/profile,
consumer opt-in and compliance with its sandbox. Neither a working VP9/AV1
custom iHD backend nor sandbox access to the DriverKit service has been
established. Phase III's DarwinMediaKPI, VP9 compressed-header preparation and
AV1 video syntax provide reusable CPU components; they do not implement a
`MEVideoDecoder` or turn syntax references into decoded pixel buffers.

The preserved NativeVideoToolbox consumer invokes existing native VP9 support.
Wrapping that consumer in a same-codec registration is not this project's route
to new codec capability. A future MediaExtension must use its supplied pixel
buffer manager and demonstrate its actual decoder, resource lifetimes and
authorized service access before registration and per-application testing.

Registering a decoder that always returns unsupported would add no working
capability and could interfere with decoder selection. This directory records
the integration boundary instead of shipping such a placeholder.

Primary sources:

- https://developer.apple.com/documentation/mediaextension/mevideodecoder
- https://developer.apple.com/documentation/mediaextension/supporting-custom-media-formats-and-decoders
- https://developer.apple.com/documentation/videotoolbox/vtregisterprofessionalvideoworkflowvideodecoders()

See [native integration and application scope](../../Documentation/NATIVE-INTEGRATION.md),
[architecture](../../Documentation/ARCHITECTURE.md),
[AMD/Intel architecture decision](../../Documentation/AMD-INTEL-COMPARISON.md) and
[limitations](../../Documentation/LIMITATIONS.md). The
[quality record](../../Documentation/QUALITY.md) tracks Phase III macOS build,
test and analysis outcomes by exact commit and CI run. Activated-dext/client
runtime and Acer execution remain unqualified; no browser or system-wide decoder
support is claimed.
