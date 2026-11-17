<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->
# Packaging (Arch)

One PKGBUILD, `packaging/arch/PKGBUILD`, builds two packages. `APOLLO_VARIANT` picks which one.

| Variant | Package | Binary | Desktop entry | Data dirs | Relation to `the old package` |
|---|---|---|---|---|---|
| `side` (default) | `apollo` | `/usr/bin/apollo` | "Apollo (C++)", icon `apollo` | `~/.config/apollo`, `~/.cache/apollo` | installs next to it |
| `switch` | `apollo` | `/usr/bin/apollo` | "Apollo", icon `apollo` | `~/.config/apollo`, `~/.cache/apollo` (see below) | `conflicts` + `replaces` it and `apollo` |

Both also ship `/usr/bin/apollo-services` (`--import`, `--ping`) and licences in
`/usr/share/licenses/<package>/` (LICENSE, THIRD_PARTY.md, OFL.txt). Demos, the spike and test
binaries are never installed.

The variant maps to a CMake preset: `release` (`APOLLO_SIDE_BY_SIDE=ON`) or `release-switch`
(`APOLLO_SIDE_BY_SIDE=OFF`). Both are Release, `-O2`, no sanitizers, prefix `/usr`.

## Build

```sh
scripts/package.sh            # apollo, side by side
scripts/package.sh switch     # apollo, for switch-over
scripts/package.sh --nocheck  # skip the test run
```

The script builds the **committed HEAD** of the checkout (makepkg clones it with `git+file://`), so
commit first; it warns when the tree is dirty. It works in `build/package/<variant>/` and leaves the
package in `build/package/<variant>/out/`. It holds `$XDG_RUNTIME_DIR/apollo-build.lock` for
the whole build (one Apollo build at a time on this machine) and caps parallelism at 3 jobs. The
first build fetches Catch2 and nlohmann_json from GitHub, so it needs the network.

`check()` runs every ctest test (core, services, UI with `QT_QPA_PLATFORM=offscreen`). The MPRIS
tests need a D-Bus session bus, so build from a desktop session, not a bare tty.

The script never installs. Installing is done by hand:

## Install side by side (parity phase)

```sh
sudo pacman -U build/package/side/out/apollo-*.pkg.tar.zst
```

`the old package` stays installed and remains the daily driver. The C++ app keeps its own state in
`~/.config/apollo` and `~/.cache/apollo`, imports the old app's state on first launch,
and can re-import at any time:

```sh
apollo-services --import    # or: apollo --import
```

The import backs up what it replaces. Launch "Apollo (C++)" from the menu, or `apollo`.

Remove it with `sudo pacman -R apollo`; `~/.config/apollo` and `~/.cache/apollo` stay
until deleted by hand.

## Switch over (after owner sign-off)

the old app's state wins: it has been the daily driver.

1. Quit both apps. Run a last fresh import into the C++ dirs to check nothing fails:
   `apollo-services --import`.
2. Build the replacing package: `scripts/package.sh switch`.
3. Install it: `sudo pacman -U build/package/switch/out/apollo-*.pkg.tar.zst`. Because of
   `replaces`/`conflicts`, pacman offers to remove `the old package` and `apollo`; accept.
   (`pacman -U` asks about the conflict; a later `pacman -Syu` would also honour `replaces`.)
4. The `apollo` package reads `~/.config/apollo` and `~/.cache/apollo`, the old app's dirs, so
   no migration is needed: file formats are identical.
5. Remove the parity dirs: `rm -rf ~/.config/apollo ~/.cache/apollo`.
6. Aligner: disable the the old app unit and enable the C++ one on port 4534 under the
   `apollo-aligner` unit name (see the aligner's own docs). The tailnet `:8443` serve keeps
   pointing at 4534.

**Not wired yet:** the data dir name is fixed to `apollo` in
`services/src/apollo/services/config/paths.cpp`, and `--import` copies `apollo` into it. Before the
`switch` package is used, the `release-switch` build must make `configDir()`/`cacheDir()` return the
`apollo` dirs and turn the first-launch import off (for example a compile definition keyed off
`APOLLO_SIDE_BY_SIDE`). Until then the `switch` package installs the right files but still uses the
`apollo` dirs.

## Roll back

Keep the last `the old package` package (`the old app/desktop/packaging/the old package-*.pkg.tar.zst`,
or pacman's cache).

- From side by side: `sudo pacman -R apollo`. Nothing else changes; the old app never read
  the `apollo` dirs.
- From switch-over: `sudo pacman -U /path/to/the old package-1.0.0-<rel>-x86_64.pkg.tar.zst` and
  accept removing `apollo`. Both apps use `~/.config/apollo` with identical formats, so the the old app
  app picks up where the C++ one left off. Re-enable the the old app aligner unit if it was switched.
