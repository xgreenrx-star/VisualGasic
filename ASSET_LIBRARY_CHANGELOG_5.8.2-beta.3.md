# VisualGasic 5.8.2 Beta 3 — Asset Library changelog

- Fixed `Label.new()` and other Godot constructors failing when a variable has
  the same name in different letter case.
- Fixed `Has`, `IndexOf`, `Contains` and `Unique` not matching node or group
  names against text.

Requires Godot 4.6.1 or later. Back up your project and replace the whole
`addons/visual_gasic/` folder to pick up the new native binaries.
