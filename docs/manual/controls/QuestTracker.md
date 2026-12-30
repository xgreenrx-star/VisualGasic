# QuestTracker

> Game UI Tier 2 control — Sidebar list displaying active quests and objectives.

## Toolbox

| Label | Tab | Icon |
|-------|-----|------|
| QuestTracker | Game UI | RichTextLabel |

## Properties

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| TrackerTitle | String | `"QUESTS"` | Header text |
| QuestNames | String | `"Find the Lost Sword,Defeat the Dragon"` | Comma-separated quest names |
| ShowObjectives | bool | `true` | Show per-quest objective lines |
| MaxVisible | int (1–20) | `5` | Max quests shown before scroll |
| ShowAnimation | enum | `FadeIn` | `FadeIn`, `SlideRight`, `None` |
| TransitionSpeed | float | `0.3` | Animation duration in seconds |
| TitleColor | Color | `(1.0, 0.85, 0.3)` | Header text color |
| QuestColor | Color | `(0.9, 0.9, 0.95)` | Active quest text color |
| CompletedColor | Color | `(0.5, 0.7, 0.5, 0.6)` | Completed quest text color |

## Signals

| Signal | Description |
|--------|-------------|
| `quest_clicked(index: int)` | Declared for quest selection; click emission is not currently implemented in the prototype |
| `objective_completed(quest_index: int, objective_index: int)` | Declared for objective completion; emission is not currently implemented in the prototype |

## Methods

The prototype currently has no public quest add/remove/complete methods.

## VB6-Style Example

```vb
Sub Form_Load()
    QuestTracker1.QuestNames = "Find the Lost Sword,Defeat the Dragon"
    QuestTracker1.ShowObjectives = True
End Sub
```

## Design-Time Appearance

- Color: dark charcoal `(0.08, 0.08, 0.12, 0.85)`
- Label: **Qst**
- Default size: 220 × 120
