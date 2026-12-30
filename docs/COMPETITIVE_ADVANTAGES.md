# VisualGasic — Competitive Advantages vs. GDScript

## Overview

GDScript and VisualGasic provide different syntax and runtime features. GDScript has static typing, typed arrays, lambdas/`Callable`, `match` with bindings/guards, `await`, and signals with arguments. Godot 4.7 also provides Array methods such as `map()`, `filter()`, `reduce()`, `any()`, and `all()`.

The table below separates verified shipped VG behavior from parser/runtime work and roadmap proposals. Do not treat a roadmap feature or a GitHub discussion as shipped VG functionality.

---

## VG and GDScript Feature Comparison

### 🔴 **VERIFIED SHIPPED BEHAVIOR**

#### 1. Exception Handling (`Try`/`Catch`/`Finally`)

**VG behavior**: `Try`/`Catch`/`Finally` syntax and runtime exception handling are implemented and have regression coverage. Edge semantics such as `Raise` inside `Finally` remain deferred and are listed in [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

**GDScript comparison**: GDScript does not provide VG-style exceptions; Godot APIs commonly return status/error values or emit engine errors.

```vb
Try
    result = ParseJSON(data)
    server.SendData(result)
Catch ex As JSONException
    Log.Error("Invalid JSON: " & ex.Message)
Catch ex As NetworkException
    Log.Warn("Network error; will retry")
Finally
    ' Cleanup always runs, even if exception thrown
    connection.Close()
End Try
```

**User impact**: VG can express structured exception flow in `.vg` code. GDScript users use Godot return values, engine errors, assertions, and explicit control flow.

---

#### 2. Method Overloading (Arity-Based Dispatch)

**What Godot Users Want**: Define multiple functions with the same name but different parameter counts (e.g., `spawn(pos)` vs `spawn(pos, type, amount)`).

**GDScript comparison**: GDScript uses default arguments, variadic `varargs` methods, or separate function names rather than VB-style overload declarations.

**What VisualGasic Ships**: ✅ Full method overloading with arity-based dispatch. Shipped in **v3.7.0**.

```vb
Sub Spawn()
    ' Default spawn
End Sub

Sub Spawn(pos As Vector2)
    ' Spawn at position
End Sub

Sub Spawn(pos As Vector2, enemy_type As String, count As Integer)
    ' Spawn multiple enemies of type at position
End Sub

' Compiler automatically routes to correct overload
Spawn()
Spawn(Vector2(10, 20))
Spawn(Vector2(10, 20), "Zombie", 5)
```

**Verification**: 11+ test assertions in regression suite confirm all overload paths work correctly.

---

#### 3. Abstract Classes & Compile-Time Method Enforcement

**What Godot Users Want**: True abstract classes or interface systems to enforce rigid design patterns and compile-time API safety across codebases.

**GDScript comparison**: GDScript uses duck typing, virtual methods, and `_init`/method overrides; it does not provide VG's `MustOverride`/`MustInherit` declarations.

**VG status**: `MustOverride` and `MustInherit` are roadmap syntax, listed as **planned for v6.1** (Q1 2027), and must not be presented as shipped unless a release fixture verifies them.

```vb
Interface IEnemy
    MustOverride Sub TakeDamage(amount As Integer)
    MustOverride Function GetHealth() As Integer
End Interface

MustInherit Class Enemy Implements IEnemy
    ' Derived classes MUST implement these
End Class

Class Zombie Inherits Enemy
    Sub TakeDamage(amount As Integer)
        health = health - amount
    End Sub
    
    Function GetHealth() As Integer
        Return health
    End Function
End Class

' COMPILE ERROR: BrokenZombie does not define MustOverride methods
Class BrokenZombie Inherits Enemy
    ' Missing TakeDamage and GetHealth
End Class
```

**Impact**: 
- Eliminates runtime dispatch failures
- Catches API mismatches before shipping
- IntelliSense auto-generates interface stubs

---

### 🟡 **PROPOSED / ROADMAP — v6.1 & v6.5**

#### 4. Functional Collections (`Set`, `Tuple`)

**What Godot Users Want**: Native `Set` collection (instead of hacking with `Dictionary` keys) and tuple unpacking for multiple return values.

**GDScript comparison**: GDScript can express set-like membership with dictionaries and tuple-like returns with arrays/dictionaries, but it has no VG `Set(Of T)`/`Tuple(Of ...)` syntax.

**VG status**: `Set(Of T)` and tuple unpacking are roadmap proposals for v6.1 (Q1 2027), not verified shipped features.

```vb
' Set collection
Dim visited As Set(Of String)
visited.Add("player_1")
If visited.Contains("player_1") Then ...

' Tuple unpacking
Function GetPlayerPosition() As Tuple(Of Single, Single)
    Return (10.5, 20.3)
End Function

Dim x, y = GetPlayerPosition()
Debug.Print("Position: " & x & ", " & y)
```

---

#### 5. Namespaces (Project Organization)

**What Godot Users Want**: A `namespace` keyword to organize code and prevent global class naming collisions in large projects or asset plugins.

**GDScript comparison**: GDScript uses script paths and `class_name`; it has no VG-style namespace block.

**VG status**: `Namespace X.Y.Z ... End Namespace` and namespace `Using` syntax are roadmap proposals for v6.5.1 (Q1 2027). `Using ... End Using` is not currently parsed and must not be presented as a shipped VG namespace mechanism.

```vb
Namespace Game.AI.Pathfinding
    Class Dijkstra
        ' ...
    End Class
End Namespace

Using Game.AI.Pathfinding
Dim solver As New Dijkstra()

' Or fully qualified:
Dim solver2 As New Game.AI.Pathfinding.Dijkstra()
```

---

#### 6. Generics (`Array[T]` for Custom Types)

**What Godot Users Want**: Type-safe collections beyond built-in types. `Array[Enemy]` instead of `Array[Variant]` to avoid casting and catch type mismatches at compile time.

**GDScript comparison**: Godot 4.6/4.7 supports typed arrays and typed variables, including custom resource/script types where the engine's type system accepts them. GDScript does not use VG's `Of T` declarations.

**VG status**: `Collection(Of T)` has an existing passing fixture. Broader `Array(Of T)`, `Dictionary(Of K, V)`, `List(Of T)`, generic functions/classes, and constraints remain roadmap or partial implementation rather than fully verified shipped parity.

```vb
Dim enemies As Array(Of Enemy)
For Each e In enemies
    e.TakeDamage(10)  ' Type-safe; no casting
Next

Dim stats As Dictionary(Of String, Integer)
stats("health") = 100
stats("mana") = 50
' Type error caught: stats("invalid_key") = "string"  <- compile error
```

---

### 🔵 **PLANNED FOR v7.0+ (Post-Enterprise Stabilization)**

#### 7. Option/Result Monadic Types (Modern Error Handling)

**What Godot Users Want**: Tagged error results that force callers to handle errors. Modern languages (Rust, Go, TypeScript) use `Option<T>` / `Result<T, E>` to eliminate nil-checking bugs.

**GDScript comparison**: GDScript does not provide built-in `Option`/`Result` algebraic types; it commonly uses `Variant`, `null`, dictionaries, or explicit status values.

**VG status**: `Option(Of T)` and `Result(Of T, E)` are proposed for v7.1 (Q2–Q4 2027), not verified as shipped.

```vb
Function SafeDivide(a As Double, b As Double) As Result(Of Double, String)
    If b = 0 Then
        Return Result.Err("Division by zero")
    End If
    Return Result.Ok(a / b)
End Function

' Compiler warns: "Result created but never checked"
Dim res = SafeDivide(10, 2)
If res.IsOk Then
    Debug.Print("Result: " & res.Value)
Else
    Debug.Print("Error: " & res.Error)
End If
```

---

## Summary: VG vs. GDScript Feature Parity

| Feature | GDScript | VG | Status | Notes |
|---------|----------|----|---------| ------|
| **Try/Catch/Finally** | No VG-style exception syntax | Implemented | SHIPPED | Known edge semantics in [KNOWN_ISSUES.md](KNOWN_ISSUES.md) |
| **Method Overloading** | No VG-style overload syntax | Implemented | SHIPPED | Arity-based dispatch |
| **Abstract Classes** | Duck typing/virtual methods | Proposed | PLANNED | `MustOverride`, `MustInherit` |
| **Set / Tuple** | Arrays/dictionaries for set/tuple patterns | Proposed | PLANNED | Not verified as shipped |
| **Namespaces** | Script paths and `class_name` | Proposed | PLANNED | `Using` is not currently parsed |
| **Generics** | Typed arrays and static types | `Collection(Of T)` verified; broader syntax partial/roadmap | PARTIAL | No full broad-generic claim |
| **Option/Result** | No VG wrapper syntax | Proposed | PLANNED | Modern error handling |
| **Sum Types** | No VG union syntax | Proposed | PLANNED | Tagged unions |
| **Pattern Matching** | `match` with bindings and `when` guards | VB-style `Select Match` exists in parser/prototype code | PARTIAL | GDScript already has match syntax |

---

## Technical Positioning

VisualGasic offers a VB6-style syntax layer, runtime modules, and IDE integration on top of Godot. GDScript remains the native engine scripting language and already covers many modern language needs.

Comparison points should be evaluated by shipped behavior and tests, not by assumptions about Godot's roadmap or community demand.

---

## Asset and Framework Considerations

Before selecting VG or GDScript for an asset/framework, verify the required syntax and runtime behavior:

- Try/Catch/Finally is available for VG code, with known edge limitations.
- Method overloading is implemented for VG arity dispatch.
- Abstract classes and namespaces are roadmap items, not verified shipped VG features.
- GDScript remains a viable native option and includes typed arrays, lambdas, `match`, `await`, and signals.

---

## Roadmap Alignment

- **Current public beta:** 5.8.2-Beta3
- **Proposed v6.1:** Abstract classes, set/tuple syntax
- **Proposed v6.5:** Python bridge work, optional namespaces/generics expansion
- **Proposed v7.0+:** Enterprise integrations, Option/Result, sum types

These entries are schedule markers, not evidence that the features are shipped.

---

## Verification & Testing

Verification is feature-specific:

- [test_generics.vg](../test_proj/test_suite/test_generics.vg) verifies `Collection(Of T)` typed collection behavior.
- The method-overloading fixture is present under [test_proj/test_suite/test_method_overloading.vg](../test_proj/test_suite/test_method_overloading.vg).
- Abstract-class, set, and tuple fixtures are absent or remain roadmap-only; do not report them as release-shipped.

---

## 🎯 What VG Deliberately Did NOT Ship (And Why)

The following language mechanisms are excluded or deferred in the current design. These are implementation decisions, not claims that GDScript or Godot is technically incapable of similar behavior.

### Multiple Inheritance

**Requested**: "Let classes extend multiple parents for maximum code reuse."

**VG decision**:
- VB6 never had it (no design debt).
- Single inheritance + composition is cleaner and more predictable for game code.
- Forces explicit design decisions rather than implicit multiple-parent chains.
- **Better Path**: Use `Implements` for interfaces + composition for behavior.

```vb
' VG approach: Composition (explicit)
Class Knight
    Dim weapon As IWeapon
    Dim armor As IArmor
    
    Sub Attack()
        weapon.Use()
    End Sub
End Class

' NOT: Class Knight Extends Warrior, Fighter, Guardian
' That way leads to ambiguity and maintenance chaos
```

---

### True Lexical Closures for Block Scoping

**Requested**: "Let lambdas permanently capture and mutate parent scope variables, even after parent finishes."

**VG decision**:
- VG's current lambda/closure support is not described as full heap-escaped lexical closure semantics.
- The implementation is used for local callbacks and captures; introducing true lexical closure lifetime rules would be a separate runtime design change.
- VB6 did not provide this feature.

**Impact Avoided**: Performance regression in tight loops (frequent in game loops).

---

### Macro Support / Metaprogramming (#define or Annotations)

**Requested**: "Inject code snippets at compile time. Conditionally strip cheat tools in production."

**VG decision**:
- VG's core promise: **"What you see is what runs."**
- Macros violate transparency; hidden code paths contradict auditable game design.
- VB6 philosophy: explicit is better than implicit.
- **Better Path**: Config files + conditional logic at runtime, not compile time.

```vb
' VG way: Explicit runtime config (auditable)
If ConfigManager.IsProduction Then
    ' Cheat tools disabled
Else
    EnableCheatTools()
End If

' NOT: #ifdef CHEAT_TOOLS (invisible to code reviewer)
```

---

### Native Garbage Collection Control

**Requested**: "Manually trigger GC or exclude objects from collection to prevent frame stuttering."

**VG decision**:
- VG uses RefCounted (reference counting), not complex GC.
- Game devs don't micromanage memory in scripting languages (that's what FFI/C++ is for).
- Over-engineering for diminishing returns.
- **Better Path**: Python bridge performance (v6.5) optimizes what actually matters.

---

### AOT (Ahead-of-Time) Compilation to Native Machine Code

**Requested**: "Compile VG to executable binary like C++ for maximum performance."

**VG decision**:
- VG has native JIT tiers for supported x86-64 hot paths, but AOT compiling arbitrary VG projects to standalone binaries is not shipped.
- Native JIT and C++ FFI are the verified native extension mechanisms in scope; a project-wide AOT toolchain is a larger separate deliverable.
- Python bridge optimization and native interop remain separate roadmap/work items.

**Related work**: Tier B embedded CPython remains a separate roadmap item; do not report it as shipped performance.

---

### C-Style Ternary Operator (x ? y : z)

**Requested**: "Use ternary for short inline if/else statements."

**GDScript comparison**: GDScript uses the Python-style conditional expression `true_value if condition else false_value`.

**Why VisualGasic Rejects the C-Style Syntax — But Ships Something Better**:
- VG doesn't add `? :` symbols; it ships `IIf(condition, true_value, false_value)` instead.
- Unlike C-style ternary (and unlike classic VB6's `IIf`, which is a plain function that evaluates **both** branches every time), VG's `IIf` is a dedicated AST node with **short-circuit evaluation** — it only evaluates the branch that matches the condition.
- That means `IIf` is safe to use with expressions that would crash if evaluated unconditionally (division by zero, null dereference, array out-of-bounds) — something neither C-style ternary nor classic VB6 `IIf` can guarantee.
- Net result: more readable than `? :`, and safer than both C-style ternary and traditional VB6 `IIf`.

```vb
' VG way (crystal clear AND safe)
Dim x As Integer = 0
result = IIf(x <> 0, 100 / x, 0)   ' Returns 0 -- the 100/x branch is never evaluated

' Classic VB6 IIf (both branches evaluate -- this would CRASH)
' result = IIf(x <> 0, 100 / x, 0)  ' Division by zero error even though condition is False

' C-style ternary (same crash risk as classic VB6 IIf in most languages)
' result = x != 0 ? 100 / x : 0;
```

---

## Summary: Shipped vs. Planned/Deferred

| Feature | VG Decision | Reason |
|---------|-------------|--------|
| **Try/Catch/Finally** | ✅ Shipped (with edge limitations) | Adds VG exception syntax |
| **Method Overloading** | ✅ Shipped | Adds VG arity dispatch |
| **Abstract Classes** | Planned | Not yet verified shipped |
| **Namespaces** | Planned | Not yet verified shipped; `Using` is not parsed |
| **Generics** | Partial | `Collection(Of T)` verified; broader generics remain partial/roadmap |
| **Option/Result Types** | Planned | GDScript also lacks these exact wrapper types |
| **Multiple Inheritance** | ❌ Skip | Diamond problem; composition is cleaner |
| **True Closures** | ❌ Skip | Performance cost not justified |
| **Macros** | ❌ Skip | Violates transparency principle |
| **GC Control** | ❌ Skip | Over-engineering; RefCounted works |
| **AOT Compilation** | ❌ Skip | Wrong optimization focus; use C++ FFI |
| **Ternary Operator** | 🔹 Skip syntax, ship better | No `? :` symbols; short-circuit `IIf()` is safer than C-style ternary or classic VB6 `IIf` |

**Summary**: VG provides shipped syntax/runtime extensions where tests verify them. Several roadmap items, including abstract classes, namespaces, and broader generics, are not yet release-shipped.

---

## References

### Related External References
- Exception Handling: [#3516](https://github.com/godotengine/godot/issues/3516), [Forum](https://forum.godotengine.org/t/error-handling-in-gdscript/47001)
- Method Overloading: [Proposal #14652](https://github.com/godotengine/godot-proposals/issues/14652)
- Abstract Classes: [GDScript Limitations Reddit](https://www.reddit.com/r/godot/comments/1pfp6h0/gdscript_limitations_and_potential_ways_to/)
- Namespaces: [GDScript Feature Request](https://www.reddit.com/r/godot/comments/1mo9z7h/people_with_uiux_experience_propose_something_and/)
- Generics: [Godot 4.4 Dev Notes](https://godotengine.org/article/dev-snapshot-godot-4-4-dev-2/)

### Strategic Context
- GDScript feature syntax and Array APIs: verify against the target Godot 4.6/4.7 documentation or binary
- VB6 syntax is VG inspiration, not a 100% compatibility claim
- Community issue/proposal links describe demand and discussion, not evidence of implemented VG behavior

---

**Current public beta**: 5.8.2-Beta3
**Review basis**: repository source/tests plus Godot 4.6/4.7 behavior
