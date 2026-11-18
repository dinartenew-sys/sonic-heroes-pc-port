# Shared immutable preview images

`port::preview::ImagePool` owns immutable RGBA upload payloads for one preview.
Dimensions and every RGBA byte define identity. Names, source GX format and
other metadata do not change the uploaded pixels; material names and sampler
settings remain on their individual bindings. The first interned image's
metadata is retained. There is no global cache, file watcher or live reload.

A dimension-prefixed FNV-1a hash selects a bucket. Full dimension and byte
equality resolves every candidate, so a hash collision cannot alias images.
Defaults allow 128 MiB of unique pixels and 4,096 images. Shape/payload checks
precede insertion. A duplicate consumes no extra budget, including at capacity.
Failures preserve existing images and counters; returned shared pointers expose
only const payloads.

The host shares one pool across an authored resource scene. Each immutable
payload is uploaded once per renderer and read back exactly once for byte
verification. Individual materials retain separate samplers and bind shared
texture/view objects. Reports expose `texture_bindings`, `unique_texture_uploads`
and `verified_texture_bytes`. The latter now counts unique material payloads,
rather than repeated bindings. The separate diagnostic white texture is outside
these material counters. Historical milestone reports retain their earlier
per-binding upload counts.

Authored checks cover metadata-independent identity, caller mutation, dimension
and pixel differences, full budgets, failure preservation, invalid shapes and
two different two-pixel payloads with the same hash. GPU scene fixtures establish
shared uploads while preserving visible per-resource contributions and named
texture effects. In the actual selected Seaside collection, 433 bindings share
42 payloads totaling 9,011,456 bytes. The unshared collection exceeded the old
128 MiB assigned-image limit; unique storage fits without raising that limit.
