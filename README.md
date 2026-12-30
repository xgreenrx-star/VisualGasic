# VisualGasic — A second scripting language for Godot

[![CI](https://github.com/xgreenrx-star/VisualGasic/actions/workflows/ci.yml/badge.svg)](https://github.com/xgreenrx-star/VisualGasic/actions/workflows/ci.yml)
[![Version](https://img.shields.io/badge/version-5.8.2--beta.4-blue.svg)](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.4)
[![License](https://img.shields.io/badge/license-GPL--3.0-green.svg)](LICENSE)
[![Godot](https://img.shields.io/badge/Godot-4.6.1_baseline-purple.svg)](docs/compatibility/GODOT_4_7_2.md)

> Write `.vg` scripts for Godot nodes and use them with Godot scenes, imported resources, editor-authored levels, and the rest of the normal Godot project workflow. VisualGasic also provides VB-style event handlers and optional classic BASIC conveniences.
>
> VisualGasic is a C++ GDExtension. It is inspired by VB6 syntax, but it is not a VB6 implementation and does not promise complete VB6 compatibility.

**Storefront positioning:** [docs/POSITIONING.md](docs/POSITIONING.md)

**Tested engine scope:** Godot **4.6.1** is the cross-platform CI baseline; Godot **4.7.2** has additional Linux compatibility evidence. All **80 corpus examples** passed on both engines in default and forced-AST modes. The 15 previously quarantined sample projects have been restored and passed bounded startup checks, not full gameplay certification. Remaining editor/audio shutdown and historical crash investigations are described in the [compatibility report](docs/compatibility/GODOT_4_7_2.md). Other Godot versions are not certified by these checks.

**v6 release readiness:** [Release gates and evidence requirements](docs/release/RELEASE_PROCESS.md#v6-release-gates) distinguish automated checks from manual platform, installation, upgrade and export sign-off.

## Design and runtime

VisualGasic is one of Godot's scripting options, not a replacement for the Godot editor or its scene/resource model. Attach `.vg` scripts to nodes, author scenes in Godot, import the same textures and other assets as usual, and use Godot nodes and APIs from VisualGasic. The [Godot-authored platformer sample](samples/demos/2D_Games/Platformer_Godot/) demonstrates this workflow with editor-painted tiles, imported sprites, animation, physics bodies, and scene signal connections.

VisualGasic adds explicit block syntax, familiar VB-style handlers, a bytecode runtime, and editor panels. Legacy Form Designer and standalone-shell functionality is experimental; it is not required for normal Godot projects. Feature status and known limitations are tracked in [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md), [docs/ROADMAP.md](ROADMAP.md), and the release notes.

Published microbenchmark results and their workload limits are listed in [BENCHMARK_PUBLISHED_RESULTS.md](BENCHMARK_PUBLISHED_RESULTS.md). They describe those measured cases, not a general claim that every project or game is faster than GDScript.

➡ **Read the full argument: [Why the AI Era Needs BASIC Again](docs/manifesto.md)**

## 🗺️ Where we're headed

VG is a public beta. Current release: **v5.8.2-beta.4** ([notes](RELEASE_NOTES_v5.8.2-beta.4.md)) — fixes `ex.Message`, `Throw`, lambda capture, `GoSub`, `Array.Add`, `For Each` over a `Collection`, `TAU`, and Attach Script for `.vg` files.

VisualGasic is in beta. The normal workflow is Godot's editor with the VisualGasic language integration and panels. The legacy Form Designer and standalone shell are experimental Alpha. See the [known issues](docs/KNOWN_ISSUES.md) and [roadmap](ROADMAP.md) for current scope.

**Fixing now:**
- Brotato cold import can abort in `realloc` while reimporting Kenney fonts. Classified on Linux Godot 4.7.2 (stripped binary, worker thread, no VG frames). Not an editor-leak cleanup.
- Editor font, viewport, and ObjectDB teardown diagnostics on Godot 4.7.2.
- Older compiler AST fallbacks still report `unnamed` until each site is classified. A new silent `compile_ok = false` fails the differential suite.

**Shipped in 5.8.2-beta.1:**
- `GoTo` out of `Try` or `Catch` runs each exited `Finally` once, then the label — [`RELEASE_NOTES_v5.8.2-beta.1.md`](RELEASE_NOTES_v5.8.2-beta.1.md)
- Array parameters written `name()` stay in the signature; integer-array fusion and published-array stores match the AST interpreter

**Shipped in 5.8.1-beta.1:**
- Semantic fuzzer (`tools/semantic_fuzz/`) that checks AST, interpreter, default and Tier-3 JIT against a reference model — [`SEMANTIC_FUZZ_CONTRACTS.md`](docs/development/SEMANTIC_FUZZ_CONTRACTS.md)
- Seven runtime fixes it found — [`RELEASE_NOTES_v5.8.1-beta.1.md`](RELEASE_NOTES_v5.8.1-beta.1.md)

**Shipped in 5.8.0-beta.1:**
- Quiet-pair VM gap microbench at or under GDScript parity (`vg/gd ≤ 1.00`) JIT-on and `VG_JIT=0` — [`BENCHMARK_PUBLISHED_RESULTS.md`](BENCHMARK_PUBLISHED_RESULTS.md); gate `scripts/check_vm_gap.sh`
- Side-by-side speed race sample — [`samples/apps/vg_speed_race/`](samples/apps/vg_speed_race/)
- Tier-2 JIT declines unsafe `AndAlso`/`OrElse` joins (#25); AST/`Len` and mixed Variant arithmetic parity (#24); missing Dictionary key → `Nothing` (#26)
- Unhandled lifecycle errors report and continue; `Try`/`Finally` rethrows after `Finally`

**Recently shipped (5.6.0-beta1):**
- **Windows x64 native JIT** — Tier 2/3 first public ship; feedback wanted (`VG_JIT=0` to disable)
- **Vector Crypt** — procedural neon 3D showcase (`samples/apps/vector_crypt/`) · [YouTube](https://youtu.be/ntpOTNflE_M)
- **QB/classic drawing** — 32-bit drawing paths and LINE/PAINT behavior for classic-style projects
- **Interface / Implements** · IDE step-into polish · vector `BuildDepthMesh`

**Previous (5.5.0-beta3):** QB ABC showcase · Elite Wire Slice · classic pixel canvas ([notes](RELEASE_NOTES_v5.5.0-beta3.md))

**Previous (5.5.0-beta2):** Narcea Live Debug Capture · `samples/` layout · Brotato3D · gameplay benchmark rows ([details](BENCHMARK_PUBLISHED_RESULTS.md))

**Carried forward:**
- **12/12 compute + 9/9 draw** — the published Tier A microbenchmarks are faster than GDScript on those measured workloads; not a whole-game claim
- **Buffer type**, **Let** block scope, Narcea Tier A/B (5.4.x)
- **VG Beta Showcase** — `samples/showcases/vg_beta_showcase/` · [YouTube](https://youtu.be/FUw8zgbn_tU)

**Shipping next:**
- **Verified runnable examples** — continue validating focused samples and documenting the tested engine versions; not every repository project is certified
- **UI Forms** (experimental) — WYSIWYG form editing in Godot's 2D viewport; floating control picker → ghost placement → single-click to place → double-click to auto-wire and insert a VG event stub; all handlers live in `Form1.vg` like VB6; ships behind the `vg/enable_experimental_plugins` project setting
- **Code Navigator upgrade** — make VG scripts attached to scene nodes easier to find while keeping Godot's scene tree and script editor available
- **AI Transport Compaction** — reversible codec that reduces AI prompt/response token usage 15–60% at the provider boundary; source files unchanged
- **Installer polish** — if install fails, nobody sees the rest

**Deferred (post-MVP):**
Form Designer extraction to a standalone plugin, full IDE plugin architecture refactor, VG3D, Working Nodes expansion. The Form Designer stays in place behind an Experimental Plugins toggle until UI Forms reaches parity.

> 🚀 **v5.8.2-beta.4 — Public beta** (on the road to **VG6** stable). [Downloads and installers](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.4) · [Release notes](RELEASE_NOTES_v5.8.2-beta.4.md) · [Ash Meridian Part 1](samples/games/ash_meridian_part1/README.md) · [Crystal Caverns](samples/showcases/crystal_caverns/README.md) · [Changelog](CHANGELOG.md) · 📚 [Documentation Hub](docs/DOCS.md). Back up projects before upgrading; known limitations remain documented.
>
> 📚 **Documentation hub:** [`docs/DOCS.md`](docs/DOCS.md) links to guides, references, and tutorials. Quick jumps: [Getting Started](docs/guides/GET_STARTED.md) · [Installation](docs/guides/INSTALLATION.md) · [Language Reference](docs/VisualGasic_Language_Reference.md) · [Built-in Functions](docs/reference/BUILTIN_FUNCTIONS_REFERENCE.md) · [Custom Controls](docs/guides/CUSTOM_CONTROLS.md) · [Plugin SDK](addons/visual_gasic/PLUGIN_SDK.md).

## Support VisualGasic

VisualGasic is an actively developed independent open-source project. Funding directly increases the amount of time available for compiler work, IDE integration, documentation, examples, and release hardening.

- [GitHub Sponsors](https://github.com/sponsors/xgreenrx-star)
- [Patreon](https://patreon.com/visualgasic)

If the project matters to you, support helps move v6.0 forward faster. Current funding is used to offset the real cost of sustained development time, AI tooling, testing, and release work. More support options can be added later as they go live.

## 📥 Download & install

**Latest engine build:** [v5.8.2-beta.4](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.4) — installers, offline bundles, and the Asset Library zip (Godot 4.6.1+). Correctness bug-fix beta. Replace the whole addon when upgrading.

| Platform | Installer | Notes |
| --- | --- | --- |
| 🐧 **Linux (x86_64)** | [VisualGasic-Installer-v5.8.2-beta.4-x86_64.AppImage](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic-Installer-v5.8.2-beta.4-x86_64.AppImage) | `chmod +x` and run. Or use the [Linux bootstrap script](scripts/bootstrap_install.sh) below. |
| 🪟 **Windows (x64)** | [VisualGasic-Installer-v5.8.2-beta.4-x86_64.exe](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic-Installer-v5.8.2-beta.4-x86_64.exe) | Double-click to install. Win11 SmartScreen → *More info* → *Run anyway* (unsigned). |
| 🍏 **macOS (Intel & Apple Silicon)** | [VisualGasic-Installer-v5.8.2-beta.4-macos-universal.zip](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic-Installer-v5.8.2-beta.4-macos-universal.zip) | Unsigned launcher, not a notarized `.dmg`. Control-click and choose Open. Python 3 is required. |
| 🔧 **Manual (BYO Godot)** | [**Asset Library zip v5.8.2-beta.4**](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic_AssetLibrary_v5.8.2-beta.4.zip) | Install Godot 4.6.1+, unzip into `addons/visual_gasic/`. |
| 🌐 **Offline bundle** (Godot included) | [linux](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic-Installer-Offline-v5.8.2-beta.4-linux-x86_64.zip) · [windows](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic-Installer-Offline-v5.8.2-beta.4-windows-x86_64.zip) · [macOS](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic-Installer-Offline-v5.8.2-beta.4-macos-universal.zip) | No internet needed during install. |

**Linux one-shot bootstrap (alternative to AppImage):**

```bash
git clone https://github.com/xgreenrx-star/VisualGasic.git
cd VisualGasic && ./scripts/bootstrap_install.sh
```

**Detailed setup, troubleshooting, and uninstall:** [`docs/guides/INSTALLATION.md`](docs/guides/INSTALLATION.md). **All previous releases:** [GitHub Releases](https://github.com/xgreenrx-star/VisualGasic/releases).

## ⚡ What VisualGasic provides

- **Godot integration:** `.vg` scripts, editor panels, access to Godot nodes/resources, and examples using editor-authored scenes and imported assets.
- **VB-style language features:** explicit blocks, event-handler naming conventions, and selected classic syntax. Compatibility is partial; see [VB6 import policy](docs/guides/IMPORTING_VB6.md).
- **Development tools:** code editing, debugging, an Immediate Window, and optional Vibe Code assistance. Experimental tools are identified separately in the docs.
- **Install choices:** Asset Library/addon ZIP, command-line installer, and platform installers. The Windows installer is unsigned; macOS setup is a launcher ZIP, not a notarized DMG. See [Download & install](#-download--install).
- **Source and license:** GPL-3.0; see [LICENSE](LICENSE).

### ⚡ Performance

Visual Gasic is built to be **fast on published Godot workloads** with explicit game logic. Published numbers are reproduced headlessly on Godot 4.6.1 (Linux x86_64, Aug 25 2026). Checksums verify identical work on static workloads.

**Reproduce:** `scons platform=linux target=editor` then `scripts/benchmark_regression_check.sh` (fails if VG loses to GDScript).

Canonical tables and methodology: **[BENCHMARK_PUBLISHED_RESULTS.md](BENCHMARK_PUBLISHED_RESULTS.md)** · [Performance guide](docs/manual/performance.md) · [Draw suite](engine_lab/benchmarks/draw/README.md)

**Newer live-race verification (18 Nov 2026, Godot 4.7.2):** VG won several
matched workloads, but generic Array scanning took **1.33×** GDScript time and
short-string building took **2.14×**; inline particles were near parity.
See the [complete live-race table and reproduction method](BENCHMARK_PUBLISHED_RESULTS.md#live-race-workloads--18-nov-2026-verification).
The older microbenchmark wins below are not universal game-speed claims.

#### Compute microbenchmarks (12 tests — all faster than GDScript)

From [`engine_lab/bench.vg`](engine_lab/bench.vg) via `scripts/run_compute_benchmarks.sh` · [`engine_lab/benchmarks/bench_output.txt`](engine_lab/benchmarks/bench_output.txt)

| Test | GDScript (µs) | Visual Gasic (µs) | C++ (µs) | VG vs GDScript |
|------|-------------:|------------------:|---------:|---------------:|
| Arithmetic | 3,756 | **27** | 62 | **139× faster** |
| ArraySum | 5,244 | **265** | 56 | **20× faster** |
| StringConcat | 7,257 | **140** | 717 | **52× faster** |
| Branching | 10,354 | **152** | 85 | **68× faster** |
| FunctionCall | 8,448 | **140** | — | **60× faster** |
| ArrayDict | 16,216 | **4,391** | 5,602 | **3.7× faster** |
| DictFastGet | 41,845 | **3,545** | — | **12× faster** |
| DictFastSet | 27,891 | **3,170** | — | **8.8× faster** |
| Interop | 11,260 | **267** | 9,940 | **42× faster** |
| Allocations | 9,069 | **212** | 655 | **43× faster** |
| AllocationsFast | 13,716 | **1,749** | 498 | **7.8× faster** |
| FileIO | 1,267 | **710** | 552 | **1.8× faster** |

#### Canvas draw benchmarks (9 workloads — all faster than GDScript)

From [`engine_lab/benchmarks/draw/`](engine_lab/benchmarks/draw/) via `scripts/run_draw_benchmarks.sh` · metric: µs inside `_Draw`

| Workload | GDScript (µs) | Visual Gasic (µs) | C++ (µs) | VG vs GDScript |
|----------|-------------:|------------------:|---------:|---------------:|
| FilledRects ×2500 | 1,078 | **160** | 110 | **6.7× faster** |
| OutlineRects ×2500 | 1,467 | **554** | 371 | **2.6× faster** |
| Lines ×2000 | 1,142 | **276** | 105 | **4.1× faster** |
| Circles ×1500 | 3,226 | **2,552** | 2,288 | **1.3× faster** |
| Sprites ×2000 | 862 | **321** | 81 | **2.7× faster** |
| Polylines ×800 | 1,582 | **881** | 682 | **1.8× faster** |
| Mixed ×2500 | 4,966 | **2,632** | 2,343 | **1.9× faster** |
| VectorCanvasUniformRects ×2500 | 1,038 | **191** | 189 | **5.4× faster** |
| MovingFilledRects ×500 (avg/frame) | 144 | **25** | 25 | **5.8× faster** |

**TL;DR:** VG beats GDScript on every published compute and draw test. C++ still wins some tight numeric loops and raw draw dispatch; VG wins high-level ops, fused grid `_Draw`, and mixed draw batches. CI runs `scripts/benchmark_regression_check.sh` on every push to catch regressions before they ship.

### 🤖 AI correctness — does the thesis hold up?

Speed alone doesn't prove the thesis. The table below reports first-attempt parse/compile outcomes for the fixed 25-prompt benchmark set, using the listed model and language checkers. It measures those generated samples only; parse success is not a measure of runtime correctness or a guarantee about other prompts or models. See the [benchmark report](bench/ai_correctness/REPORT.md) for methods and raw results.

Three recorded runs:

| Model               | VG    | GDScript | Python | C#  | TypeScript | N  |
|---------------------|------:|---------:|-------:|----:|-----------:|---:|
| Claude Sonnet 4.6   | **100%** | 96%   | 100%   | 80% | —          | 25 |
| Claude Sonnet 4.5   | **100%** | 100%  | 100%   | —   | 92%        | 25 |
| qwen2.5-coder:7b (local) | **100%** | 68% | 100% | —  | 84%        | 25 |

Three things to notice:

1. The VG checker accepted all 25 outputs in each of these recorded runs; this is a result for the benchmark set, not a general success rate.
2. The report records 24/25 for GDScript and 20/25 for C# in the Sonnet 4.6 run.
3. Results vary by model and language. The benchmark does not establish that VG is generally more correct or that its syntax caused the differences.

The harness, prompts, raw model outputs, and per-attempt JSON are all in
[`bench/ai_correctness/`](bench/ai_correctness/REPORT.md) — re-run on your
own model with `python bench/ai_correctness/scripts/run_bench.py`.

> **VisualGasic is not a VB6 implementation.** It supports selected VB-style syntax and built-ins, but VB6 projects are not automatically compatible; porting requires adapting code and UI to Godot. See the [migration guide](docs/guides/MIGRATION_GUIDE.md) and [VB6 import policy](docs/guides/IMPORTING_VB6.md).

## 🚀 **Key Features**

### **Godot project workflow**
- Attach `.vg` scripts to Godot nodes and author `.tscn` scenes in Godot's editor.
- Use imported textures and other Godot resources, scene-tree nodes, physics bodies, animations, and signals.
- Keep GDScript, C#, and VisualGasic scripts in the same project where that fits your workflow.
- The legacy VG Form Designer and standalone shell are experimental Alpha; they are optional.

### **Language and runtime**
- VB-style declarations and explicit blocks (`Dim`, `Sub`, `If ... End If`), with partial VB6 syntax compatibility.
- Arrays, dictionaries, classes, lambdas, common built-ins, and structured error handling; consult the language reference and known issues for per-feature limits.
- Statement-form `Await` is supported in ordinary procedures, but it does not return a task result and some advanced contexts remain incomplete.
- C++ GDExtension with a bytecode VM and optional JIT paths; see the benchmark document for measured workloads and platform limits.

### **Editor integration**
- Godot Script / 2D / 3D editor integration, VG panels, code completion, debugger, Immediate Window, and Vibe Code assistant.
- VB-style handler-name auto-wiring is an option alongside ordinary Godot signal connections.
- Legacy Form Designer, VG Profiler, and other experimental panels are opt-in and have separate limitations.

### **VB6-Style Visual Gasic IDE**

![Form Designer](docs/screenshots/ide_form_designer.png)

*Form Designer: Toolbox (40+ controls) · WYSIWYG Canvas · Properties Panel · Project Explorer · Alignment Toolbar · Live Preview*

![Code Editor with Bottom Panel](docs/screenshots/ide_bottom_panel.png)

*Code Editor: Procedure navigation · Command Help panel · Multi-caret editing · Ctrl+Click Go To Definition · Tabbed bottom panel (Immediate, Output, Errors)*

![Code Editor](docs/screenshots/ide_code_editor.png)

*Code view: Left panel with Command Help & Index Map · Syntax-highlighted editor · Draggable split with bottom panel*

### **Immediate Window & Debugging**

![Immediate Window](docs/screenshots/ide_immediate_window.png)

*Interactive REPL: Execute expressions live · Inspect variables · Remote debugging · Data breakpoints*

### **Command Help & IDE Tools**

![Command Help](docs/screenshots/ide_command_help.png)

*Command Help panel: VB6-style keyword reference · Index Map for quick lookup · Cream-themed classic look*

### **Editor and scripting examples**

![Narcea menu form with End and ChangeScene](docs/screenshots/beta6_narcea_menu_form_end_command.png)

*Example of a menu scene that changes to a separate game scene. This is one project structure; Godot scenes and assets can also be authored directly in the editor.*

![AI Provider API Keys](docs/screenshots/beta6_narcea_ai_provider_keys.png)

*Configure Gemini, OpenAI, Claude, DeepSeek, and other Narcea providers from the IDE. Keys are stored locally in Godot Editor Settings, not in the project. [Custom AI providers](docs/manual/CUSTOM_AI_PROVIDERS.md) support user-defined OpenAI-compatible, Anthropic-compatible and Ollama endpoints with manually entered model IDs.*

### **Custom Theme Editor**

![Theme Editor](docs/screenshots/theme_picker_editor.png)

*8 built-in themes + Custom Theme Editor with 38 adjustable colors and live preview*

### **Game UI Controls**

![Game UI Controls](docs/screenshots/game_ui_controls.png)

*7 Tier 1 animated controls: DialogPanel · InventoryGrid · StatBar · HUDCounter · CooldownButton · NotificationToast · GameMenu*

### **Game Development**
- **Entity Component System** - High-performance ECS with archetype optimization
- **Godot Integration** - Native scene tree synchronization and node management
- **Godot Singleton Access** - All 37 engine singletons (Engine, OS, Time, Input, DisplayServer, AudioServer, etc.)
- **Godot Enum Constants** - `ClassName.CONSTANT_NAME` for all class enums with keyword-safe resolution
- **Built-in Components** - Transform, Velocity, Render, and custom component support

### **3D Game Development**
- **Asset Import** - One-click `.glb`/`.gltf`/`.obj`/`.fbx` model import from the 3D editor toolbar
- **3D Properties Inspector** - Edit position, rotation, scale, materials (color/metallic/roughness), lights, cameras, and physics bodies directly in the VB6-style Properties panel
- **Input Map Editor** - Visual dialog for configuring keyboard, mouse, and gamepad bindings with live key capture
- **Environment Presets** - One-click lighting setups: Outdoor Day, Outdoor Night, Indoor, Space — with sky, ambient light, tonemap, and post-processing
- **Animation Timeline** - Create animations, insert keyframes, control playback, and import animations from `.glb` model files
- **Make EXE** - One-click game export from File → Make EXE with auto-generated export presets

### **System-Level Programming**
- **System Info** - Hostname, CPU, RAM, disk, OS, uptime, environment, locale via `VGSystem`
- **OS Signals** - SIGINT/SIGTERM/SIGHUP/atexit handling via `VGSignalHandler`
- **File Permissions** - chmod, chown, symlinks, file locking, VB6 GetAttr/SetAttr via `VGFilePermissions`
- **Raw Memory** - Peek/Poke byte-level buffers, CopyMemory, HexDump, FFI pointers via `VGMemoryBuffer`
- **IPC** - Named pipes, UNIX domain sockets, shared memory via `VGIPC`
- **Real Threading** - Task.Run/Parallel For/Parallel Section backed by real `std::thread`
- **Android Bridge** - JNI device info, permissions, intents, toast, vibrate via `VGAndroidBridge`

## 📁 **Project Structure**

```
VisualGasic/
├── src/                          # Core implementation
│   ├── visual_gasic_*.cpp/.h    # Language core, parser, AST
│   ├── visual_gasic_repl.*      # Interactive REPL system
│   ├── visual_gasic_gpu.*       # GPU computing and SIMD
│   ├── visual_gasic_lsp.*       # Language server protocol
│   ├── visual_gasic_debugger.*  # Advanced debugging tools
│   ├── visual_gasic_linter.*    # Static analysis & warnings
│   ├── visual_gasic_optimizer.* # Bytecode peephole optimizer
│   ├── visual_gasic_package.*   # Package management
│   ├── visual_gasic_recordset.* # Database Controls (VGRecordset)
│   ├── visual_gasic_jit_tier3.* # JIT Tier 3 call graph compilation
│   └── visual_gasic_ecs.*       # Entity component system
│   ├── visual_gasic_system.*    # System info (hostname, CPU, RAM, OS)
│   ├── visual_gasic_signal_handler.* # OS signal handling
│   ├── visual_gasic_file_permissions.* # chmod, chown, symlinks, locking
│   ├── visual_gasic_memory_buffer.*   # Raw Peek/Poke byte buffers
│   ├── visual_gasic_ipc.*       # Named pipes, sockets, shared memory
│   └── visual_gasic_android_bridge.*  # JNI Android bridge
├── docs/                        # Comprehensive documentation
│   ├── reference/              # API and syntax references
│   ├── guides/                 # Getting started and tutorials
│   └── development/            # Implementation status and TODOs
├── engine_lab/                  # Benchmarks, fuzz, engine harness (symlink: demo/)
├── samples/                     # Games, apps, showcases, feature demos
│   ├── games/                   # Playable game ports (Brotato, Asteroids, …)
│   ├── apps/                    # Utility apps (TwinPane, UI tools, …)
│   ├── showcases/               # Beta showcase, Narcea movie demo, …
│   ├── demos/                   # Small feature demos by topic (symlink: demos/)
│   └── internal/                # Narcea test harness, AGCK tests
├── projects/                    # Compatibility symlinks → samples/*
├── tests/                       # Test suite
├── godot-cpp/                   # Godot C++ bindings (submodule)
└── addons/visual_gasic/         # Godot plugin files
```

## ⚡ **Quick Start**

### **Prerequisites**
- **Godot 4.6.1+** — the bootstrap installer downloads this for you. Manual users: get it from [godotengine.org](https://godotengine.org).

### **Installation**

> 🚧 **Installer status (v5.8.2-beta.4):** Linux AppImage, Windows `.exe`, and an unsigned macOS setup ZIP are on the [release](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.4). A notarized macOS `.dmg` is still not shipped.

**🐧 Linux — one-shot bootstrap (recommended):**

```bash
git clone https://github.com/xgreenrx-star/VisualGasic.git
cd VisualGasic
./scripts/bootstrap_install.sh
```

Downloads Godot 4.6.1, installs the addon globally, drops a `~/.local/bin/visualgasic` launcher and a desktop entry. Run `visualgasic` (or click the menu entry) and you land directly in the VG IDE — no Godot project picker, no plugin toggling.

**📦 From the GitHub release (all platforms):**

Download the installer for your platform from [v5.8.2-beta.4](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.4), or — if you already have Godot 4.6.1+ — install from the **Asset Library** or download the [Asset Library zip](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.4/VisualGasic_AssetLibrary_v5.8.2-beta.4.zip) and copy `addons/visual_gasic/` into your project. Release notes: [v5.8.2-beta.4](RELEASE_NOTES_v5.8.2-beta.4.md).

**From Godot Asset Library:**
1. Open your Godot project
2. Go to **AssetLib** tab → Search **"VisualGasic"**
3. Click **Download** → **Install**
4. Enable the plugin: **Project → Project Settings → Plugins → VisualGasic ✓**

**Using the `vg` CLI (Linux / macOS / Windows terminal users):**
```bash
# Install (one time)
curl -sSL https://raw.githubusercontent.com/xgreenrx-star/VisualGasic/main/install.sh | bash

# Create a new project with VG pre-installed
vg new MyGame
cd MyGame && godot .
```
The `vg` CLI stores the addon globally so you never need to copy it manually. See `vg help` for all commands.

**From the VG IDE (inside Godot):**
1. In an existing VG project, go to **File → New Project...**
2. Enter a name and pick a folder
3. A new VG-ready project is created and opened

**Build from Source** (for contributors):
```bash
git clone --recurse-submodules https://github.com/xgreenrx-star/VisualGasic.git
cd VisualGasic
scons platform=linux target=editor -j$(nproc)   # or platform=windows / platform=macos
```
See [INSTALLATION.md](docs/guides/INSTALLATION.md) for full build instructions.

## 🎯 **Usage Examples**

### **Basic VisualGasic Script**
```vb
' hello_world.vg
Sub Main()
    Print "Hello, VisualGasic World!"
    
    ' Advanced type system
    Dim numbers As List(Of Integer) = {1, 2, 3, 4, 5}
    
    ' Pattern matching
    Select Match numbers.Count
        Case 0
            Print "Empty list"
        Case Is Integer n When n > 3
            Print "List has " & n & " items"
        Case Else
            Print "Small list"
    End Select
End Sub
```

### **Async/Await Multitasking**
```vb
Async Function LoadDataAsync() As Task(Of String)
    Await Task.Delay(1000)  ' Simulate network delay
    Return "Data loaded!"
End Function

Sub Main()
    Dim result As String = Await LoadDataAsync()
    Print result
End Sub
```

### **GPU Computing**
```vb
Sub PerformVectorMath()
    Dim gpu As New VGGpu
    gpu.Initialize

    Dim a = Array(1.0, 2.0, 3.0, 4.0)
    Dim b = Array(2.0, 3.0, 4.0, 5.0)
    
    ' GPU-accelerated vector operations (CPU fallback)
    Dim sum = gpu.VectorAdd(a, b)       ' {3, 5, 7, 9}
    Dim dot = gpu.DotProduct(a, b)      ' 40
    Dim avg = gpu.VectorAverage(a)      ' 2.5
    Print "Sum: " & str(sum) & " Dot: " & str(dot)
End Sub
```

### **CLI**
```bash
vg help
vg new MyGame
vg install
vg pkg install PackageName
```

The CLI command list is available with `vg help`; package publishing and a `vg repl` command are not part of this CLI.

## 🎮 **Demo Projects (Included in Release)**

The repository includes game and application samples. Their setup and run requirements are documented per project; the Godot-authored platformer is a direct example of the standard scene-and-assets workflow:

| Demo | Type | Description |
|------|------|-------------|
| Pong | 2D Game | Classic 2-player Pong with AI paddle |
| Pong Advanced | 2D Game | Enhanced Pong with particles and power-ups |
| Snake | 2D Game | Classic Snake with score tracking |
| Space Shooter | 2D Game | Scrolling shooter with enemies and explosions |
| Galactic Defender | 2D Game | Tower defense with 13 classes, 3-level inheritance |
| Calculator | UI App | VB6-style calculator with full keyboard support |
| Todo App | UI App | CRUD todo list with file persistence |
| Piano | Audio | Playable piano keyboard with tone generation |
| Screensaver | Graphics | Animated bouncing shapes screensaver |
| Screen Space Shaders | Graphics | 11 full-screen 2D shader effects (whirl, blur, CRT, etc.) |
| Sky Shaders | Graphics | Volumetric clouds + Rayleigh/Mie sky (3D) |
| High Scores | Data | File I/O with DATA/READ statements |
| Parallel Demo | Threading | Async/Await and Parallel For demonstration |

See [samples/demos/](samples/demos/) for source code (legacy symlink: [demos/](demos/)).

## 📖 **Documentation**

> 📚 **[Documentation Hub](docs/DOCS.md)** — Topic-based guide to key docs and references.

### **Core Documentation**
- [**Built-in Functions Reference**](docs/reference/BUILTIN_FUNCTIONS_REFERENCE.md) - Built-in functions and statements
- [**VB6 Features**](docs/reference/VB6_FEATURES_IMPLEMENTATION.md) - VB6 compatibility reference
- [**Godot Functions**](docs/reference/GODOT_FUNCTIONS_REFERENCE.md) - Godot integration API

### **Getting Started Guides**
- [**Getting Started**](docs/guides/GET_STARTED.md) - Quick start guide
- [**Importing VB6 Projects**](docs/guides/IMPORTING_VB6.md) - Migration from Visual Basic 6
- [**Installation Guide**](docs/guides/INSTALLATION.md) - Detailed setup instructions

### **Advanced Topics**
- [**System Integration**](docs/SYSTEM_INTEGRATION.md) - FFI, ODBC, Crypto, XML, ZIP, IPC, Signals, Memory, Android
- [**Language Reference**](docs/VisualGasic_Language_Reference.md) - Complete syntax and API reference
- [**Advanced Features**](docs/ADVANCED_FEATURES.md) - Type system, GPU computing, ECS, pattern matching
- [**Advanced Features Manual**](docs/ADVANCED_FEATURES_MANUAL.md) - Detailed walkthroughs with examples

### **Developer Resources**
- [**Keywords Reference**](docs/manual/keywords.md) - Complete syntax reference
- [**IDE Integration**](docs/manual/ide_tools.md) - LSP and development tools
- [**Performance Guide**](docs/manual/performance.md) - Benchmarks and optimization
- [**Contributing Guide**](CONTRIBUTING.md) - How to contribute to VisualGasic

## 🛠️ **Development Architecture**

### **Core Components**
- **Language Core** (`visual_gasic_script.cpp`, `visual_gasic_language.cpp`) - Base language implementation
- **Parser & AST** (`visual_gasic_parser.cpp`, `visual_gasic_ast.h`) - Syntax analysis and tree generation  
- **Runtime** (`visual_gasic_instance.cpp`) - Execution engine with multitasking support
- **Advanced Features** - Modular systems for GPU, ECS, debugging, LSP, and package management

### **Extension Points**
- **Built-in Functions** - Extensible function library via `visual_gasic_builtins.cpp`
- **Type System** - Generic types, optional types, and union types
- **Component System** - Custom ECS components and systems
- **GPU Kernels** - Custom compute shaders and SIMD operations

### **Performance Features**
- **Archetype-based ECS** - Memory-efficient entity storage
- **GPU Computing** - Automatic fallback to CPU when needed
- **JIT Compilation** - Runtime optimization for hot code paths
- **Bytecode Optimizer** - peephole optimization and computed-goto dispatch; performance depends on workload (see published benchmark results)
- **Memory Profiling** - Built-in leak detection and analysis

## 🧪 **Testing & Bytecode Regression**
### ClassDB Fuzzer — 2421 Tests, 0 Failures

The automated ClassDB fuzzer generates and runs **2421 tests** across 210 `.vg` files covering:
- Class instantiation (854 Godot classes)
- Property get/set, enum constants
- Zero-arg method calls, setter methods
- Inheritance chain verification, With blocks
- TypeOf/Is operators, singleton method calls
- VG language features (For Each, error handling, string/vector ops)

```bash
python3 tools/classdb_fuzzer.py --run   # Generate + run all 2421 tests
```

### Regression Test Suite
Run the test suite via the standard build harness:

```bash
./run_test_suite.sh                    # Full regression test suite
./run_test_suite.sh --vg-only          # VG-only bytecode tests
```

When testing name resolution, check both the default runtime and `VG_FORCE_AST=1`. A declared name such as `Dim ok As String` must take precedence over the bare Godot enum constant `OK`, including when the bytecode compiler folds a larger expression. See [the engine enum shadowing regression](test_proj/test_suite/test_engine_enum_shadowing.vg).

The CI pipeline captures deterministic bytecode dumps for release and debug builds, compares against established baselines, and alerts on unexpected opcode changes. All regression data is tracked in [tests/](tests/) and [CHANGELOG.md](CHANGELOG.md).

## 🤝 **Contributing**

VisualGasic welcomes contributions! Please see our [Contributing Guide](CONTRIBUTING.md) for:
- Development setup and coding standards
- Testing requirements and procedures
- Documentation guidelines
- Pull request process

## 💬 **Community**

- **Facebook**: [Visual Gasic on Facebook](https://www.facebook.com/profile.php?id=61590509923862)
- **GitHub Discussions**: Questions, ideas, and general conversation
- **GitHub Issues**: Bug reports and feature requests

## 📊 **Project Status**

**Current Version**: `v5.8.2-beta.4` (Current Public Beta)

> See [CHANGELOG.md](CHANGELOG.md) and the [v5.8.2-beta.4 release notes](RELEASE_NOTES_v5.8.2-beta.4.md) for the latest changes.

**Feature status:** VisualGasic is beta software. Support varies by language construct, editor tool, and platform; it is not complete VB6 compatibility or a promise that every Godot API is covered. Check [KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md), [ROADMAP.md](ROADMAP.md), and the current [release notes](RELEASE_NOTES_v5.8.2-beta.4.md) for scope and known limitations.

> **Note:** See [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) for the current list
> of confirmed engine bugs and workarounds.

### 🚧 Coming Soon

See [ROADMAP.md](ROADMAP.md) for the full development roadmap:
- **Stable Release (v6.0)** — see [ROADMAP.md](ROADMAP.md) for current goals; the current public beta is `v5.8.2-beta.4`.
- **macOS installer** — the current release provides an unsigned universal setup ZIP, not a notarized `.dmg`.
- **Web export** — check the platform support and known-issues docs before relying on a particular export target.

## 📄 **License**

This project is licensed under the GNU General Public License v3.0 - see the [LICENSE](LICENSE) file for details.

## 🌟 **Acknowledgments**

- **Godot Engine** - For providing the excellent GDExtension API
- **Visual Basic Community** - For inspiration and feedback
- **Contributors** - Everyone who has helped make VisualGasic better

---

**VisualGasic** - Where Visual Basic meets modern programming! 🚀

## Immediate Window

VisualGasic includes an **Immediate Window** for interactive code execution during development. Execute expressions, test functions, and debug code in real-time without running your full program.

### Quick Start

1. Open Godot Editor
2. Click **Immediate** tab at bottom panel
3. Type expressions and press Enter

### Example Usage

```
> 2 + 2
4

> Dim x As Integer = 42
✓ x = 42

> x * 2
84

> Print "Hello World"
Hello World
```

### Remote Debugging

Connect to running game instances and debug live:
- **Auto-connect** when single instance is running
- **Live refresh** toggle for real-time variable updates
- **Edit values remotely** by double-clicking in Variables tab

### Refactoring Tools

Press **Ctrl+R** on any variable in the script editor:
- **Rename in Current Scope** - Within the current Sub/Function
- **Rename in Entire Script** - All occurrences in the file
- **Rename Everywhere** - Across all .vg files in the project

### Commands

- `:help` - Show available commands
- `:clear` - Clear output
- `:vars` - List variables
- `:history` - Command history
- `:eval [expr]` - Evaluate expression in paused debug context
- `:wp add [var]` - Add data breakpoint (break when variable changes)
- `:wp remove [var]` - Remove data breakpoint
- `:wp` - List active data breakpoints

See [Immediate Window Documentation](docs/IMMEDIATE_WINDOW.md) for commands, scope, and examples.
