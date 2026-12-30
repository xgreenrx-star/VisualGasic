# Visual Gasic — public positioning (v5.8.2-beta.3)

## Description

VisualGasic is a second scripting language for Godot. `.vg` scripts attach to Godot nodes and can be used in projects authored with Godot's scene, resource, import, and editor workflows. The language uses VB-inspired syntax and provides optional event-handler naming conventions, editor panels, and classic BASIC features.

## Audience

- Godot developers evaluating another language for game logic, UI, or editor tools.
- VB6/VBA developers who want to port selected logic to Godot; existing VB6 projects are not automatically compatible.
- Developers using code assistants who want to inspect and test generated code in Godot.

## Product scope

1. **Godot-first workflow** — Godot's editor and scene/resource model remain available. The [Godot-authored platformer sample](../samples/demos/2D_Games/Platformer_Godot/) demonstrates editor-painted tiles, imported textures, animation, physics, and scene signals.
2. **VB-inspired language** — explicit blocks and familiar syntax are supported selectively. Check [known issues](KNOWN_ISSUES.md) and the [migration guide](guides/MIGRATION_GUIDE.md); there is no claim of complete VB6 compatibility.
3. **Runtime and tools** — bytecode execution, editor integration, debugging, and selected optional tools. The legacy Form Designer and standalone shell are experimental Alpha.
4. **Measured performance** — benchmark claims must name the workload and refer to [published results](../BENCHMARK_PUBLISHED_RESULTS.md). Microbenchmark results are not whole-game guarantees.
5. **Vibe Code** — Narcea and external providers are optional development assistance; output still needs review and runtime testing.

## Wording

| Prefer | Avoid |
|--------|-------|
| Second scripting language for Godot | Replaces GDScript / all Godot APIs |
| Godot editor, scenes, nodes, and imported assets | One-file or code-only games as a VG requirement |
| Selected VB6-compatible syntax | 100% VB6 compatible / drop-in VB6 replacement |
| Benchmark results for named workloads | Universal speed or correctness claims |
| Experimental Alpha for legacy Form Designer | Production-ready or default IDE claims |

## Evidence to link

- [Published performance results](../BENCHMARK_PUBLISHED_RESULTS.md)
- [Godot-authored platformer sample](../samples/demos/2D_Games/Platformer_Godot/)
- [Known issues](KNOWN_ISSUES.md)
- [Release notes](../RELEASE_NOTES_v5.8.2-beta.3.md)

## Related docs

- [PLATFORM_SUPPORT.md](manual/PLATFORM_SUPPORT.md) — desktop vs web
- [manifesto.md](manifesto.md) — optional deep essay on auditing (not the storefront hero)
- [VG_ADVANTAGES_OVER_GDSCRIPT.md](guides/VG_ADVANTAGES_OVER_GDSCRIPT.md) — feature inventory
