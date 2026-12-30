# VisualGasic Tutorials Collection
*Learn VisualGasic step by step with comprehensive tutorials*

## 🌐 Pass 1-5 Namespace Reference (v5.2)

Short, runnable `.vg` programs demonstrating the new plain-English Godot
wrapper namespaces. Each one runs headless. Pair this with the
`_pass{3,4,5}_smoke.vg` files under `test_proj/` for the full verb surface.

| File | Pass | Namespaces |
| --- | --- | --- |
| [camera_sound_tutorial.vg](camera_sound_tutorial.vg) | 2 | `Camera`, `Sound`, `Speaker` |
| [animation_tutorial.vg](animation_tutorial.vg) | 3 | `Animation` + auto-signal wiring |
| [physics_ray_nav_tutorial.vg](physics_ray_nav_tutorial.vg) | 3 | `Physics`, `Ray`, `Nav` |
| [cell_tutorial.vg](cell_tutorial.vg) | 3 | `Cell` (TileMap) |
| [screen_sensor_tutorial.vg](screen_sensor_tutorial.vg) | 4 | `Screen`, `Sensor` |
| [joypad_touch_tutorial.vg](joypad_touch_tutorial.vg) | 4 | `Joypad`, `Touch` |
| [permission_gps_steps_tutorial.vg](permission_gps_steps_tutorial.vg) | 4 | `Permission`, `GPS`, `Steps` |
| [crypto_tutorial.vg](crypto_tutorial.vg) | 5 | `Crypto` |
| [theme_js_tutorial.vg](theme_js_tutorial.vg) | 5 | `Theme`, `JS` |
| [shader_skeleton_video_tutorial.vg](shader_skeleton_video_tutorial.vg) | 5 | `Shader`, `Skeleton`, `Bone`, `Video` |

Tip: namespace members can be read without parens — `Print Screen.Width`
compiles to the same `OP_CALL` as `Print Screen.Width()`.

---

## Tutorial Index

- [Tutorial 1: Hello World](#tutorial-1-hello-world---your-first-program)
- [Tutorial 2: Variables and Data Types](#tutorial-2-variables-and-data-types)
- [Your First 2D Game](../docs/tutorials/your_first_2d_game.md)
- [Pong Game](../docs/tutorials/GAME_DEVELOPMENT.md)
- [Saving and Loading Data](../docs/tutorials/io_and_saving.md)

---

## Tutorial 1: Hello World - Your First Program

### Introduction

VisualGasic scripts run on Godot nodes. This example writes a greeting to the
Godot Output panel; it is not a VB.NET console application.

### Step 1: Setting Up Your First Project

1. Open Godot 4.6.1+ and create an empty project.
2. Copy the release's `addons/visual_gasic/` directory into the project and
   enable **VisualGasic** under **Project → Project Settings → Plugins**.
3. Create a scene with a `Node` root and save it as `main.tscn`.
4. Select the root, click **Attach Script**, set **Language** to
   **VisualGasic** and **Path** to `res://hello.vg`, and click **Create**.
   Replace the template with the listing below and save the scene. (In
   VisualGasic 5.8.2-beta.3 and earlier the dialog rejects `.vg`; save the file
   from a text editor and attach it with **Inspector → Script → Load...**.)

### Step 2: Understanding the Code Structure

Replace the script contents with:

```vb
Extends Node
Option Explicit

Sub _Ready()
    Print "Hello, World!"
    Print "Welcome to VisualGasic!"
End Sub
```

A single quote starts a comment. `Sub` defines a procedure, and `_Ready` runs
when the node enters the scene tree. `Print` writes to Godot's Output panel.
`Option Explicit` asks for explicit variable declarations.

### Step 3: Running Your Program

Press **F6** to run the current scene. The two lines appear in the **Output**
panel. To run with **F5**, choose `main.tscn` as the project's main scene when
Godot prompts you. For interactive input, add Godot controls or use Input Map
actions rather than .NET's `Console.ReadLine()`.

### Practice Exercises

1. Change the greeting.
2. Add a third `Print` statement.
3. Add a Label node and explore the [2D game tutorial](../docs/tutorials/your_first_2d_game.md).

---

## Tutorial 2: Variables and Data Types

### Introduction

Variables store values. A `Dim` declaration can include a type and an initial
value; module-level variables remain available to the script's procedures.

### What You'll Learn

Declare and initialize values, convert text to numbers, use procedure and
module scope, and choose constants and descriptive names.

### Step 1: Basic Variable Declaration

Create another Node scene and attach a new VisualGasic script to its root, as
above. Replace the template with:

```vb
Extends Node
Option Explicit

Dim visits As Integer = 0

Sub _Ready()
    Dim playerName As String = "Ada"
    Dim score As Integer = 42
    Dim speed As Single = 3.5
    Dim active As Boolean = True
    Dim numberText As String = "12.5"
    Dim number As Double = Val(numberText)

    visits = visits + 1
    Print "Player: " & playerName
    Print "Score: " & Str(score)
    Print "Speed: " & Str(speed)
    Print "Active: " & Str(active)
    Print "Converted: " & Str(number)
    Print "Visits: " & Str(visits)
End Sub
```

### Step 2: Data Types Reference

The example uses `Integer` for whole values, `Single` and `Double` for
fractional numbers, `String` for text, and `Boolean` for true/false state.

### Step 3: Variable Initialization

A declaration can assign an initial value with `=`. In the example, `visits`
starts at zero and is incremented each time `_Ready` runs.

### Step 4: Type Conversion

`Val` reads a numeric value from text, `Str` formats a number, and `&`
concatenates strings. Validate external input before treating it as game data.

### Step 5: Variable Scope and Lifetime

Variables declared inside `_Ready` are local to that procedure; `visits` is
script-level state and can also be accessed by other procedures on the node.

### Step 6: Constants and Read-Only Variables

Use `Const` for a fixed value and descriptive names for state you intend to
change. For example, inside a procedure:

```vb
Const MAX_LIVES As Integer = 3
Dim lives As Integer = MAX_LIVES
Print "Lives: " & Str(lives)
```

### Step 7: Practical Examples

Adapt the example above to display a player's name, score, and remaining lives.
Use `Val` when numeric input arrives as text; keep the original text if you
need to validate it first.

### Best Practices for Variables

Choose descriptive names and keep temporary values local when they are not
needed elsewhere.

### Common Pitfalls to Avoid

Do not assume text input is valid just because it has been converted; validate
it according to the range and format your application needs.

### Practice Exercises

1. Add a variable for a player's remaining lives.
2. Convert a temperature using arithmetic and print the result.
3. Move a variable to script scope and read it from a second Sub.

### Summary

You have declared, initialized, converted, and displayed values in a VG script.

### Next Tutorial

Continue with [Your First 2D Game](../docs/tutorials/your_first_2d_game.md) to
use nodes and input, or [Saving and Loading Data](../docs/tutorials/io_and_saving.md)
to persist state.
