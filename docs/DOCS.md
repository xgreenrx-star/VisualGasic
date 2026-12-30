# VisualGasic Documentation Hub

**A topic-based documentation map for Visual Gasic — a second scripting language for Godot.**

Public positioning: [`POSITIONING.md`](POSITIONING.md). Use this hub to find the guides and references relevant to your task. It is not an exhaustive listing of every repository document.

---

## 📚 Quick Navigation

| I want to... | Go to |
|---|---|
| See working code examples | [Corpus: 80 hand-audited examples](../corpus/README.md) — Hello World, Generics, Optional types, Exception handling, Classes, State Machines, and more |
| Install VisualGasic | [Installation Guide](guides/INSTALLATION.md) (Asset Library, one-click installer, manual) |
| Get running in 15 minutes | [Quick Start](getting_started/QUICK_START.md) |
| See how we describe VG publicly | [Positioning (current public beta)](POSITIONING.md) |
| Learn the basics | [Getting Started](#-getting-started) |
| Port selected VB6 / VBA logic | [Migration Guide](guides/MIGRATION_GUIDE.md) · [VB6 legacy import policy](guides/IMPORTING_VB6.md) (bulk importer not in the current release) |
| Look up a function | [Built-in Functions Reference](reference/BUILTIN_FUNCTIONS_REFERENCE.md) |
| Look up a property | [Runtime Properties Reference](reference/RUNTIME_PROPERTIES_REFERENCE.md) |
| Look up a control | [Controls Reference](reference/CONTROLS_REFERENCE.md) |
| Learn the full language | [Language Reference](VisualGasic_Language_Reference.md) |
| Use Python from VG | [System Integration §17 — PyBridge](SYSTEM_INTEGRATION.md#17-python-bridge-pybridgefacade) · [Python Bridge demo](../demos/Utilities/PythonBridge/) |
| Use the IDE tools | [IDE Tools Guide](manual/ide_tools.md) |
| Debug my code | [Debugging Guide](manual/debugging.md) |
| Split a game across `.vg` files | [Multi-file `Import`](manual/vg_import_modules.md) |
| Build a game | [Game Development Tutorial](tutorials/GAME_DEVELOPMENT.md) |
| Menu form + 2D canvas game | [Menu Form + Node2D Game](guides/MENU_FORM_AND_2D_GAME.md) |
| Classic BASIC `SCREEN` / ports | [Classic BASIC](#-classic-basic-quickbasic-screen) |
| Build an app | [App Development Tutorial](tutorials/APP_DEVELOPMENT.md) |
| See what's new | [Changelog](../CHANGELOG.md) |

---

## 🚀 Getting Started

New to VisualGasic? Start here and work down the list.

| # | Document | Description |
|---|----------|-------------|
| 0 | [Quick Start](getting_started/QUICK_START.md) | **Fast path** — forms, 2D games, and Narcea AI in one guide |
| 1 | [Introduction](getting_started/introduction.md) | What VisualGasic is, why BASIC on Godot, and what makes it unique |
| 2 | [Installation](getting_started/installation.md) | Setting up the GDExtension plugin in a Godot 4.6.1+ project |
| 3 | [Nodes and Scenes](getting_started/nodes_and_scenes.md) | Core Godot concepts explained for beginners — the building blocks of every game |
| 4 | [Scripting](getting_started/scripting.md) | Creating and attaching `.vg` scripts to nodes — your first code |
| 5 | [Signals](getting_started/signals.md) | Using Godot signals with VB6-style event handlers (`btnOK_Click`, `Timer1_Timer`) |
| 6 | [Get Started Guide](guides/GET_STARTED.md) | Beginner-to-pro path — from Hello World through publishing your first game |
| 7 | [Installation Guide](guides/INSTALLATION.md) | Detailed install instructions (Asset Library, CLI installer, manual copy, offline bundles) |

---

## 📖 Language Reference

Language syntax and API reference.

| Document | Description |
|----------|-------------|
| [Language Reference](VisualGasic_Language_Reference.md) | Language syntax and API reference |
| [Keywords Reference](manual/keywords.md) | Core BASIC keywords and syntax quick-reference |
| [Built-in Functions](reference/BUILTIN_FUNCTIONS_REFERENCE.md) | Built-in functions and statements with signatures and examples (Print, Input, MsgBox, Len, Mid, Val, Format, etc.) |
| [Godot Functions](reference/GODOT_FUNCTIONS_REFERENCE.md) | Godot-specific functions (CreateNode, AddChild, LoadScene, GetTree, etc.) |
| [Godot Quick Reference](reference/GODOT_QUICK_REF.md) | Essential Godot functions at a glance for game development |
| [API Commands](reference/commands.md) | All built-in commands and their Godot equivalents |
| [Godot API Mapping](reference/godot_mapping.md) | How VB6 PascalCase properties map to Godot's snake_case API |
| [Builtins (Developer)](BUILTINS.md) | Developer docs for built-in function dispatch and C++ extension points |

---

## 🕹️ Classic BASIC (QuickBASIC SCREEN)

Optional QB-style framebuffer for ports and retro demos — not full DOS emulation.

| Document | Description |
|----------|-------------|
| [QuickBASIC graphics mode](manual/qb_graphics_mode.md) | **Command reference** — `SCREEN`, `PSET`, `LINE`, ScreenBox vs full-window `QbScreen` |
| [Classic games graphics](manual/classic_games_graphics.md) | SCREEN profiles **100–199**, split modes, `ScreenMode` / `GfxWidth` queries |
| [Classic porting guide](manual/classic_porting_guide.md) | `.BAS` → `.vg` checklist, SCREEN vs canvas, `VGMemoryBuffer` instead of `PEEK`/`POKE` |
| [Controls — ScreenBox](reference/CONTROLS_REFERENCE.md#screenbox-texturerect) | Toolbox CRT host for mixed form + classic graphics |
| [QB ABC showcase](../samples/showcases/qb_abc_showcase/) | Gallery demos; main menu `.` opens classic SCREEN mode gallery |

Project settings: `vg/classic/enabled` (Narcea prefers SCREEN lane), `vg/classic/clip_playfield` (split modes **111** / **112**).

---

## 🎨 Visual Gasic IDE

Godot-integrated VG panels and **legacy** VB6-style Form Designer / standalone shell (**experimental Alpha** — [VG IDE Alpha](manual/VG_IDE_ALPHA.md)).

| Document | Description |
|----------|-------------|
| [IDE Tools Guide](manual/ide_tools.md) | **Complete IDE tools reference** — Watch Window, IntelliSense (62+ property completions), Alignment, Linting, Snippets, Themes, **Causal Chain**, and more |
| [IDE Keyboard Shortcuts](manual/IDE_SHORTCUTS.md) | Every keyboard shortcut — canvas, menus, properties, code editor, debugging |
| [Controls Reference](reference/CONTROLS_REFERENCE.md) | Toolbox controls with properties, events, and design-time configuration |
| [WinForms Form Guide](WINFORMS_FORM_GUIDE.md) | Creating and managing WinForms-style form windows |
| [Menu Form + Node2D Game](guides/MENU_FORM_AND_2D_GAME.md) | Hybrid menu (Start/Exit) + canvas game scene — common Narcea pattern |
| [Custom Controls Guide](guides/CUSTOM_CONTROLS.md) | Building your own `.tscn` controls with a wizard and dragging them onto forms |

---

## 🔌 Plugins & Game Construction Tools

Optional editor tools and plugins for game and audio authoring. They do not replace Godot's normal scene and asset workflow.

| Tool | Document | Description |
|------|----------|-------------|
| AGCK | [AGCK Manual](manual/AGCK_MANUAL.md) | Arcade Game Construction Kit — 5 sub-editors (Game Settings, Actors, Sounds, Levels, Build) for retro games |
| Bosca Ceoil Blue | [Bosca Ceoil Manual](manual/BOSCA_CEOIL_MANUAL.md) | Built-in chiptune / music tracker — WAV, OGG, MML export; `VGMusicPlayer` node for in-game dynamic synthesis |
| Working Nodes | [Working Nodes Manual](../addons/visual_gasic/plugins/working_nodes/WORKING_NODES_MANUAL.md) | Visual logic graph editor — Event/Action/Math nodes, smart wire routing, export to VG / 2D / 3D scene |
| Plugin System | [Plugin System Guide](guides/PLUGIN_SYSTEM.md) | Architecture reference for building your own VG IDE plugins |

---

## 🎮 3D Game Development

Optional tools for authoring parts of a 3D workflow. Godot's editor and project tools remain available.

| Feature | Menu / Location | Description |
|---------|----------------|-------------|
| Asset Import | 📦 Import button (3D toolbar) | Import `.glb`/`.gltf`/`.obj`/`.fbx` models into the scene with one click |
| 3D Properties Inspector | Properties panel (auto) | Edit Node3D transform, MeshInstance3D materials (color/metallic/roughness), Light3D settings, Camera3D FOV/clip, RigidBody3D physics |
| Input Map Editor | Tools → Input Map Editor | Visual dialog for adding keyboard, mouse, and gamepad bindings with live key capture |
| Environment Presets | 🌍 Env button (3D toolbar) | One-click sky + lighting: Outdoor Day, Outdoor Night, Indoor, Space |
| Animation Editor | Tools → Animation Editor | Create animations, insert keyframes, control playback, import from `.glb` |
| Make EXE | File → Make EXE | One-click game export with auto-generated platform export presets |

---

## 🔧 Runtime Properties & Events

How VB6 properties and events work at runtime on Godot nodes.

| Document | Description |
|----------|-------------|
| [Runtime Properties Reference](reference/RUNTIME_PROPERTIES_REFERENCE.md) | Documented VB-style property aliases with Godot mappings, types, and examples. Availability depends on the target node and property. |
| [Auto-Wiring Guide](AUTO_WIRING_GUIDE.md) | **Automatic event binding** — how `btnOK_Click()`, `txtName_Change()`, and `Timer1_Timer()` are wired automatically by naming convention. Includes programmatic `_Change` events (SET triggers `_Change`). |
| [Godot API Mapping](reference/godot_mapping.md) | PascalCase → snake_case property mapping table |

---

## 🐛 Debugging & Immediate Window

Interactive debugging, REPL, Watch Window, and data breakpoints.

| Document | Description |
|----------|-------------|
| [Debugging Guide](manual/debugging.md) | **Full debugging reference** — Debug toolbar, breakpoints, conditional breakpoints, Step Into/Over/Out, Set Next Statement, Exception Assistant, Variables panel, Watch expressions (with VB6 property eval), Call Stack, **static causal chain vs runtime stack**, data breakpoints |
| [Immediate Window](IMMEDIATE_WINDOW.md) | Interactive console and debugging tools; see the guide for supported commands and context. |

---

## ✨ Modern & Advanced Features

Features that go beyond classic VB6 — generics, lambdas, GPU, async, pattern matching.

| Document | Description |
|----------|-------------|
| [Advanced Features](ADVANCED_FEATURES.md) | Overview of the advanced type system, modern paradigms, and development tools |
| [Advanced Features Manual](ADVANCED_FEATURES_MANUAL.md) | **Deep-dive manual** (1300+ lines) — generics, pattern matching, GPU computing, REPL, debugging, with performance charts |
| [Modern Features](guides/MODERN_FEATURES.md) | Selected modern syntax and feature status; support varies by feature and context |
| [Modern Features Overview](guides/MODERN_FEATURES_README.md) | Quick-start overview of selected modern syntax, with support notes |
| [Modern Syntax Quick Ref](reference/MODERN_SYNTAX_QUICK_REF.md) | Side-by-side comparison of traditional vs. modern syntax (arrays, dicts, lambdas) |
| [System Integration](SYSTEM_INTEGRATION.md) | Optional system APIs and integrations. The Python bridge uses typed msgpack by default for new projects; projects that saved `vg/python/use_typed_protocol` as `false` continue using JSON. |

---

## 🎓 Tutorials

Step-by-step guides from beginner to advanced.

### Beginner
| Tutorial | Description |
|----------|-------------|
| [Your First 2D Game](tutorials/your_first_2d_game.md) | "Dodge the Creeps"-style introduction — movement, collisions, scoring, game loop |
| [Build a Calculator](tutorials/calculator_form_designer.md) | **Beginner IDE tutorial** — place controls, set properties, write event code in the Form Designer |
| [App Development](tutorials/APP_DEVELOPMENT.md) | Building a calculator app with memory functions, step by step |

### Intermediate
| Tutorial | Description |
|----------|-------------|
| [2D Platformer](tutorials/2d_platformer.md) | Complete platformer — gravity, jumping, tile-based levels, enemies, coins, scrolling camera |
| [Game Development](tutorials/GAME_DEVELOPMENT.md) | Building a two-player Pong game from scratch |
| [File I/O and Saving](tutorials/io_and_saving.md) | Classic BASIC-style file I/O with file numbers — Open, Print #, Input #, Close |

### Advanced
| Tutorial | Description |
|----------|-------------|
| [Custom Wobbly Form](tutorials/custom_wobbly_form.md) | Creating animated form effects with custom controls and shaders |
| [Game UI Controls](tutorials/game_ui_controls.md) | Guide to the documented game UI controls and their use. |
| [Tutorials Index](../tutorials/README.md) | Master tutorial listing — 20 tutorials from Hello World to Advanced Game Dev |

---

## 🔀 Migration & Compatibility

Coming from VB6, VBA, or another language? These guides help you transition.

| Document | Description |
|----------|-------------|
| [Migration Guide](guides/MIGRATION_GUIDE.md) | Gradual migration from classic VB6 syntax to modern VisualGasic |
| [VB6 legacy import policy](guides/IMPORTING_VB6.md) | Language compatibility vs **retired** bulk `.vbp`/`.frm` importer; optional community plugin |
| [VB6 Features Implementation](reference/VB6_FEATURES_IMPLEMENTATION.md) | VB6 advanced feature compatibility — Class modules, Property Get/Let, Collections, Error handling |
| [VG Advantages over GDScript](guides/VG_ADVANTAGES_OVER_GDSCRIPT.md) | Selected language and tooling differences; check status and limitations for each item |

---

## ⌨️ Code Editing Features

Smart editing, completion, and refactoring tools.

| Document | Description |
|----------|-------------|
| [Bracket Completion](BRACKET_COMPLETION.md) | Smart bracket/block completion — type `}` or `]` to auto-complete `End Sub`, `End If`, etc. |
| [Bracket Completion Quick Ref](BRACKET_COMPLETION_QUICK_REF.md) | One-page quick reference card for bracket completion shortcuts |
| [Refactoring Guide](guides/REFACTORING_GUIDE.md) | Architecture refactoring patterns — splitting monolithic code into modules |

---

## 📊 Performance & Benchmarks

| Document | Description |
|----------|-------------|
| [Performance Benchmarks](manual/performance.md) | Benchmark results with charts — VisualGasic vs GDScript vs C++ |
| [Godot Programming Manual](GODOT_PROGRAMMING_MANUAL.md) | Complete manual for using VisualGasic in Godot game development |

---

## 🎮 Game UI Controls

16 purpose-built Game UI controls with full documentation.

| Control | Document |
|---------|----------|
| AmmoCounter | [AmmoCounter.md](manual/controls/AmmoCounter.md) |
| ChatBox | [ChatBox.md](manual/controls/ChatBox.md) |
| Compass | [Compass.md](manual/controls/Compass.md) |
| ConfirmDialog | [ConfirmDialog.md](manual/controls/ConfirmDialog.md) |
| DamageNumber | [DamageNumber.md](manual/controls/DamageNumber.md) |
| GamePopup | [GamePopup.md](manual/controls/GamePopup.md) |
| ItemSlot | [ItemSlot.md](manual/controls/ItemSlot.md) |
| LoadingScreen | [LoadingScreen.md](manual/controls/LoadingScreen.md) |
| MiniMap | [MiniMap.md](manual/controls/MiniMap.md) |
| QuestTracker | [QuestTracker.md](manual/controls/QuestTracker.md) |
| RadialMenu | [RadialMenu.md](manual/controls/RadialMenu.md) |
| SettingsPanel | [SettingsPanel.md](manual/controls/SettingsPanel.md) |
| SkillTree | [SkillTree.md](manual/controls/SkillTree.md) |
| TabPanel | [TabPanel.md](manual/controls/TabPanel.md) |
| Tooltip | [Tooltip.md](manual/controls/Tooltip.md) |
| XPBar | [XPBar.md](manual/controls/XPBar.md) |

---

## 🔨 Development & Contributing

Internal docs for contributors and maintainers.

| Document | Description |
|----------|-------------|
| [Implementation Status](development/IMPLEMENTATION_STATUS.md) | What's been built — error reporter, scope system, bytecode cache, property HashMap, remote debugging |
| [Debugging TODO](development/TODO_VG_DEBUGGING.md) | Debugging system implementation status and roadmap |
| [Future Optimizations](development/TODO_FUTURE_OPTIMIZATIONS.md) | Planned optimizations; tagged-stack operand prototype **not pursued** (see [vm_tagged_stack_migration.md](vm_tagged_stack_migration.md)) |
| [Tagged-stack migration notes](vm_tagged_stack_migration.md) | Opt-in `scons tagged_stack=1` research prototype — measurement results and why it is not shipping |
| [Bug Testing Plan](BUG_TESTING_PLAN.md) | Systematic QA plan based on v3.1 audit |
| [Known Issues](KNOWN_ISSUES.md) | Confirmed engine bugs and limitations discovered during testing |
| [GitHub Upload Checklist](development/GITHUB_UPLOAD_CHECKLIST.md) | Release checklist for GitHub uploads |
| [Asset Library Submission](development/ASSET_LIBRARY_SUBMISSION.md) | Steps to submit to the Godot Asset Library |
| [Contributing Guide](../CONTRIBUTING.md) | How to contribute — code style, PR process, testing |
---

## 📋 Project Status & Releases

| Document | Description |
|----------|-------------|
| [README](../README.md) | Project overview, feature list, screenshots, and quick start |
| [Changelog](../CHANGELOG.md) | Full change log in Keep a Changelog format (latest: v5.8.2-beta.4) |
| [Roadmap](../ROADMAP.md) | Development roadmap and feature timeline |
| [Security Policy](../SECURITY.md) | Security policy and vulnerability reporting |
| [License](../LICENSE) | GPL-3.0

| Version | File | Highlights |
|---------|------|------------|
| **v5.8.2-beta.4** | [RELEASE_NOTES_v5.8.2-beta.4.md](../RELEASE_NOTES_v5.8.2-beta.4.md) | **Current public beta** — `ex.Message`, `Throw` and rethrow, lambda capture, `GoSub`, `Array.Add`, `For Each` over a `Collection`, `TAU`, and Attach Script for `.vg` files. |
| **v5.8.2-beta.3** | [RELEASE_NOTES_v5.8.2-beta.3.md](../RELEASE_NOTES_v5.8.2-beta.3.md) | Fixes list lookups for node names, and `Label.new()` beside a variable named `label`. |
| **v5.8.2-beta.2** | [RELEASE_NOTES_v5.8.2-beta.2.md](../RELEASE_NOTES_v5.8.2-beta.2.md) | `GoTo` runs exited `Finally`; array parameters stay in the signature; integer-array stores match the AST interpreter. |
| **v5.8.1-beta.1** | [RELEASE_NOTES_v5.8.1-beta.1.md](../RELEASE_NOTES_v5.8.1-beta.1.md) | Semantic-fuzzer correctness fixes: `Try`/`Finally` exits on bytecode, constant `AndAlso`/`OrElse`, single argument and ByRef subscript evaluation, `Case -N`, negative Integer literals. |
| **v5.8.0-beta.1** | [RELEASE_NOTES_v5.8.0-beta.1.md](../RELEASE_NOTES_v5.8.0-beta.1.md) | VM gap ≤ GDScript on quiet-pair microbench, `vg_speed_race` demo, JIT `AndAlso`/`OrElse` safe decline, AST/`Len`/mixed Variant parity, missing Dictionary key → `Nothing`. |
| **v5.7.0-beta.4** | [RELEASE_NOTES_v5.7.0-beta.4.md](../RELEASE_NOTES_v5.7.0-beta.4.md) | Dictionary keys, lambda calls, packed Vector3 append, JIT numeric storage, Basis/Projection, AABB/Plane constructors, lifecycle calls. |
| **v5.7.0-beta.3** | [RELEASE_NOTES_v5.7.0-beta.3.md](../RELEASE_NOTES_v5.7.0-beta.3.md) | Compiler, packed mesh, Ash Meridian Part 1. |
| **v5.7.0-beta.2** | [RELEASE_NOTES_v5.7.0-beta.2.md](../RELEASE_NOTES_v5.7.0-beta.2.md) | Bug-fix beta: ambiguous procedure names, Color component reads, typed Array returns, Whenever re-entry. |
| **v5.7.0-beta.1** | [RELEASE_NOTES_v5.7.0-beta.1.md](../RELEASE_NOTES_v5.7.0-beta.1.md) | Crystal Caverns, DATA sprite editing, core correctness. |
| **v5.4.0-beta2** | [RELEASE_NOTES_v5.4.0-beta2.md](../RELEASE_NOTES_v5.4.0-beta2.md) | Buffer type, `Let` block scope, optimizer hints, Narcea Tier A/B, Python typed msgpack, AST Godot ctors, 916/916 tests. |
| **v5.4.0-beta1** | [RELEASE_NOTES_v5.4.0-beta1.md](../RELEASE_NOTES_v5.4.0-beta1.md) | 12/12 compute + 9/9 draw, FunctionCall inlining, CI benchmark gate, Beta Showcase tour, 891/891 tests. |
| **v5.3.0-Beta7** | [RELEASE_NOTES_5.3.0-Beta7.md](../RELEASE_NOTES_5.3.0-Beta7.md) | Bracket array indexing fix, CI `.vg` regression gate, ByRef array slots, Narcea scaffold hardening. |
| **v5.3.0-Beta5** | [RELEASE_NOTES_5.3.0-Beta5.md](../RELEASE_NOTES_5.3.0-Beta5.md) | Native Script editor crash fix, VB6 Enter/block closing, keyword auto-correct. |
| **v5.2.0-Beta4** | [RELEASE_NOTES_v5.2.0-Beta4.md](release/RELEASE_NOTES_v5.2.0-Beta4.md) | Call-overhead campaign, native 6502 core, silent miscompilation fixes. |
| **v5.2.0-Beta1** | [RELEASE_NOTES_v5.2.0-Beta1.md](release/RELEASE_NOTES_v5.2.0-Beta1.md) | **Android plugin** (GPS, step counter, permissions auto-wire), **Pass-6 namespace gap-fillers** (Camera/Crypto/Physics/Ray/Joypad/Sensor/Theme/Shader/Speaker), **358-entry Command Help DB** with see-also navigation, 25/25 checker-accepted VG outputs in the recorded Claude 4.5 and qwen2.5-coder:7b test sets, Linux + Windows installers (macOS deferred). |
| v5.1.0-rc.2 | [RELEASE_NOTES_v5.1.0-rc.2.md](release/RELEASE_NOTES_v5.1.0-rc.2.md) | **Welcome shell loading overhaul** (always-on-top fullscreen cover + circular spinner), **15 new Form Designer toolbox controls** (10 Standard + 5 Game UI: pixel/segmented/retro progress bars, badge, toggle switch, breadcrumbs, splits, …) |
| v5.1.0-rc.1 | [RELEASE_NOTES_v5.1.0-rc.1.md](release/RELEASE_NOTES_v5.1.0-rc.1.md) | VGAssetBus/Broker/Registry, Default Editors UI, Command Palette MRU, External Watcher, Cross-asset rename rewriter, AGCK 8 templates, plugin capability lint |
| v5.1.0-Beta1 | [RELEASE_NOTES_v5.1.0-Beta1.md](release/RELEASE_NOTES_v5.1.0-Beta1.md) | One-click installers (AppImage/EXE), unified ▶ Play menu, Form Designer as toggleable plugin |
| v5.0.1-beta5 | [RELEASE_NOTES_v5.0.1-beta5.md](release/RELEASE_NOTES_v5.0.1-beta5.md) | Working Nodes plugin, AGCK, sprite editor, 3D tools |
| v5.0.1-beta1 | [RELEASE_NOTES_v5.0.1-beta1.md](release/RELEASE_NOTES_v5.0.1-beta1.md) | Plugin system, major version jump |
| v4.4.0-rc5 | [RELEASE_NOTES_v4.4.0-rc5.md](release/RELEASE_NOTES_v4.4.0-rc5.md) | Debugger stability, built-in constants |

Older release notes: see git tags / [GitHub Releases](https://github.com/xgreenrx-star/VisualGasic/releases).

---
