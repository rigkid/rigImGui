# rigImGui


![preview](examples/host_shell/img/preview.png)


**`rigImGui`** is the default RigKit UI pack.

```bash
cmake -S examples/host_shell -B examples/host_shell/build
cmake --build examples/host_shell/build --target example-host_shell
```

Format first-party `src/` + `examples/` with `./tools/format.sh`. Install the pre-commit hook once: `./tools/install-hooks.sh`. From a RigKit host checkout, `./tools/install-hooks.sh` also wires every other pack git repo.

Also: [sample_menubar](examples/sample_menubar/), [example_filebrowser](examples/example_filebrowser/), [example_ImGuizmo](examples/example_ImGuizmo/).

It fulfills UI via `IMui` - part of a **SUDE-ECS-UI fulfillment**, not SUDE alone. Show/headless hosts may omit it and remain SUDE or SUDE-ECS.

CMake publishes `RIGKIT_HAS_RIGIMGUI=1` as a **PUBLIC** compile definition on this target. Non-UI CODE packs that optionally include Dear ImGui (or call into this pack) guard with `#if defined(RIGKIT_HAS_RIGIMGUI)` after `target_link_libraries(... rigImGui)` — no per-pack `RIGFOO_HAS_IMGUI` define.

Dear ImGui docking is a submodule of [GitBruno/imgui](https://github.com/GitBruno/imgui) (`features/font-kerning-fn-v1.92.1`) - v1.92.1 plus optional `ImFont::KerningFn` ([ocornut/imgui#9516](https://github.com/ocornut/imgui/pull/9516)). After that PR merges, retarget `third_party/imgui` to `ocornut/imgui` `@ docking`. Other `third_party/` trees stay vendored.

```bash
git submodule update --init --recursive
```

The pack extends RigKit with a complete UI system built on Dear ImGui. It provides:

- **Window Management**: Create, manage, and organize ImGui windows
- **Host shell**: Edit menu + undo bind, full screen (F11), File > Export PNG, shortcuts panel with remapping (persisted in user settings), status bar, open/save dialogs. Edit Mode (`enableEditMode(true)`; panels hidden until Ctrl+E) adds Scene, Layers, and the Select / Move / Rotate / Scale tools (V W E R). A bound content view adds rulers (F2) and 2D handles. A gizmo drawer adds those same tool rows. Apps register their own Tools rows with `registerToolAction`.
- **Standard Windows**: Pre-built windows for common tasks (debug, properties, logs)
- **Custom UI**: Easy creation of custom windows and UI components
- **Portable panels**: Visible `CUiPanel` / `CUiGroup` / `CUiControl` / `CUiAction` draw as tool windows or HUD overlays (`presentUiPanels`). Controls bind `target` + `propertyKey`. Actions fire `SEvent`.
- **ECS Integration**: Seamless integration with RigKit's Entity-Component-System
- **Engine Access**: Windows can access all RigKit managers through the engine

Apps wire 3D gizmos with `Mui::setGizmoDrawer` (see `example-lowpoly`). Undo history stays outside UI - `IMui::setUndoStack`. Ortho camera panels: `registerOrthoViewMenu` / `openOrthoView` (`OrthoViewWindow`).

### Curves vs plots

| Job | One way | Not this |
|-----|---------|----------|
| Edit a `CCurve` (drag anchors/handles) | `rigkit::CurveEditor` (`CurveEditor.h` in **rigImGui**) | ImPlot, hand-rolled `ImDrawList` graphs, per-app curve widgets |
| Plot data (histogram, scope, analysis) | **ImPlot** (vendored here; `Mui` owns `ImPlot::CreateContext` / `DestroyContext`) | `ImGui::PlotLines`, ad-hoc draw-list charts |

Tone editing for a pixel document lives in the app Adjustments dock, not in Properties custom drawers. See also [rigVectorEditor](../rigVectorEditor/README.md) `CurveEditor`.

### Shared Chrome Inventory

Before writing any 2D editor chrome, rulers, guides, pickers, or layer widgets in a pack or product app, check this table. Fix missing features here and rebuild apps against `rigImGui` instead of copying widgets locally (Commandment 7).

| Concept | Shared header / entry | Not this |
|---------|-----------------------|----------|
| Rulers and `CGuide` guidelines (ticks, drag-out, move, drop-to-delete, RMB unit menu) | `Rulers.h` (`drawRulers`, `drawGuides`, `handleRulersAndGuidesInput`, `pickGuide`, `clearGuides`) reading `CSpatialFrame` | Per-app `drawBedRulers` / `drawGuides` / invisible ruler hit windows |
| 2D canvas pan / zoom / fit, grid, page/margin/bleed/slug sheets, marquee, tool cursor | `Canvas2D.h` (`CanvasView2D`, `CanvasMap2D`, `canvasHandleNavigation`, `canvasFit`, `drawCanvasGrid`, `drawCanvasSheet`, `drawCanvasSheetGuides`, `drawCanvasMarquee`, `drawCanvasToolCursor`) reading `CSpatialFrame` | Per-app `m_viewZoom/Pan`, `CBedView::yUp`, `SurfaceView`, hand-rolled cursor badges |
| Bezier path outline, anchors, tangent handles, pen preview and rubber band | `PathChrome.h` (`drawPathOutline`, `drawPathAnchors`, `drawPenPreview`, `drawPenRubberBand`, `pathChromeHitContent`) over `ecs::CPath` | Per-app Bezier knob/handle drawers |
| 2D 8-handle scale + rotate transform gizmo, rotated-quad handles, and numeric X/Y/W/H/Rotate fields | `Gizmo2D.h` (`Gizmo2D`, `BoxXform2D`, `GizmoNumeric2D`, `gizmoScreenHandlePoints`, `gizmoHitScreenHandle`, `gizmoDrawScreenHandles`, `gizmoDrawQuadChrome`, `gizmoHitQuadCorners`, `gizmoHitScreenKnob`) over `CanvasMap2D` | Per-app `SurfaceGizmo`, `frameHandlePoints`, `m_xformDrag` / `m_cropDrag` |
| 2D TRS handles on selected entity (legacy wrapper delegating to `Gizmo2D.h`) | `Handle2D.h` | Per-app selection handles |
| 3x3 origin / reference anchor grid | `AnchorPad.h` | Hand-rolled 9-button anchor pads |
| Authored numeric inputs with math expressions | `ImGuiExpr.h` (`DragFloatExpr`, `DragIntExpr`, ...) | Raw `ImGui::DragFloat` for authored properties |
| DPI-scaled 1x metrics | `UiDpi.h` (`uiPx`, `uiSize`, `uiHitSize`, `uiClampToWork`) | Private `m_dpiScale` multipliers |
| Entity selection helpers | `EntityPick.h` (`selectEntityOnly`, `selectedEntity`, ...) | Direct `CSelection` loops |
| Fill / stroke color swatches | `DualColorSlots.h` | Per-app dual swatch widgets |
| Layer visibility / lock toggles | `LayerEyeLock.h` | Per-app eye/lock buttons |
| Reorderable stack / layer rows | `StackListChrome.h`, `ReorderDragDrop.h` | Hand-rolled drag-drop list chrome |
| Shared dock slot windows | `PanelIds.h` + `Mui::registerPanelSlot` | Duplicate dock window IDs |
| Curves (`CCurve`) and plots | `CurveEditor` (`rigImGui`) and `ImPlot` | Hand-rolled `ImDrawList` graphs |
| Native file open / save dialogs | `FileDialogs.h` | Per-app OS dialog wrappers |
| Keyboard shortcuts + remapping | `ShortcutManager.h`, `ShortcutsPanel.h` | Hardcoded global shortcut tables |
| Status bar + notifications | `StatusBar.h`, `Mui::showNotification` | Private bottom status bars |
| Selectable / copyable read-only text (single-line and wrapped, drag-select + Ctrl+C + right-click Copy) | `SelectableText.h` (`selectableText`, `selectableTextWrapped`) | Non-copyable `ImGui::TextWrapped` for errors, paths, IDs, or chat transcripts |

## Core Components

### `ImGuiPanel` - dock panel base
Dear ImGui panel base (fulfillment type — not a RigKit host `I*`). Provides:
- Immediate mode rendering with `render()` method
- Visibility control with `setVisible()` and `isVisible()`
- Engine access through `setEngine()` and `getEngine()`

### `MWindow` - Window Manager
Manages all `ImGuiPanel` instances:
- Window creation and destruction
- Visibility management
- Workspace save/load functionality
- Engine integration for ECS access

### `Mui` - UI Manager
The main UI system that orchestrates everything:
- ImGui initialization and shutdown
- Theme / font / style extras via **`ImGuiStyleKit`**
- Notification and modal system
- Event system integration
- Window manager coordination

### `ImGuiStyleKit` - Themes and fonts
- Metrics, borders, rounding, and Dark / Light bases
- Built-in bases: Dark (default charcoal/teal) and Light. Named palettes are JSON in `themes/`
- **Color-scheme JSON** - shipped `themes/` plus user saves under `<userData>/user/themes/`
- **Theme panel** - Dark / Light + scheme combo with credits (full Style Editor is Preferences)
- **Full Style Editor** - Preferences > Interface > `ImGui::ShowStyleEditor()` (Dear ImGui stock)
- **Custom font** - Theme panel / Preferences: TTF path (under `data/fonts` or absolute) + size; Apply Font reloads atlas
- Prefs (`rigImGui.ui`): Theme, Theme File, Font File, Font Size - File > Preferences...
- **Roboto** + **Font Awesome 5** shipped under `fonts/` (also copied to repo `assets/fonts/` for `AppPaths`)

## Standard Windows

Built-in host panels are created on demand - ask for the ones you need:

| `HostPanel` | Window |
|-------------|--------|
| `Log` | Scrollable log with filtering |
| `Windows` | Window visibility manager |
| `Debug` | Debugging tools |
| `Properties` | Selection inspector (`GetProperties` catalog) |
| `Entities` | Flat ECS entity list (drives selection) |
| `Scene` | Entity scene tree |
| `Layers` | Layer list |
| `Viewport` | GL viewport panel |
| `Shortcuts` | Shortcut list + click-to-remap (persists under settings key `shortcuts`) |
| `Theme` | Quick theme / JSON / font accents (full Style Editor is Preferences) |
| `Preferences` | File > Preferences... |

### Ortho camera windows

Instantiable Top / Left / Right / Bottom panels (`COrthoView` + inactive `CCamera`). Any author app that already links `SMeshPresent3D` can register them — they do not live in an example:

```cpp
#include "OrthoViewWindow.h"

if (auto* mui = dynamic_cast<rigkit::Mui*>(m_engine->getUiManager())) {
	rigkit::registerOrthoViewMenu(*mui); // View > Camera > Top / Bottom / Left / Right
	// or one shot: rigkit::openOrthoView(*mui, rigkit::ecs::COrthoView::Face::Top);
}
```

Do not add the mesh-present dependency to `rigImGui` `pack.json` — only apps that call these functions pull the window at link.

#### Example Usage

```cpp
void MyApp::setup() {
    if (auto* mui = dynamic_cast<rigkit::Mui*>(m_engine->getUiManager())) {
        // Sketch apps: every host panel + first-run dock layout
        mui->addAllHostPanels();

        // Or pick a subset (tool apps):
        // mui->addHostPanel(rigkit::HostPanel::Properties);
        // mui->addHostPanels({rigkit::HostPanel::Properties, rigkit::HostPanel::Log});
    }
}
```

### Basic Slot Windows (`PanelIds.h` + `SlotPanel`)

Shared host windows use canonical `Title###host.<role>` IDs in `PanelIds.h` (`panel::kBrushes`, `panel::kBrushSettings`, `panel::kColor`, `panel::kLibrary`, `panel::kTools`, `panel::kToolbar`). Document tabs use `Title###doc.<id>` (`panel::kDocIdPrefix`). Domain-only windows use `Title###<pack>.<panel>`.

Packs register drawers into shared basic windows with `Mui::registerPanelSlot`. When one slot is available it draws directly with no extra tab bar; when two or more packs register into the same window it renders as tabs automatically:

```cpp
#include "Mui.h"
#include "PanelIds.h"

mui->registerPanelSlot(
	rigkit::panel::kBrushes,
	{"pixel.brushes", "Pixel", [this] { drawBrushes(); }, [this] { drawBrushesFooter(); }},
	"Pixel");
```

Unregister in pack `cleanup()` via `mui->unregisterPanelSlot(rigkit::panel::kBrushes, "pixel.brushes")`.

## Creating Custom Windows

### Basic Custom Window

```cpp
class MyApp : public rigkit::IApp {
public:
    // Custom window as nested class
    class MyCustomWindow : public rigkit::ImGuiPanel {
    public:
        MyCustomWindow() : ImGuiPanel("My Window", ImGuiWindowFlags_None) {}

        void renderContents() override {
            ImGui::Text("Hello from my custom window!");
            if (ImGui::Button("Click me!")) {
                // Handle button click
            }
        }
    };

    void setup() override {
        auto* mui = dynamic_cast<rigkit::Mui*>(engine->getUiManager());
        auto* windowManager = mui ? mui->getWindowManager() : nullptr;

        // Create and show custom window
        auto myWindow = std::make_shared<MyCustomWindow>();
        windowManager->createWindow(myWindow);
        windowManager->showWindow("My Window");
    }
};
```

### Advanced Custom Window

```cpp
class MyApp : public rigkit::IApp {
public:
    // Advanced custom window as nested class
    class AdvancedWindow : public rigkit::ImGuiPanel {
    private:
        float m_value = 0.0f;
        std::string m_text;

    public:
        AdvancedWindow() : ImGuiPanel("Advanced Window", ImGuiWindowFlags_MenuBar) {}

        void renderContents() override {
            // Menu bar
            if (ImGui::BeginMenuBar()) {
                if (ImGui::BeginMenu("File")) {
                    if (ImGui::MenuItem("Save")) {
                        // Handle save
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndMenuBar();
            }

            // Window contents
            ImGui::SliderFloat("Value", &m_value, 0.0f, 100.0f);
            ImGui::InputText("Text", &m_text);

            if (ImGui::Button("Reset")) {
                m_value = 0.0f;
                m_text.clear();
            }
        }
    };
};
```

## Window Management

### Standard Windows
Standard windows are automatically created by the pack and can be controlled via visibility:

```cpp
// In your IApp::setup() method
void MyApp::setup() {
    // Show/hide standard windows
    setWindowVisibility("LogWindow", true);
    setWindowVisibility("DebugPanel", true);
    setWindowVisibility("PropertiesWindow", false);
}
```

### Creating Custom Windows

```cpp
// In your IApp::setup() method
void MyApp::setup() {
    auto* mui = dynamic_cast<rigkit::Mui*>(engine->getUiManager());
    auto* windowManager = mui ? mui->getWindowManager() : nullptr;

    // Create and show a custom window
    auto window = std::make_shared<MyCustomWindow>();
    windowManager->createWindow(window);
    windowManager->showWindow("My Window");
}
```

### Window Visibility

```cpp
// Show/hide specific windows
uiManager->setWindowVisibility("My Window", true);
uiManager->setWindowVisibility("Debug Panel", false);

// Show/hide all windows
uiManager->setWindowVisibilityAll(true);
```

### Window Access

```cpp
// Get window by name
auto window = windowManager->getWindow<MyWindow>("My Window");

// Get all window names
auto windowNames = uiManager->getAllWindowNames();
```

## Theme Management

### Built-in Themes

```cpp
// Set theme
uiManager->setImGuiTheme(rigkit::ImGuiTheme::Dark);
uiManager->setImGuiTheme(rigkit::ImGuiTheme::Light);
```

### Custom Themes

```cpp
// Save current theme
uiManager->saveCurrentTheme("themes/my_theme.json");

// Load theme
uiManager->loadTheme("themes/my_theme.json");
```

## Workspaces

Named dock layouts: snapshot the current layout **and window visibility** under a name, switch between snapshots from **App > Workspace**. Each workspace is a `<name>.ini` under `AppPaths::getWorkspacesDir()` (`data/user/workspaces/`) - ImGui dock data plus a `[RigVisibility][Windows]` section. The live session keeps autosaving to `imgui.ini` there.

On startup, rigImGui restores the session autosave (`imgui.ini`) - you get back exactly the windows and docks you quit with. Named workspaces are explicit presets: they apply only via **App > Workspace** (or `loadWorkspace`), except on the very first launch, where the last used name (settings key `workspace`) or **`Standard`** seeds the session. If `Standard.ini` is missing too, a one-shot dock builder (host `setFirstRunHostDockLayout` and/or the app’s `setDockLayoutBuilder`) seeds it from the first settled split, then that file becomes the durable default - not a hardcoded layout forever. A visibility-only preset (no `[Docking]` section) still rebuilds docks from seed registered with `Mui::setWorkspaceDockBuilder`. Workspace names match files on disk case-insensitively, so Windows and Pi agree on one file per name.

```cpp
// Snapshot the current dock layout + which ImGuiPanels are visible
uiManager->saveWorkspace("plotting");

// Apply a saved layout (deferred to the next frame boundary)
uiManager->loadWorkspace("editing");

// Enumerate / remove (Standard cannot be deleted via the API/menu)
auto names = uiManager->workspaceNames();
uiManager->deleteWorkspace("old_layout");
```

Menu: **App > Workspace** lists saved workspaces (checkmark on the active one), **Save Workspace As...** prompts for a name, **Delete Workspace** confirms before removing (Standard is omitted). Loading a workspace that includes `[RigVisibility]` hides every registered window, then shows only those marked visible - panels not in the snapshot stay hidden.

Legacy `.ini` files without `[RigVisibility]` still restore docks; visibility is left unchanged until the next save writes the section.

## Chrome rules

Host chrome (dock layout, notifications, prefs-driven spacing) stays inside the main viewport work rect and scales with DPI.

- Prefer relative layout (`WorkSize` fractions, `GetContentRegionAvail`, `AlwaysAutoResize`) so you never multiply by scale.
- When a design (1x) size is required, convert with `uiPx` / `uiSize` from `UiDpi.h` (reads `style.FontScaleDpi` after `Mui::applyDpiStyle`). Do not store a private `m_dpiScale` or push `setDpiScale` into child widgets.
- Keep chrome inside `GetMainViewport()->WorkPos` / `WorkSize`: `SetNextWindowPos` with a pivot plus `SetNextWindowSizeConstraints`, never a corrective `SetWindowPos` after `Begin`. Absolute sizes that must stay on-screen can use `uiClampToWork` / `uiWindowSize`.
- Default layout is the `Standard` workspace (`Standard.ini`), seeded once from a dock builder when missing; startup loads last used or `Standard`.
- Chrome preferences live on `UiPrefs` (section `rigImGui.ui`) and must be read where they apply.
- No emoji in UI text; IconFont glyphs are fine.

## Author number fields (`ImGuiExpr`)

For authored numeric values (Properties, tool panels, machine mm fields), use `DragFloatExpr` / `DragIntExpr` / `DragDoubleExpr` / `DragFloat2Expr` from [`ImGuiExpr.h`](src/ImGuiExpr.h) instead of `ImGui::DragFloat`. Ctrl+click, double-click, or click without drag opens a text field. Tab to a field, then Enter / Space or type a digit to edit; Enter commits an expression (`297*2`, `*2`, `x+10`, `(100+50)/2`). `RenderProps` already uses this path. Raw Dear ImGui is fine for chrome/preview sliders. Do not hook ImGui widgets and do not invent a separate expression pack - the helpers live here.

## Notification System

### Notifications

Duration defaults to Interface **Notification Seconds** when omitted (or negative). Width and placement follow [Chrome rules](#chrome-rules) and **Notification Width**.

```cpp
// Show different types of notifications
uiManager->showNotification("Operation completed successfully!", 
                          rigkit::NotificationType::Success);
uiManager->showNotification("Warning: Low memory", 
                          rigkit::NotificationType::Warning);
uiManager->showNotification("Error: Failed to save", 
                          rigkit::NotificationType::Error);
uiManager->showNotification("Info: New update available", 
                          rigkit::NotificationType::Info);
```

### Modal Dialogs

```cpp
// Show modal with callback
uiManager->showModal("Confirm Delete", 
                    "Are you sure you want to delete this item?",
                    rigkit::NotificationType::Warning,
                    []() { /* Handle OK */ });

// Show simple modal
uiManager->showModal("Information", 
                    "This is an informational message.",
                    rigkit::NotificationType::Info);
```

### Event System Integration

`Mui` reaches the bus through the engine it is attached to - nothing is pushed in:

```cpp
auto& events = engine->getECSManager()->getEventSystem();
```

Apps register their own actions in `IApp::registerUIActions(SEvent&)`.

## Style

Format first-party `src/` and `examples/` with clang-format before commit (never `third_party/`).

```bash
./tools/format.sh
./tools/install-hooks.sh    # once per clone - pre-commit formats staged C/C++
```

Hooks only look for `clang-format` on PATH and warn, without formatting, when it is missing. Put it on PATH:

- **Windows:** install [LLVM](https://github.com/llvm/llvm-project/releases) (enable "Add LLVM to the system PATH"), or `winget install LLVM.LLVM`, then open a new shell. Confirm: `clang-format --version`.
- **macOS:** `brew install clang-format`
- **Linux:** `sudo apt install clang-format`

From a RigKit host checkout, `./tools/install-hooks.sh` wires every pack repo. Full policy: [RigKit packs Style](https://github.com/rigkid/RigKit/blob/main/packs/README.md#style).

[API/docs](https://rigkid.github.io/rigImGui/)
