# VisualGasic 5.8.2 Beta 2

This public beta improves VisualGasic's compatibility with Godot and fixes
compiler and runtime bugs. It is not the stable VG6 release.

## What's new

- **Godot integration:** Better support for script inheritance and construction,
  static methods, engine constants and enums, typed arguments and returns,
  and Godot methods that take callables.
- **Compiler and runtime fixes:** Qualified calls now resolve to the intended
  module. Indexed calls, event handlers, and asynchronous return values work
  more consistently across execution modes. Bytecode is prepared before the
  first interactive call.
- **Collections and names:** Optional collection defaults no longer share
  mutable values across calls. The compiler preserves declared names and
  handles keyword-like identifiers and `For Each` over constant arrays.
- **Regression coverage:** Added tests for these behaviors, including
  `AddressOf` with `SortCustom`, typed array returns, and engine enum names
  that overlap with local declarations.
- **Sample projects:** The two Brotato samples import assets on one thread
  to avoid a [Godot editor crash](https://github.com/godotengine/godot/issues/111039)
  when it imports multiple fonts at once. This only changes editor imports
  in those samples, not game performance or other projects.

## Upgrading

Back up your project and close Godot before replacing the entire
`addons/visual_gasic/` folder. These fixes require the new native binaries.
Use the installer for your platform, or the Asset Library ZIP if you already
have Godot 4.6.1 or later. Offline installers and `SHA256SUMS` are also provided.

See [known limitations](https://github.com/xgreenrx-star/VisualGasic/blob/v5.8.2-beta.2/docs/KNOWN_ISSUES.md).
