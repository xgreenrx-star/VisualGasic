# Your First 2D Game

This tutorial builds a small top-down movement starter in VisualGasic. It does
not yet spawn mobs or implement a score; those are extensions to add afterwards.

## Project Setup

1. Open Godot Engine 4.6.1+ and create a project named `VisualGasicGame`.
2. Copy the release's `addons/visual_gasic/` folder into the project directory.
3. Enable **VisualGasic** under **Project → Project Settings → Plugins**.
4. Under **Project Settings → General → Display → Window**, set the viewport
   width to 640 and height to 480.

## Scene Structure

Create and save `main.tscn` in Godot's native 2D editor:

```text
Main (Node2D)
├── Player (CharacterBody2D)
│   ├── ColorRect
│   └── CollisionShape2D
└── UI (CanvasLayer)
    └── StartButton (Button)
```

Add a RectangleShape2D to the player's CollisionShape2D and set its size to
32 × 32. Set the ColorRect offsets to left/top −16 and right/bottom 16 so it
is visible around the body. Set the button's text to `Start`. The body has no
obstacles yet; collision shapes will matter when you add them.

## The Script (`main.vg`)

Select `Main`, click **Attach Script**, set **Language** to **VisualGasic** and
**Path** to `res://main.vg`, then click **Create** and replace the template with
the listing below. Save the scene. All node paths match the scene tree above.

> VisualGasic 5.8.2-beta.3 and earlier: the **Attach Script** dialog rejects the
> `.vg` extension. Save the listing as `main.vg` in a text editor instead, then use
> **Inspector → Script → Load...** to attach it.

### Variables and Initialization

`_Ready` looks up the nodes and starts with movement disabled. `NewGame`
centers the player and enables movement. The built-in `ui_left`, `ui_right`,
`ui_up`, and `ui_down` actions provide the arrow keys.

### Player Movement

`_PhysicsProcess` moves a CharacterBody2D with Godot physics. The direction is
normalized so diagonal movement is not faster; setting velocity to zero when
no key is pressed makes the player stop.

### Handling UI Events

```basic
Extends Node2D
Dim player As Object
Dim startButton As Object
Dim playing As Boolean

Sub _Ready()
    player = GetNode("Player")
    startButton = GetNode("UI/StartButton")
    playing = False
End Sub

Sub NewGame()
    player.Position = GetViewportRect().Size / 2
    playing = True
    startButton.Visible = False
End Sub

Sub _PhysicsProcess(delta As Single)
    If Not playing Then Exit Sub

    Dim direction As Vector2 = Vector2(0, 0)
    If Input.IsActionPressed("ui_right") Then direction.x = direction.x + 1
    If Input.IsActionPressed("ui_left") Then direction.x = direction.x - 1
    If Input.IsActionPressed("ui_down") Then direction.y = direction.y + 1
    If Input.IsActionPressed("ui_up") Then direction.y = direction.y - 1

    player.Velocity = direction.Normalized() * 400
    player.MoveAndSlide()

    Dim position As Vector2 = player.Position
    Dim screenSize As Vector2 = GetViewportRect().Size
    position.x = Clamp(position.x, 16, screenSize.x - 16)
    position.y = Clamp(position.y, 16, screenSize.y - 16)
    player.Position = position
End Sub

Sub StartButton_Click()
    NewGame
End Sub
```

Connect the button's `pressed` signal to `StartButton_Click` on `Main` using
Godot's **Node → Signals** dock. In the connection dialog choose `Main` and
enter the method name; save the scene. VG's **Wire Event** tool can create a
handler stub in the `main.vg` companion script; verify the signal connection in
the Node dock as well.

## Running the Game

Press **F5**, choose `main.tscn` as the main scene if prompted, click **Start**,
and move with the arrow keys. Add mobs, collision handling, a timer, and a
score display to turn this starter into a dodge game. For a larger example
using Godot scenes, sprites, and physics with VG scripts, explore
`demos/2D_Games/Platformer_Godot/`.
