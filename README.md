# Apollo

Apollo is my music player for my Navidrome library, rewritten in C++ with Qt. Licensed AGPL-3.0-or-later.

## Build and test

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

Or run `scripts/test.sh`, which does all three.
