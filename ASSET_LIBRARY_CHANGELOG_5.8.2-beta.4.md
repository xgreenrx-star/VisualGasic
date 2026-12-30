# VisualGasic 5.8.2 Beta 4 — Asset Library changelog

- `ex.Message` is filled in `Catch` blocks; `Throw "text"`,
  `Throw New Exception("text")` and a bare `Throw` rethrow work.
- Lambdas capture the local variables of the procedure that creates them.
- Fixed `GoSub` / `Return`, `Array.Add`, and `For Each` over a `Collection`.
- Added the `TAU` constant.
- Godot's Attach Script dialog accepts `.vg` files.

Requires Godot 4.6.1 or later. Back up your project and replace the whole
`addons/visual_gasic/` folder to pick up the new native binaries.
