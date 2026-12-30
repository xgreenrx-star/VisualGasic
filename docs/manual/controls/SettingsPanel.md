# SettingsPanel

> Game UI Tier 2 control — Options screen with audio, video, and controls sections.

## Toolbox

| Label | Tab | Icon |
|-------|-----|------|
| SettingsPanel | Game UI | VBoxContainer |

## Properties

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| PanelTitle | String | `"SETTINGS"` | Header text |
| ShowAudio | bool | `true` | Show Master/Music/SFX volume sliders |
| ShowVideo | bool | `true` | Show fullscreen, VSync, resolution options |
| ShowControls | bool | `true` | Show sensitivity slider, invert-Y checkbox |
| ShowAnimation | enum | `FadeIn` | `FadeIn`, `ScaleUp`, `SlideDown`, `None` |
| TransitionSpeed | float | `0.3` | Animation duration in seconds |

## Signals

| Signal | Description |
|--------|-------------|
| `setting_changed(key: String, value: Variant)` | Declared for setting edits; no prototype value-change emission is wired yet |
| `settings_applied(data: Dictionary)` | Declared for Apply; no prototype button emission is wired yet |
| `settings_cancelled` | Declared for Cancel; no prototype button emission is wired yet |

## Methods

The prototype currently has no public apply or reset methods.

## VB6-Style Example

```vb
Sub MenuButton_Click()
    SettingsPanel1.Visible = True
End Sub

Sub SettingsPanel1_settings_applied(data)
    AudioServer.SetBusVolume 0, data["master_volume"]
    If data["fullscreen"] Then
        DisplayServer.WindowMode = 3  ' Fullscreen
    End If
End Sub
```

## Design-Time Appearance

- Color: dark slate `(0.10, 0.10, 0.14, 0.95)`
- Label: **Set**
- Default size: 350 × 300
