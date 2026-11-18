# C++ notes

One file per area, added alongside the code it explains. Each lists the C++ techniques that module uses, why, and where they show up. This file covers the build setup.

Areas: [models](models.md), [eq](eq.md), [lyrics](lyrics.md), [taste](taste.md), [mix](mix.md), [library](library.md). Shared ASCII text helpers are in the lyrics note.

Services (Qt layer): [foundation](services.md) (executor, cancellation, HTTP, one library per area, composition root), [subsonic](subsonic.md), [config](config.md), [lyrics](services-lyrics.md), [art](art.md), [sync](sync.md), [eq](services-eq.md), [output](output.md), [player](player.md), [mpris](mpris.md).

UI (Qt Quick from C++): [controls](ui-controls.md), [navigation](ui-nav.md), [ambient and covers](ui-ambient.md), [player bar](ui-player-bar.md), [login](ui-login.md), [shell](ui-shell.md), [debug driver](ui-debug.md), [library building blocks](ui-library.md), [queue and Now Playing](ui-now-playing.md), [shared elements](ui-shared.md). The glass, scene items and motion foundation are explained in [ui-foundation](ui-foundation.md).

## CMake
`CMakeLists.txt` describes targets, not compiler commands. `apollo_core` (core/CMakeLists.txt) is a static library: compiled once, linked into anything that needs it. `target_include_directories(... PUBLIC src)` lets dependants write `#include "apollo/error.hpp"`; PUBLIC means the setting travels with the target.

## FetchContent
Dependencies are downloaded at configure time (root CMakeLists.txt): Catch2 from a git tag, nlohmann_json from a release tarball. Pinned versions keep builds repeatable; nothing is installed system-wide. The tarball is much faster than cloning the json repo.

## Presets
`CMakePresets.json` stores configure/build/test settings under the name `dev`, so `cmake --preset dev` replaces a long command line. Output goes to `build/dev`, which is git-ignored.

## Sanitizers
`-fsanitize=address,undefined` is passed at compile and link time. AddressSanitizer catches out-of-bounds access, use-after-free and leaks; UBSan catches signed overflow, bad shifts and similar. The cost is speed, fine for tests.

## Warnings
`-Wall -Wextra -Wpedantic -Werror` turns every warning into an error, so problems are fixed when they appear.

## Tests
Catch2 gives `TEST_CASE` and `REQUIRE`. `catch_discover_tests` asks the built binary for its test names and registers each with ctest, so `ctest` lists every case individually.
