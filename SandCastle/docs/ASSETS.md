# Assets

`Assets` is the asset registry. Game code never loads files directly: drop them in the asset folder and grab them by name with `Assets::Get<T>("filename")`.

Implementation: [Core/Assets.h](../include/SandCastle/Core/Assets.h), [Core/Assets.cpp](../src/Core/Assets.cpp).

## Folder layout

```
<assetFolder>/                  ← path from EngineSettings::assetFolder, default "assets/"
├── textures/
│   ├── foo.png                 ← image file
│   ├── foo.texture             ← sidecar JSON: import settings + spritesheet layout
│   └── ...
├── animations/
│   └── walk.anim               ← JSON describing keyframes
├── shaders/
│   ├── default.vert
│   ├── default.frag
│   └── default.geom            ← optional
├── audio/
│   └── click.wav               ← .wav / .mp3 / .flac
├── fonts/
│   └── Silver.ttf              ← TTF/OTF, used by Writer
├── localized/                  ← per-language overrides
│   ├── en/
│   │   ├── textuals/
│   │   │   └── en_<domain>.textual    ← JSON key→string
│   │   └── (textures, animations…)    ← any localized art lives in mirrored folders
│   ├── fr/...
│   └── jp/...
└── (any other folder you want — Assets walks recursively)
```

`Assets::GetFolder()` returns the configured root. `Assets::GetAvailableLangs()` lists every language code discovered under `localized/`.

## Asset types

| Type | Get with | Backed by |
|---|---|---|
| `Texture` | `Assets::Get<Texture>("foo.png")` | image file via stb_image; settings from `.texture` sidecar |
| `Sprite` | `Assets::Get<Sprite>("foo.png_<row>_<col>")` | auto-generated from spritesheet entries in the `.texture` file; row 0 = top row, col 0 = left column |
| `Shader` | `Assets::Get<Shader>("name.shader")` | `.vert` + `.frag` (+ optional `.geom`) compiled at boot |
| `ComputeShader` | `Assets::Get<ComputeShader>("name.comp")` (`HasComputeShader` to test) | one `.comp` file (GLSL `#version 430`), compiled as it is loaded; run with `Compute::Dispatch`, see [RENDERING.md#compute](RENDERING.md#compute) |
| `Animation` | `Assets::Get<Animation>("walk.anim")` | JSON keyframe list |
| `Textual` | `Assets::Get<Textual>("key")` | localized string blob (the "key" is a JSON key inside one of the `.textual` files). Missing key: logs an error and returns `nullptr` — null-check the result. The `Ui::*Loc` builders fall back to displaying the raw key. |

Anything else (audio files) is registered with the relevant subsystem (`Audio::MakeSound` etc.) — `Assets` just learns where the file lives.

## `.texture` sidecar (JSON)

A `.texture` file lives next to its image and configures import + spritesheet partitioning. Default settings come from `EngineSettings::textureImport` ([Render/TextureSettings.h](../include/SandCastle/Render/TextureSettings.h)). The asset loader generates one if missing.

Fields recognised:
- `filtering` — `Linear` or `Nearest` (use Nearest for pixel art).
- `wrapping` — `Clamp` or `Repeat`.
- `pixelPerUnit` — texels per world unit (drives sprite world dimensions).
- `useMipmaps`, `keepData` (keep the RGBA8 pixels on the CPU, read through `Texture::GetPixels()`, refreshed by hot reload), `lodMin`, `lodMax`.
- A spritesheet block describing rect grid → `Sprite` ids `<file>_<row>_<col>` (row 0 = top row).

## `.anim` files

JSON with a frequency (1/fps) and a list of keyframes. Each keyframe references a sprite name, a `timeToNext`, and an optional `sendSignal` flag. Loaded as `Animation` (Serializable, see [Render/Animation.h](../include/SandCastle/Render/Animation.h)).

## Shader compilation

Three sibling files define one shader: `name.vert`, `name.frag`, optional `name.geom`. They're compiled in `Assets::CompileShaders()` and addressable via `Assets::Get<Shader>("name.shader")` (yes, the suffix is `.shader` — synthetic).

Quad shaders see a fixed vertex layout (location 0 vec3 pos, 1 vec2 uv, 2 vec4 color, 3 float texIndex, 4 vec2 uvMin) and a 16-slot sampler array. See [RENDERING.md#custom-shaders](RENDERING.md#custom-shaders).

## Hot reload

`Assets::HotReload()` re-walks the folder and refreshes changed assets in place. Texture pointers and Sprite atlas slices are re-uploaded, so existing references stay valid. Only `.png` textures, `.comp` compute shaders and `.textual` files are reloaded (a compute shader is recompiled; one that fails to compile is logged and its previous version keeps running); other asset types are skipped. A reloaded `.textual` adds its new keys and overwrites changed ones, in its language (shown at once if it's the active one, else on the next `SetLang`); a key removed from the file keeps its last value until restart. Existing `Textual*` stay valid and read the new text; UI built with `Ui::TextLoc` keeps the text it was built with until the next `langSignal`. Main thread only, while no job reads assets. In non-Distrib builds, pressing **F5** triggers it ([Tools/TextureHotReload.h](../include/SandCastle/Tools/TextureHotReload.h)); it can also be called from a debug tool (e.g. `DevSys::OnImGui`).

## Localization

Three moving parts:

1. **Folder structure.** Anything under `localized/<lang>/...` is loaded into the registry tagged with `<lang>`. Currently the `textuals/` folder is the typical use, but the same path works for swapping textures/animations between languages.
2. **Textual files.** `localized/<lang>/textuals/<lang>_<domain>.textual` is a flat JSON `key → string`. Read code-side via `Assets::Get<Textual>(key)`.
3. **Active language.** `Assets::SetLang("en")` swaps the active set atomically. Listeners on `Assets::Instance()->langSignal` (a `Signal<LangSignal*>`) re-read their text. UI elements created with `Ui::TextLoc(key)` and buttons created with `Ui::ButtonLoc(key)` subscribe automatically.

**Keys at run time.** `Assets::SetTextual(lang, key, value)` adds a key or changes its text in memory (no file is written), e.g. from a dev tool that also writes the `.textual` file. In the active language `HasTextual` / `Get<Textual>` see it at once; in another language, once `SetLang` switches to it. `lang` is `""` for a game without `localized/` folders; an unknown language logs an error. Main thread only, while no job reads Textuals (no locking: reads stay free). Re-reading the files instead: `Assets::HotReload()` (F5) also reloads `.textual` files, see [Hot reload](#hot-reload).

Inline icons in text: register with `writer->AddIcon(id, sprite, offset)` ([RENDERING.md#text](RENDERING.md#text)) then write `\|id\|` inside any localized string. The Writer expands them to glyph entities.

The `Textual` typedef ([Core/Textual.h](../include/SandCastle/Core/Textual.h)) is just `std::string` — it exists so `Assets::Get<Textual>` resolves to localized blobs instead of raw strings.

## Loading order

`Engine::Init` calls `Assets::Init(folder, defaultLang)` after the renderer is up but before `Audio::PostAssetInit` and `Renderer2D::PostAssetInit`. This sequencing matters because:

- `Renderer2D::PostAssetInit` picks up the default batch shader and default layer shader from the now-loaded shader assets.
- `Audio::PostAssetInit` registers any sound files discovered during the asset walk.

Conclusion: do not reference `Assets::Get<Shader>` from `Renderer2D::Init`-time code; do it in `PostAssetInit` or later.

`LoadAssets` walks the whole folder first, then loads the files in the order found (breadth-first by folder, directory order within one). Knowing the list up front lets `Assets::Init` report its progress to the startup loading bar ([RENDERING.md#startup-loading-bar](RENDERING.md#startup-loading-bar)). Each file is weighed by `LoadWeight`: its size plus a fixed per-file cost, an `.mp3` 4× its size, a `.flac` 2×, and zero for shader sources (each program's compile is weighed on its own) and for anything `AddAsset` skips. Every sound is decoded whole at load (`MA_SOUND_FLAG_DECODE`), so the audio folder can dominate the startup time: a large unused file there still costs its full decode, and its decoded size in memory.

## Persistent / save folder

Call `Roaming(subPath)` to resolve an absolute path under the platform's roaming/save folder for this app (e.g. `%LOCALAPPDATA%Low/<appName>/<subPath>` on Windows). The app name is captured from `EngineSettings::appName` at `Engine::Init`.

Per-platform implementation in [Internal/PersistentDataPath.h](../include/SandCastle/Internal/PersistentDataPath.h).
