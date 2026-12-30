# MiniMap

> Game UI Tier 2 control — Corner viewport showing a top-down overview.

## Toolbox

| Label | Tab | Icon |
|-------|-----|------|
| MiniMap | Game UI | SubViewport |

## Properties

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| MapSize | int (60–400) | `140` | Width and height of the map area |
| Shape | enum | `Round` | `Square` or `Round` |
| ShowBorder | bool | `true` | Draw outer border ring |
| ShowPlayerDot | bool | `true` | Draw player indicator in center |
| PlayerDotColor | Color | `(0.2, 1.0, 0.4)` | Player marker color |
| BackgroundColor | Color | `(0.08, 0.12, 0.08, 0.9)` | Map panel background |
| BorderColor | Color | `(0.4, 0.6, 0.4, 0.8)` | Border outline color |

## Signals

| Signal | Description |
|--------|-------------|
| `map_clicked(position: Vector2)` | Declared by the control; click emission is not currently implemented in the prototype |

## Methods

The prototype currently has no public MiniMap marker or update methods.

## VB6-Style Example

```vb
Sub Form_Load()
    MiniMap1.Shape = 1  ' Round
    MiniMap1.ShowPlayerDot = True
    MiniMap1.MapSize = 140
End Sub
```

## Design-Time Appearance

- Color: dark green `(0.08, 0.12, 0.08, 0.9)`
- Label: **Map**
- Default size: 140 × 140
