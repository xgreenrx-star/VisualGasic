# Why VisualGasic — Advantages Over GDScript

*A comprehensive reference for Godot developers evaluating VisualGasic.*

Current public beta: 5.8.2-Beta3

---

## Overview

VisualGasic and GDScript are both scripting languages for Godot Engine. GDScript is built into the engine; VisualGasic is a GDExtension that adds VB6-style syntax, runtime modules, and editor integrations.

This document summarizes feature areas where VisualGasic adds VB6-style syntax or bundled tooling. It is not a claim that GDScript cannot implement every feature. GDScript already provides static typing, lambdas, typed arrays, `match`, `await`, `Callable`, signals with arguments, and array methods such as `map()`, `filter()`, `reduce()`, `any()`, and `all()`.

**Related reading**: [Competitive Advantages](../COMPETITIVE_ADVANTAGES.md) lists the current VG/GDScript feature status and distinguishes shipped behavior from roadmap items.

---

## Table of Contents

0. [Feature Positioning](#0-feature-positioning)
1. [Visual Form Designer (VB6-Style IDE)](#1-visual-form-designer)
2. [Automatic Event Wiring](#2-automatic-event-wiring)
3. [Performance & JIT Compilation](#3-performance--jit-compilation)
4. [GPU Computing & SIMD](#4-gpu-computing--simd)
5. [System-Level Programming](#5-system-level-programming)
6. [Real Threading & Parallelism](#6-real-threading--parallelism)
7. [Entity Component System (ECS)](#7-entity-component-system)
8. [Language Syntax Unique to VG](#8-language-syntax-unique-to-vg)
9. [Advanced Type System](#9-advanced-type-system)
10. [Functional Programming](#10-functional-programming)
11. [Interactive REPL](#11-interactive-repl)
12. [Package Manager](#12-package-manager)
13. [COM-Style Objects & VB6 Globals](#13-com-style-objects--vb6-globals)
14. [Professional Development Tools](#14-professional-development-tools)
15. [System Integration Modules](#15-system-integration-modules)
16. [Reactive Programming (Whenever Blocks)](#16-reactive-programming)
17. [String Interpolation & Null Safety](#17-string-interpolation--null-safety)
18. [VB6 Compatibility & Migration](#18-vb6-compatibility--migration)
19. [Bit Manipulation Functions](#19-bit-manipulation-functions)
20. [Real-Time Audio Synthesis (SoundGen)](#20-real-time-audio-synthesis-soundgen)
21. [Summary Scorecard](#21-summary-scorecard)
22. [What VG Deliberately Did NOT Ship](#22-what-vg-deliberately-did-not-ship)

---

## 0. Feature Positioning

GDScript and VisualGasic target different authoring styles. GDScript is integrated directly with Godot and has typed syntax, lambdas, `match`, `await`, `Callable`, signals, and typed arrays. VisualGasic adds VB6-style syntax and dedicated runtime/IDE conveniences through a GDExtension and bytecode VM.

| Feature area | GDScript | VG status |
|---------|----------|-----------|
| **Try/Catch/Finally** | No language exception syntax; Godot APIs commonly use return values/statuses | Implemented for VG code; known edge cases are tracked in [KNOWN_ISSUES.md](../KNOWN_ISSUES.md) |
| **Method overloading** | No equivalent VB-style overload syntax | Implemented by arity-based dispatch |
| **Abstract classes / interfaces** | Duck typing and virtual `_init`/method patterns | `MustOverride`/`MustInherit` are planned, not yet a verified shipped release feature |
| **Namespaces** | Scene/script organization through paths and `class_name`; no VG-style namespace syntax | Roadmap item; not a verified shipped release feature |
| **Generics for custom types** | Typed arrays and typed variables are supported | Generic collection syntax exists and has a passing `test_generics.vg` fixture; broader function/class generics should not be presented as fully shipped |
| **Set / Tuple collections** | Standard arrays/dictionaries can implement set-like or tuple-like behavior | Roadmap items; not yet verified as shipped |

See [Competitive Advantages](../COMPETITIVE_ADVANTAGES.md) for the status-oriented comparison and [KNOWN_ISSUES.md](../KNOWN_ISSUES.md) for release limitations.

---

## 1. Visual Form Designer

**GDScript equivalent: Godot's native 2D scene editor and Inspector.**

The legacy standalone/WinForms-style VG form designer is an **experimental Alpha** and is mothballed unless `vg/enable_experimental_plugins = true`; it is not the active primary IDE direction. For production authoring, use Godot's native 2D scene workflow plus VG's `.vg` scripts. The experimental implementation includes:

| Feature | Description |
|---------|-------------|
| **Drag-and-Drop Canvas** | Place controls visually — click Toolbox, click canvas, done |
| **40+ Control Toolbox** | Standard (Button, Label, TextBox, ListBox, ComboBox, Timer), Extended (ProgressBar, Slider, SpinBox, RichText, TreeView, TabStrip), 2D Game (Sprite, CharacterBody, Area, Camera), 3D Game (MeshInstance, RigidBody3D, Camera3D, Lights), Optional (StatusBar, Toolbar, Calendar, DatePicker, ListView), Game UI (DialogPanel, InventoryGrid, StatBar, HUDCounter, CooldownButton, NotificationToast, GameMenu) |
| **Properties Panel** | 70+ VB6→Godot property translations (BackColor, ForeColor, FontName, FontSize, BorderStyle, Alignment, Locked, TabIndex, etc.) with Font/Color/Border sub-resource generation |
| **Live Preview** | Property changes appear instantly on the design canvas |
| **23 Form Templates** | VB6 Classic (Blank, Dialog, MDI, Splash), Game Forms (HUD, Inventory, Pause Menu), Platform-specific, Login, Custom |
| **7 Game UI Controls** | Animated Tier 1 controls with built-in Tween effects, Godot theme integration, and 30+ prototype properties each |
| **Custom Theme Editor** | 38 adjustable color pickers with live preview across 8 built-in IDE chrome themes |
| **Alignment Toolbar** | Align Left/Right/Top/Bottom, Center Horizontal/Vertical, Same Width/Height, Distribute Horizontally/Vertically |
| **Snap-to-Grid** | Configurable grid snapping for precise control placement |
| **Resize Handles** | Drag form edges and corners to resize, status bar shows dimensions |
| **Components Dialog** | VB6-style optional component manager; load custom `.tscn` prototypes |
| **Menu Editor** | Visual menu bar designer |
| **Object Browser** | Tools → Object Browser for Godot class hierarchy exploration |

Godot provides the normal visual scene/Inspector workflow for GDScript and VG alike. VG's legacy form designer is a separate, opt-in experimental UI; VG projects can also build controls in code or create Godot `.tscn` scenes and edit them in the standard 2D editor.

**Example workflow** (VG IDE):
1. Click **Button** in Toolbox
2. Click canvas to place it
3. Set **(Name)** = `btnSave`, **Caption** = `Save`
4. Double-click → event handler `Sub btnSave_Click()` is created and wired

**Equivalent in GDScript** (manual):
1. Switch to 2D editor
2. Add a Button node to the scene tree
3. Set its `text` property in the Inspector
4. Switch to Script editor
5. Write `$btnSave.pressed.connect(_on_btn_save_pressed)`
6. Write the `func _on_btn_save_pressed():` handler

---

## 2. Automatic Event Wiring

**GDScript equivalent: Godot's scene-Inspector signal connections or explicit `signal.connect()` calls.**

VisualGasic wires events by **naming convention** — no boilerplate:

| VG Feature | How It Works |
|-----------|-------------|
| **Control events** | Name a Sub `btnSave_Click()` and it connects to the `pressed` signal of the node named `btnSave` automatically |
| **Timer events** | `Sub tmrSpawn_Timer()` fires when the timer named `tmrSpawn` times out — no `connect()` needed |
| **Godot signals** | `Sub Player_AreaEntered(area)` connects to the `area_entered` signal of the `Player` node by naming convention |
| **WithEvents keyword** | `Dim WithEvents obj As SomeClass` — when you `Set obj = instance`, all matching `Sub obj_EventName()` handlers are wired automatically |
| **RaiseEvent** | `RaiseEvent MyEvent(args)` fires custom events to all WithEvents subscribers via `emit_signal` |
| **IDE double-click** | Double-click any control on the form canvas → handler Sub is created and wired instantly |

```vb
' VG — just name the Sub, it's wired automatically
Sub btnSave_Click()
    SaveDocument
End Sub

Sub tmrAutoSave_Timer()
    AutoSave
End Sub

Sub Player_AreaEntered(area)
    If TypeOf area Is Coin Then CollectCoin area
End Sub
```

```gdscript
# GDScript — scene-editor or explicit connections
func _ready():
    $btnSave.pressed.connect(_on_btn_save_pressed)
    $tmrAutoSave.timeout.connect(_on_tmr_auto_save_timeout)
    $Player.area_entered.connect(_on_player_area_entered)

func _on_btn_save_pressed():
    save_document()

func _on_tmr_auto_save_timeout():
    auto_save()

func _on_player_area_entered(area):
    if area is Coin:
        collect_coin(area)
```

Where the naming convention is used and a matching control/handler exists, VG can reduce explicit connection code. Signals may still be wired directly with `Connect`, and Godot can wire signals from the scene editor.

---

## 3. Performance & JIT Compilation

**GDScript equivalent: A compiled engine-integrated bytecode VM.**

VisualGasic also compiles scripts to bytecode and has VG-specific optimization and execution paths:

| VG Feature | Description | GDScript |
|-----------|-------------|----------|
| **Specialized bytecode opcodes** | Instruction set includes specialized dictionary and array operations | Engine-integrated bytecode VM |
| **Peephole/bytecode passes** | Constant folding, dead code elimination, jump threading, identity operations, and debug stripping | Not exposed by the VG-style optimizer API |
| **Native JIT (Tier 2/3)** | x86-64 native code generation for supported hot paths | No public VG-compatible JIT tier |
| **Loop fusion** | Recognizes patterns and may fuse supported loops into specialized operations | Application code remains in GDScript bytecode |
| **VGFastStringDict** | String-key dictionary implementation with fast lookup paths | Uses Godot `Dictionary` |
| **Escape analysis** | Sole-ownership dictionary tracking used on supported paths | Handled by the GDScript/engine runtime |

### Benchmark Results

**Compute:** Visual Gasic beats GDScript on **all 12 published compute microbenchmarks** (Aug 2026: **1.8×–139×**), including FunctionCall (~60×). See [performance.md](../manual/performance.md) and [BENCHMARK_PUBLISHED_RESULTS.md](../../BENCHMARK_PUBLISHED_RESULTS.md).

**Canvas draw:** Visual Gasic beats GDScript on **all 9 `_draw` workloads** (Aug 2026 grid-loop fusion: **1.3×–6.7×**).

| Benchmark | GDScript | Visual Gasic | Speedup | vs C++ |
|-----------|----------|-------------|---------|--------|
| Arithmetic | 3,756 µs | 27 µs | **139×** | C++ faster (tight loop) |
| FunctionCall | 8,448 µs | 140 µs | **60×** | — |
| StringConcat | 7,257 µs | 140 µs | **52×** | C++ faster in this snapshot |
| FilledRects (draw) | 1,078 µs | 160 µs | **6.7×** | C++ faster in this snapshot |
| VectorCanvas (draw) | 1,038 µs | 191 µs | **5.4×** | Near C++ |
| Mixed draw | 4,966 µs | 2,632 µs | **1.9×** | C++ faster in this snapshot |

**Bottom line:** VG runs **1.8×–139×** faster than GDScript on compute microbenchmarks and **1.3×–6.7×** on canvas draw workloads — **12/12 + 9/9** on the published suite. C++ wins some tight numeric loops; VG wins high-level ops, fused `_Draw` grids, and mixed draw batches.

*Legacy table (Feb 2026 pre-draw-fusion):*

---

## 4. GPU Computing & SIMD

**GDScript equivalent: GDScript can use Godot's `RenderingDevice`/compute-shader APIs. VG provides `VGGpu` wrappers and optional CPU fallback.**

VisualGasic provides a `VGGpu` class with 19 bound methods for GPU-accelerated vector math:

```vb
' VG — GPU-accelerated vector operations
Dim result() As Single
result = VGGpu.VectorAdd(arrayA, arrayB)
Dim dot As Single = VGGpu.DotProduct(vecA, vecB)
Dim normalized() As Single = VGGpu.Normalize(vec)
Dim avg As Single = VGGpu.Average(data)
Dim clamped() As Single = VGGpu.Clamp(data, 0.0, 1.0)
```

| Method | Description |
|--------|-------------|
| VectorAdd / VectorSub / VectorMul / VectorDiv | Element-wise operations |
| DotProduct | Dot product of two vectors |
| Length / Normalize / Scale | Vector utilities |
| Sum / Min / Max / Average | Reduction operations |
| Abs / Clamp / Lerp | Per-element math |

Operations use VG's GPU/CPU implementation paths and return an implementation result; the source includes an automatic CPU fallback for unsupported or headless environments. The repository does not publish an independent 10–100× GPU benchmark.

---

## 5. System-Level Programming

**GDScript equivalent: Godot exposes OS/process, file, crypto, networking, and native APIs directly; VG adds a bundled BASIC-style wrapper surface.**

VisualGasic provides 7 dedicated system modules:

| Module | Capabilities | GDScript? |
|--------|-------------|-----------|
| **VGSystem** | Hostname, CPU name/count/architecture, RAM total/free/used, disk space, OS details, uptime, locale, timezone | ❌ |
| **VGSignalHandler** | Handle SIGINT, SIGTERM, SIGHUP, SIGUSR1/2, atexit; Windows `SetConsoleCtrlHandler` | ❌ |
| **VGFilePermissions** | chmod, chown, symlinks, hard links, file locking (flock/LockFileEx), VB6 GetAttr/SetAttr | ❌ |
| **VGMemoryBuffer** | Peek/Poke byte-level read/write (Int8–Int64, Float, Double, String), CopyMemory, HexDump, raw FFI pointer interop | ❌ |
| **VGIPC** | Named pipes (mkfifo/CreateNamedPipe), UNIX domain sockets, shared memory (shm_open/mmap) | ❌ |
| **VGAndroidBridge** | JNI: device info, permissions, intents, toast, vibrate, battery, storage | ❌ |
| **Native FFI** | `Declare Function ... Lib "..." Alias "..."` — call arbitrary C functions via dlopen + libffi | ❌ |

```vb
' VG — system-level programming
Print VGSystem.Hostname          ' "devbox"
Print VGSystem.CPUName           ' "AMD Ryzen 9 7950X"
Print VGSystem.TotalRAM          ' 67108864 (bytes)

VGSignalHandler.OnSigInt(AddressOf HandleCtrlC)

VGFilePermissions.Chmod "/tmp/data.txt", &o644

Dim buf As New VGMemoryBuffer(1024)
buf.PokeInt32 0, 42
Print buf.PeekInt32(0)          ' 42

Declare Function strlen Lib "libc.so.6" (ByVal s As String) As Long
Print strlen("Hello")           ' 5
```

---

## 6. Real Threading & Parallelism

**GDScript equivalent: `Thread` and `WorkerThreadPool` APIs require application-managed task setup. VG adds VB-style `Parallel For`, `Parallel Section`, and task wrappers.**

| VG Feature | Description | GDScript |
|-----------|-------------|----------|
| **Task.Run** | Run a Callable on a real `std::thread` with per-thread scope cloning | `Thread` / `WorkerThreadPool` APIs require application setup |
| **Parallel For** | Auto-partitioned loop across `hardware_concurrency()` cores; serial fallback for ≤4 iterations | ❌ |
| **Parallel Section** | Atomic work-stealing pattern for heterogeneous tasks | ❌ |
| **VGTask** | RunAsync, RunDelayed, Cancel, WaitForResult, Progress tracking | ❌ |
| **VGTaskRunner** | RunAllLimited — bounded concurrent task execution | ❌ |

```vb
' VG — parallel processing
Parallel For i = 0 To 999999
    ProcessChunk(i)
Next

Dim task = Task.Run(Lambda() = ExpensiveCalculation())
' ...do other work...
Dim result = task.WaitForResult()
```

```gdscript
# GDScript — manual threading
var thread = Thread.new()
thread.start(_expensive_calculation)
# ...do other work...
var result = thread.wait_to_finish()
# No parallel-for. You'd need to manually partition and manage N threads.
```

---

## 7. Entity Component System

**GDScript equivalent: No built-in ECS API; Godot projects implement ECS patterns with scripts, dictionaries, or third-party frameworks.**

VisualGasic's `VGEcs` class provides 18 methods for high-performance ECS:

```vb
Dim ecs As New VGEcs

' Create entities with components
Dim player = ecs.CreateEntity()
ecs.AddComponent player, "Position", {"x": 100, "y": 200}
ecs.AddComponent player, "Health", {"current": 100, "max": 100}
ecs.AddComponent player, "Velocity", {"dx": 0, "dy": 0}

' Query entities
Dim movers = ecs.Query(Array("Position", "Velocity"))
For Each entity In movers
    Dim pos = ecs.GetComponent(entity, "Position")
    Dim vel = ecs.GetComponent(entity, "Velocity")
    pos.x = pos.x + vel.dx
    pos.y = pos.y + vel.dy
Next

' Serialize/deserialize for save games
Dim saveData = ecs.Serialize()
ecs.Deserialize(saveData)
```

This is useful for games with thousands of entities (bullet-hell, RTS, simulation) where the scene-tree model becomes a bottleneck.

---

## 8. Language Syntax Unique to VG

GDScript's `match` statement, `for i in range()` loops, and static type hints cover common needs. VisualGasic adds VB-style alternatives and additional syntax:

### Control Flow

| VG Feature | Example | GDScript? |
|-----------|---------|-----------|
| **Select Case with ranges** | `Case 1 To 10` | ❌ (`match` has no ranges) |
| **Select Case multi-value** | `Case 1, 3, 5, 7` | ❌ |
| **Select Case comparisons** | `Case Is > 100` | ❌ |
| **Select Match with guards** | `Case Is String s When Len(s) > 5` | GDScript `match` also supports typed bindings and `when` guard clauses; VG uses VB-style case syntax |
| **With...End With** | `With obj : .X = 1 : .Y = 2 : End With` | ❌ |
| **GoTo / GoSub / Return** | `GoTo ErrorHandler` / `GoSub InitData` | ❌ |
| **On Error Resume Next** | `On Error Resume Next` — skip errors | ❌ |
| **On Error GoTo** | `On Error GoTo Handler` — structured recovery | ❌ |
| **Resume / Resume Next** | Continue after error at same line or next line | ❌ |
| **On n GoTo / GoSub** | `On index GoTo Label1, Label2, Label3` — computed branch | ❌ |
| **Try / Catch / Finally** | `Try ... Catch ex As NetworkException ... Finally ... End Try` — VG structured exception syntax | GDScript has no equivalent language exception syntax; Godot APIs use statuses/error values |

### Data & Memory

| VG Feature | Example | GDScript? |
|-----------|---------|-----------|
| **ReDim Preserve** | `ReDim Preserve arr(newSize)` — resize keeping data | Arrays support `resize()`; Godot retains elements while VG uses VB-style syntax |
| **Erase** | `Erase arr` — reset array to empty/default | `Array.clear()` / resize to zero provides the same operation |
| **Data / Read / Restore** | Embedded data tables with labeled sections and typed reads | No identical VG-style mechanism |
| **Static local variables** | `Static count As Integer` — persists across calls | GDScript supports static class variables, not this procedure-local form |
| **Using...End Using** | `Using f = Open("file") ... End Using` — intended auto-cleanup syntax | **Not currently parsed**; use explicit `Close` or `Try/Finally` as listed in [KNOWN_ISSUES.md](../KNOWN_ISSUES.md) |
| **Swap** | `Swap a, b` — swap two variables | Manual tuple-style assignment or temp variable |

### Parameters & Operators

| VG Feature | Example | GDScript? |
|-----------|---------|-----------|
| **ByRef parameters** | `Sub Increment(ByRef x As Integer)` — pass primitives by reference | ❌ |
| **Optional + IsMissing** | `Sub Log(Optional msg)` / `If IsMissing(msg) Then` | ⚠️ (default args only) |
| **Bit-shift operators** | `x << 3` / `x >> 2` | GDScript supports `<<` and `>>` |
| **Extended compound assignments** | `And=`, `Or=`, `Xor=`, `Mod=`, `\=`, `^=`, `<<=`, `>>=` | GDScript supports operators such as `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`, and `>>=`; its spelling differs |

### Code Organization

| VG Feature | Example | GDScript? |
|-----------|---------|-----------|
| **Module...End Module** | Code organization blocks | ❌ |
| **Implements** | `Implements ISerializable` — interface verification | ❌ |
| **Friend visibility** | Module-level visibility between project files | ❌ |
| **Import** | `Import "utils.vg"` — pull in definitions from another file | ⚠️ (`preload` loads scripts but different mechanism) |
| **ClassName** | `ClassName MyPlayer` — register a global class name | ✅ (`class_name`) |

---

## 9. Advanced Type System

**GDScript equivalent: Static type hints, typed arrays, `_init(...)` constructors, `enum`, and `class_name`.**

| VG Feature | Example | GDScript? |
|-----------|---------|-----------|
| **Generic collections** | `Collection(Of T)` has typed element storage; a passing fixture is present | GDScript supports typed arrays such as `Array[int]` and typed custom-object arrays |
| **Generic constraints** | `Where T Implements IComparable` syntax is present in parser examples | GDScript has typed parameters but no VG constraint syntax |
| **Optional types** | `Dim name As String?` with `.HasValue` / `.Value` syntax | No equivalent optional-type wrapper syntax |
| **Union types** | `Dim value As Integer \| String \| Boolean` syntax | GDScript uses `Variant` and runtime/type checks rather than VG union declarations |
| **`<Flags>` Enum** | Bitfield enums with `HasFlag()` and `ToString()` decomposition | GDScript enums can represent values but have no identical Flags API |
| **Enum methods** | `.Parse()`, `.Values()`, `.ToString()`, compile-time dot access | GDScript enums are dictionaries/constants, with no identical method surface |
| **Method overloading** | Same name, different parameter counts — arity-based dispatch | No equivalent overload syntax |
| **Parameterized constructors** | `Dim b = New Bullet(speed, angle, damage)` | GDScript supports constructor arguments through `_init(...)` |

```vb
' VG — generics
Function Max(Of T)(a As T, b As T) As T
    If a > b Then Max = a Else Max = b
End Function

Print Max(Of Integer)(10, 20)   ' 20
Print Max(Of String)("A", "Z")  ' Z

' VG — union types
Dim result As Integer | String
result = 42
result = "hello"   ' both valid

' VG — optional types
Dim name As String?
If name.HasValue Then Print name.Value
```

---

## 10. Functional Programming

**GDScript equivalent: Lambdas and `Callable` are available; Godot 4.7 also provides Array methods such as `map()`, `filter()`, `reduce()`, `any()`, `all()`, and `find()`.**

| VG Feature | Example | GDScript 4.6/4.7 |
|-----------|---------|-----------|
| **Map** | `Map(arr, Fn(x) x * 2)` | `Array.map(Callable)` |
| **Filter** | `Filter(arr, Fn(x) x > 10)` | `Array.filter(Callable)` |
| **Reduce** | `Reduce(arr, Fn(a, b) a + b, 0)` | `Array.reduce(Callable, initial)` |
| **Any** | `Any(arr, Fn(x) x > 100)` | `Array.any(Callable)` |
| **All** | `All(arr, Fn(x) x > 0)` | `Array.all(Callable)` |
| **Find** | `Find(arr, Fn(x) x.name = "Player")` | `Array.find(...)` / `find_custom(Callable)` depending on Godot version |
| **VB-style lambda/block forms** | `Fn`, `Lambda`, `Function`, `Sub` forms | GDScript uses `func`/lambda syntax |
| **Block lambdas** | Multi-statement `Function(x) ... Return ... End Function` | GDScript supports multiline lambdas |
| **StringBuilder** | `.Append()`, `.ToString()`, `.Replace()`, `.Insert()` | Godot `String` APIs are used directly; no VG string-builder wrapper |

```vb
' VG — functional pipeline
Dim scores() = Array(85, 92, 67, 45, 98, 73, 88)
Dim topScores = Filter(scores, Fn(s) s >= 80)
Dim doubled = Map(topScores, Fn(s) s * 2)
Dim total = Reduce(doubled, Fn(a, b) a + b, 0)
Print total   ' (85+92+98+88)*2 = 726
```

```gdscript
# GDScript — Callable-based Array methods
var scores = [85, 92, 67, 45, 98, 73, 88]
var top_scores = scores.filter(func(s): return s >= 80)
var doubled = top_scores.map(func(s): return s * 2)
var total = doubled.reduce(func(acc, s): return acc + s, 0)
print(total)
```

---

## 11. Interactive REPL

**GDScript equivalent: The debugger expression evaluator is primarily available while paused; VG adds an editor-side Immediate Window workflow.**

VisualGasic provides an interactive Read-Eval-Print Loop:

| Feature | Description |
|---------|-------------|
| **Immediate Window** | In-editor bottom panel — type VG expressions, see instant results |
| **Variable inspection** | `:vars` lists all variables with types and values |
| **Session save/load** | Persist REPL state across editor restarts |
| **Data breakpoints** | `:wp add health` — break when a variable changes |
| **Remote debugging** | Connect to a running game instance, evaluate expressions live |
| **Refactoring** | Ctrl+R rename in scope / script / project-wide |

GDScript's closest equivalent is the expression evaluator in Godot's debugger, which only works when paused at a breakpoint and cannot define variables or persist state.

---

## 12. Package Manager

**GDScript equivalent: Godot's Asset Library and package/plugin mechanisms differ; GDScript has no VG-style project manifest/package CLI.**

| VG Feature | Description |
|-----------|-------------|
| **InstallPackage** | Install packages from registries |
| **search_packages** | Search available packages by keyword |
| **publish_package** | Publish your own packages |
| **Semantic versioning** | `^1.0.0`, `~1.2.0`, `>=2.0.0` constraints |
| **vgpkg.json** | Project manifest with `add_dependency` |
| **AddRegistry** | Add custom package registries |

```vb
' VG — package management
VGPackage.InstallPackage "json-utils", "^2.0.0"
VGPackage.InstallPackage "math-extra", "~1.5.0"

Dim results = VGPackage.SearchPackages("physics")
For Each pkg In results
    Print pkg.name & " v" & pkg.version
Next
```

---

## 13. COM-Style Objects & VB6 Globals

**GDScript equivalent: No identical VB6 global object model or COM/ProgID wrapper.**

VisualGasic emulates VB6's global object model and COM-style programming:

### Global Objects

| Object | Properties/Methods |
|--------|-------------------|
| **App** | Path, EXEName, Title, Major, Minor, Revision |
| **Screen** | Width, Height, TwipsPerPixelX/Y |
| **Err** | Number, Description, Source, Clear, Raise |
| **Printer** | Print, EndDoc, NewPage, Circle, Line, PaintPicture, PSet |

### COM and ProgID

| Feature | Description |
|---------|-------------|
| **CreateObject()** | `CreateObject("VBScript.RegExp")` — ProgID-based object creation |
| **VGRegEx** | VBScript.RegExp emulation: Test, Execute, Replace |
| **VGHttpRequest** | MSXML2.XMLHTTP emulation: Open, Send, responseText, Status |
| **VGCollection** | 1-based ordered collection with string keys |
| **Real COM (Windows)** | `CreateObject("Excel.Application")` via CoCreateInstance/IDispatch |

```vb
' VG — VB6-style global objects
Print App.Path                  ' Project directory
Print App.Title                 ' Application name
Print Screen.Width              ' Display width

' VG — COM-style objects
Dim re = CreateObject("VBScript.RegExp")
re.Pattern = "\d+"
re.Global = True
Dim matches = re.Execute("abc123def456")
For Each m In matches
    Print m.Value               ' "123", "456"
Next

' VG — error handling
On Error Resume Next
Dim x = 1 / 0
If Err.Number <> 0 Then
    Print "Error: " & Err.Description
    Err.Clear
End If
```

---

## 14. Professional Development Tools

GDScript has basic code completion, go-to-definition, and a debugger. VisualGasic adds:

| VG Tool | Description | GDScript? |
|---------|-------------|-----------|
| **Time-travel debugging** | Step backwards through execution history | ❌ |
| **Data breakpoints** | Break when a variable's value changes | ❌ |
| **Conditional breakpoint expressions** | `health < 10 And enemy_count > 5` | ❌ (basic breakpoints only) |
| **Watch Window** | Color-coded variable watching with change highlighting, persistence across sessions | ⚠️ (basic inspector) |
| **Snippet Manager** | 40+ built-in snippets + custom snippet creation | ❌ |
| **Code Linter** | 10 issue codes (VG001–VG010): unused variables, unreachable code, shadowing, etc. | ⚠️ (basic warnings) |
| **Integrated Profiler UI** | Hot-path coloring, per-function timing, JSON export | ❌ (separate Godot profiler) |
| **8 IDE Themes** | Ocean, Forest, Sunset, Midnight, Classic VB6, Monokai, Solarized, Nord | ❌ |
| **Custom Theme Editor** | 38 adjustable colors with live preview | ❌ |
| **Object Browser** | Browse all Godot classes, methods, properties, signals | ❌ |
| **Code Formatter** | Auto-indent, keyword capitalization, line spacing | ⚠️ (external `gdformat`) |
| **Refactoring** | Ctrl+R rename in scope / script / project-wide | ❌ |
| **Find All References** | Show every usage of a symbol across all .vg files | ⚠️ (basic) |

---

## 15. System Integration Modules

**GDScript equivalent: Godot provides `HTTPRequest`, `FileAccess`, `Crypto`, ZIP/archive extensions, and OS APIs; VG adds named BASIC-style module wrappers and convenience functions.**

| Module | Capabilities | GDScript? |
|--------|-------------|-----------|
| **VGOdbc** | ODBC database connectivity — PostgreSQL, MySQL, SQL Server, SQLite; parameterized queries, transactions | ❌ |
| **VGCrypto** | MD5, SHA1, SHA256, AES-256-CBC, HMAC, Base64, UUID | ⚠️ (limited Crypto class) |
| **VGXml** | XML load/save/parse with XPath-style queries | ❌ |
| **VGZip** | Create, read, extract ZIP archives | ❌ |
| **VGProcess** | Full cross-platform process spawning (Linux + Windows) | ⚠️ (`OS.execute` only) |
| **VGSocket** | Cross-platform POSIX + WinSock2 sockets | ❌ |
| **VGFileWatcher** | File change notification (inotify / FindFirstChangeNotification) | ❌ |
| **VGSysTray** | System tray icon (Shell_NotifyIcon on Windows) | ❌ |

```vb
' VG — database access
Dim db As New VGOdbc
db.Connect "Driver={PostgreSQL};Server=localhost;Database=mydb;Uid=user;Pwd=pass;"
Dim rs = db.Execute("SELECT name, score FROM players WHERE score > ?", Array(100))
Do While Not rs.EOF
    Print rs("name") & ": " & rs("score")
    rs.MoveNext
Loop
db.Disconnect

' VG — ZIP archive
Dim zip As New VGZip
zip.Create "backup.zip"
zip.AddFile "save1.dat"
zip.AddFile "save2.dat"
zip.Close

' VG — XML processing
Dim xml As New VGXml
xml.Load "config.xml"
Dim title = xml.SelectSingleNode("//game/title").text
```

---

## 16. Reactive Programming

**GDScript equivalent: Signals and manual polling; no identical `Whenever` variable-watch syntax.**

VisualGasic's `Whenever` blocks provide declarative reactive programming:

```vb
' VG — reactive variable watching
Whenever Section Changes(health)
    UpdateHealthBar
    If health <= 0 Then GameOver
End Whenever

Whenever Section Exceeds(score, 1000)
    UnlockAchievement "High Score"
End Whenever

Whenever Section Below(fuel, 10)
    ShowWarning "Low Fuel!"
End Whenever
```

These blocks fire **automatically** when the monitored variable meets the condition. You can control them at runtime:

```vb
Suspend Whenever       ' Pause all reactive blocks
Resume Whenever        ' Resume all reactive blocks
Print ActiveWheneverCount()  ' Number of active blocks
Print WheneverStatus("health")  ' Status of a specific block
```

GDScript has signals and `@tool` scripts that react to inspector changes, but no declarative variable-watching blocks that fire automatically at runtime.

---

## 17. String Interpolation & Null Safety

**GDScript equivalent: GDScript has conditional expressions but no `$"..."` interpolation or VG `??`/`?.` syntax.**

### String Interpolation

```vb
' VG — embedded expressions in strings
Dim name = "World"
Dim count = 42
Print $"Hello {name}, you have {count} items!"
Print $"Total: {price * quantity}"
Print $"Upper: {UCase(name)}"
```

```gdscript
# GDScript — manual concatenation
var name = "World"
var count = 42
print("Hello " + name + ", you have " + str(count) + " items!")
print("Total: " + str(price * quantity))
print("Upper: " + name.to_upper())
```

### Null Safety

```vb
' VG — null-coalescing operator
Dim displayName = username ?? "Anonymous"

' VG — null-safe navigation
Dim city = user?.Address?.City
If city <> Nothing Then Print city

' Chained null-safe access
Dim hp = game?.Player?.Stats?.Health ?? 100
```

GDScript has no `??` operator and no `?.` navigation. You must write explicit null checks:

```gdscript
# GDScript — verbose null checking
var display_name = username if username != null else "Anonymous"
var city = null
if user != null and user.address != null:
    city = user.address.city
```

---

## 18. VB6 Compatibility & Migration

**GDScript equivalent: Not applicable.**

VisualGasic can run and port existing VB6 code:

| Feature | Description |
|---------|-------------|
| **VB6 syntax** | Dim, If/Then/Else, For/Next, Do/Loop, Select Case, GoTo, GoSub, On Error |
| **VB6 file I/O** | `Open For Binary/Random/Append`, `Print #`, `Write #`, `Input #`, `Line Input #`, `Get #`, `Put #` with mode/access/lock keywords |
| **VB6-style functions** | MkDir, RmDir, ChDir, CurDir, FileCopy, Environ, QBColor, Weekday, MonthName, and a broader compatibility set |
| **VB6 constants** | `vbCrLf`, `vbTab`, `vbNullString`, `vbQuote`, `vbSpace`, `vbComma`, `vbPipe`, `PI`, `E`, `vbOKOnly`, `vbYesNo`, `KEY_*` |
| **Data/Read/Restore** | Embedded data tables with labeled sections, typed reads, 14 introspection functions |
| **VB6-style error handling** | `On Error GoTo`, `On Error Resume Next`, `Err.Number`, `Err.Description`, `Resume` |

Bulk **`.vbp` / `.frm` import** was retired from the core product (optional community plugin only—not v6.0). Port by hand with familiar `.vg` syntax: [Migration Guide](MIGRATION_GUIDE.md), [VB6 legacy import policy](IMPORTING_VB6.md), [VB6 Importer Plugin Manual](../community_plugins/VB6_IMPORTER_PLUGIN_MANUAL.md).

---

## 19. Bit Manipulation Functions

**GDScript equivalent: Native `&`, `|`, `^`, `~`, `<<`, `>>`, and manual helper expressions.**

VisualGasic provides 14 built-in functions for bit-level operations on integers with dedicated bytecode opcodes:

| Function | Description | VG Example | GDScript Equivalent |
|----------|-------------|-----------|-------------------|
| **BitAnd(a, b)** | Bitwise AND | `result = BitAnd(0xF0, 0x0F)` → 0 | `a & b` |
| **BitOr(a, b)** | Bitwise OR | `result = BitOr(0xF0, 0x0F)` → 0xFF | `a \| b` |
| **BitXor(a, b)** | Bitwise XOR | `result = BitXor(0xF0, 0x0F)` → 0xFF | `a ^ b` |
| **BitNot(a)** | Bitwise NOT | `result = BitNot(0x00FF)` → -256 | `~a` |
| **BitSet(a, bit)** | Set bit to 1 | `result = BitSet(0, 3)` → 8 | `a \| (1 << bit)` |
| **BitClr(a, bit)** | Clear bit to 0 | `result = BitClr(15, 2)` → 11 | `a & ~(1 << bit)` |
| **BitTst(a, bit)** | Test bit (read-only) | `if BitTst(flags, 2) Then` | `(a >> bit) & 1` |
| **BitGet(a, bit)** | Get bit value | `flag = BitGet(value, 4)` → 0 or 1 | `(a >> bit) & 1` |
| **LeftShift(a, count)** | Shift left | `result = LeftShift(1, 3)` → 8 | `a << count` |
| **RightShift(a, count)** | Shift right | `result = RightShift(8, 2)` → 2 | `a >> count` |
| **RotateLeft(a, count)** | Circular left shift | `result = RotateLeft(0x0F, 4)` → 0xF0 | Manual loop |
| **RotateRight(a, count)** | Circular right shift | `result = RotateRight(0xF0, 4)` → 0x0F | Manual loop |
| **Swap(a, b)** | Swap variable values | `Swap flagA, flagB` | `temp = a; a = b; b = temp` |
| **NumBits(a)** | Count set bits (popcount) | `count = NumBits(0xFF)` → 8 | Manual loop |

### Use Cases

Bit manipulation functions are essential for:
- **Flags and bitmasks**: Store multiple boolean values in a single integer
- **Game physics**: Collision layer/mask encoding, entity type flags
- **Network protocols**: Packet field parsing, header decoding
- **Graphics**: Color channel extraction, dithering patterns
- **Cryptography**: Cipher implementations, hash functions

### Example: Game Entity Flags

```vb
' VG — efficient entity state flags using bit operations
Const ENT_VISIBLE = 0
Const ENT_COLLIDABLE = 1
Const ENT_PLAYER_OWNED = 2
Const ENT_SELECTED = 3

Dim flags As Integer = 0
flags = BitSet(flags, ENT_VISIBLE)           ' Mark as visible
flags = BitSet(flags, ENT_COLLIDABLE)        ' Mark as collidable

If BitTst(flags, ENT_VISIBLE) Then
    RenderEntity entity
End If

If BitTst(flags, ENT_PLAYER_OWNED) Then
    HighlightOwned entity
Else
    flags = BitClr(flags, ENT_SELECTED)      ' Deselect if not owned
End If

' Quick 16-bit color encoding
Dim r As Integer = 31, g As Integer = 32, b As Integer = 31
Dim color16 As Integer
color16 = LeftShift(r, 11)                   ' R: bits 11-15
color16 = BitOr(color16, LeftShift(g, 5))   ' G: bits 5-10
color16 = BitOr(color16, b)                  ' B: bits 0-4
```

```gdscript
# GDScript — verbose manual bit operations
const ENT_VISIBLE = 0
const ENT_COLLIDABLE = 1
const ENT_PLAYER_OWNED = 2
const ENT_SELECTED = 3

var flags: int = 0
flags |= (1 << ENT_VISIBLE)
flags |= (1 << ENT_COLLIDABLE)

if (flags >> ENT_VISIBLE) & 1:
    render_entity(entity)

if (flags >> ENT_PLAYER_OWNED) & 1:
    highlight_owned(entity)
else:
    flags &= ~(1 << ENT_SELECTED)

# 16-bit color
var r = 31
var g = 32
var b = 31
var color16 = (r << 11) | (g << 5) | b
```

The functions are implemented as VG built-ins and dedicated bytecode paths where applicable. No independent speed claim is published for them. See [BUILTINS.md](../BUILTINS.md#bit-manipulation) for the API and examples.

---

## 20. Real-Time Audio Synthesis (SoundGen)

**GDScript equivalent: GDScript can use `AudioStreamGenerator` and generate PCM buffers procedurally. VG provides a dedicated `SoundGen` wrapper API.**

VisualGasic provides 10 built-in functions for real-time audio synthesis, enabling procedural sound generation without loading audio files:

### Core API

| Function | Description | Signature |
|----------|-------------|----------|
| **SoundGen.Open** | Create a new audio stream | `SoundGen.Open(sampleRate As Integer, channels As Integer) As Integer` |
| **SoundGen.Close** | Close and destroy stream | `SoundGen.Close(streamId As Integer)` |
| **SoundGen.Available** | Check available buffer space | `SoundGen.Available(streamId As Integer) As Integer` |
| **SoundGen.PushMono** | Push mono sample | `SoundGen.PushMono(streamId As Integer, sample As Single)` |
| **SoundGen.PushStereo** | Push stereo sample pair | `SoundGen.PushStereo(streamId As Integer, left As Single, right As Single)` |
| **SoundGen.PushMonoBuffer** | Push mono array | `SoundGen.PushMonoBuffer(streamId As Integer, buffer As Single())` |
| **SoundGen.PushStereoBuffer** | Push stereo array | `SoundGen.PushStereoBuffer(streamId As Integer, left As Single(), right As Single())` |
| **SoundGen.FillVoices** | Multi-voice synthesis | `SoundGen.FillVoices(streamId As Integer, waveforms As Integer(), frequencies As Single(), amplitudes As Single())` |
| **SoundGen.FillVoices4** | Optimized 4-voice synthesis | `SoundGen.FillVoices4(streamId As Integer, freq1 As Single, freq2 As Single, freq3 As Single, freq4 As Single, amp1 As Single, amp2 As Single, amp3 As Single, amp4 As Single, waveform1 As Integer, waveform2 As Integer, waveform3 As Integer, waveform4 As Integer)` |

### Waveform Types

| Constant | Waveform | Use Case |
|----------|----------|----------|
| `SOUND_SINE` (0) | Sine wave | Pure tones, bass |
| `SOUND_SQUARE` (1) | Square wave | Synth, beeps, chip-tune |
| `SOUND_SAWTOOTH` (2) | Sawtooth wave | Leads, rich harmonics |
| `SOUND_TRIANGLE` (3) | Triangle wave | Softer synth, sub-bass |
| `SOUND_NOISE` (4) | White noise | Drums, wind, static |
| `SOUND_PULSE` (5) | Pulse wave | Variable duty cycle |

### Example: Real-Time Synthesizer

```vb
' VG — procedural drum machine and synthesizer
Dim stream As Integer = SoundGen.Open(44100, 2)

' Sine wave bass line: 55 Hz (A1) for 1 second
Dim i As Integer
For i = 0 To 43999
    Dim sample As Single = Sin(2 * PI * 55 * i / 44100)
    SoundGen.PushMono stream, sample * 0.5
Next

' Multi-voice chord (C major: C4, E4, G4)
Dim freqs() As Single = Array(261.63, 329.63, 392.0)
Dim amps() As Single = Array(0.3, 0.3, 0.3)
Dim waveforms() As Integer = Array(SOUND_SINE, SOUND_SINE, SOUND_SINE)
SoundGen.FillVoices stream, waveforms, freqs, amps

' Optimized 4-note chord with square waves (Fm7b5)
SoundGen.FillVoices4 _
    stream, _
    174.61, 220.0, 293.66, 349.23, _     ' F3, A3, D4, F#4 frequencies
    0.25, 0.25, 0.25, 0.25, _            ' Equal amplitude
    SOUND_SQUARE, SOUND_SQUARE, SOUND_SQUARE, SOUND_SQUARE

' Noise-based percussion (hi-hat)
Dim noise() As Single
ReDim noise(2205)   ' 50 ms at 44100 Hz
Dim j As Integer
For j = 0 To 2204
    noise(j) = Rnd() * 2 - 1             ' Random -1 to 1
    noise(j) = noise(j) * (1 - j / 2205) ' Envelope fade-out
Next
SoundGen.PushMonoBuffer stream, noise

SoundGen.Close stream
```

```gdscript
# GDScript — AudioStreamGenerator with procedural PCM generation
var player: AudioStreamPlayer = $AudioStreamPlayer
var playback := player.get_stream_playback() as AudioStreamGeneratorPlayback
for i in range(512):
    playback.push_frame(Vector2(sin(TAU * 55.0 * i / 44100.0) * 0.5, 0.0))
```

### Performance & Use Cases

**Real-world applications:**
- **Interactive music**: Dynamic soundtrack generation based on game state
- **Chiptune games**: Retro-style procedural sound effects and music
- **Audio visualization**: Sync visuals to real-time synthesized frequencies
- **Adaptive audio**: Adjust pitch/timbre based on physics or player actions
- **Drum machines**: Sequencer-driven percussion synthesis
- **Educational tools**: Audio signal processing demonstrations

All functions run in real-time at 44100 Hz or higher sample rates with multi-voice support. The underlying audio engine uses lock-free ring buffers for thread-safe sample pushing. See [BUILTINS.md](../BUILTINS.md#real-time-audio-synthesis-soundgen) for full technical reference, worked examples, and platform-specific notes.

---

## 21. Summary Scorecard

| # | Capability | VG | GDScript |
|---|-----------|:---:|:--------:|
| 1 | Visual Form Designer | Experimental | Godot native scene/Inspector |
| 2 | Automatic Event Wiring | ✅ | ❌ |
| 3 | JIT Compilation | ✅ | ❌ |
| 4 | Bytecode Peephole Passes | ✅ | Engine-managed |
| 5 | GPU Computing / SIMD | Implemented wrapper; CPU fallback | RenderingDevice/compute APIs available |
| 6 | System-Level Programming Modules | VG wrappers | Godot OS/File/HTTP/Crypto/native APIs |
| 7 | Threading / Parallel For | VG task/loop wrappers | Thread and WorkerThreadPool APIs |
| 8 | Entity Component System | ✅ | ❌ |
| 9 | Interactive REPL | ✅ | ❌ |
| 10 | Package Manager | ✅ | ❌ |
| 11 | Generics / Union Types / Optional Types | Partial / syntax-specific | Typed arrays/static types; no VG wrapper syntax |
| 12 | String Interpolation `$""` | ✅ | ❌ |
| 13 | Null Safety (`??` / `?.`) | ✅ | ❌ |
| 14 | FFI / COM / Native Calls | ✅ | ❌ |
| 15 | ODBC / Crypto / XML / ZIP | VG modules | Godot crypto/network/file APIs plus extensions |
| 16 | Reactive Whenever Blocks | ✅ | ❌ |
| 17 | Time-Travel Debugging | ✅ | ❌ |
| 18 | Custom Theme Editor (38 colors) | ✅ | ❌ |
| 19 | VB6 Migration Syntax | Manual/partial; bulk import retired | N/A |
| 20 | Bit Manipulation Functions | VG built-ins | Native bit operators and helper expressions |
| 21 | Real-Time Audio Synthesis (SoundGen) | VG wrapper | GDScript can use AudioStreamGenerator |
| 22 | Try/Catch/Finally Exception Handling | ✅ | No VG-style exception syntax |
| 23 | Method Overloading (arity-based) | ✅ | No equivalent overload syntax |
| 24 | Abstract Classes (`MustOverride`/`MustInherit`) | Planned | No verified VG shipped implementation |

**Feature areas above are a mixture of VG-only syntax, bundled wrappers, and tools.** GDScript may provide an equivalent engine mechanism without the VG API; the table should be read as an implementation comparison, not as a claim that GDScript lacks every underlying capability.

---

## When to Choose VG Over GDScript

| Scenario | Recommendation |
|----------|----------------|
| You want visual drag-and-drop UI design | **VG** — Form Designer + Toolbox |
| You need a workload comparison | **Run the published suites** — VG wins some benchmarks and is slower in others; JIT is x86-64 opt-in/execution-tier dependent |
| You have existing VB6 code to port | **VG** — familiar VB6-style syntax; bulk `.vbp`/`.frm` import is a retired community-plugin path, so porting is primarily manual |
| You want zero-boilerplate event handling | **VG** — automatic wiring by naming |
| You need database access (ODBC) | **VG** — VGOdbc module |
| You need FFI / native library calls | **VG** — Declare statement + libffi |
| You need parallel processing | **VG** — Parallel For, Task.Run |
| You want reactive variable watching | **VG** — Whenever blocks |
| You prefer functional Map/Filter/Reduce | **VG** — built-in collection functions |
| You need GPU-accelerated math | **VG** — VGGpu class |
| You want an interactive REPL | **VG** — Immediate Window |
| You need null-safe navigation | **VG** — `??` and `?.` operators |

## When GDScript May Be Preferred

| Scenario | Reason |
|----------|--------|
| Smallest possible learning curve | GDScript is Godot's native language with the most tutorials |
| Maximum community support | Larger GDScript community and more StackOverflow answers |
| Shader language similarity | GDScript's Python-like syntax is closer to GLSL |
| You only need basic scripting | GDScript covers simple game logic well |

---

## 22. What VG Deliberately Did NOT Ship

VG has deliberately left some language mechanisms out: multiple inheritance, source-level macros/metaprogramming, manual garbage collection control, and AOT compilation. The rationale is readability, runtime architecture, or implementation cost. VG also does not use C-style `? :` syntax; it provides `IIf(condition, true, false)` as a dedicated AST node with short-circuit evaluation.

This is not a claim that VG has implemented every requested architecture feature. The [Competitive Advantages](../COMPETITIVE_ADVANTAGES.md) document separates shipped behavior, planned syntax, and explicitly deferred ideas. See the full breakdown, rationale, and code examples in [Competitive Advantages — What We Deliberately Did NOT Ship](../COMPETITIVE_ADVANTAGES.md#-what-vg-deliberately-did-not-ship-and-why).

---

## Further Reading

- [Competitive Advantages](../COMPETITIVE_ADVANTAGES.md) — the status-oriented VG/GDScript feature comparison and "what was not shipped" rationale
- [GDScript ↔ VisualGasic Quick Reference](../GODOT_PROGRAMMING_MANUAL.md#gdscript-vs-vg) — side-by-side syntax mapping
- [Modern Features Guide](MODERN_FEATURES_README.md) — deep dive into VG's modern extensions
- [System Integration Reference](../SYSTEM_INTEGRATION.md) — FFI, ODBC, Crypto, XML, ZIP, IPC, Threading
- [Visual Gasic IDE Tools](../manual/ide_tools.md) — IDE tools reference
- [Performance Benchmarks](../manual/performance.md) — detailed benchmark methodology and results
