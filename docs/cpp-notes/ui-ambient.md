# UI: ambient cover and cover loading

`app/src/apollo/ui/ambient/` and `app/src/apollo/ui/art/server_cover_loader.*`. The blurred playing cover behind the app (port of `Ambient`, `Backdrop`) and the loader every cover in the UI goes through.

## Three cache layers, one owner thread
`ServerCoverLoader::get` runs on the UI thread and never blocks: memory hit, or a null image plus a job on a 3-thread `Executor`. The job tries HiResArt's file (sizes >= 500, as `rememberCoverUrl`), then `<diskDir>/<id>@<size>`, then the network, and decodes with `QImage::loadFromData` there. The result comes back with `QMetaObject::invokeMethod(this, lambda, Qt::QueuedConnection)`, so the cache containers are only ever touched by the UI thread and need no mutex. `loading_` stops a second request for the same key; `failed_` holds a miss back for 30 s.

## LRU from a list and a hash
`std::list<Entry>` keeps recency (front = newest); `QHash<Key, list::iterator>` finds an entry in O(1). `list::splice` moves a hit to the front without copying or invalidating iterators, which is why a list and not a vector. Eviction pops the back until the byte total (`QImage::sizeInBytes`) fits.

## Hashing your own key
`Key{cover, size}` gets `operator== = default` and a hidden-friend `qHash` built with `qHashMulti`, which is all `QHash`/`QSet` need. Defined inside the class, the friend is only found by argument-dependent lookup, so it cannot clash with other overloads.

## Member order is shutdown order
Members are destroyed in reverse declaration order. The `Executor` is declared last in both classes, so it is destroyed first: its threads are stopped and joined before the members their jobs use go away. Queued lambdas aimed at an object that has since been deleted are dropped by Qt (the context object is gone).

## Injecting the network
`ServerCoverLoader::Fetch` is a `std::function` returning the bytes or `nullopt`. The app leaves it empty (defaults to `HttpClient`); tests and the demo pass a lambda that counts calls or reads local files, so no HTTP server is needed.

## Matching the old UI toolkit's blur
the old UI toolkit Desktop's `blur(r)` is a Skia Gaussian with sigma `0.57735 r + 0.5` px, applied in the item's pixels after the cover is cropped to fill. `blur::sourceSigma` converts that to the cover's own pixels, so the blur is done once on the small source image (separable, clamped edges, premultiplied) on a worker and drawn magnified with linear filtering. When sigma is above 3 texels the image is shrunk first: same result once magnified, a fraction of the work. A resize re-blurs only after it settles (120 ms) and only if sigma moved more than 10%.

## Crossfade from child items
Each cover is a child `Image` (scaled 1.35 about its centre, item clipped) with an opacity `Tween`; the newest is stacked under the dim shade with `stackBefore`. Old layers fade to 0 and are removed once the fade is over (`setParentItem(nullptr)` takes it off screen at once, `deleteLater` frees it after the current callback returns).

## Pimpl
`AmbientCover` keeps everything in a private `struct State` behind `std::unique_ptr`. The header only declares it, so the destructor must be defined in the .cpp where `State` is complete (`~AmbientCover() = default;` there).

## Gradients from vertex colours
`VerticalGradient` draws a triangle strip with two vertices per stop and `QSGVertexColorMaterial`; the GPU interpolates between stops. That material wants premultiplied colour, so each stop's RGB is multiplied by its alpha.
