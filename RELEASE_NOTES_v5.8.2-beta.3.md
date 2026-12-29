# VisualGasic 5.8.2 Beta 3

This public beta fixes two bugs. It is not the stable VG6 release.

If you use 5.8.2 Beta 2, please upgrade.

## What's fixed

- **Creating Godot objects:** `Label.new()` failed if you also had a variable
  named `label`. The same happened with `Tree`, `Button`, `Window` and other
  Godot class names. It now creates the Godot object. A variable that holds a
  loaded script still runs that script's `new()`. This bug started in Beta 2.
- **Searching lists for names:** `Array.Has`, `IndexOf`, `Contains` and
  `Unique` did not match a node name or group name against ordinary text.
  For example, `["Shell"].Has(node.Name)` returned `False`. It now returns
  `True`.

## Upgrading

Back up your project and close Godot before replacing the entire
`addons/visual_gasic/` folder. These fixes require the new native binaries.
Use the installer for your platform, or the Asset Library ZIP if you already
have Godot 4.6.1 or later. Offline installers and `SHA256SUMS` are also provided.

See [known limitations](https://github.com/xgreenrx-star/VisualGasic/blob/v5.8.2-beta.3/docs/KNOWN_ISSUES.md).
