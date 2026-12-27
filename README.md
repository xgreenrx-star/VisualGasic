# VisualGasic — Game systems and tools on Godot, with a power layer GDScript doesn't ship.

[![CI](https://github.com/xgreenrx-star/VisualGasic/actions/workflows/ci.yml/badge.svg)](https://github.com/xgreenrx-star/VisualGasic/actions/workflows/ci.yml)
[![Version](https://img.shields.io/badge/version-5.8.2--beta.1-blue.svg)](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.1)
[![License](https://img.shields.io/badge/license-GPL--3.0-green.svg)](LICENSE)
[![Godot](https://img.shields.io/badge/Godot-4.6.1_baseline-purple.svg)](docs/compatibility/GODOT_4_7_2.md)

> **Keep GDScript for engine glue. Use Visual Gasic for game rules, UI-heavy flows, and in-editor tools** — with features GDScript doesn’t ship, JIT-backed performance, and **Vibe Code** (Narcea + your choice of model).
>
> Plain `Sub` / `If` / `Dim` control flow; VB6-*compatible* where porting helps. C++ GDExtension with Godot 4.6.1 as the tested cross-platform baseline.

**Storefront positioning:** [docs/POSITIONING.md](docs/POSITIONING.md)

**Tested engine scope:** Godot **4.6.1** is the cross-platform CI baseline; Godot **4.7.2** has additional Linux compatibility evidence. All **80 corpus examples** passed on both engines in default and forced-AST modes. The 15 previously quarantined sample projects have been restored and passed bounded startup checks, not full gameplay certification. Remaining editor/audio shutdown and historical crash investigations are described in the [compatibility report](docs/compatibility/GODOT_4_7_2.md). Other Godot versions are not certified by these checks.

**v6 release readiness:** [Release gates and evidence requirements](docs/release/RELEASE_PROCESS.md#v6-release-gates) distinguish automated checks from manual platform, installation, upgrade and export sign-off.

## 🧭 The thesis (audit + AI — optional deep read)

In 2026, working programmers spend more time **reviewing AI-generated code** than writing original code from scratch. The bottleneck has moved from authoring to **auditing**. Almost no language in mainstream use was designed for auditing.

**BASIC was.** It is the only mainstream syntax family ever explicitly engineered for code-reading at a glance. Verbose blocks (`End Sub`, `End If`, `End Class`) are harder to mis-nest. Explicit type annotations (`Dim x As Integer`) carry more signal per token than `let x = 0`. There are no operator overloads, no implicit constructors, no hidden destructors. **What you see is what runs.**

It also turns out that LLMs *write* this kind of language with fewer bugs than they write Python or C++. Verbose, redundant syntax is easier for the model to get right at every closing token. So the AI era delivers a double win: **humans audit BASIC faster, and AI writes BASIC more correctly.** Those compound.

The historical reason BASIC lost the popularity contest was tooling, not language — and we have solved tooling. Older compute microbenchmarks and canvas draw rows are in [Performance](#-performance) below. They are not a claim that every game is faster than GDScript. A full Backlight City build measured in October 2026 still used about **2.7×** the instructions of the GDScript port, down from about 5× earlier that month.

### The next decade — and why BASIC wins it

The trajectory of the next ten years is already visible. Three things are happening at once:

1. **Authoring cost collapses to zero.** A junior model in 2026 emits more code per dollar than a senior engineer wrote in a year. By 2030 the marginal cost of a draft is rounding error. Whatever's still scarce, it isn't typing.
2. **Auditing cost holds, then rises.** Models hallucinate APIs, smuggle in subtle off-by-ones, and confidently produce plausible-but-wrong code. The harder the model works to look right, the harder it gets to spot when it's wrong. Review time per line stays roughly constant; review pressure per project goes up.
3. **Liability shifts to the human reviewer.** Every regulated industry — finance, medicine, aviation, public sector — already requires a named human to sign off on shipped code. That human's job is auditing, not authoring. Their effective hourly rate is set by how fast they can verify a unit of AI output.

In that world, the value of a programming language is dominated by a single metric: **time-to-confidence per line of unfamiliar AI-generated code.** Every property a 1995 language designer optimized for — terseness, cleverness, expressiveness, "fits in a tweet" — is now actively hostile to that metric.

**Four properties make a language good for the auditor, and BASIC has all four:**

1. **Block boundaries are spelled out.** `If ... End If`, `For ... Next i`, `Sub Foo() ... End Sub`. Closing tokens name themselves. There are no silent indent changes that flip an entire block's meaning — which, when the AI emits a stray space, is the bug you spend an afternoon finding.
2. **Types are declared at point of use.** `Dim playerHealth As Single = 100.0`. No scrolling to find out what something is. The auditor has the answer in their eye line.
3. **Semantics are local.** No metaclasses. No decorators that rewrite the function below them. No `__getattr__` that turns `obj.foo` into a network call. What you read is what runs.
4. **There is one obvious way.** No list comprehension *and* `map()` *and* generator expression *and* loop. One construct per concept. Verbose. Unmissable.

Modern mainstream languages have explicitly rejected every one of those properties — for good reasons, when the writer was a human. Those reasons are gone.

### Why VisualGasic, specifically

BASIC the syntax family is the right answer; **VisualGasic is a serious 2026 implementation of it.** The defects of historical BASIC dialects were tooling defects, not language defects, and they have been fixed:

- **Performance.** Bytecode VM + optimizer + grid-loop fusion for hot `_Draw` paths. Older published rows are in the tables below. A full city build measured in October 2026 was still about 2.7× GDScript's instruction count. Regression gate: `scripts/benchmark_regression_check.sh`.
- **Type safety.** `Dim ... As ...` is enforced, not decorative. Generics, optionals, unions, and a strict mode are first-class. The auditor sees a type and knows the runtime will hold the line.
- **A real IDE.** VB6-style Form Designer + Code Editor + Debugger + Profiler + Object Browser + Immediate Window, plus a Vibe Code panel that runs locally against Ollama or against frontier models with your own key.
- **A real ecosystem.** A package manager (`vg pkg`), a plugin SDK with capability-based routing, a multi-module import system, ECS, GPU, FFI, and a 14-demo gallery in the box.
- **Receipts, not promises.** Every claim above is backed by a benchmark or a test in this repo. The AI-correctness numbers (next section down) are reproducible from `bench/ai_correctness/` on your own model in fifteen minutes.

**Examples for major features are in the [corpus](corpus/README.md):** [Hello World](corpus/01_basics/01_hello_world.vg) · [Classes & Inheritance](corpus/06_classes/01_class_basics.vg) · [State Machines](corpus/09_state_machines/01_traffic_light.vg) · [Godot Integration](corpus/10_godot_integration/01_event_handler_button.vg). The corpus is **80 examples**: the original 58, including the 14 previously failing fixtures, plus 22 commented lessons. This is not exhaustive command coverage; see the corpus guide for gaps.

If the next decade really is auditor-bound, then the language that wins is the one that minimizes time-to-confidence per line. That language already exists, and it has had its tooling problem solved. **It's this one.**

➡ **Read the full argument: [Why the AI Era Needs BASIC Again](docs/manifesto.md)**

## 🗺️ Where we're headed

VG is a public beta. Current release: **v5.8.2-beta.1** ([notes](RELEASE_NOTES_v5.8.2-beta.1.md)) — `GoTo` out of `Try` or `Catch` runs `Finally`, array parameters stay in the signature, and integer-array stores match the AST interpreter. It includes 5.8.1-beta.1 ([notes](RELEASE_NOTES_v5.8.1-beta.1.md)) and 5.8.0-beta.1 ([notes](RELEASE_NOTES_v5.8.0-beta.1.md)). Visual demo: [`samples/apps/vg_speed_race/`](samples/apps/vg_speed_race/). Replace the whole addon when upgrading. Releases remain occasional; stable v6.0 is still the goal for early 2027. Bug reports and feature requests are welcome.

The language, JIT compiler, and debugger work. The Form Designer is experimental Alpha, not the default editor. Here is the explicit priority list:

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
- **QB/classic speed** — faster 32-bit draw, LINE/PAINT fidelity
- **Interface / Implements** · IDE step-into polish · vector `BuildDepthMesh`

**Previous (5.5.0-beta3):** QB ABC showcase · Elite Wire Slice · classic pixel canvas ([notes](RELEASE_NOTES_v5.5.0-beta3.md))

**Previous (5.5.0-beta2):** Narcea Live Debug Capture · `samples/` layout · Brotato3D · gameplay benchmark rows ([details](BENCHMARK_PUBLISHED_RESULTS.md))

**Carried forward:**
- **12/12 compute + 9/9 draw** — Tier A release gate still faster than GDScript
- **Buffer type**, **Let** block scope, Narcea Tier A/B (5.4.x)
- **VG Beta Showcase** — `samples/showcases/vg_beta_showcase/` · [YouTube](https://youtu.be/FUw8zgbn_tU)

**Shipping next:**
- **20 proven working examples** — every file in the repo compiles and runs correctly, no exceptions
- **UI Forms** (experimental) — WYSIWYG form editing in Godot's 2D viewport; floating control picker → ghost placement → single-click to place → double-click to auto-wire and insert a VG event stub; all handlers live in `Form1.vg` like VB6; ships behind the `vg/enable_experimental_plugins` project setting
- **Code Navigator upgrade** — extend the existing Object/Event dropdown bar to surface every script on every node in the open scene; select a node, the right dropdown fills with its procedures; no scene-tree hunting
- **AI Transport Compaction** — reversible codec that reduces AI prompt/response token usage 15–60% at the provider boundary; source files unchanged
- **Installer polish** — if install fails, nobody sees the rest

**Deferred (post-MVP):**
Form Designer extraction to a standalone plugin, full IDE plugin architecture refactor, VG3D, Working Nodes expansion. The Form Designer stays in place behind an Experimental Plugins toggle until UI Forms reaches parity.

> 🚀 **v5.8.2-beta.1 — Public beta** (on the road to **VG6** stable). [Downloads and installers](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.1) · [Release notes](RELEASE_NOTES_v5.8.2-beta.1.md) · [Ash Meridian Part 1](samples/games/ash_meridian_part1/README.md) · [Crystal Caverns](samples/showcases/crystal_caverns/README.md) · [Changelog](CHANGELOG.md) · 📚 [Documentation Hub](docs/DOCS.md). Back up projects before upgrading; known limitations remain documented.
>
> 📚 **Docs from the main page:** every guide, reference, and tutorial is one click away from [`docs/DOCS.md`](docs/DOCS.md). Quick jumps: [Getting Started](docs/guides/GET_STARTED.md) · [Installation](docs/guides/INSTALLATION.md) · [Language Reference](docs/VisualGasic_Language_Reference.md) · [Built-in Functions](docs/reference/BUILTIN_FUNCTIONS_REFERENCE.md) · [Custom Controls](docs/guides/CUSTOM_CONTROLS.md) · [Plugin SDK](addons/visual_gasic/PLUGIN_SDK.md).

## Support VisualGasic

VisualGasic is an actively developed independent open-source project. Funding directly increases the amount of time available for compiler work, IDE integration, documentation, examples, and release hardening.

- [GitHub Sponsors](https://github.com/sponsors/xgreenrx-star)
- [Patreon](https://patreon.com/visualgasic)

If the project matters to you, support helps move v6.0 forward faster. Current funding is used to offset the real cost of sustained development time, AI tooling, testing, and release work. More support options can be added later as they go live.

## 📥 Download & install

**Latest engine build:** [v5.8.2-beta.1](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.1) — installers, offline bundles, and the Asset Library zip (Godot 4.6.1+). Correctness bug-fix beta. Replace the whole addon when upgrading.

| Platform | Installer | Notes |
| --- | --- | --- |
| 🐧 **Linux (x86_64)** | [VisualGasic-Installer-v5.8.2-beta.1-x86_64.AppImage](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic-Installer-v5.8.2-beta.1-x86_64.AppImage) | `chmod +x` and run. Or use the [Linux bootstrap script](scripts/bootstrap_install.sh) below. |
| 🪟 **Windows (x64)** | [VisualGasic-Installer-v5.8.2-beta.1-x86_64.exe](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic-Installer-v5.8.2-beta.1-x86_64.exe) | Double-click to install. Win11 SmartScreen → *More info* → *Run anyway* (unsigned). |
| 🍏 **macOS (Intel & Apple Silicon)** | [VisualGasic-Installer-v5.8.2-beta.1-macos-universal.zip](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic-Installer-v5.8.2-beta.1-macos-universal.zip) | Unsigned launcher, not a notarized `.dmg`. Control-click and choose Open. Python 3 is required. |
| 🔧 **Manual (BYO Godot)** | [**Asset Library zip v5.8.2-beta.1**](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic_AssetLibrary_v5.8.2-beta.1.zip) | Install Godot 4.6.1+, unzip into `addons/visual_gasic/`. |
| 🌐 **Offline bundle** (Godot included) | [linux](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic-Installer-Offline-v5.8.2-beta.1-linux-x86_64.zip) · [windows](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic-Installer-Offline-v5.8.2-beta.1-windows-x86_64.zip) · [macOS](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic-Installer-Offline-v5.8.2-beta.1-macos-universal.zip) | No internet needed during install. |

**Linux one-shot bootstrap (alternative to AppImage):**

```bash
git clone https://github.com/xgreenrx-star/VisualGasic.git
cd VisualGasic && ./scripts/bootstrap_install.sh
```

**Detailed setup, troubleshooting, and uninstall:** [`docs/guides/INSTALLATION.md`](docs/guides/INSTALLATION.md). **All previous releases:** [GitHub Releases](https://github.com/xgreenrx-star/VisualGasic/releases).

## ⚡ What VisualGasic actually is

- **🎮 Game systems on Godot.** AGCK, Working Nodes, demos — flagship proof is shipped games and tools, not syntax nostalgia.
- **⚙️ Power layer.** Try/Catch, overloading, packages, ECS, system HTTP — [inventory vs GDScript](docs/guides/VG_ADVANTAGES_OVER_GDSCRIPT.md).
- **📝 Plain control flow.** Explicit blocks and handler names for logic you can test; strong fit for **vibe coding** without claiming “easiest language” for every newcomer.
- **🤖 Vibe Code in the IDE.** Narcea, Ollama/cloud providers, voice mode, Explain-Last-Error, Cursor handoff — accelerator, not the product headline.
- **🎮 A real game maker.** 8 AGCK templates, 14 playable demos in the box, full 3D pipeline, sprite/animation/audio editors, one-click Make EXE. Or describe a game in plain English and let AGCK generate a runnable VG project from a template.
- **🚀 Native-class speed.** Bytecode VM with loop fusion and native draw opcodes. **12/12 compute** and **9/9 canvas `_draw` benchmarks faster than GDScript** (Aug 2026). Full tables: [BENCHMARK_PUBLISHED_RESULTS.md](BENCHMARK_PUBLISHED_RESULTS.md).
- **🧰 The IDE you actually want.** Code Editor + Immediate Window + Object Browser + Debugger + Profiler, all docked, all themed. Plus a plugin SDK with a process-wide signal bus and capability-based editor routing. Form Designer exists but has known bugs — the **UI Forms** replacement (2D viewport-based WYSIWYG) is in active development.
- **📥 One-shot installers for Linux & Windows.** AppImage on Linux, signed-style `.exe` on Windows — both bundle Godot 4.6.1 and land you directly in the VG IDE. macOS `.dmg` is the last platform still in progress and needs a tester. See the [Download & install](#-download--install) section above.
- **🚪 VG Welcome launcher.** `./vg-ide` (Linux/macOS) and `.\vg-ide.ps1` (Windows) skip Godot's Project Manager and open a VG-branded picker with thumbnails, tag filtering, and an "Ask Narcea to Make a Project" entry that scaffolds a project from a chat prompt. `--last` / `-Last` jumps straight into the most-recent project. From inside the IDE, **File → Exit to VG Welcome** rounds back to the picker.
- **🆓 Free & open source.** GPL-3.0. Real source, no opaque blobs — even AGCK's output is plain `.vg` files you can edit, audit, and version-control.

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

Speed alone doesn't prove the thesis. The claim is that **VG syntax is easier
for an AI to get right on the first try**, because verbose closing tokens
(`End Sub`, `End If`) and explicit type annotations leave the model fewer
ways to silently mis-nest or mis-type a block. To test that, we built a
language-agnostic harness: same prompts, same model, same temperature, four
languages, measure first-attempt parse-success.

Three runs across two models:

| Model               | VG    | GDScript | Python | C#  | TypeScript | N  |
|---------------------|------:|---------:|-------:|----:|-----------:|---:|
| Claude Sonnet 4.6   | **100%** | 96%   | 100%   | 80% | —          | 25 |
| Claude Sonnet 4.5   | **100%** | 100%  | 100%   | —   | 92%        | 25 |
| qwen2.5-coder:7b (local) | **100%** | 68% | 100% | —  | 84%        | 25 |

Three things to notice:

1. **VG is the only language that never fails**, across all models tested.
   Python matched it on Sonnet but that is cherry-picked; the 7B local model
   drops 32 points on GDScript but none on VG.
2. **C# fails 20% of the time on Sonnet 4.6.** The errors are structural:
   the model mixed class bodies and top-level statements (CS8803), or
   assumed Windows Forms availability. These are Godot-context failures —
   exactly the scenario VG is designed for.
3. **The smaller the model, the larger VG's relative advantage.** Terse,
   indent-sensitive syntaxes punish weaker models. Verbose block-bounded
   syntaxes don't.

The harness, prompts, raw model outputs, and per-attempt JSON are all in
[`bench/ai_correctness/`](bench/ai_correctness/REPORT.md) — re-run on your
own model with `python bench/ai_correctness/scripts/run_bench.py`.

> **VisualGasic is not a VB6 clone.** It draws inspiration from VB6's approachable syntax and ease of learning, while introducing modern features that go well beyond what VB6 ever offered. VG is VB6-*compatible* where it makes sense — you can port VB6 projects and feel at home immediately — but the language is designed to look forwards, not backwards.

## 🚀 **Key Features**

### **Event-Driven Programming** *(Unique to VisualGasic)*
- **Automatic event binding** — Name a Sub `btnSave_Click()` and it's wired automatically. No manual `connect()` calls.
- **Timer events** — `Sub tmrSpawn_Timer()` fires automatically. No signal boilerplate.
- **Godot signal integration** — `Sub Player_AreaEntered(area)` just works by naming convention.
- **Visual Gasic IDE events** — Double-click any control → event handler Sub is created and connected.
- No other Godot language offers this workflow. GDScript, C++, and C# all require explicit signal wiring.

### **Core Language**
- **Clean, Familiar Syntax** — Inspired by VB6's simplicity; VB6-compatible where it counts, modern where it matters
- **Classes & Objects** - `Class...End Class`, `New`, `Property Get/Let/Set`, `Class_Initialize`
- **Class Inheritance** - `Inherits`, `MyBase`, `MustOverride`, `Overrides`, multi-level chains
- **Lambda Expressions** - `Lambda`, `Fn`, `Function`, `Sub` with optional `=>` arrow
- **Block Lambdas** - Multi-statement `Function(x) ... Return ... End Function`
- **Functional Programming** - `Map`, `Filter`, `Reduce`, `Any`, `All`, `Find`
- **Null Safety** - `??` null-coalescing and `?.` optional access
- **Erase Statement** - Clear/reset arrays with `Erase arr`
- **ReDim Preserve** - Resize arrays while keeping existing data
- **Try/Catch/Finally** - Structured exception handling
- **Select Case** - Multi-value, range, and comparison matching
- **For Each** - Collection iteration for arrays and dictionaries
- **Advanced Type System** - Generics, optional types, union types, type inference
- **Pattern Matching** - VB.NET-style Select Match with destructuring
- **Multitasking** - Native async/await, parallel processing, task coordination

### **High-Performance Computing**
- **GPU Acceleration** - SIMD vector operations and compute shaders
- **Parallel Processing** - Automatic GPU/CPU fallback for optimal performance
- **Memory Optimization** - Efficient memory management and leak detection
- **JIT Compilation** - 5-tier JIT stack (Tier 0 interpreter → 0.5 loop → 1 AST → 2 function body x86-64 → 3 call graph) with function inlining

### **Professional Development Tools**
- **IntelliSense** - Code completion with 80+ functions, 62+ VB6 property completions, snippets, and Godot types
- **Interactive REPL** - Live coding with variable inspection and session management
- **Language Server Protocol** - Intelligent IDE integration with completion and diagnostics
- **Advanced Debugger** - Conditional breakpoint expressions, Stop statement, call stack, watch window, time-travel debugging
- **Code Editor** - Multi-caret editing, line manipulation (move/duplicate/delete/join/sort), Ctrl+Click Go To Definition, Go to Matching Block, Surround With refactoring, expand/shrink selection, code minimap, code regions, word wrap toggle, show whitespace, highlight current line, smooth scrolling, line length guideline, drag & drop text, overtype mode
- **Code Linting** - Static analysis with 10 issue codes (VG001-VG010)
- **Snippet Manager** - 40+ built-in snippets with custom snippet support
- **Theme Support** - 8 built-in themes with full IDE chrome theming + Custom Theme Editor
- **Visual Gasic IDE** — Code editor, debugger, profiler, immediate window, object browser, and form tooling. Note: the Form Designer C++ control has known bugs and is being replaced by **UI Forms** (new WYSIWYG plugin in active development — see [Where we're headed](#%EF%B8%8F-where-were-headed)).
- **Full Property Wiring** - 62+ VB6 runtime property aliases with O(1) StringName HashMap dispatch, including Font, Colors, Border sub-resources, and `_Change` event firing on programmatic SET
- **Game UI Controls** - 7 Tier 1 animated controls: DialogPanel, InventoryGrid, StatBar, HUDCounter, CooldownButton, NotificationToast, GameMenu
- **IDE bottom strip (VG Panels)** — Immediate Window (REPL), Output (Debug.Print + lifecycle), **Errors** (compile diagnostics for `.vg` in Godot Script or VG Code Editor). System log: use Godot’s **Output** dock (System Console tab removed in v6).
- **Database Controls** - VGRecordset (ADODB.Recordset API), Data/DBGrid/DBCombo toolbox controls, SQL queries at design time
- **Package Manager** - `vg pkg` CLI, `vg.json` manifests, GitHub-backed registry; drop packages into `vg_packages/` (GUI Package Browser panel mothballed unless experimental IDE)
- **Multi-Module Compilation** - Cross-file `Import` with project-wide symbol tables and circular import detection
- **Visual Form Debugger (experimental)** - Controls Inspector at breakpoints — legacy IDE only (`vg/enable_experimental_plugins`); **Profiler** same flag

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

### **Beta7 — Bracket Indexing & CI Regression Gate**

![Narcea menu form with End and ChangeScene](docs/screenshots/beta6_narcea_menu_form_end_command.png)

*Narcea-generated hybrid project: Exit button calls `End`, Start loads a game scene via `ChangeScene` — both verified in the Beta7 reference gate.*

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

> 🚧 **Installer status (v5.8.2-beta.1):** Linux AppImage, Windows `.exe`, and an unsigned macOS setup ZIP are on the [release](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.1). A notarized macOS `.dmg` is still not shipped.

**🐧 Linux — one-shot bootstrap (recommended):**

```bash
git clone https://github.com/xgreenrx-star/VisualGasic.git
cd VisualGasic
./scripts/bootstrap_install.sh
```

Downloads Godot 4.6.1, installs the addon globally, drops a `~/.local/bin/visualgasic` launcher and a desktop entry. Run `visualgasic` (or click the menu entry) and you land directly in the VG IDE — no Godot project picker, no plugin toggling.

**📦 From the GitHub release (all platforms):**

Download the installer for your platform from [v5.8.2-beta.1](https://github.com/xgreenrx-star/VisualGasic/releases/tag/v5.8.2-beta.1), or — if you already have Godot 4.6.1+ — install from the **Asset Library** or download the [Asset Library zip](https://github.com/xgreenrx-star/VisualGasic/releases/download/v5.8.2-beta.1/VisualGasic_AssetLibrary_v5.8.2-beta.1.zip) and copy `addons/visual_gasic/` into your project. Release notes: [v5.8.2-beta.1](RELEASE_NOTES_v5.8.2-beta.1.md).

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

### **Interactive Development**
```bash
# Start REPL for live coding
vg repl

# Package management
vg pkg install MathLibrary@^2.1.0
vg pkg publish MyAwesomeLib

# Advanced debugging
vg debug --time-travel MyProject.vg
```

## 🎮 **Demo Projects (Included in Release)**

VisualGasic ships with **13 playable demo projects** — open any of them in Godot and hit F5:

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

> 📚 **[Documentation Hub](docs/DOCS.md)** — Master index linking to every doc file with descriptions.

### **Core Documentation**
- [**Built-in Functions Reference**](docs/reference/BUILTIN_FUNCTIONS_REFERENCE.md) - Complete API documentation (108 functions)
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
- **Bytecode Optimizer** - 9-pass peephole optimizer with computed-goto threaded dispatch (~20% faster VM)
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

**Current Version**: `v5.8.2-beta.1` (Current Public Beta)

> See [CHANGELOG.md](CHANGELOG.md) and the [v5.8.2-beta.1 release notes](RELEASE_NOTES_v5.8.2-beta.1.md) for the latest changes.

**Completion Status**:
- ✅ **Core Language** - 95% (VB6 compatibility — see [Known Issues](docs/KNOWN_ISSUES.md) for edge cases)
- ✅ **Advanced Types** - 100% (Generics, optionals, unions)
- ⚠️ **Multitasking** - Experimental (Task.RunAsync works; Parallel For/Task.Run bytecode not yet compiled)
- ✅ **GPU Computing** - 100% (19 methods: vector math, reduction, element-wise ops; CPU fallback)
- ✅ **System Integration** - 100% (FFI, ODBC, Crypto, XML, ZIP, Tasks, Packages)
- ✅ **System Programming** - 100% (VGSystem, Signals, Permissions, Memory, IPC, Android Bridge)
- ✅ **Development Tools** - 100% (REPL, LSP, debugger, linter, snippet browser, theme picker)
- ✅ **Bytecode Optimizer** - 100% (9-pass peephole optimizer)
- ✅ **ECS Integration** - 100% (18 methods: entities, Dictionary components, queries, serialization)
- ✅ **Visual Gasic IDE** - 100% (C++ WYSIWYG editor, 40+ controls, VB6 properties, live preview)
- ✅ **3D Game Development** - 100% (Asset import, 3D properties inspector, input mapping, environment presets, animation editor, Make EXE export)
- ✅ **Form Templates** - 100% (23 templates: VB6, Game, Platform, Custom)
- ✅ **Game Demos** - 100% (14 demos: Pong, Snake, Space Shooter, Galactic Defender, Calculator, Piano, and more)
- ✅ **Documentation** - 100% (Comprehensive guides and references)
- ✅ **Performance** - 12/12 compute + 9/9 draw benchmarks faster than GDScript (Aug 2026) — CI regression gate
- ✅ **Database Controls** - 100% (VGRecordset, Data/DBGrid/DBCombo, 13 tests pass)
- ✅ **Package Manager** - 100% (vg pkg CLI, vg.json, GitHub registry, GUI browser, 11 tests pass)
- ✅ **JIT Compilation** - 100% (5-tier stack: Tier 0→0.5→1→2→3, call graph compilation, 10 tests pass)
- ✅ **Multi-Module** - 100% (Cross-file Import, project-wide symbols, circular import detection)
- ✅ **macOS Universal** - 100% (x86_64 + arm64 fat binary, CI workflow)
- ✅ **Cross-Platform Installer** - 100% (install.sh, install.ps1, install.py, vg CLI)
- ✅ **Pre-Built Binaries** - 100% (Linux x86_64, Windows x86_64, macOS Universal)
- ✅ **IDE Project Creation** - 100% (File → New Project from within VG IDE)

> **Note:** See [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) for a complete list
> of confirmed engine bugs and workarounds.

### 🚧 Coming Soon

See [ROADMAP.md](ROADMAP.md) for the full development roadmap:
- **Stable Release (v6.0)** — still the goal for early 2027. The current public beta is `v5.8.2-beta.1`.
- **macOS `.dmg` graphical installer** — an unsigned universal setup ZIP ships with beta.4; a notarized `.dmg` does not
- **Asset Library** — the listing exists; each beta still needs its own moderator update
- **WebAssembly Validation** - Verify HTML5 export compatibility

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

See [Immediate Window Documentation](docs/IMMEDIATE_WINDOW.md) for complete guide.
