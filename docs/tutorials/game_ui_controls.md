# Game UI Controls Tutorial

A guide to the Game UI prototype scenes included with VisualGasic.

## Overview

The scenes in `addons/visual_gasic/prototypes/game_ui/` provide game-themed
controls. Some are previews or incomplete prototypes, not finished game systems;
check each script's exported properties, signals, and methods before relying on
it. The separate Game UI toolbox also contains other controls.

## Quick Start

1. In Godot's **2D** editor, create or open a scene with a `Control` or
   `CanvasLayer` root. Attach a VisualGasic script to the root
   (**Attach Script** → Language **VisualGasic**). In 5.8.2-beta.3 and earlier
   the dialog rejects `.vg`; create the file in a text editor and attach it
   with **Inspector → Script → Load...** instead.
2. In the **FileSystem** dock, locate the desired `.tscn` under
   `addons/visual_gasic/prototypes/game_ui/` and drag it into the scene tree
   as a child. Rename it to match the code, for example `Tooltip1`.
3. Set exported properties in the Inspector. Use Godot's **Node → Signals**
   dock to connect each signal to a method on the script's node; merely naming a
   method does not establish a connection in every scene.
4. The examples below are fragments, not a single complete script. Call the
   statements from your own Subs and provide any game-specific variables and
   handlers. Controls must already be in the scene tree before methods that
   access their internal UI are called.

---

## Tier 1 Controls
| Control | Purpose |
|---------|---------|
| DialogPanel | RPG dialog box with speaker name and typewriter effect |
| InventoryGrid | Grid of selectable item slots with icon setters |
| StatBar | HP/MP/Stamina bar with animated fill |
| HUDCounter | Score / coin counter with icon + label |
| CooldownButton | Ability button with radial cooldown sweep |
| NotificationToast | Slide-in notification banner |
| GameMenu | Full-screen pause/settings overlay |

---

## Tier 2 Controls
### Tooltip
Hover popup with icon, title, and description. Three show animations.

```vb
Sub Enemy_MouseEnter()
    Tooltip1.Title = "Goblin"
    Tooltip1.Description = "A sneaky creature."
    Tooltip1.show_tooltip
End Sub
```

### RadialMenu
Pie/wheel menu drawn with wedge segments. Great for quick ability selection.

```vb
Sub _Input(ev As Variant)
    If ev Is InputEventKey Then
        If ev.pressed And Not ev.echo And ev.keycode = KEY_TAB Then
            RadialMenu1.show_menu
        End If
    End If
End Sub

Sub RadialMenu1_item_clicked(index)
    Print "You chose wedge " & Str(index)
End Sub
```

### MiniMap
Placeholder panel with optional round shape and a center dot. Attach a SubViewport and implement map rendering and markers for a working minimap; compass lines are shown in the editor preview.

```vb
' Set Shape to 1 (Round) in the Inspector before running.
' The prototype does not implement add_marker.
```

### QuestTracker
Prototype sidebar with comma-separated quest names and hard-coded example objectives. It does not implement adding or completing quests.

```vb
QuestTracker1.QuestNames = "Find the Key,Open the Gate"
```

### SettingsPanel
Prototype layout with audio, video, and controls sections. The declared
`settings_applied` signal has no parameters, but the prototype does not wire the
Apply button or apply settings; implement those connections and persistence.

### ConfirmDialog
"Are you sure?" popup with animated appearance and Yes/No buttons.

```vb
ConfirmDialog1.Message = "Delete save file?"
ConfirmDialog1.show_dialog

Sub ConfirmDialog1_confirmed()
    Print "Confirmed"
End Sub
```

### LoadingScreen
Full-screen overlay with progress bar and rotating tip text.

```vb
LoadingScreen1.set_progress 0.5
LoadingScreen1.TipText = "Almost there..."
```

### DamageNumber
Floating pop-up number that rises and fades. Four animation styles.

```vb
DamageNumber1.pop 150, Color(1, 0.3, 0.2)  ' Red 150
DamageNumber1.ShowCriticalEffect = True
DamageNumber1.pop 999                        ' Big yellow crit
```

---

## Tier 3 Controls
### SkillTree
Grid of skill nodes connected by lines. Call `select_skill` or `unlock_skill`
from your input logic; the prototype does not implement click handling.

```vb
Sub SkillTree1_skill_selected(index)
    SkillTree1.unlock_skill index
End Sub
```

### ChatBox
Scrollable BBCode chat log with text input. Supports colored names.

```vb
ChatBox1.add_message "Alice", "Hello!", Color(0.3, 0.8, 1.0)
ChatBox1.add_system_message "Server restarting in 5 minutes"
```

### ItemSlot
Single inventory cell with item name, stack count, and rarity border color.

```vb
ItemSlot1.set_item "Potion", 5, Color(0.5, 0.5, 0.6)
ItemSlot1.clear_slot   ' empty
```

### TabPanel
Game-styled tab container. Wire `tab_changed` to swap content.

```vb
Sub TabPanel1_tab_changed(index)
    Select Case index
        Case 0: Print "Inventory"
        Case 1: Print "Skills"
    End Select
End Sub
```

### GamePopup
Animated modal popup for level-up alerts, loot drops, etc.

```vb
GamePopup1.PopupTitle = "Level Up!"
GamePopup1.BodyText = "You reached level 10."
GamePopup1.show_popup
```

### Compass
Horizontal strip compass showing N/S/E/W. Feed it the player bearing.

```vb
Sub _Process(delta)
    Compass1.set_bearing Player.RotationDegrees
End Sub
```

### AmmoCounter
Clip / reserve display. Turns red when ammo is low.

```vb
AmmoCounter1.fire 1
AmmoCounter1.reload
```

### XPBar
Segmented experience bar with auto level-up and level badge.

```vb
XPBar1.add_xp 50
Sub XPBar1_level_up(new_level)
    Print "Level " & Str(new_level) & "!"
End Sub
```

---

## Example Design Sizes and Colors

Sizes below are the prototype scenes' saved minimum sizes; individual scripts
may change their minimum size when initialized.

| Control | Approximate Design Size | Label | Design Color |
|---------|-------------|-------|-------------|
| DialogPanel | 320×120 | Dlg | dark slate |
| InventoryGrid | 220×220 | Inv | dark gray |
| StatBar | 200×24 | Sta | green |
| HUDCounter | 120×28 | HUD | gold |
| CooldownButton | 48×48 | CDb | blue |
| NotificationToast | 250×40 | Tst | dark gray |
| GameMenu | 300×250 | Mnu | black |
| Tooltip | 180×60 | Tip | dark slate |
| RadialMenu | 200×200 | Rad | dark blue |
| MiniMap | 140×140 | Map | dark green |
| QuestTracker | 200×160 | Qst | dark purple |
| SettingsPanel | 320×280 | Set | dark slate |
| ConfirmDialog | 280×140 | Cfm | dark slate |
| LoadingScreen | 320×180 | Lod | near-black |
| DamageNumber | 60×28 | Dmg | red |
| SkillTree | 240×240 | Skl | dark navy |
| ChatBox | 260×180 | Cht | dark charcoal |
| ItemSlot | 48×48 | Itm | dark slate |
| TabPanel | 300×200 | TPn | dark |
| GamePopup | 260×160 | Pop | dark violet |
| Compass | 200×28 | Cmp | dark |
| AmmoCounter | 110×28 | Amo | white |
| XPBar | 260×20 | XPB | cyan |

---

## Tips

- Some prototypes show a design-time preview; others require runtime setup.
- Where provided, use **ShowAnimation** to pick an entrance effect.
- Combine controls: e.g., put an `XPBar` inside a `TabPanel`, or show a
  `DamageNumber` when the `StatBar` value drops
