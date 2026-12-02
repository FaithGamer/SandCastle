---
paths:
  - "src/**/*Ui.cpp"
  - "src/InitUI.cpp"
  - "src/**/DevSys*"
---

# UI

**Read the engine's UI guide before any UI work, small or not:** `C:\dev\SandCastle\SandCastle\docs\UI.md`. This file
is the essentials and the game-side rules; the guide has the rest (layout engine, widgets, contexts, gamepad, traps).

## Where UI code goes

- `XSys.cpp` holds what the game decides; `XSysUi.cpp` (same class) holds what the player sees: canvases, bars, pops.
- A click handler that changes the game lives in `XSys.cpp`. The UI file only connects the button to it
  (`btn->ListenClickReleased(&XSys::OnBuy, this)`).
- `Ui::` calls only in `*Ui.cpp`, `InitUI.cpp` and DevSys. Raw ImGui only in `DevSys::OnImGui()`.
- `OnImGui` runs on the render thread: never call `Ui::` there, nor change the ECS: queue it for `Update` (`threading.md` rule 6).
- Fonts, frame templates, icons and named contexts are made once in `InitUI.cpp`.

## The builder

```cpp
void XSys::CreateHud()
{
    DestroyHud();                                  // idempotent: safe on the first call
    Ui::Context("default");
    Ui::SetRootAnchor(CanvasAnchor::TopLeft);
    _d->hud = Ui::Begin({0, 0}, true);             // {0,0} = auto-size; true = framed
        Ui::TextLoc("score_label");
        _d->score = Ui::TextLoc("score_format", -1.f, &_d->scoreValue);
        Ui::ButtonLoc("buy_btn")->ListenClickReleased(&XSys::OnBuy, this);
    Ui::End();
    _d->hud->SetPosition({-320.f, 180.f});
}

void XSys::DestroyHud()
{
    Ui::Destroy(_d->hud);                          // whole subtree; nulls _d->hud
    _d->score = nullptr;                           // null every handle into it
}
```

- Every `Ui::Begin` has its `Ui::End`, or later widgets land in the wrong canvas.
- Per-call setters (`SetCanvasLayoutDir`, `SetSpacing`, ...) last until the next `Ui::Context(...)`, nested canvases
  included: set them at each level you depend on.

## Handles live on Data

UI handles (`UiCanvas*`, `UiTxt*`, `UiImg*`, `UiBtn*`, `UiAnimBtn*`, `UiCheckbox*`, `UiLoadBar*`) are fields on
`XData`, never system members. N copies of one widget: a fixed array (`UiImg* slot[2] = {}`). Build in the enter
callback (or a destroy-first `Create...`), destroy in the exit with one root `Ui::Destroy`, and null every handle that
pointed inside the tree. Sprites and anims come from `_a` (loaded in `LoadAssets`), never `Ui::Image("name.png_0_0")`.

## Text: translation keys

- Player-facing text uses keys: `Ui::TextLoc(key)`, `Ui::ButtonLoc(key)`. Keys are snake_case, in
  `assets/localized/<lang>/textuals/<lang>_<domain>.textual`.
- Changing values: bind once with the bound overload (`Ui::TextLoc("next_election", -1.f, &_d->clock)`, the key holds
  `{0}`) and change only the value. Never `UpdateText` a localized string every frame, never build the sentence by
  hand, never swap the key. A phrase that toggles between variants: bind a `String` and assign it
  `*Assets::Get<Textual>(key)` (in a `Load*` or the system's logic, through `_a` if reused).
- Bound pointers must outlive the widget (Data fields). Bind quantized values, not floats animating every frame.
- Update ladder, cheapest first: bound text, then `UpdateText` / `UpdateBtn` / `UpdateLoadBar` for sparse changes,
  then destroy and rebuild the panel for structural changes. Never rebuild every frame.

## Essentials of the engine guide

- UI space is screen-centered, Y up: `y` in `[-180, 180]`, `x` in `[-320, 320]` at 16:9. Use UI units, not pixels.
- An anchor picks **which point of the canvas** sits at its position; it does not dock to the screen. To pin a
  `TopRight` canvas to the corner: `SetPosition({320, 180})`. Nested canvases are always `TopLeft`.
- Layout is deferred: `GetSize()` / `GetPosition()` are stale until `Ui::Update`, so read them in `LateUpdt` or next
  frame.
- `Ui::Destroy` is deferred and fires `unhover` on the reaped elements a frame later: guard unhover handlers against
  stale elements.
- Lower z renders in front; each child is 5 in front of its parent. `Ui::SetOrder` for overlays, `SetZOffset` for one
  element.
- Any root canvas, even invisible, swallows left-clicks over it. Overlapping clickables all fire: disable the covered
  ones.
- One `UiLoadBar` per canvas, with no sibling (known use-after-free).
- `Begin(size, true)` with no canvas frame in the context crashes: restore a context first.
- Several widgets sharing one handler: attach a tag entity with `SetData(entity)` and read it back in the handler.
