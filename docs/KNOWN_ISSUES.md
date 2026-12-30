# VisualGasic — Known Issues & Engine Limitations

*Current open list: 30 Dec 2026, checked against 5.8.2-Beta3. The tables under “Fixed in v5.4” and below are historical archives; they are not the release queue.*

## Current open list (after the GoTo candidate)

### Shipped by 5.8.2-Beta3

`GoTo` that leaves `Try` or `Catch` runs every exited `Finally` once, innermost first, then reaches the label. A jump that stays in the same protected region does not run `Finally` early. A jump into a deeper region, a different `Try`, or a different phase raises error 5, `GoTo cannot enter a protected region`.

- Fixture: `test_proj/test_suite/test_sem_c4_goto_finally.vg` (53 assertions).
- Beta1 gate: local editor library before the tag: `ac434ac1ca14f12306e0c9e3d5b4f9046392675d7a699342cb2b061874a667e2`. Full suite: 315 files, 2757 passed, 0 failed. C4 gate 16/16. No `native_t2` or `native_t3` on the new fixture. `VG_JIT=3` stayed `path=bytecode` because tier-2 does not lower `Try`. Beta3 is the current public beta; the deferred list below was rechecked against recent source and the 29 Dec 2026 release merge.
- Leave tag `v5.8.1-beta.1` and Asset Library zip `4fd3f301cbb0631d526aae0a3bf5f7e267837926ad535aa0bc307bdc57eb34e2` in place. 5.8.2-beta.1 is a new tag and a new zip.
- 30 Dec 2026 VG-only recheck: 368 files, 3014 assertions passed, 0 assertions failed, and 1 error file (`test_py_await.vg`, which prints no assertions and emits a deferred `emit_signal: Method not found` error).

### Deferred — return later, not this release

| Issue | What is true now | Why it waits |
|---|---|---|
| `Raise` inside `Finally` with `On Error Resume Next` | Forced AST aborts with runtime error 5020 and prints no observation. Bytecode handles 5020 and logs `TFXAE5020`. Probe: `/tmp/vg-prerelease-gaps/test_gap_finally_raise.vg`. Rechecked on the GoTo candidate. | Contract still says current AST semantics. Aligning the two paths is an error-model change. |
| Error raised inside `Catch` | AST log `TBCFOP` (that `Finally` runs). Bytecode log `TBCOP` (the handler is popped before the catch body, so that inner `Finally` does not run). Locked by `goto_bad_phase` in the GoTo fixture. | Existing throw recovery, not a second `GoTo` rule. |
| `Await` across a pending `GoTo` | The call guard restores the caller try stack when the call returns. Existing await tests do not use `GoTo`. | Suspension can drop the pending jump. Needs its own fixture before a behavior change. |
| `PyCallAsync`/`Await` completion signal | `test_py_await.vg` starts the worker and reaches `Await`, but a deferred completion call reports `emit_signal: Method not found`; the fixture prints no PASS/FAIL and the suite reports one error. | Deferred completion plumbing needs its own runtime/fixture fix; do not report the async Python lane as fully verified. |
| Tier-2 `Try` | `OP_SETUP_TRY` is not lowered, so those procedures stay on the bytecode interpreter. | Native `Try` is a JIT feature, not a release patch. |
| Dual-import same-name `Twin` | Both imports bind the first module. Lane: `scripts/run_semantic_c2_known_defects.sh`, fixture `test_sem_c2_dual_import_twin_KNOWN_DEFECT.vg`. | Known-defect lane. Single-import fixtures stay green. |
| MemoryBuffer indexed ByRef | `Call Bump(buf(NextSlot()))` raises error 5. Bytes stay unchanged. Direct `buf(i) = n` stores. | `test_ast_byref_index_edges.vg` asserts the error. A fix has to update that fixture in the same change. |
| `Declare` array parameter `s() As Byte` | Parse error `Declare Function requires As <Type>`. `parse_declare` does not consume `()`. `DeclareStatement` has no array flag. FFI marshalling has no byte-array-to-pointer rule. Probe: `/tmp/vg-prerelease-gaps/test_gap_declare_event_parens.vg`. | Accepting the syntax without a marshalling rule would pass a VG array object into native code. |
| `Event` array parameter `slots() As Integer` | The file parses and `_Ready` runs (`OBS event_parens_parsed=1`). `parse_event` stores the argument as `Variant` and the module parser skips the leftover `() As Integer` tokens. `argument_types` is never read by the compiler or VM. | A parse-only change has no runtime effect until something consumes the signature. |
| Missing-key ByRef, `ReDim` container identity, impure indexed ByRef, repeated ByRef alias, named-argument order | Still excluded from the generators. Named-argument source order differs once bytecode rewrites the live AST and then bails. | Each one is a contract decision plus both executors. |
| Same-name module scalar across files | `Import` shares one `Dim` namespace. The language reference describes separate module environments. | Not a settled namespace rule. |
| Whole-array `ByVal` | AST shares the Godot Array. Bytecode matches that observation. | A deep copy is unspecified. Do not invent one in a patch. |
| CP4 ByRef generators | Stay blocked. | Review gate, not a one-file fix. |
| C3 `SemMain` under bytecode | Some generated programs still fall back to the AST walker, including under `VG_JIT=3`. Counts are in `docs/development/SEMANTIC_FUZZ_CONTRACTS.md`. | Generator coverage, not a user fixture failure. |
| Fix Indentation / Crystal Caverns | Recorded in `.github/copilot-instructions.md`. Single-line `Whenever` ratchets indent, and the operator pass splits `<>`. | Explicitly out of the in-progress release. |
| AST Godot type constructors | `Rect2i(...)` and the other constructors in that list have bytecode `OP_NEW_OBJECT` and no AST dispatch. | Already recorded. Touches the AST walker. |

Contract exclusions that match this table live in `docs/development/SEMANTIC_FUZZ_CONTRACTS.md`. The `GoTo` exclusion there is closed. The `Raise`-inside-`Finally` exclusion stays.

## Archive (September 2026)

This document lists **confirmed** engine bugs and limitations. Test baseline: **916/916** VG regression assertions passing; **8/8** causal-chain headless fixtures; **332/332** Programmer's Reference examples parse-clean; **47/47** corpus examples with expected output.

See also [ROADMAP.md](../ROADMAP.md) for active development priorities.

---

## ~~Fixed in v5.4.0-beta1~~

| Item | Detail |
|------|--------|
| **FunctionCall benchmark gap** | Compiler inlining + nested-loop fusion — 12/12 compute vs GDScript. |
| **`CInt` truncated floats** | `CInt(3.7)` returned 3; now rounds to 4. Halves now round to even like VB6 (`CInt(2.5)` = 2); before November 2026 they rounded away from zero. |
| **CI `.vg` test suite GDExtension load** | `scripts/prepare_ci_gdextension.sh` materializes bin dirs; CI uses Godot 4.6.1. |
| **`Boolean Or` runtime regression** | Fixed in Beta7 parser; regression test `test_boolean_or_regression.vg`. |

---

## ~~Fixed in v5.3.0-Beta7~~ (Bracket Indexing & ByRef)

| Item | Detail |
|------|--------|
| **`arr[i]` bracket subscript** | Postfix `[index]` now parses; previously `players[0]` silently returned the whole array, breaking 3D mob chase (`GlobalPosition` on Array → Nothing). |
| **ByRef array slot write-back** | Bytecode path persists writes to `arr(i)` passed ByRef. |

---

## ~~Fixed in v5.3.0-Beta6~~ (Language & Reference)

| Item | Detail |
|------|--------|
| **`End` command** | Standalone `End` now calls `SceneTree.quit()`. Previously raised `Sub or Function not defined: End` on Exit buttons. |
| **`DoEvents`, `Throw`, `LoadForm`, `ChangeScene`** | Statement/expression dispatch wired for common IDE and Narcea-generated code paths. |
| **VB6 `""` string escapes** | `"He said ""hello"""` tokenizes and runs correctly. |
| **Conversion builtins** | `CInt`, `CLng`, `CDbl`, `CSng`, `CBool` with string parsing; invalid input raises catchable type mismatch. |
| **`Deg2Rad` / `Rad2Deg`** | Math aliases available for 3D and reference examples. |
| **Godot 4.6 `OptionButton` popup** | `about_to_popup` compatibility via `VGGodotCompat.connect_popup_preshow()`. |

---

## Beta — Active Issues (v5.4.0-beta2)

These are tracked on the roadmap and may affect demos or daily use:

| Issue | Detail | Workaround |
|-------|--------|------------|
| **Python bridge JSON int args** | On the **JSON wire path** (`vg/python/use_typed_protocol = false`), integer literals in `Array(0, 5)` PyCall args arrive in Python as `float`. | New projects default to **typed msgpack** (`true`). If you disabled it, re-enable or wrap with `CInt()`. |
| **Unhandled errors corrupt state** | Some unhandled runtime errors can leave the app in a bad state instead of failing cleanly. | Use `Try/Catch` or `On Error` around risky blocks during development. |
| **Double-click ignores existing `.tscn` signal connections** | Form Designer double-click may not respect pre-wired Godot signals. | Wire handlers via VG naming convention (`btnOK_Click`) in `.vg` instead. |
| **Phantom button double-press on blocking async** | Blocking async calls may duplicate button press events. | Avoid long blocking work in click handlers; use `Await` patterns. |
| **Form Designer bugs** | Classic Form Designer has known UI issues; **UI Forms** replacement is experimental. | Enable UI Forms via `vg/enable_experimental_plugins` or build forms manually. |
| **MovingFilledRects checksum drift** | Draw benchmark moving workload frame count differs slightly from GDScript. | Static draw workloads use full checksum verification. |

### Documented but not fully implemented (reference audit, Sep 2026)

These appear in the Language Reference or GODOT_FUNCTIONS_REFERENCE but are **not** complete runtime/parser features. Do not generate workarounds in game code — fix the engine or use the documented alternative.

| Feature | Status | Use instead |
|---------|--------|-------------|
| **`Using … End Using`** | Not parsed | Explicit `Close` / `Try/Finally` cleanup |
| **`ConnectSignal` / `DisconnectSignal`** | Deprecated names | `Connect()` / `Disconnect()` |
| **`shutdown()` global** | Wrong — instance method only | `bridge.shutdown()` on `PyBridgeFacade` |
| **`Speaker.Bus.*`** | Compile-time alias only | `Speaker.Volume`, `Speaker.Mute`, etc. |
| **`DataFile` / `LoadData` in audit** | Statement-level ops (work) | Not global builtins — audit allowlists them |

Full audit: [`docs/audit/reference_dispatch_report.md`](audit/reference_dispatch_report.md). Roadmap items R1–R8: [`ROADMAP.md`](../ROADMAP.md).

Report new issues: [GitHub Issues](https://github.com/xgreenrx-star/VisualGasic/issues)

---

## ~~Critical — Stub / Skeleton Classes~~ (Resolved in v3.2)

| Class | File | Status | Detail |
|-------|------|--------|--------|
| **VGGpu** | `src/visual_gasic_gpu.cpp` | ✅ **Implemented** | 19 bound methods: VectorAdd/Sub/Mul/Div, DotProduct, Length, Normalize, Scale, Sum/Min/Max/Average, Abs/Clamp/Lerp, Initialize, GetBackend, GetInfo, HasGpu. CPU fallback for headless/CI. |
| **VGEcs** | `src/visual_gasic_ecs.cpp` | ✅ **Implemented** | 18 bound methods: CreateEntity, DestroyEntity, AddComponent, GetComponent, HasComponent, RemoveComponent, SetComponent, Query, QueryExclude, Update, Clear, Serialize, Deserialize, GetDebugInfo, GetEntityInfo, RegisterComponentType, HasComponentType, GetComponentTypes. Dictionary-based components. |

> Both classes are registered in ClassDB and reachable via VG aliases
> (`VGGpu`, `VGEcs`, `Gpu`, `ECS`).

---

## ~~High — Core Language Bugs~~ (Resolved in v3.6–v4.1)

| # | Bug | Status | Fix Version |
|---|-----|--------|-------------|
| ~~1~~ | ~~Negative `For` step~~ | ✅ **Fixed** | v3.6 — Compiler now emits `>=` for negative step, `<=` for positive. Runtime branch for non-constant step. |
| ~~2~~ | ~~`Print #N` file I/O~~ | ✅ **Fixed** | v3.6 — Compiler emits `OP_PRINT_FILE`; VM looks up file handle in `open_files` map and calls `store_string()`. |
| ~~3~~ | ~~`Try/Catch` + `Err.Raise`~~ | ✅ **Fixed** | v3.8 — `OP_TRY_BEGIN`/`OP_TRY_END` with `OP_ERR_RAISE` routing to catch block via `handle_runtime_error()`. |
| ~~4~~ | ~~`On Error GoTo` + `Err.Raise`~~ | ⚠️ **Partial** | v3.8 — Works in AST interpreter mode. Bytecode VM falls back to AST for label jumps. |
| ~~5~~ | ~~`STMT_TASK_RUN` not compiled~~ | ✅ **Fixed** | v3.7 — `Task.Run`, `Parallel For`, and `Parallel Section` now emit bytecode (body compiled inline). |

---

## Medium — Runtime / VM Bugs

| # | Bug | Detail | Workaround |
|---|-----|--------|------------|
| 6 | **Dictionary `.Count` property** | ✅ **Fixed** in bytecode VM `OP_GET_MEMBER` — returns `.size()` for Dictionary.Count. | Use `.Count` or `.Count()`. |
| 7 | **Dictionary `Keys()` indexing** | `keys = d.Keys()` then `keys(i)` returns `[]` instead of the key string. The returned Godot Array is not bridged for VG `()` indexing. | Iterate with `For Each k In d.Keys()`. |
| 8 | **`ToByteArray()`** | `VGMemoryBuffer.ToByteArray()` returns a `PackedByteArray` that VG cannot consume as a VG array. Architectural limitation. | Use `PeekByte`/`PokeByte` for byte-level access. |
| 10 | **Task scope cloning** | `Task.RunAsync` deep-clones variables. Mutations in the worker are lost when the parent restores its scope. By design — VG uses isolated thread scopes. | Read results via `task.Result`; avoid shared variables. |
| 11 | **Thread + scene-tree crash** | Worker threads crash if they access Godot's scene tree (e.g. `Print`). Fundamental Godot limitation — scene tree is not thread-safe. | Do not call `Print`, node accessors, or any scene-tree API from worker threads. |

---

## ~~Low — Language Gaps~~ (Mostly Resolved)

| # | Bug | Status | Fix Version |
|---|-----|--------|-------------|
| ~~9~~ | ~~Variable shadowing~~ | ✅ **Fixed** | v3.6 — Bytecode compiler allocates local slots via `OP_SET_LOCAL`, separate from globals. |
| ~~12~~ | ~~Local `Const`~~ | ✅ **Fixed** | v3.8 — Parser's `parse_statement()` now handles `Const` inside Sub/Function bodies. |
| ~~13~~ | ~~`0x` hex literals~~ | ✅ **Fixed** | v3.6 — Tokenizer recognizes `0x` prefix in addition to `&H`. |
| ~~14~~ | ~~Inline `Sub()` lambdas~~ | ✅ **Fixed** | v3.7 — Parser recognizes `Sub` as lambda keyword; handles block `Sub(params) ... End Sub`. |
| ~~15~~ | ~~Division by zero~~ | ✅ **Fixed** | v3.6 — VM's `OP_DIV`, `OP_IDIV`, `OP_MOD` all check for zero and raise error code 11. |
| 16 | **`"Task"` reserved word** | ⚠️ Still open | `Task` is tokenized as a keyword; `Dim task As New VGTask` fails. Use a different variable name. |

---

## Summary

| Severity | Total | Fixed | Open |
|----------|:-----:|:-----:|:----:|
| Beta7 language fixes | 2 | 2 | 0 |
| Beta6 language fixes | 6 | 6 | 0 |
| Beta active (IDE/workflow) | 5 | 0 | 5 |
| Critical (stubs) | 2 | 2 | 0 |
| High (language) | 5 | 4 | 1 partial |
| Medium (runtime) | 6 | 0 | 6 |
| Low (gaps) | 5 | 4 | 1 |
| **Total tracked** | **29** | **16** | **13** |

---

## Notes

- **v3.0 / v3.1 class construction** was broken because `ClassDB::can_instantiate()`
  returned `false` for GDExtension classes registered after v2.10.  
  **Fixed in v3.1** by routing all `VG*` class names through the alias
  table (bypasses `can_instantiate` check).

- **`VGCollection.Count()`** and **`VGTaskRunner.Count()`** were only registered
  as properties, not methods.  
  **Fixed in v3.1** by adding `ClassDB::bind_method(D_METHOD("Count"), …)`
  bindings.

- **VB6 `Array()` function** was not handled in the bytecode VM's `OP_CALL`
  dispatcher — it worked in AST interpreter mode but silently returned NIL
  in bytecode mode.  
  **Fixed in v3.2** by adding an `Array()` handler that returns the evaluated
  argument list as a Godot Array.

- Regression suite: `test_proj/test_suite/` and CI gates — **916/916** VG assertions pass as of v5.4.0-beta2 (139 runnable files + 1 data fixture via GDScript harness).
