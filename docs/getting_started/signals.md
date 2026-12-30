# Signals and Events

Godot nodes emit **signals** when something happens — a button is pressed, a timer finishes, a body enters an area. VisualGasic supports VB-style handler-name auto-wiring for supported controls and signals, alongside Godot's normal editor and code-based connections.

## VB6-Style Auto-Wiring (Recommended)

For supported controls, one option is **auto-wiring**: name a subroutine `ControlName_EventName()` and the plugin can connect the matching signal.

```vb
' Button click — just name it btnPlay_Click and it works
Sub btnPlay_Click()
    StartGame
End Sub

' Timer event
Sub Timer1_Timer()
    UpdateScore
End Sub

' TextBox change
Sub txtName_Change()
    Print "Name changed to: " & txtName.Text
End Sub
```

When the control and event match the supported naming convention, the connection can be inferred from the handler name. You can also create signal connections in Godot's Node dock or with `Connect` in code.

### Common Event Patterns

| Sub Name | When Fired |
|----------|------------|
| `btnName_Click()` | Button is clicked |
| `btnName_MouseEnter()` | Mouse enters button area |
| `btnName_MouseExit()` | Mouse leaves button area |
| `Timer1_Timer()` | Timer interval fires |
| `txtName_Change()` | TextBox content changes |
| `lstItems_Click()` | ListBox item is selected |
| `cboOptions_Change()` | ComboBox selection changes |
| `Form_Load()` | Form/scene is loaded |
| `Form_Resize()` | Form/scene is resized |

## Creating Controls with Code

You can create controls dynamically. The optional 4th argument to `CreateButton` is the Sub name connected to `pressed`:

```vb
' Create a button at (100, 50) and wire pressed → OnPlayClicked
CreateButton "Play", 100, 50, "OnPlayClicked"

Sub OnPlayClicked()
    Print "Let's go!"
End Sub
```

For designer-placed controls, prefer the naming convention (`Sub btnPlay_Click()`) instead of a string callback.

## Connecting Godot Signals

For standard Godot nodes (not VG controls), you can connect signals in two ways:

### In the Editor

1. Select a node (e.g., Timer) in the Scene dock.
2. Go to the **Node** tab (next to Inspector).
3. Double-click the signal (e.g., `timeout()`).
4. Connect it to your VisualGasic script.

### In Code

```vb
Sub _Ready()
    Connect timer, "timeout", "OnTimerDone"
    Connect btn, "pressed", "OnBuy", offerIndex
    Connect timer, "timeout", Lambda() => Print("tick")
    Dim fn = Lambda() => HandlePress()
    Connect btn, "pressed", fn
End Sub

Sub OnTimerDone()
    Print "Timer finished!"
End Sub
```

`Connect` takes a source node, signal name, and handler. The handler is a method name (`String`), an inline `Lambda`, or a `Lambda` stored in a variable. Extra arguments after the handler are bound and passed after the signal's own arguments.

## Next Steps

- **[VisualGasic Language Reference](../VisualGasic_Language_Reference.md)** — Complete language manual
- **[Controls Reference](../reference/CONTROLS_REFERENCE.md)** — Documented controls and their events
- **[Builtin Functions Reference](../reference/BUILTIN_FUNCTIONS_REFERENCE.md)** — Built-in functions and statements
