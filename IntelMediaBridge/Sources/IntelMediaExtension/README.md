# IntelMediaExtension integration status

No MediaExtension decoder is registered in this revision. `MEVideoDecoder`
requires a real decoder, the supplied pixel-buffer manager, entitlement/profile,
consumer opt-in and compliance with its sandbox. Neither a working VP9/AV1
backend nor sandbox access to the DriverKit service has been established.

Registering a decoder that always returns unsupported would add no working
capability and could interfere with decoder selection. This directory records
the integration boundary instead of shipping such a placeholder.

Primary sources:

- https://developer.apple.com/documentation/mediaextension/mevideodecoder
- https://developer.apple.com/documentation/mediaextension/supporting-custom-media-formats-and-decoders
- https://developer.apple.com/documentation/videotoolbox/vtregisterprofessionalvideoworkflowvideodecoders()

See [architecture](../../Documentation/ARCHITECTURE.md) and
[limitations](../../Documentation/LIMITATIONS.md).
