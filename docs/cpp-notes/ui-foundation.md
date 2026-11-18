# UI foundation

Qt Quick driven from C++ only: no Qt Quick markup, no Qt Quick Controls. Everything on screen is a `QQuickItem` subclass that
builds scene-graph nodes in `updatePaintNode` (called on the render thread while the UI thread waits).

## Items (app/src/apollo/ui/scene/)
- `RoundedRect`: one quad (two triangles, `quad.cpp`) whose fragment shader computes the signed distance to a
  rounded box (`shaders/rounded.frag`, `box()`), so edges are smooth at any size and a `blur` turns it into a
  soft shadow. Uniforms are packed by hand in std140 layout (`RoundedMaterial::Values`, offsets in comments).
- `Text`: `QSGTextNode` (public since Qt 6.7) fed a `QTextLayout`; `Image` and `Icon`: `QSGImageNode` textures
  (icons are SVGs painted with `QSvgRenderer`, then tinted with `CompositionMode_SourceIn`).
- `Pressable`: hover/press/click base; `enableSquish` adds a `QQuickTransform` subclass (`applyTo` builds the
  matrix) because `QQuickItem::setScale` can't scale x and y differently.

## Glass (app/src/apollo/ui/glass/)
- The lens is the the old app SkSL shader translated to GLSL 440 (`shaders/glass.frag`), compiled at build time by
  `qsb` (`qt_add_shaders ... BATCHABLE`: Qt Quick's batching renderer rewrites vertex shaders and needs the
  batchable variant).
- `Backdrop` renders an item subtree into a mipmapped texture every frame with Qt's private
  `QQuickShaderEffectSource` (the one private class; rebuild Apollo whenever Qt updates). `GlassNode`'s
  `preprocess()` asks the texture to update before the frame, like Qt's own ShaderEffect.
- `ItemLayer` (same file, same private class, owner's call) draws a subtree as one picture with `hideSource`: shared
  elements fly it (ui-shared.md), Now Playing fades its case and disc as one (ui-now-playing.md). It renders from the
  item's root node, below its own opacity and transform, so a fading page around it doesn't fade the picture.
- Frost samples the mip chain (`textureLod`): each level averages twice as wide, standing in for a Gaussian.
- OpenGL stores rendered textures bottom-up; the shader flips when `QRhi::isYUpInFramebuffer()` says so.

## Motion (app/src/apollo/ui/anim/)
- `Tween`: `QVariantAnimation` with the expo-out `QEasingCurve::BezierSpline`; retargets from the current value.
  Set up with signals blocked (`QSignalBlocker`), or a finished animation reports its new end value early.
- `Spring`: a `QAbstractAnimation` with `duration() == -1` (runs until stopped) on Qt's vsync clock, integrating
  `F = -k·x - c·v` in 4 ms steps (semi-implicit Euler) so long frames stay stable.

## Testing visuals
`QT_QPA_PLATFORM=offscreen` renders in software (no custom shaders), so captures run on a headless Hyprland output
through `scripts/gpu-capture.sh`; `QQuickWindow::grabWindow()` reads back the real GPU frame.
