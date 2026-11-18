<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->
# Packaging (Arch)

`packaging/arch/PKGBUILD` builds one package, `apollo`:

| Package | Binary | Desktop entry | Data dirs |
|---|---|---|---|
| `apollo` | `/usr/bin/apollo` | "Apollo", icon `apollo` | `~/.config/apollo`, `~/.cache/apollo` (or under `$XDG_CONFIG_HOME` / `$XDG_CACHE_HOME`) |

It also ships `/usr/bin/apollo-services` (`--ping`) and licences in
`/usr/share/licenses/apollo/` (LICENSE, THIRD_PARTY.md, OFL.txt). Demos, the spike and test
binaries are never installed.

The package is built with the `release` CMake preset: Release, `-O2`, no sanitizers, prefix `/usr`.

## Build

```sh
scripts/package.sh            # build and test
scripts/package.sh --nocheck  # skip the test run
```

The script builds the **committed HEAD** of the checkout (makepkg clones it with `git+file://`), so
commit first; it warns when the tree is dirty. It works in `build/package/` and leaves the package
in `build/package/out/`. It holds `$XDG_RUNTIME_DIR/apollo-build.lock` for the whole build (one
Apollo build at a time on this machine) and caps parallelism at 3 jobs. The first build fetches
Catch2 and nlohmann_json from GitHub, so it needs the network.

`check()` runs every ctest test (core, services, UI with `QT_QPA_PLATFORM=offscreen`). The MPRIS
tests need a D-Bus session bus, so build from a desktop session, not a bare tty.

## Install

The script never installs. Installing is done by hand:

```sh
sudo pacman -U build/package/out/apollo-*.pkg.tar.zst
```

Launch "Apollo" from the menu, or `apollo`. Remove it with `sudo pacman -R apollo`;
`~/.config/apollo` and `~/.cache/apollo` stay until deleted by hand.

## Roll back

Keep the previous package (`build/package/out/` before a rebuild, or pacman's cache) and reinstall
it with `sudo pacman -U /path/to/apollo-<version>-x86_64.pkg.tar.zst`. The data dirs are the same
across versions.
