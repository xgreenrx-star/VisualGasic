# VB6 legacy projects — language vs importer

VisualGasic's `.vg` language is an option for developers porting selected VB6 logic: it has familiar constructs such as `Sub`, `Function`, and `Dim`, but it is not a drop-in VB6 runtime.

Bulk import of `.vbp`, `.frm`, `.bas`, and `.cls` project trees is **not part of the current v5.8.2-beta.3 release**. The importer was retired from the main distribution; any community-plugin work is separate and must be checked against that plugin's current status and documentation.

If an older build shows **Import VB6 Project...** or **Import VB6 Form...**, do not assume those commands are part of the current supported workflow.

## Recommended workflow

1. **Port selectively** — map forms to Godot scenes and controls, then adapt logic to `.vg`. See [Migration Guide](MIGRATION_GUIDE.md).
2. **Use Godot projects and samples** — start from the native editor workflow rather than expecting an automatic project conversion.
3. **Check importer status separately** — use a community importer only if its maintainers publish a compatible build and instructions.

## Control mapping (reference)

When porting by hand or using the community plugin, common VB6 controls map roughly as follows:

| VB6 Control | VisualGasic / Godot |
| :--- | :--- |
| `Form` | `Window` or scene root (see [WINFORMS_FORM_GUIDE.md](../WINFORMS_FORM_GUIDE.md)) |
| `CommandButton` | `Button` |
| `TextBox` | `LineEdit` / `TextEdit` |
| `Label` | `Label` |
| `CheckBox` | `CheckBox` |
| `OptionButton` | `CheckBox` (radio) or `OptionButton` |
| `ListBox` | `ItemList` |
| `PictureBox` | `TextureRect` |
| `Frame` | `Panel` |
| `Timer` | `Timer` (`Interval` in ms) |

Twips-to-pixels (15:1) applies when converting legacy layout numbers by hand.

## Related docs

- [Migration Guide](MIGRATION_GUIDE.md) — syntax and architecture differences
- [VB6 Importer Plugin Manual](../community_plugins/VB6_IMPORTER_PLUGIN_MANUAL.md) — optional plugin scope
- [VG IDE Alpha](../manual/VG_IDE_ALPHA.md) — legacy Form Designer vs Godot-first workflow
- [Godot Programming Manual § Legacy VB6](../GODOT_PROGRAMMING_MANUAL.md) — same importer policy in the long manual
