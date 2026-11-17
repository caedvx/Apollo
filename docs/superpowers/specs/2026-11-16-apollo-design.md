# Apollo in C++ — design

Date: 2026-11-16. Status: draft for owner approval.

## Intent

Rewrite Apollo, the owner's music player for their own Navidrome library, from scratch in C++. PC (Arch, Hyprland) first, then mobile. Nothing from an earlier app or an earlier app is used, so their attribution and the GPL ties go away and the owner owns every line.

Why (owner's words, summarised): speed and less jank, getting off the old runtime/the old UI toolkit, owning the code outright, and because the owner knows C++ far better than the old runtime and is actively learning it. The code is therefore also study material: it must read well to someone learning modern C++.

Who writes it (owner's pick): the builder writes all of it, fast, in readable style; the owner reads along using short per-module "C++ notes" explaining the techniques used and why. No teaching sequence, no owner-written modules.

## Goals

1. **PC parity first.** A C++ desktop app that does everything the current the old app desktop app (`CAEDVX/the old app`, local `main`, pkgrel 24) does, including the CD world, liquid glass and Focus lyrics. the old app stays installed until the C++ one matches it, then the C++ package replaces it.
2. **Redesign afterwards.** Only after parity ships: a ground-up visual redesign of the PC app on its own branch. The only thing it copies from the parity UI is the CD world (shelf, jewel cases, discs, case flight, Now Playing disc). Designed in its own brainstorm when the time comes.
3. **mobile.** No the old runtime/the old app of our own: platform calls (media session, foreground service, audio focus) go through `QJniObject` from C++; Qt's bundled launcher is the only the old runtime and is never edited. The phone app is rebuilt in C++ on the same core, with feature parity with today's phone app (local-first offline, whole library downloaded, offline mixes, offline playlist edits). It gets its own design doc before work starts.

## Non-goals

- Porting the Lyra watch companion (Zepp OS, script code). It keeps talking to whatever the phone exposes.
- Porting the the external tool ML aligner (Demucs + wav2vec2). the ML runtime models stay in the external tool. The old runtime service around them (`:aligner`) is ported to C++.
- Changing Navidrome, AudioMuse or the server setup.
- Improving the UI during the parity phase. Parity means matching what the owner has, wonky bits included where they are part of the look; real fixes the owner already asked for (see the old app memory/ledgers) are welcome.

## Anti-goals (failure even if it works)

- Any line translated from an earlier app or an earlier app code. That would keep the GPL obligations this rewrite exists to drop.
- Clever C++ the owner can't read: template metaprogramming, macro tricks, deep inheritance.
- Audio that isn't bit-perfect when the old app was, or a "Bit-perfect" badge that lies.
- Jank: frame drops while scrolling glass, stutter on track change.
- Losing the owner's settings, EQ profiles, taste state or lyric caches on the switch.

## Clean-room rule

- New repo, no shared git history: `/home/caedvx/Projects/Coding/CAEDVX/Apollo`.
- Allowed reference for porting: the owner's own modules in `CAEDVX/the old app`: `shared/`, `shared-ui/`, `desktop/`, `aligner/`, `tools/word-align/`, plus docs/specs. All were written for Apollo from 2026-11-02 on.
- Off limits: `the old app/app/`, `CAEDVX/Apollo/`, `CAEDVX/upstream/`, upstream an earlier app/an earlier app. mobile behaviour is re-derived from the Subsonic/OpenSubsonic API docs, the owner's specs in `Apollo/docs/superpowers/specs/` and memory, not from that code.
- Licence (owner's pick): AGPL-3.0-or-later, copyright the owner. `LICENSE` holds the full AGPL text; each source file carries an SPDX header `SPDX-License-Identifier: AGPL-3.0-or-later`. Third-party notices (Qt LGPL, libmpv/FFmpeg GPL build, Geist OFL, Catch2 BSL) go in `THIRD_PARTY.md`; all are AGPL-compatible.

## Approaches considered

| | Approach | Trade-off | Outcome |
|---|---|---|---|
| A | Qt 6 + Qt Quick: C++ logic, screens as C++ Qt Quick items (originally Qt Quick markup; owner ruled Qt Quick markup out), GLSL glass via QSGMaterialShader | Qt is big; no Qt Quick markup means more C++ per screen and own controls. Only path where full parity on PC and mobile is realistic. | **Picked by owner** |
| B | Pure C++: SDL3 + Skia + homemade widget layer | Every line C++, SkSL glass ports 1:1, but a whole UI toolkit (layout, text, scrolling, input, IME, a11y) must be built first. | Rejected: toolkit becomes the project |
| C | Slint / Dear ImGui | Slint has no custom shaders (no liquid glass); ImGui is for tools. | Dropped |

## Decided how

- **Language:** C++23, GCC 16 / Clang. CMake + Ninja. Deps from Arch packages (Qt 6.12 incl. shadertools/svg, libmpv 0.41) or CMake `FetchContent` (Catch2). No conan/vcpkg.
- **UI (owner, 2026-11-16: no the old runtime, nothing non-C++; Qt for UI):** Qt Quick driven entirely from C++: custom `QQuickItem` subclasses, scene-graph nodes (`QSGNode`, `QSGMaterial`), animations via `QPropertyAnimation`/`QVariantAnimation`, windows via `QQuickWindow`. No `.markup` files, no Qt Quick Controls; Apollo's own controls are C++ items (it never used stock controls anyway). Qt Widgets rejected: CPU-painted, no good glass path, poor on touch. The only non-C++ source is the glass lens: GLSL 440, compiled by `qsb` at build time, used from a C++ `QSGMaterialShader`.
- **Audio:** libmpv C client API, same model as today's `desktop/player/Mpv` + `OutputArgs`: shared vs exclusive (Bit-perfect) output, device reservation, volume in Apollo at exact rate, EQ as a lavfi filter string built from biquad profiles (`EqLavfi`).
- **Glass:** port the lens (uniforms: size, margin, radius, bevel, depth, chroma, dim, shine, zoom, lift, gloss, rimDim, source) from SkSL to GLSL 440, compiled with `qsb`, applied by a C++ `QSGMaterialShader` sampling a `QSGLayer` texture of the backdrop. Keep the three styles (Frosted / Balanced / Liquid), Reduce motion, and the owner's tuned Liquid values: strong colour split and glowing rim (restored in 895e10c4). The GPU edge lesson carries over: bound the effect's sampling to the source rect and verify on GPU by pixel-diff, not eyeballing.

## Architecture (PC)

```
Apollo/
  core/        plain C++23, no Qt: models, mix engine, Continuous Play, taste rules,
               EQ math (biquads, profiles), lyrics parsing/finding, artist grouping,
               album ordering. Unit-tested with Catch2.
  services/    Qt Core/Network/DBus: Subsonic client, config + caches, hi-res art,
               LRCLIB + word-lyrics client, ListenBrainz/MusicBrainz sync, taste sync,
               MPRIS, mpv player + output, EQ controller + output watcher.
  app/         C++ Qt Quick items: shell (Top bar / Side), pages, CD world,
               Now Playing (Card / Spread), lyrics Focus, EQ, Settings, glass.
  aligner/     C++ port of the :aligner service (HTTP on 127.0.0.1:4534, Navidrome auth,
               work queue, GPU guard, record store) driving the existing the external tool tool.
  packaging/   PKGBUILD `apollo` (replaces/conflicts the old package), systemd units.
  docs/        specs, plans, and per-module "C++ notes" for the owner.
```

Rule: `core` never includes Qt. Conversion between Qt types (QJson, QString) and core structs happens in `services`. This keeps the logic plain standard C++ for the owner to study, and lets mobile reuse it.

## Parity inventory (from the old app at e9ac4fcf)

- Library: Albums (3D CD jewel-case shelf Home, default order = artists by earliest owned year then A–Z), Artists (disc wall, MusicBrainz alias merge e.g. Ye/Kanye), Artist page (disc + case grid), Album page (opened case / booklet spread + track tile grid), Songs (album runs on glass cards, header hides on scroll), Search (stacked, song tiles), Playlists (case cards), Playlist page, Favourites, case flight shelf↔album, Home keeps place on back.
- Player: queue (dense-frost sheet), player bar (heart + stars, glass play orb), Now Playing Card and Spread layouts, ambient blurred cover, keep-played, random fallback.
- Mixes: Mix this (replaces upcoming), mix from any song/album/artist, Continuous Play, radio, mix variety fix (6eaad83e).
- Auto DJ taste: decayed skips (14-day half-life, bury ≥ 1.5), 1 star = ban, artist penalty after 3 buried, synced via the "Auto DJ: buried" playlist + comment.
- Lyrics: server → LRCLIB, Focus view (big active line, word sweep, blurred neighbours, expand mode, Esc collapses), word-lyrics from the aligner with offline copy.
- Audio: Bit-perfect exclusive output (default on), exact-rate volume, parametric EQ with profiles per output, AutoEq/squig import, auto preamp.
- Desktop: MPRIS, shortcuts, app icon/id, fills-screen panel widths (no tray or mini player: the old app has neither), ListenBrainz scrobble + loves, MusicBrainz ratings, hi-res covers (iTunes/CAA) cached.
- Settings: server login, output, Continuous Play, random fallback, glass style, reduce motion, navigation shell, Now Playing layout, MusicBrainz/ListenBrainz, word-lyrics URL.
- Debug: a capture/drive hook equivalent to `APOLLO_DEBUG_DIR` + DebugDriver, so screens can be driven and grabbed from scripts (GPU capture via `grim` on a headless output).

The the old app test suite (≈180 tests) is the behaviour reference: logic tests are re-expressed as Catch2 cases.

Parity target moves with the old app `main` (my call): the owner may keep fixing the old app during the port, so before each phase and before sign-off the builder diffs the old app since the last checked commit and folds changes into the inventory.

## mobile readiness (my calls)

- mobile uses the same Qt Quick stack (part of picked approach A).
- `core` and `services` are built PC-first, but the library data layer is a persistent local store (SQLite via Qt SQL) from the start rather than in-memory only. It speeds up desktop cold start and is what mobile's local-first, whole-library-offline model needs, so mobile won't force a rewrite of it. Offline mix/playlist-edit logic itself waits for the mobile design.

## Data and switch-over (my calls)

- File formats are identical to the old app's: same `config.json` keys, `eq/` layout, `taste.json`, `artists.json`, cover/lyrics cache layout. Switch-over is then a path change, never a migration.
- During parity the C++ app uses `~/.config/apollo` and `~/.cache/apollo` so the two apps never write each other's state (a shared config already bit once). Import from `~/.config/apollo` + `~/.cache/apollo` runs on first launch and again on demand (`apollo --import`).
- the old app stays the daily driver during parity, so at switch-over its state wins: a final fresh import, then the C++ package points at `~/.config/apollo` / `~/.cache/apollo` and the `apollo` dirs are removed.
- Server-side state (taste playlist, stars, scrobbles) is shared by nature; the C++ app reads and writes it the same way the old app does.

## Aligner takeover (my calls)

- The C++ aligner keeps the HTTP API byte-compatible (same routes, auth, JSON) and the same record format in `~/.local/share/apollo/word-lyrics/`; `CURRENT_ALIGN_VERSION` semantics kept. Phone and laptop clients need no change.
- While under test it runs on 127.0.0.1:4535 against a copy of the record store, never the live one. At switch-over it takes the `apollo-aligner` unit name and port 4534, and the the old app unit is disabled. The tailnet `:8443` serve keeps pointing at 4534.

## Phases (PC)

1. Skeleton: repo, CMake, core lib + Catch2, CI-less local test script.
2. Core logic ported with tests: models, mix engine, Continuous Play, taste, EQ math, lyrics, artist grouping, album order.
3. Services: Subsonic client, config/import, mpv player + output modes, EQ, MPRIS, scrobble/sync, art, lyrics clients.
4. App shell + glass shader + theme (Geist, colours, expo-out motion).
5. Library pages + CD world.
6. Now Playing, queue, lyrics Focus.
7. EQ screen, Settings, tray/mini player, shortcuts.
8. Aligner service port.
9. Packaging, side-by-side check, owner sign-off, switch.

Pass bar for phases 4–7 and the phase 9 check (my call): paired GPU captures (`grim`, headless output) of each screen and state, C++ next to the old app, judged by the owner; no cross-app pixel diff (Skia vs Qt text rendering differ). Motion constants (expo-out curve, 160/320/420 ms, drift fractions) and layout metrics (DESIGN.md tokens) are ported as numbers and must match exactly. Glass is pixel-diffed against the C++ app's own known-good captures.

Then: redesign branch (own brainstorm), then mobile (own design doc). Redesign before mobile is my call: the phone then gets the new look instead of the parity one. Owner may swap the order.

## Left to the builder

- Exact class layout inside each module, split of C++ item classes, test granularity.
- Choice of Qt HTTP server for the aligner (Qt HttpServer isn't installed on Arch; FetchContent it or use a small standalone C++ HTTP lib).
- Whether `services` is one library or several.
- Per-module "C++ notes" format (short markdown next to the code: what techniques it uses and why).
