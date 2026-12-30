# Introduction to VisualGasic

## What is VisualGasic?

**VisualGasic** is a scripting language for Godot 4.6.1+ with VB-inspired syntax. Its `.vg` scripts attach to Godot nodes and work with the usual Godot scene, resource, import, editor, and export workflows. The language includes selected VB-style conveniences and integrates with Godot's editor; the legacy Form Designer and standalone shell are experimental Alpha. See [VG IDE Alpha](../manual/VG_IDE_ALPHA.md) for its scope and enable setting.

> **VisualGasic is not a VB6 clone.** Existing VB6 projects are not drop-in compatible. Port code selectively and check the [migration guide](../guides/MIGRATION_GUIDE.md) and [known issues](../KNOWN_ISSUES.md).

## Why VisualGasic?

### Godot-first workflow

Use Godot's native scene and resource workflow, including imported assets, editor-authored levels, nodes, signals, physics, and animation. The [Godot-authored platformer sample](../../samples/demos/2D_Games/Platformer_Godot/) demonstrates these tools with `.vg` scripts. DATA statements, BASIC-style drawing, and code-built scenes are optional approaches, not requirements.

VisualGasic adds `.vg` script support and optional editor conveniences. Signal connections can be authored in Godot or handled with supported VG event-handler naming conventions; neither approach is mandatory.

### Language and editor features

VisualGasic uses VB-inspired syntax such as `Dim`, `Sub`, `If`, and `For`, with selected modern additions. Feature support varies by construct and context; use the [modern feature guide](../guides/MODERN_FEATURES.md) and [known issues](../KNOWN_ISSUES.md) rather than assuming full VB6 or VB.NET compatibility.

The plugin integrates with Godot's editor for VG scripting and related panels. Experimental or mothballed tools are identified in the [IDE status guide](../manual/VG_IDE_ALPHA.md).

### Performance

Performance depends on the workload and execution path. Consult the [published benchmark results](../../BENCHMARK_PUBLISHED_RESULTS.md) for measured workloads; microbenchmark results do not predict whole-game performance.

### Example

Attach a `.vg` script to a Godot node and use normal lifecycle methods:

```vb
' Hello.vg
Sub _Ready()
    Print "Hello from VisualGasic"
End Sub
```

## Project Structure

A VisualGasic project contains:

| File Type | Purpose |
|-----------|---------|
| `project.godot` | Godot project configuration |
| `.vg` files | Your VisualGasic source code |
| `.tscn` files | Scenes (forms, levels, characters, UI) |
| `addons/visual_gasic/` | The VisualGasic engine (GDExtension) |
| Assets | Images (`.png`, `.svg`), Audio (`.wav`, `.ogg`), Fonts |

## Your First Script

```vb
' Member variables
Dim Speed As Integer
Dim PlayerName As String

' Called when the node enters the scene tree
Sub _Ready()
    Speed = 400
    PlayerName = "Hero"
    Print "Ready to play!"
End Sub

' Called every frame
Sub _Process(delta)
    If Input.IsKeyPressed(KEY_RIGHT) Then
        Me.Position = Me.Position + Vector2(Speed * delta, 0)
    End If
End Sub
```

## Getting Started

Ready to dive in? Here's your path:

0. **[Quick Start](QUICK_START.md)** — Forms, 2D, and Narcea in one guide
1. **[Installation](installation.md)** — Set up VisualGasic in under 2 minutes
2. **[Nodes and Scenes](nodes_and_scenes.md)** — Understand Godot's building blocks
3. **[Scripting](scripting.md)** — Write your first VisualGasic code
4. **[Signals](signals.md)** — Handle events and user input

Also: [Get Started Guide](../guides/GET_STARTED.md) (installers + learning paths) · [Language Reference](../VisualGasic_Language_Reference.md).