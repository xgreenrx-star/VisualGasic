# Visual Gasic Documentation

Welcome to the official documentation of **Visual Gasic**, the free and open source community-driven BASIC extension for the Godot Engine.

**Visual Gasic** lets you write Godot scripts in a VB-inspired language. Use Godot's editor, scenes, resources, imported assets, rendering, physics, and export workflow; BASIC-style drawing and DATA features are optional tools, not requirements.

## Getting Started

The **Getting Started** series covers Visual Gasic on **Godot 4.6.1+** (current public beta: **v5.8.2-beta.4**).

*   [Quick Start](getting_started/QUICK_START.md) — forms, 2D, Narcea
*   [Get Started Guide](guides/GET_STARTED.md) — installers + learning paths
*   [Introduction to Visual Gasic](getting_started/introduction.md)
*   [Installation](getting_started/installation.md)
*   [Nodes and Scenes](getting_started/nodes_and_scenes.md)
*   [Scripting with Visual Gasic](getting_started/scripting.md)
*   [Using Signals](getting_started/signals.md)
*   [Your First 2D Game](tutorials/your_first_2d_game.md)

## Manual

The **Manual** explains engine concepts and Visual Gasic specific implementations.

### 2D
*   [2D Game Workflow](guides/MENU_FORM_AND_2D_GAME.md)
*   [Godot-authored 2D Platformer](../samples/demos/2D_Games/Platformer_Godot/) — imported art, TileMap, animation, and physics
*   [Colors — Color vs Color8 (0–1 vs 0–255)](manual/colors.md)

### Input
*   [Signals and Events](getting_started/signals.md)

### Classic games (optional — not the modern default)
*   **[Classic games graphics](manual/classic_games_graphics.md)** — retro `SCREEN` profiles (100+), split playfield, examples; read this to keep classic work separate from Godot-first VG.
*   **[Classic porting guide](manual/classic_porting_guide.md)** — when to use SCREEN vs canvas, `.BAS` → `.vg` checklist, `VGMemoryBuffer` instead of `PEEK`/`POKE`.
*   [QuickBASIC graphics mode (SCREEN, PSET, LINE, GET/PUT, PLAY, INKEY$)](manual/qb_graphics_mode.md) — engine statement reference
*   [ABC showcase sample + Facebook post draft](showcase/FACEBOOK_QB_CLASSIC_CODERS.md) — `samples/showcases/qb_abc_showcase/`
*   [ABC complex game candidates (showcase roadmap)](showcase/QB_ABC_COMPLEX_CANDIDATES.md)

### UI (User Interface)
*   [Custom Controls](guides/CUSTOM_CONTROLS.md)

### Plugins & Tools
*   [AGCK Manual](manual/AGCK_MANUAL.md) - Optional arcade-game authoring kit with five sub-editors
*   [Bosca Ceoil Manual](manual/BOSCA_CEOIL_MANUAL.md) - Built-in chiptune / music tracker (WAV, OGG, MML export; VGMusicPlayer node)
*   [Working Nodes Manual](../addons/visual_gasic/plugins/working_nodes/WORKING_NODES_MANUAL.md) - Visual logic graph editor (Event/Action/Math nodes, groups, smart wires, export)
*   [Plugin System Guide](guides/PLUGIN_SYSTEM.md) - Building your own VG IDE plugins



The **Class Reference** lists all available BASIC commands and their Godot equivalents.

*   [Visual Gasic API](reference/commands.md)
*   [Godot API Mapping](reference/godot_mapping.md)
