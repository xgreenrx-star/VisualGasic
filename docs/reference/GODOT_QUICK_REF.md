# Godot Functions Quick Reference

Essential Godot functions for VisualGasic game development. Current public beta: **v5.8.2-beta.3** (Godot 4.6.1+; tested on 4.7.2). Geometry types are in the [Programmer's Reference](../VisualGasic_Language_Reference.md).


## Table of Contents

- [🎮 Common Functions](#common-functions)
  - [1. GetNode(path) - Access scene nodes](#1-getnodepath-access-scene-nodes)
  - [2. IsActionPressed(action) - Check input](#2-isactionpressedaction-check-input)
  - [3. GetDeltaTime() - Frame timing](#3-getdeltatime-frame-timing)
  - [4. GetPosition() / SetPosition() - Node position](#4-getposition-setposition-node-position)
  - [5. IsOnFloor() - Physics check](#5-isonfloor-physics-check)
  - [6. GetVelocity() / SetVelocity() - Physics movement](#6-getvelocity-setvelocity-physics-movement)
  - [7. EmitSignal(name) - Signal events](#7-emitsignalname-signal-events)
  - [8. LoadScene(path) - Load scenes](#8-loadscenepath-load-scenes)
  - [9. Deg2Rad(degrees) - Angle conversion](#9-deg2raddegrees-angle-conversion)
  - [10. GetFPS() - Performance monitoring](#10-getfps-performance-monitoring)
- [📋 Quick Categories](#quick-categories)
  - [Scene/Node](#scenenode)
  - [Input](#input)
  - [Timing](#timing)
  - [Transform](#transform)
  - [Physics (CharacterBody2D)](#physics-characterbody2d)
  - [Scene Management](#scene-management)
  - [Signals](#signals)
  - [Math](#math)
  - [Rendering](#rendering)
  - [Engine](#engine)
  - [Singletons (Direct Access)](#singletons-direct-access)
  - [Enum Constants](#enum-constants)
- [🎯 Common Patterns](#common-patterns)
  - [Basic Movement](#basic-movement)
  - [Physics Movement](#physics-movement)
  - [Node Access](#node-access)
  - [Scene Loading](#scene-loading)
  - [Input Handling](#input-handling)
  - [Angle Rotation](#angle-rotation)
  - [Smooth Movement](#smooth-movement)
- [🔑 Key Codes Reference](#key-codes-reference)
- [🎨 Mouse Buttons](#mouse-buttons)
- [⚙️ Common Actions (project.godot)](#common-actions-projectgodot)
- [💡 Best Practices](#best-practices)
- [🚀 Complete Game Loop Example](#complete-game-loop-example)
  - [💡 Tips](#tips)


## Table of Contents

- [🎮 Common Functions](#common-functions)
  - [1. GetNode(path) - Access scene nodes](#1-getnodepath-access-scene-nodes)
  - [2. IsActionPressed(action) - Check input](#2-isactionpressedaction-check-input)
  - [3. GetDeltaTime() - Frame timing](#3-getdeltatime-frame-timing)
  - [4. GetPosition() / SetPosition() - Node position](#4-getposition-setposition-node-position)
  - [5. IsOnFloor() - Physics check](#5-isonfloor-physics-check)
  - [6. GetVelocity() / SetVelocity() - Physics movement](#6-getvelocity-setvelocity-physics-movement)
  - [7. EmitSignal(name) - Signal events](#7-emitsignalname-signal-events)
  - [8. LoadScene(path) - Load scenes](#8-loadscenepath-load-scenes)
  - [9. Deg2Rad(degrees) - Angle conversion](#9-deg2raddegrees-angle-conversion)
  - [10. GetFPS() - Performance monitoring](#10-getfps-performance-monitoring)
- [📋 Quick Categories](#quick-categories)
  - [Scene/Node](#scenenode)
  - [Input](#input)
  - [Timing](#timing)
  - [Transform](#transform)
  - [Physics (CharacterBody2D)](#physics-characterbody2d)
  - [Scene Management](#scene-management)
  - [Signals](#signals)
  - [Math](#math)
  - [Rendering](#rendering)
  - [Engine](#engine)
  - [Singletons (Direct Access)](#singletons-direct-access)
  - [Enum Constants](#enum-constants)
- [🎯 Common Patterns](#common-patterns)
  - [Basic Movement](#basic-movement)
  - [Physics Movement](#physics-movement)
  - [Node Access](#node-access)
  - [Scene Loading](#scene-loading)
  - [Input Handling](#input-handling)
  - [Angle Rotation](#angle-rotation)
  - [Smooth Movement](#smooth-movement)
- [🔑 Key Codes Reference](#key-codes-reference)
- [🎨 Mouse Buttons](#mouse-buttons)
- [⚙️ Common Actions (project.godot)](#common-actions-projectgodot)
- [💡 Best Practices](#best-practices)
- [🚀 Complete Game Loop Example](#complete-game-loop-example)
  - [💡 Tips](#tips)


## Table of Contents

- [🎮 Common Functions](#common-functions)
  - [1. GetNode(path) - Access scene nodes](#1-getnodepath-access-scene-nodes)
  - [2. IsActionPressed(action) - Check input](#2-isactionpressedaction-check-input)
  - [3. GetDeltaTime() - Frame timing](#3-getdeltatime-frame-timing)
  - [4. GetPosition() / SetPosition() - Node position](#4-getposition-setposition-node-position)
  - [5. IsOnFloor() - Physics check](#5-isonfloor-physics-check)
  - [6. GetVelocity() / SetVelocity() - Physics movement](#6-getvelocity-setvelocity-physics-movement)
  - [7. EmitSignal(name) - Signal events](#7-emitsignalname-signal-events)
  - [8. LoadScene(path) - Load scenes](#8-loadscenepath-load-scenes)
  - [9. Deg2Rad(degrees) - Angle conversion](#9-deg2raddegrees-angle-conversion)
  - [10. GetFPS() - Performance monitoring](#10-getfps-performance-monitoring)
- [📋 Quick Categories](#quick-categories)
  - [Scene/Node](#scenenode)
  - [Input](#input)
  - [Timing](#timing)
  - [Transform](#transform)
  - [Physics (CharacterBody2D)](#physics-characterbody2d)
  - [Scene Management](#scene-management)
  - [Signals](#signals)
  - [Math](#math)
  - [Rendering](#rendering)
  - [Engine](#engine)
  - [Singletons (Direct Access)](#singletons-direct-access)
  - [Enum Constants](#enum-constants)
- [🎯 Common Patterns](#common-patterns)
  - [Basic Movement](#basic-movement)
  - [Physics Movement](#physics-movement)
  - [Node Access](#node-access)
  - [Scene Loading](#scene-loading)
  - [Input Handling](#input-handling)
  - [Angle Rotation](#angle-rotation)
  - [Smooth Movement](#smooth-movement)
- [🔑 Key Codes Reference](#key-codes-reference)
- [🎨 Mouse Buttons](#mouse-buttons)
- [⚙️ Common Actions (project.godot)](#common-actions-projectgodot)
- [💡 Best Practices](#best-practices)
- [🚀 Complete Game Loop Example](#complete-game-loop-example)
  - [💡 Tips](#tips)


## Table of Contents

- [🎮 Common Functions](#common-functions)
  - [1. GetNode(path) - Access scene nodes](#1-getnodepath-access-scene-nodes)
  - [2. IsActionPressed(action) - Check input](#2-isactionpressedaction-check-input)
  - [3. GetDeltaTime() - Frame timing](#3-getdeltatime-frame-timing)
  - [4. GetPosition() / SetPosition() - Node position](#4-getposition-setposition-node-position)
  - [5. IsOnFloor() - Physics check](#5-isonfloor-physics-check)
  - [6. GetVelocity() / SetVelocity() - Physics movement](#6-getvelocity-setvelocity-physics-movement)
  - [7. EmitSignal(name) - Signal events](#7-emitsignalname-signal-events)
  - [8. LoadScene(path) - Load scenes](#8-loadscenepath-load-scenes)
  - [9. Deg2Rad(degrees) - Angle conversion](#9-deg2raddegrees-angle-conversion)
  - [10. GetFPS() - Performance monitoring](#10-getfps-performance-monitoring)
- [📋 Quick Categories](#quick-categories)
  - [Scene/Node](#scenenode)
  - [Input](#input)
  - [Timing](#timing)
  - [Transform](#transform)
  - [Physics (CharacterBody2D)](#physics-characterbody2d)
  - [Scene Management](#scene-management)
  - [Signals](#signals)
  - [Math](#math)
  - [Rendering](#rendering)
  - [Engine](#engine)
  - [Singletons (Direct Access)](#singletons-direct-access)
  - [Enum Constants](#enum-constants)
- [🎯 Common Patterns](#common-patterns)
  - [Basic Movement](#basic-movement)
  - [Physics Movement](#physics-movement)
  - [Node Access](#node-access)
  - [Scene Loading](#scene-loading)
  - [Input Handling](#input-handling)
  - [Angle Rotation](#angle-rotation)
  - [Smooth Movement](#smooth-movement)
- [🔑 Key Codes Reference](#key-codes-reference)
- [🎨 Mouse Buttons](#mouse-buttons)
- [⚙️ Common Actions (project.godot)](#common-actions-projectgodot)
- [💡 Best Practices](#best-practices)
- [🚀 Complete Game Loop Example](#complete-game-loop-example)
  - [💡 Tips](#tips)


---

## 🎮 Common Functions

### 1. GetNode(path) - Access scene nodes
```vb
Dim player = GetNode("Player")
Dim label = GetNode("UI/ScoreLabel")
```

### 2. IsActionPressed(action) - Check input
```vb
If IsActionPressed("ui_right") Then
    ' Move right
End If
```

### 3. GetDeltaTime() - Frame timing
```vb
Dim delta = GetDeltaTime()
Dim speed = 200 * delta
```

### 4. GetPosition() / SetPosition() - Node position
```vb
Dim pos = GetPosition()
SetPosition(pos.x + 10, pos.y)
```

### 5. IsOnFloor() - Physics check
```vb
If IsOnFloor() Then
    ' Can jump
End If
```

### 6. GetVelocity() / SetVelocity() - Physics movement
```vb
Dim vel = GetVelocity()
SetVelocity(200, vel.y)
```

### 7. EmitSignal(name) - Signal events
```vb
EmitSignal("player_died")
EmitSignal("score_changed", new_score)
```

### 8. LoadScene(path) - Load scenes
```vb
Dim scene = LoadScene("res://enemy.tscn")
Dim instance = scene.instantiate()
```

### 9. Deg2Rad(degrees) - Angle conversion
```vb
SetRotation(Deg2Rad(90))
```

### 10. GetFPS() - Performance monitoring
```vb
Print "FPS: " & GetFPS()
```

---

## 📋 Quick Categories

### Scene/Node
- `GetNode(path)` - Get node by path
- `HasNode(path)` - Check if node exists
- `GetParent()` - Get parent node
- `GetChildren()` - Get all children
- `FindChild(name)` - Find child by name
- `GetTree()` - Get scene tree
- `GetRoot()` - Get root node

### Input
- `IsActionPressed(action)` - Check if action held
- `IsActionJustPressed(action)` - Check if just pressed
- `IsActionJustReleased(action)` - Check if just released
- `GetMousePosition()` - Get mouse position
- `IsKeyPressed(keycode)` - Check specific key
- `IsMouseButtonPressed(button)` - Check mouse button

### Timing
- `GetDeltaTime()` - Get frame delta time
- `GetPhysicsDeltaTime()` - Get physics delta time

### Transform
- `GetPosition()` / `SetPosition(x, y)` - Local position
- `GetGlobalPosition()` / `SetGlobalPosition(x, y)` - Global position
- `GetRotation()` / `SetRotation(angle)` - Rotation in radians
- `GetScale()` / `SetScale(x, y)` - Scale

### Physics (CharacterBody2D)
- `MoveAndSlide()` - Move with collision
- `IsOnFloor()` - Check if on floor
- `IsOnCeiling()` - Check if touching ceiling
- `IsOnWall()` - Check if touching wall
- `GetVelocity()` / `SetVelocity(x, y)` - Get/set velocity

### Scene Management
- `LoadScene(path)` - Load scene resource
- `ChangeScene(path)` - Change to new scene
- `ReloadCurrentScene()` - Reload current scene
- `GetCurrentScene()` - Get current scene node

### Signals
- `EmitSignal(name, args...)` - Emit signal
- `Connect(source, signal, handler)` - Connect signal
- `Disconnect(source, signal, handler)` - Disconnect signal

### Math
- `Deg2Rad(degrees)` - Convert degrees to radians
- `Rad2Deg(radians)` - Convert radians to degrees
- `Clamp(value, min, max)` - Clamp value
- `Lerp(from, to, weight)` - Linear interpolation
- `MoveToward(from, to, delta)` - Move toward value

### Rendering
These owner-relative functions require a `CanvasItem` owner, such as
`Extends Node2D` or `Extends Control`.

- `IsVisible()` / `SetVisible(bool)` - Visibility
- `GetModulate()` / `SetModulate(color)` - Color tint

### Engine
- `GetFPS()` - Current FPS
- `IsEditorHint()` - Check if in editor
- `GetEngineVersion()` - Engine version info
- `QueueFree()` - Queue node for deletion

### Singletons (Direct Access)
- `Engine.get_frames_per_second()` - FPS via singleton
- `Engine.is_editor_hint()` - Editor check via singleton
- `OS.get_name()` - OS name ("Linux", "Windows")
- `OS.get_processor_count()` - CPU count
- `OS.is_debug_build()` - Debug build check
- `Time.get_ticks_msec()` - Milliseconds since start
- `Time.get_ticks_usec()` - Microseconds since start
- `DisplayServer.get_name()` - Display server name
- `AudioServer.get_bus_count()` - Audio bus count
- `AudioServer.get_mix_rate()` - Audio mix rate

> Registered engine singletons are accessible by name when available on the target platform.

### Enum Constants
- `FileAccess.READ` / `FileAccess.WRITE` / `FileAccess.READ_WRITE`
- `Input.MOUSE_MODE_CAPTURED` / `Input.MOUSE_MODE_VISIBLE`
- `Node.PROCESS_MODE_ALWAYS` / `Node.PROCESS_MODE_INHERIT`
- `Sky.PROCESS_MODE_QUALITY` / `Sky.PROCESS_MODE_REALTIME`

> Syntax: `ClassName.CONSTANT_NAME` for any Godot class.

---

## 🎯 Common Patterns

### Basic Movement
```vb
Sub _process()
    Dim delta = GetDeltaTime()
    Dim speed = 200
    
    If IsActionPressed("ui_right") Then
        Dim pos = GetPosition()
        SetPosition(pos.x + speed * delta, pos.y)
    End If
End Sub
```

### Physics Movement
```vb
Sub _physics_process()
    Dim vel = GetVelocity()
    Dim delta = GetPhysicsDeltaTime()
    
    ' Gravity
    If Not IsOnFloor() Then
        vel.y = vel.y + 980 * delta
    End If
    
    ' Jump
    If IsActionJustPressed("ui_accept") And IsOnFloor() Then
        vel.y = -400
    End If
    
    SetVelocity(vel.x, vel.y)
    MoveAndSlide()
End Sub
```

### Node Access
```vb
' Check before accessing
If HasNode("Enemy") Then
    Dim enemy = GetNode("Enemy")
    enemy.queue_free()
End If

' Find child recursively
Dim sprite = FindChild("Sprite2D", True)
```

### Scene Loading
```vb
Dim scene = LoadScene("res://bullet.tscn")
Dim bullet = scene.instantiate()
bullet.position = GetPosition()
GetParent().add_child(bullet)
```

### Input Handling
```vb
' Continuous input
If IsActionPressed("fire") Then
    Shoot()
End If

' Single press
If IsActionJustPressed("ui_accept") Then
    Jump()
End If

' Mouse position
Dim mouse = GetMousePosition()
LookAt(mouse)
```

### Angle Rotation
```vb
' Set rotation in degrees
SetRotation(Deg2Rad(45))

' Get rotation in degrees
Dim angle = Rad2Deg(GetRotation())
Print "Angle: " & angle
```

### Smooth Movement
```vb
' Lerp position
Dim current = GetPosition()
Dim target = Vector2(100, 100)
Dim smooth = Lerp(current.x, target.x, 0.1)
SetPosition(smooth, current.y)

' Move toward
Dim speed = 0
speed = MoveToward(speed, 100, 5)  ' Accelerate
```

---

## 🔑 Key Codes Reference

```vb
' Letters: 65-90 (A-Z) or 97-122 (a-z)
' Numbers: 48-57 (0-9)
' Space: 32
' Enter: 4194309
' Escape: 4194305
' Arrow Up: 4194320
' Arrow Down: 4194322
' Arrow Left: 4194319
' Arrow Right: 4194321
```

---

## 🎨 Mouse Buttons

```vb
' Left: 1
' Right: 2
' Middle: 3
' Wheel Up: 4
' Wheel Down: 5
```

---

## ⚙️ Common Actions (project.godot)

```
ui_accept - Space/Enter
ui_select - Space
ui_cancel - Escape
ui_left - Left Arrow/A
ui_right - Right Arrow/D
ui_up - Up Arrow/W
ui_down - Down Arrow/S
```

---

## 💡 Best Practices

1. **Use the callback delta** for frame-independent movement (`_Process` or `_PhysicsProcess`)
2. **Check HasNode()** before GetNode() to avoid errors
3. **Use IsActionJustPressed()** for single actions (jump, shoot)
4. **Use IsActionPressed()** for continuous actions (move, aim)
5. **Call MoveAndSlide()** after setting velocity
6. **Use Deg2Rad()** when setting rotation angles
7. **Check IsOnFloor()** before allowing jump
8. **Use QueueFree()** instead of immediate deletion
9. **Use signals** for event communication
10. **Profile with GetFPS()** to find performance issues

---

## 🚀 Complete Game Loop Example

```vb
' Attach to CharacterBody2D; add an Area2D child named HitArea
Extends CharacterBody2D
Dim speed As Single = 200
Dim jump_force As Single = 400
Dim gravity As Single = 980

Sub _ready()
    Print "Player ready!"
    Connect GetNode("HitArea"), "body_entered", "OnBodyEntered"
End Sub

Sub _physics_process()
    Dim delta = GetPhysicsDeltaTime()
    Dim vel = GetVelocity()
    
    ' Gravity
    If Not IsOnFloor() Then
        vel.y = vel.y + gravity * delta
    End If
    
    ' Horizontal movement
    vel.x = 0
    If IsActionPressed("ui_right") Then
        vel.x = speed
    ElseIf IsActionPressed("ui_left") Then
        vel.x = -speed
    End If
    
    ' Jump
    If IsActionJustPressed("ui_accept") And IsOnFloor() Then
        vel.y = -jump_force
    End If
    
    ' Apply movement
    SetVelocity(vel.x, vel.y)
    MoveAndSlide()
    
    ' Update UI
    Dim fps = GetFPS()
    Dim pos = GetPosition()
End Sub

Sub OnBodyEntered(body)
    Print "Collided with: " & body.get_name()
End Sub
```

---

### 💡 Tips

- Use `On Error Resume Next` to safely call methods on objects that may be `Nothing`:
  ```vb
  On Error Resume Next
  Dim val = optionalObj.GetValue()
  If Err.Number <> 0 Then Err.Clear
  ```
- Registered engine singletons (Engine, OS, Time, etc.) are accessible by name when available
- Enum constants like `FileAccess.READ` work even when the constant name matches a VG keyword

For complete documentation, see **GODOT_FUNCTIONS_REFERENCE.md**

---

---

---

---

## Alphabetical Index

*Quick-jump: [A](#index-a) · [B](#index-b) · [C](#index-c) · [D](#index-d) · [E](#index-e) · [G](#index-g) · [I](#index-i) · [K](#index-k) · [L](#index-l) · [M](#index-m) · [N](#index-n) · [P](#index-p) · [Q](#index-q) · [R](#index-r) · [S](#index-s) · [T](#index-t)*


### A {#index-a}

- **Angle Rotation** — [Angle Rotation](#angle-rotation)

### B {#index-b}

- **Basic Movement** — [Basic Movement](#basic-movement)

### C {#index-c}

- **Common Actions** — [Common Actions (project.godot)](#common-actions-projectgodot)
- **Common Patterns** — [Common Patterns](#common-patterns)
- **Complete Game Loop Example** — [Complete Game Loop Example](#complete-game-loop-example)

### D {#index-d}

- **Deg2Rad** — [9. Deg2Rad(degrees) - Angle conversion](#9-deg2raddegrees-angle-conversion)

### E {#index-e}

- **EmitSignal** — [7. EmitSignal(name) - Signal events](#7-emitsignalname-signal-events)
- **Engine** — [Engine](#engine)
- **Enum Constants** — [Enum Constants](#enum-constants)

### G {#index-g}

- **GetDeltaTime** — [3. GetDeltaTime() - Frame timing](#3-getdeltatime-frame-timing)
- **GetFPS** — [10. GetFPS() - Performance monitoring](#10-getfps-performance-monitoring)
- **GetNode** — [1. GetNode(path) - Access scene nodes](#1-getnodepath-access-scene-nodes)
- **GetPosition** — [4. GetPosition() / SetPosition() - Node position](#4-getposition-setposition-node-position)
- **GetVelocity** — [6. GetVelocity() / SetVelocity() - Physics movement](#6-getvelocity-setvelocity-physics-movement)

### I {#index-i}

- **Input** — [Input](#input)
- **Input Handling** — [Input Handling](#input-handling)
- **IsActionPressed** — [2. IsActionPressed(action) - Check input](#2-isactionpressedaction-check-input)
- **IsOnFloor** — [5. IsOnFloor() - Physics check](#5-isonfloor-physics-check)

### K {#index-k}

- **Key Codes Reference** — [Key Codes Reference](#key-codes-reference)

### L {#index-l}

- **LoadScene** — [8. LoadScene(path) - Load scenes](#8-loadscenepath-load-scenes)

### M {#index-m}

- **Math** — [Math](#math)
- **Mouse Buttons** — [Mouse Buttons](#mouse-buttons)

### N {#index-n}

- **Node Access** — [Node Access](#node-access)

### P {#index-p}

- **Physics** — [Physics (CharacterBody2D)](#physics-characterbody2d)
- **Physics Movement** — [Physics Movement](#physics-movement)
- **project.godot** — [Common Actions (project.godot)](#common-actions-projectgodot)

### Q {#index-q}

- **Quick Categories** — [Quick Categories](#quick-categories)

### R {#index-r}

- **Rendering** — [Rendering](#rendering)

### S {#index-s}

- **Scene Loading** — [Scene Loading](#scene-loading)
- **Scene Management** — [Scene Management](#scene-management)
- **Scene/Node** — [Scene/Node](#scenenode)
- **Signals** — [Signals](#signals)
- **Singletons** — [Singletons (Direct Access)](#singletons-direct-access)
- **Smooth Movement** — [Smooth Movement](#smooth-movement)

### T {#index-t}

- **Timing** — [Timing](#timing)
- **Common Functions** — [Common Functions](#common-functions)
- **Transform** — [Transform](#transform)
