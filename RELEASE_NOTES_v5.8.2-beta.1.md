# VisualGasic 5.8.2 Beta 1

Correctness bug-fix beta on top of 5.8.1-beta.1. This remains a public beta,
not stable VG6. Back up projects, close Godot, and replace the entire
`addons/visual_gasic/` folder when upgrading. These fixes are in the native
runtime and require the new binaries.

## Fixed

- **`GoTo` that leaves `Try` or `Catch` runs `Finally`.** Each exited
  `Finally` runs once, innermost first, and then control reaches the label.
  A jump that stays in the same protected region does not run `Finally`
  early. A jump into a deeper region, a different `Try`, or a different
  phase (body, `Catch`, or `Finally`) raises error 5, `GoTo cannot enter a
  protected region`. The AST walker and the bytecode interpreter agree.
  Regression: `test_sem_c4_goto_finally.vg`.
- **Array parameters keep their name.** A parameter written `name()` was
  dropped from the signature. Regression coverage is in the array-parameter
  suite.
- **Integer-array fusion no longer treats an untyped element as Integer.**
  A `For Each` sum of Doubles could truncate (`8` became `6`) because loop
  fusion assumed a proven integer buffer.
- **Published integer arrays match the AST interpreter.** A private packed
  integer buffer stays packed only when the compiler can prove the array is
  never published. An assignment, `IIf`, `Choose`, `Print`, `TypeOf`, or a
  lambda that returns the array shares that object, and a later store such
  as `1.5` stays `1.5` through every name that holds it.

## Known limitations

- `Raise` inside `Finally` with `On Error Resume Next` still differs: the
  AST walker aborts with runtime error 5020, and bytecode handles it.
- Dual-import of the same procedure name (`Twin`) still binds the first
  import.
- MemoryBuffer indexed ByRef write-back still raises error 5. Direct
  `buf(i) = n` stores.
- `Declare` array parameters such as `s() As Byte` are still a parse error.
  There is no FFI rule for passing a byte array as a pointer.
- Procedures that contain `Try` stay on the bytecode interpreter. Tier-2
  does not lower `Try`, so a `VG_JIT=3` request is not native execution.

The return-later list is
[`docs/KNOWN_ISSUES.md`](https://github.com/xgreenrx-star/VisualGasic/blob/main/docs/KNOWN_ISSUES.md).

## Validation

Local, Linux x86-64, Godot 4.6.1, before this tag:

- Runtime suite: 315 files, 2,757 assertions passed, zero failures.
- `test_sem_c4_goto_finally.vg`: 53 assertions passed under forced AST,
  `VG_JIT=0`, the default, and `VG_JIT=3`. Body procedures were `path=ast`
  or `path=bytecode`. No native path was logged.
- C4 fixture gate 16/16 on that same editor build.

The tag `v5.8.2-beta.1` runs the release workflow, which builds the
Linux, Windows, macOS, and Web binaries and packages the installers and
Asset Library zip.
