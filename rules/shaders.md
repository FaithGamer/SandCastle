---
paths:
  - "assets/shaders/**"
---

# Shader rules

**Never write shader code whose behaviour is undefined by the GLSL spec, even if it renders fine on NVIDIA.** NVIDIA
forgives a lot; AMD (Mesa on the Steam Deck, Linux) does not, and the result there can be silently wrong. A shader is
correct when the spec says it is, not when it looks right on the dev machine.

- **Neighbour-dependent operations only in uniform control flow.** `texture()` (it picks its mip level from the
  neighbouring pixels' coordinates), `dFdx` / `dFdy` / `fwidth` must run where every pixel of the group is still
  executing: before any `if` pixels can disagree on, before any early `return` or `discard`. Anywhere else use
  `textureLod(..., 0.0)`, `texelFetch`, or `textureGrad` with derivatives computed at the top. Layer targets have one
  mip level, so in a layer compositor `textureLod(..., 0.0)` reads exactly what `texture()` would: use it everywhere
  there.
- **Prefer one exit.** Compute the decisions first, then a single `discard` (or output) at the end, rather than early
  `return`s / `discard`s splitting the shader into branches that do texture work.
- **Other UB to avoid:** reading a texture that is also attached to the framebuffer being drawn into (feedback loop);
  writing `oColor` on some paths and not others; indexing a sampler array with a non-constant index (use a `switch`,
  as `default.frag` does); relying on GLSL uniform initializers (the engine uploads every material property from its
  zero default).
- **No GLSL reserved words as names.** Never name a variable, function or uniform with a word the spec reserves
  (`active`, `common`, `filter`, `input`, `output`, `half`, `fixed`, `sizeof`, `cast`, ... see its keyword list).
  NVIDIA accepts them; Mesa on the Deck refuses to compile the shader and the pass silently draws nothing.

Real case: a projectile layer's outline shader ran `texture()` after early returns. It was fine on an RTX 2060, but
on the Deck it made shots randomly vanish while their outline stayed.

Every game ships `assets/shaders/ui.vert` and `ui.frag`: the engine's UI needs them at boot.
