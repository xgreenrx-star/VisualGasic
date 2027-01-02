@tool
extends EditorPlugin
## Visual Gasic Editor Plugin
##
## This is the main editor plugin for Visual Gasic, providing a VB6-like development
## experience within the Godot Engine. It integrates seamlessly with the Godot editor
## to offer familiar Visual Basic workflows for game and application development.
##
## [b]Features:[/b]
## - [b]VB6 Project/Form Import:[/b] Import existing .vbp projects and .frm forms
## - [b]Toolbox:[/b] Drag-and-drop control palette (2D/3D widgets)
## - [b]Code Navigator:[/b] Browse Subs, Functions, and variables
## - [b]Property Inspector:[/b] VB6-style property editing
## - [b]Immediate Window:[/b] Interactive debugging console (bottom panel)
## - [b]Rename Refactoring:[/b] Ctrl+R to rename variables (scope-aware)
## - [b]Auto Event Wiring:[/b] Double-click controls to generate event handlers
## - [b]Menu Editor:[/b] Visual menu bar designer
## - [b]Tab Order Editor:[/b] Set control focus order
## - [b]Remote Debugger:[/b] Debug running games with breakpoints
##
## [b]Usage:[/b]
## The plugin activates automatically when enabled. Access features via:
## - Project > Tools menu for VB6 import and editors
## - Left dock for Toolbox and Code Navigator
## - Right dock for Property Inspector
## - Bottom panel for Immediate Window
## - Double-click controls in 2D view to create event handlers
## - Ctrl+R in .vg scripts to rename variables
##
## [b]File Types:[/b]
## - [code].vg[/code] - Visual Gasic script files (VB6-like syntax)
## - [code].frm[/code] - VB6 form files (import only)
## - [code].vbp[/code] - VB6 project files (import only)
##
## @tutorial: See GET_STARTED.md for quick start guide
## @tutorial: See IMPORTING_VB6.md for migration from VB6

# =============================================================================
# PLUGIN STATE VARIABLES
# =============================================================================

## Preloaded VB6-style toolbox icon generator
const _VB6Icons = preload("res://addons/visual_gasic/vb6_toolbox_icons.gd")
const _VGGodotToolbox = preload("res://addons/visual_gasic/vg_godot_toolbox.gd")
const _ECE_SCRIPT = preload("res://addons/visual_gasic/vg_embedded_code_editor.gd")
const _AssistFactory = preload("res://addons/visual_gasic/vg_assist_panel_factory.gd")
const _EditorAssist = preload("res://addons/visual_gasic/vg_editor_assist.gd")
const _SpriteHighlight = preload("res://addons/visual_gasic/vg_sprite_data_highlight.gd")
const _VectorHighlight = preload("res://addons/visual_gasic/vg_vector_data_highlight.gd")
const _SpriteResolver = preload("res://addons/visual_gasic/vg_sprite_data_resolver.gd")
const _SpriteDataUx = preload("res://addons/visual_gasic/vg_sprite_data_ux.gd")
const _DatafileExternal = preload("res://addons/visual_gasic/vg_datafile_external.gd")
const NATIVE_SPRITE_MENU_ID := 98501

## Toolbox tab indices (must match VisualGasicToolbox TabContainer order)
const TOOLBOX_TAB_VG_FORMS := 0
const TOOLBOX_TAB_GODOT_2D := 1
const TOOLBOX_TAB_GODOT_3D := 2
const TOOLBOX_TAB_GAME_UI := 3

## Project Settings → Vg → Scene Editors → Simple 2d 3d.
## When true, IDE 2D/3D buttons open VG's simplified embedded editors.
## Default false — use Godot's native 2D/3D viewports.
const SETTING_USE_SIMPLE_SCENE_EDITORS := "vg/scene_editors/simple_2d_3d"
const LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS := "vg/use_simple_scene_editors"
## When true, opening .vg on Godot's Script screen uses the full VG Code Editor in a float.
## Godot main-screen tab label (legacy shell) / toolbar workspace toggle label.
const VGASIC_MAIN_SCREEN := "VGasic"
const VG_UI_FORMS_MAIN_SCREEN := VGASIC_MAIN_SCREEN
const SETTING_FLOATING_VG_CODE_EDITOR := "vg/editor/floating_vg_code_editor_on_script"
## When true, VG floating panels are not clamped to the inner editor rect (multi-monitor friendly).
const SETTING_FLOAT_EXTENDED_BOUNDS := "vg/editor/floating_panels_allow_extended_bounds"
const ES_CODE_FLOAT_X := "visual_gasic/code_float/window_x"
const ES_CODE_FLOAT_Y := "visual_gasic/code_float/window_y"
const ES_CODE_FLOAT_W := "visual_gasic/code_float/window_w"
const ES_CODE_FLOAT_H := "visual_gasic/code_float/window_h"
const ES_CODE_FLOAT_USER := "visual_gasic/code_float/user_customized"
const ES_PANELS_FLOAT_USER := "visual_gasic/panels/user_customized"
const ES_PANELS_FLOAT_W := "visual_gasic/narcea/window_w"
const ES_PANELS_FLOAT_H := "visual_gasic/narcea/window_h"
const ES_PANELS_FLOAT_X := "visual_gasic/narcea/window_x"
const ES_PANELS_FLOAT_Y := "visual_gasic/narcea/window_y"
const VG_PANELS_FLOAT_TITLE := "VG Panels"
const ES_WORKSPACE_USER := "visual_gasic/workspace/user_customized"
const ES_WS_HELP_X := "visual_gasic/workspace/help_x"
const ES_WS_HELP_Y := "visual_gasic/workspace/help_y"
const ES_WS_HELP_W := "visual_gasic/workspace/help_w"
const ES_WS_HELP_H := "visual_gasic/workspace/help_h"
const ES_WS_TOOLBOX_X := "visual_gasic/workspace/toolbox_x"
const ES_WS_TOOLBOX_Y := "visual_gasic/workspace/toolbox_y"
const ES_WS_TOOLBOX_W := "visual_gasic/workspace/toolbox_w"
const ES_WS_TOOLBOX_H := "visual_gasic/workspace/toolbox_h"
const ES_WS_PROPS_X := "visual_gasic/workspace/props_x"
const ES_WS_PROPS_Y := "visual_gasic/workspace/props_y"
const ES_WS_PROPS_W := "visual_gasic/workspace/props_w"
const ES_WS_PROPS_H := "visual_gasic/workspace/props_h"
const ES_WS_CODE_X := "visual_gasic/workspace/code_x"
const ES_WS_CODE_Y := "visual_gasic/workspace/code_y"
const ES_WS_CODE_W := "visual_gasic/workspace/code_w"
const ES_WS_CODE_H := "visual_gasic/workspace/code_h"
const ES_WS_EXPLORER_X := "visual_gasic/workspace/explorer_x"
const ES_WS_EXPLORER_Y := "visual_gasic/workspace/explorer_y"
const ES_WS_EXPLORER_W := "visual_gasic/workspace/explorer_w"
const ES_WS_EXPLORER_H := "visual_gasic/workspace/explorer_h"
## Baked default workspace (user Save VG Window Layout template, editor base coords).
const DEFAULT_WS_REF := Rect2(7.0, 77.0, 1914.0, 904.0)
const DEFAULT_WS_HELP := Rect2(7.0, 77.0, 297.0, 902.0)
const DEFAULT_WS_CODE := Rect2(303.0, 77.0, 1064.0, 655.0)
const DEFAULT_WS_EXPLORER := Rect2(1367.1832, 77.0, 283.81677, 354.0)
const DEFAULT_WS_TOOLBOX := Rect2(1367.0, 430.0, 282.0, 550.0)
const DEFAULT_WS_PROPS := Rect2(1649.0, 77.0, 272.0, 904.0)

## The main toolbox container in the left dock
var toolbox

## Import plugin for handling .frm file imports
var import_plugin

## Ships DataFile / LoadData files with exported games
var _data_export_plugin: EditorExportPlugin

## Immediate Window panel for interactive debugging
var immediate_window

## Debugger plugin for remote debugging support
var debugger_plugin: EditorDebuggerPlugin

## Alignment toolbar for form designer
var alignment_toolbar

## Form preview toolbar for quick testing
var form_preview_toolbar

## Recent projects manager and menu
var _recent_projects_menu: PopupMenu
var _recent_projects_manager
var _vgasic_tools_menu: PopupMenu
var _godot_project_popup: PopupMenu = null
var _vgasic_tools_menu_in_tools := false
var _shutting_down := false
var _godot_project_hook_retries: int = 0

const _VGTOOLS_ADD_FORM_ID := 100
const _VGTOOLS_NEW_MODULE_ID := 101
const _VGTOOLS_NEW_PROJECT_ID := 102
const _VGTOOLS_IMPORT_VB6_FORM_ID := 110
const _VGTOOLS_IMPORT_VB6_PROJECT_ID := 111
const _VGTOOLS_MENU_EDITOR_ID := 120
const _VGTOOLS_PROJ_PROPS_ID := 121
const _VGTOOLS_OBJECT_BROWSER_ID := 122
const _VGTOOLS_TAB_ORDER_ID := 123
const _VGTOOLS_COMPONENTS_ID := 124
const _VGTOOLS_HEX_EDITOR_ID := 125
const _VGTOOLS_BROWSER_DASH_ID := 126
const _VGTOOLS_TOGGLE_VG_LAYOUT_ID := 130
const _VGTOOLS_TOGGLE_TWEAK_OVERLAY_ID := 131
const _VGTOOLS_NARCEA_ID := 132
const _VGTOOLS_SNIPPET_BROWSER_ID := 140
const _VGTOOLS_THEME_PICKER_ID := 141
const _VGTOOLS_SAVE_WORKSPACE_LAYOUT_ID := 142
const _VGTOOLS_RESET_WORKSPACE_LAYOUT_ID := 143

## Context menu for script editor rename refactoring
var _script_context_menu: PopupMenu

## Currently active CodeEdit in the script editor (for .vg files)
var _current_code_edit: CodeEdit
## True while VG gutters are being copied onto Godot's Script tab so that
## CodeEdit.breakpoint_toggled does not copy a clear back onto the VG editor.
var _mirroring_vg_breakpoints: bool = false

## Timer to periodically check for .vg files in script editor
var _script_editor_check_timer: Timer
## Debounced compile check for .vg open in Godot's native Script editor → VG Errors tab
var _native_vg_validate_timer: Timer = null
var _native_vg_validate_path: String = ""
var _native_vg_validate_edit: CodeEdit = null

## Code Navigator bar (VB6-style Object/Event dropdowns above code editor)
var _code_navigator = null

## The VBoxContainer we injected the navigator into (script editor internal)
var _nav_injected_parent = null

## Tracks if a vg_control drag was in progress (for detecting drag end)
var _vg_drag_active: bool = false

## Reentrancy guard: prevents _handle_vg_drop_delayed from recursing.
## Auto-resets after 2 seconds to prevent permanent lockout from edge cases.
var _vg_drop_in_progress: bool = false
var _vg_drop_in_progress_time: int = 0  # msec when set to true

## Tracks the currently active main screen ("2D", "3D", "Script", "AssetLib").
## Updated by _on_main_screen_changed. Used to gate scene-tree operations that
## crash when attempted from the wrong screen.
var _current_main_screen: String = "2D"

## VB6 Layout Manager — toolbar toggle for VB6/Godot IDE modes
var _layout_manager = null

## VB6 mode toggle button in main toolbar (near 2D/3D/Script)
var _vb6_toggle_button: Button = null

## VB6-style Project Explorer panel (tree of Forms/Modules)
var _project_explorer = null

## VB6-style Properties Inspector (managed by layout manager)
var _properties_inspector = null

## FileSystem browser — shown in place of Properties when Code Editor is active
var _vg_file_browser = null

## Hex Editor window — opened on demand from FileSystem browser or Tools menu
var _hex_editor = null

## VB6-style Color Palette toolbar for quick ForeColor/BackColor picking
var _color_palette = null

## VB6 Main Screen control (registered as editor tab alongside 2D/3D/Script)
var _vb6_main_screen = null

## C++ Form Designer canvas — the custom form editor that bypasses Godot's scene tree
var _form_designer: Control = null

## Live animation preview manager for custom controls in the Form Designer
var _live_preview_mgr: Node = null

## Composite VB6 IDE layout: Toolbox | Canvas | Properties — all in one main screen
var _ide_layout: VBoxContainer = null

## Saved split offsets for IDE panels (persist across restarts)
var _saved_main_split_offset: int = 200       ## Toolbox | rest
var _saved_canvas_right_offset: int = -280    ## Canvas | right panels

## Tracks Godot editor chrome visibility for Form Designer mode.
## Docks are hidden via EditorInterface.set_distraction_free_mode();
## these 3 bars need additional manual hiding in _process().
var _godot_menu_bar: Control = null           ## Godot's top MenuBar (File/Scene/Project/Debug/Editor/Help)
var _godot_status_bar: Control = null         ## Status bar at the very bottom of the editor
var _godot_title_bar_hbox: Control = null     ## Title bar HBox (run buttons, renderer dropdown etc.)
var _godot_bottom_panel: Control = null       ## Bottom panel container (Output/Debugger/Audio/etc.)
var _godot_main_vsplit: SplitContainer = null ## Main vertical SplitContainer (viewport vs bottom panel)
var _godot_main_vsplit_offset: int = 0        ## Saved split offset to restore later
var _godot_docks_hidden: bool = false
var _godot_original_title: String = ""        ## Cached original window title for restore
var _chrome_to_keep_hidden: Array = []        ## Menu/title/status bars that _process() keeps hidden
var _bottom_panel_search_done: bool = false    ## Guard for lazy bottom-panel search in _process()

## VB6-style menu bar above the form designer canvas
var _vb6_menu_bar: MenuBar = null
## VB6-style coordinate/size display label in toolbar
var _coord_label: Label = null
## VB6-style status bar at bottom of the IDE layout
var _status_bar: Label = null

## Cached theme dictionary — loaded once from vg_form_designer_theme.gd with hardcoded fallbacks.
## Access any theme value as _theme["key"].  Edit vg_form_designer_theme.gd to customize.
var _theme: Dictionary = {}

## Tracks whether VG panels are currently in Godot docks
var _vg_panels_docked: bool = false

## Tracks whether VG toolbars are currently in the 2D canvas editor menu
var _vg_toolbars_in_container: bool = false

## VB6-style Data Tips — hover over variables during debugging
var _data_tips = null

## Embedded VB6-style code editor (replaces canvas in-place)
var _embedded_code_editor = null
## Whether the IDE is currently showing the code view (vs form view)
var _showing_code_view: bool = false
## Whether the IDE is currently showing the 3D view (vs form/code view)
var _showing_3d_view: bool = false
## Embedded 3D Scene Editor (hidden unless vg/scene_editors/simple_2d_3d is enabled)
var _vg_3d_editor = null
## Pending 3D double-click info: stashed when scene needs saving first
var _pending_3d_dblclick: Dictionary = {}  # {node_name, event_suffix, event_params}
## Whether the IDE is currently showing the 2D scene view (vs form/code/3D view)
var _showing_2d_view: bool = false
## Embedded 2D Scene Editor (hidden unless vg/scene_editors/simple_2d_3d is enabled)
var _vg_2d_editor = null
## Toolbar 2D / 3D view buttons — tooltips updated when scene-editor setting changes
var _view_2d_btn: Button = null
var _view_3d_btn: Button = null
## Pending 2D double-click info: stashed when scene needs saving first
var _pending_2d_dblclick: Dictionary = {}  # {node_name, event_suffix, event_params}
## Whether the IDE is currently showing the Sprite Editor view
var _showing_sprite_view: bool = false
var _showing_vector_view: bool = false
var _showing_grid_view: bool = false
## Embedded Sprite Editor (Piskel-style pixel art editor)
var _vg_sprite_editor = null
var _vg_sprite_float: PanelContainer = null
var _sprite_editor_mount: Node = null
var _vg_vector_editor = null
var _vg_grid_editor = null

## Whether the IDE is currently showing a plugin view (e.g. AGCK)
var _showing_plugin_view: bool = false
## Plugin Manager — discovers & manages VG IDE plugins from plugins/ directory
var _vg_plugin_manager = null

## Command Palette / Quick Open (Ctrl+P, Ctrl+Shift+P).
## Created lazily on first invocation to keep startup snappy.
var _vg_command_palette = null

## UI Forms — Godot 2D toolbar button + control picker popup.
## Loaded directly from visual_gasic_plugin.gd (not via vg_plugin_base /
## plugin manager) so the button lives in Godot's native 2D canvas toolbar
## and does not depend on the VG IDE panel being visible.
var _ui_forms_btn: Button = null
var _ui_forms_picker: Window = null
var _ui_forms_adapter = null   # ui_forms_viewport_adapter.gd instance

## Placement state — set when user picks a control from the picker.
## The type name ("Button", "Label", …) while placement is armed; "" when idle.
var _ui_forms_armed_type: String = ""

## Three 2D toolbar buttons for VG control placement and wiring.
var _vg_canvas_tools_menu: MenuButton = null
var _vg_props_btn: Button = null   ## unused; kept for cleanup compat
var _vg_project_explorer_btn: Button = null
var _vg_code_editor_btn: Button = null
var _vg_ui_forms_toggle_btn: Button = null
var _vg_tools_menu_btn: MenuButton = null
const _VG_MENU_CODE := 1
const _VG_MENU_CTRL := 2
const _VG_MENU_PROPS := 3
const _VG_MENU_PROJECT := 4
const _VG_MENU_WIRE := 5
var _vg_project_explorer_window: PanelContainer = null
var _project_explorer_stow: Dictionary = {}
var _wire_event_btn: Button = null ## "Wire Event"     — create VB6 event stub
## Prototype .tscn path while armed VG placement is active; "" when idle.
var _vg_ctrl_armed_path: String = ""

## Floating Toolbox panel (opened from 2D canvas right-click menu).
## NOT a Window — a Control in the same viewport so drag-and-drop works.
var _ui_forms_toolbox_window: PanelContainer = null
## Floating VG Properties panel (opened from 2D canvas right-click menu).
var _ui_forms_props_window: PanelContainer = null
## Floating VG Help + Sprite assist (Godot Script editor / native IDE users).
var _vg_help_window: PanelContainer = null
var _vg_help_btn: Button = null
var _vg_help_toolbar_btn: Button = null
## Floating host for the embedded code editor on Godot Script/2D/3D screens.
var _vg_code_editor_float: PanelContainer = null
var _vg_code_float_layout_hooked: bool = false
var _vg_workspace_session_active: bool = false
## False until editor startup finishes — blocks script-tab sync from auto-opening floats.
var _vg_editor_startup_complete: bool = false
var _embedded_assist_caret_hooked: CodeEdit = null
var _float_assist: Dictionary = {}
var _native_assist_connected: CodeEdit = null
var _native_sprite_lines: Array = []
var _native_vector_lines: Array = []
const _DualEditorBridge := preload("res://addons/visual_gasic/vg_dual_editor_bridge.gd")
const _VGThemeUtils := preload("res://addons/visual_gasic/vg_theme_utils.gd")
var _dual_editor_bridge = _DualEditorBridge.new()
var _native_stale_strip: PanelContainer = null
var _native_stale_injected_parent: Control = null
var _native_stale_applying: bool = false
## Canvas right-click context menu (EditorContextMenuPlugin).
var _ui_forms_ctx_plugin: RefCounted = null

## Snippet Browser dialog (v2.4.1)
var _snippet_browser = null

## Theme Picker dialog (v2.4.1)
var _theme_picker = null

## Profiler Panel (v2.6.0) — bottom panel for bytecode profiling
var _profiler_panel = null

## Controls Inspector (v4.3.0) — Visual Form Debugger panel
var _controls_inspector = null

## Exception Assistant — VB6-style error popup
var _exception_assistant = null
var _ai_repair_dialog = null

## Package Browser (v4.3.0) — Package Manager panel
var _package_browser = null

## Vibe Code panel (v4.4.0) — local Ollama-powered code assistant
var _ai_help_panel = null
var _narcea_live_capture = null
var _vg_bottom_float: PanelContainer = null
var _narcea_toolbar_btn: Button = null  ## Top-bar "VG Panels" — opens debugger / bottom tabs float
var _vg_panels_btn: Button = null

## Tip of the Day dialog (v3.5)
var _tip_of_day_dialog: Window = null
var _tip_label: Label = null
var _tip_checkbox: CheckBox = null
var _tip_index: int = 0
var _show_tips_on_startup: bool = true
var _tip_shown_this_session: bool = false

# =============================================================================
# PLUGIN LIFECYCLE
# =============================================================================

## Called when the plugin enters the editor tree.
## Initializes all plugin components including:
## - Import plugin for .frm files
## - Debugger plugin for remote debugging
## - Immediate Window (bottom panel)
## - Toolbox with control palette (left dock)
## - Code Navigator and Property Inspector
## - Tool menu items
## - Script editor context menu for rename refactoring
func _enter_tree():
	# Store self for static retrieval
	get_editor_interface().get_base_control().set_meta("visual_gasic_plugin_instance", self)

	_data_export_plugin = preload("vg_data_export_plugin.gd").new()
	add_export_plugin(_data_export_plugin)

	# Record this project in the cross-project recent list so the VG
	# launcher can skip Godot's Project Manager and reopen it directly.
	_record_recent_vg_project()

	# If the welcome shell dropped a `launching.flag` while waiting for
	# us to come up, clear it once the IDE UI has finished building so
	# the shell knows we're ready and can drop its loading splash.
	call_deferred("_clear_vg_launching_flag")

	# If the welcome shell dropped a Narcea seed, hand it to the AI panel
	# once everything is constructed (deferred so _ai_panel exists).
	call_deferred("_consume_narcea_seed_if_present")

	# Enable input processing so _input() fires for our keyboard shortcuts
	set_process_input(true)

	# Register VG project settings so they surface in Project Settings UI.
	# vg/default_mode controls which editor opens on project load:
	#   "code"  — open the first .vg module in the code editor (default)
	#   "forms" — open the first form in the Form Designer (legacy / opt-in)
	# Unset is treated as "code".
	_register_project_setting(
		"vg/default_mode",
		"code",
		TYPE_STRING,
		PROPERTY_HINT_ENUM,
		"code,forms"
	)

	# vg/first_run_completed gates the first-run welcome / project-type
	# picker. Set automatically the first time the user makes a choice.
	_register_project_setting(
		"vg/first_run_completed",
		false,
		TYPE_BOOL
	)

	# When true, empty new projects show the project-type wizard on first open.
	# Default true — Asset Library installs get the same plugin picker as installers.
	_register_project_setting(
		"vg/auto_show_project_wizard",
		true,
		TYPE_BOOL
	)

	_register_project_setting(
		"vg/ai/cursor_allow_vg_tools",
		false,
		TYPE_BOOL
	)

	_register_project_setting(
		"vg/ai/allow_web_fetch",
		true,
		TYPE_BOOL
	)

	_register_project_setting(
		"vg/ai/reference_offer_enabled",
		true,
		TYPE_BOOL
	)

	_register_project_setting(
		"vg/ai/reference_offer_seconds",
		5,
		TYPE_INT
	)

	_register_project_setting(
		"vg/classic/enabled",
		false,
		TYPE_BOOL
	)
	_register_project_setting(
		"vg/classic/clip_playfield",
		true,
		TYPE_BOOL
	)

	_register_project_setting(
		"vg/datafile/external_editor",
		"",
		TYPE_STRING,
		PROPERTY_HINT_GLOBAL_FILE,
		"*"
	)

	# Legacy key — migrated reads in vg_datafile_external.gd
	_register_project_setting(
		"vg/datafile/tiled_executable",
		"",
		TYPE_STRING,
		PROPERTY_HINT_GLOBAL_FILE,
		"*"
	)

	_ensure_scene_editor_project_settings()
	_ensure_vg_editor_project_settings()
	_register_narcea_live_project_settings()
	_register_evidence_project_settings()
	_register_python_project_settings()

	if not ProjectSettings.settings_changed.is_connected(_on_vg_project_settings_changed):
		ProjectSettings.settings_changed.connect(_on_vg_project_settings_changed)

	# Register AI provider keys in EditorSettings so they appear under
	# Editor > Editor Settings > Visual Gasic / AI and are shared globally
	# across all Godot projects (never stored in project.godot).
	var _es := get_editor_interface().get_editor_settings()
	_register_editor_setting(_es, "visual_gasic/ai/openai_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/claude_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/gemini_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/deepseek_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/qwen_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/codeium_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/amazonq_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/amazonq_host", "localhost", TYPE_STRING, PROPERTY_HINT_NONE, "")
	_register_editor_setting(_es, "visual_gasic/ai/amazonq_port", 8080, TYPE_INT, PROPERTY_HINT_RANGE, "1,65535")
	_register_editor_setting(_es, "visual_gasic/ai/amazonq_use_tls", false, TYPE_BOOL, PROPERTY_HINT_NONE, "")
	_register_editor_setting(_es, "visual_gasic/ai/cursor_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/custom_providers", "[]", TYPE_STRING, PROPERTY_HINT_MULTILINE_TEXT, "")
	for custom_provider in preload("res://addons/visual_gasic/vg_ai_custom_providers.gd").load_records(_es):
		_register_editor_setting(_es, "visual_gasic/ai/" + custom_provider.id + "_key", "", TYPE_STRING, PROPERTY_HINT_PASSWORD, "")
	_register_editor_setting(_es, "visual_gasic/ai/preferred_provider", "ollama", TYPE_STRING, PROPERTY_HINT_NONE, "")
	_register_editor_setting(_es, "visual_gasic/ai/migrated_to_editor_settings", false, TYPE_BOOL)
	# Narcea window geometry (persists across sessions via EditorSettings)
	_register_editor_setting(_es, "visual_gasic/narcea/window_x", -1.0, TYPE_FLOAT)
	_register_editor_setting(_es, "visual_gasic/narcea/window_y", -1.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_PANELS_FLOAT_W, -1.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_PANELS_FLOAT_H, -1.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_PANELS_FLOAT_USER, false, TYPE_BOOL)
	_register_editor_setting(_es, ES_CODE_FLOAT_X, -1.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_CODE_FLOAT_Y, -1.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_CODE_FLOAT_W, 900.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_CODE_FLOAT_H, 560.0, TYPE_FLOAT)
	_register_editor_setting(_es, ES_CODE_FLOAT_USER, false, TYPE_BOOL)
	_register_editor_setting(_es, ES_WORKSPACE_USER, false, TYPE_BOOL)
	for key in [ES_WS_HELP_X, ES_WS_HELP_Y, ES_WS_HELP_W, ES_WS_HELP_H,
			ES_WS_TOOLBOX_X, ES_WS_TOOLBOX_Y, ES_WS_TOOLBOX_W, ES_WS_TOOLBOX_H,
			ES_WS_PROPS_X, ES_WS_PROPS_Y, ES_WS_PROPS_W, ES_WS_PROPS_H,
			ES_WS_CODE_X, ES_WS_CODE_Y, ES_WS_CODE_W, ES_WS_CODE_H,
			ES_WS_EXPLORER_X, ES_WS_EXPLORER_Y, ES_WS_EXPLORER_W, ES_WS_EXPLORER_H]:
		_register_editor_setting(_es, key, -1.0, TYPE_FLOAT)

	# Import Plugin
	import_plugin = preload("res://addons/visual_gasic/frm_import_plugin.gd").new()
	add_import_plugin(import_plugin)
	
	# Debugger Plugin for remote debugging
	var debugger_script = load("res://addons/visual_gasic/vg_debugger_plugin.gd")
	if debugger_script:
		debugger_plugin = debugger_script.new()
		if debugger_plugin.has_method("bind_vg_main_plugin"):
			debugger_plugin.bind_vg_main_plugin(self)
		add_debugger_plugin(debugger_plugin)
		if debugger_plugin.has_signal("tweak_ai_edit_requested"):
			debugger_plugin.tweak_ai_edit_requested.connect(_on_tweak_ai_edit_requested)
		_ensure_narcea_live_capture()
	
	# Add autoload for game-side debug handler
	if not ProjectSettings.has_setting("autoload/VGDebugHandler"):
		add_autoload_singleton("VGDebugHandler", "res://addons/visual_gasic/vg_debug_handler.gd")
	
	# Immediate Window - Load dynamically to avoid preload issues
	var immediate_window_script = load("res://addons/visual_gasic/immediate_window.gd")
	if immediate_window_script:
		immediate_window = immediate_window_script.new()
		# Pass the debugger plugin reference
		if immediate_window.has_method("set_debugger_plugin"):
			immediate_window.set_debugger_plugin(debugger_plugin)
		if is_instance_valid(_narcea_live_capture) and immediate_window.has_method("set_narcea_live_capture"):
			immediate_window.set_narcea_live_capture(_narcea_live_capture)
		# Don't add to bottom panel — will be embedded in the code editor's
		# tabbed bottom panel via set_immediate_window() once the editor exists.
		add_child(immediate_window)  # Keep in scene tree for _ready()
		immediate_window.visible = false
	else:
		print("Warning: Could not load immediate_window.gd")

	# Create Toolbox container — C++ VisualGasicToolbox will be added inside
	toolbox = VBoxContainer.new()
	toolbox.name = "Toolbox"
	toolbox.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	toolbox.size_flags_vertical = Control.SIZE_EXPAND_FILL

	setup_toolbox()
	_setup_toolbox_context_menu()
	
	# Create Code Navigator (will be injected above the code editor, VB6-style)
	_code_navigator = loading_code_navigator()
	if _code_navigator:
		_code_navigator.setup(self)
		# Connect debugger plugin for breakpoint navigation
		if debugger_plugin and _code_navigator.has_method("set_debugger_plugin"):
			_code_navigator.set_debugger_plugin(debugger_plugin)
		# Hide until injected into script editor
		_code_navigator.visible = false

	# Create Property Inspector (NOT docked yet — will be docked on VB6 mode toggle)
	_properties_inspector = loading_inspector()
	if _properties_inspector:
		_properties_inspector.setup(self)
		add_child(_properties_inspector)  # Keep in scene tree for _ready()
		_properties_inspector.visible = false
		print("VisualGasic: Properties Inspector created (will dock in VB6 mode)")

	# Create FileSystem Browser (shown instead of Properties in Code Editor view)
	_vg_file_browser = loading_file_browser()
	if _vg_file_browser:
		_vg_file_browser.setup(self)
		add_child(_vg_file_browser)  # Keep in scene tree for _ready()
		_vg_file_browser.visible = false
		print("VisualGasic: FileSystem Browser created")

	# Toolbox NOT docked yet — will be docked on VB6 mode toggle
	add_child(toolbox)  # Keep in scene tree so C++ VisualGasicToolbox builds its UI
	toolbox.visible = false
	print("VisualGasic: Toolbox created (will dock in VB6 mode)")
	
	# Add Alignment Toolbar for form designer
	var alignment_script = load("res://addons/visual_gasic/alignment_toolbar.gd")
	if alignment_script:
		alignment_toolbar = alignment_script.new()
		alignment_toolbar.name = "VG Alignment"
		alignment_toolbar.setup(self)
		add_child(alignment_toolbar)  # NOT in container yet — added on VB6 mode toggle
		alignment_toolbar.visible = false
		print("VisualGasic: Alignment toolbar created (will add to 2D bar in VB6 mode)")
	
	# Add Form Preview Toolbar
	var preview_script = load("res://addons/visual_gasic/form_preview_toolbar.gd")
	if preview_script:
		form_preview_toolbar = preview_script.new()
		form_preview_toolbar.name = "VG Preview"
		form_preview_toolbar.setup(self)
		add_child(form_preview_toolbar)  # NOT in container yet — added on VB6 mode toggle
		form_preview_toolbar.visible = false
		print("VisualGasic: Preview toolbar created (will add to 2D bar in VB6 mode)")
		if form_preview_toolbar.has_method("add_menu_item"):
			form_preview_toolbar.add_menu_item("Toggle Tweak Overlay", Callable(self, "_on_toggle_tweak_overlay"))
	
	# Add VB6-style Color Palette toolbar
	var color_palette_script = load("res://addons/visual_gasic/color_palette_toolbar.gd")
	if color_palette_script:
		_color_palette = color_palette_script.new()
		_color_palette.name = "VG Color Palette"
		_color_palette.setup(self)
		add_child(_color_palette)  # NOT in container yet — added on VB6 mode toggle
		_color_palette.visible = false
		print("VisualGasic: Color palette created (will add to 2D bar in VB6 mode)")
	
	# Add VB6-style Data Tips (hover variable values during debugging)
	var data_tips_script = load("res://addons/visual_gasic/vg_data_tips.gd")
	if data_tips_script and data_tips_script.can_instantiate():
		_data_tips = data_tips_script.new()
		if is_instance_valid(_data_tips):
			add_child(_data_tips)
			_data_tips.setup(self)
			# Wire Data Tips to debugger signals
			if debugger_plugin:
				debugger_plugin.variables_list_received.connect(_on_data_tips_variables_received)
				debugger_plugin.debug_continued.connect(_on_data_tips_debug_ended)
				debugger_plugin.debug_session_stopped.connect(_on_data_tips_debug_ended)
			print("VisualGasic: Data Tips initialized")
		else:
			push_warning("VisualGasic: Data Tips .new() failed — skipping")
	else:
		push_warning("VisualGasic: Data Tips script failed to load — skipping")
	
	# Create Snippet Browser (v2.4.1)
	var snippet_browser_script = load("res://addons/visual_gasic/vg_snippet_browser.gd")
	if snippet_browser_script:
		_snippet_browser = snippet_browser_script.new()
		add_child(_snippet_browser)
		_snippet_browser.snippet_insert_requested.connect(_on_snippet_insert)
		print("VisualGasic: Snippet Browser created")
	
	# Create Theme Picker (v2.4.1)
	var theme_picker_script = load("res://addons/visual_gasic/vg_theme_picker.gd")
	if theme_picker_script:
		_theme_picker = theme_picker_script.new()
		add_child(_theme_picker)
		_theme_picker.vg_theme_changed.connect(_on_theme_changed)
		print("VisualGasic: Theme Picker created")
	
	# Hex Editor is created in _embed_ide_bottom_panels() once the IDE is ready
	
	# Create Profiler Panel (v2.6.0) — will be embedded in VB6 IDE bottom tabs
	var profiler_script = load("res://addons/visual_gasic/vg_profiler_panel.gd")
	if profiler_script:
		_profiler_panel = profiler_script.new()
		if _profiler_panel.has_method("set_debugger_plugin"):
			_profiler_panel.set_debugger_plugin(debugger_plugin)
		add_child(_profiler_panel)  # Park on plugin until IDE is ready
		_profiler_panel.visible = false
		print("VisualGasic: Profiler Panel created (will embed in IDE)")
	
	# Controls Inspector — mothballed for v6 Godot-first (experimental legacy IDE only).
	if _use_legacy_vg_ide_main_screen():
		var inspector_script = load("res://addons/visual_gasic/vg_controls_inspector.gd")
		if inspector_script:
			_controls_inspector = inspector_script.new()
			_controls_inspector.setup(debugger_plugin)
			if debugger_plugin:
				debugger_plugin.form_controls_received.connect(_on_form_controls_received)
				debugger_plugin.debug_break_hit.connect(_on_debug_break_for_controls_inspector)
				debugger_plugin.debug_continued.connect(_on_debug_continued_for_controls_inspector)
				debugger_plugin.debug_session_stopped.connect(_on_debug_stopped_for_controls_inspector)
			_controls_inspector.navigate_to_event.connect(_on_controls_navigate_to_event)
			add_child(_controls_inspector)
			_controls_inspector.visible = false
			print("VisualGasic: Controls Inspector created (experimental IDE only)")
	if debugger_plugin:
		debugger_plugin.debug_break_hit.connect(_on_debug_break_navigate)
		debugger_plugin.debug_break_hit.connect(_on_run_to_cursor_break_hit)

	# Create Exception Assistant (VB6-style error popup)
	var exception_script = load("res://addons/visual_gasic/vg_exception_assistant.gd")
	if exception_script:
		_exception_assistant = exception_script.new()
		add_child(_exception_assistant)
		_exception_assistant.debug_requested.connect(_on_exception_debug)
		_exception_assistant.continue_requested.connect(_on_exception_continue)
		_exception_assistant.end_requested.connect(_on_exception_end)
		if _exception_assistant.has_signal("ai_help_requested"):
			_exception_assistant.ai_help_requested.connect(_on_exception_ask_ai)
		if _exception_assistant.has_signal("ai_repair_requested"):
			_exception_assistant.ai_repair_requested.connect(_on_exception_ai_repair)
		if debugger_plugin:
			if debugger_plugin.has_signal("error_break_received"):
				debugger_plugin.error_break_received.connect(_on_error_break_received)
			if debugger_plugin.has_signal("set_next_statement_failed"):
				debugger_plugin.set_next_statement_failed.connect(_on_set_next_statement_failed)
			# Call Stack Navigation — when a frame is inspected, update variables
			if debugger_plugin.has_signal("stack_level_locals_received"):
				debugger_plugin.stack_level_locals_received.connect(_on_stack_level_locals_received)
		print("VisualGasic: Exception Assistant created")

	# Package Browser — mothballed for v6 (local vg_packages/ still works; no bottom tab).
	if _use_legacy_vg_ide_main_screen():
		var pkg_browser_script = load("res://addons/visual_gasic/vg_package_browser.gd")
		if pkg_browser_script:
			_package_browser = pkg_browser_script.new()
			_package_browser.setup(EditorInterface.get_editor_paths().get_project_settings_dir().get_base_dir())
			add_child(_package_browser)
			_package_browser.visible = false
			print("VisualGasic: Package Browser created (experimental IDE only)")
	
	# Create Vibe Code panel — appears in Godot bottom panel by default (Godot IDE mode).
	# In VG IDE mode it is re-parented into the embedded code editor's bottom tabs.
	_ensure_ai_help_panel()
	
	# Register custom .vg file icon in the editor theme
	call_deferred("_register_vg_file_icon")
	
	# Create VB6 Project Explorer (right-upper dock in VB6 mode)
	var proj_explorer_script = load("res://addons/visual_gasic/vb6_project_explorer.gd")
	if proj_explorer_script:
		_project_explorer = proj_explorer_script.new()
		_project_explorer.setup(self)
		add_child(_project_explorer)  # Keep in scene tree for _ready()
		_project_explorer.visible = false
		print("VisualGasic: Project Explorer created (will dock in VB6 mode)")

	# NOTE: No VB6 main screen tab. The form designer IS the 2D viewport.
	# VB6 mode = 2D viewport + VG dock panels + VG toolbars.
	# Toggled via Project > Tools > Toggle VG IDE Layout.

	# Create VB6 Layout Manager
	var layout_mgr_script = load("res://addons/visual_gasic/vb6_layout_manager.gd")
	if layout_mgr_script:
		_layout_manager = layout_mgr_script.new()
		_layout_manager.setup(self, toolbox, _project_explorer, _properties_inspector, [alignment_toolbar, _color_palette, form_preview_toolbar])
		add_child(_layout_manager)
		_layout_manager.layout_changed.connect(_on_vb6_mode_changed)
		print("VisualGasic: Added 'Toggle VG IDE Layout' and 'Toggle Tweak Overlay' to Project > Tools menu")
	# Narcea shortcut registered via VGasic Tools submenu

	# NOTE: The "Form Designer" button in the main screen bar is created
	# automatically by Godot because _has_main_screen() returns true.
	# No manual button needed — Godot handles pressed-state, visibility,
	# and calls _make_visible() when the user clicks it.

	# =========================================================================
	# BUILD COMPOSITE VB6 IDE LAYOUT
	# Instead of docking panels into Godot docks (which causes cascade issues),
	# embed Toolbox + FormDesigner + Properties into ONE main screen widget.
	# This creates an authentic VB6 IDE experience.
	# =========================================================================
	if ClassDB.class_exists("VisualGasicFormDesigner"):
		# Load theme configuration (safe — falls back to hardcoded defaults)
		_load_theme_config()

		# --- Form Designer Canvas (center) ---
		_form_designer = ClassDB.instantiate("VisualGasicFormDesigner")
		_form_designer.name = "FormDesignerCanvas"
		_form_designer.new_form("Form1")
		# Connect signals
		_form_designer.control_selected.connect(_on_fd_control_selected)
		_form_designer.control_deselected.connect(_on_fd_control_deselected)
		_form_designer.form_modified.connect(_on_fd_form_modified)
		_form_designer.control_double_clicked.connect(_on_fd_control_double_clicked)
		if _form_designer.has_signal("status_changed"):
			_form_designer.status_changed.connect(_on_fd_status_changed)
		if _form_designer.has_signal("form_resized"):
			_form_designer.form_resized.connect(_on_fd_form_resized)
		if _form_designer.has_signal("control_right_clicked"):
			_form_designer.control_right_clicked.connect(_on_fd_control_right_clicked)
		if _form_designer.has_signal("scene_file_dropped"):
			_form_designer.scene_file_dropped.connect(_on_fd_scene_file_dropped)
		if _form_designer.has_signal("game_ui_mode_changed"):
			_form_designer.game_ui_mode_changed.connect(_on_game_ui_mode_changed)
		# Keyboard fallback: catch shortcuts when canvas has focus
		_form_designer.gui_input.connect(_on_canvas_gui_input)

		# --- Live Preview Manager (animated custom controls) ---
		var LivePreviewMgr = load("res://addons/visual_gasic/vg_live_preview_manager.gd")
		if LivePreviewMgr:
			_live_preview_mgr = LivePreviewMgr.new(self, _form_designer)
			add_child(_live_preview_mgr)

		# --- Build the composite layout ---
		# VBoxContainer root: Menu | Toolbar | [Toolbox | Canvas | Properties] | Status
		_ide_layout = VBoxContainer.new()
		_ide_layout.name = "VB6_IDE_Layout"
		_ide_layout.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		_ide_layout.size_flags_vertical = Control.SIZE_EXPAND_FILL
		# Apply VB6 light theme IMMEDIATELY so all children inherit it
		_ide_layout.theme = _build_vb6_theme()

		# ── VB6 Menu Bar row: [MenuBar ←left | spacer | Plugin buttons → right] ──
		_vb6_menu_bar = _create_vb6_menu_bar()
		var menu_row = HBoxContainer.new()
		menu_row.name = "MenuBarRow"
		menu_row.add_child(_vb6_menu_bar)
		var menu_spacer = Control.new()
		menu_spacer.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		menu_row.add_child(menu_spacer)
		# Plugin buttons container — right-aligned in the menu bar row
		var plugin_strip = HBoxContainer.new()
		plugin_strip.name = "PluginStrip"
		plugin_strip.add_theme_constant_override("separation", 4)
		menu_row.add_child(plugin_strip)
		_ide_layout.add_child(menu_row)

		# ── Top toolbar row (full width, with VB6 light grey background) ──
		var toolbar_panel = PanelContainer.new()
		toolbar_panel.name = "ToolbarPanel"
		var tb_sb = StyleBoxFlat.new()
		tb_sb.bg_color = _theme.get("panel_background", Color("#F0EDE8"))
		tb_sb.border_color = _theme.get("panel_border", Color(0.72, 0.71, 0.68))
		tb_sb.border_width_bottom = 1
		tb_sb.content_margin_left = 4
		tb_sb.content_margin_right = 4
		tb_sb.content_margin_top = 2
		tb_sb.content_margin_bottom = 2
		toolbar_panel.add_theme_stylebox_override("panel", tb_sb)
		var toolbar_row = HBoxContainer.new()
		toolbar_row.name = "ToolbarRow"
		# Move alignment/preview/color toolbars into the embedded row
		for tb in [alignment_toolbar, form_preview_toolbar, _color_palette]:
			if is_instance_valid(tb):
				if tb.get_parent() == self:
					remove_child(tb)
				tb.visible = true
				toolbar_row.add_child(tb)

		# ── Tweak overlay toggle — visible in the VG toolbar row for easy access.
		var tweak_btn = Button.new()
		tweak_btn.name = "ToggleTweakOverlayBtn"
		tweak_btn.text = "Tweak"
		tweak_btn.tooltip_text = "Toggle the runtime tweak overlay (Ctrl+Shift+T)"
		tweak_btn.flat = false
		tweak_btn.add_theme_font_size_override("font_size", 11)
		tweak_btn.add_theme_color_override("font_color", Color(1.0, 1.0, 1.0))
		var tweak_style = StyleBoxFlat.new()
		tweak_style.bg_color = Color(0.15, 0.45, 0.45)
		tweak_style.set_corner_radius_all(4)
		tweak_style.content_margin_left = 8
		tweak_style.content_margin_right = 8
		tweak_style.content_margin_top = 2
		tweak_style.content_margin_bottom = 2
		tweak_btn.add_theme_stylebox_override("normal", tweak_style)
		var tweak_hover = tweak_style.duplicate()
		tweak_hover.bg_color = Color(0.2, 0.55, 0.55)
		tweak_btn.add_theme_stylebox_override("hover", tweak_hover)
		var tweak_pressed = tweak_style.duplicate()
		tweak_pressed.bg_color = Color(0.1, 0.35, 0.35)
		tweak_btn.add_theme_stylebox_override("pressed", tweak_pressed)
		tweak_btn.pressed.connect(_on_toggle_tweak_overlay)
		toolbar_row.add_child(tweak_btn)

		# ── Coordinate/Size display (like VB6's "0, 0  4800 x 3600") ──
		var coord_sep = VSeparator.new()
		toolbar_row.add_child(coord_sep)
		_coord_label = Label.new()
		_coord_label.name = "CoordLabel"
		_coord_label.text = "600 x 400"
		_coord_label.add_theme_font_size_override("font_size", 11)
		_coord_label.add_theme_color_override("font_color", Color(0.15, 0.15, 0.15))
		_coord_label.custom_minimum_size.x = 80
		toolbar_row.add_child(_coord_label)

		# ── View Code / View Object toggle buttons (like VB6 toolbar) ──
		var view_sep = VSeparator.new()
		toolbar_row.add_child(view_sep)

		var view_code_btn = Button.new()
		view_code_btn.name = "ViewCodeBtn"
		view_code_btn.text = "</> Code"
		view_code_btn.tooltip_text = "View Code (F7)"
		view_code_btn.flat = true
		view_code_btn.add_theme_font_size_override("font_size", 11)
		view_code_btn.add_theme_color_override("font_color", Color(0.15, 0.15, 0.15))
		view_code_btn.add_theme_color_override("font_hover_color", Color(0.0, 0.0, 0.5))
		view_code_btn.pressed.connect(_on_view_code)
		toolbar_row.add_child(view_code_btn)

		var view_obj_btn = Button.new()
		view_obj_btn.name = "ViewObjectBtn"
		view_obj_btn.text = "\u25a3 Form"
		view_obj_btn.tooltip_text = "View Object (Shift+F7)"
		view_obj_btn.flat = true
		view_obj_btn.add_theme_font_size_override("font_size", 11)
		view_obj_btn.add_theme_color_override("font_color", Color(0.15, 0.15, 0.15))
		view_obj_btn.add_theme_color_override("font_hover_color", Color(0.0, 0.0, 0.5))
		view_obj_btn.pressed.connect(_on_view_object)
		# Hide when the Form Designer pseudo-plugin is disabled — otherwise
		# the user still sees a "Form" button that takes them back into the
		# designer they just opted out of.
		if ProjectSettings.has_setting("vg/form_designer_enabled") \
				and not bool(ProjectSettings.get_setting("vg/form_designer_enabled", true)):
			view_obj_btn.visible = false
		toolbar_row.add_child(view_obj_btn)

		# ── Show Indexes toggle — displays index badges on control arrays + Game UI controls ──
		var idx_sep = VSeparator.new()
		toolbar_row.add_child(idx_sep)

		var show_idx_btn = CheckButton.new()
		show_idx_btn.name = "ShowIndexesBtn"
		show_idx_btn.text = "Indexes"
		show_idx_btn.tooltip_text = "Show control array indexes and Game UI slot/button indexes on the form"
		show_idx_btn.button_pressed = false
		show_idx_btn.add_theme_font_size_override("font_size", 11)
		show_idx_btn.add_theme_color_override("font_color", Color(0.15, 0.15, 0.15))
		show_idx_btn.toggled.connect(_on_show_indexes_toggled)
		toolbar_row.add_child(show_idx_btn)

		# ── 3D View button — Godot native 3D by default; optional VG simple editor ──
		var view_3d_sep = VSeparator.new()
		toolbar_row.add_child(view_3d_sep)

		var view_3d_btn = Button.new()
		_view_3d_btn = view_3d_btn
		view_3d_btn.name = "View3DBtn"
		view_3d_btn.text = "3D"
		view_3d_btn.flat = false
		view_3d_btn.add_theme_font_size_override("font_size", 11)
		view_3d_btn.add_theme_color_override("font_color", Color(1.0, 1.0, 1.0))
		view_3d_btn.add_theme_color_override("font_hover_color", Color(1.0, 1.0, 0.7))
		var view_3d_style = StyleBoxFlat.new()
		view_3d_style.bg_color = Color(0.2, 0.35, 0.55)
		view_3d_style.set_corner_radius_all(4)
		view_3d_style.content_margin_left = 6
		view_3d_style.content_margin_right = 6
		view_3d_style.content_margin_top = 2
		view_3d_style.content_margin_bottom = 2
		view_3d_btn.add_theme_stylebox_override("normal", view_3d_style)
		var view_3d_hover = view_3d_style.duplicate()
		view_3d_hover.bg_color = Color(0.25, 0.45, 0.7)
		view_3d_btn.add_theme_stylebox_override("hover", view_3d_hover)
		var view_3d_pressed = view_3d_style.duplicate()
		view_3d_pressed.bg_color = Color(0.15, 0.25, 0.45)
		view_3d_btn.add_theme_stylebox_override("pressed", view_3d_pressed)
		view_3d_btn.pressed.connect(_on_3d_view_pressed)
		toolbar_row.add_child(view_3d_btn)

		# ── 2D Scene button — Godot native 2D by default; optional VG simple editor ──
		var view_2d_btn = Button.new()
		_view_2d_btn = view_2d_btn
		view_2d_btn.name = "View2DBtn"
		view_2d_btn.text = "2D"
		view_2d_btn.flat = false
		view_2d_btn.add_theme_font_size_override("font_size", 11)
		view_2d_btn.add_theme_color_override("font_color", Color(1.0, 1.0, 1.0))
		view_2d_btn.add_theme_color_override("font_hover_color", Color(0.7, 1.0, 0.7))
		var view_2d_style = StyleBoxFlat.new()
		view_2d_style.bg_color = Color(0.2, 0.45, 0.3)
		view_2d_style.set_corner_radius_all(4)
		view_2d_style.content_margin_left = 6
		view_2d_style.content_margin_right = 6
		view_2d_style.content_margin_top = 2
		view_2d_style.content_margin_bottom = 2
		view_2d_btn.add_theme_stylebox_override("normal", view_2d_style)
		var view_2d_hover = view_2d_style.duplicate()
		view_2d_hover.bg_color = Color(0.25, 0.55, 0.35)
		view_2d_btn.add_theme_stylebox_override("hover", view_2d_hover)
		var view_2d_pressed = view_2d_style.duplicate()
		view_2d_pressed.bg_color = Color(0.15, 0.35, 0.2)
		view_2d_btn.add_theme_stylebox_override("pressed", view_2d_pressed)
		view_2d_btn.pressed.connect(_on_2d_view_pressed)
		toolbar_row.add_child(view_2d_btn)
		_view_2d_btn = view_2d_btn
		_refresh_scene_view_button_tooltips()

		# ── Sprite Editor button — switches to embedded Piskel-style pixel art editor ──
		var view_sprite_btn = Button.new()
		view_sprite_btn.name = "ViewSpriteBtn"
		view_sprite_btn.text = "Sprite"
		view_sprite_btn.tooltip_text = "Sprite Editor — Piskel-style pixel art for 8-bit/16-bit game graphics"
		view_sprite_btn.flat = false
		view_sprite_btn.add_theme_font_size_override("font_size", 11)
		view_sprite_btn.add_theme_color_override("font_color", Color(1.0, 1.0, 1.0))
		view_sprite_btn.add_theme_color_override("font_hover_color", Color(1.0, 0.85, 0.7))
		var view_sprite_style = StyleBoxFlat.new()
		view_sprite_style.bg_color = Color(0.45, 0.25, 0.45)
		view_sprite_style.set_corner_radius_all(4)
		view_sprite_style.content_margin_left = 6
		view_sprite_style.content_margin_right = 6
		view_sprite_style.content_margin_top = 2
		view_sprite_style.content_margin_bottom = 2
		view_sprite_btn.add_theme_stylebox_override("normal", view_sprite_style)
		var view_sprite_hover = view_sprite_style.duplicate()
		view_sprite_hover.bg_color = Color(0.55, 0.30, 0.55)
		view_sprite_btn.add_theme_stylebox_override("hover", view_sprite_hover)
		var view_sprite_pressed = view_sprite_style.duplicate()
		view_sprite_pressed.bg_color = Color(0.35, 0.15, 0.35)
		view_sprite_btn.add_theme_stylebox_override("pressed", view_sprite_pressed)
		view_sprite_btn.pressed.connect(_on_sprite_view_pressed)
		toolbar_row.add_child(view_sprite_btn)

		var view_vector_btn = Button.new()
		view_vector_btn.name = "ViewVectorBtn"
		view_vector_btn.text = "Vector"
		view_vector_btn.tooltip_text = "Vector Editor — LINE/RECT/POLYLINE art for *Vector Data and .vgv files"
		view_vector_btn.flat = false
		view_vector_btn.add_theme_font_size_override("font_size", 11)
		view_vector_btn.add_theme_color_override("font_color", Color(1.0, 1.0, 1.0))
		view_vector_btn.add_theme_color_override("font_hover_color", Color(0.85, 0.9, 1.0))
		var view_vector_style = StyleBoxFlat.new()
		view_vector_style.bg_color = Color(0.25, 0.35, 0.55)
		view_vector_style.set_corner_radius_all(4)
		view_vector_style.content_margin_left = 6
		view_vector_style.content_margin_right = 6
		view_vector_style.content_margin_top = 2
		view_vector_style.content_margin_bottom = 2
		view_vector_btn.add_theme_stylebox_override("normal", view_vector_style)
		var view_vector_hover = view_vector_style.duplicate()
		view_vector_hover.bg_color = Color(0.32, 0.42, 0.65)
		view_vector_btn.add_theme_stylebox_override("hover", view_vector_hover)
		var view_vector_pressed = view_vector_style.duplicate()
		view_vector_pressed.bg_color = Color(0.18, 0.28, 0.45)
		view_vector_btn.add_theme_stylebox_override("pressed", view_vector_pressed)
		view_vector_btn.pressed.connect(_on_vector_view_pressed)
		toolbar_row.add_child(view_vector_btn)

		# ── Freeze Previews toggle — pauses live custom control animation ──
		var freeze_btn = Button.new()
		freeze_btn.name = "FreezePreviewsBtn"
		freeze_btn.text = "▶ Live"
		freeze_btn.tooltip_text = "Toggle live animation for custom control previews (❄ Freeze / ▶ Live)"
		freeze_btn.toggle_mode = true
		freeze_btn.flat = false
		freeze_btn.add_theme_font_size_override("font_size", 11)
		freeze_btn.add_theme_color_override("font_color", Color(1.0, 1.0, 1.0))
		var freeze_style = StyleBoxFlat.new()
		freeze_style.bg_color = Color(0.2, 0.4, 0.6)
		freeze_style.set_corner_radius_all(4)
		freeze_style.content_margin_left = 6
		freeze_style.content_margin_right = 6
		freeze_style.content_margin_top = 2
		freeze_style.content_margin_bottom = 2
		freeze_btn.add_theme_stylebox_override("normal", freeze_style)
		var freeze_pressed = freeze_style.duplicate()
		freeze_pressed.bg_color = Color(0.3, 0.3, 0.5)
		freeze_btn.add_theme_stylebox_override("pressed", freeze_pressed)
		var freeze_hover = freeze_style.duplicate()
		freeze_hover.bg_color = Color(0.3, 0.5, 0.7)
		freeze_btn.add_theme_stylebox_override("hover", freeze_hover)
		freeze_btn.toggled.connect(func(pressed: bool):
			if _live_preview_mgr:
				_live_preview_mgr.set_frozen(pressed)
				freeze_btn.text = "❄ Frozen" if pressed else "▶ Live"
		)
		toolbar_row.add_child(freeze_btn)

		# Wrap toolbar in a horizontal ScrollContainer so it doesn't overflow off-screen
		var toolbar_scroll = ScrollContainer.new()
		toolbar_scroll.name = "ToolbarScroll"
		toolbar_scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO
		toolbar_scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
		toolbar_scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		toolbar_scroll.custom_minimum_size.y = 34
		toolbar_scroll.add_child(toolbar_row)
		toolbar_panel.add_child(toolbar_scroll)
		_ide_layout.add_child(toolbar_panel)

		# ── Main 3-panel workspace: [Toolbox | Canvas | Properties] ──
		var main_hsplit = HSplitContainer.new()
		main_hsplit.name = "MainHSplit"
		main_hsplit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		main_hsplit.size_flags_vertical = Control.SIZE_EXPAND_FILL
		main_hsplit.dragger_visibility = SplitContainer.DRAGGER_VISIBLE
		main_hsplit.add_theme_constant_override("separation", 6)
		main_hsplit.add_theme_constant_override("minimum_grab_thickness", 8)

		# -- LEFT: Toolbox panel --
		var left_panel = PanelContainer.new()
		left_panel.name = "ToolboxPanel"
		left_panel.custom_minimum_size = Vector2(180, 0)
		left_panel.size_flags_horizontal = Control.SIZE_FILL
		left_panel.size_flags_vertical = Control.SIZE_EXPAND_FILL
		# Re-parent the existing toolbox into the left panel
		if is_instance_valid(toolbox) and toolbox.get_parent() == self:
			remove_child(toolbox)
		if is_instance_valid(toolbox):
			toolbox.visible = true
			left_panel.add_child(toolbox)
		main_hsplit.add_child(left_panel)

		# -- CENTER-RIGHT split: Canvas + Right panels --
		var canvas_right_split = HSplitContainer.new()
		canvas_right_split.name = "CanvasRightSplit"
		canvas_right_split.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		canvas_right_split.size_flags_vertical = Control.SIZE_EXPAND_FILL
		canvas_right_split.dragger_visibility = SplitContainer.DRAGGER_VISIBLE
		canvas_right_split.add_theme_constant_override("separation", 6)
		canvas_right_split.add_theme_constant_override("minimum_grab_thickness", 8)

		# ── Center stack: holds all swappable editors (canvas, code, 2D, 3D, sprite).
		# HSplitContainer only lays out 2 children correctly, so we wrap the
		# editors in a single MarginContainer that expands every child to fill
		# its area. Only one editor is visible at a time; the others sit
		# hidden in the stack.
		var center_stack = MarginContainer.new()
		center_stack.name = "CenterStack"
		center_stack.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		center_stack.size_flags_vertical = Control.SIZE_EXPAND_FILL
		canvas_right_split.add_child(center_stack)

		# ── Scrollable MDI workspace (canvas center) ──
		var canvas_scroll = ScrollContainer.new()
		canvas_scroll.name = "CanvasScroll"
		canvas_scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		canvas_scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
		canvas_scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO
		canvas_scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO
		_form_designer.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		_form_designer.size_flags_vertical = Control.SIZE_EXPAND_FILL
		canvas_scroll.add_child(_form_designer)
		center_stack.add_child(canvas_scroll)

		# ── Embedded Code Editor (hidden by default, replaces canvas on View Code) ──
		var ece_script = load("res://addons/visual_gasic/vg_embedded_code_editor.gd")
		if ece_script:
			_embedded_code_editor = ece_script.new()
			_embedded_code_editor.visible = false
			_embedded_code_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			_embedded_code_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
			_embedded_code_editor.view_object_requested.connect(_show_form_view)
			# Wire the "→ Edit in WN" nav-bar button to open the WN editor.
			if _embedded_code_editor.has_signal("edit_in_working_nodes_requested"):
				_embedded_code_editor.edit_in_working_nodes_requested.connect(
					_open_working_nodes_for_path)
			if _embedded_code_editor.has_signal("file_path_open_hex_requested"):
				_embedded_code_editor.file_path_open_hex_requested.connect(_on_hex_editor_open)
			if _embedded_code_editor.has_signal("file_path_open_hex_grid_requested"):
				_embedded_code_editor.file_path_open_hex_grid_requested.connect(_on_hex_editor_open_grid)
			if _embedded_code_editor.has_signal("file_path_open_sprite_requested"):
				_embedded_code_editor.file_path_open_sprite_requested.connect(open_sprite_editor)
			if _embedded_code_editor.has_signal("file_path_open_vector_requested"):
				_embedded_code_editor.file_path_open_vector_requested.connect(open_vector_editor)
			if _embedded_code_editor.has_signal("sprite_data_edit_requested"):
				_embedded_code_editor.sprite_data_edit_requested.connect(_on_sprite_data_edit_requested)
			if _embedded_code_editor.has_signal("vector_data_edit_requested"):
				_embedded_code_editor.vector_data_edit_requested.connect(_on_vector_data_edit_requested)
			if _embedded_code_editor.has_signal("file_path_open_grid_editor_requested"):
				_embedded_code_editor.file_path_open_grid_editor_requested.connect(open_grid_editor)
			if _embedded_code_editor.has_signal("file_path_reveal_browser_requested"):
				_embedded_code_editor.file_path_reveal_browser_requested.connect(_on_reveal_in_file_browser)
			if _embedded_code_editor.has_signal("file_path_open_external_requested"):
				_embedded_code_editor.file_path_open_external_requested.connect(_on_open_path_external)
			if _embedded_code_editor.has_signal("dual_editor_refresh_requested"):
				_embedded_code_editor.dual_editor_refresh_requested.connect(_refresh_embedded_from_native_editor)
			if _embedded_code_editor.has_signal("stale_banner_dismissed"):
				_embedded_code_editor.stale_banner_dismissed.connect(_on_embedded_stale_banner_dismissed)
			if _embedded_code_editor.has_signal("buffer_edited"):
				_embedded_code_editor.buffer_edited.connect(_on_embedded_buffer_edited)
			if _embedded_code_editor.has_signal("file_loaded"):
				_embedded_code_editor.file_loaded.connect(_on_embedded_file_loaded)
			if _embedded_code_editor.has_signal("find_in_file_requested"):
				_embedded_code_editor.find_in_file_requested.connect(_on_find_in_file_requested)
			if _embedded_code_editor.has_signal("find_in_file_nav_requested"):
				_embedded_code_editor.find_in_file_nav_requested.connect(_on_find_in_file_nav_requested)
			center_stack.add_child(_embedded_code_editor)
			# Register with VGPluginRegistry so .vg / .gd opens can be routed
			# through registry.open_asset() generically (file-browser dbl-click,
			# command palette, third-party plugins). Low priority so any future
			# fancier code editor can outrank by simply declaring priority>10.
			VGPluginRegistry.get_instance().register_provider(
				"code_editor",
				{
					"name": "VG Code Editor",
					"provides": ["asset_editor.code", "asset_editor.text"],
					"handles_extensions": ["vg", "gd", "txt", "md", "cfg", "ini"],
					"priority": 10,
					"enabled": true,
				},
				_embedded_code_editor
			)
			print("VisualGasic: Embedded Code Editor created")
			call_deferred("_wire_data_tips_to_embedded_editor")
			call_deferred("_wire_breakpoint_sync_to_code_edit")
			call_deferred("_mirror_vg_breakpoints_to_godot_script_editor")
			# Connect FileSystem browser → open files in code editor
			if is_instance_valid(_vg_file_browser):
				_vg_file_browser.file_open_requested.connect(_on_file_browser_open_requested)
				_vg_file_browser.open_hex_editor_requested.connect(_on_hex_editor_open)
			# Embed the Immediate Window into the code editor's bottom panel.
			# Must be deferred — both nodes need _ready() to run first so their
			# UI children exist (TabContainer, HSplitContainer, etc.).
			if is_instance_valid(immediate_window):
				_embedded_code_editor.set_immediate_window.call_deferred(immediate_window)
				print("VisualGasic: Immediate Window embedding deferred")
			# Wire Output and System Console tabs to live data sources
			_wire_output_tabs.call_deferred()
			# Embed VG panels (Profiler, Controls, Packages, Vibe Code) into IDE bottom tabs
			_embed_ide_bottom_panels.call_deferred()

		# ── Embedded 3D Scene Editor (hidden by default, replaces canvas on 3D View) ──
		var vg3d_script = load("res://addons/visual_gasic/vg_3d_editor.gd")
		if vg3d_script:
			_vg_3d_editor = vg3d_script.new()
			_vg_3d_editor.visible = false
			_vg_3d_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			_vg_3d_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
			_vg_3d_editor.back_to_form_requested.connect(_show_form_view)
			_vg_3d_editor.node_double_clicked.connect(_on_3d_node_double_clicked)
			_vg_3d_editor.view_code_requested.connect(_on_3d_node_double_clicked)
			_vg_3d_editor.scene_saved.connect(_on_3d_scene_saved)
			# Wire 3D selection → Properties Inspector live update
			_vg_3d_editor.node_selected.connect(_on_3d_node_selected)
			_vg_3d_editor.selection_cleared.connect(_on_3d_selection_cleared)
			center_stack.add_child(_vg_3d_editor)
			VGPluginRegistry.get_instance().register_provider(
				"vg_3d_editor",
				{
					"name": "VG 3D Scene Editor",
					"provides": ["asset_editor.scene.3d"],
					"handles_extensions": ["tscn", "escn"],
					"priority": 8,  # below 2D so 2D wins for plain .tscn (most are 2D)
					"enabled": true,
				},
				_vg_3d_editor
			)
			print("VisualGasic: 3D Scene Editor created")

		# ── Embedded 2D Scene Editor (hidden by default, replaces canvas on 2D View) ──
		var vg2d_script = load("res://addons/visual_gasic/vg_2d_editor.gd")
		if vg2d_script:
			_vg_2d_editor = vg2d_script.new()
			_vg_2d_editor.visible = false
			_vg_2d_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			_vg_2d_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
			_vg_2d_editor.back_to_form_requested.connect(_show_form_view)
			_vg_2d_editor.node_double_clicked.connect(_on_2d_node_double_clicked)
			_vg_2d_editor.view_code_requested.connect(_on_2d_node_double_clicked)
			_vg_2d_editor.scene_saved.connect(_on_2d_scene_saved)
			# Wire 2D selection → Properties Inspector live update
			_vg_2d_editor.node_selected.connect(_on_2d_node_selected)
			_vg_2d_editor.selection_cleared.connect(_on_2d_selection_cleared)
			center_stack.add_child(_vg_2d_editor)
			VGPluginRegistry.get_instance().register_provider(
				"vg_2d_editor",
				{
					"name": "VG 2D Scene Editor",
					"provides": ["asset_editor.scene.2d", "asset_editor.scene"],
					"handles_extensions": ["tscn", "escn"],
					"priority": 10,
					"enabled": true,
				},
				_vg_2d_editor
			)
			print("VisualGasic: 2D Scene Editor created")

		# ── Embedded Sprite Editor (hidden by default, Piskel-style pixel art) ──
		var vgsprite_script = load("res://addons/visual_gasic/vg_sprite_editor.gd")
		if vgsprite_script:
			_vg_sprite_editor = vgsprite_script.new()
			_vg_sprite_editor.visible = false
			_vg_sprite_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			_vg_sprite_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
			_vg_sprite_editor.back_to_form_requested.connect(_on_sprite_editor_back)
			_vg_sprite_editor.sprite_saved.connect(_on_sprite_saved)
			if _vg_sprite_editor.has_signal("sprite_data_saved"):
				_vg_sprite_editor.sprite_data_saved.connect(_on_sprite_data_saved)
			center_stack.add_child(_vg_sprite_editor)
			# Register this built-in editor with VGPluginRegistry so other
			# code (file browser double-click, command palette, AGCK) can
			# route png/sprite-asset opens through a single API instead of
			# hard-coding a reference to _vg_sprite_editor.
			VGPluginRegistry.get_instance().register_provider(
				"sprite_editor",
				{
					"name": "VG Sprite Editor",
					"provides": ["asset_editor.sprite", "asset_editor.image"],
					"handles_extensions": ["png", "vgsprite"],
					"priority": 10,  # built-in, low priority — third-party plugins can outrank
					"enabled": true,
				},
				_vg_sprite_editor
			)
			print("VisualGasic: Sprite Editor created")

		var vgvector_script = load("res://addons/visual_gasic/vg_vector_editor.gd")
		if vgvector_script:
			_vg_vector_editor = vgvector_script.new()
			_vg_vector_editor.visible = false
			_vg_vector_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			_vg_vector_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
			_vg_vector_editor.back_to_form_requested.connect(_on_vector_editor_back)
			_vg_vector_editor.vector_saved.connect(_on_vector_saved)
			if _vg_vector_editor.has_signal("vector_data_saved"):
				_vg_vector_editor.vector_data_saved.connect(_on_vector_data_saved)
			center_stack.add_child(_vg_vector_editor)
			VGPluginRegistry.get_instance().register_provider(
				"vector_editor",
				{
					"name": "VG Vector Editor",
					"provides": ["asset_editor.vector"],
					"handles_extensions": ["vgv"],
					"priority": 10,
					"enabled": true,
				},
				_vg_vector_editor
			)
			print("VisualGasic: Vector Editor created")

		var vggrid_script = load("res://addons/visual_gasic/vg_datafile_grid_editor.gd")
		if vggrid_script:
			_vg_grid_editor = vggrid_script.new()
			_vg_grid_editor.visible = false
			_vg_grid_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			_vg_grid_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
			_vg_grid_editor.back_to_code_requested.connect(_on_grid_editor_back_to_code)
			_vg_grid_editor.grid_saved.connect(_on_grid_editor_saved)
			_vg_grid_editor.goto_source_line.connect(_on_grid_editor_goto_source)
			_vg_grid_editor.source_fixes_applied.connect(_on_grid_source_fixes_applied)
			center_stack.add_child(_vg_grid_editor)
			VGPluginRegistry.get_instance().register_provider(
				"grid_editor",
				{
					"name": "VG Grid Editor",
					"provides": ["asset_editor.grid", "asset_editor.datafile"],
					"handles_extensions": ["csv", "vgd"],
					"priority": 10,
					"enabled": true,
				},
				_vg_grid_editor
			)
			print("VisualGasic: Grid Editor created")

		# Listen for any code-path that opens an asset (e.g. AGCK's "Open
		# in VG Sprite Editor" bridge) and switch the IDE to the matching
		# built-in view. Without this the asset loads into a hidden editor
		# and the user sees no change.
		var bus = preload("res://addons/visual_gasic/vg_asset_bus.gd").get_instance()
		if not bus.asset_opened.is_connected(_on_asset_bus_opened):
			bus.asset_opened.connect(_on_asset_bus_opened)

		# ── Plugin Manager — discovers plugins from addons/visual_gasic/plugins/ ──
		var vg_pm_script = load("res://addons/visual_gasic/vg_plugin_manager.gd")
		if vg_pm_script:
			_vg_plugin_manager = vg_pm_script.new()
			_vg_plugin_manager.setup(self, plugin_strip, canvas_right_split)
			_vg_plugin_manager.discover_plugins()
			_vg_plugin_manager.plugin_activated.connect(_on_vg_plugin_activated)
			_vg_plugin_manager.all_plugins_deactivated.connect(_on_vg_plugins_deactivated)
			print("VisualGasic: Plugin Manager initialized")

		# -- RIGHT: Project Explorer + Properties (resizable VSplitContainer) --
		var right_vsplit = VSplitContainer.new()
		right_vsplit.name = "RightPanelSplit"
		right_vsplit.custom_minimum_size = Vector2(120, 0)
		right_vsplit.size_flags_horizontal = Control.SIZE_FILL
		right_vsplit.size_flags_vertical = Control.SIZE_EXPAND_FILL
		right_vsplit.dragger_visibility = SplitContainer.DRAGGER_VISIBLE
		right_vsplit.add_theme_constant_override("separation", 4)
		right_vsplit.add_theme_constant_override("minimum_grab_thickness", 8)

		# Project Explorer (top half of right panel)
		if is_instance_valid(_project_explorer):
			if _project_explorer.get_parent() == self:
				remove_child(_project_explorer)
			_project_explorer.visible = true
			_project_explorer.size_flags_vertical = Control.SIZE_EXPAND_FILL
			right_vsplit.add_child(_project_explorer)

		# Bottom slot: stacked Properties Inspector + FileSystem Browser (one visible at a time)
		var right_bottom_stack = VBoxContainer.new()
		right_bottom_stack.name = "RightBottomStack"
		right_bottom_stack.size_flags_vertical = Control.SIZE_EXPAND_FILL
		right_bottom_stack.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		right_vsplit.add_child(right_bottom_stack)

		if is_instance_valid(_properties_inspector):
			if _properties_inspector.get_parent() == self:
				remove_child(_properties_inspector)
			# Form view is the default; Properties starts visible
			_properties_inspector.visible = true
			_properties_inspector.size_flags_vertical = Control.SIZE_EXPAND_FILL
			right_bottom_stack.add_child(_properties_inspector)

		if is_instance_valid(_vg_file_browser):
			if _vg_file_browser.get_parent() == self:
				remove_child(_vg_file_browser)
			# Hidden by default; shown when code editor is active
			_vg_file_browser.visible = false
			_vg_file_browser.size_flags_vertical = Control.SIZE_EXPAND_FILL
			right_bottom_stack.add_child(_vg_file_browser)

		canvas_right_split.add_child(right_vsplit)
		main_hsplit.add_child(canvas_right_split)
		_ide_layout.add_child(main_hsplit)

		# ── Status Bar at bottom ──
		_status_bar = _create_vb6_status_bar()
		_ide_layout.add_child(_status_bar)

		# --- Add composite layout to main screen ---
		EditorInterface.get_editor_main_screen().add_child(_ide_layout)
		_ide_layout.visible = false
		# Set initial split ratios after layout is ready
		call_deferred("_setup_ide_split_ratios")
		call_deferred("_sync_scene_to_form_designer")
		print("VisualGasic: VB6 IDE layout created — Toolbox | Canvas | Properties")
	else:
		push_warning("VisualGasic: VisualGasicFormDesigner class not found in ClassDB")

	_post_init()
	_setup_script_editor_context_menu()
	_setup_recent_projects_menu()
	_setup_vgasic_tools_menu()
	call_deferred("_inject_vgasic_into_project_menu")

	# Tip of the Day — load preference and create dialog
	_load_tip_config()
	_create_tip_of_day_dialog()

	# On the very first open of a new VG project, Godot otherwise lands on
	# the 2D main screen and the user sees a blank Godot editor instead of
	# the Visual Gasic IDE.  When the project has never completed first-run
	# setup, defer a switch to our main screen so _make_visible(true) fires,
	# the IDE layout becomes active, and (via _auto_open_formless_module)
	# the welcome dialog or starter module is shown.
	# ── MCP server (item 5) ────────────────────────────────────────────────
	# Auto-start the MCP server on loopback so external AI clients can call
	# VG tools via JSON-RPC 2.0.  Uses a separate port (8766) from the
	# Browser Dashboard (8765) so both can run simultaneously.
	call_deferred("_start_mcp_server")

	# ── Hover-link watcher ─────────────────────────────────────────────────────
	# Godot's EditorHelpBit routes [url] meta_clicked to the internal help
	# browser only. We intercept after it: for https:// URLs we call
	# OS.shell_open() so clicking "Godot Docs ↗" in a VG hover tooltip opens
	# the real Godot docs in the user's browser.
	get_tree().node_added.connect(_on_node_added_for_help_links)

	# ── UI Forms toolbar button ────────────────────────────────────────────────
	# Add "🧩 Add Control" to Godot's native 2D canvas toolbar so UI Forms
	# is accessible without the VG IDE panel being open.
	call_deferred("_setup_ui_forms_toolbar_button")
	call_deferred("_vg_on_editor_startup")

# =============================================================================
# DOCK MANAGEMENT — called by layout manager on mode toggle
# =============================================================================

## Moves VG panels from plugin children into Godot dock slots.
## Called when entering VB6 mode.
func dock_vg_panels():
	# Panels are embedded in the IDE layout — no docking needed
	if is_instance_valid(_ide_layout):
		return
	if _vg_panels_docked:
		return
	# Remove from plugin children first
	if is_instance_valid(toolbox) and toolbox.get_parent() == self:
		remove_child(toolbox)
	if is_instance_valid(_project_explorer) and _project_explorer.get_parent() == self:
		remove_child(_project_explorer)
	if is_instance_valid(_properties_inspector) and _properties_inspector.get_parent() == self:
		remove_child(_properties_inspector)
	# Add to Godot docks
	if is_instance_valid(toolbox):
		add_control_to_dock(EditorPlugin.DOCK_SLOT_LEFT_BL, toolbox)
		toolbox.visible = true
	if is_instance_valid(_project_explorer):
		add_control_to_dock(EditorPlugin.DOCK_SLOT_RIGHT_UL, _project_explorer)
		_project_explorer.visible = true
	if is_instance_valid(_properties_inspector):
		add_control_to_dock(EditorPlugin.DOCK_SLOT_RIGHT_BL, _properties_inspector)
		_properties_inspector.visible = true
	_vg_panels_docked = true
	print("VisualGasic: VG panels added to docks")

## Detach the right panel (Project Explorer + Properties) from the
## center HSplitContainer so the embedded 2D/3D/Sprite editor gets
## the full center width. The detached panel is parked invisibly on
## the plugin so it stays alive across mode switches.
func _detach_right_panel() -> void:
	var right_split = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit") if is_instance_valid(_ide_layout) else null
	if right_split and right_split.get_parent():
		right_split.get_parent().remove_child(right_split)
		right_split.visible = false
		add_child(right_split)

## Re-attach the right panel into the center HSplitContainer for Form view.
func _attach_right_panel() -> void:
	if not is_instance_valid(_ide_layout):
		return
	var canvas_right = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit")
	if not canvas_right:
		return
	# Find the parked panel (either still parented under canvas_right, or under self)
	var right_split = canvas_right.get_node_or_null("RightPanelSplit")
	if right_split == null:
		# Look for it among plugin's own children
		for c in get_children():
			if c.name == "RightPanelSplit":
				right_split = c
				break
	if right_split and right_split.get_parent() != canvas_right:
		if right_split.get_parent():
			right_split.get_parent().remove_child(right_split)
		canvas_right.add_child(right_split)
	if right_split:
		right_split.visible = true

## Removes VG panels from Godot docks back to plugin children.
## Called when exiting VB6 mode. Docks return to clean Godot state.
func undock_vg_panels():
	if not _vg_panels_docked:
		return
	# NOTE: Do NOT early-return if _ide_layout exists. Panels may have been
	# docked before _ide_layout was ready; we must clean them up regardless.
	if is_instance_valid(toolbox):
		remove_control_from_docks(toolbox)
		if not is_instance_valid(toolbox.get_parent()):
			add_child(toolbox)
		toolbox.visible = false
	if is_instance_valid(_project_explorer):
		remove_control_from_docks(_project_explorer)
		if not is_instance_valid(_project_explorer.get_parent()):
			add_child(_project_explorer)
		_project_explorer.visible = false
	if is_instance_valid(_properties_inspector):
		remove_control_from_docks(_properties_inspector)
		if not is_instance_valid(_properties_inspector.get_parent()):
			add_child(_properties_inspector)
		_properties_inspector.visible = false
	_vg_panels_docked = false
	print("VisualGasic: VG panels removed from docks (Godot mode)")

## Moves VG toolbars from plugin children into 2D canvas editor menu bar.
## Called when entering VB6 mode.
func dock_vg_toolbars():
	# Toolbars are embedded in the IDE layout — no container add needed
	if is_instance_valid(_ide_layout):
		return
	if _vg_toolbars_in_container:
		return
	for tb in [alignment_toolbar, form_preview_toolbar, _color_palette]:
		if is_instance_valid(tb):
			if tb.get_parent() == self:
				remove_child(tb)
			add_control_to_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, tb)
			tb.visible = true
	_vg_toolbars_in_container = true
	print("VisualGasic: VG toolbars added to 2D canvas bar")

## Removes VG toolbars from 2D canvas editor menu bar back to plugin children.
## Called when exiting VB6 mode. 2D toolbar returns to clean Godot state.
func undock_vg_toolbars():
	# Toolbars are embedded in the IDE layout — no container remove needed
	if is_instance_valid(_ide_layout):
		return
	if not _vg_toolbars_in_container:
		return
	for tb in [alignment_toolbar, form_preview_toolbar, _color_palette]:
		if is_instance_valid(tb):
			remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, tb)
			add_child(tb)
			tb.visible = false
	_vg_toolbars_in_container = false
	print("VisualGasic: VG toolbars removed from 2D canvas bar (Godot mode)")

# =============================================================================
# MAIN SCREEN PLUGIN OVERRIDES
# =============================================================================

## The C++ Form Designer is a proper main screen tab (alongside 2D/3D/Script).
## Clicking it shows our custom canvas; clicking 2D/3D/Script hides it.
## NOTE: Godot calls _has_main_screen() BEFORE _enter_tree(), so we cannot
## rely on _form_designer being set.  Use a ClassDB check instead.
func _has_main_screen() -> bool:
	if not ClassDB.class_exists(&"VisualGasicFormDesigner"):
		return false
	# Default v6 path: workspace is toolbar-only (no duplicate main-screen tab).
	return _use_legacy_vg_ide_main_screen()

func _get_plugin_name() -> String:
	return VG_UI_FORMS_MAIN_SCREEN

## Force the VG IDE main screen on the very first open of a brand-new
## VG project (i.e. one created by the bootstrap installer or "New Project").
## Without this, Godot defaults to the 2D screen and the user sees a stock
## Godot editor instead of the Visual Gasic IDE.  Subsequent launches respect
## whatever main screen the user last had active (Godot persists this in
## editor_layout.cfg → selected_main_editor_idx).
func _select_vg_main_screen_on_first_run() -> void:
	if _use_legacy_vg_ide_main_screen() and not ClassDB.class_exists(&"VisualGasicFormDesigner"):
		return
	var first_run_completed := false
	if ProjectSettings.has_setting("vg/first_run_completed"):
		first_run_completed = bool(ProjectSettings.get_setting("vg/first_run_completed", false))
	# Narcea-seeded projects set first_run_completed=true to suppress the
	# project-type picker, but they STILL need the VG IDE main screen
	# selected — otherwise the user lands on Godot's 3D editor and can't
	# see the AI panel while Narcea is generating their project.
	var narcea_seeded := false
	if ProjectSettings.has_setting("vg/narcea_seeded"):
		narcea_seeded = bool(ProjectSettings.get_setting("vg/narcea_seeded", false))
	if first_run_completed and not narcea_seeded:
		return
	# Defer once more so EditorNode finishes wiring its main-screen tabs
	# before we ask it to switch.  Calling set_main_screen_editor too early
	# (inside _enter_tree's deferred slot) is silently ignored by Godot.
	if not is_inside_tree():
		return
	get_tree().process_frame.connect(_do_select_vg_main_screen, CONNECT_ONE_SHOT)

func _do_select_vg_main_screen() -> void:
	_activate_vg_ui_forms_workspace()


func _activate_vg_ui_forms_workspace() -> void:
	## Opens the default VGasic floating workspace — never the legacy Alpha shell.
	if not _vg_workspace_session_active:
		call_deferred("_open_vg_script_workspace_default")
	_sync_vg_ui_forms_toggle_button(true)


func _legacy_vg_ide_shell_is_active() -> bool:
	return _use_legacy_vg_ide_main_screen() and is_instance_valid(_ide_layout) and _ide_layout.visible


func _prepare_embedded_vg_file(vg_path: String, feed_controls: bool = false) -> void:
	if not is_instance_valid(_embedded_code_editor) or vg_path.is_empty():
		return
	if _embedded_code_editor.is_dirty() and not vg_script_paths_equal(_embedded_code_editor.get_file_path(), vg_path):
		_embedded_code_editor.save_file()
	if not vg_script_paths_equal(_embedded_code_editor.get_file_path(), vg_path):
		_embedded_code_editor.load_file(vg_path)
		if feed_controls:
			_feed_control_names_to_editor()
		else:
			_embedded_code_editor.set_control_names([])


func _open_vg_script_in_editor(vg_path: String, line: int = -1, activate_vgasic: bool = true) -> void:
	if not is_instance_valid(_embedded_code_editor) or vg_path.is_empty():
		return
	if activate_vgasic:
		_activate_vg_ui_forms_workspace()
	if _legacy_vg_ide_shell_is_active():
		_prepare_embedded_vg_file(vg_path, false)
		_show_code_view()
		if line >= 0 and _embedded_code_editor.has_method("navigate_to_line"):
			_embedded_code_editor.call_deferred("navigate_to_line", line)
	else:
		_open_floating_vg_code_editor(vg_path, line)


func _open_vg_script_for_debug_automation(vg_path: String, line: int) -> void:
	## Breakpoints / errors — always VGasic workspace, not the experimental shell.
	_activate_vg_ui_forms_workspace()
	_open_floating_vg_code_editor(vg_path, line if line > 0 else -1)
	_apply_embedded_debug_caret(vg_path, line)
	print("VisualGasic: Debug break → VGasic workspace at ", vg_path.get_file(), " line ", line)


func _wire_data_tips_to_embedded_editor() -> void:
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(_data_tips):
		return
	var code_edit: CodeEdit = _embedded_code_editor.get_code_edit()
	if code_edit == null:
		return
	if "_data_tips_ref" in code_edit:
		code_edit._data_tips_ref = _data_tips

func _wire_breakpoint_sync_to_code_edit() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var code_edit: CodeEdit = _embedded_code_editor.get_code_edit()
	if code_edit == null:
		return
	if code_edit.has_signal("breakpoint_toggled") \
			and not code_edit.breakpoint_toggled.is_connected(_on_vg_code_edit_breakpoint_toggled):
		code_edit.breakpoint_toggled.connect(_on_vg_code_edit_breakpoint_toggled)

func _on_vg_code_edit_breakpoint_toggled(_line: int) -> void:
	if _mirroring_vg_breakpoints:
		return
	# A file switch emits this for lines from the previous buffer.
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("is_loading_file") \
			and _embedded_code_editor.is_loading_file():
		return
	if is_instance_valid(_embedded_code_editor):
		var vg_edit: CodeEdit = _embedded_code_editor.get_code_edit()
		if vg_edit and (_line < 0 or _line >= vg_edit.get_line_count()):
			return
	sync_vg_breakpoints_to_runtime()

func _on_native_vg_breakpoint_toggled(line: int) -> void:
	## Godot's Script tab CodeEdit is a second gutter. Copy a *user* toggle
	## into the VG editor. Ignore signals caused by mirroring VG → native,
	## or a leftover Script-tab marker will immediately unset the VG gutter.
	if _mirroring_vg_breakpoints:
		return
	if not is_instance_valid(_current_code_edit) or line < 0 or line >= _current_code_edit.get_line_count():
		return
	var enabled := _current_code_edit.is_line_breakpointed(line)
	if is_instance_valid(_embedded_code_editor):
		var se := get_editor_interface().get_script_editor()
		var cur = se.get_current_script() if se else null
		var native_path := str(cur.resource_path) if cur else ""
		var vg_path := str(_embedded_code_editor.get_file_path())
		var vg_edit: CodeEdit = _embedded_code_editor.get_code_edit()
		if vg_edit and native_path.ends_with(".vg") and vg_script_paths_equal(native_path, vg_path) \
				and vg_edit != _current_code_edit:
			if line < vg_edit.get_line_count() and vg_edit.is_line_breakpointed(line) != enabled:
				vg_edit.set_line_as_breakpoint(line, enabled)
		elif native_path.ends_with(".vg") and _embedded_code_editor.has_method("set_stored_breakpoint"):
			_embedded_code_editor.set_stored_breakpoint(native_path, line, enabled)
	sync_vg_breakpoints_to_runtime()

func _apply_embedded_debug_caret(file: String, line: int, take_focus: bool = true) -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var code_edit: CodeEdit = _embedded_code_editor.get_code_edit()
	if code_edit == null or line <= 0:
		return
	_wire_data_tips_to_embedded_editor()
	var zero_line := line - 1
	var line_count := code_edit.get_line_count()
	if line_count <= 0:
		return
	zero_line = clampi(zero_line, 0, line_count - 1)
	var first_visible := code_edit.get_first_visible_line()
	var visible_count := maxi(code_edit.get_visible_line_count(), 1)
	var on_screen := zero_line >= first_visible and zero_line < first_visible + visible_count
	code_edit.set_caret_line(zero_line, not on_screen)
	code_edit.set_caret_column(0)
	if take_focus and not code_edit.has_focus():
		code_edit.grab_focus()
	if code_edit.has_method("set_executing_line"):
		code_edit.set_executing_line(zero_line)
	if code_edit.has_method("set_debug_paused"):
		code_edit.set_debug_paused(true)
	if code_edit.has_signal("set_next_statement_requested") \
			and not code_edit.set_next_statement_requested.is_connected(_on_set_next_statement):
		code_edit.set_next_statement_requested.connect(_on_set_next_statement)
	if code_edit.has_signal("run_to_cursor_requested") \
			and not code_edit.run_to_cursor_requested.is_connected(_on_run_to_cursor):
		code_edit.run_to_cursor_requested.connect(_on_run_to_cursor)
	if code_edit.has_signal("tracepoint_set") \
			and not code_edit.tracepoint_set.is_connected(_on_tracepoint_set):
		code_edit.tracepoint_set.connect(_on_tracepoint_set)
	if code_edit.has_signal("edit_and_continue_requested") \
			and not code_edit.edit_and_continue_requested.is_connected(_on_edit_and_continue):
		code_edit.edit_and_continue_requested.connect(_on_edit_and_continue)
	if code_edit.has_signal("pin_inline_value_requested") \
			and not code_edit.pin_inline_value_requested.is_connected(_on_pin_inline_value):
		code_edit.pin_inline_value_requested.connect(_on_pin_inline_value)
	_connect_code_edit_debug_step_signals(code_edit)
	if take_focus and code_edit.has_method("load_bookmarks"):
		code_edit.load_bookmarks(file)


func _ensure_experimental_ide_banner(show_banner: bool) -> void:
	if not is_instance_valid(_ide_layout) or not _use_legacy_vg_ide_main_screen():
		return
	var banner: Control = _ide_layout.get_node_or_null("ExperimentalIdeBanner") as Control
	if show_banner:
		if banner == null:
			var panel := PanelContainer.new()
			panel.name = "ExperimentalIdeBanner"
			var sb := StyleBoxFlat.new()
			sb.bg_color = Color(0.92, 0.72, 0.18, 0.42)
			sb.border_color = Color(0.65, 0.45, 0.05)
			sb.set_border_width_all(1)
			sb.content_margin_left = 10
			sb.content_margin_right = 10
			sb.content_margin_top = 5
			sb.content_margin_bottom = 5
			panel.add_theme_stylebox_override("panel", sb)
			var lbl := Label.new()
			lbl.text = "EXPERIMENTAL - Legacy Alpha VG IDE shell. For daily editing use the toolbar VGasic workspace."
			lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
			panel.add_child(lbl)
			_ide_layout.add_child(panel)
			var menu_row := _ide_layout.get_node_or_null("MenuBarRow")
			if menu_row:
				_ide_layout.move_child(panel, menu_row.get_index() + 1)
			banner = panel
		if banner:
			banner.visible = true
	else:
		if banner:
			banner.visible = false

func _get_plugin_icon() -> Texture2D:
	var theme = get_editor_interface().get_base_control().get_theme()
	if theme:
		var icon = theme.get_icon("Window", "EditorIcons")
		if icon:
			return icon
		icon = theme.get_icon("Control", "EditorIcons")
		if icon:
			return icon
	return null

func _use_legacy_vg_ide_main_screen() -> bool:
	return bool(ProjectSettings.get_setting("vg/enable_experimental_plugins", false))


func _make_visible(p_visible: bool) -> void:
	if _use_legacy_vg_ide_main_screen():
		_make_visible_legacy_vg_ide_screen(p_visible)
		return
	if p_visible:
		_editing_external_scene = false
		if is_instance_valid(_ide_layout):
			_ide_layout.visible = false
		if _vg_plugin_manager and _vg_plugin_manager.has_method("rescan_plugin_settings"):
			_vg_plugin_manager.rescan_plugin_settings()
		if _vg_plugin_manager and _vg_plugin_manager._pending_activate_plugin != "":
			var pid: String = _vg_plugin_manager._pending_activate_plugin
			_vg_plugin_manager._pending_activate_plugin = ""
			call_deferred("_deferred_activate_plugin", pid)
		else:
			call_deferred("_open_vg_script_workspace_default")
		_sync_vg_ui_forms_toggle_button(true)
	else:
		_hide_vg_script_workspace()
		_sync_vg_ui_forms_toggle_button(false)
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()


func _make_visible_legacy_vg_ide_screen(p_visible: bool) -> void:
	# Clear external scene editing flag when Form Designer is explicitly activated
	if p_visible:
		_editing_external_scene = false
	# Show/hide the entire VB6 IDE layout (Toolbox + Canvas + Properties)
	if _ide_layout:
		_ide_layout.visible = p_visible
		_ensure_experimental_ide_banner(p_visible)
	elif _form_designer:
		_form_designer.visible = p_visible
	# Hide Godot's own docks & bottom panel to maximize VB6 IDE experience
	if p_visible:
		_hide_godot_panels()
		# Re-check plugin enabled states so that toggling vg/plugins/* booleans
		# in Godot's Project Settings takes effect without a full restart.
		if _vg_plugin_manager and _vg_plugin_manager.has_method("rescan_plugin_settings"):
			_vg_plugin_manager.rescan_plugin_settings()
		# If the 2D canvas "Plugins ▾" menu set a pending plugin, activate it
		# directly instead of showing the default form/code view.
		if _vg_plugin_manager and _vg_plugin_manager._pending_activate_plugin != "":
			var pid: String = _vg_plugin_manager._pending_activate_plugin
			_vg_plugin_manager._pending_activate_plugin = ""
			call_deferred("_deferred_activate_plugin", pid)
		else:
			# --- Auto-detect formless projects ---
			# If no form is currently loaded and the embedded editor has no file,
			# scan the project for standalone .vg modules and open the first one
			# so the user immediately has a code editor instead of a blank canvas.
			call_deferred("_auto_open_formless_module")
	else:
		_show_godot_panels()
		# Leaving Form Designer → save embedded code editor if dirty
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()
		# If we were showing code/3D/2D view, switch back to form view state
		# (so next time Form Designer opens it shows the form canvas)
		if _showing_code_view or _showing_3d_view or _showing_2d_view or _showing_sprite_view or _showing_grid_view or _showing_plugin_view:
			# If a plugin was active, clear its active state so the toolbar
			# button won't early-return on the next click (the plugin manager
			# still thinks it's active even though we've hidden its view).
			if _showing_plugin_view and _vg_plugin_manager:
				_vg_plugin_manager.deactivate_all()
			_show_form_view()
		# Leaving Form Designer → patch in-memory tree so Godot's own saver
		# writes correct data.  Do NOT write to disk here — writing via C++
		# FileAccess bypasses Godot's resource system, causing the
		# "files modified outside Godot" prompt on every focus cycle.
		# The user's changes are safe in C++ memory and the patched tree;
		# they'll be flushed to disk on the next explicit save (Ctrl+S,
		# Build, Run, or editor shutdown).
		if is_instance_valid(_form_designer):
			_sync_form_state_to_scene_tree()
		# Always clear the flag here (even when form_path was empty and
		# the save block above was skipped — the previous code never
		# reached the clear in that case, leaving the flag stuck true).
		_switching_to_code_editor = false
	# Auto-load the currently edited scene into the C++ Form Designer —
	# but NOT when we're in the middle of a double-click → code-editor
	# flow.  Godot may fire a spurious _make_visible(true) during the
	# screen transition (edit_resource → set_main_screen_editor), and
	# calling _sync_scene at that point would re-parse the .tscn from
	# disk and wipe the in-memory controls.
	if p_visible and _form_designer and not _switching_to_code_editor:
		_sync_scene_to_form_designer()
	call_deferred("_sync_bottom_panel_mount")
	# Show Tip of the Day on first visit to Form Designer this session
	if p_visible and not _tip_shown_this_session:
		_tip_shown_this_session = true
		# Re-read config right before showing to avoid any race with _enter_tree
		_load_tip_config()
		print("[VG-TIP] _make_visible: show_tips_on_startup=", _show_tips_on_startup)
		if _show_tips_on_startup:
			call_deferred("_show_tip_of_day")

## Called when user clicks the "↩ Godot Editor" button.
## Switches from Form Designer back to the 2D editor, restoring all Godot panels.
func _on_back_to_godot_pressed() -> void:
	EditorInterface.set_main_screen_editor("2D")


## Deferred helper: activates a plugin by ID after _make_visible finishes.
## Used when the 2D canvas "Plugins ▾" menu requests a direct plugin switch.
func _deferred_activate_plugin(plugin_id: String) -> void:
	if _vg_plugin_manager:
		_vg_plugin_manager.activate_plugin(plugin_id)


## File > Exit to VG Welcome — saves unsaved work, then spawns the
## VG Welcome shell pointed at the cross-project recent list and quits
## the current editor instance.
func _on_exit_to_welcome() -> void:
	print("[VisualGasic] Exit to Welcome requested")
	# Best-effort save so the user doesn't lose work on the way out.
	if _form_dirty:
		_do_save_form()
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("save_file"):
		_embedded_code_editor.save_file()
	# Defer the actual spawn+quit so the popup-menu callback can return
	# cleanly first. Calling get_tree().quit() synchronously from inside
	# a PopupMenu.id_pressed handler in Godot 4.6 leaves the editor in a
	# half-shutdown state where leftover input events get re-dispatched
	# to the toolbar and can trigger an unintended Run.
	call_deferred("_do_exit_to_welcome")

func _do_exit_to_welcome() -> void:
	# Locate the welcome shell project. Order:
	#   1. $VG_WELCOME_DIR override
	#   2. Sibling / bundled to the current project
	#   3. Same directory as the running Godot binary (source-tree case:
	#      `Godot_vX.Y_*` lives next to `welcome_shell/` in the repo)
	#   4. /opt and ~/.local/share install layouts
	var candidates: Array = []
	var env_dir := OS.get_environment("VG_WELCOME_DIR")
	if not env_dir.is_empty():
		candidates.append(env_dir)
	var here_proj: String = ProjectSettings.globalize_path("res://").rstrip("/")
	if not here_proj.is_empty():
		candidates.append(here_proj.get_base_dir() + "/welcome_shell")  # sibling
		candidates.append(here_proj + "/welcome_shell")                 # bundled
		candidates.append(here_proj.get_base_dir().get_base_dir() + "/welcome_shell")
	# Godot binary's own directory — in source-tree dev the binary
	# (`Godot_v4.6.1-stable_linux.x86_64`) sits in the repo root next
	# to `welcome_shell/`.
	var bin_dir := OS.get_executable_path().get_base_dir()
	if not bin_dir.is_empty():
		candidates.append(bin_dir + "/welcome_shell")
		# macOS: executable is at <Godot.app>/Contents/MacOS/Godot, so
		# walk up out of the .app bundle to find a sibling welcome_shell.
		if OS.get_name() == "macOS":
			var app_parent := bin_dir.get_base_dir().get_base_dir().get_base_dir()
			if not app_parent.is_empty():
				candidates.append(app_parent + "/welcome_shell")
	candidates.append("/opt/visual_gasic/welcome_shell")
	var home := OS.get_environment("HOME")
	if not home.is_empty():
		candidates.append(home + "/.local/share/visual_gasic/welcome_shell")
		candidates.append(home + "/Documents/VisualGasic/welcome_shell")

	var welcome_dir: String = ""
	for c in candidates:
		if c is String and not c.is_empty() and FileAccess.file_exists(c + "/project.godot"):
			welcome_dir = c
			break

	var godot_bin := OS.get_executable_path()
	if welcome_dir.is_empty():
		push_warning("[VisualGasic] Welcome shell not found. Checked: %s" % str(candidates))
		# Don't fall back to bare PM — that's exactly what triggers the
		# 'no main scene' alert on the current project. Show our own
		# error instead and stay put.
		var err := AcceptDialog.new()
		err.title = "Welcome Shell Not Found"
		err.dialog_text = "Could not locate the VG Welcome shell.\nSet VG_WELCOME_DIR to point at the welcome_shell directory, or install VisualGasic to /opt/visual_gasic.\n\nSearched:\n  - " + "\n  - ".join(candidates)
		EditorInterface.get_base_control().add_child(err)
		err.popup_centered(Vector2i(640, 320))
		return

	# Launch the welcome shell as a regular running app (NOT --editor),
	# so the user sees the picker UI, not Godot's scene editor for it.
	# welcome_shell/project.godot has run/main_scene set to welcome.tscn.
	print("[VisualGasic] Spawning welcome shell at: ", welcome_dir)
	OS.create_process(godot_bin, ["--path", welcome_dir])

	# Hand off to the new instance, then quit ours.
	get_tree().quit()

## Called when user clicks the "3D" button in the VG toolbar.
func _on_3d_view_pressed() -> void:
	_show_3d_view()

## Called when user clicks the "2D" button in the VG toolbar.
##
## Special case: when an AGCK (or similar) plugin is active, the 2D viewport
## is fed by the AGCK build pipeline. So we delegate to the plugin's
## `_on_build_requested()` — AGCK already prompts the user when prior build
## output exists (via `_scan_existing_project` / `_show_build_conflict_dialog`)
## and on a fresh build it auto-opens Main.tscn in the 2D editor and switches
## the IDE to 2D view. This avoids duplicating the "is something already
## there?" check on the IDE side.
func _on_2d_view_pressed() -> void:
	if _vg_plugin_manager and _vg_plugin_manager.has_active_plugin():
		var pid: String = _vg_plugin_manager.get_active_plugin_id()
		var p = _vg_plugin_manager.get_plugin(pid)
		if p and p.has_method("_on_build_requested"):
			# IMPORTANT: deactivate the plugin BEFORE triggering the build.
			# AGCK's build pipeline calls _host_plugin._on_2d_view_pressed()
			# again on completion to display Main.tscn — if the plugin were
			# still active that would recurse back into this branch and
			# stack-overflow the editor.
			_vg_plugin_manager.deactivate_all()
			_showing_plugin_view = false
			p._on_build_requested()
			return
	_show_2d_view()

## Called when user clicks the "🎨 Sprite Editor" button in the VG toolbar.
## Switches to the embedded Piskel-style pixel art Sprite Editor.
func _on_sprite_view_pressed() -> void:
	_show_sprite_view()


func _on_vector_view_pressed() -> void:
	open_vector_editor()


## Called when the sprite editor saves a file.
func _on_sprite_saved(path: String) -> void:
	print("VisualGasic: Sprite saved to ", path)
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Sprite saved: " + path.get_file()


func _on_sprite_data_saved(section: Dictionary) -> void:
	var label := str(section.get("label", "Sprite"))
	print("VisualGasic: Sprite Data saved: ", label)
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Sprite Data saved: " + label
	_live_refresh_sprite_data(section)
	call_deferred("_offer_insert_sprite_draw_helpers", section)


func _offer_insert_sprite_draw_helpers(section: Dictionary) -> void:
	var label := str(section.get("label", ""))
	if label.is_empty():
		return
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null and is_instance_valid(_embedded_code_editor):
		code_edit = _embedded_code_editor.get_code_edit()
	if code_edit == null:
		return
	var existing := _SpriteDataUx.find_data_to_array_vars(code_edit.text, label)
	var already_draws := false
	for v in existing:
		if code_edit.text.findn("DrawDataSprite %s" % v) >= 0 \
				or code_edit.text.findn("DrawDataSprite(%s" % v) >= 0:
			already_draws = true
			break
	if existing.size() > 0 and already_draws:
		return
	var dlg := ConfirmationDialog.new()
	dlg.title = "Wire DrawDataSprite?"
	dlg.dialog_text = "Insert Dim + DataToArray(\"%s\") cache and a DrawDataSprite call in _Draw?" % label
	dlg.ok_button_text = "Insert helpers"
	dlg.cancel_button_text = "Not now"
	dlg.confirmed.connect(func() -> void:
		var result := _SpriteDataUx.insert_draw_helpers(code_edit, label, 2)
		if is_instance_valid(_status_bar):
			_status_bar.text = "  " + str(result.get("message", "Helpers inserted"))
		dlg.queue_free()
	)
	dlg.canceled.connect(func() -> void: dlg.queue_free())
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()


## Push edited sprite tape into a running game (reassign DataToArray caches).
func _live_refresh_sprite_data(section: Dictionary) -> void:
	var label := str(section.get("label", ""))
	if label.is_empty():
		return
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("flush_for_run"):
		_embedded_code_editor.flush_for_run()
	if not debugger_plugin or not debugger_plugin.has_method("is_session_active"):
		return
	if not debugger_plugin.is_session_active():
		return
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null and is_instance_valid(_embedded_code_editor):
		code_edit = _embedded_code_editor.get_code_edit()
	if code_edit == null:
		return
	var vars := _SpriteDataUx.find_data_to_array_vars(code_edit.text, label)
	if vars.is_empty():
		if is_instance_valid(_status_bar):
			_status_bar.text = "  Sprite Data saved: %s (flushed; no DataToArray cache to live-refresh)" % label
		return
	var tape: Array = []
	tape.append(int(section.get("w", 0)))
	tape.append(int(section.get("h", 0)))
	tape.append(int(section.get("transparent", 0)))
	tape.append(int(section.get("palette_id", 0)))
	var pixels: PackedInt32Array = section.get("pixels", PackedInt32Array())
	for p in pixels:
		tape.append(int(p))
	# Push the new tape into cached Variant arrays (DrawDataSprite reads these).
	# Do not re-call DataToArray — the in-memory DATA store may still be stale until next Play.
	for v in vars:
		if debugger_plugin.has_method("set_variable"):
			debugger_plugin.set_variable(0, v, tape)
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Sprite Data live-refreshed: %s → %s" % [label, ", ".join(vars)]


func _on_sprite_editor_back() -> void:
	if is_instance_valid(_vg_sprite_float) and _vg_sprite_float.visible:
		_vg_sprite_float.hide()
		return
	if is_instance_valid(_vg_sprite_editor) and _vg_sprite_editor.has_method("is_data_mode") \
			and bool(_vg_sprite_editor.is_data_mode()):
		# Data editing starts from a .vg buffer — return to code, not Form Designer.
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("get_file_path"):
			var p: String = str(_embedded_code_editor.get_file_path())
			if not p.is_empty() and not _legacy_vg_ide_shell_is_active():
				_open_vg_script_in_editor(p, -1, true)
				return
		_show_code_view()
		return
	_show_form_view()


func _on_vector_saved(path: String) -> void:
	print("VisualGasic: Vector saved to ", path)
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Vector saved: " + path.get_file()


func _on_vector_data_saved(section: Dictionary) -> void:
	var label := str(section.get("label", "Vector"))
	print("VisualGasic: Vector Data saved: ", label)
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Vector Data saved: " + label
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("flush_for_run"):
		_embedded_code_editor.flush_for_run()


func _on_vector_editor_back() -> void:
	if is_instance_valid(_vg_vector_editor) and _vg_vector_editor.has_method("is_data_mode") \
			and bool(_vg_vector_editor.is_data_mode()):
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("get_file_path"):
			var p: String = str(_embedded_code_editor.get_file_path())
			if not p.is_empty() and not _legacy_vg_ide_shell_is_active():
				_open_vg_script_in_editor(p, -1, true)
				return
		_show_code_view()
		return
	_show_form_view()


## Routes asset_opened events from VGAssetBus into a view switch when a
## built-in editor is the recipient. AGCK's "Open in VG Sprite Editor"
## bridge depends on this — without it, the PNG loads into a hidden
## sprite editor and the user sees no change.
func _on_asset_bus_opened(_path: String, by_plugin_id: String) -> void:
	match by_plugin_id:
		"sprite_editor":
			_show_sprite_view()
		"vector_editor":
			_show_vector_view()
		"vg_2d_editor":
			_show_2d_view()
		"vg_3d_editor":
			_show_3d_view()
		"vg_code_editor":
			# The code editor handles its own visibility on edit.
			pass

## Called when a VG plugin is activated (e.g. AGCK button clicked).
## Hides all built-in views and shows the plugin's view.
func _on_vg_plugin_activated(plugin_id: String) -> void:
	# Save any unsaved code first
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
		_embedded_code_editor.save_file()

	_showing_code_view = false
	_showing_3d_view = false
	_showing_2d_view = false
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_plugin_view = true

	# Hide all built-in editors
	# CenterStack itself must be hidden too. It's the FIRST child of
	# CanvasRightSplit (HSplitContainer); the plugin view is the second.
	# Hiding only its children leaves CenterStack as a visible-but-empty
	# Control that still claims its half of the HSplit, producing a black
	# void to the left of the plugin's UI on every restart/activation.
	var center_stack = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack:
		center_stack.visible = false
	var canvas_scroll = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll:
		canvas_scroll.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false

	# Hide left toolbox panel — plugin has its own UI
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel:
		var wrapper = toolbox_panel.get_node_or_null("ToolboxWrapper")
		if wrapper:
			wrapper.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		if is_instance_valid(_embedded_code_editor):
			_set_code_context_rail_in_toolbox(toolbox_panel, false)
		toolbox_panel.visible = false

	# Hide right panel (Project Explorer + Properties) — plugin has its own
	# navigation/inspector UI, so this is wasted space in plugin view. The
	# Form view path restores it via _show_form_view().
	var right_panel_plugin = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_plugin:
		right_panel_plugin.visible = false

	# Update status bar
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Plugin: " + plugin_id.to_upper()

	print("VisualGasic: Switched to plugin view: ", plugin_id)

## Called when all VG plugins are deactivated (back-to-form request from a plugin).
func _on_vg_plugins_deactivated() -> void:
	_showing_plugin_view = false
	_show_form_view()

## Called by the editor after restoring saved window layout.
func _set_window_layout(config: ConfigFile):
	if is_instance_valid(_layout_manager):
		_layout_manager.on_window_layout_restored(config)
	# Restore saved split offsets (panel sizes)
	_saved_main_split_offset = config.get_value("VisualGasic", "main_split_offset", 200)
	_saved_canvas_right_offset = config.get_value("VisualGasic", "canvas_right_split_offset", -280)
	# Apply restored offsets to live split containers
	if is_instance_valid(_ide_layout):
		var main_split = _ide_layout.get_node_or_null("MainHSplit")
		if main_split and main_split is HSplitContainer:
			main_split.split_offset = _saved_main_split_offset
			var canvas_right = main_split.get_node_or_null("CanvasRightSplit")
			if canvas_right and canvas_right is HSplitContainer:
				canvas_right.split_offset = _saved_canvas_right_offset
	# Restore the form path from last session so the designer isn't blank
	var saved_form_path = config.get_value("VisualGasic", "form_path", "")
	if not saved_form_path.is_empty() and is_instance_valid(_form_designer):
		if FileAccess.file_exists(saved_form_path):
			_form_designer.open_form(saved_form_path)
			_fixup_form_size_from_tscn(saved_form_path)
			print("[VisualGasic] Restored form from layout config: ", saved_form_path)
			# Ensure the form is also open as a Godot scene tab so
			# _sync_form_state_to_scene_tree() can patch the in-memory
			# tree during save operations.
			if not saved_form_path in EditorInterface.get_open_scenes():
				call_deferred("_deferred_open_scene_tab", saved_form_path)
			# Apply VB6 theme to the live scene tree (deferred — scene root
			# may not be fully set up yet during layout restoration).
			call_deferred("_apply_vb6_theme_to_scene_root")
			# Populate Properties panel with form props on restore
			call_deferred("_populate_properties_for_form")

## Called by the editor when saving window layout (fires on focus loss and
## editor close).  We persist the current form path to survive editor restarts
## and patch the in-memory tree.  No disk writes — see _save_external_data().
func _get_window_layout(config: ConfigFile):
	if is_instance_valid(_layout_manager):
		_layout_manager.on_window_layout_saving(config)
	# Persist split offsets so the user's panel sizes survive editor restart
	config.set_value("VisualGasic", "main_split_offset", _saved_main_split_offset)
	config.set_value("VisualGasic", "canvas_right_split_offset", _saved_canvas_right_offset)
	# Persist the current form path so it survives editor restart
	if is_instance_valid(_form_designer):
		var fpath = _form_designer.get_form_path()
		if not fpath.is_empty():
			config.set_value("VisualGasic", "form_path", fpath)
			# Patch in-memory tree so Godot's own saver writes correct data.
			# Do NOT write to disk here — C++ FileAccess writes bypass Godot's
			# resource system and trigger 'modified outside Godot' dialogs.
			_sync_form_state_to_scene_tree()

## Called by the editor before saving any external data (scenes, resources).
## Godot calls this on EVERY auto-save, including when the window loses focus
## AND on Ctrl+S.  We NEVER write the .tscn from C++ here — writing via C++
## FileAccess bypasses Godot's ResourceSaver and causes the "files have been
## modified outside Godot" dialog every time the window regains focus.
##
## Instead we only patch the in-memory scene tree so that if Godot's own
## saver writes the scene (e.g. on Ctrl+S), it produces correct data.
## Actual C++ saves only happen via explicit user actions: _do_save_form()
## (Ctrl+S intercepted by our plugin), Build, Run, or editor shutdown.
func _save_external_data() -> void:
	if _saving_external:
		return  # reentrancy guard
	_saving_external = true
	if is_instance_valid(_form_designer):
		# Patch Godot's in-memory scene tree so its own saver writes
		# correct data (positions, sizes, text).  No disk writes here.
		_sync_form_state_to_scene_tree()
	_saving_external = false


## Called before the game runs (F5/F6). Ensures every scene with a matching
## .vg file has a permanent VGASIC child node holding the script. The root
## node stays script-free so placement always works.
func _build() -> bool:
	_ensure_vgasic_nodes_in_scenes()
	return true


## Scans all .tscn files in res:// and ensures a VGASIC child node exists
## for any scene that has a matching .vg file.
func _ensure_vgasic_nodes_in_scenes() -> void:
	var dir = DirAccess.open("res://")
	if not dir:
		return
	dir.list_dir_begin()
	var file_name = dir.get_next()
	while file_name != "":
		if file_name.ends_with(".tscn") and not file_name.begins_with("."):
			var vg_path = "res://" + file_name.get_basename() + ".vg"
			if FileAccess.file_exists(vg_path):
				var tscn_path = "res://" + file_name
				_ensure_vgasic_child_in_tscn(tscn_path, vg_path)
		file_name = dir.get_next()
	dir.list_dir_end()


func _vg_script_uses_canvas_draw(vg_path: String) -> bool:
	var text := FileAccess.get_file_as_string(vg_path)
	if text.is_empty():
		return false
	return text.find("Sub _Draw") >= 0 or text.find("Sub OnDraw") >= 0


## Move .vg from VGASIC helper child onto a Node2D/Node3D scene root (canvas games).
func _migrate_vgasic_script_to_canvas_root(tscn_path: String, lines: PackedStringArray) -> bool:
	var root_idx := -1
	var vgasic_idx := -1
	var vg_script_line := ""
	for i in lines.size():
		if lines[i].begins_with("[node ") and "parent=" not in lines[i]:
			root_idx = i
		if lines[i].find('name="VGASIC"') >= 0:
			vgasic_idx = i
		if vgasic_idx >= 0 and i > vgasic_idx and lines[i].begins_with("script = "):
			vg_script_line = lines[i]
			break
	if root_idx < 0 or vg_script_line.is_empty():
		return false
	# Root already has this script — only remove VGASIC block.
	var out: PackedStringArray = []
	var skip := false
	for i in lines.size():
		if i == vgasic_idx:
			skip = true
			continue
		if skip:
			if lines[i].begins_with("[node ") or lines[i].begins_with("[gd_scene"):
				skip = false
			else:
				continue
		out.append(lines[i])
	# Insert script on root if missing.
	var has_root_script := false
	for i in out.size():
		if i > root_idx and out[i].begins_with("script = "):
			has_root_script = true
			break
		if i > root_idx and out[i].begins_with("["):
			if not has_root_script:
				out.insert(i, vg_script_line)
			break
	if not has_root_script and root_idx >= 0:
		out.insert(root_idx + 1, vg_script_line)
	var f = FileAccess.open(tscn_path, FileAccess.WRITE)
	if not f:
		return false
	f.store_string("\n".join(out))
	f.close()
	print("VisualGasic: Moved ", vg_script_line.strip_edges(), " to canvas root in ", tscn_path)
	return true


## Ensures a .tscn has a VGASIC child node with the .vg script attached.
## If the node already exists, does nothing. If the ROOT already has the .vg
## script (legacy), migrates it to a VGASIC child instead.
## Skips Node2D/Node3D canvas scenes (_Draw lives on the CanvasItem root).
func _ensure_vgasic_child_in_tscn(tscn_path: String, vg_path: String) -> void:
	var content = FileAccess.get_file_as_string(tscn_path)
	if content.is_empty():
		return

	var lines = content.split("\n")
	var last_ext_resource_idx := -1
	var load_steps_line_idx := -1
	var root_node_line_idx := -1
	var root_script_line_idx := -1
	var has_vg_ext_resource := false
	var existing_res_id := ""
	
	for i in lines.size():
		var line = lines[i]
		if line.begins_with("[ext_resource"):
			last_ext_resource_idx = i
			if vg_path in line:
				has_vg_ext_resource = true
				# Extract existing resource ID. Must search for ' id="' (with a
				# leading space) — a plain 'id="' search matches inside the
				# 'uid="uid://...."' attribute that Godot 4 writes BEFORE the
				# real id (since "uid=" contains "id=" as a substring), which
				# previously captured the uid string itself as the id and
				# produced a broken 'script = ExtResource("uid://...")' line.
				var id_pos = line.find(' id="')
				if id_pos >= 0:
					var after_id = line.substr(id_pos + 5)
					existing_res_id = after_id.substr(0, after_id.find('"'))
		if line.begins_with("[gd_scene"):
			load_steps_line_idx = i
		if line.begins_with("[node ") and "parent=" not in line:
			root_node_line_idx = i
		if root_node_line_idx >= 0 and root_script_line_idx < 0 and i > root_node_line_idx:
			if line.begins_with("script = "):
				root_script_line_idx = i
				break
			if line.begins_with("["):
				break
	
	if root_node_line_idx < 0:
		return

	var root_line: String = lines[root_node_line_idx]
	var canvas_root := ('type="Node2D"' in root_line) or ('type="Node3D"' in root_line)
	var canvas_draw := canvas_root and _vg_script_uses_canvas_draw(vg_path)
	if canvas_draw:
		if 'name="VGASIC"' in content:
			if _migrate_vgasic_script_to_canvas_root(tscn_path, lines):
				return
		# Keep .vg on the Node2D/Node3D root — _Draw / QueueRedraw need a CanvasItem owner.
		return
	if canvas_root:
		return

	# Already has a VGASIC node — skip (UI form scenes)
	if 'name="VGASIC"' in content:
		return

	var res_id: String
	var needs_ext_resource := false
	
	if has_vg_ext_resource:
		res_id = existing_res_id
		# If the .vg is on the ROOT, remove it from there (migration)
		if root_script_line_idx >= 0 and ('ExtResource("' + res_id + '")') in lines[root_script_line_idx]:
			lines.remove_at(root_script_line_idx)
	else:
		# Need to add ext_resource
		res_id = "vg_auto_" + vg_path.get_file().get_basename()
		needs_ext_resource = true
	
	# Add ext_resource if needed
	if needs_ext_resource:
		var ext_line = '[ext_resource type="Script" path="' + vg_path + '" id="' + res_id + '"]'
		if last_ext_resource_idx >= 0:
			lines.insert(last_ext_resource_idx + 1, ext_line)
		else:
			lines.insert(load_steps_line_idx + 1, ext_line)
		# Update load_steps
		for i in lines.size():
			if lines[i].begins_with("[gd_scene"):
				var idx = lines[i].find("load_steps=")
				if idx >= 0:
					var after = lines[i].substr(idx + 11)
					var steps_str = ""
					for c in after:
						if c.is_valid_int() or c == "-":
							steps_str += c
						else:
							break
					if not steps_str.is_empty():
						var old_steps = int(steps_str)
						lines[i] = lines[i].replace("load_steps=" + steps_str, "load_steps=" + str(old_steps + 1))
				break
	
	# Append VGASIC child node at the end of the file
	# Ensure there's a newline before the new node
	while lines.size() > 0 and lines[lines.size() - 1].strip_edges() == "":
		lines.remove_at(lines.size() - 1)
	lines.append("")
	lines.append('[node name="VGASIC" type="Node" parent="."]')
	lines.append('script = ExtResource("' + res_id + '")')
	lines.append("")
	
	var f = FileAccess.open(tscn_path, FileAccess.WRITE)
	if f:
		f.store_string("\n".join(lines))
		f.close()
		print("VisualGasic: Added VGASIC node with ", vg_path, " to ", tscn_path)

## Called when the plugin exits the editor tree.
## Cleans up all plugin components and disconnects signals.
func _exit_tree():
	_shutting_down = true
	if _data_export_plugin:
		remove_export_plugin(_data_export_plugin)
		_data_export_plugin = null
	if debugger_plugin:
		debugger_plugin.shutdown()
	if is_instance_valid(_live_preview_mgr):
		_live_preview_mgr.shutdown()
	# Disconnect hover-link watcher
	if get_tree().node_added.is_connected(_on_node_added_for_help_links):
		get_tree().node_added.disconnect(_on_node_added_for_help_links)

	# Remove UI Forms toolbar buttons
	if is_instance_valid(_vg_ui_forms_toggle_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_TOOLBAR, _vg_ui_forms_toggle_btn)
		_vg_ui_forms_toggle_btn.queue_free()
		_vg_ui_forms_toggle_btn = null
	if is_instance_valid(_vg_tools_menu_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_TOOLBAR, _vg_tools_menu_btn)
		_vg_tools_menu_btn.queue_free()
		_vg_tools_menu_btn = null
	if is_instance_valid(_vg_canvas_tools_menu):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_canvas_tools_menu)
		_vg_canvas_tools_menu.queue_free()
		_vg_canvas_tools_menu = null
	if is_instance_valid(_vg_panels_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_panels_btn)
		_vg_panels_btn.queue_free()
		_vg_panels_btn = null
	if is_instance_valid(_vg_code_editor_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_code_editor_btn)
		_vg_code_editor_btn.queue_free()
		_vg_code_editor_btn = null
	if is_instance_valid(_vg_props_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_props_btn)
		_vg_props_btn.queue_free()
		_vg_props_btn = null
	if is_instance_valid(_vg_code_editor_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_code_editor_btn)
		_vg_code_editor_btn.queue_free()
		_vg_code_editor_btn = null
	if is_instance_valid(_vg_project_explorer_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_project_explorer_btn)
		_vg_project_explorer_btn.queue_free()
		_vg_project_explorer_btn = null
	if is_instance_valid(_vg_project_explorer_window):
		_restore_project_explorer_from_float()
		_vg_project_explorer_window.queue_free()
		_vg_project_explorer_window = null
	if is_instance_valid(_wire_event_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _wire_event_btn)
		_wire_event_btn.queue_free()
		_wire_event_btn = null
	if is_instance_valid(_ui_forms_picker):
		_ui_forms_picker.queue_free()
		_ui_forms_picker = null
	if is_instance_valid(_ui_forms_toolbox_window):
		_ui_forms_toolbox_window.queue_free()
		_ui_forms_toolbox_window = null
	if is_instance_valid(_ui_forms_props_window):
		_ui_forms_props_window.queue_free()
		_ui_forms_props_window = null
	if is_instance_valid(_vg_code_editor_float):
		_restore_embedded_code_editor_to_ide_mount(true)
		_vg_code_editor_float.queue_free()
		_vg_code_editor_float = null
	if is_instance_valid(_vg_sprite_float):
		_restore_sprite_editor_mount()
		_vg_sprite_float.queue_free()
		_vg_sprite_float = null
	if is_instance_valid(_vg_help_window):
		_vg_help_window.queue_free()
		_vg_help_window = null
	if is_instance_valid(_vg_help_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_help_btn)
		_vg_help_btn.queue_free()
		_vg_help_btn = null
	if is_instance_valid(_vg_help_toolbar_btn):
		remove_control_from_container(EditorPlugin.CONTAINER_TOOLBAR, _vg_help_toolbar_btn)
		_vg_help_toolbar_btn.queue_free()
		_vg_help_toolbar_btn = null
	if _ui_forms_ctx_plugin:
		remove_context_menu_plugin(_ui_forms_ctx_plugin)
		_ui_forms_ctx_plugin = null
	_ui_forms_adapter = null

	# Auto-save the embedded code editor's buffer before cleanup — otherwise
	# any unsaved .vg edits are silently lost when _ide_layout.queue_free()
	# frees the code editor a few lines down (found during a full
	# dropdown-menu/lifecycle audit, Aug 2026 — same class of bug as the
	# original "Save All" report).
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
		_embedded_code_editor.save_file()
		print("[VisualGasic] _exit_tree → embedded code editor auto-saved")

	# Auto-save the form before cleanup so Godot doesn't lose our work
	if is_instance_valid(_form_designer):
		var fp = _form_designer.get_form_path()
		if fp.is_empty() and _form_designer.get_control_count() > 0:
			fp = "res://" + _form_designer.get_form_name() + ".tscn"
			_form_designer.save_form_as(fp)
			_strip_empty_menubar_from_tscn(fp)
		elif not fp.is_empty():
			_form_designer.save_form()
			_strip_empty_menubar_from_tscn(fp)
		if not _form_designer.get_form_path().is_empty():
			EditorInterface.get_resource_filesystem().update_file(_form_designer.get_form_path())
			# Patch in-memory tree so Godot's shutdown save doesn't overwrite
			_sync_form_state_to_scene_tree()
			print("[VisualGasic] _exit_tree → form auto-saved")
	# Restore any hidden Godot docks before cleanup
	_show_godot_panels()

	# Cleanup plugin manager
	if _vg_plugin_manager:
		_vg_plugin_manager.cleanup()
		_vg_plugin_manager = null
	
	get_editor_interface().get_base_control().remove_meta("visual_gasic_plugin_instance")

	if is_instance_valid(_narcea_live_capture):
		_narcea_live_capture.clear_run_session()
	
	remove_import_plugin(import_plugin)
	import_plugin = null
	
	if debugger_plugin:
		remove_debugger_plugin(debugger_plugin)
		debugger_plugin = null
	
	# Cleanup C++ Form Designer and IDE layout
	# Panels are children of _ide_layout, so free them first to avoid double-free
	if is_instance_valid(_ide_layout):
		# Reparent panels out of layout before freeing them individually
		for panel in [toolbox, _project_explorer, _properties_inspector, alignment_toolbar, form_preview_toolbar, _color_palette]:
			if is_instance_valid(panel) and panel.get_parent() and panel.get_parent() != self:
				panel.get_parent().remove_child(panel)
		_ide_layout.queue_free()
		_ide_layout = null
	if is_instance_valid(_form_designer):
		if _form_designer.get_parent():
			_form_designer.get_parent().remove_child(_form_designer)
		_form_designer.queue_free()
		_form_designer = null
	
	_remove_vgasic_from_project_menu()

	if is_instance_valid(_hex_editor):
		if is_instance_valid(_embedded_code_editor):
			_embedded_code_editor.remove_bottom_tab(_hex_editor)
		_hex_editor.queue_free()
		_hex_editor = null
	
	if is_instance_valid(immediate_window):
		# Immediate window is embedded in the code editor's bottom panel;
		# just free it (its parent will release it automatically)
		immediate_window.queue_free()
		immediate_window = null
	
	# Cleanup Profiler Panel (embedded in IDE bottom tabs)
	if is_instance_valid(_profiler_panel):
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("remove_bottom_tab"):
			_embedded_code_editor.remove_bottom_tab(_profiler_panel)
		elif _profiler_panel.get_parent():
			_profiler_panel.get_parent().remove_child(_profiler_panel)
		_profiler_panel.queue_free()
		_profiler_panel = null
	
	# Cleanup Controls Inspector (embedded in IDE bottom tabs)
	if is_instance_valid(_controls_inspector):
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("remove_bottom_tab"):
			_embedded_code_editor.remove_bottom_tab(_controls_inspector)
		elif _controls_inspector.get_parent():
			_controls_inspector.get_parent().remove_child(_controls_inspector)
		_controls_inspector.queue_free()
		_controls_inspector = null

	# Cleanup Package Browser (embedded in IDE bottom tabs)
	if is_instance_valid(_package_browser):
		_package_browser.cleanup()
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("remove_bottom_tab"):
			_embedded_code_editor.remove_bottom_tab(_package_browser)
		elif _package_browser.get_parent():
			_package_browser.get_parent().remove_child(_package_browser)
		_package_browser.queue_free()
		_package_browser = null

	# Cleanup Narcea toolbar button
	if is_instance_valid(_narcea_toolbar_btn):
		if _narcea_toolbar_btn.get_parent():
			_narcea_toolbar_btn.get_parent().remove_child(_narcea_toolbar_btn)
		else:
			remove_control_from_container(EditorPlugin.CONTAINER_TOOLBAR, _narcea_toolbar_btn)
		_narcea_toolbar_btn.queue_free()
		_narcea_toolbar_btn = null
	# Cleanup floating bottom panels window
	if is_instance_valid(_vg_bottom_float):
		_save_vg_bottom_float_geometry()
		_vg_bottom_float.queue_free()
		_vg_bottom_float = null
	# Cleanup Vibe Code panel (IDE bottom tab or plugin child)
	if is_instance_valid(_ai_help_panel):
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("remove_bottom_tab"):
			_embedded_code_editor.remove_bottom_tab(_ai_help_panel)
		elif _ai_help_panel.get_parent():
			_ai_help_panel.get_parent().remove_child(_ai_help_panel)
		_ai_help_panel.queue_free()
		_ai_help_panel = null
	
	# Cleanup Code Navigator (injected above code editor)
	if is_instance_valid(_code_navigator):
		if _code_navigator.get_parent():
			_code_navigator.get_parent().remove_child(_code_navigator)
		_code_navigator.queue_free()
		_code_navigator = null
	_nav_injected_parent = null
	
	# Cleanup alignment toolbar
	if is_instance_valid(alignment_toolbar):
		if alignment_toolbar.get_parent():
			alignment_toolbar.get_parent().remove_child(alignment_toolbar)
		alignment_toolbar.queue_free()
		alignment_toolbar = null
	
	# Cleanup form preview toolbar
	if is_instance_valid(form_preview_toolbar):
		if form_preview_toolbar.get_parent():
			form_preview_toolbar.get_parent().remove_child(form_preview_toolbar)
		form_preview_toolbar.queue_free()
		form_preview_toolbar = null
	
	# Cleanup Color Palette toolbar
	if is_instance_valid(_color_palette):
		if _color_palette.get_parent():
			_color_palette.get_parent().remove_child(_color_palette)
		_color_palette.queue_free()
		_color_palette = null
	
	# Cleanup Data Tips
	if is_instance_valid(_data_tips):
		_data_tips.cleanup()
		_data_tips.queue_free()
		_data_tips = null
	
	# Cleanup VB6 Layout Manager (detaches panels from main screen)
	if is_instance_valid(_layout_manager):
		_layout_manager.cleanup()
		remove_child(_layout_manager)
		_layout_manager.queue_free()
		_layout_manager = null

	# Cleanup VG panels — now embedded in IDE layout (already reparented above)
	if is_instance_valid(toolbox):
		if toolbox.get_parent():
			toolbox.get_parent().remove_child(toolbox)
		toolbox.queue_free()
		toolbox = null
	if is_instance_valid(_project_explorer):
		if _project_explorer.get_parent():
			_project_explorer.get_parent().remove_child(_project_explorer)
		_project_explorer.queue_free()
		_project_explorer = null
	if is_instance_valid(_properties_inspector):
		if _properties_inspector.get_parent():
			_properties_inspector.get_parent().remove_child(_properties_inspector)
		_properties_inspector.queue_free()
		_properties_inspector = null

	# (No VB6 main screen tab to clean up — form designer is the 2D viewport)

	# Cleanup recent projects menu
	if is_instance_valid(_recent_projects_menu):
		remove_tool_menu_item("Recent Projects")
		# Note: remove_tool_menu_item frees the popup internally
		_recent_projects_menu = null
	_recent_projects_manager = null
	
	# Cleanup script editor context menu
	if is_instance_valid(_script_editor_check_timer):
		_script_editor_check_timer.stop()
		_script_editor_check_timer.queue_free()
		_script_editor_check_timer = null
	
	if is_instance_valid(_script_context_menu):
		_script_context_menu.queue_free()
		_script_context_menu = null
		
	if get_editor_interface().get_selection().selection_changed.is_connected(_on_selection_changed):
		get_editor_interface().get_selection().selection_changed.disconnect(_on_selection_changed)
	
	# Disconnect node_added handler
	if get_tree().node_added.is_connected(_on_node_added):
		get_tree().node_added.disconnect(_on_node_added)

# =============================================================================
# DEBUGGER BREAKPOINTS — called by form_preview_toolbar to persist breakpoints
# =============================================================================

func normalize_vg_script_path(path: String) -> String:
	if path.is_empty() or path.begins_with("res://"):
		return path
	var abs_path := path.replace("\\", "/")
	var project_root := ProjectSettings.globalize_path("res://").replace("\\", "/")
	if not project_root.ends_with("/"):
		project_root += "/"
	if abs_path.begins_with(project_root):
		return "res://" + abs_path.substr(project_root.length())
	return path

func vg_script_paths_equal(a: String, b: String) -> bool:
	return normalize_vg_script_path(a) == normalize_vg_script_path(b)

## Breakpoints from the VG Code Editor gutter (1-based line numbers per res:// path).
func get_debugger_breakpoints() -> Dictionary:
	var result: Dictionary = {}

	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("get_all_debug_breakpoints"):
		var all_bps: Dictionary = _embedded_code_editor.get_all_debug_breakpoints()
		for path in all_bps:
			result[normalize_vg_script_path(str(path))] = all_bps[path]
		return result

	if debugger_plugin and is_instance_valid(debugger_plugin) and "_breakpoints" in debugger_plugin:
		for path in debugger_plugin._breakpoints:
			result[normalize_vg_script_path(str(path))] = debugger_plugin._breakpoints[path].duplicate()

	return result

## Push gutter breakpoints to the game and res://.vg_breakpoints.json.
func sync_vg_breakpoints_to_runtime() -> void:
	if not is_instance_valid(debugger_plugin):
		return
	debugger_plugin._breakpoints = get_debugger_breakpoints()
	debugger_plugin._sync_breakpoints_to_game()
	_mirror_vg_breakpoints_to_godot_script_editor()

## Godot's Script tab keeps its own breakpoint list (script_editor_cache.cfg).
## That list is what EngineDebugger used to honor — keep it aligned with VG.
func _mirror_vg_breakpoints_to_godot_script_editor() -> void:
	var se := get_editor_interface().get_script_editor()
	if se == null:
		return
	var vg_bps := get_debugger_breakpoints()
	var current_script = se.get_current_script()
	var current_editor = se.get_current_editor()
	_mirroring_vg_breakpoints = true
	if current_script and current_editor and str(current_script.resource_path).ends_with(".vg"):
		_apply_vg_bps_to_godot_code_edit(current_editor.get_base_editor(), current_script.resource_path, vg_bps)
	if is_instance_valid(_current_code_edit) and current_script \
			and str(current_script.resource_path).ends_with(".vg"):
		_apply_vg_bps_to_godot_code_edit(_current_code_edit, current_script.resource_path, vg_bps)
	_mirroring_vg_breakpoints = false

func _apply_vg_bps_to_godot_code_edit(code_edit: CodeEdit, path: String, vg_bps: Dictionary) -> void:
	if code_edit == null:
		return
	# Never rewrite the VG Code Editor gutter from a snapshot — that is how
	# an empty/stale Script-tab list used to unset a breakpoint the user just set.
	if code_edit.get_script() and str(code_edit.get_script().resource_path).ends_with("vg_code_edit.gd"):
		return
	var want: Array = vg_bps.get(normalize_vg_script_path(path), [])
	var want_zero: Dictionary = {}
	for ln in want:
		want_zero[int(ln) - 1] = true
	var line_count := code_edit.get_line_count()
	for line_idx in code_edit.get_breakpointed_lines():
		var existing := int(line_idx)
		if existing < 0 or existing >= line_count:
			continue
		if not want_zero.has(existing):
			code_edit.set_line_as_breakpoint(existing, false)
	for zero_line in want_zero.keys():
		if zero_line >= 0 and zero_line < line_count and not code_edit.is_line_breakpointed(zero_line):
			code_edit.set_line_as_breakpoint(zero_line, true)

## Intercept keyboard shortcuts BEFORE Godot's editor consumes them.
## Uses _input() — the FIRST callback in Godot's input chain — so our
## plugin sees key events before any GUI Control or built-in handler.
## This is critical because _shortcut_input() fires too late: by that
## point Godot's editor has already consumed Ctrl+S, Delete, etc.
func _input(event: InputEvent) -> void:
	if not event is InputEventKey or not event.pressed or event.echo:
		return

	var _focused := get_viewport().gui_get_focus_owner()
	var _typing := _focused is LineEdit or _focused is TextEdit or _focused is CodeEdit

	# ── Ctrl+Shift+E  →  Toggle floating VG Code Editor (Script tab) ──
	if event.keycode == KEY_E and event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
		if not _typing:
			_on_toggle_vg_code_editor_pressed()
			get_viewport().set_input_as_handled()
			return

	# ── Ctrl+Shift+N  →  Narcea Vibe Code (works in Godot IDE and VG IDE mode) ──
	if event.keycode == KEY_N and event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
		_on_toggle_narcea_panel()
		get_viewport().set_input_as_handled()
		return

	# Only intercept when our Form Designer main screen is visible
	if not is_instance_valid(_ide_layout) or not _ide_layout.visible:
		return

	# ── Ctrl+Shift+S  →  Save All ──
	if event.keycode == KEY_S and event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
		_do_save_all()
		get_viewport().set_input_as_handled()
		return

	# ── Ctrl+Shift+P  →  Command Palette ──
	# Ctrl+P    →  Quick Open (file finder)
	# Both surface the same VGCommandPalette popup; the prefix '>' on
	# the query line is what selects "command mode" vs file mode.
	if event.keycode == KEY_P and event.ctrl_pressed and not event.alt_pressed:
		var initial: String = "> " if event.shift_pressed else ""
		_open_command_palette(initial)
		get_viewport().set_input_as_handled()
		return

	# ── Ctrl+S  →  Save Form + Code ──
	if event.keycode == KEY_S and event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
		_do_save_form()
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("save_file"):
			_embedded_code_editor.save_file()
		_flash_status_message("Form saved")
		get_viewport().set_input_as_handled()
		return

	# ── Delete  →  Remove selected control (not root) ──
	# Skip if a text-editing control has focus (user might be typing)
	if event.keycode == KEY_DELETE and not event.ctrl_pressed and not event.alt_pressed:
		var focused = get_viewport().gui_get_focus_owner()
		if focused is LineEdit or focused is TextEdit or focused is CodeEdit:
			return  # let the text field handle Delete normally
		if is_instance_valid(_form_designer):
			_form_designer.remove_selected()
			_flash_status_message("Deleted control")
		get_viewport().set_input_as_handled()
		return

	# Skip the rest of these VB6 shortcuts if a text editor is focused —
	# F4 / Ctrl+R / Ctrl+G should not steal keystrokes from a typing user.

	# ── F4  →  Properties Window (VB6) ──
	if event.keycode == KEY_F4 and not event.ctrl_pressed and not event.alt_pressed and not event.shift_pressed and not _typing:
		_vb6_focus_properties()
		get_viewport().set_input_as_handled()
		return

	# ── Ctrl+R  →  Project Explorer (VB6) ──
	if event.keycode == KEY_R and event.ctrl_pressed and not event.alt_pressed and not event.shift_pressed and not _typing:
		_vb6_focus_project_explorer()
		get_viewport().set_input_as_handled()
		return

	# ── Ctrl+I  →  Immediate Window (VB6 was Ctrl+G, but Ctrl+G is reserved for Go-to-Line) ──
	if event.keycode == KEY_I and event.ctrl_pressed and not event.alt_pressed and not event.shift_pressed and not _typing:
		_vb6_focus_immediate_window()
		get_viewport().set_input_as_handled()
		return

## Fallback keyboard handler connected to the Form Designer canvas's gui_input.
## If _input() somehow misses an event (e.g., Godot processes the canvas
## control's gui_input before _input fires on our plugin node), this catches it.
func _on_canvas_gui_input(event: InputEvent) -> void:
	if not event is InputEventKey or not event.pressed or event.echo:
		return
	# Ctrl+Shift+S → Save All
	if event.keycode == KEY_S and event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
		_do_save_all()
		_form_designer.accept_event()
		return
	# Ctrl+S → Save Form + Code
	if event.keycode == KEY_S and event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
		_do_save_form()
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("save_file"):
			_embedded_code_editor.save_file()
		_flash_status_message("Form saved")
		_form_designer.accept_event()
		return
	# Delete → Remove selected control
	if event.keycode == KEY_DELETE and not event.ctrl_pressed and not event.alt_pressed:
		if is_instance_valid(_form_designer):
			_form_designer.remove_selected()
			_flash_status_message("Deleted control")
		_form_designer.accept_event()

## ── VB6 classic shortcuts: F4 / Ctrl+R / Ctrl+G helpers ─────────────────
## Each helper makes the target panel visible, populates it with reasonable
## default content if applicable, and grabs focus so the user can interact.

func _vb6_focus_properties() -> void:
	if not is_instance_valid(_properties_inspector):
		_flash_status_message("Properties window not available")
		return
	_properties_inspector.visible = true
	# Populate with selected control's properties, or fall back to form-level.
	if is_instance_valid(_form_designer):
		var sel: int = _fd_last_selected_index
		if sel >= 0 and _properties_inspector.has_method("show_control_properties"):
			var info = _form_designer.get_control_info(sel)
			_properties_inspector.show_control_properties(info, _form_designer, sel)
		elif _properties_inspector.has_method("show_form_properties"):
			_properties_inspector.show_form_properties(_form_designer)
	if _properties_inspector is Control:
		(_properties_inspector as Control).grab_focus()
	_flash_status_message("Properties (F4)")

func _vb6_focus_project_explorer() -> void:
	if not is_instance_valid(_project_explorer):
		_flash_status_message("Project Explorer not available")
		return
	_project_explorer.visible = true
	if _project_explorer is Control:
		(_project_explorer as Control).grab_focus()
	_flash_status_message("Project Explorer (Ctrl+R)")

func _vb6_focus_immediate_window() -> void:
	# VB6 Ctrl+G — pops the Immediate Window. In VG it lives as tab 0 of the
	# embedded code editor's bottom tabbed panel.
	# Switch to code view first so the tabs are visible.
	if is_instance_valid(_embedded_code_editor) and not _embedded_code_editor.visible:
		_on_view_code()
	if is_instance_valid(_embedded_code_editor):
		var tabs = _embedded_code_editor.get("_bottom_tabs")
		if tabs is TabContainer:
			(tabs as TabContainer).current_tab = 0
	if is_instance_valid(immediate_window):
		immediate_window.visible = true
		if immediate_window is Control:
			(immediate_window as Control).grab_focus()
	_flash_status_message("Immediate Window (Ctrl+G)")

## Called every frame. Detects vg_control drag end and handles drop.
## When the C++ Form Designer is active and visible, it handles drops directly
## via _can_drop_data/_drop_data — skip the old GDScript drop path entirely.
func _process(_delta: float) -> void:
	# ── Persistently hide Godot menu/title/status bars ──
	if _godot_docks_hidden:
		for ctrl in _chrome_to_keep_hidden:
			if is_instance_valid(ctrl) and ctrl.visible:
				ctrl.visible = false
		# Keep the main VSplit collapsed each frame (Godot may restore it)
		if is_instance_valid(_godot_main_vsplit):
			var target_offset = int(_godot_main_vsplit.size.y)
			if _godot_main_vsplit.split_offset != target_offset:
				_godot_main_vsplit.split_offset = target_offset
			if _godot_main_vsplit.get_child_count() >= 2:
				var bc = _godot_main_vsplit.get_child(1)
				if bc is Control and bc.visible:
					bc.visible = false
		# Lazy-find the bottom panel if it wasn't found during initial hide
		# (the editor may not have fully built its UI when we first looked)
		if not is_instance_valid(_godot_bottom_panel) and not _bottom_panel_search_done:
			var base = get_editor_interface().get_base_control()
			_godot_bottom_panel = _find_bottom_panel(base)
			if is_instance_valid(_godot_bottom_panel):
				_chrome_to_keep_hidden.append(_godot_bottom_panel)
				_godot_bottom_panel.visible = false
				_bottom_panel_search_done = true
			# We'll keep retrying each frame until found (editor UI loads asynchronously)

	# C++ Form Designer handles its own drops — skip old code path
	# Use is_visible_in_tree() because .visible may be true while parent layout is hidden
	if _form_designer and _form_designer.is_visible_in_tree():
		if _vg_drag_active and not get_viewport().gui_is_dragging():
			_vg_drag_active = false  # Reset flag, C++ consumed the meta
		return

	# Check if we have an active vg_control drag
	var has_vg_drag = Engine.has_meta("_vg_active_drag")
	
	# Check if system is still dragging
	var viewport = get_viewport()
	var is_dragging = viewport and viewport.gui_is_dragging()
	
	# Detect drag start
	if has_vg_drag and not _vg_drag_active:
		_vg_drag_active = true
	
	# Detect drag end: was dragging, now stopped, still have drag data
	if _vg_drag_active and not is_dragging and has_vg_drag:
		_vg_drag_active = false
		
		var drag_data = Engine.get_meta("_vg_active_drag")
		Engine.remove_meta("_vg_active_drag")
		
		# Capture mouse position NOW before the delay (so position is accurate)
		if drag_data is Dictionary and drag_data.get("type") == "vg_control":
			_capture_vg_drop_position(drag_data)
			# Use call_deferred to give Godot time to fully process the drag end
			call_deferred("_handle_vg_drop_delayed", drag_data)
	
	# Safety reset: if drag was active but meta was consumed by _drop_data()
	# (form_editor_helper handled it), just reset the flag
	if _vg_drag_active and not is_dragging and not has_vg_drag:
		_vg_drag_active = false

## True when a toolbox drag targets a native Godot 3D node (Node3D hierarchy).
func _is_godot_3d_tool_drop(drag_data: Dictionary) -> bool:
	var cat: String = drag_data.get("category", "")
	if cat == "Godot 3D" or cat == "3D":
		return true
	var cls: String = drag_data.get("class_name", drag_data.get("control_class", ""))
	if cls.is_empty():
		return false
	if not ClassDB.class_exists(cls):
		return false
	return ClassDB.is_parent_class(cls, "Node3D")

## Raycast from the 3D editor viewport onto the Y=0 ground plane for placement.
func _compute_3d_drop_position() -> Vector3:
	var vp = get_editor_interface().get_editor_viewport_3d(0)
	if not vp:
		return Vector3.ZERO
	var cam = vp.get_camera_3d()
	if not cam:
		return Vector3.ZERO
	var mouse_pos = vp.get_mouse_position()
	var from = cam.project_ray_origin(mouse_pos)
	var dir = cam.project_ray_normal(mouse_pos)
	if absf(dir.y) < 0.0001:
		return Vector3(snappedf(from.x, 1.0), 0.0, snappedf(from.z, 1.0))
	var t = -from.y / dir.y
	if t < 0.0:
		t = 8.0
	var hit = from + dir * t
	return Vector3(snappedf(hit.x, 1.0), snappedf(hit.y, 1.0), snappedf(hit.z, 1.0))

## Fill drop_position / drop_position_3d on drag_data from the active editor viewport.
func _capture_vg_drop_position(drag_data: Dictionary) -> void:
	if _is_godot_3d_tool_drop(drag_data):
		drag_data["drop_position_3d"] = _compute_3d_drop_position()
		return
	var editor_viewport = get_editor_interface().get_editor_viewport_2d()
	var scene_root = get_editor_interface().get_edited_scene_root()
	if not editor_viewport or not scene_root:
		return
	var mouse_pos = editor_viewport.get_mouse_position()
	var canvas_xform = editor_viewport.get_canvas_transform()
	var world_pos = canvas_xform.affine_inverse() * mouse_pos
	var form_offset := Vector2.ZERO
	if scene_root is Window:
		form_offset = Vector2(scene_root.position)
	elif scene_root is Control:
		form_offset = scene_root.position
	drag_data["drop_position"] = (world_pos - form_offset).snapped(Vector2(8, 8))

## Handles vg_control drop after a short delay for editor stability.
## Modifies the .tscn file on disk and reloads — the ONLY approach that
## correctly registers ownership in the Godot editor scene tree.
## Places a VG control into the active scene using Godot's EditorUndoRedoManager.
## This integrates with Godot's undo/redo system so placement is undoable (Ctrl+Z)
## and deletion works through the normal scene-tree delete flow.
func _handle_vg_drop_delayed(drag_data: Dictionary, _retry_count: int = 0) -> void:
	# Reentrancy guard with auto-reset: if the flag has been stuck for >2s,
	# something went wrong — reset it so placements aren't permanently blocked.
	if _vg_drop_in_progress and _retry_count == 0:
		if (Time.get_ticks_msec() - _vg_drop_in_progress_time) < 2000:
			return
		# Stale lock — force reset
		_vg_drop_in_progress = false
	_vg_drop_in_progress = true
	_vg_drop_in_progress_time = Time.get_ticks_msec()

	var scene_path = drag_data.get("scene_path", "")
	if scene_path.is_empty():
		printerr("VisualGasic: Empty scene_path in drag data")
		_vg_drop_in_progress = false
		return

	# Get fresh reference to scene root
	var root = get_editor_interface().get_edited_scene_root()
	if not root or not is_instance_valid(root):
		printerr("VisualGasic: No valid scene root for drop")
		_vg_drop_in_progress = false
		return

	# Safety: After a screen switch (double-click wiring → Script → back to 2D),
	# the root reference can pass is_instance_valid() but NOT be in the tree yet.
	# add_child silently fails on a node not in the tree. We must wait until the
	# root is fully re-attached before attempting placement.
	var is_3d_drop := _is_godot_3d_tool_drop(drag_data)
	var required_screen := "3D" if is_3d_drop else "2D"
	var root_in_tree: bool = root.is_inside_tree() if is_instance_valid(root) else false
	if _current_main_screen != required_screen or not root_in_tree:
		if _retry_count < 10:
			if _current_main_screen != required_screen:
				EditorInterface.set_main_screen_editor(required_screen)
			_vg_drop_in_progress = false  # Allow retry
			get_tree().create_timer(0.2).timeout.connect(
				func(): _handle_vg_drop_delayed(drag_data, _retry_count + 1)
			)
			return
		else:
			printerr("VisualGasic: Scene root not in tree after 10 retries (screen=", _current_main_screen, ")")
			_vg_drop_in_progress = false
			return

	# Use the pre-captured drop position
	var drop_pos: Vector2 = drag_data.get("drop_position", Vector2.ZERO)
	var drop_pos_3d: Vector3 = drag_data.get("drop_position_3d", Vector3.ZERO)
	if is_3d_drop and drop_pos_3d == Vector3.ZERO:
		drop_pos_3d = _compute_3d_drop_position()
	elif not is_3d_drop and drop_pos == Vector2.ZERO:
		var editor_viewport = get_editor_interface().get_editor_viewport_2d()
		if editor_viewport:
			var canvas_xform = editor_viewport.get_canvas_transform()
			drop_pos = (canvas_xform.affine_inverse() * editor_viewport.get_mouse_position()).snapped(Vector2(8, 8))

	# Load the prototype scene
	var packed_scene: PackedScene = load(scene_path)
	if not packed_scene:
		printerr("VisualGasic: Could not load prototype scene: ", scene_path)
		_vg_drop_in_progress = false
		return

	var new_node = packed_scene.instantiate()
	if not new_node:
		printerr("VisualGasic: Could not instantiate: ", scene_path)
		_vg_drop_in_progress = false
		return

	# Generate a unique name based on existing siblings with the same base.
	# Use index-based iteration (get_child_count + get_child) instead of
	# get_children() which returns an Array via the tree — safer against stale roots.
	var control_name = scene_path.get_file().get_basename()
	# Map Godot prototype names to VB6 canonical prefixes so placed nodes
	# get names like Text1, Command1, Check1, etc. by default.
	const VB6_PREFIX_MAP: Dictionary = {
		"LineEdit":          "TextBox",
		"TextEdit":          "TextBox",
		"Button":            "Command",
		"Label":             "Label",
		"CheckBox":          "Check",
		"OptionButton":      "Combo",
		"ItemList":          "List",
		"TextureRect":       "Image",
		"Timer":             "Timer",
		"HSlider":           "HScroll",
		"VSlider":           "VScroll",
		"HScrollBar":        "HScroll",
		"VScrollBar":        "VScroll",
		"ProgressBar":       "ProgressBar",
		"SpinBox":           "Spin",
		"RichTextLabel":     "RichText",
		"Tree":              "TreeView",
		"TabContainer":      "Tab",
		"Panel":             "Frame",
		"PanelContainer":    "Frame",
		"ColorRect":         "Shape",
		"Sprite2D":          "Sprite",
		"AnimatedSprite2D":  "AnimSprite",
		"Area2D":            "Area",
		"StaticBody2D":      "StaticBody",
		"CharacterBody2D":   "Player",
		"RigidBody2D":       "RigidBody",
		"Camera2D":          "Camera",
		"Line2D":            "Line",
		"Polygon2D":         "Polygon",
		"Marker2D":          "Marker",
		"CanvasLayer":       "Layer",
		"TileMapLayer":      "TileMap",
		"Parallax2D":        "Parallax",
		"AudioStreamPlayer2D": "Sound2D",
		"AudioStreamPlayer": "Sound",
		"Node2D":            "Node2D",
		"Box":               "Box",
		"Sphere":            "Sphere",
		"Capsule":           "Capsule",
		"Cylinder":          "Cylinder",
		"Camera":            "Camera3D",
		"Light":             "Light3D",
		"DirectionalLight3D": "DirLight",
		"SpotLight3D":       "SpotLight",
		"Text3D":            "Label3D",
		"Sound3D":           "Sound3D",
		"Sprite3D":          "Sprite3D",
		"Area3D":            "Area",
		"StaticBody3D":      "StaticBody",
		"CharacterBody3D":   "Player",
	}
	var vb6_prefix: String = VB6_PREFIX_MAP.get(control_name, control_name)
	var sibling_count := 0
	var child_count: int = root.get_child_count()
	for i in child_count:
		var child = root.get_child(i)
		if is_instance_valid(child) and child.name.begins_with(vb6_prefix):
			sibling_count += 1
	var node_name = vb6_prefix + str(sibling_count + 1)
	new_node.name = node_name

	# Reject mismatched scene roots (2D nodes on UI forms, 3D nodes on 2D/UI roots).
	if new_node is Node3D and (root is Node2D or root is Control or root is Window):
		printerr("VisualGasic: Godot 3D nodes require a 3D scene root (Node3D).")
		new_node.queue_free()
		_vg_drop_in_progress = false
		return
	if new_node is Node2D and (root is Control or root is Window):
		printerr("VisualGasic: Godot 2D nodes require a 2D scene root (Node2D).")
		new_node.queue_free()
		_vg_drop_in_progress = false
		return

	# Set position and text before the node enters the scene tree
	if new_node is Control:
		new_node.offset_left = drop_pos.x
		new_node.offset_top = drop_pos.y
	elif new_node is Node2D:
		new_node.position = drop_pos
	elif new_node is Node3D:
		if drop_pos_3d != Vector3.ZERO:
			new_node.position = drop_pos_3d
		else:
			new_node.position = Vector3(drop_pos.x, 0.0, drop_pos.y)
	if control_name in ["Button", "Label", "CheckBox", "OptionButton"]:
		if new_node.has_method("set_text"):
			new_node.set_text(node_name)

	# Clear scene_file_path BEFORE the node enters the tree. The prototype .tscn
	# gives the instantiated node a scene_file_path that tells Godot to treat it as
	# a sub-scene instance (double-click opens the .tscn). We don't want that.
	# Clearing it while the node is standalone (not parented, not in any tree) is
	# safe — no editor internals are watching it yet. Doing it AFTER commit_action()
	# was the previous approach but caused random SIGSEGV because the editor's
	# scene-state tracker reacts to the change on a live tree node.
	new_node.scene_file_path = ""

	# Add directly to the scene tree.
	root.add_child(new_node, true)
	if new_node.get_parent() != root:
		printerr("VisualGasic: add_child FAILED — root.is_inside_tree()=", root.is_inside_tree())
		new_node.queue_free()
		_vg_drop_in_progress = false
		return
	# set_owner is REQUIRED for the node to appear in the Scene Tree dock and be
	# serialized to the .tscn file.
	new_node.owner = root
	# Also set owner on all children of the instantiated node (sub-nodes from the
	# prototype .tscn) so they get saved with the scene.
	for child in new_node.get_children():
		if is_instance_valid(child):
			child.owner = root

	# Apply VB6 theme so the control looks correct regardless of scene structure.
	# If the scene root is a Control (e.g. Window, Panel), set the theme there so
	# all children inherit it. If the root is a Node2D or similar, set it directly
	# on the placed control so it still gets the correct appearance.
	if new_node is Control:
		if root is Control:
			if not root.has_meta("_vb6_scene_theme_applied"):
				root.theme = _build_vb6_scene_theme()
				root.set_meta("_vb6_scene_theme_applied", true)
		else:
			# Non-Control root (e.g. Node2D) — apply theme directly to this node
			if not new_node.has_meta("_vb6_scene_theme_applied"):
				new_node.theme = _build_vb6_scene_theme()
				new_node.set_meta("_vb6_scene_theme_applied", true)

	# Select the newly placed node
	call_deferred("_select_dropped_node", new_node)

	print("VisualGasic: Placed ", node_name, " at ", drop_pos_3d if is_3d_drop else drop_pos)
	_vg_drop_in_progress = false

## Selects a node by name after scene reload
func _select_node_by_name(node_name: String) -> void:
	var root = get_editor_interface().get_edited_scene_root()
	if not root:
		return
	
	var node = root.find_child(node_name, true, false)
	if node:
		get_editor_interface().get_selection().clear()
		get_editor_interface().get_selection().add_node(node)
		# Force the editor to focus on this node - this updates the Scene Tree display
		get_editor_interface().edit_node(node)

## Selects a node instance after it was dropped via toolbox drag.
## Called deferred to avoid conflicts with UndoRedo action processing.
func _select_dropped_node(node: Node) -> void:
	if not is_instance_valid(node):
		return
	if not node.is_inside_tree():
		return
	get_editor_interface().get_selection().clear()
	get_editor_interface().get_selection().add_node(node)
	get_editor_interface().edit_node(node)

## Deferred handler for vg_control drop - runs on next frame for cleaner context
func _handle_vg_drag_end_deferred():
	_handle_vg_drag_end()
	Engine.remove_meta("_vg_active_drag")

## Handles the end of a vg_control drag operation.
## Computes drop position and delegates to _handle_vg_drop_delayed.
func _handle_vg_drag_end():
	if not Engine.has_meta("_vg_active_drag"):
		return
	
	var drag_data = Engine.get_meta("_vg_active_drag")
	if not drag_data is Dictionary:
		return
	
	# Compute drop position if not already set
	if not drag_data.has("drop_position"):
		var root = get_editor_interface().get_edited_scene_root()
		var viewport = get_editor_interface().get_editor_viewport_2d()
		if root and viewport:
			var mouse_pos = viewport.get_mouse_position()
			var canvas_xform = viewport.get_canvas_transform()
			var world_pos = canvas_xform.affine_inverse() * mouse_pos
			var form_offset = Vector2.ZERO
			if root is Window:
				form_offset = Vector2(root.position)
			elif root is Control:
				form_offset = root.position
			drag_data["drop_position"] = (world_pos - form_offset).snapped(Vector2(8, 8))
	
	_handle_vg_drop_delayed(drag_data)

# =============================================================================
# VB6 IMPORT FUNCTIONS
# =============================================================================

## Opens a file dialog to select and import a VB6 project (.vbp) file.
## The project will be converted to Godot scenes and .vg script files.
func _on_import_vb6_project():
	var fd = FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access = FileDialog.ACCESS_FILESYSTEM
	fd.filters = PackedStringArray(["*.vbp ; VB6 Project Files"])
	fd.connect("file_selected", Callable(self, "_do_import_vbp"))
	fd.connect("canceled", fd.queue_free)
	fd.connect("file_selected", func(_p): fd.queue_free())
	get_editor_interface().get_base_control().add_child(fd)
	fd.popup_centered_ratio(0.6)

## Performs the actual VB6 project import.
## @param path: Full filesystem path to the .vbp file
func _do_import_vbp(path):
	var importer = load("res://addons/visual_gasic/vb6_importer.gd")
	if !importer:
		push_error("VB6 Import: Could not load vb6_importer.gd")
		return

	var result = importer.import_project(path)
	get_editor_interface().get_resource_filesystem().scan()
	_add_to_recent_projects(path)

	# Generate and save import report
	var report_text = importer.generate_import_report(result)
	var proj_name = path.get_file().get_basename()
	importer.save_import_report(report_text, proj_name)

	# Open the first imported form in the VG Form Designer
	var forms = result.get("forms", [])
	if forms.size() > 0:
		var first_scene = forms[0].get("scene_path", "")
		if first_scene != "":
			call_deferred("open_form_in_designer", first_scene)

	# Show import results dialog
	_show_import_results_dialog(result, path)

## Opens a file dialog to select and import a single VB6 form (.frm) file.
## The form will be converted to a Godot scene with an attached .vg script.
func _on_import_vb6_form():
	var fd = FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access = FileDialog.ACCESS_FILESYSTEM
	fd.filters = PackedStringArray(["*.frm ; VB6 Form Files"])
	fd.connect("file_selected", Callable(self, "_do_import_frm"))
	fd.connect("canceled", fd.queue_free)
	fd.connect("file_selected", func(_p): fd.queue_free())
	get_editor_interface().get_base_control().add_child(fd)
	fd.popup_centered_ratio(0.6)

## Performs the actual VB6 form import.
## Creates a scene in res://start_forms/ and code in res://mixed/
## @param path: Full filesystem path to the .frm file
func _do_import_frm(path):
	var importer = load("res://addons/visual_gasic/vb6_importer.gd")
	if !importer:
		push_error("VB6 Import: Could not load vb6_importer.gd")
		return

	var result = importer.import_form_file(path)
	if result.get("success", false):
		var scene_path = result.get("scene_path", "")
		var code_path = result.get("code_path", "")
		print("VB6 Import OK: scene=%s  code=%s" % [scene_path, code_path])
		if code_path != "":
			_add_to_recent_projects(code_path)
		get_editor_interface().get_resource_filesystem().scan()
		# Open in the VG Form Designer (not just as a Godot scene)
		if scene_path != "":
			call_deferred("open_form_in_designer", scene_path)
	else:
		var errors = result.get("errors", [])
		for e in errors:
			push_error("VB6 Import: " + e)

	# Show import results dialog (even on failure)
	var wrapper = {"success": result.get("success", false), "forms": [result] if result.get("success", false) else [], "modules": [], "errors": result.get("errors", []), "warnings": result.get("warnings", [])}
	_show_import_results_dialog(wrapper, path)

## Shows a VB6-themed import results popup after a VBP or FRM import.
func _show_import_results_dialog(result: Dictionary, source_path: String) -> void:
	var dlg = AcceptDialog.new()
	dlg.title = "VB6 Import Results"
	dlg.min_size = Vector2i(520, 400)

	var vbox = VBoxContainer.new()

	# Header
	var header = Label.new()
	var forms_ok = result.get("forms", []).size()
	var mods_ok = result.get("modules", []).size()
	var classes_ok = result.get("classes", []).size()
	var errs = result.get("errors", []).size()
	var warns = result.get("warnings", []).size()
	var success = result.get("success", false)
	header.text = ("✅  Import Successful" if success else "❌  Import Failed") + \
		"\nSource: " + source_path.get_file() + \
		"\nForms: %d   Modules: %d   Classes: %d   Errors: %d   Warnings: %d" % [forms_ok, mods_ok, classes_ok, errs, warns]
	header.add_theme_font_size_override("font_size", 14)
	vbox.add_child(header)
	vbox.add_child(HSeparator.new())

	# Scrollable details
	var scroll = ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(480, 260)
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	var details = VBoxContainer.new()
	details.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	# Forms
	for form in result.get("forms", []):
		var lbl = Label.new()
		lbl.text = "  ✔ Form: %s → %s" % [form.get("name", "?"), form.get("scene_path", "?")]
		lbl.add_theme_color_override("font_color", Color(0.3, 0.85, 0.3))
		details.add_child(lbl)
		var ca = form.get("control_arrays", {})
		if ca.size() > 0:
			var ca_lbl = Label.new()
			ca_lbl.text = "      Control arrays: %s" % str(ca.keys())
			ca_lbl.add_theme_color_override("font_color", Color(0.6, 0.75, 1.0))
			details.add_child(ca_lbl)
		for w in form.get("warnings", []):
			var wl = Label.new()
			wl.text = "      ⚠ " + w
			wl.add_theme_color_override("font_color", Color(1.0, 0.85, 0.3))
			wl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
			details.add_child(wl)

	# Modules
	for mod in result.get("modules", []):
		var lbl = Label.new()
		lbl.text = "  ✔ Module: %s → %s" % [mod.get("name", "?"), mod.get("path", "?")]
		lbl.add_theme_color_override("font_color", Color(0.3, 0.85, 0.3))
		details.add_child(lbl)

	# Class Modules
	for cls in result.get("classes", []):
		var lbl = Label.new()
		lbl.text = "  ✔ Class Module: %s → %s" % [cls.get("name", "?"), cls.get("path", "?")]
		lbl.add_theme_color_override("font_color", Color(0.3, 0.85, 0.3))
		details.add_child(lbl)

	# Errors
	for err in result.get("errors", []):
		var lbl = Label.new()
		lbl.text = "  ✖ " + err
		lbl.add_theme_color_override("font_color", Color(1.0, 0.3, 0.3))
		lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		details.add_child(lbl)

	# Top-level warnings
	for w in result.get("warnings", []):
		var lbl = Label.new()
		lbl.text = "  ⚠ " + w
		lbl.add_theme_color_override("font_color", Color(1.0, 0.85, 0.3))
		lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		details.add_child(lbl)

	# Manual steps note
	if success:
		details.add_child(HSeparator.new())
		var note = Label.new()
		note.text = "Note: Review generated .vg code in res://mixed/ for TODO items.\nForms saved to res://start_forms/."
		note.add_theme_color_override("font_color", Color(0.6, 0.6, 0.7))
		note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		details.add_child(note)

	scroll.add_child(details)
	vbox.add_child(scroll)

	dlg.add_child(vbox)
	dlg.connect("confirmed", dlg.queue_free)
	dlg.connect("canceled", dlg.queue_free)
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

# =============================================================================
# FORM CREATION
# =============================================================================

## Opens the New Form dialog to create a new Visual Gasic form.
## Supports multiple templates (Standard, Dialog, MDI, etc.)
func _on_new_form():
	var dlg = load("res://addons/visual_gasic/new_form_dialog.gd").new()
	get_editor_interface().get_base_control().add_child(dlg)
	
	# Use signal callbacks instead of await for stability
	dlg.confirmed.connect(func():
		var template = dlg.get_selected_template()
		dlg.queue_free()
		if not template.is_empty():
			# Use call_deferred to ensure dialog is cleaned up first
			call_deferred("_create_form_from_template", template)
	)
	
	dlg.canceled.connect(func():
		dlg.queue_free()
	)
	
	dlg.popup_centered()

## Deferred script attachment helper (called after scene is ready).
## @param scene_path: Path to the scene file
## @param script_path: Path to the .vg script file
func _attach_script_deferred(scene_path, script_path):
	var root = get_editor_interface().get_edited_scene_root()
	if root and root.scene_file_path == scene_path:
		pass # Logic to attach script handled by inspector or manual attach for now. 
		# We need a proper resource loader for bas to set it effectively.

## Creates a new form from the selected template.
## Generates both the .tscn scene file and .vg script file.
## The form uses VGFormBase for WinForms-style lifecycle events.
## @param template: Dictionary containing form configuration:
##   - size: Vector2 for form dimensions
##   - has_menu: bool to add a MenuBar
##   - controls: Array of control definitions to add
func _create_form_from_template(template: Dictionary):
	# Generate unique filename first
	var path = "res://Form1.tscn"
	var form_name = "Form1"
	var idx = 1
	while FileAccess.file_exists(path):
		idx += 1
		form_name = "Form" + str(idx)
		path = "res://" + form_name + ".tscn"
	
	# Create the .vg script file FIRST
	var vg_path = path.replace(".tscn", ".vg")
	_create_vg_form_code(vg_path, form_name, template)
	
	# Force reimport so the script is available
	get_editor_interface().get_resource_filesystem().scan()
	
	# Make a deep copy of template to avoid closure issues
	var template_copy = template.duplicate(true)
	
	# Use a Timer node instead of get_tree().create_timer() for stability in editor plugins
	var timer = Timer.new()
	timer.wait_time = 0.3
	timer.one_shot = true
	timer.timeout.connect(func():
		timer.queue_free()
		_finish_form_creation(path, form_name, vg_path, template_copy)
	)
	get_editor_interface().get_base_control().add_child(timer)
	timer.start()

## Completes form creation after filesystem scan.
## @param path: Scene file path
## @param form_name: Name of the form
## @param vg_path: Path to the .vg script file
## @param template: Template dictionary
func _finish_form_creation(path: String, form_name: String, vg_path: String, template: Dictionary):
	# Check if this is a Game UI (HUD) form — uses CanvasLayer root instead of Window
	var is_hud: bool = template.get("is_hud", false)

	var root: Node
	if is_hud:
		# Game UI mode: CanvasLayer root (rendered above game world)
		root = CanvasLayer.new()
		root.name = form_name
		root.layer = 10
		# Notify the C++ form designer
		if _form_designer and _form_designer.has_method("set_game_ui_mode"):
			_form_designer.set_game_ui_mode(true)
	else:
		# VB6 Classic: Window root
		root = Window.new()
		root.name = form_name
		root.title = form_name
		root.position = Vector2i(10,36)  # Align with canvas origin in editor
		root.size = template.get("size", Vector2(800, 600))
		if _form_designer and _form_designer.has_method("set_game_ui_mode"):
			_form_designer.set_game_ui_mode(false)
	
	# Add MenuBar FIRST if specified - so _FormBackground comes AFTER and intercepts drops
	if template.get("has_menu", false):
		var menu_bar = MenuBar.new()
		menu_bar.name = "MainMenu"
		menu_bar.anchor_left = 0.0
		menu_bar.anchor_top = 0.0
		menu_bar.anchor_right = 1.0
		menu_bar.anchor_bottom = 0.0
		menu_bar.offset_bottom = 30
		# Set mouse_filter to IGNORE in editor so MenuBar doesn't intercept drops
		# The helper script will restore STOP at runtime for normal menu interaction
		menu_bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
		# Also attach the menu bar helper script to restore mouse_filter at runtime
		var menu_helper_script = load("res://addons/visual_gasic/menu_bar_helper.gd")
		if menu_helper_script:
			menu_bar.set_script(menu_helper_script)
		
		root.add_child(menu_bar)
		menu_bar.owner = root
		
		# Add default menus
		var file_menu = PopupMenu.new()
		file_menu.name = "mnuFile"
		file_menu.add_item("New", 0)
		file_menu.add_item("Open", 1)
		file_menu.add_item("Save", 2)
		file_menu.add_separator()
		file_menu.add_item("Exit", 3)
		menu_bar.add_child(file_menu)
		file_menu.owner = root
		menu_bar.set_menu_title(0, "File")
		
		var help_menu = PopupMenu.new()
		help_menu.name = "mnuHelp"
		help_menu.add_item("About", 0)
		menu_bar.add_child(help_menu)
		help_menu.owner = root
		menu_bar.set_menu_title(1, "Help")
	
	# Add a background panel AFTER MenuBar for visual boundaries and to intercept editor drops
	var bg_panel = Panel.new()
	bg_panel.name = "_FormBackground"
	# Don't use PRESET_FULL_RECT - let the panel have its own size for editor resize
	bg_panel.size = root.size
	# Use MOUSE_FILTER_PASS so the panel receives drop data but lets clicks through
	# to sibling controls (Buttons, ComboBoxes, etc.) for selection and deletion
	bg_panel.mouse_filter = Control.MOUSE_FILTER_PASS
	# Attach the form editor helper script for drag-resize support
	var helper_script = load("res://addons/visual_gasic/form_editor_helper.gd")
	if helper_script:
		bg_panel.set_script(helper_script)
	root.add_child(bg_panel)
	bg_panel.owner = root
	
	# The form will handle its own lifecycle and window management
	# User can override Form_Load(), Form_Shown(), etc. in their .vg file
	
	# Add controls from template
	for control_data in template.get("controls", []):
		var control = null
		var ctrl_type = control_data.get("type", "Button")
		
		match ctrl_type:
			"Button":
				control = Button.new()
			"Label":
				control = Label.new()
			"TextEdit":
				control = TextEdit.new()
			"LineEdit":
				control = LineEdit.new()
			"CheckBox":
				control = CheckBox.new()
			"CheckButton":
				control = CheckButton.new()
			"ProgressBar":
				control = ProgressBar.new()
			"SpinBox":
				control = SpinBox.new()
			"HSlider":
				control = HSlider.new()
			_:
				# Default to Button for unknown types
				control = Button.new()
		
		if control:
			control.name = control_data.get("name", "Control")
			# Use 'text' property if available (works for Button, Label, LineEdit, etc.)
			if "text" in control:
				control.text = control_data.get("text", "")
			control.position = control_data.get("position", Vector2.ZERO)
			control.size = control_data.get("size", Vector2(100, 30))
			root.add_child(control)
			control.owner = root
	
	# Now attach the VG script AFTER all children are added and owners set
	# This prevents the script from interfering with owner assignment
	var vg_script = load(vg_path)
	if vg_script:
		root.set_script(vg_script)
		print("VisualGasic: Attached VG script to form: ", vg_path)
	else:
		# Fallback to GDScript base if VG script couldn't load
		var vg_form_base = load("res://addons/visual_gasic/VGFormBase.gd")
		root.set_script(vg_form_base)
		print("VisualGasic: Warning - VG script not found, using VGFormBase.gd")
	
	# Save scene
	var packed = PackedScene.new()
	packed.pack(root)
	ResourceSaver.save(packed, path)
	print("VisualGasic: Created form at ", path)
	# Set as main scene if none is configured yet — new projects need this
	# so F5 / the Run button works immediately after creation.
	if ProjectSettings.get_setting("application/run/main_scene", "") == "":
		ProjectSettings.set_setting("application/run/main_scene", path)
		ProjectSettings.save()
	
	# Open the scene
	get_editor_interface().open_scene_from_path(path)

## Creates the initial .vg script file for a new form.
## Uses template-specific code if available, otherwise generates default boilerplate.
## @param path: Output path for the .vg file
## @param form_name: Name of the form (used in comments and default text)
## @param template: Template dictionary containing optional "code" key with template-specific code
func _create_vg_form_code(path: String, form_name: String, template: Dictionary):
	var f = FileAccess.open(path, FileAccess.WRITE)
	
	# Use template-specific code if available
	var template_code = template.get("code", "")
	var code: String
	
	if not template_code.is_empty():
		# Use the template's custom code
		code = "' " + form_name + ".vg - " + template.get("name", "Form") + "\n"
		code += "' Generated from Visual Gasic template\n"
		code += "Option Explicit\n\n"
		code += template_code
	else:
		# Fallback to generic form code
		code = """' """ + form_name + """.vg - WinForms-style Form
' Extends VGFormBase which provides proper Form lifecycle
Option Explicit

' Form-level variables
Dim btnOK As Button
Dim btnCancel As Button
Dim lblTitle As Label

' InitializeComponent - Called by designer (like WinForms)
Sub InitializeComponent()
    ' Set form properties
    Me.Text = \"""" + form_name + """\"
    Me.FormBorderStyle = FormBorderStyleEnum.Sizable
    Me.StartPosition = FormStartPositionEnum.CenterScreen
    Me.size = Vector2(400, 300)
    
    ' Create a title label
    Set lblTitle = Label.new()
    lblTitle.name = "lblTitle"
    lblTitle.text = "Welcome to " + \"""" + form_name + """\"
    lblTitle.position = Vector2(100, 50)
    lblTitle.size = Vector2(200, 30)
    Me.add_child(lblTitle)
    
    ' Create OK button
    Set btnOK = Button.new()
    btnOK.name = "btnOK"
    btnOK.text = "OK"
    btnOK.position = Vector2(200, 220)
    btnOK.size = Vector2(80, 30)
    Me.add_child(btnOK)
    ' Note: Events are auto-wired! VGFormBase will automatically connect
    ' btnOK.pressed to btnOK_Click() if that method exists
    
    ' Create Cancel button
    Set btnCancel = Button.new()
    btnCancel.name = "btnCancel"
    btnCancel.text = "Cancel"
    btnCancel.position = Vector2(290, 220)
    btnCancel.size = Vector2(80, 30)
    Me.add_child(btnCancel)
    ' Events are auto-wired! No need to call .connect()
End Sub

' Form_Load - Called before form is displayed (like WinForms Load event)
Sub Form_Load()
    Print "Form loading..."
    InitializeComponent()
    ' Initialize your data, load settings, etc.
End Sub

' Form_Shown - Called after form becomes visible
Sub Form_Shown()
    Print "Form is now visible"
End Sub

' Form_Closing - Called when form is about to close (can cancel)
Sub Form_Closing(evt)
    ' evt.Cancel = True  ' Uncomment to prevent closing
    Print "Form closing"
End Sub

' Form_Closed - Called after form is closed
Sub Form_Closed()
    Print "Form closed"
End Sub

' Form_Resize - Called when form is resized
Sub Form_Resize()
    ' Reposition controls if needed
End Sub

' ====== Event Handlers ======
' These are automatically wired by VGFormBase based on naming pattern:
' ControlName_EventType (e.g. btnOK_Click, txtName_Change)

Sub btnOK_Click()
    Print "OK button clicked!"
    ' Close the form with OK result
    Me.DialogResult = DialogResultEnum.OK
    Me.Close()
End Sub

Sub btnCancel_Click()
    Print "Cancel button clicked!"
    ' Close the form with Cancel result
    Me.DialogResult = DialogResultEnum.Cancel
    Me.Close()
End Sub
"""
	f.store_string(code)
	f.close()

# =============================================================================
# VB6 LAYOUT TOGGLE
# =============================================================================

## Called when the user clicks the "Form Designer" button in the main screen bar.
## Activates VB6 mode (just like clicking 2D/3D/Script activates that screen).
## With toggle_mode=true, the button toggles its own pressed state before this fires.
func _on_form_designer_pressed():
	# Switch to our main screen tab (C++ Form Designer)
	if _form_designer:
		EditorInterface.set_main_screen_editor(_get_plugin_name())
	else:
		push_warning("VisualGasic: C++ FormDesigner not available — rebuild the editor library with 'scons target=editor platform=linux'")
		EditorInterface.set_main_screen_editor("2D")
		return
	# Also activate VB6 layout if available
	if is_instance_valid(_layout_manager):
		if not _layout_manager.is_vb6_mode():
			_layout_manager.toggle()

## Opens a .tscn form file in the C++ Form Designer.
## Called from Project Explorer or when double-clicking a .tscn in FileSystem.
func open_form_in_designer(tscn_path: String) -> void:
	if not _use_legacy_vg_ide_main_screen():
		get_editor_interface().open_scene_from_path(tscn_path)
		get_editor_interface().set_main_screen_editor("2D")
		return
	if not _form_designer:
		push_warning("VisualGasic: Form Designer not available")
		return
	# Open as a Godot scene tab FIRST so _sync_form_state_to_scene_tree()
	# can patch Godot's in-memory tree when saving.
	# Only try to open if the file actually exists — build_form creates the
	# form in memory first; the .tscn may not be on disk yet.
	if FileAccess.file_exists(tscn_path) and not tscn_path in EditorInterface.get_open_scenes():
		EditorInterface.open_scene_from_path(tscn_path)
	_form_designer.open_form(tscn_path)
	_fixup_form_size_from_tscn(tscn_path)
	get_editor_interface().set_main_screen_editor(_get_plugin_name())
	print("VisualGasic: Opened '", tscn_path, "' in ", _get_plugin_name())
	# Apply VB6 theme to the live scene tree immediately
	_apply_vb6_theme_to_scene_root()
	# Populate Properties panel with form-level properties (VB6 behaviour)
	_populate_properties_for_form()
	# Also force a scene reload so the 2D viewport picks up any C++ changes.
	get_tree().create_timer(0.3).timeout.connect(_force_godot_scene_reload.bind(tscn_path))

## Sets initial split positions for the embedded VB6 IDE layout.
## Called deferred after the layout is added to the scene tree.
func _setup_ide_split_ratios() -> void:
	if not is_instance_valid(_ide_layout):
		return
	# Main horizontal split: Toolbox panel width
	var main_split = _ide_layout.get_node_or_null("MainHSplit")
	if main_split and main_split is HSplitContainer:
		main_split.split_offset = _saved_main_split_offset
		if not main_split.dragged.is_connected(_on_main_split_dragged):
			main_split.dragged.connect(_on_main_split_dragged)
		# Canvas-Right split: right panel width
		var canvas_right = main_split.get_node_or_null("CanvasRightSplit")
		if canvas_right and canvas_right is HSplitContainer:
			canvas_right.split_offset = _saved_canvas_right_offset
			if not canvas_right.dragged.is_connected(_on_canvas_right_split_dragged):
				canvas_right.dragged.connect(_on_canvas_right_split_dragged)
	# Apply VB6 visual styling
	_apply_vb6_theme()
	_restyle_toolbox_buttons()
	_apply_designer_theme()

func _on_main_split_dragged(offset: int) -> void:
	_saved_main_split_offset = offset

func _on_canvas_right_split_dragged(offset: int) -> void:
	_saved_canvas_right_offset = offset

# =============================================================================
# VB6 IDE STYLING — Hide Godot panels, VB6 colors, panel headers
# =============================================================================

## Creates a VB6-style section header label (like "Properties - Form1")
func _create_vb6_header(title: String, closeable: bool = true) -> PanelContainer:
	var header = PanelContainer.new()
	var sb = StyleBoxFlat.new()
	sb.bg_color = _theme.get("header_background", Color(0.58, 0.58, 0.62))
	sb.border_width_top = 1
	sb.border_width_bottom = 1
	sb.border_color = _theme.get("header_border", Color(0.4, 0.4, 0.4))
	sb.content_margin_left = 4
	sb.content_margin_right = 4
	sb.content_margin_top = 2
	sb.content_margin_bottom = 2
	header.add_theme_stylebox_override("panel", sb)

	var hbox = HBoxContainer.new()
	var lbl = Label.new()
	lbl.text = title
	lbl.add_theme_font_size_override("font_size", _theme.get("header_font_size", 12))
	lbl.add_theme_color_override("font_color", _theme.get("header_text", Color(1.0, 1.0, 1.0)))
	lbl.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	hbox.add_child(lbl)

	if closeable:
		var close_btn = Button.new()
		close_btn.text = "×"
		close_btn.flat = true
		close_btn.custom_minimum_size = Vector2(18, 18)
		close_btn.add_theme_font_size_override("font_size", _theme.get("header_font_size", 12) + 2)
		close_btn.add_theme_color_override("font_color", _theme.get("header_text", Color(1.0, 1.0, 1.0)))
		hbox.add_child(close_btn)

	header.add_child(hbox)
	header.custom_minimum_size.y = 22
	return header

## Loads the theme configuration with safe fallbacks.
## Populates _theme with hardcoded defaults first, then overlays values from
## vg_form_designer_theme.gd if the file exists and parses correctly.
## This means editing the theme file can NEVER break the IDE — bad values
## or a missing file simply leave the defaults in place.
func _load_theme_config() -> void:
	# ── Hardcoded defaults (the known-good VB6 palette) ──
	_theme = {
		# Form canvas
		"form_background": Color(0.753, 0.753, 0.753),
		"grid_dots": Color(0.0, 0.0, 0.0, 0.3),
		"selection_border": Color(0.0, 0.0, 0.6),
		"selection_handle": Color(0.0, 0.0, 0.0),
		"rubber_band": Color(0.0, 0.0, 0.6, 0.3),
		"form_border": Color(0.4, 0.4, 0.4),
		# Win32 system colors
		"sys_button_face": Color(0.831, 0.816, 0.784),
		"sys_button_highlight": Color(1.0, 1.0, 1.0),
		"sys_button_shadow": Color(0.51, 0.51, 0.51),
		"sys_3d_dark_shadow": Color(0.25, 0.25, 0.25),
		"sys_3d_light": Color(0.93, 0.93, 0.89),
		"sys_window": Color(1.0, 1.0, 1.0),
		"sys_window_text": Color(0.0, 0.0, 0.0),
		"sys_active_title": Color(0.0, 0.0, 0.5),
		"sys_title_text": Color(1.0, 1.0, 1.0),
		"sys_scrollbar": Color(0.87, 0.87, 0.87),
		"sys_glyph": Color(0.0, 0.0, 0.0),
		"sys_progress_fill": Color(0.0, 0.5, 0.0),
		"design_time_outline": Color(0.0, 0.0, 0.0, 0.35),
		"nonvisual_bg": Color(0.9, 0.85, 0.72),
		"nonvisual_border": Color(0.6, 0.55, 0.45),
		"placeholder_color": Color(0.6, 0.6, 0.6),
		"mdi_background": Color(0.64, 0.64, 0.64),
		"form_handle_color": Color(0.0, 0.0, 0.0),
		"sys_inactive_title": Color(0.5, 0.5, 0.5),
		# IDE panels
		"panel_background": Color("#F0EDE8"),
		"panel_border": Color(0.72, 0.71, 0.68),
		"toolbox_btn_normal": Color("#F0EDE8"),
		"toolbox_btn_hover": Color(0.91, 0.95, 1.0),
		"toolbox_btn_pressed": Color(0.26, 0.59, 0.98),
		"toolbox_btn_hover_border": Color(0.55, 0.73, 0.95),
		"toolbox_text": Color.BLACK,
		"toolbox_text_pressed": Color.WHITE,
		"project_explorer_text": Color.BLACK,
		# Headers
		"header_background": Color(0.58, 0.58, 0.62),
		"header_border": Color(0.4, 0.4, 0.4),
		"header_text": Color(1.0, 1.0, 1.0),
		"header_font_size": 12,
		# Toolbar buttons
		"godot_button_text": Color(0.85, 0.85, 0.85),
		"godot_button_hover_text": Color(1.0, 1.0, 1.0),
		"toggle_button_text": Color(0.95, 0.82, 0.2),
		"toggle_button_hover": Color(1.0, 0.9, 0.3),
		"toggle_button_pressed": Color(1.0, 1.0, 0.5),
		# Window title
		"window_title_prefix": "Visual Gasic",
	}

	# Overlay VGThemeManager IDE-chrome values so the active theme
	# (QBasic, Godot Dark, etc.) is honoured from the very first frame.
	var td = VGThemeManager.get_current_theme()
	if td:
		_theme["panel_background"] = td.ide_panel_bg
		_theme["panel_border"] = td.ide_panel_border
		_theme["header_background"] = td.ide_header_bg
		_theme["header_border"] = td.ide_header_border
		_theme["header_text"] = td.ide_header_text
		_theme["toolbox_btn_normal"] = td.ide_panel_bg
		_theme["toolbox_btn_hover"] = td.ide_toolbox_btn_hover
		_theme["toolbox_btn_pressed"] = td.ide_toolbox_btn_pressed
		_theme["toolbox_text"] = td.ide_text_color
		_theme["toolbox_text_pressed"] = td.ide_toolbox_text_pressed
	print("VisualGasic: Theme loaded (%d values, VGThemeManager overlay: %s)" % [_theme.size(), "yes" if td else "no"])

## Builds a VB6-style light Theme resource for the entire IDE layout.
## When applied to _ide_layout, this propagates to ALL children — including
## the C++ VisualGasicToolbox (PanelContainer) that would otherwise use
## Godot's dark editor theme.
func _build_vb6_theme() -> Theme:
	var t = Theme.new()
	# Read IDE chrome colors from the active theme in VGThemeManager
	var td = VGThemeManager.get_current_theme()
	var bg: Color = td.ide_panel_bg if td else _theme.get("panel_background", Color("#F0EDE8"))
	var border: Color = td.ide_panel_border if td else _theme.get("panel_border", Color(0.72, 0.71, 0.68))
	var text_color: Color = td.ide_text_color if td else Color.BLACK
	var list_bg: Color = td.ide_list_bg if td else Color.WHITE
	var tab_sel_bg: Color = td.ide_tab_selected_bg if td else bg
	var tab_unsel_bg: Color = td.ide_tab_unselected_bg if td else Color(0.85, 0.84, 0.82)
	var tab_hover_bg: Color = td.ide_tab_hover_bg if td else Color(0.95, 0.94, 0.92)
	var btn_hover_bg: Color = td.ide_btn_hover_bg if td else Color(0.95, 0.94, 0.92)
	var btn_pressed_bg: Color = td.ide_btn_pressed_bg if td else Color(0.88, 0.87, 0.85)
	var tooltip_bg: Color = td.ide_tooltip_bg if td else Color(1.0, 1.0, 0.94)
	var tab_unsel_text: Color = text_color.lerp(bg, 0.35)

	# ── PanelContainer (fixes C++ VisualGasicToolbox dark bg) ──
	var pc_sb = StyleBoxFlat.new()
	pc_sb.bg_color = bg
	pc_sb.border_color = border
	pc_sb.set_border_width_all(1)
	pc_sb.set_content_margin_all(2)
	t.set_stylebox("panel", "PanelContainer", pc_sb)

	# ── TabContainer panel + tab bar ──
	var tc_panel = StyleBoxFlat.new()
	tc_panel.bg_color = bg
	tc_panel.set_content_margin_all(4)
	t.set_stylebox("panel", "TabContainer", tc_panel)

	var tab_sel = StyleBoxFlat.new()
	tab_sel.bg_color = tab_sel_bg
	tab_sel.border_color = border
	tab_sel.border_width_left = 1; tab_sel.border_width_top = 1
	tab_sel.border_width_right = 1; tab_sel.border_width_bottom = 0
	tab_sel.content_margin_left = 8; tab_sel.content_margin_right = 8
	tab_sel.content_margin_top = 4; tab_sel.content_margin_bottom = 4
	t.set_stylebox("tab_selected", "TabContainer", tab_sel)
	t.set_stylebox("tab_selected", "TabBar", tab_sel)

	var tab_unsel = StyleBoxFlat.new()
	tab_unsel.bg_color = tab_unsel_bg
	tab_unsel.border_color = border
	tab_unsel.set_border_width_all(1)
	tab_unsel.content_margin_left = 8; tab_unsel.content_margin_right = 8
	tab_unsel.content_margin_top = 4; tab_unsel.content_margin_bottom = 4
	t.set_stylebox("tab_unselected", "TabContainer", tab_unsel)
	t.set_stylebox("tab_unselected", "TabBar", tab_unsel)

	var tab_hover = StyleBoxFlat.new()
	tab_hover.bg_color = tab_hover_bg
	tab_hover.border_color = border
	tab_hover.border_width_left = 1; tab_hover.border_width_top = 1
	tab_hover.border_width_right = 1; tab_hover.border_width_bottom = 0
	tab_hover.content_margin_left = 8; tab_hover.content_margin_right = 8
	tab_hover.content_margin_top = 4; tab_hover.content_margin_bottom = 4
	t.set_stylebox("tab_hovered", "TabContainer", tab_hover)
	t.set_stylebox("tab_hovered", "TabBar", tab_hover)

	# Tab font colors
	t.set_color("font_selected_color", "TabContainer", text_color)
	t.set_color("font_unselected_color", "TabContainer", tab_unsel_text)
	t.set_color("font_hovered_color", "TabContainer", text_color)
	t.set_color("font_selected_color", "TabBar", text_color)
	t.set_color("font_unselected_color", "TabBar", tab_unsel_text)
	t.set_color("font_hovered_color", "TabBar", text_color)

	# ── Tree (Project Explorer, Properties Inspector) ──
	var tree_sb = StyleBoxFlat.new()
	tree_sb.bg_color = list_bg
	tree_sb.border_color = border
	tree_sb.set_border_width_all(1)
	t.set_stylebox("panel", "Tree", tree_sb)
	t.set_color("font_color", "Tree", text_color)
	t.set_color("font_selected_color", "Tree", Color.WHITE if text_color.get_luminance() < 0.5 else Color.BLACK)

	# ── ItemList ──
	var il_sb = StyleBoxFlat.new()
	il_sb.bg_color = list_bg
	il_sb.border_color = border
	il_sb.set_border_width_all(1)
	t.set_stylebox("panel", "ItemList", il_sb)
	t.set_color("font_color", "ItemList", text_color)

	# ── Label ──
	t.set_color("font_color", "Label", text_color)

	# ── LineEdit (property fields) ──
	var le_sb = StyleBoxFlat.new()
	le_sb.bg_color = list_bg
	le_sb.border_color = border
	le_sb.set_border_width_all(1)
	le_sb.content_margin_left = 4; le_sb.content_margin_right = 4
	le_sb.content_margin_top = 2; le_sb.content_margin_bottom = 2
	t.set_stylebox("normal", "LineEdit", le_sb)
	t.set_color("font_color", "LineEdit", text_color)
	t.set_color("font_placeholder_color", "LineEdit", Color(0.5, 0.5, 0.5))

	# ── Button (neutral light style — toolbox buttons override individually) ──
	var btn_sb = StyleBoxFlat.new()
	btn_sb.bg_color = bg
	btn_sb.border_color = border
	btn_sb.set_border_width_all(1)
	btn_sb.content_margin_left = 4; btn_sb.content_margin_right = 4
	btn_sb.content_margin_top = 2; btn_sb.content_margin_bottom = 2
	t.set_stylebox("normal", "Button", btn_sb)
	var btn_hov = StyleBoxFlat.new()
	btn_hov.bg_color = btn_hover_bg
	btn_hov.border_color = border
	btn_hov.set_border_width_all(1)
	btn_hov.content_margin_left = 4; btn_hov.content_margin_right = 4
	btn_hov.content_margin_top = 2; btn_hov.content_margin_bottom = 2
	t.set_stylebox("hover", "Button", btn_hov)
	var btn_prs = StyleBoxFlat.new()
	btn_prs.bg_color = btn_pressed_bg
	btn_prs.border_color = border
	btn_prs.set_border_width_all(1)
	btn_prs.content_margin_left = 4; btn_prs.content_margin_right = 4
	btn_prs.content_margin_top = 2; btn_prs.content_margin_bottom = 2
	t.set_stylebox("pressed", "Button", btn_prs)
	t.set_color("font_color", "Button", text_color)
	t.set_color("font_hover_color", "Button", text_color)
	t.set_color("font_pressed_color", "Button", text_color)
	t.set_stylebox("hover_pressed", "Button", btn_prs)
	t.set_stylebox("disabled", "Button", btn_sb)
	t.set_color("font_hover_pressed_color", "Button", text_color)
	t.set_color("font_focus_color", "Button", text_color)
	t.set_color("font_disabled_color", "Button", text_color.lerp(bg, 0.35))

	# ── OptionButton ──
	var ob_sb = StyleBoxFlat.new()
	ob_sb.bg_color = bg
	ob_sb.border_color = border
	ob_sb.set_border_width_all(1)
	ob_sb.content_margin_left = 4; ob_sb.content_margin_right = 16
	ob_sb.content_margin_top = 2; ob_sb.content_margin_bottom = 2
	t.set_stylebox("normal", "OptionButton", ob_sb)
	t.set_stylebox("hover", "OptionButton", btn_hov)
	t.set_stylebox("pressed", "OptionButton", btn_prs)
	t.set_stylebox("hover_pressed", "OptionButton", btn_prs)
	t.set_stylebox("disabled", "OptionButton", ob_sb)
	t.set_color("font_color", "OptionButton", text_color)
	t.set_color("font_hover_color", "OptionButton", text_color)
	t.set_color("font_pressed_color", "OptionButton", text_color)
	t.set_color("font_hover_pressed_color", "OptionButton", text_color)
	t.set_color("font_focus_color", "OptionButton", text_color)
	t.set_color("font_disabled_color", "OptionButton", text_color.lerp(bg, 0.35))

	# ── ScrollContainer ──
	var sc_sb = StyleBoxFlat.new()
	sc_sb.bg_color = bg
	t.set_stylebox("panel", "ScrollContainer", sc_sb)

	# ── Tooltip (classic light-yellow tooltip) ──
	var tooltip_sb = StyleBoxFlat.new()
	tooltip_sb.bg_color = tooltip_bg
	tooltip_sb.border_color = Color(0.0, 0.0, 0.0)
	tooltip_sb.set_border_width_all(1)
	tooltip_sb.set_content_margin_all(4)
	t.set_stylebox("panel", "TooltipPanel", tooltip_sb)
	t.set_color("font_color", "TooltipLabel", Color.BLACK if tooltip_bg.get_luminance() > 0.5 else Color.WHITE)

	return t

## Builds a VB6 Classic (Win98) Theme for form SCENES.
## Unlike _build_vb6_theme() which styles the IDE panels, this theme styles
## the controls that appear in the Godot 2D viewport and at runtime (F5).
## It uses the authentic Win32 system color palette from the C++ header.
func _build_vb6_scene_theme() -> Theme:
	var t = Theme.new()

	# ── Win32 system color palette (matches C++ header exactly) ──
	var btn_face     := Color(0.831, 0.816, 0.784)  # SystemButtonFace #D4D0C8
	var btn_highlight:= Color(1.0, 1.0, 1.0)        # 3D highlight
	var btn_shadow   := Color(0.51, 0.51, 0.51)     # 3D shadow
	var dark_shadow  := Color(0.25, 0.25, 0.25)     # Dark shadow edge
	var light_3d     := Color(0.93, 0.93, 0.89)     # Inner highlight
	var win_bg       := Color(1.0, 1.0, 1.0)        # Window/textbox bg
	var win_text     := Color(0.0, 0.0, 0.0)        # Text in windows
	var form_bg      := Color(0.753, 0.753, 0.753)  # Classic form gray #C0C0C0
	var scrollbar_bg := Color(0.87, 0.87, 0.87)     # Scrollbar track
	var progress_fill:= Color(0.0, 0.5, 0.0)        # Progress bar green
	var placeholder  := Color(0.6, 0.6, 0.6)        # Placeholder text
	var title_bg     := Color(0.0, 0.0, 0.5)        # Title bar blue
	var title_text   := Color(1.0, 1.0, 1.0)        # Title bar text
	var disabled_text:= Color(0.51, 0.51, 0.51)     # Disabled/grayed text

	# ── Helper: create a Win98-style raised StyleBoxFlat ──
	# Outer: dark_shadow bottom-right, btn_highlight top-left
	# Inner: btn_shadow bottom-right, light_3d top-left
	# VB6 buttons have a distinctive 2px raised-edge look
	var _make_raised = func(bg: Color) -> StyleBoxFlat:
		var sb = StyleBoxFlat.new()
		sb.bg_color = bg
		sb.border_color = btn_highlight
		sb.border_width_top = 2
		sb.border_width_left = 2
		sb.border_color = btn_shadow  # Godot uses one border_color, approximate with shadow
		sb.border_width_bottom = 2
		sb.border_width_right = 2
		# Approximate the 3D look: top/left = highlight, bottom/right = shadow
		# Godot 4 doesn't support per-edge colors, so we use a compromise
		sb.border_color = Color(0.6, 0.6, 0.6)  # Mid-gray border
		sb.content_margin_left = 4
		sb.content_margin_right = 4
		sb.content_margin_top = 2
		sb.content_margin_bottom = 2
		return sb

	var _make_sunken = func(bg: Color) -> StyleBoxFlat:
		var sb = StyleBoxFlat.new()
		sb.bg_color = bg
		sb.border_color = btn_shadow
		sb.border_width_top = 2
		sb.border_width_left = 2
		sb.border_width_bottom = 2
		sb.border_width_right = 2
		sb.content_margin_left = 4
		sb.content_margin_right = 4
		sb.content_margin_top = 2
		sb.content_margin_bottom = 2
		return sb

	# ── Window ──
	var win_sb = StyleBoxFlat.new()
	win_sb.bg_color = form_bg
	win_sb.set_content_margin_all(0)
	t.set_stylebox("embedded_border", "Window", win_sb)
	t.set_stylebox("embedded_unfocused_border", "Window", win_sb)

	# ── Panel / PanelContainer — form background ──
	var panel_sb = StyleBoxFlat.new()
	panel_sb.bg_color = form_bg
	panel_sb.set_content_margin_all(0)
	t.set_stylebox("panel", "Panel", panel_sb)
	var pc_sb = StyleBoxFlat.new()
	pc_sb.bg_color = form_bg
	pc_sb.set_content_margin_all(0)
	t.set_stylebox("panel", "PanelContainer", pc_sb)

	# ── Button ──
	var btn_normal = _make_raised.call(btn_face)
	t.set_stylebox("normal", "Button", btn_normal)

	var btn_hover = _make_raised.call(Color(0.87, 0.855, 0.824))  # Slightly lighter
	t.set_stylebox("hover", "Button", btn_hover)

	var btn_pressed = StyleBoxFlat.new()
	btn_pressed.bg_color = btn_face
	btn_pressed.border_color = dark_shadow
	btn_pressed.set_border_width_all(2)
	btn_pressed.content_margin_left = 5  # Shift text down-right on press
	btn_pressed.content_margin_right = 3
	btn_pressed.content_margin_top = 3
	btn_pressed.content_margin_bottom = 1
	t.set_stylebox("pressed", "Button", btn_pressed)

	var btn_disabled = _make_raised.call(btn_face)
	t.set_stylebox("disabled", "Button", btn_disabled)

	var btn_focus = StyleBoxFlat.new()
	btn_focus.bg_color = btn_face
	btn_focus.border_color = Color(0.0, 0.0, 0.0)
	btn_focus.set_border_width_all(1)
	btn_focus.content_margin_left = 4
	btn_focus.content_margin_right = 4
	btn_focus.content_margin_top = 2
	btn_focus.content_margin_bottom = 2
	t.set_stylebox("focus", "Button", btn_focus)

	t.set_color("font_color",          "Button", win_text)
	t.set_color("font_hover_color",    "Button", win_text)
	t.set_color("font_pressed_color",  "Button", win_text)
	t.set_color("font_disabled_color", "Button", disabled_text)
	t.set_color("font_focus_color",    "Button", win_text)

	# ── LineEdit ──
	var le_normal = _make_sunken.call(win_bg)
	t.set_stylebox("normal", "LineEdit", le_normal)

	var le_focus = _make_sunken.call(win_bg)
	le_focus.border_color = Color(0.0, 0.0, 0.0)
	t.set_stylebox("focus", "LineEdit", le_focus)

	var le_read_only = _make_sunken.call(btn_face)
	t.set_stylebox("read_only", "LineEdit", le_read_only)

	t.set_color("font_color",             "LineEdit", win_text)
	t.set_color("font_selected_color",    "LineEdit", title_text)
	t.set_color("font_uneditable_color",  "LineEdit", disabled_text)
	t.set_color("font_placeholder_color", "LineEdit", placeholder)
	t.set_color("selection_color",        "LineEdit", title_bg)
	t.set_color("caret_color",            "LineEdit", win_text)

	# ── TextEdit ──
	var te_normal = _make_sunken.call(win_bg)
	t.set_stylebox("normal", "TextEdit", te_normal)

	var te_focus = _make_sunken.call(win_bg)
	te_focus.border_color = Color(0.0, 0.0, 0.0)
	t.set_stylebox("focus", "TextEdit", te_focus)

	var te_read_only = _make_sunken.call(btn_face)
	t.set_stylebox("read_only", "TextEdit", te_read_only)

	t.set_color("font_color",             "TextEdit", win_text)
	t.set_color("font_selected_color",    "TextEdit", title_text)
	t.set_color("font_readonly_color",    "TextEdit", disabled_text)
	t.set_color("font_placeholder_color", "TextEdit", placeholder)
	t.set_color("selection_color",        "TextEdit", title_bg)
	t.set_color("caret_color",            "TextEdit", win_text)

	# ── Label ──
	t.set_color("font_color",        "Label", win_text)
	t.set_color("font_shadow_color", "Label", Color(0, 0, 0, 0))  # No shadow

	# ── CheckBox ──
	var cb_normal = StyleBoxFlat.new()
	cb_normal.bg_color = Color(0, 0, 0, 0)  # Transparent — label background
	cb_normal.set_content_margin_all(2)
	t.set_stylebox("normal",  "CheckBox", cb_normal)
	t.set_stylebox("hover",   "CheckBox", cb_normal)
	t.set_stylebox("pressed", "CheckBox", cb_normal)
	t.set_color("font_color",         "CheckBox", win_text)
	t.set_color("font_hover_color",   "CheckBox", win_text)
	t.set_color("font_pressed_color", "CheckBox", win_text)

	# ── CheckButton (toggle switch style → VB6 check appearance) ──
	t.set_stylebox("normal",  "CheckButton", cb_normal)
	t.set_stylebox("hover",   "CheckButton", cb_normal)
	t.set_stylebox("pressed", "CheckButton", cb_normal)
	t.set_color("font_color",         "CheckButton", win_text)
	t.set_color("font_hover_color",   "CheckButton", win_text)
	t.set_color("font_pressed_color", "CheckButton", win_text)

	# ── OptionButton (ComboBox) ──
	var ob_normal = _make_raised.call(btn_face)
	ob_normal.content_margin_right = 20  # Room for dropdown arrow
	t.set_stylebox("normal",   "OptionButton", ob_normal)
	t.set_stylebox("hover",    "OptionButton", ob_normal)
	t.set_stylebox("pressed",  "OptionButton", ob_normal)
	t.set_stylebox("disabled", "OptionButton", ob_normal)
	t.set_color("font_color",         "OptionButton", win_text)
	t.set_color("font_hover_color",   "OptionButton", win_text)
	t.set_color("font_pressed_color", "OptionButton", win_text)

	# ── ItemList (ListBox) ──
	var il_sb = _make_sunken.call(win_bg)
	t.set_stylebox("panel", "ItemList", il_sb)
	t.set_color("font_color",                  "ItemList", win_text)
	t.set_color("font_selected_color",         "ItemList", title_text)
	t.set_color("font_hovered_color",          "ItemList", win_text)
	t.set_color("font_hovered_selected_color", "ItemList", title_text)

	var il_sel = StyleBoxFlat.new()
	il_sel.bg_color = title_bg
	il_sel.set_content_margin_all(2)
	t.set_stylebox("selected",               "ItemList", il_sel)
	t.set_stylebox("selected_focus",         "ItemList", il_sel)
	t.set_stylebox("hovered",                "ItemList", StyleBoxEmpty.new())
	t.set_stylebox("hovered_selected",       "ItemList", il_sel)
	t.set_stylebox("hovered_selected_focus", "ItemList", il_sel)

	# ── Tree (TreeView) ──
	var tree_sb = _make_sunken.call(win_bg)
	t.set_stylebox("panel", "Tree", tree_sb)
	t.set_color("font_color",          "Tree", win_text)
	t.set_color("font_selected_color", "Tree", title_text)

	var tree_sel = StyleBoxFlat.new()
	tree_sel.bg_color = title_bg
	tree_sel.set_content_margin_all(2)
	t.set_stylebox("selected",       "Tree", tree_sel)
	t.set_stylebox("selected_focus", "Tree", tree_sel)

	# ── TabContainer ──
	var tc_panel = StyleBoxFlat.new()
	tc_panel.bg_color = btn_face
	tc_panel.border_color = btn_shadow
	tc_panel.set_border_width_all(1)
	tc_panel.set_content_margin_all(4)
	t.set_stylebox("panel", "TabContainer", tc_panel)

	var tab_sel = StyleBoxFlat.new()
	tab_sel.bg_color = btn_face
	tab_sel.border_color = btn_shadow
	tab_sel.border_width_left = 1; tab_sel.border_width_top = 1
	tab_sel.border_width_right = 1; tab_sel.border_width_bottom = 0
	tab_sel.content_margin_left = 8; tab_sel.content_margin_right = 8
	tab_sel.content_margin_top = 4; tab_sel.content_margin_bottom = 4
	t.set_stylebox("tab_selected",   "TabContainer", tab_sel)
	t.set_stylebox("tab_selected",   "TabBar",       tab_sel)

	var tab_unsel = StyleBoxFlat.new()
	tab_unsel.bg_color = Color(0.75, 0.74, 0.72)  # Slightly darker than face
	tab_unsel.border_color = btn_shadow
	tab_unsel.set_border_width_all(1)
	tab_unsel.content_margin_left = 8; tab_unsel.content_margin_right = 8
	tab_unsel.content_margin_top = 4; tab_unsel.content_margin_bottom = 4
	t.set_stylebox("tab_unselected", "TabContainer", tab_unsel)
	t.set_stylebox("tab_unselected", "TabBar",       tab_unsel)

	t.set_color("font_selected_color",   "TabContainer", win_text)
	t.set_color("font_unselected_color", "TabContainer", disabled_text)
	t.set_color("font_selected_color",   "TabBar",       win_text)
	t.set_color("font_unselected_color", "TabBar",       disabled_text)

	# ── ProgressBar ──
	var pb_bg = _make_sunken.call(btn_face)
	t.set_stylebox("background", "ProgressBar", pb_bg)

	var pb_fill = StyleBoxFlat.new()
	pb_fill.bg_color = progress_fill
	pb_fill.set_content_margin_all(0)
	t.set_stylebox("fill", "ProgressBar", pb_fill)

	# ── HScrollBar / VScrollBar ──
	# Make the grabber dark so it is clearly visible against both the light
	# IDE panels and the code editor's cream background.  The default Win98
	# btn_face (0.83) is almost invisible against scrollbar_bg (0.87).
	for sb_type in ["HScrollBar", "VScrollBar"]:
		var scroll_sb = StyleBoxFlat.new()
		scroll_sb.bg_color = scrollbar_bg
		scroll_sb.set_content_margin_all(0)
		t.set_stylebox("scroll", sb_type, scroll_sb)

		var grabber_sb = StyleBoxFlat.new()
		grabber_sb.bg_color = Color(0.45, 0.44, 0.42)   # dark gray grabber
		grabber_sb.border_color = Color(0.30, 0.30, 0.28)
		grabber_sb.set_border_width_all(1)
		grabber_sb.set_corner_radius_all(2)
		grabber_sb.content_margin_left = 2
		grabber_sb.content_margin_right = 2
		grabber_sb.content_margin_top = 2
		grabber_sb.content_margin_bottom = 2
		t.set_stylebox("grabber", sb_type, grabber_sb)

		var grabber_hl_sb = StyleBoxFlat.new()
		grabber_hl_sb.bg_color = Color(0.35, 0.34, 0.32)  # darker on hover
		grabber_hl_sb.border_color = Color(0.20, 0.20, 0.18)
		grabber_hl_sb.set_border_width_all(1)
		grabber_hl_sb.set_corner_radius_all(2)
		grabber_hl_sb.content_margin_left = 2
		grabber_hl_sb.content_margin_right = 2
		grabber_hl_sb.content_margin_top = 2
		grabber_hl_sb.content_margin_bottom = 2
		t.set_stylebox("grabber_highlight", sb_type, grabber_hl_sb)

		var grabber_pr_sb = StyleBoxFlat.new()
		grabber_pr_sb.bg_color = Color(0.25, 0.24, 0.22)  # near-black pressed
		grabber_pr_sb.border_color = Color(0.12, 0.12, 0.10)
		grabber_pr_sb.set_border_width_all(1)
		grabber_pr_sb.set_corner_radius_all(2)
		grabber_pr_sb.content_margin_left = 2
		grabber_pr_sb.content_margin_right = 2
		grabber_pr_sb.content_margin_top = 2
		grabber_pr_sb.content_margin_bottom = 2
		t.set_stylebox("grabber_pressed", sb_type, grabber_pr_sb)

	# Make scrollbars wider so the grabber is easy to click
	t.set_constant("minimum_grab_thickness", "VScrollBar", 12)
	t.set_constant("minimum_grab_thickness", "HScrollBar", 12)

	# ── HSlider / VSlider ──
	for sl_type in ["HSlider", "VSlider"]:
		var slider_sb = StyleBoxFlat.new()
		slider_sb.bg_color = scrollbar_bg
		slider_sb.border_color = btn_shadow
		slider_sb.set_border_width_all(1)
		slider_sb.set_content_margin_all(0)
		t.set_stylebox("slider", sl_type, slider_sb)

		var sl_grabber = _make_raised.call(btn_face)
		t.set_stylebox("grabber_area",            sl_type, sl_grabber)
		t.set_stylebox("grabber_area_highlight",  sl_type, sl_grabber)

	# ── HSeparator / VSeparator ──
	# VB6 separators: etched line (dark on top/left, highlight on bottom/right)
	var hsep_sb = StyleBoxFlat.new()
	hsep_sb.bg_color = Color(0, 0, 0, 0)  # Transparent background
	hsep_sb.border_color = btn_shadow
	hsep_sb.border_width_top = 1
	hsep_sb.border_width_bottom = 0
	hsep_sb.border_width_left = 0
	hsep_sb.border_width_right = 0
	hsep_sb.set_content_margin_all(0)
	hsep_sb.content_margin_top = 2
	hsep_sb.content_margin_bottom = 2
	t.set_stylebox("separator", "HSeparator", hsep_sb)
	t.set_constant("separation", "HSeparator", 4)

	var vsep_sb = StyleBoxFlat.new()
	vsep_sb.bg_color = Color(0, 0, 0, 0)
	vsep_sb.border_color = btn_shadow
	vsep_sb.border_width_left = 1
	vsep_sb.border_width_right = 0
	vsep_sb.border_width_top = 0
	vsep_sb.border_width_bottom = 0
	vsep_sb.set_content_margin_all(0)
	vsep_sb.content_margin_left = 2
	vsep_sb.content_margin_right = 2
	t.set_stylebox("separator", "VSeparator", vsep_sb)
	t.set_constant("separation", "VSeparator", 4)

	# ── MenuBar ──
	var menu_sb = StyleBoxFlat.new()
	menu_sb.bg_color = btn_face
	menu_sb.set_content_margin_all(2)
	t.set_stylebox("normal",  "MenuBar", menu_sb)
	t.set_stylebox("hover",   "MenuBar", menu_sb)
	t.set_stylebox("pressed", "MenuBar", menu_sb)
	t.set_color("font_color",         "MenuBar", win_text)
	t.set_color("font_hover_color",   "MenuBar", win_text)
	t.set_color("font_pressed_color", "MenuBar", win_text)

	# ── PopupMenu ──
	var popup_sb = StyleBoxFlat.new()
	popup_sb.bg_color = btn_face
	popup_sb.border_color = btn_shadow
	popup_sb.set_border_width_all(1)
	popup_sb.set_content_margin_all(2)
	t.set_stylebox("panel",  "PopupMenu", popup_sb)
	t.set_stylebox("hover",  "PopupMenu", StyleBoxFlat.new())
	t.get_stylebox("hover", "PopupMenu").bg_color = title_bg
	t.get_stylebox("hover", "PopupMenu").set_content_margin_all(2)
	t.set_color("font_color",       "PopupMenu", win_text)
	t.set_color("font_hover_color", "PopupMenu", title_text)

	# ── RichTextLabel ──
	var rtl_sb = _make_sunken.call(win_bg)
	t.set_stylebox("normal", "RichTextLabel", rtl_sb)
	t.set_color("default_color",    "RichTextLabel", win_text)
	t.set_color("font_selected_color","RichTextLabel", title_text)
	t.set_color("selection_color",  "RichTextLabel", title_bg)

	# ── SpinBox (uses LineEdit internally) ──
	# SpinBox inherits LineEdit styles, but also needs its own
	t.set_color("font_color", "SpinBox", win_text)

	# ── Tooltip ──
	var tooltip_sb = StyleBoxFlat.new()
	tooltip_sb.bg_color = Color(1.0, 1.0, 0.94)  # Light-yellow
	tooltip_sb.border_color = Color(0.0, 0.0, 0.0)
	tooltip_sb.set_border_width_all(1)
	tooltip_sb.set_content_margin_all(4)
	t.set_stylebox("panel", "TooltipPanel", tooltip_sb)
	t.set_color("font_color", "TooltipLabel", win_text)

	return t

## Builds a VB6-style Theme for popup dialogs created inline (AcceptDialog, etc.).
## This is the same palette used by components_dialog.gd, menu_editor.gd, etc.
func _build_vb6_dialog_theme() -> Theme:
	var t = Theme.new()
	var panel_bg     := Color(0.941, 0.929, 0.910)   # #F0EDE8 cream
	var panel_border := Color(0.72, 0.71, 0.68)
	var header_bg    := Color(0.58, 0.58, 0.62)
	var header_border:= Color(0.4, 0.4, 0.4)
	var text_color   := Color(0.0, 0.0, 0.0)
	var list_bg      := Color(1.0, 1.0, 1.0)
	var btn_hover    := Color(0.95, 0.94, 0.92)
	var btn_pressed  := Color(0.88, 0.87, 0.85)
	var active_title := Color(0.0, 0.0, 0.5)

	# ── Window chrome ──
	var win_sb = StyleBoxFlat.new()
	win_sb.bg_color = header_bg
	win_sb.border_color = header_border
	win_sb.set_border_width_all(2)
	win_sb.set_content_margin_all(4)
	t.set_stylebox("embedded_border", "Window", win_sb)
	var win_unfocus = win_sb.duplicate()
	win_unfocus.bg_color = Color(0.50, 0.50, 0.50)
	t.set_stylebox("embedded_unfocused_border", "Window", win_unfocus)
	t.set_color("title_color", "Window", Color.WHITE)
	t.set_color("title_outline_modulate", "Window", Color.TRANSPARENT)

	# ── AcceptDialog panel ──
	var dlg_sb = StyleBoxFlat.new()
	dlg_sb.bg_color = panel_bg
	dlg_sb.border_color = panel_border
	dlg_sb.set_border_width_all(1)
	dlg_sb.set_content_margin_all(10)
	t.set_stylebox("panel", "AcceptDialog", dlg_sb)

	# ── Label ──
	t.set_color("font_color", "Label", text_color)

	# ── LineEdit ──
	var le_sb = StyleBoxFlat.new()
	le_sb.bg_color = list_bg
	le_sb.border_color = panel_border
	le_sb.set_border_width_all(1)
	le_sb.set_content_margin_all(4)
	t.set_stylebox("normal", "LineEdit", le_sb)
	t.set_stylebox("focus", "LineEdit", le_sb.duplicate())
	t.set_color("font_color", "LineEdit", text_color)
	t.set_color("font_placeholder_color", "LineEdit", Color(0.5, 0.5, 0.5))

	# ── OptionButton ──
	var ob_sb = StyleBoxFlat.new()
	ob_sb.bg_color = panel_bg
	ob_sb.border_color = panel_border
	ob_sb.set_border_width_all(1)
	ob_sb.content_margin_left = 6; ob_sb.content_margin_right = 6
	ob_sb.content_margin_top = 3; ob_sb.content_margin_bottom = 3
	t.set_stylebox("normal", "OptionButton", ob_sb)
	var ob_hov = ob_sb.duplicate()
	ob_hov.bg_color = btn_hover
	t.set_stylebox("hover", "OptionButton", ob_hov)
	var ob_pre = ob_sb.duplicate()
	ob_pre.bg_color = btn_pressed
	t.set_stylebox("pressed", "OptionButton", ob_pre)
	t.set_color("font_color", "OptionButton", text_color)
	t.set_color("font_hover_color", "OptionButton", text_color)
	t.set_color("font_pressed_color", "OptionButton", text_color)

	# ── PopupMenu (OptionButton dropdown) ──
	var pm_sb = StyleBoxFlat.new()
	pm_sb.bg_color = list_bg
	pm_sb.border_color = panel_border
	pm_sb.set_border_width_all(1)
	pm_sb.set_content_margin_all(4)
	t.set_stylebox("panel", "PopupMenu", pm_sb)
	t.set_color("font_color", "PopupMenu", text_color)
	t.set_color("font_hover_color", "PopupMenu", Color.WHITE)
	var pm_hov = StyleBoxFlat.new()
	pm_hov.bg_color = active_title
	t.set_stylebox("hover", "PopupMenu", pm_hov)

	# ── Button ──
	var btn_sb = StyleBoxFlat.new()
	btn_sb.bg_color = panel_bg
	btn_sb.border_color = panel_border
	btn_sb.set_border_width_all(1)
	btn_sb.content_margin_left = 8; btn_sb.content_margin_right = 8
	btn_sb.content_margin_top = 3; btn_sb.content_margin_bottom = 3
	t.set_stylebox("normal", "Button", btn_sb)
	var bh = btn_sb.duplicate()
	bh.bg_color = btn_hover
	t.set_stylebox("hover", "Button", bh)
	var bp = btn_sb.duplicate()
	bp.bg_color = btn_pressed
	t.set_stylebox("pressed", "Button", bp)
	t.set_color("font_color", "Button", text_color)
	t.set_color("font_hover_color", "Button", text_color)
	t.set_color("font_pressed_color", "Button", text_color)

	# ── HSeparator ──
	var sep_sb = StyleBoxFlat.new()
	sep_sb.bg_color = panel_border
	sep_sb.content_margin_top = 4; sep_sb.content_margin_bottom = 4
	t.set_stylebox("separator", "HSeparator", sep_sb)

	return t

## Applies the VB6 Classic Theme to the currently edited scene root.
## This modifies the LIVE in-memory scene tree so Godot's editor preview
## (2D viewport) and runtime (F5) both show the VB6 look.
## Because this sets scene_root.theme directly, Godot's own scene serializer
## will persist it into the .tscn automatically — no disk patching needed.
func _apply_vb6_theme_to_scene_root() -> void:
	var scene_root = EditorInterface.get_edited_scene_root()
	if not scene_root:
		return
	# Only apply to VG forms: root is a Window with a _FormBackground child
	if not (scene_root is Window and scene_root.has_node("_FormBackground")):
		return
	# Avoid re-building if the theme is already applied (check for a marker)
	if scene_root.has_meta("_vb6_scene_theme_applied"):
		return
	scene_root.theme = _build_vb6_scene_theme()
	scene_root.set_meta("_vb6_scene_theme_applied", true)
	print("[VG-THEME] Applied VB6 Classic Theme to scene root: ", scene_root.name)

## Force-applies VB6 theme, ignoring the "already applied" marker.
## Use this after a scene reload (which destroys the old scene root).
func _force_apply_vb6_theme_to_scene_root() -> void:
	var scene_root = EditorInterface.get_edited_scene_root()
	if not scene_root:
		return
	if not (scene_root is Window and scene_root.has_node("_FormBackground")):
		return
	scene_root.theme = _build_vb6_scene_theme()
	scene_root.set_meta("_vb6_scene_theme_applied", true)
	print("[VG-THEME] Force-applied VB6 Classic Theme to scene root: ", scene_root.name)

## Applies VB6 SystemButtonFace gray theme to the embedded IDE panels.
func _apply_vb6_theme() -> void:
	if not is_instance_valid(_ide_layout):
		return

	# Re-apply comprehensive light Theme (belt-and-suspenders with inline apply)
	_ide_layout.theme = _build_vb6_theme()

	var panel_bg = _theme.get("panel_background", Color("#F0EDE8"))
	var panel_border = _theme.get("panel_border", Color(0.72, 0.71, 0.68))

	# Style the left Toolbox panel
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel and toolbox_panel is PanelContainer:
		var sb = StyleBoxFlat.new()
		sb.bg_color = panel_bg
		sb.border_width_top = 1; sb.border_width_left = 1
		sb.border_width_bottom = 1; sb.border_width_right = 1
		sb.border_color = panel_border
		sb.content_margin_left = 2; sb.content_margin_right = 2
		sb.content_margin_top = 2; sb.content_margin_bottom = 2
		toolbox_panel.add_theme_stylebox_override("panel", sb)

		# Add VB6 header above toolbox content
		var header = _create_vb6_header("Toolbox", false)
		if is_instance_valid(toolbox) and toolbox.get_parent() == toolbox_panel:
			toolbox_panel.remove_child(toolbox)
			var wrapper = VBoxContainer.new()
			wrapper.name = "ToolboxWrapper"
			wrapper.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			wrapper.size_flags_vertical = Control.SIZE_EXPAND_FILL
			wrapper.add_child(header)
			toolbox.size_flags_vertical = Control.SIZE_EXPAND_FILL
			wrapper.add_child(toolbox)
			toolbox_panel.add_child(wrapper)

	# Style the right panel area with headers
	var right_area = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_area:
		# Wrap Project Explorer with header
		if is_instance_valid(_project_explorer) and _project_explorer.get_parent() == right_area:
			var proj_name = ProjectSettings.get_setting("application/config/name", "Project")
			var pe_header = _create_vb6_header("Project - " + proj_name)
			var pe_wrapper = VBoxContainer.new()
			pe_wrapper.name = "ProjectExplorerWrapper"
			pe_wrapper.size_flags_vertical = Control.SIZE_EXPAND_FILL
			right_area.remove_child(_project_explorer)
			pe_wrapper.add_child(pe_header)
			_project_explorer.size_flags_vertical = Control.SIZE_EXPAND_FILL
			pe_wrapper.add_child(_project_explorer)
			# Add background — matches toolbox panel
			var pe_panel = PanelContainer.new()
			var pe_sb = StyleBoxFlat.new()
			pe_sb.bg_color = panel_bg
			pe_sb.border_width_top = 1; pe_sb.border_width_left = 1
			pe_sb.border_width_bottom = 1; pe_sb.border_width_right = 1
			pe_sb.border_color = panel_border
			pe_panel.add_theme_stylebox_override("panel", pe_sb)
			pe_panel.size_flags_vertical = Control.SIZE_EXPAND_FILL
			pe_panel.add_child(pe_wrapper)
			right_area.add_child(pe_panel)
			right_area.move_child(pe_panel, 0)

		# Wrap Properties Inspector with header
		if is_instance_valid(_properties_inspector) and _properties_inspector.get_parent() == right_area:
			var pi_header = _create_vb6_header("Properties")
			var pi_wrapper = VBoxContainer.new()
			pi_wrapper.name = "PropertiesWrapper"
			pi_wrapper.size_flags_vertical = Control.SIZE_EXPAND_FILL
			right_area.remove_child(_properties_inspector)
			pi_wrapper.add_child(pi_header)
			_properties_inspector.size_flags_vertical = Control.SIZE_EXPAND_FILL
			pi_wrapper.add_child(_properties_inspector)
			# Add background — matches toolbox panel
			var pi_panel = PanelContainer.new()
			var pi_sb = StyleBoxFlat.new()
			pi_sb.bg_color = panel_bg
			pi_sb.border_width_top = 1; pi_sb.border_width_left = 1
			pi_sb.border_width_bottom = 1; pi_sb.border_width_right = 1
			pi_sb.border_color = panel_border
			pi_panel.add_theme_stylebox_override("panel", pi_sb)
			pi_panel.size_flags_vertical = Control.SIZE_EXPAND_FILL
			pi_panel.add_child(pi_wrapper)
			right_area.add_child(pi_panel)

	print("VisualGasic: VB6 theme applied to IDE panels")

## Applies theme colors to the C++ Form Designer canvas.
## Reads from the cached _theme dict (safe fallback to C++ built-in defaults).
func _apply_designer_theme() -> void:
	if not is_instance_valid(_form_designer):
		return
	# Build the designer color dict from _theme — only include keys the C++ side expects
	var designer_keys := [
		"form_background", "grid_dots", "selection_border", "selection_handle",
		"rubber_band", "form_border", "sys_button_face", "sys_button_highlight",
		"sys_button_shadow", "sys_3d_dark_shadow", "sys_3d_light", "sys_window",
		"sys_window_text", "sys_active_title", "sys_title_text", "sys_scrollbar",
		"sys_glyph", "sys_progress_fill", "design_time_outline", "nonvisual_bg",
		"nonvisual_border", "placeholder_color", "mdi_background",
		"form_handle_color", "sys_inactive_title",
	]
	var colors := {}
	for key in designer_keys:
		if _theme.has(key):
			colors[key] = _theme[key]
	if colors.size() > 0:
		_form_designer.set_theme_colors(colors)
		print("VisualGasic: Designer theme applied (%d colors)" % colors.size())

## Restyles the C++ Toolbox buttons to TwinBasic-style list layout.
## Single-column list: [icon] [label text] on white background.
## Icons show their true SVG colors (no Godot editor green tint).
func _toolbox_grid_is_godot_native(grid: GridContainer) -> bool:
	var n: Node = grid
	while n:
		if n.name == "Godot 2D" or n.name == "Godot 3D":
			return true
		n = n.get_parent()
	return false

func _foreach_toolbox_grid(root: Node, fn: Callable) -> void:
	if root is GridContainer:
		fn.call(root)
		return
	if root is ScrollContainer:
		for child in root.get_children():
			_foreach_toolbox_grid(child, fn)
		return
	if root is TabContainer:
		for i in range(root.get_tab_count()):
			_foreach_toolbox_grid(root.get_tab_control(i), fn)
		return
	for child in root.get_children():
		_foreach_toolbox_grid(child, fn)

func _style_toolbox_tab_panels(node: Node, panel_bg: Color) -> void:
	if node is TabContainer:
		var tab_panel_sb := StyleBoxFlat.new()
		tab_panel_sb.bg_color = panel_bg
		tab_panel_sb.content_margin_left = 2
		tab_panel_sb.content_margin_right = 2
		tab_panel_sb.content_margin_top = 2
		tab_panel_sb.content_margin_bottom = 2
		node.add_theme_stylebox_override("panel", tab_panel_sb)
	for child in node.get_children():
		_style_toolbox_tab_panels(child, panel_bg)

func _apply_toolbox_button_icon(btn: Button, tool_name: String, vb6_icons: Dictionary, icon_key_map: Dictionary) -> void:
	var icon_key: String = icon_key_map.get(tool_name, tool_name)
	if vb6_icons.has(icon_key):
		btn.icon = vb6_icons[icon_key]
		return
	if btn.has_method("get_create_class"):
		var cls: String = btn.get_create_class()
		if not cls.is_empty():
			var base = get_editor_interface().get_base_control()
			if base:
				var ed_icon: Texture2D = base.get_theme_icon(cls, "EditorIcons")
				if ed_icon:
					btn.icon = ed_icon
					return
	if vb6_icons.has("_CustomControl"):
		btn.icon = vb6_icons["_CustomControl"]

func _style_single_toolbox_button(
	btn: Button,
	display_names: Dictionary,
	tool_tips: Dictionary,
	vb6_icons: Dictionary,
	icon_key_map: Dictionary,
	comp_descriptions: Dictionary
) -> void:
	var tool_name: String = btn.name
	btn.text = display_names.get(tool_name, tool_name)
	if comp_descriptions.has(tool_name):
		btn.tooltip_text = comp_descriptions[tool_name]
	elif tool_tips.has(tool_name):
		btn.tooltip_text = tool_tips[tool_name]
	elif btn.has_method("get_create_class") and not btn.get_create_class().is_empty():
		btn.tooltip_text = "%s (%s)" % [tool_name, btn.get_create_class()]
	else:
		btn.tooltip_text = tool_name
	btn.custom_minimum_size = Vector2(0, 26)
	btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	btn.icon_alignment = HORIZONTAL_ALIGNMENT_LEFT
	btn.alignment = HORIZONTAL_ALIGNMENT_LEFT
	btn.expand_icon = false
	var white := Color(1, 1, 1, 1)
	var btn_bg: Color = _theme.get("toolbox_btn_normal", Color("#F0EDE8"))
	var hover_bg: Color = _theme.get("toolbox_btn_hover", Color(0.91, 0.95, 1.0))
	var pressed_bg: Color = _theme.get("toolbox_btn_pressed", Color(0.26, 0.59, 0.98))
	btn.add_theme_color_override("icon_normal_color", white)
	btn.add_theme_color_override("icon_hover_color", white)
	btn.add_theme_color_override("icon_pressed_color", white)
	btn.add_theme_color_override("icon_focus_color", white)
	btn.add_theme_color_override("icon_disabled_color", white)
	btn.add_theme_color_override("font_color", _theme.get("toolbox_text", Color.BLACK))
	btn.add_theme_color_override("font_hover_color", _theme.get("toolbox_text", Color.BLACK))
	btn.add_theme_color_override("font_pressed_color", _theme.get("toolbox_text_pressed", Color.WHITE))
	btn.add_theme_color_override("font_focus_color", _theme.get("toolbox_text", Color.BLACK))
	var normal_sb := StyleBoxFlat.new()
	normal_sb.bg_color = btn_bg
	normal_sb.content_margin_left = 6
	normal_sb.content_margin_right = 4
	normal_sb.content_margin_top = 2
	normal_sb.content_margin_bottom = 2
	btn.add_theme_stylebox_override("normal", normal_sb)
	var hover_sb := StyleBoxFlat.new()
	hover_sb.bg_color = hover_bg
	hover_sb.set_border_width_all(1)
	hover_sb.border_color = _theme.get("toolbox_btn_hover_border", Color(0.55, 0.73, 0.95))
	hover_sb.content_margin_left = 5
	hover_sb.content_margin_right = 3
	hover_sb.content_margin_top = 1
	hover_sb.content_margin_bottom = 1
	btn.add_theme_stylebox_override("hover", hover_sb)
	var pressed_sb := StyleBoxFlat.new()
	pressed_sb.bg_color = pressed_bg
	pressed_sb.content_margin_left = 6
	pressed_sb.content_margin_right = 4
	pressed_sb.content_margin_top = 2
	pressed_sb.content_margin_bottom = 2
	btn.add_theme_stylebox_override("pressed", pressed_sb)
	_apply_toolbox_button_icon(btn, tool_name, vb6_icons, icon_key_map)
	if btn.has_method("set_icon_name"):
		btn.set_icon_name("")

func _style_toolbox_grid_buttons(
	grid: GridContainer,
	display_names: Dictionary,
	tool_tips: Dictionary,
	vb6_icons: Dictionary,
	icon_key_map: Dictionary,
	comp_descriptions: Dictionary
) -> void:
	grid.set_columns(1 if _toolbox_grid_is_godot_native(grid) else 2)
	grid.add_theme_constant_override("h_separation", 2)
	grid.add_theme_constant_override("v_separation", 1)
	for btn_idx in range(grid.get_child_count()):
		var btn = grid.get_child(btn_idx)
		if btn is Button:
			_style_single_toolbox_button(btn, display_names, tool_tips, vb6_icons, icon_key_map, comp_descriptions)

func _restyle_toolbox_buttons() -> void:
	var cpp_toolbox = _get_toolbox_instance()
	if not cpp_toolbox:
		return

	# ── Apply the FULL VB6 theme to the C++ toolbox ──
	# Setting cpp_toolbox.theme creates a new "theme owner" boundary, which
	# BLOCKS inheritance from _ide_layout's theme.  Previously this was a
	# minimal tooltip-only Theme, so TabBar/TabContainer/Label/Button styles
	# fell through to Godot's dark editor theme — making text unreadable.
	# Fix: use the complete VB6 theme and add tooltip overrides on top.
	var toolbox_theme := _build_vb6_theme()
	# Add VB6-style tooltip overrides (light-yellow, black border/text)
	var tooltip_sb := StyleBoxFlat.new()
	tooltip_sb.bg_color = Color(1.0, 1.0, 0.94)   # Classic light-yellow
	tooltip_sb.border_color = Color(0.0, 0.0, 0.0)
	tooltip_sb.set_border_width_all(1)
	tooltip_sb.set_content_margin_all(4)
	toolbox_theme.set_stylebox("panel", "TooltipPanel", tooltip_sb)
	toolbox_theme.set_color("font_color", "TooltipLabel", Color.BLACK)
	cpp_toolbox.theme = toolbox_theme

	# ── CRITICAL: Override C++ VisualGasicToolbox (PanelContainer) panel style ──
	# Without this, Godot's dark editor theme draws over our light background.
	var toolbox_panel_sb := StyleBoxFlat.new()
	toolbox_panel_sb.bg_color = _theme.get("panel_background", Color("#F0EDE8"))
	toolbox_panel_sb.set_content_margin_all(0)
	cpp_toolbox.add_theme_stylebox_override("panel", toolbox_panel_sb)

	# Find the TabContainer inside the C++ toolbox
	var tabs: TabContainer = null
	for c in cpp_toolbox.get_children():
		if c is TabContainer:
			tabs = c
			break
	if not tabs:
		return

	# Style the TabContainer itself for off-white background
	var tab_panel_sb := StyleBoxFlat.new()
	tab_panel_sb.bg_color = _theme.get("panel_background", Color("#F0EDE8"))
	tab_panel_sb.content_margin_left = 2
	tab_panel_sb.content_margin_right = 2
	tab_panel_sb.content_margin_top = 2
	tab_panel_sb.content_margin_bottom = 2
	tabs.add_theme_stylebox_override("panel", tab_panel_sb)
	_style_toolbox_tab_panels(tabs, _theme.get("panel_background", Color("#F0EDE8")))

	# Generate VB6-style icons at 20×20 (matching the 20×20 viewBox exactly)
	var vb6_icons: Dictionary = _VB6Icons.create_all(20)

	# TwinBasic-style display names for each tool
	var display_names := {
		"Pointer": "Pointer",
		"Picture": "PictureBox",
		"ScreenBox": "ScreenBox",
		"Label": "Label",
		"TextBox": "TextBox",
		"Button": "CommandButton",
		"CheckBox": "CheckBox",
		"ComboBox": "ComboBox",
		"Frame": "Frame",
		"GroupBox": "GroupBox",
		"ListBox": "ListBox",
		"TreeView": "TreeView",
		"HScroll": "HScrollBar",
		"VScroll": "VScrollBar",
		"ProgressBar": "ProgressBar",
		"HSlider": "HSlider",
		"VSlider": "VSlider",
		"SpinBox": "SpinBox",
		"Shape": "Shape",
		"HLine": "Line",
		"VLine": "Line",
		"RichText": "RichTextBox",
		"TextArea": "TextArea",
		"TabStrip": "TabStrip",
		"Timer": "Timer",
		"Files": "FileDialog",
		# Extended / Components-dialog tools
		"VGComboBox": "VGComboBox",
		"RadioButton": "RadioButton",
		"MenuBar": "MenuBar",
		"PictureButton": "PictureButton",
		"Line": "Line",
		"DriveListBox": "DriveListBox",
		"FlexGrid": "FlexGrid",
		"Form": "Form",
		"Option": "Option",
		"CommonDialog": "CommonDialog",
		"ColorBtn": "ColorBtn",
		"Video": "Video",
		"Viewport": "Viewport",
	}

	# Map button node names → VB6 icon dict keys (where they differ)
	var icon_key_map := {
		"DriveListBox": "DriveList",
	}

	# Brief tooltip descriptions for each tool (shown on hover)
	var tool_tips := {
		# ── Built-in 2D tools (C++ defaults) ──
		"Pointer": "Select and move controls on the form",
		"Picture": "Display an image or texture",
		"ScreenBox": "Classic BASIC / QuickBASIC SCREEN host — PSET, LINE, CIRCLE draw here",
		"Label": "Static text that the user cannot edit",
		"TextBox": "Single-line text input field",
		"Button": "Clickable button that triggers an action",
		"CheckBox": "Toggle option on or off",
		"ComboBox": "Drop-down list of choices",
		"Frame": "Container panel to group controls",
		"GroupBox": "Bordered panel with a title for grouping",
		"ListBox": "Scrollable list of selectable items",
		"TreeView": "Hierarchical tree of expandable items",
		"HScroll": "Horizontal scroll bar",
		"VScroll": "Vertical scroll bar",
		"ProgressBar": "Shows completion progress of a task",
		"HSlider": "Horizontal slider for picking a value",
		"VSlider": "Vertical slider for picking a value",
		"SpinBox": "Numeric input with up/down arrows",
		"Shape": "Filled rectangle (ColorRect)",
		"HLine": "Horizontal separator line",
		"VLine": "Vertical separator line",
		"RichText": "Formatted text with BBCode support",
		"TextArea": "Multi-line text editing area",
		"TabStrip": "Tabbed container with multiple pages",
		"Timer": "Fires an event at a set interval",
		"Files": "Open/save file dialog",
		# ── Extended 2D tools ──
		"VGComboBox": "Enhanced combo box control",
		"RadioButton": "Mutually exclusive option in a group",
		"MenuBar": "Top-level menu bar with drop-down menus",
		"PictureButton": "Button that displays an image",
		"Line": "Straight line between two points",
		"DriveListBox": "Lists available disk drives",
		"FlexGrid": "Resizable grid of rows and columns",
		"Form": "Top-level window or dialog",
		"Option": "Option button (radio style)",
		"CommonDialog": "Standard system dialog (color, font, etc.)",
		"ColorBtn": "Button that opens a color picker",
		"Video": "Plays video or animation files",
		"Viewport": "Embedded rendering viewport",
		# ── Components dialog extras ──
		"StatusBar": "Status bar panel at bottom of a form",
		"Toolbar": "Toolbar panel with action buttons",
		"Animation": "Animated sprite with frame sequences",
		"Calendar": "Month calendar date selector",
		"DatePicker": "Pick a date from a pop-up calendar",
		"MaskedEdit": "Text input with an input mask format",
		"Winsock": "HTTP / network request component",
		"UpDown": "Numeric spinner (up/down buttons)",
		"ListView": "Multi-column list with icons",
		"ImageCombo": "Drop-down list with icon items",
		# ── 3D tools ──
		"Box": "3D box mesh primitive",
		"Sphere": "3D sphere mesh primitive",
		"Capsule": "3D capsule mesh primitive",
		"Cylinder": "3D cylinder mesh primitive",
		"Light": "Omni-directional 3D light source",
		"Camera": "3D camera viewpoint",
		"Text3D": "3D text label in world space",
		"Sprite3D": "2D sprite rendered in 3D space",
		"Sound3D": "Positional 3D audio player",
	}

	# Load user-defined descriptions from custom_components.cfg
	var _comp_descriptions := {}
	var ComponentsDialog = load("res://addons/visual_gasic/components_dialog.gd")
	if ComponentsDialog:
		var all_enabled = ComponentsDialog.load_enabled_components()
		for comp in all_enabled:
			var desc: String = comp.get("description", "")
			if not desc.is_empty():
				_comp_descriptions[comp["name"]] = desc

	# Style every grid (VG Forms, nested Godot 2D/3D sub-tabs, Game UI).
	_foreach_toolbox_grid(tabs, func(grid: GridContainer):
		_style_toolbox_grid_buttons(grid, display_names, tool_tips, vb6_icons, icon_key_map, _comp_descriptions)
	)

	print("VisualGasic: Toolbox restyled to TwinBasic list layout (%d icons)" % vb6_icons.size())

# =============================================================================
# VB6 MENU BAR — File/Edit/View/Project/Format/Debug/Run/Tools/Window/Help
# =============================================================================

## Creates a VB6-style menu bar with all classic menus.
func _create_vb6_menu_bar() -> MenuBar:
	var mb = MenuBar.new()
	mb.name = "VB6MenuBar"
	mb.flat = true

	# Style the menu bar background
	var mb_sb = StyleBoxFlat.new()
	mb_sb.bg_color = _theme.get("panel_background", Color("#F0EDE8"))
	mb_sb.content_margin_left = 4
	mb_sb.content_margin_right = 4
	mb_sb.content_margin_top = 1
	mb_sb.content_margin_bottom = 1
	mb.add_theme_stylebox_override("panel", mb_sb)

	# ── File ──
	var file_menu = PopupMenu.new()
	file_menu.name = "File"
	_style_popup_menu(file_menu)
	file_menu.add_item("New Form", 0)
	file_menu.add_item("New Module", 1)
	file_menu.add_item("New Project...", 3)
	file_menu.add_separator()
	file_menu.add_item("Open Project...", 2)
	file_menu.add_separator()
	file_menu.add_item("Save Form", 10)
	file_menu.set_item_shortcut(file_menu.get_item_index(10), _make_shortcut(KEY_S, true))
	file_menu.add_item("Save Form As...", 11)
	file_menu.add_item("Save All", 12)
	var save_all_ev = InputEventKey.new()
	save_all_ev.keycode = KEY_S
	save_all_ev.ctrl_pressed = true
	save_all_ev.shift_pressed = true
	var save_all_sc = Shortcut.new()
	save_all_sc.events = [save_all_ev]
	file_menu.set_item_shortcut(file_menu.get_item_index(12), save_all_sc)
	file_menu.add_separator()
	file_menu.add_item("Import VB6 Form...", 20)
	file_menu.add_item("Import VB6 Project...", 21)
	file_menu.add_separator()
	file_menu.add_item("Make EXE...", 30)
	file_menu.add_separator()
	file_menu.add_item("Exit to VG Welcome", 98)
	file_menu.add_item("Exit to Godot Editor", 99)
	file_menu.id_pressed.connect(_on_vb6_file_menu)
	mb.add_child(file_menu)

	# ── Edit ──
	var edit_menu = PopupMenu.new()
	edit_menu.name = "Edit"
	_style_popup_menu(edit_menu)
	edit_menu.add_item("Undo", 0)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(0), _make_shortcut(KEY_Z, true))
	edit_menu.add_item("Redo", 1)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(1), _make_shortcut(KEY_Y, true))
	edit_menu.add_separator()
	edit_menu.add_item("Cut", 10)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(10), _make_shortcut(KEY_X, true))
	edit_menu.add_item("Copy", 11)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(11), _make_shortcut(KEY_C, true))
	edit_menu.add_item("Paste", 12)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(12), _make_shortcut(KEY_V, true))
	edit_menu.add_item("Delete", 13)
	edit_menu.add_separator()
	edit_menu.add_item("Select All", 20)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(20), _make_shortcut(KEY_A, true))
	edit_menu.add_separator()
	edit_menu.add_item("Find...", 30)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(30), _make_shortcut(KEY_F, true))
	edit_menu.add_item("Replace...", 31)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(31), _make_shortcut(KEY_H, true))
	edit_menu.add_separator()
	edit_menu.add_item("Comment Lines", 32)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(32), _make_shortcut(KEY_APOSTROPHE, true))
	edit_menu.add_item("Uncomment Lines", 33)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(33), _make_shortcut(KEY_APOSTROPHE, true, true))
	edit_menu.add_item("Wrap in Comment Block", 34)
	edit_menu.add_separator()
	edit_menu.add_item("Indent", 40)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(40), _make_shortcut(KEY_BRACKETRIGHT, true))
	edit_menu.add_item("Outdent", 41)
	edit_menu.set_item_shortcut(edit_menu.get_item_index(41), _make_shortcut(KEY_BRACKETLEFT, true))
	edit_menu.add_separator()
	# Bookmarks submenu
	var bookmarks_menu = PopupMenu.new()
	bookmarks_menu.name = "Bookmarks"
	_style_popup_menu(bookmarks_menu)
	bookmarks_menu.add_item("Toggle Bookmark", 50)
	bookmarks_menu.set_item_shortcut(bookmarks_menu.get_item_index(50), _make_shortcut(KEY_F2, true))
	bookmarks_menu.add_item("Next Bookmark", 51)
	bookmarks_menu.set_item_shortcut(bookmarks_menu.get_item_index(51), _make_shortcut(KEY_F2))
	bookmarks_menu.add_item("Previous Bookmark", 52)
	bookmarks_menu.set_item_shortcut(bookmarks_menu.get_item_index(52), _make_shortcut(KEY_F2, false, true))
	bookmarks_menu.add_separator()
	bookmarks_menu.add_item("Clear All Bookmarks", 53)
	bookmarks_menu.id_pressed.connect(_on_vb6_edit_menu)
	edit_menu.add_child(bookmarks_menu)
	edit_menu.add_submenu_item("Bookmarks", "Bookmarks")
	edit_menu.id_pressed.connect(_on_vb6_edit_menu)
	mb.add_child(edit_menu)

	# ── View ──
	var view_menu = PopupMenu.new()
	view_menu.name = "View"
	_style_popup_menu(view_menu)
	view_menu.add_item("Code", 0)
	view_menu.set_item_shortcut(view_menu.get_item_index(0), _make_shortcut(KEY_F7))
	view_menu.add_item("Object", 1)
	view_menu.set_item_shortcut(view_menu.get_item_index(1), _make_shortcut(KEY_F7, false))  # Shift+F7 handled via embedded editor
	view_menu.add_separator()
	view_menu.add_item("Toolbox", 10)
	view_menu.add_item("Project Explorer", 11)
	view_menu.add_item("Properties Window", 12)
	view_menu.add_item("Immediate Window", 13)
	view_menu.add_separator()
	view_menu.add_item("3D Scene Editor", 20)
	view_menu.add_item("2D Scene Editor", 21)
	view_menu.add_item("Sprite Editor", 22)
	view_menu.add_separator()
	view_menu.add_item("Plugins...", 30)
	view_menu.id_pressed.connect(_on_vb6_view_menu)
	mb.add_child(view_menu)

	# ── Project ──
	var project_menu = PopupMenu.new()
	project_menu.name = "Project"
	_style_popup_menu(project_menu)
	project_menu.add_item("Add Form...", 0)
	project_menu.add_item("Add Module...", 1)
	project_menu.add_separator()
	project_menu.add_item("Project Setup Wizard...", 20)
	project_menu.add_separator()
	project_menu.add_item("Project Properties...", 10)
	project_menu.add_item("Components...", 11)
	project_menu.id_pressed.connect(_on_vb6_project_menu)
	# Hide form-designer-only items (Add Form, Add Module, Components)
	# when the Form Designer is disabled. Re-evaluated each time the
	# menu opens so the toggle takes effect without reloading the IDE.
	project_menu.about_to_popup.connect(_refresh_vb6_project_menu.bind(project_menu))
	mb.add_child(project_menu)

	# ── Format ──
	var format_menu = PopupMenu.new()
	format_menu.name = "Format"
	_style_popup_menu(format_menu)
	format_menu.add_item("Align Lefts", 0)
	format_menu.add_item("Align Rights", 1)
	format_menu.add_item("Align Tops", 2)
	format_menu.add_item("Align Bottoms", 3)
	format_menu.add_separator()
	format_menu.add_item("Center Horizontally", 10)
	format_menu.add_item("Center Vertically", 11)
	format_menu.add_separator()
	format_menu.add_item("Make Same Width", 20)
	format_menu.add_item("Make Same Height", 21)
	format_menu.add_item("Make Same Size", 22)
	format_menu.add_separator()
	format_menu.add_item("Space Equally Horizontal", 50)
	format_menu.add_item("Space Equally Vertical", 51)
	format_menu.add_item("Size to Grid", 52)
	format_menu.add_item("Center in Form Horizontal", 53)
	format_menu.add_item("Center in Form Vertical", 54)
	format_menu.add_separator()
	format_menu.add_item("Bring to Front", 30)
	format_menu.add_item("Send to Back", 31)
	format_menu.add_separator()
	format_menu.add_item("Lock Controls", 40)
	format_menu.id_pressed.connect(_on_vb6_format_menu)
	mb.add_child(format_menu)

	# ── Debug ──
	var debug_menu = PopupMenu.new()
	debug_menu.name = "Debug"
	_style_popup_menu(debug_menu)
	debug_menu.add_item("Run Project", 0)
	debug_menu.set_item_shortcut(debug_menu.get_item_index(0), _make_shortcut(KEY_F5))
	debug_menu.add_item("Run Current Scene", 1)
	debug_menu.set_item_shortcut(debug_menu.get_item_index(1), _make_shortcut(KEY_F6))
	debug_menu.add_separator()
	debug_menu.add_item("Break", 2)
	debug_menu.set_item_shortcut(debug_menu.get_item_index(2), _make_shortcut(KEY_PAUSE))
	debug_menu.add_item("Stop", 10)
	debug_menu.id_pressed.connect(_on_vb6_debug_menu)
	mb.add_child(debug_menu)

	# ── Run ──
	var run_menu = PopupMenu.new()
	run_menu.name = "Run"
	_style_popup_menu(run_menu)
	run_menu.add_item("Preview Form", 0)
	run_menu.add_item("Preview + Debug", 1)
	run_menu.add_separator()
	run_menu.add_item("Build Project", 10)
	run_menu.add_item("Run Project", 11)
	run_menu.id_pressed.connect(_on_vb6_run_menu)
	mb.add_child(run_menu)

	# ── Tools ──
	var tools_menu = PopupMenu.new()
	tools_menu.name = "Tools"
	_style_popup_menu(tools_menu)
	tools_menu.add_item("Menu Editor...", 0)
	tools_menu.add_item("Tab Order...", 1)
	tools_menu.add_item("Object Browser...", 2)
	tools_menu.add_separator()
	tools_menu.add_item("New Custom Control...", 20)
	tools_menu.add_item("Edit Custom Control...", 21)
	tools_menu.add_separator()
	tools_menu.add_item("Snippet Browser...", 10)
	tools_menu.add_item("Theme Picker...", 11)
	tools_menu.add_separator()
	tools_menu.add_item("Generate Documentation...", 12)
	tools_menu.add_separator()
	tools_menu.add_item("Input Map Editor...", 30)
	tools_menu.add_item("Animation Editor...", 31)
	tools_menu.add_separator()
	tools_menu.add_item("Hex Editor...", 40)
	tools_menu.id_pressed.connect(_on_vb6_tools_menu)
	mb.add_child(tools_menu)

	# ── Add-Ins (VB6 parity) ──
	# In VB6 this hosted the Add-In Manager + per-add-in entries. VG plugins
	# live under the Plugin Manager today, so we route both entries through
	# the existing plugin-manager dialog opener and append the active plugin
	# list dynamically each popup.
	var addins_menu = PopupMenu.new()
	addins_menu.name = "Add-Ins"
	_style_popup_menu(addins_menu)
	addins_menu.add_item("Add-In Manager...", 0)
	addins_menu.add_separator()
	addins_menu.add_item("Visual Component Manager...", 1)
	addins_menu.id_pressed.connect(_on_vb6_addins_menu)
	mb.add_child(addins_menu)

	# ── Window ──
	var window_menu = PopupMenu.new()
	window_menu.name = "Window"
	_style_popup_menu(window_menu)
	window_menu.add_item("Tile Horizontally", 0)
	window_menu.add_item("Tile Vertically", 1)
	window_menu.add_separator()
	window_menu.add_item("Toggle VG IDE Layout", 10)
	window_menu.id_pressed.connect(_on_vb6_window_menu)
	mb.add_child(window_menu)

	# ── Help ──
	var help_menu = PopupMenu.new()
	help_menu.name = "Help"
	_style_popup_menu(help_menu)
	help_menu.add_item("Visual Gasic Documentation", 0)
	help_menu.add_item("About Visual Gasic...", 1)
	help_menu.add_separator()
	help_menu.add_item("Tip of the Day...", 2)
	help_menu.id_pressed.connect(_on_vb6_help_menu)
	mb.add_child(help_menu)

	return mb

## Creates a Shortcut for use in menu items.
func _make_shortcut(key: Key, ctrl: bool = false, shift: bool = false) -> Shortcut:
	var ev = InputEventKey.new()
	ev.keycode = key
	ev.ctrl_pressed = ctrl
	ev.shift_pressed = shift
	var sc = Shortcut.new()
	sc.events = [ev]
	return sc

## Applies VB6/Win95-style contrast styling to a PopupMenu and its sub-menus.
func _style_popup_menu(popup: PopupMenu) -> void:
	if not popup:
		return
	_apply_vb6_popup_theme(popup)
	# Recursively style existing child sub-menus
	for c in popup.get_children():
		if c is PopupMenu:
			_apply_vb6_popup_theme(c)
	# Catch lazily-created sub-menus on first popup show
	if not popup.has_meta("_vg_popup_styled"):
		popup.set_meta("_vg_popup_styled", true)
		popup.about_to_popup.connect(func():
			for c2 in popup.get_children():
				if c2 is PopupMenu:
					_apply_vb6_popup_theme(c2)
		)

func _apply_vb6_popup_theme(popup: PopupMenu) -> void:
	# Light background panel — matches Project Explorer right-click menu
	var panel_sb = StyleBoxFlat.new()
	panel_sb.bg_color = Color(0.96, 0.95, 0.93)
	panel_sb.border_width_top = 1
	panel_sb.border_width_bottom = 1
	panel_sb.border_width_left = 1
	panel_sb.border_width_right = 1
	panel_sb.border_color = Color(0.55, 0.54, 0.52)
	panel_sb.content_margin_left = 4
	panel_sb.content_margin_right = 4
	panel_sb.content_margin_top = 4
	panel_sb.content_margin_bottom = 4
	popup.add_theme_stylebox_override("panel", panel_sb)

	# Hover / selection highlight — blue, matching Project Explorer context menu
	var hover_sb = StyleBoxFlat.new()
	hover_sb.bg_color = Color(0.0, 0.47, 0.84)
	hover_sb.corner_radius_top_left = 2
	hover_sb.corner_radius_top_right = 2
	hover_sb.corner_radius_bottom_left = 2
	hover_sb.corner_radius_bottom_right = 2
	popup.add_theme_stylebox_override("hover", hover_sb)

	# Separator style
	var sep_sb = StyleBoxFlat.new()
	sep_sb.bg_color = Color(0.55, 0.54, 0.52)
	sep_sb.content_margin_top = 0
	sep_sb.content_margin_bottom = 0
	popup.add_theme_stylebox_override("separator", sep_sb)

	# Font colors — matching Project Explorer context menu
	popup.add_theme_color_override("font_color", Color(0.1, 0.1, 0.1))
	popup.add_theme_color_override("font_hover_color", Color(1, 1, 1))
	popup.add_theme_color_override("font_disabled_color", Color(0.55, 0.55, 0.55))
	popup.add_theme_color_override("font_separator_color", Color(0.4, 0.4, 0.4))
	popup.add_theme_color_override("font_accelerator_color", Color(0.4, 0.4, 0.4))

# ── VB6 Menu Bar Handlers ──

func _on_vb6_file_menu(id: int) -> void:
	match id:
		0: _on_add_form()
		1: _on_new_module()
		2: _on_open_project()
		3: _on_new_project()
		10: _do_save_form()
		11: _do_save_form_as()
		12: _do_save_all()
		20: _on_import_vb6_form()
		21: _on_import_vb6_project()
		30: _on_make_exe()
		98: _on_exit_to_welcome()
		99: _on_back_to_godot_pressed()

## Save all open forms and code files.
func _do_save_all() -> void:
	_do_save_form()
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("save_file"):
		_embedded_code_editor.save_file()
		# Also save bookmarks for the current file
		_save_bookmarks_for_current_file()
	_form_dirty = false
	_update_dirty_indicator()
	_flash_status_message("All files saved")

## Save the current form. If no path is set, falls through to Save As.
func _do_save_form() -> void:
	if not _form_designer:
		return
	var path = _form_designer.get_form_path()
	if path.is_empty():
		# No path yet — behave like Save As, auto-generating a default name
		var form_name = _form_designer.get_form_name() if _form_designer.has_method("get_form_name") else "Form1"
		var default_path = "res://" + form_name + ".tscn"
		print("[VisualGasic] Save Form: no path set — saving to ", default_path)
		_form_designer.save_form_as(default_path)
	else:
		_form_designer.save_form()
	var saved_path = _form_designer.get_form_path()
	print("[VisualGasic] Form saved: ", saved_path)
	_form_dirty = false
	_track_recent_form(saved_path)
	_update_dirty_indicator()
	# Notify Godot's filesystem so it doesn't treat this as external change
	if not saved_path.is_empty():
		EditorInterface.get_resource_filesystem().update_file(saved_path)
	# Set as main scene if none is configured yet — new projects need this
	# so F5 / the Run button works immediately after the first save.
	if not saved_path.is_empty() and ProjectSettings.get_setting("application/run/main_scene", "") == "":
		ProjectSettings.set_setting("application/run/main_scene", saved_path)
		ProjectSettings.save()
	# Patch Godot's in-memory scene tree so its scene saver won't overwrite
	# our .tscn with stale values when the editor closes.
	_sync_form_state_to_scene_tree()
	# CRITICAL: Reload the scene in Godot's editor so its in-memory scene tree
	# matches what we just wrote to disk.  Without this, Godot overwrites our
	# .tscn with its stale scene tree version when the editor closes.
	_reload_scene_after_form_save(saved_path)

## Show a FileDialog so the user can choose where to save the form .tscn.
func _do_save_form_as() -> void:
	if not _form_designer:
		return
	var fd = FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_SAVE_FILE
	fd.access = FileDialog.ACCESS_RESOURCES
	fd.add_filter("*.tscn ; Godot Scene")
	fd.title = "Save Form As..."
	fd.min_size = Vector2i(600, 400)
	# Pre-fill with current path or a default
	var current_path = _form_designer.get_form_path()
	if not current_path.is_empty():
		fd.current_path = current_path
	else:
		var form_name = _form_designer.get_form_name() if _form_designer.has_method("get_form_name") else "Form1"
		fd.current_file = form_name + ".tscn"
		fd.current_dir = "res://"
	fd.file_selected.connect(func(path: String):
		_form_designer.save_form_as(path)
		print("[VisualGasic] Form saved as: ", path)
		EditorInterface.get_resource_filesystem().update_file(path)
		# Set as main scene if none is configured yet.
		if ProjectSettings.get_setting("application/run/main_scene", "") == "":
			ProjectSettings.set_setting("application/run/main_scene", path)
			ProjectSettings.save()
		_sync_form_state_to_scene_tree()
		_reload_scene_after_form_save(path)
		fd.queue_free()
	)
	fd.canceled.connect(fd.queue_free)
	get_editor_interface().get_base_control().add_child(fd)
	fd.popup_centered()

## Show a FileDialog so the user can open an existing form (.tscn) in the
## Form Designer.  This is the File > Open Project handler.
func _on_open_project() -> void:
	var fd = FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access = FileDialog.ACCESS_RESOURCES
	fd.add_filter("*.tscn ; Godot Scene")
	fd.title = "Open Project..."
	fd.min_size = Vector2i(600, 400)
	fd.current_dir = "res://"
	fd.file_selected.connect(func(path: String):
		open_form_in_designer(path)
		fd.queue_free()
	)
	fd.canceled.connect(fd.queue_free)
	get_editor_interface().get_base_control().add_child(fd)
	fd.popup_centered()

# =============================================================================
# NEW PROJECT DIALOG
# =============================================================================

## File > New Project...  —  creates a brand-new Godot project with VG
## pre-installed, then opens it in a new Godot instance.
func _on_new_project() -> void:
	var dlg = AcceptDialog.new()
	dlg.title = "New VisualGasic Project"
	dlg.ok_button_text = "Create"
	dlg.min_size = Vector2i(500, 260)

	var vbox = VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 8)

	# ── Project Name ──
	var name_label = Label.new()
	name_label.text = "Project Name:"
	vbox.add_child(name_label)

	var name_edit = LineEdit.new()
	name_edit.text = "MyGame"
	name_edit.placeholder_text = "MyGame"
	name_edit.select_all_on_focus = true
	name_edit.caret_blink = true
	vbox.add_child(name_edit)

	# ── Location ──
	var loc_label = Label.new()
	loc_label.text = "Location:"
	vbox.add_child(loc_label)

	var loc_hbox = HBoxContainer.new()
	loc_hbox.add_theme_constant_override("separation", 4)

	var loc_edit = LineEdit.new()
	loc_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	# Default to user's home/Documents or home directory
	var default_dir = OS.get_environment("HOME")
	var docs_dir = default_dir + "/Documents"
	if DirAccess.dir_exists_absolute(docs_dir):
		default_dir = docs_dir
	loc_edit.text = default_dir
	loc_edit.caret_blink = true
	loc_hbox.add_child(loc_edit)

	var browse_btn = Button.new()
	browse_btn.text = "Browse..."
	browse_btn.pressed.connect(func():
		var fd2 = FileDialog.new()
		fd2.file_mode = FileDialog.FILE_MODE_OPEN_DIR
		fd2.access = FileDialog.ACCESS_FILESYSTEM
		fd2.title = "Select Project Location"
		fd2.min_size = Vector2i(600, 400)
		fd2.current_dir = loc_edit.text
		fd2.dir_selected.connect(func(path: String):
			loc_edit.text = path
			fd2.queue_free()
		)
		fd2.canceled.connect(fd2.queue_free)
		get_editor_interface().get_base_control().add_child(fd2)
		fd2.popup_centered()
	)
	loc_hbox.add_child(browse_btn)
	vbox.add_child(loc_hbox)

	# ── Full path preview ──
	var preview_label = Label.new()
	preview_label.add_theme_color_override("font_color", Color(0.6, 0.6, 0.6))
	preview_label.text = loc_edit.text + "/" + name_edit.text
	vbox.add_child(preview_label)

	# Update preview as user types
	var update_preview = func():
		preview_label.text = loc_edit.text.path_join(name_edit.text)
	name_edit.text_changed.connect(func(_t): update_preview.call())
	loc_edit.text_changed.connect(func(_t): update_preview.call())

	# ── Info label ──
	var info = Label.new()
	info.text = "Creates a new Godot project with VG pre-installed and enabled."
	info.add_theme_font_size_override("font_size", 12)
	info.add_theme_color_override("font_color", Color(0.5, 0.5, 0.5))
	vbox.add_child(info)

	dlg.add_child(vbox)

	# ── Create handler ──
	dlg.confirmed.connect(func():
		var proj_name = name_edit.text.strip_edges()
		var proj_dir = loc_edit.text.strip_edges().path_join(proj_name)

		# Validate
		if proj_name.is_empty():
			push_warning("[VisualGasic] New Project: name cannot be empty")
			_flash_status_message("Project name cannot be empty")
			return
		if DirAccess.dir_exists_absolute(proj_dir):
			push_warning("[VisualGasic] New Project: directory already exists: " + proj_dir)
			_flash_status_message("Directory already exists: " + proj_dir)
			return

		_create_new_vg_project(proj_name, proj_dir)
		dlg.queue_free()
	)
	dlg.canceled.connect(dlg.queue_free)

	# Allow Enter to confirm from the name field
	name_edit.text_submitted.connect(func(_t): dlg.confirmed.emit())

	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()
	name_edit.grab_focus()
	name_edit.select_all()


## Creates a new VG-ready Godot project on disk and opens it.
func _create_new_vg_project(proj_name: String, proj_dir: String) -> void:
	# ── Create directory structure ──
	var da = DirAccess.open("res://")
	var err = DirAccess.make_dir_recursive_absolute(proj_dir)
	if err != OK:
		push_error("[VisualGasic] Failed to create project directory: " + proj_dir + " (error " + str(err) + ")")
		_flash_status_message("Failed to create directory")
		return

	err = DirAccess.make_dir_recursive_absolute(proj_dir + "/addons")
	if err != OK:
		push_error("[VisualGasic] Failed to create addons directory")
		_flash_status_message("Failed to create addons directory")
		return

	# ── Copy addon ──
	# Prefer the canonical addon shipped with the VG install, so a brand-new
	# project never inherits a stale copy from whichever project happened to
	# be open. Fall back to res://addons/visual_gasic (the running project's
	# own copy) only if no canonical install can be located.
	var src_addon: String = _resolve_canonical_addon_dir()
	if src_addon.is_empty():
		src_addon = ProjectSettings.globalize_path("res://addons/visual_gasic")
		print("[VisualGasic] New project: using local addon copy at ", src_addon)
	else:
		print("[VisualGasic] New project: copying canonical addon from ", src_addon)
	var dst_addon: String = proj_dir + "/addons/visual_gasic"

	var src_norm := src_addon.rstrip("/")
	var dst_norm := dst_addon.rstrip("/")
	var AddonInstaller := load("res://addons/visual_gasic/vg_addon_install.gd")
	if src_norm == dst_norm:
		print("[VisualGasic] New project: addon source equals destination — skipping copy")
	else:
		if AddonInstaller != null:
			err = AddonInstaller.install(src_norm, dst_norm, Callable(self, "_copy_dir_recursive"))
		else:
			err = _copy_dir_recursive(src_addon, dst_addon)
		if err != OK:
			push_error("[VisualGasic] Failed to install addon: " + str(err))
			_flash_status_message("Failed to copy addon files")
			return

	# ── Ensure binaries are present (belt-and-suspenders) ──
	# _copy_dir_recursive handles this for most cases, but if the addon was
	# opened via a symlink, explicitly copy the bin/ dir from the canonical
	# source to guarantee the .so/.dll lands in the new project.
	var bin_dst: String = dst_addon + "/bin"
	if not DirAccess.dir_exists_absolute(bin_dst) or DirAccess.open(bin_dst) == null:
		var bin_src: String = src_addon + "/bin"
		if DirAccess.dir_exists_absolute(bin_src):
			_copy_dir_recursive(bin_src, bin_dst)

	# Suppress third-party parse noise on the very first Godot open — Godot
	# scans *.gd before editor plugins load, so ignore_dirs markers must
	# exist on disk before project.godot is written.
	if AddonInstaller != null:
		AddonInstaller.ensure_plugin_ignore_markers(dst_norm)

	# ── Create project.godot ──
	var display_name = proj_name.replace("_", " ").replace("-", " ")
	var project_godot = ""
	project_godot += "; Engine configuration file.\n"
	project_godot += "; It's best edited using the editor UI and not directly,\n"
	project_godot += "; since the parameters that go here are not all obvious.\n"
	project_godot += ";\n"
	project_godot += "; Format:\n"
	project_godot += ";   [section] ; section goes between []\n"
	project_godot += ";   param=value ; assign values to parameters\n\n"
	project_godot += "config_version=5\n\n"
	project_godot += "[application]\n\n"
	project_godot += "config/name=\"%s\"\n" % display_name
	project_godot += "config/features=PackedStringArray(\"4.6\", \"Forward Plus\")\n"
	project_godot += "config/icon=\"res://icon.svg\"\n\n"
	project_godot += "[audio]\n\n"
	project_godot += "driver/enable_input=true\n\n"
	project_godot += "[autoload]\n\n"
	project_godot += "VGDebugHandler=\"*res://addons/visual_gasic/vg_debug_handler.gd\"\n\n"
	project_godot += "[editor_plugins]\n\n"
	project_godot += "enabled=PackedStringArray(\"res://addons/visual_gasic/plugin.cfg\")\n"

	var f = FileAccess.open(proj_dir + "/project.godot", FileAccess.WRITE)
	if f:
		f.store_string(project_godot)
		f.close()
	else:
		push_error("[VisualGasic] Failed to create project.godot")
		return

	# ── Create starter Form1.vg ──
	var form_code = "' Form1.vg — Your first VisualGasic form\n"
	form_code += "' Double-click this file in the Godot editor to open the Form Designer\n\n"
	form_code += "Option Explicit\n\n"
	form_code += "Private Sub Form_Load()\n"
	form_code += "    Me.Caption = \"Hello World\"\n"
	form_code += "    Me.Width = 800\n"
	form_code += "    Me.Height = 600\n"
	form_code += "    Print \"Welcome to VisualGasic!\"\n"
	form_code += "End Sub\n\n"
	form_code += "Private Sub Form_Click()\n"
	form_code += "    Print \"You clicked the form!\"\n"
	form_code += "End Sub\n"

	f = FileAccess.open(proj_dir + "/Form1.vg", FileAccess.WRITE)
	if f:
		f.store_string(form_code)
		f.close()

	# ── Copy icon ──
	var icon_src = ProjectSettings.globalize_path("res://addons/visual_gasic/icon.svg")
	if FileAccess.file_exists(icon_src):
		_copy_file(icon_src, proj_dir + "/icon.svg")
	elif FileAccess.file_exists(ProjectSettings.globalize_path("res://icon.svg")):
		_copy_file(ProjectSettings.globalize_path("res://icon.svg"), proj_dir + "/icon.svg")

	# ── Create .gitignore ──
	f = FileAccess.open(proj_dir + "/.gitignore", FileAccess.WRITE)
	if f:
		f.store_string("# Godot\n.godot/\n*.import\nexport_presets.cfg\n\n# OS\n.DS_Store\nThumbs.db\n")
		f.close()

	# ── Copy AI keys (vg_ai_keys.cfg) into the new project's user:// dir ──
	# Godot resolves user:// per-project from config/name; we mirror the
	# host-OS path conventions Godot uses internally.
	_copy_ai_keys_to_new_project(display_name)

	print("[VisualGasic] New project created at: " + proj_dir)
	_flash_status_message("Project created: " + proj_name)

	# ── Open the new project in a new Godot instance ──
	# Keep the current project open. Prefer $APPIMAGE when running from an
	# AppImage — OS.get_executable_path() points at the squashfs mount and
	# create_process often fails to spawn a visible second editor.
	var godot_path := OS.get_environment("APPIMAGE").strip_edges()
	if godot_path.is_empty() or not FileAccess.file_exists(godot_path):
		godot_path = OS.get_executable_path()
	var args: PackedStringArray = ["--path", proj_dir, "--editor"]
	print("[VisualGasic] Launching: " + godot_path + " " + " ".join(args))
	var pid: int = OS.create_process(godot_path, args)
	if pid < 0:
		push_error("[VisualGasic] Failed to launch Godot for new project (pid=%d). Open manually: %s" % [pid, proj_dir])
		_flash_status_message("Project created — open manually: " + proj_dir)
		_show_new_project_result_dialog(proj_name, proj_dir, false, godot_path)
	else:
		print("[VisualGasic] Launched editor pid=", pid, " for ", proj_dir)
		_flash_status_message("Opened " + proj_name + " in new Godot window")
		_show_new_project_result_dialog(proj_name, proj_dir, true, godot_path)


## Result dialog after New VG Project (success or failed relaunch).
func _show_new_project_result_dialog(proj_name: String, proj_dir: String, launched: bool, godot_path: String) -> void:
	var dlg := AcceptDialog.new()
	dlg.title = "New VisualGasic Project"
	dlg.ok_button_text = "OK"
	dlg.min_size = Vector2i(520, 160)
	if launched:
		dlg.dialog_text = (
			"Created \"%s\" at:\n%s\n\n"
			+ "A second Godot window should open on that folder.\n"
			+ "This editor stays on your current project.\n\n"
			+ "If you do not see a new window, open the folder from the Project Manager\n"
			+ "or run:\n  %s --path \"%s\" --editor"
		) % [proj_name, proj_dir, godot_path, proj_dir]
	else:
		dlg.dialog_text = (
			"Created \"%s\" at:\n%s\n\n"
			+ "Could not launch a second Godot window from:\n  %s\n\n"
			+ "Open the folder from the Project Manager, or run:\n"
			+ "  godot --path \"%s\" --editor"
		) % [proj_name, proj_dir, godot_path, proj_dir]
	dlg.confirmed.connect(dlg.queue_free)
	dlg.canceled.connect(dlg.queue_free)
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()


## Recursively copy a directory from src to dst (absolute paths).
## Resolve the canonical, up-to-date `addons/visual_gasic/` source dir.
## Used when creating new projects so they don't inherit a stale addon
## from whatever project happened to be open. We try, in order:
##   1. $VG_ADDON_SOURCE  (explicit override)
##   2. <repo>/addons/visual_gasic   where <repo> is the dir containing
##      the welcome_shell sibling — i.e. a source-tree checkout
##   3. /opt/visual_gasic/addons/visual_gasic
##   4. ~/.local/share/visual_gasic/addons/visual_gasic
## Returns "" if nothing newer than the running project's copy is found.
func _resolve_canonical_addon_dir() -> String:
	var candidates: Array[String] = []
	var override: String = OS.get_environment("VG_ADDON_SOURCE")
	if not override.is_empty():
		candidates.append(override)
	var here: String = ProjectSettings.globalize_path("res://").rstrip("/")
	if not here.is_empty():
		# Walk up to 6 levels to find the repo root (welcome_shell is a sibling)
		var node: String = here
		for _i in range(6):
			var up: String = node.get_base_dir()
			if up == node or up.is_empty():
				break
			node = up
			if FileAccess.file_exists(node + "/welcome_shell/project.godot"):
				candidates.append(node + "/addons/visual_gasic")
				break
	candidates.append("/opt/visual_gasic/addons/visual_gasic")
	var home: String = OS.get_environment("HOME")
	if not home.is_empty():
		candidates.append(home + "/.local/share/visual_gasic/addons/visual_gasic")
	for c in candidates:
		if c.is_empty():
			continue
		if FileAccess.file_exists(c + "/plugin.cfg"):
			return c
	return ""


func _copy_dir_recursive(src: String, dst: String) -> Error:
	var err = DirAccess.make_dir_recursive_absolute(dst)
	if err != OK:
		return err

	var dir = DirAccess.open(src)
	if not dir:
		return ERR_CANT_OPEN

	# Include hidden entries (.gdignore, .gitkeep, etc.) — without this
	# Godot's list_dir_begin() skips dotfiles, which means a brand-new
	# project misses the .gdignore markers that suppress parse errors
	# for plugins whose autoloads aren't registered yet (e.g. vgmusic/
	# bosca/Controller).
	dir.include_hidden = true

	dir.list_dir_begin()
	var entry = dir.get_next()
	while entry != "":
		if entry == "." or entry == "..":
			entry = dir.get_next()
			continue
		var src_path = src + "/" + entry
		var dst_path = dst + "/" + entry
		if dir.current_is_dir():
			err = _copy_dir_recursive(src_path, dst_path)
			if err != OK:
				dir.list_dir_end()
				return err
		else:
			# Skip .uid files — they get regenerated per-project
			if entry.ends_with(".uid"):
				entry = dir.get_next()
				continue
			err = DirAccess.copy_absolute(src_path, dst_path)
			if err != OK:
				push_warning("[VisualGasic] Failed to copy: " + src_path + " -> " + dst_path)
		entry = dir.get_next()
	dir.list_dir_end()
	return OK


## Copy a single file (absolute paths).
func _copy_file(src: String, dst: String) -> Error:
	return DirAccess.copy_absolute(src, dst)


## Path to the cross-project recent-projects ini used by the `vg-ide`
## launcher to skip Godot's Project Manager.
func _vg_recent_projects_path() -> String:
	match OS.get_name():
		"Windows", "UWP":
			var appdata := OS.get_environment("APPDATA")
			if appdata.is_empty():
				return ""
			return appdata + "/VisualGasic/recent_projects.cfg"
		"macOS":
			var home_mac := OS.get_environment("HOME")
			if home_mac.is_empty():
				return ""
			return home_mac + "/Library/Application Support/VisualGasic/recent_projects.cfg"
		_:  # Linux / *BSD
			var xdg := OS.get_environment("XDG_CONFIG_HOME")
			if xdg.is_empty():
				var home := OS.get_environment("HOME")
				if home.is_empty():
					return ""
				xdg = home + "/.config"
			return xdg + "/visual_gasic/recent_projects.cfg"


## Append the current project to the cross-project recent list (or move
## it to the front if already present).  No-op if the project is the
## bundled "welcome shell" or path resolution fails.
func _record_recent_vg_project() -> void:
	var path: String = ProjectSettings.globalize_path("res://")
	if path.is_empty():
		return
	if path.ends_with("/"):
		path = path.substr(0, path.length() - 1)
	# Skip the bundled welcome shell — it's not a "real" user project.
	if path.ends_with("/welcome_shell"):
		return
	var name: String = ProjectSettings.get_setting("application/config/name", "")
	if typeof(name) != TYPE_STRING:
		name = ""
	if name.is_empty():
		name = path.get_file()

	var ini: String = _vg_recent_projects_path()
	if ini.is_empty():
		return
	DirAccess.make_dir_recursive_absolute(ini.get_base_dir())

	var cfg := ConfigFile.new()
	cfg.load(ini)  # ok if missing
	var recent: Array = cfg.get_value("recent", "projects", [])
	if typeof(recent) != TYPE_ARRAY:
		recent = []
	# Move-to-front semantics, dedup on path.
	var pruned: Array = [{"path": path, "name": name, "ts": int(Time.get_unix_time_from_system())}]
	for entry in recent:
		if typeof(entry) != TYPE_DICTIONARY:
			continue
		if str(entry.get("path", "")) == path:
			continue
		pruned.append(entry)
	# Cap at 16 entries to keep the welcome window snappy.
	if pruned.size() > 16:
		pruned.resize(16)
	cfg.set_value("recent", "projects", pruned)
	cfg.save(ini)


## Path to the welcome-shell handoff marker. Welcome shell creates this
## just before forking Godot; the spawned IDE deletes it from its
## `_enter_tree` so the shell knows when to drop its loading splash.
func _vg_launching_flag_path() -> String:
	var recent := _vg_recent_projects_path()
	if recent.is_empty():
		return ""
	return recent.get_base_dir() + "/launching.flag"


func _clear_vg_launching_flag() -> void:
	var p := _vg_launching_flag_path()
	if p.is_empty() or not FileAccess.file_exists(p):
		return
	DirAccess.remove_absolute(p)
	# Make sure we're foregrounded once the welcome shell drops its
	# fullscreen cover splash — otherwise some window managers leave
	# focus on the (now-quitting) welcome window for a beat.
	DisplayServer.window_move_to_foreground()

func _on_tweak_ai_edit_requested(request: Dictionary) -> void:
	# Game's tweak overlay asked us to pre-fill vg_ai_help with a structured
	# edit prompt. request = { target_id, label, requests: [ { action, target,
	# property, old_value, new_value, file, instruction } ] }
	# Bring the editor window to the foreground so the AI panel is visible
	# even when the running game window is covering it on single-monitor setups.
	DisplayServer.window_move_to_foreground()
	var reqs: Array = request.get("requests", [])
	if reqs.is_empty():
		return
	var lines: Array = []
	lines.append("# Tweak Overlay edit request")
	lines.append("Target: %s" % str(request.get("label", request.get("target_id", "?"))))
	for r in reqs:
		var prop := str(r.get("property", "?"))
		var ov = r.get("old_value", "")
		var nv = r.get("new_value", "")
		var file := str(r.get("file", ""))
		var instr := str(r.get("instruction", ""))
		lines.append("")
		lines.append("- Property: `%s`" % prop)
		lines.append("- File: `%s`" % file)
		lines.append("- Old value: `%s`" % str(ov))
		lines.append("- New value: `%s`" % str(nv))
		if not instr.is_empty():
			lines.append("- Note: %s" % instr)
	lines.append("")
	lines.append("Please update the source so this change persists, or explain why it can't be applied automatically.")
	var prompt := "\n".join(lines)
	_prefill_ai_help_panel(prompt)

func _prefill_ai_help_panel(prompt: String) -> void:
	var panel: Object = _ai_help_panel
	if panel == null or not is_instance_valid(panel):
		# AI panel hasn't been built yet — retry shortly.
		var t := get_tree().create_timer(0.5)
		t.timeout.connect(_prefill_ai_help_panel.bind(prompt), CONNECT_ONE_SHOT)
		return
	if not ("_input" in panel) or not is_instance_valid(panel.get("_input")):
		var t2 := get_tree().create_timer(0.5)
		t2.timeout.connect(_prefill_ai_help_panel.bind(prompt), CONNECT_ONE_SHOT)
		return
	var input = panel.get("_input")
	if input.has_method("set_text"):
		input.set_text(prompt)
	elif "text" in input:
		input.text = prompt
	# Surface the Vibe Code tab so the user doesn't have to switch manually.
	# Defer so layout has settled and any concurrent focus calls (immediate,
	# output, etc.) don't immediately overwrite our selection.
	_focus_ai_help_panel_deferred(panel)
	if "visible" in panel:
		panel.visible = true
	if is_instance_valid(input) and input.has_method("grab_focus"):
		input.grab_focus()

func _focus_ai_help_panel_deferred(panel: Control) -> void:
	if not is_instance_valid(panel):
		return
	# Walk up to find the panel's TabContainer parent and set current_tab.
	var node: Node = panel
	var tabs: TabContainer = null
	while node != null:
		if node is TabContainer:
			tabs = node
			break
		node = node.get_parent()
	if tabs != null:
		var target: Node = panel
		while target != null and target.get_parent() != tabs:
			target = target.get_parent()
		if target != null:
			var idx := target.get_index()
			tabs.current_tab = idx
			tabs.call_deferred("set_current_tab", idx)
			return
	# Fallback: search by tab name on the embedded editor's bottom tabs.
	if is_instance_valid(_embedded_code_editor) and "_bottom_tabs" in _embedded_code_editor:
		var bt = _embedded_code_editor.get("_bottom_tabs")
		if bt is TabContainer:
			for i in range((bt as TabContainer).get_tab_count()):
				if (bt as TabContainer).get_tab_title(i) == "Vibe Code":
					(bt as TabContainer).current_tab = i
					(bt as TabContainer).call_deferred("set_current_tab", i)
					return
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_bottom_tab"):
		_embedded_code_editor.call_deferred("focus_bottom_tab", panel)

## describing what the user wants Narcea to build, prefill the AI panel's
## prompt input with it and surface a status message. The seed file is
## renamed to `.narcea_seed.consumed` so this fires only once.
func _consume_narcea_seed_if_present() -> void:
	var seed_path := "res://narcea_seed.txt"
	if not FileAccess.file_exists(seed_path):
		return
	var f := FileAccess.open(seed_path, FileAccess.READ)
	if f == null:
		return
	var text := f.get_as_text()
	f.close()
	if text.strip_edges().is_empty():
		return
	# Locate the AI help panel — it's parked on `self` as `_ai_help_panel`
	# until the IDE layout embeds it into the bottom tabs. Wait until both
	# the input field AND the send button have been constructed (they are
	# created in the panel's _ready), otherwise auto-send will be a no-op.
	var panel: Object = null
	if "_ai_help_panel" in self:
		panel = get("_ai_help_panel")
	var ready := panel != null and is_instance_valid(panel) \
		and "_input" in panel and is_instance_valid(panel.get("_input")) \
		and "_send_btn" in panel and is_instance_valid(panel.get("_send_btn"))
	# Also require that the panel has been embedded into the IDE's bottom
	# tab bar — otherwise focus_bottom_tab() will index out of bounds AND
	# the subsequent reparent triggers _reinit_after_reparent which wipes
	# `_ollama_available`, killing any in-flight auto-send.
	var embedded := false
	if ready and panel is Node:
		embedded = (panel as Node).get_parent() != self and is_instance_valid(_embedded_code_editor)
	if not (ready and embedded):
		# AI panel not built/embedded yet — try again in 500ms.
		var t := get_tree().create_timer(0.5)
		t.timeout.connect(_consume_narcea_seed_if_present, CONNECT_ONE_SHOT)
		return

	# Force the Narcea persona — she's the only one that emits
	# `vg-project-spec` blocks, which is what scaffolds the project.
	if "_persona_id" in panel:
		panel.set("_persona_id", "narcea")
		if panel.has_method("_apply_persona_voice"):
			panel.call("_apply_persona_voice")

	# Honor the AI provider + model the user chose in the welcome shell.
	# The welcome dialog writes them into project.godot's [vg] section so
	# the IDE picks up the user's intent on first open instead of falling
	# back to whatever the centrally-saved preferred provider was.
	var seed_provider := ""
	var seed_model := ""
	if ProjectSettings.has_setting("vg/narcea_provider"):
		seed_provider = str(ProjectSettings.get_setting("vg/narcea_provider", ""))
	if ProjectSettings.has_setting("vg/narcea_model"):
		seed_model = str(ProjectSettings.get_setting("vg/narcea_model", ""))
	if not seed_provider.is_empty() and "_provider_id" in panel:
		var providers_script = load("res://addons/visual_gasic/vg_ai_providers.gd")
		var pinfo = providers_script.find_provider(seed_provider) if providers_script else null
		if pinfo != null:
			panel.set("_provider_id", seed_provider)
			panel.set("_provider_info", pinfo)
			if not seed_model.is_empty() and seed_model in pinfo.models:
				panel.set("_current_model", seed_model)
			else:
				panel.set("_current_model", pinfo.default_model)
			# Re-activate so _ollama_available, model dropdown, etc. all
			# reflect the new selection before we fire _on_send.
			if panel.has_method("_update_model_dropdown"):
				panel.call("_update_model_dropdown")
			if panel.has_method("_activate_provider"):
				panel.call("_activate_provider")

	# Stuff the seed into the input field and fire send.
	var input_field: Object = panel.get("_input")
	# Wrap the user's description with explicit instructions so Narcea
	# scaffolds in place (the welcome shell already created an empty
	# project for her). Without `subdir: "."` the spec applier defaults
	# to `res://ai_projects/<name>/`, which would nest the game inside
	# this fresh shell — see vg_ai_project_spec.gd::project_root.
	var proj_name := str(ProjectSettings.get_setting("application/config/name", "Project"))
	var augmented := \
		"PROJECT GENERATION REQUEST — strict format.\n" + \
		"\n" + \
		"Reply with ONE fenced ```vg-project-spec``` JSON block and NOTHING ELSE.\n" + \
		"Do not write prose explanations, do not paste raw VG code outside the\n" + \
		"block, do not narrate. The IDE will parse the block and scaffold the\n" + \
		"entire project for the user.\n" + \
		"\n" + \
		"Required JSON shape:\n" + \
		"```vg-project-spec\n" + \
		"{\n" + \
		"  \"project_name\": \"" + proj_name + "\",\n" + \
		"  \"subdir\": \".\",\n" + \
		"  \"main_scene\": \"<FormName>.tscn\",\n" + \
		"  \"forms\": [ { \"form_name\": \"...\", \"auto_events\": true, \"controls\": [...] } ],\n" + \
		"  \"files\": [ { \"path\": \"<FormName>.vg\", \"source\": \"' Visual Gasic Form Script\\nOption Explicit\\n...\" } ]\n" + \
		"}\n" + \
		"```\n" + \
		"\n" + \
		"Hard rules:\n" + \
		"  • subdir MUST be \".\" (single dot) so files land at this project's root.\n" + \
		"  • Replace any existing Module1.vg by including a file with that name\n" + \
		"    OR by setting main_scene to a form .tscn instead.\n" + \
		"  • All .vg sources use VB6/VG syntax: Sub/End Sub, Dim, & for concat,\n" + \
		"    Option Explicit at the top of new files. NEVER GDScript.\n" + \
		"  • Forms with auto_events: true get event-handler stubs auto-generated;\n" + \
		"    fill them in with real logic in the matching .vg file.\n" + \
		"  • Timer controls (e.g. Timer1) use VB6 idioms ONLY:\n" + \
		"      Timer1.Interval = 16          ' milliseconds (NOT WaitTime/seconds)\n" + \
		"      Timer1.Enabled  = True        ' starts/stops the timer (NOT .Start/.Stop)\n" + \
		"      Sub Timer1_Timer()            ' event handler — fires every Interval ms\n" + \
		"    Inside the handler, derive delta from Interval: `delta = Timer1.Interval / 1000.0`.\n" + \
		"  • Position/size controls use VB6 properties — NEVER `.position.x` / `.position.y`:\n" + \
		"      ctrl.Left   ' X position in pixels (read/write)\n" + \
		"      ctrl.Top    ' Y position in pixels (read/write)\n" + \
		"      ctrl.Width  ' width in pixels\n" + \
		"      ctrl.Height ' height in pixels\n" + \
		"    Writing `ctrl.position.x = N` SILENTLY FAILS (Vector2 is a value type).\n" + \
		"  • Label text uses .Caption (not .text): `lblScore.Caption = CStr(score)`.\n" + \
		"  • Input checks: `If Input.IsKeyPressed(KEY_W) Then ...` (VG built-in,\n" + \
		"    keys are KEY_W, KEY_S, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_SPACE, etc.).\n" + \
		"  • Random: `Rnd()` returns 0..1; seed once with `Randomize` if needed.\n" + \
		"  • Keep total files ≤ 6 so the diff dialog stays usable.\n" + \
		"\n" + \
		"USER DESCRIPTION:\n" + text
	input_field.set("text", augmented)
	print("[VisualGasic] Narcea seed loaded into AI panel (%d chars) — auto-sending." % augmented.length())
	_flash_status_message("🌿 Narcea is drafting your project — see the AI panel")

	# Make the AI panel visible / focused so the user sees the response
	# stream in. Prefer the embedded code editor's bottom-tab API (this is
	# the same call site used by the Exception Assistant) and fall back to
	# the legacy layout-manager hook for older configurations.
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_bottom_tab"):
		_embedded_code_editor.focus_bottom_tab(panel)
	elif "_layout_manager" in self and is_instance_valid(get("_layout_manager")):
		var lm = get("_layout_manager")
		if lm.has_method("focus_ai_panel"):
			lm.call("focus_ai_panel")
	if panel.has_method("set"):
		panel.set("visible", true)

	# Wait for the active AI provider to finish activating before firing
	# `_on_send`. Without this guard the deferred call races the panel's
	# `_enter_tree → _reinit_after_reparent → _activate_provider` chain
	# and lands while `_ollama_available` is still false — which makes
	# `_send_query` print "Provider not ready" and silently drop the
	# prompt. (User had to open/close the API key dialog to recover.)
	var avail: bool = false
	if "_ollama_available" in panel:
		avail = bool(panel.get("_ollama_available"))
	if not avail:
		# Re-activate now (cheap, idempotent for cloud providers) and
		# retry shortly. Don't rename the seed file yet — if we never
		# converge we want a chance to surface an error to the user.
		if panel.has_method("_activate_provider"):
			panel.call_deferred("_activate_provider")
		var t2 := get_tree().create_timer(0.5)
		t2.timeout.connect(_consume_narcea_seed_if_present, CONNECT_ONE_SHOT)
		return

	# Auto-send. _on_send reads from `_input.text` so the prefill above
	# carries through.
	if panel.has_method("_on_send"):
		panel.call_deferred("_on_send")

	# Move aside so we don't re-consume on subsequent opens.
	var consumed := "res://.narcea_seed.consumed"
	DirAccess.rename_absolute(ProjectSettings.globalize_path(seed_path), ProjectSettings.globalize_path(consumed))


## Compute the absolute path to Godot's `app_userdata/<project>/` directory
## for an arbitrary project name, mirroring Godot's own conventions per OS.
func _godot_user_data_dir_for(project_display_name: String) -> String:
	var name := project_display_name.strip_edges()
	if name.is_empty():
		return ""
	match OS.get_name():
		"Windows", "UWP":
			var appdata := OS.get_environment("APPDATA")
			if appdata.is_empty():
				return ""
			return appdata + "/Godot/app_userdata/" + name
		"macOS":
			var home_mac := OS.get_environment("HOME")
			if home_mac.is_empty():
				return ""
			return home_mac + "/Library/Application Support/Godot/app_userdata/" + name
		_:  # Linux / *BSD
			var xdg := OS.get_environment("XDG_DATA_HOME")
			if xdg.is_empty():
				var home := OS.get_environment("HOME")
				if home.is_empty():
					return ""
				xdg = home + "/.local/share"
			return xdg + "/godot/app_userdata/" + name


## Copy this project's vg_ai_keys.cfg into the brand-new project's
## user:// dir so the user doesn't have to re-paste API keys.  No-op
## when the source has no keys yet.
func _copy_ai_keys_to_new_project(new_project_display_name: String) -> void:
	var src_keys: String = OS.get_user_data_dir() + "/vg_ai_keys.cfg"
	if not FileAccess.file_exists(src_keys):
		return
	var dst_dir: String = _godot_user_data_dir_for(new_project_display_name)
	if dst_dir.is_empty():
		push_warning("[VisualGasic] Could not resolve user-data dir for '%s' — AI keys not copied" % new_project_display_name)
		return
	var mk_err: int = DirAccess.make_dir_recursive_absolute(dst_dir)
	if mk_err != OK and mk_err != ERR_ALREADY_EXISTS:
		push_warning("[VisualGasic] Could not create '%s' (err %d) — AI keys not copied" % [dst_dir, mk_err])
		return
	var dst_keys: String = dst_dir + "/vg_ai_keys.cfg"
	var cp_err: int = DirAccess.copy_absolute(src_keys, dst_keys)
	if cp_err != OK:
		push_warning("[VisualGasic] Failed to copy AI keys to %s (err %d)" % [dst_keys, cp_err])
		return
	# Tighten perms on POSIX (best-effort; chmod isn't exposed via DirAccess
	# so we shell out only if available).
	if OS.get_name() in ["Linux", "FreeBSD", "macOS"]:
		var rc: int = OS.execute("chmod", ["600", dst_keys])
		if rc != 0:
			pass  # Non-fatal — file is still copied.
	print("[VisualGasic] Copied AI keys to: " + dst_keys)


## Handle renaming a form: rename .tscn, .vg, .vg.uid files on disk,
## update form_path in C++, close old scene tab, and reload from new path.
## Called by simple_inspector.gd when the user edits the form (Name)/Caption.
func handle_form_rename(old_name: String, new_name: String) -> bool:
	if not is_instance_valid(_form_designer):
		push_warning("[VisualGasic] handle_form_rename: no FormDesigner")
		return false
	var old_path: String = _form_designer.get_form_path()
	if old_path.is_empty():
		# No file on disk yet — nothing to rename; just let the name change happen
		return true
	var dir_prefix: String = old_path.get_base_dir()
	if not dir_prefix.ends_with("/"):
		dir_prefix += "/"
	var new_tscn: String = dir_prefix + new_name + ".tscn"
	var old_vg: String = old_path.get_basename() + ".vg"
	var new_vg: String = dir_prefix + new_name + ".vg"
	var old_uid: String = old_vg + ".uid"
	var new_uid: String = new_vg + ".uid"

	# Prevent overwriting an existing different form
	if old_path != new_tscn and FileAccess.file_exists(new_tscn):
		push_warning("[VisualGasic] Cannot rename — '", new_tscn, "' already exists")
		return false

	print("[VisualGasic] Renaming form: ", old_path, " → ", new_tscn)
	var da := DirAccess.open(dir_prefix)
	if not da:
		push_warning("[VisualGasic] Cannot access directory: ", dir_prefix)
		return false

	# Close the old scene in the editor before renaming
	var scene_root = EditorInterface.get_edited_scene_root()
	if scene_root and scene_root.scene_file_path == old_path:
		# We'll reopen at the new path after rename
		pass

	# Rename .vg first (so the .tscn can reference it)
	if FileAccess.file_exists(old_vg) and old_vg != new_vg:
		var err = da.rename(old_vg, new_vg)
		if err != OK:
			push_warning("[VisualGasic] Failed to rename .vg: ", old_vg, " → ", new_vg, " (error ", err, ")")
	# Rename .vg.uid
	if FileAccess.file_exists(old_uid) and old_uid != new_uid:
		da.rename(old_uid, new_uid)

	# Tell Godot's filesystem to rescan so the UID cache picks up the renamed .vg
	EditorInterface.get_resource_filesystem().scan()

	# Now save the form to the NEW .tscn path (this updates form_path in C++,
	# writes the new .tscn with correct VG script reference + UID, and creates
	# the .vg file if it doesn't exist yet).
	_form_designer.set_form_name(new_name)
	_form_designer.save_form_as(new_tscn)
	_strip_empty_menubar_from_tscn(new_tscn)

	# Safety: ensure the .tscn has the VG script UID.  The C++ serializer uses
	# ResourceLoader.get_resource_uid() which may miss newly-renamed files.
	# If the .uid file exists, patch the .tscn so Godot can always resolve it.
	_ensure_tscn_script_uid(new_tscn, new_vg, new_uid)

	# Remove the old .tscn if it's different from the new one
	if old_path != new_tscn and FileAccess.file_exists(old_path):
		da.remove(old_path)
		print("[VisualGasic] Removed old .tscn: ", old_path)
	# Remove the old .vg if still lingering (save_form_as may have recreated it)
	if old_vg != new_vg and FileAccess.file_exists(old_vg):
		da.remove(old_vg)

	# Tell Godot's editor to close the old scene tab and open the new one
	if scene_root and scene_root.scene_file_path == old_path:
		# Reload will fail on old path, so open the new file instead
		EditorInterface.open_scene_from_path(new_tscn)
	elif FileAccess.file_exists(new_tscn):
		EditorInterface.open_scene_from_path(new_tscn)

	# Re-sync the form designer from the new path
	_form_designer.open_form(new_tscn)
	_fixup_form_size_from_tscn(new_tscn)

	# Update the editor layout config so next restart opens the right file
	var config = get_editor_interface().get_editor_settings()
	# Also update our plugin-level cached path
	print("[VisualGasic] Form renamed successfully: ", old_name, " → ", new_name, " (", new_tscn, ")")
	return true

## Ensure the .tscn file's first ext_resource (the VG script) has a uid="..." attribute.
## The C++ serializer uses ResourceLoader.get_resource_uid() which may return -1 for
## freshly-renamed files.  We read the UID from the .uid sidecar and patch the .tscn.
func _ensure_tscn_script_uid(tscn_path: String, vg_path: String, uid_path: String) -> void:
	if not FileAccess.file_exists(uid_path):
		return  # No .uid file — nothing we can do
	var uid_text: String = FileAccess.get_file_as_string(uid_path).strip_edges()
	if uid_text.is_empty() or not uid_text.begins_with("uid://"):
		return

	if not FileAccess.file_exists(tscn_path):
		return
	var tscn_text: String = FileAccess.get_file_as_string(tscn_path)
	# Check if the first ext_resource already has a uid
	# Pattern: [ext_resource type="Script" path="res://Foo.vg" id="1"]  (no uid)
	var vg_basename: String = vg_path.get_file()
	var needle: String = 'type="Script" path="' + vg_path + '" id="1"'
	var needle_with_uid: String = 'uid="' + uid_text + '" path="' + vg_path + '"'
	if needle_with_uid in tscn_text:
		return  # Already has the correct UID

	# Missing UID — patch it in
	var patched: String = tscn_text.replace(needle, 'type="Script" uid="' + uid_text + '" path="' + vg_path + '" id="1"')
	if patched != tscn_text:
		var f = FileAccess.open(tscn_path, FileAccess.WRITE)
		if f:
			f.store_string(patched)
			f = null  # close
			print("[VisualGasic] Patched UID into .tscn: ", uid_text)

## Strip the auto-generated empty MenuBar from a .tscn file on disk.
## The old C++ _serialize_to_tscn() unconditionally adds a MainMenu MenuBar
## with empty mnuFile/mnuEdit PopupMenus to every form.  This function reads
## the .tscn, detects those nodes, removes them (and the menu_bar_helper.gd
## ext_resource if it's only used for that), and writes the file back.
## This is a COMPATIBILITY FIX — once the user restarts Godot with the new
## .so, this function will be a harmless no-op because the C++ code no longer
## emits MenuBar for blank forms.
static func _strip_empty_menubar_from_tscn(tscn_path: String) -> void:
	var fa = FileAccess.open(tscn_path, FileAccess.READ)
	if not fa:
		return
	var text = fa.get_as_text()
	fa = null
	
	# Quick check: if there's no MainMenu node, nothing to do
	if text.find("[node name=\"MainMenu\"") < 0:
		return
	
	# Check if there are any real menu items (populated PopupMenus)
	# A PopupMenu child of MainMenu is any node with parent="MainMenu"
	# We only strip if ALL such children have zero content (no properties beyond the header)
	var has_menu_items := false
	var lines = text.split("\n")
	var in_menu_child := false
	for line in lines:
		var stripped = line.strip_edges()
		# Detect any PopupMenu node that is a child of MainMenu
		if stripped.begins_with("[node ") and "parent=\"MainMenu\"" in stripped and "type=\"PopupMenu\"" in stripped:
			in_menu_child = true
			continue
		if in_menu_child and stripped.begins_with("["):
			in_menu_child = false  # hit next node section
		if in_menu_child and not stripped.is_empty() and not stripped.begins_with("["):
			# PopupMenu has actual properties = user added items
			has_menu_items = true
			break
	
	if has_menu_items:
		return  # Real menu content, keep it
	
	# Strip the MainMenu and ALL its child nodes, plus the menu_bar_helper ext_resource
	var result_lines: PackedStringArray = []
	var menu_helper_id := ""
	var skip_until_next_node := false
	
	for line in lines:
		var stripped = line.strip_edges()
		
		# Detect and remove menu_bar_helper.gd ext_resource
		if stripped.begins_with("[ext_resource") and "menu_bar_helper.gd" in stripped:
			# Extract the id for later reference
			var id_pos = stripped.find("id=\"")
			if id_pos >= 0:
				var id_start = id_pos + 4
				var id_end = stripped.find("\"", id_start)
				if id_end >= 0:
					menu_helper_id = stripped.substr(id_start, id_end - id_start)
			continue  # Skip this line
		
		# Skip MainMenu node block
		if stripped.begins_with("[node name=\"MainMenu\""):
			skip_until_next_node = true
			continue
		# Skip any child node of MainMenu (PopupMenu children)
		if stripped.begins_with("[node ") and "parent=\"MainMenu\"" in stripped:
			skip_until_next_node = true
			continue
		
		if skip_until_next_node:
			if stripped.begins_with("[node ") or stripped.begins_with("[connection "):
				# Check if THIS node is also a MainMenu child before stopping skip
				if "parent=\"MainMenu\"" in stripped:
					continue  # Still a MainMenu child, keep skipping
				skip_until_next_node = false
				result_lines.append(line)
			# else skip this line (part of the menu node block)
			continue
		
		result_lines.append(line)
	
	var new_text = "\n".join(result_lines)
	
	# Fix load_steps count (we removed 1 ext_resource)
	if not menu_helper_id.is_empty():
		var re_steps = RegEx.new()
		re_steps.compile("load_steps=(\\d+)")
		var m = re_steps.search(new_text)
		if m:
			var old_count = m.get_string(1).to_int()
			new_text = new_text.replace("load_steps=" + m.get_string(1), "load_steps=" + str(old_count - 1))
	
	var fw = FileAccess.open(tscn_path, FileAccess.WRITE)
	if fw:
		fw.store_string(new_text)
		fw = null
		print("[VG-SYNC] Stripped empty MenuBar from '", tscn_path, "'")

## After the C++ Form Designer writes a .tscn, force Godot to reload it.
## This ensures Godot's in-memory scene tree matches our save, preventing
## Godot from overwriting our .tscn with its stale version on editor close.
func _reload_scene_after_form_save(tscn_path: String) -> void:
	# Strip empty MenuBars that the old C++ serializer may have added
	_strip_empty_menubar_from_tscn(tscn_path)
	print("[VG-SYNC] _reload_scene_after_form_save('", tscn_path, "')")
	if tscn_path.is_empty():
		return
	var scene_root = EditorInterface.get_edited_scene_root()
	if not scene_root:
		return
	# Only reload if this is the currently edited scene
	print("[VG-SYNC]   scene_root.path='", scene_root.scene_file_path, "'  match=", scene_root.scene_file_path == tscn_path)
	if scene_root.scene_file_path != tscn_path:
		return
	# Godot's reload_scene_from_path() silently bails out when
	# EditorNode::is_changing_scene() is true (see editor_interface.cpp).
	# During _make_visible(false) Godot IS mid-scene-change, so both
	# direct calls and call_deferred() run too early.  Use a short
	# SceneTreeTimer so the transition completes before we reload.
	print("[VG-SYNC]   -> scheduling timer reload (0.3s)")
	get_tree().create_timer(0.3).timeout.connect(_force_godot_scene_reload.bind(tscn_path))

func _deferred_reload_scene(tscn_path: String) -> void:
	# Legacy entry point (kept for compatibility).
	_force_godot_scene_reload(tscn_path)

## Deferred helper: opens a form .tscn as a Godot scene tab.
## Used by _set_window_layout() during session restore to ensure the form
## is available for in-memory tree patching by _sync_form_state_to_scene_tree().
func _deferred_open_scene_tab(tscn_path: String) -> void:
	if FileAccess.file_exists(tscn_path):
		if not tscn_path in EditorInterface.get_open_scenes():
			EditorInterface.open_scene_from_path(tscn_path)
			print("[VG-SYNC] Deferred open scene tab: ", tscn_path)

## GDScript safety net: reads the root Window's size from a .tscn text file
## and applies it to the C++ FormDesigner.  This works around a C++ parser bug
## where _parse_tscn() skipped root-node properties (in_node was set false
## before property lines were reached).  The C++ is now fixed, but this
## remains as belt-and-suspenders.
func _fixup_form_size_from_tscn(tscn_path: String) -> void:
	if not is_instance_valid(_form_designer):
		return
	if not FileAccess.file_exists(tscn_path):
		return
	var f = FileAccess.open(tscn_path, FileAccess.READ)
	if not f:
		return
	var in_root_node := false
	while not f.eof_reached():
		var line = f.get_line().strip_edges()
		if line.begins_with("[node "):
			# Root node has no parent= attribute
			if not "parent=" in line:
				in_root_node = true
			else:
				if in_root_node:
					break  # Left root node section
				in_root_node = false
		elif in_root_node and line.begins_with("size = Vector2i("):
			# Parse: size = Vector2i(424, 352)
			var paren_start = line.find("(")
			var paren_end = line.find(")")
			if paren_start >= 0 and paren_end > paren_start:
				var inner = line.substr(paren_start + 1, paren_end - paren_start - 1)
				var parts = inner.split(",")
				if parts.size() >= 2:
					var sz = Vector2i(int(parts[0].strip_edges()), int(parts[1].strip_edges()))
					var current = _form_designer.get_form_size()
					if current != sz:
						_form_designer.set_form_size(sz)
						print("[VG-SYNC] _fixup_form_size_from_tscn: patched form_size ", current, " → ", sz)
					break
		elif in_root_node and line.begins_with("["):
			break  # Next section
	f.close()

## Forces Godot to re-read a .tscn from disk and update its open scene tab.
## The C++ Form Designer writes .tscn files via FileAccess which bypasses
## Godot’s ResourceLoader cache.  A plain reload_scene_from_path() would
## just re-instantiate the stale cached PackedScene.  We must:
##   1. Tell EditorFileSystem the file changed  (update_file)
##   2. Evict the stale PackedScene from the resource cache  (CACHE_MODE_REPLACE)
##   3. Then reload the scene tab  (reload_scene_from_path)
func _force_godot_scene_reload(tscn_path: String) -> void:
	print("[VG-SYNC] _force_godot_scene_reload('", tscn_path, "')")
	# Strip empty MenuBars the old C++ serializer may have injected
	_strip_empty_menubar_from_tscn(tscn_path)
	EditorInterface.get_resource_filesystem().update_file(tscn_path)
	# Evict the stale cached PackedScene — forces ResourceLoader to
	# re-read the file from disk on the next load.
	if ResourceLoader.exists(tscn_path):
		ResourceLoader.load(tscn_path, "PackedScene", ResourceLoader.CACHE_MODE_REPLACE)
	EditorInterface.reload_scene_from_path(tscn_path)
	print("[VG-SYNC]   reload_scene_from_path returned")
	
	# CRITICAL: defer theme application and navigator refresh to next frame.
	# reload_scene_from_path() destroys the old tree and recreates it, and the
	# scene root can be in a "zombie" state (valid reference but mid-reconstruction).
	# Accessing it immediately causes BadWindow errors on X11 when trying to
	# manipulate UI elements/windows that are still being destroyed.
	# See: /memories/repo/godot-editor-scene-root.md § "The root becomes a zombie"
	call_deferred("_deferred_post_scene_reload_tasks", tscn_path)

## Patches Godot's in-memory scene tree to match the C++ FormDesigner state.
## This is CRITICAL because Godot's own scene saver writes the in-memory tree
## to disk when the editor closes.  If the tree is stale (e.g. because
## reload_scene_from_path() silently failed during a save cycle), Godot
## overwrites our correct .tscn with old values.
##
## By directly setting Window.size, _FormBackground offsets, and each child
## Deferred task runner: applies VB6 theme and refreshes navigator after scene reload.
## Called via call_deferred to allow the scene tree to fully reconstruct after
## reload_scene_from_path() completes. This prevents BadWindow X11 errors that
## occur when accessing the reloaded scene immediately.
func _deferred_post_scene_reload_tasks(tscn_path: String) -> void:
	# Verify the scene root is ready (not still mid-reconstruction)
	var _sr = EditorInterface.get_edited_scene_root()
	if not _sr:
		print("[VG-SYNC]   Scene root not found after reload")
		return
	
	# Debug log the scene structure
	print("[VG-SYNC]   scene now has ", _sr.get_child_count(), " children  path='", _sr.scene_file_path, "'")
	for _ci in _sr.get_child_count():
		print("[VG-SYNC]     child[", _ci, "] = ", _sr.get_child(_ci).name, " (", _sr.get_child(_ci).get_class(), ")")
	
	# SAFE: Apply VB6 Classic Theme to the freshly-reloaded scene root.
	# The reload destroys the old tree and recreates from disk, so any
	# previously-applied theme is lost.  Force-apply unconditionally.
	_force_apply_vb6_theme_to_scene_root()

	# SAFE: Refresh the Code Navigator now that the scene root is guaranteed valid.
	# (The navigator refresh on screen-change fires before open_scene_from_path
	# resolves, so get_edited_scene_root() is null at that point.  This call
	# runs after the reload completes and the root is available.)
	var _nav = _get_navigator()
	if _nav:
		_nav.refresh_objects()
	
	print("[VG-SYNC]   Post-reload tasks completed")

## control's offsets, we guarantee the in-memory tree always matches C++.
func _sync_form_state_to_scene_tree() -> void:
	if not is_instance_valid(_form_designer):
		return
	var fp = _form_designer.get_form_path()
	if fp.is_empty():
		return
	var scene_root = EditorInterface.get_edited_scene_root()
	if not scene_root:
		return
	if scene_root.scene_file_path != fp:
		# The form is not the active scene tab — we can only patch the active
		# tab's tree.  Changes are safe in C++ memory and will be written on
		# the next explicit save.
		return

	# ── Sync form size ──
	var fd_size: Vector2i = _form_designer.get_form_size()
	if scene_root is Window:
		if scene_root.size != fd_size:
			scene_root.size = fd_size
			print("[VG-SYNC] Patched Window.size → ", fd_size)
	# Also patch the _FormBackground Panel offsets (only if changed)
	var bg = scene_root.get_node_or_null("_FormBackground")
	if bg:
		var new_right := float(fd_size.x)
		var new_bottom := float(fd_size.y)
		if not is_equal_approx(bg.offset_right, new_right) or not is_equal_approx(bg.offset_bottom, new_bottom):
			bg.offset_right = new_right
			bg.offset_bottom = new_bottom

	# ── Ensure root Control anchors are explicit (prevents null serialization) ──
	# When Godot's ResourceSaver writes the scene, uninitialized anchor/offset
	# properties serialize as "null" in .tscn, which resets floats to 0 and
	# breaks full-rect layouts.  Explicitly setting them prevents this.
	if scene_root is Control and not scene_root is Window:
		if scene_root.anchors_preset == Control.PRESET_FULL_RECT or \
		   (is_equal_approx(scene_root.anchor_right, 1.0) and is_equal_approx(scene_root.anchor_bottom, 1.0)):
			scene_root.anchor_left = 0.0
			scene_root.anchor_top = 0.0
			scene_root.anchor_right = 1.0
			scene_root.anchor_bottom = 1.0
			scene_root.offset_left = 0.0
			scene_root.offset_top = 0.0
			scene_root.offset_right = 0.0
			scene_root.offset_bottom = 0.0

	# ── Sync each child control's position + size (only if changed) ──
	var ctrl_count = _form_designer.get_control_count()
	for i in ctrl_count:
		var info: Dictionary = _form_designer.get_control_info(i)
		var ctrl_name: String = info.get("name", "")
		if ctrl_name.is_empty():
			continue
		var child = scene_root.get_node_or_null(ctrl_name)
		if not child or not child is Control:
			continue
		var r: Rect2 = info.get("rect", Rect2())
		var new_left   := r.position.x
		var new_top    := r.position.y
		var new_right  := r.position.x + r.size.x
		var new_bottom := r.position.y + r.size.y
		if not is_equal_approx(child.offset_left, new_left) or \
		   not is_equal_approx(child.offset_top, new_top) or \
		   not is_equal_approx(child.offset_right, new_right) or \
		   not is_equal_approx(child.offset_bottom, new_bottom):
			child.offset_left   = new_left
			child.offset_top    = new_top
			child.offset_right  = new_right
			child.offset_bottom = new_bottom
		# Sync text/caption (only if changed)
		var text_val = info.get("text", "")
		if child.has_method("set_text") and not text_val.is_empty():
			if child.get("text") != text_val:
				child.set("text", text_val)

func _on_vb6_edit_menu(id: int) -> void:
	# Code editor actions (Find, Replace, Comment, Bookmarks, Indent)
	if id >= 30:
		var ce: CodeEdit = _get_active_code_edit()
		if not ce:
			return
		match id:
			30: # Find
				_show_find_replace_bar(false)
			31: # Replace
				_show_find_replace_bar(true)
			32: # Comment Lines
				_comment_selected_lines(ce)
			33: # Uncomment Lines
				_uncomment_selected_lines(ce)
			34: # Wrap in Comment Block
				if ce.has_method("wrap_comment_block"):
					ce.wrap_comment_block()
			40: # Indent
				_indent_selected_lines(ce)
			41: # Outdent
				_outdent_selected_lines(ce)
			50: # Toggle Bookmark
				_toggle_bookmark(ce)
			51: # Next Bookmark
				_goto_next_bookmark(ce)
			52: # Previous Bookmark
				_goto_prev_bookmark(ce)
			53: # Clear All Bookmarks
				_clear_all_bookmarks(ce)
		return
	# Form Designer actions
	if not _form_designer:
		return
	match id:
		0:
			_form_designer.undo()
			_flash_status_message("Undo")
		1:
			_form_designer.redo()
			_flash_status_message("Redo")
		10: _form_designer.cut()
		11: _form_designer.copy()
		12: _form_designer.paste()
		13: _form_designer.remove_selected()
		20: _form_designer.select_all()

func _on_vb6_view_menu(id: int) -> void:
	match id:
		0: # Code view — open embedded code editor (VB6 style)
			_on_view_code()
		1: # Object view — switch back to Form Designer canvas
			_on_view_object()
		10: pass # Toolbox — already visible
		11: pass # Project Explorer — already visible
		12: pass # Properties — already visible
		13: # Immediate Window — switch to code view and focus Immediate tab
			if is_instance_valid(_embedded_code_editor):
				if not _embedded_code_editor.visible:
					_on_view_code()
				if _embedded_code_editor.has_method("focus_immediate"):
					_embedded_code_editor.focus_immediate()
		20: # 3D Scene Editor
			_on_3d_view_pressed()
		21: # 2D Scene Editor
			_on_2d_view_pressed()
		22: # Sprite Editor
			_on_sprite_view_pressed()
		30: # Plugins — activate AGCK (or first available plugin)
			if _vg_plugin_manager:
				var ids = _vg_plugin_manager.get_plugin_ids()
				if ids.size() > 0:
					_vg_plugin_manager.activate_plugin(ids[0])
				else:
					_flash_status_message("No plugins installed. Add plugins to addons/visual_gasic/plugins/")

func _on_vb6_project_menu(id: int) -> void:
	match id:
		0: _on_add_form()
		1: _on_new_module()
		20: _show_first_run_dialog()
		10: _on_proj_props()
		11: _on_components()


## Re-evaluates the Project menu just before it opens, disabling items
## that only make sense when the Form Designer is enabled (Add Form,
## Add Module, Components). Project Properties is always available.
## Greying out (rather than hiding) keeps the menu layout stable and
## hints at the toggle without surprising users.
func _refresh_vb6_project_menu(project_menu: PopupMenu) -> void:
	if not is_instance_valid(project_menu):
		return
	var enabled := true
	if ProjectSettings.has_setting("vg/form_designer_enabled"):
		enabled = bool(ProjectSettings.get_setting("vg/form_designer_enabled", true))
	# IDs assigned in _build_vb6_menubar above.
	for item_id in [0, 1, 11]:
		var idx := project_menu.get_item_index(item_id)
		if idx >= 0:
			project_menu.set_item_disabled(idx, not enabled)

func _on_vb6_format_menu(id: int) -> void:
	if not _form_designer:
		return
	match id:
		0: _form_designer.align_left()
		1: _form_designer.align_right()
		2: _form_designer.align_top()
		3: _form_designer.align_bottom()
		10: _form_designer.align_center_h()
		11: _form_designer.align_center_v()
		20: _form_designer.make_same_width()
		21: _form_designer.make_same_height()
		22:
			_form_designer.make_same_width()
			_form_designer.make_same_height()
		30: # Bring to Front
			_format_bring_to_front()
		31: # Send to Back
			_format_send_to_back()
		40: # Lock Controls toggle
			_flash_status_message("Use right-click → Lock Position on individual controls")
		50: # Space Equally Horizontal
			_format_space_equally_h()
		51: # Space Equally Vertical
			_format_space_equally_v()
		52: # Size to Grid
			_format_size_to_grid()
		53: # Center in Form Horizontal
			_format_center_in_form_h()
		54: # Center in Form Vertical
			_format_center_in_form_v()

func _on_vb6_debug_menu(id: int) -> void:
	match id:
		0:
			_log_output("▶ Running main scene...", Color(0.0, 0.4, 0.0))
			# Flush code buffer to disk so running game uses latest edits.
			if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("flush_for_run"):
				_embedded_code_editor.flush_for_run()
			EditorInterface.play_main_scene()
			if is_instance_valid(immediate_window) and immediate_window.has_method("set_debug_active"):
				immediate_window.set_debug_active(true, false)
		1:
			_log_output("▶ Running current scene...", Color(0.0, 0.4, 0.0))
			if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("flush_for_run"):
				_embedded_code_editor.flush_for_run()
			EditorInterface.play_current_scene()
			if is_instance_valid(immediate_window) and immediate_window.has_method("set_debug_active"):
				immediate_window.set_debug_active(true, false)
		2:
			# VB6-style Break — pause at next statement
			_log_output("⏸ Break requested...", Color(0.8, 0.6, 0.0))
			if is_instance_valid(debugger_plugin) and debugger_plugin.has_method("debug_break"):
				debugger_plugin.debug_break()
		10:
			_log_output("■ Stopped.", Color(0.5, 0.0, 0.0))
			EditorInterface.stop_playing_scene()
			if is_instance_valid(immediate_window) and immediate_window.has_method("set_debug_active"):
				immediate_window.set_debug_active(false, false)

func _on_vb6_run_menu(id: int) -> void:
	match id:
		0: # Preview Form
			_log_output("▶ Preview Form...", Color(0.0, 0.3, 0.5))
			# NOTE: the real method is _preview_current_form(with_debug) —
			# form_preview_toolbar.gd has no _on_preview()/_on_preview_debug()/
			# _on_build_pressed(), so the old has_method() guards below always
			# failed silently and these three menu items did nothing at all
			# (found while auditing all dropdown menus for issues, Aug 2026).
			if is_instance_valid(form_preview_toolbar) and form_preview_toolbar.has_method("_preview_current_form"):
				form_preview_toolbar._preview_current_form(false)
		1: # Preview + Debug
			_log_output("▶ Preview + Debug...", Color(0.0, 0.3, 0.5))
			if is_instance_valid(form_preview_toolbar) and form_preview_toolbar.has_method("_preview_current_form"):
				form_preview_toolbar._preview_current_form(true)
		10: # Build
			_do_save_form()
			# Flush the embedded code editor to disk first (Build validates the
			# .vg files that are actually on disk, so unsaved code edits were
			# previously silently ignored — same class of bug as Save All).
			if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("flush_for_run"):
				_embedded_code_editor.flush_for_run()
			_log_output("▶ Building project...", Color(0.0, 0.3, 0.5))
			if is_instance_valid(form_preview_toolbar) and form_preview_toolbar.has_method("_build_project"):
				form_preview_toolbar._build_project()
		11:
			# Save form to disk before running so the game sees latest changes
			_do_save_form()
			# Flush code buffer to disk so running game uses latest edits,
			# but keep dirty flag so editor still shows "unsaved" until Ctrl+S.
			if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("flush_for_run"):
				_embedded_code_editor.flush_for_run()
			_log_output("▶ Run Project...", Color(0.0, 0.4, 0.0))
			EditorInterface.play_main_scene()
			if is_instance_valid(immediate_window) and immediate_window.has_method("set_debug_active"):
				immediate_window.set_debug_active(true, false)

func _on_vb6_tools_menu(id: int) -> void:
	match id:
		0: _on_menu_editor()
		1: _on_tab_order()
		2: _on_obj_browser()
		10: _on_open_snippet_browser()
		11: _on_open_theme_picker()
		12: _on_generate_docs()
		20: _on_new_custom_control()
		21: _on_edit_custom_control()
		30: _on_open_input_map_editor()
		31: _on_open_animation_editor()
		40: _on_hex_editor_menu()

func _on_vb6_window_menu(id: int) -> void:
	match id:
		0, 1: # Tile Horizontally / Tile Vertically — not implemented yet.
			# Previously silent no-ops with zero user feedback (found during a
			# full dropdown-menu audit, Aug 2026); flash a message instead of
			# leaving the user wondering whether the click registered at all.
			_flash_status_message("Window tiling is not implemented yet")
		10: _on_toggle_vb6_layout()

func _on_vb6_addins_menu(id: int) -> void:
	# Both entries currently route to the VG Plugin Manager (View ▸ Plugins…).
	match id:
		0, 1:
			if _vg_plugin_manager:
				var ids = _vg_plugin_manager.get_plugin_ids()
				if ids.size() > 0:
					_vg_plugin_manager.activate_plugin(ids[0])
				else:
					_flash_status_message("No plugins installed. Add plugins to addons/visual_gasic/plugins/")
			else:
				_flash_status_message("Plugin Manager not initialized.")

func _on_vb6_help_menu(id: int) -> void:
	# NOTE: this used to be a duplicated match block (the whole thing ran
	# twice per click), which double-opened the docs URL and would have
	# double-popped any dialog with side effects — found during a full
	# dropdown-menu audit, Aug 2026.
	match id:
		0: OS.shell_open("https://github.com/nickshouse/VisualGasic")
		1: _show_about_dialog()
		2: _show_tip_of_day()

# =============================================================================
# INPUT MAP EDITOR
# =============================================================================
func _on_open_input_map_editor() -> void:
	var InputMapEditor = load("res://addons/visual_gasic/vg_input_map_editor.gd")
	var dialog = InputMapEditor.new()
	EditorInterface.get_base_control().add_child(dialog)
	dialog.popup_centered()

# =============================================================================
# ANIMATION EDITOR
# =============================================================================
func _on_open_animation_editor() -> void:
	var AnimEditor = load("res://addons/visual_gasic/vg_animation_editor.gd")
	var dialog = AnimEditor.new()

	# If 3D editor is active and has a selected node, use it
	if is_instance_valid(_vg_3d_editor) and _vg_3d_editor.visible:
		var sel = _vg_3d_editor.get_selected_node() if _vg_3d_editor.has_method("get_selected_node") else null
		if is_instance_valid(sel):
			dialog.set_target(sel)
	# If 2D editor is active and has a selected node, use it
	elif is_instance_valid(_vg_2d_editor) and _vg_2d_editor.visible:
		var sel = _vg_2d_editor.get_selected_node() if _vg_2d_editor.has_method("get_selected_node") else null
		if is_instance_valid(sel):
			dialog.set_target(sel)

	EditorInterface.get_base_control().add_child(dialog)
	dialog.popup_centered()

# =============================================================================
# MAKE EXE — One-click export
# =============================================================================
var _export_dialog: FileDialog = null
var _export_platform_dialog: AcceptDialog = null
var _export_platform_option: OptionButton = null
## Currently chosen target platform (set by the platform picker dialog).
## One of: "Windows Desktop", "Linux", "macOS", "Web".
var _export_target_platform: String = ""

## Platform metadata: display label, preset name, default file extension,
## default-file template suffix.
const _EXPORT_PLATFORMS: Array = [
	{"label": "Windows  (.exe)",     "preset": "Windows Desktop", "ext": "exe"},
	{"label": "Linux  (.x86_64)",    "preset": "Linux",           "ext": "x86_64"},
	{"label": "macOS  (.zip)",       "preset": "macOS",           "ext": "zip"},
	{"label": "Web  (.html)",        "preset": "Web",             "ext": "html"},
]

func _on_make_exe() -> void:
	# Save everything first
	_do_save_all()
	_show_export_platform_picker()

## Returns the Godot export-templates directory for the running engine version.
## Follows the standard OS-specific paths Godot uses for template lookup.
func _get_templates_dir() -> String:
	var v := Engine.get_version_info()
	var patch: int = v.get("patch", 0)
	var status: String = v.get("status", "stable")
	var ver_dir := "%d.%d.%d.%s" % [v["major"], v["minor"], patch, status]
	var home := OS.get_environment("HOME")
	var os_name := OS.get_name()
	if os_name == "Windows":
		return OS.get_environment("APPDATA") + "/Godot/export_templates/" + ver_dir
	elif os_name == "macOS":
		return home + "/Library/Application Support/Godot/export_templates/" + ver_dir
	return home + "/.local/share/godot/export_templates/" + ver_dir

## Returns the template filenames that Godot expects for a given export preset.
func _required_template_files(preset: String) -> PackedStringArray:
	match preset:
		"Windows Desktop":
			return PackedStringArray(["windows_debug_x86_64.exe", "windows_release_x86_64.exe"])
		"Linux":
			return PackedStringArray(["linux_debug.x86_64", "linux_release.x86_64"])
		"macOS":
			return PackedStringArray(["macos.zip"])
		"Web":
			return PackedStringArray(["web_debug.zip", "web_release.zip"])
	return PackedStringArray()

## Returns true if all required template files for the preset exist on disk.
func _templates_installed(preset: String) -> bool:
	var tdir := _get_templates_dir()
	for f in _required_template_files(preset):
		if not FileAccess.file_exists(tdir + "/" + f):
			return false
	return true

## Shows a ConfirmationDialog asking the user if they want to download + install
## the missing export templates.  On confirmation, starts a background install.
func _prompt_install_templates(preset: String) -> void:
	var v := Engine.get_version_info()
	var patch: int = v.get("patch", 0)
	var ver := "%d.%d.%d.stable" % [v["major"], v["minor"], patch]
	var dlg := ConfirmationDialog.new()
	dlg.title = "Export Templates Missing"
	dlg.ok_button_text = "Download & Install"
	dlg.cancel_button_text = "Cancel"
	var vb := VBoxContainer.new()
	vb.add_theme_constant_override("separation", 8)
	dlg.add_child(vb)
	var msg := Label.new()
	var size_hint: String = ("(Web templates ~60 MB)" if preset == "Web"
		else "(Linux templates ~500 MB; full set ~1.3 GB)")
	msg.text = (
		"Export templates for [%s] are not installed.\n\n"
		+ "Required version: %s\n"
		+ "Location: %s\n\n"
		+ "Download and install export templates now?\n"
		+ size_hint
	) % [preset, ver, _get_templates_dir()]
	msg.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	msg.custom_minimum_size.x = 480
	vb.add_child(msg)
	dlg.confirmed.connect(func(): _install_templates_async(preset, dlg))
	dlg.canceled.connect(dlg.queue_free)
	EditorInterface.get_base_control().add_child(dlg)
	dlg.popup_centered(Vector2i(520, 260))

## Starts a background install of the export templates for *preset*.
## On Linux/macOS this spawns a background Python download + extract.
## On Windows it opens the browser to the GitHub release page.
func _install_templates_async(preset: String, parent_dlg: ConfirmationDialog) -> void:
	parent_dlg.queue_free()
	var v := Engine.get_version_info()
	var patch: int = v.get("patch", 0)
	var ver_tag := "%d.%d.%d-stable" % [v["major"], v["minor"], patch]
	var tpz_url := (
		"https://github.com/godotengine/godot/releases/download/%s/Godot_v%s_export_templates.tpz"
		% [ver_tag, ver_tag]
	)
	var dest_dir := _get_templates_dir()
	var os_name := OS.get_name()

	if os_name == "Windows" or os_name == "macOS":
		# No reliable headless download tool guaranteed on these platforms.
		# Open the browser to the TPZ so the user can install manually via
		# the Godot editor's "Manage Export Templates" dialog.
		OS.shell_open(tpz_url)
		var info := AcceptDialog.new()
		info.title = "Install Export Templates"
		var lbl := Label.new()
		lbl.text = (
			"The export templates page has been opened in your browser.\n\n"
			+ "After downloading, install via:\n"
			+ "  Editor → Manage Export Templates → Install From File\n\n"
			+ "Then reopen File → Make EXE."
		)
		lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		lbl.custom_minimum_size.x = 440
		info.add_child(lbl)
		EditorInterface.get_base_control().add_child(info)
		info.popup_centered(Vector2i(480, 220))
		return

	# Linux: write a small Python install script and spawn it in the background.
	var install_py := """
import sys, subprocess, zipfile, shutil, os, stat

dest    = sys.argv[1]
tpz_url = sys.argv[2]
tpz     = '/tmp/vg_godot_templates.tpz'

os.makedirs(dest, exist_ok=True)
subprocess.run(['wget', '-q', '-c', tpz_url, '-O', tpz], check=True)

with zipfile.ZipFile(tpz) as z:
    for name in z.namelist():
        base = os.path.basename(name)
        if not base or name.endswith('/'):
            continue
        out = os.path.join(dest, base)
        with z.open(name) as src, open(out, 'wb') as dst:
            shutil.copyfileobj(src, dst)
        os.chmod(out, stat.S_IRWXU | stat.S_IRGRP | stat.S_IROTH)

done = os.path.join(dest, 'vg_install_done.txt')
with open(done, 'w') as f:
    f.write('ok')
"""
	var tmp_py := "/tmp/vg_install_godot_templates.py"
	var f := FileAccess.open(tmp_py, FileAccess.WRITE)
	if f:
		f.store_string(install_py)
		f.close()
	OS.create_process("python3", [tmp_py, dest_dir, tpz_url])

	var info := AcceptDialog.new()
	info.title = "Installing Export Templates"
	var lbl := Label.new()
	lbl.text = (
		"Downloading Godot export templates in the background.\n\n"
		+ "The download is ~1.3 GB and may take several minutes\n"
		+ "depending on your connection speed.\n\n"
		+ "A notification will appear when the install is complete."
	)
	lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	lbl.custom_minimum_size.x = 440
	info.add_child(lbl)
	EditorInterface.get_base_control().add_child(info)
	info.popup_centered(Vector2i(480, 220))

	# Poll every 3 s for the sentinel file the Python script writes on completion.
	var done_path := dest_dir + "/vg_install_done.txt"
	var poll := Timer.new()
	poll.wait_time = 3.0
	poll.autostart = true
	EditorInterface.get_base_control().add_child(poll)
	poll.timeout.connect(func():
		if not FileAccess.file_exists(done_path):
			return
		poll.stop()
		poll.queue_free()
		var toast := AcceptDialog.new()
		toast.title = "Export Templates Installed"
		var msg := Label.new()
		msg.text = (
			"Godot export templates installed successfully.\n\n"
			+ "You can now use File → Make EXE to build your project."
		)
		msg.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		msg.custom_minimum_size.x = 360
		toast.add_child(msg)
		EditorInterface.get_base_control().add_child(toast)
		toast.popup_centered(Vector2i(400, 160))
	)

## Step 1: ask the user which platform to target.  The previous version
## auto-picked the host OS, which is wrong — users want to cross-compile.
func _show_export_platform_picker() -> void:
	if not is_instance_valid(_export_platform_dialog):
		_export_platform_dialog = AcceptDialog.new()
		_export_platform_dialog.title = "Make EXE — Choose Target Platform"
		_export_platform_dialog.ok_button_text = "Choose Output File…"
		_export_platform_dialog.add_cancel_button("Cancel")
		var vb := VBoxContainer.new()
		vb.add_theme_constant_override("separation", 8)
		_export_platform_dialog.add_child(vb)
		var lbl := Label.new()
		lbl.text = "Build this project for which platform?"
		vb.add_child(lbl)
		_export_platform_option = OptionButton.new()
		for entry in _EXPORT_PLATFORMS:
			_export_platform_option.add_item(entry["label"])
		# Default to host OS
		var host := OS.get_name()
		var default_idx := 1
		if host == "Windows": default_idx = 0
		elif host == "macOS": default_idx = 2
		_export_platform_option.select(default_idx)
		vb.add_child(_export_platform_option)
		var hint := Label.new()
		hint.text = "Note: requires Godot's export templates to be installed\nfor the chosen platform (Editor → Manage Export Templates)."
		hint.add_theme_color_override("font_color", Color(0.45, 0.45, 0.5))
		vb.add_child(hint)
		_export_platform_dialog.confirmed.connect(_on_export_platform_confirmed)
		EditorInterface.get_base_control().add_child(_export_platform_dialog)
	_export_platform_dialog.popup_centered(Vector2i(420, 200))

func _on_export_platform_confirmed() -> void:
	var idx: int = _export_platform_option.selected
	if idx < 0 or idx >= _EXPORT_PLATFORMS.size():
		return
	var entry: Dictionary = _EXPORT_PLATFORMS[idx]
	_export_target_platform = entry["preset"]
	# Check that export templates are installed before proceeding.
	if not _templates_installed(entry["preset"]):
		_prompt_install_templates(entry["preset"])
		return
	# Step 2: now ask where to save.  We rebuild the FileDialog each time
	# so its filter / default name match the chosen platform.
	if is_instance_valid(_export_dialog):
		_export_dialog.queue_free()
	_export_dialog = FileDialog.new()
	_export_dialog.file_mode = FileDialog.FILE_MODE_SAVE_FILE
	_export_dialog.title = "Make EXE — Choose Output Location (" + str(entry["preset"]) + ")"
	_export_dialog.access = FileDialog.ACCESS_FILESYSTEM
	var ext: String = entry["ext"]
	_export_dialog.filters = PackedStringArray(["*." + ext + " ; " + str(entry["preset"]) + " build"])
	var proj_name: String = String(ProjectSettings.get_setting("application/config/name", "Game"))
	_export_dialog.current_file = proj_name + "." + ext
	_export_dialog.size = Vector2i(700, 500)
	_export_dialog.file_selected.connect(_on_export_path_selected)
	EditorInterface.get_base_control().add_child(_export_dialog)
	_export_dialog.popup_centered()

func _on_export_path_selected(path: String) -> void:
	if path.is_empty():
		return
	var preset_name: String = _export_target_platform
	if preset_name.is_empty():
		# Shouldn't happen — picker always runs first — but be safe.
		preset_name = "Linux"

	_log_output("📦 Building [%s] export to: %s" % [preset_name, path], Color(0.0, 0.4, 0.0))

	# Always (re)write the preset with the correct export_path.  The old
	# code's "create only if missing" path produced an invalid preset.cfg
	# with no export_path so `--export-release` had nowhere to write.
	_write_export_preset(preset_name, path)

	# Subprocess godot needs --path so it loads the user's project, not
	# whatever happens to be in the IDE's cwd.  This was the primary
	# cause of "didn't seem to make an executable" — the secondary godot
	# was operating on the wrong (or no) project.
	var project_dir: String = ProjectSettings.globalize_path("res://").rstrip("/")
	var godot_path := OS.get_executable_path()
	var args := PackedStringArray([
		"--headless",
		"--path", project_dir,
		"--export-release", preset_name, path,
		"--quit-after", "200",
	])

	_log_output("Running: " + godot_path + " " + " ".join(args), Color(0.5, 0.5, 0.5))

	var output: Array = []
	var exit_code := OS.execute(godot_path, args, output, true, false)
	var output_text: String = "\n".join(output) if output.size() > 0 else "(no output)"

	# Treat the file actually existing as authoritative; subprocess godot
	# can return 0 in some cases even when templates are missing.
	var ok := exit_code == 0 and FileAccess.file_exists(path)
	if ok:
		_log_output("✅ Export complete: " + path, Color(0.0, 0.5, 0.0))
		_show_export_result_dialog(true, path, preset_name, output_text)
		OS.shell_show_in_file_manager(path)
	else:
		_log_output("❌ Export failed (code %d)" % exit_code, Color(0.8, 0.0, 0.0))
		_show_export_result_dialog(false, path, preset_name, output_text)
		push_error("[VG] Export failed: " + output_text)

## Shows the build log to the user — previously errors went only to the
## hidden Output panel, leaving the user with no feedback.  Dialog size
## is clamped to the host editor viewport so it never overflows the
## screen (per gdscript_landmines.md § "Window/AcceptDialog sizing").
func _show_export_result_dialog(success: bool, path: String, preset: String, log_text: String) -> void:
	var dlg := AcceptDialog.new()
	dlg.title = ("Export Succeeded" if success else "Export Failed") + " — " + preset
	dlg.exclusive = false
	# Outer scroll keeps everything reachable even on a small display.
	var scroll := ScrollContainer.new()
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	dlg.add_child(scroll)
	var vb := VBoxContainer.new()
	vb.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	vb.add_theme_constant_override("separation", 6)
	scroll.add_child(vb)
	if success:
		dlg.add_button("Show in Files", false, "show_in_files")
		dlg.custom_action.connect(func(action: StringName):
			if action == &"show_in_files":
				OS.shell_show_in_file_manager(path)
		)
	var header := Label.new()
	if success:
		header.text = "Built: " + path
		if preset == "Web":
			header.text += "\n\n" + VGPlatformHints.http_server_preview_hint(path.get_base_dir(), 8080)
	else:
		header.text = "Failed to build: " + path \
			+ "\n\nCommon causes:\n" \
			+ "  • Export templates for [" + preset + "] not installed.\n" \
			+ "    Open the editor → Editor → Manage Export Templates → Download.\n" \
			+ "  • Project has unsaved errors.\n" \
			+ "  • Disk full or permission denied at the output path."
	header.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	header.custom_minimum_size.x = 600
	vb.add_child(header)
	vb.add_child(HSeparator.new())
	var lbl := Label.new()
	lbl.text = "Godot output:"
	vb.add_child(lbl)
	var log_view := TextEdit.new()
	log_view.text = log_text
	log_view.editable = false
	log_view.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	log_view.custom_minimum_size = Vector2(600, 220)
	log_view.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	log_view.size_flags_vertical = Control.SIZE_EXPAND_FILL
	vb.add_child(log_view)
	EditorInterface.get_base_control().add_child(dlg)
	# Clamp final size to fit within the editor's main window — popup_centered
	# argument is only a *minimum*, and the dialog can otherwise grow to
	# its content's natural height (the log TextEdit + wrapped header).
	var base := EditorInterface.get_base_control()
	var host: Vector2i = Vector2i(base.size) if base != null else Vector2i(get_viewport().get_visible_rect().size)
	var target_w: int = min(720, max(400, host.x - 80))
	var target_h: int = min(520, max(260, host.y - 80))
	var target := Vector2i(target_w, target_h)
	dlg.popup_centered(target)
	dlg.size = target
	call_deferred("_force_first_run_dialog_size", dlg, target)

## Rewrites res://export_presets.cfg with a single, fully-formed preset
## for the chosen platform.  Must include `export_path` (the destination)
## and a complete `[preset.0.options]` section — Godot's `--export-release`
## reads both, and the previous minimal preset had neither.
func _write_export_preset(preset_name: String, output_path: String) -> void:
	var platform_id := ""
	var options_section := ""
	match preset_name:
		"Windows Desktop":
			platform_id = "Windows Desktop"
			options_section = """custom_template/debug=""
custom_template/release=""
debug/export_console_wrapper=1
binary_format/embed_pck=false
texture_format/s3tc_bptc=true
texture_format/etc2_astc=true
binary_format/architecture=\"x86_64\"
codesign/enable=false
application/modify_resources=true
application/icon=\"\"
application/console_wrapper_icon=\"\"
application/icon_interpolation=4
application/file_version=\"\"
application/product_version=\"\"
application/company_name=\"\"
application/product_name=\"\"
application/file_description=\"\"
application/copyright=\"\"
application/trademarks=\"\"
application/export_angle=0
application/export_d3d12=0
application/d3d12_agility_sdk_multiarch=true"""
		"Linux":
			platform_id = "Linux"
			options_section = """custom_template/debug=""
custom_template/release=""
debug/export_console_wrapper=1
binary_format/embed_pck=false
texture_format/s3tc_bptc=true
texture_format/etc2_astc=true
binary_format/architecture=\"x86_64\"
ssh_remote_deploy/enabled=false"""
		"macOS":
			platform_id = "macOS"
			options_section = """export/distribution_type=1
binary_format/architecture=\"universal\"
custom_template/debug=""
custom_template/release=""
debug/export_console_wrapper=1
application/icon=\"\"
application/icon_interpolation=4
application/bundle_identifier=\"\"
application/signature=\"\"
application/app_category=\"Games\"
application/short_version=\"1.0\"
application/version=\"1.0\"
application/copyright=\"\"
application/min_macos_version=\"10.12\"
application/export_angle=0
display/high_res=true
xcode/platform_build=\"14C18\"
xcode/sdk_version=\"13.1\"
xcode/sdk_build=\"22C55\"
xcode/sdk_name=\"macosx13.1\"
xcode/xcode_version=\"1420\"
xcode/xcode_build=\"14C18\"
codesign/codesign=0
notarization/notarization=0
privacy/microphone_usage_description=\"\"
privacy/camera_usage_description=\"\"
privacy/location_usage_description=\"\"
privacy/address_book_usage_description=\"\"
privacy/calendar_usage_description=\"\"
privacy/photos_library_usage_description=\"\"
privacy/desktop_folder_usage_description=\"\"
privacy/documents_folder_usage_description=\"\"
privacy/downloads_folder_usage_description=\"\"
privacy/network_volumes_usage_description=\"\"
privacy/removable_volumes_usage_description=\"\"
ssh_remote_deploy/enabled=false"""
		"Web":
			platform_id = "Web"
			options_section = """custom_template/debug=""
custom_template/release=""
variant/extensions_support=false
variant/thread_support=false
vram_texture_compression/for_desktop=true
vram_texture_compression/for_mobile=false
html/export_icon=true
html/custom_html_shell=\"\"
html/head_include=\"\"
html/canvas_resize_policy=2
html/focus_canvas_on_start=true
html/experimental_virtual_keyboard=false
progressive_web_app/enabled=false
progressive_web_app/ensure_cross_origin_isolation_headers=true
progressive_web_app/offline_page=\"\"
progressive_web_app/display=1
progressive_web_app/orientation=0
progressive_web_app/icon_144x144=\"\"
progressive_web_app/icon_180x180=\"\"
progressive_web_app/icon_512x512=\"\"
progressive_web_app/background_color=Color(0, 0, 0, 1)"""
		_:
			platform_id = preset_name

	var content := "[preset.0]\n\n" \
		+ "name=\"" + preset_name + "\"\n" \
		+ "platform=\"" + platform_id + "\"\n" \
		+ "runnable=true\n" \
		+ "advanced_options=false\n" \
		+ "dedicated_server=false\n" \
		+ "custom_features=\"\"\n" \
		+ "export_filter=\"all_resources\"\n" \
		+ "include_filter=\"\"\n" \
		+ "exclude_filter=\"\"\n" \
		+ "export_path=\"" + output_path + "\"\n" \
		+ "encryption_include_filters=\"\"\n" \
		+ "encryption_exclude_filters=\"\"\n" \
		+ "seed=0\n" \
		+ "encrypt_pck=false\n" \
		+ "encrypt_directory=false\n" \
		+ "script_export_mode=2\n" \
		+ "\n[preset.0.options]\n\n" \
		+ options_section + "\n"

	# Preserve any existing presets for OTHER platforms so building Linux
	# doesn't wipe the user's Web preset (or vice-versa). The new/updated
	# preset is always slot .0; survivors are renumbered to .1, .2, ….
	var preserved := _collect_other_presets(preset_name)
	if not preserved.is_empty():
		var slot := 1
		for pair in preserved:
			content += "\n[preset." + str(slot) + "]\n\n" + pair[0]
			if pair[1] != "":
				content += "\n[preset." + str(slot) + ".options]\n\n" + pair[1]
			slot += 1

	var file := FileAccess.open("res://export_presets.cfg", FileAccess.WRITE)
	if file:
		file.store_string(content)
		file.close()
		print("[VG] Wrote export preset: %s → %s (preserved %d other preset(s))" % [
			preset_name, output_path, preserved.size()
		])
	else:
		push_error("[VG] Could not write res://export_presets.cfg")

## Reads export_presets.cfg and returns every preset whose `name=` differs
## from `exclude_name`, as [header_body, options_body] pairs (without the
## `[preset.N]` / `[preset.N.options]` headers). Caller renumbers and
## re-emits them so `_write_export_preset` can upsert without clobbering
## presets the user built for other platforms.
func _collect_other_presets(exclude_name: String) -> Array:
	var path := "res://export_presets.cfg"
	if not FileAccess.file_exists(path):
		return []
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return []
	var text := f.get_as_text()
	f.close()
	var lines := text.split("\n")
	var i := 0
	var result: Array = []
	while i < lines.size():
		var ln := String(lines[i]).strip_edges()
		var is_header := ln.begins_with("[preset.") and ln.ends_with("]") and not ln.ends_with(".options]")
		if not is_header:
			i += 1
			continue
		i += 1
		var head_body := ""
		var name_in_block := ""
		while i < lines.size():
			var l2 := String(lines[i])
			if l2.strip_edges().begins_with("["):
				break
			head_body += l2 + "\n"
			var stripped := l2.strip_edges()
			if stripped.begins_with("name="):
				var rhs := stripped.substr(5).strip_edges()
				if rhs.length() >= 2 and rhs.begins_with("\"") and rhs.ends_with("\""):
					name_in_block = rhs.substr(1, rhs.length() - 2)
				else:
					name_in_block = rhs
			i += 1
		var opts_body := ""
		if i < lines.size():
			var next_hdr := String(lines[i]).strip_edges()
			if next_hdr.begins_with("[preset.") and next_hdr.ends_with(".options]"):
				i += 1
				while i < lines.size():
					var l3 := String(lines[i])
					if l3.strip_edges().begins_with("["):
						break
					opts_body += l3 + "\n"
					i += 1
		if name_in_block != exclude_name and name_in_block != "":
			result.append([head_body, opts_body])
	return result

## Back-compat shim — older code paths called this. Now just delegates.
func _create_default_export_preset(preset_name: String, output_path: String) -> void:
	_write_export_preset(preset_name, output_path)

# =============================================================================
# EDIT MENU HELPERS — Code editor operations
# =============================================================================

## Returns the active VG CodeEdit (embedded / floating workspace), or null.
func _get_active_code_edit() -> CodeEdit:
	return _get_vg_assist_code_edit()


func _on_find_in_file_requested(show_replace: bool) -> void:
	_show_find_replace_bar(show_replace)


func _on_find_in_file_nav_requested(advance: bool) -> void:
	if not _find_bar_visible():
		_on_find_in_file_requested(false)
		return
	if advance:
		_on_find_next()
	else:
		_on_find_prev()

## The Find/Replace bar widget (created once, reused)
var _find_replace_bar: VBoxContainer = null
var _find_input: LineEdit = null
var _replace_input: LineEdit = null

## Show the Find/Replace bar in the embedded code editor.
func _show_find_replace_bar(show_replace: bool) -> void:
	var ce: CodeEdit = _get_active_code_edit()
	if not ce:
		return
	if not is_instance_valid(_find_replace_bar):
		_create_find_replace_bar()
	_mount_find_replace_bar()
	_find_replace_bar.visible = true
	_replace_input.visible = show_replace
	if _replace_input.get_parent() and _replace_input.get_parent().has_method("get_child"):
		# Show/hide the replace row (the parent HBox)
		for child in _find_replace_bar.get_children():
			if child is HBoxContainer:
				var has_replace = false
				for sub in child.get_children():
					if sub == _replace_input:
						has_replace = true
				if has_replace:
					child.visible = show_replace
	# Pre-fill with selected text
	if ce.has_selection():
		var sel_text = ce.get_selected_text()
		if "\n" not in sel_text:
			_find_input.text = sel_text
	_find_input.grab_focus()
	_find_input.select_all()

func _mount_find_replace_bar() -> void:
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(_find_replace_bar):
		return
	if _find_replace_bar.get_parent() == _embedded_code_editor:
		return
	if _find_replace_bar.get_parent():
		_find_replace_bar.get_parent().remove_child(_find_replace_bar)
	var split_idx: int = _embedded_code_editor.get_child_count()
	for i in _embedded_code_editor.get_child_count():
		var child = _embedded_code_editor.get_child(i)
		if child is VSplitContainer or child.name == "MainSplit":
			split_idx = i
			break
	_embedded_code_editor.add_child(_find_replace_bar)
	_embedded_code_editor.move_child(_find_replace_bar, split_idx)


func _create_find_replace_bar() -> void:
	_find_replace_bar = VBoxContainer.new()
	_find_replace_bar.name = "FindReplaceBar"
	_find_replace_bar.custom_minimum_size = Vector2(0, 36)
	var bar_bg := StyleBoxFlat.new()
	bar_bg.bg_color = Color(0.92, 0.91, 0.88)
	bar_bg.content_margin_left = 4
	bar_bg.content_margin_right = 4
	bar_bg.content_margin_top = 2
	bar_bg.content_margin_bottom = 2
	_find_replace_bar.add_theme_stylebox_override("panel", bar_bg)
	
	# Find row
	var find_row = HBoxContainer.new()
	find_row.add_theme_constant_override("separation", 4)
	var find_label = Label.new()
	find_label.text = "Find:"
	find_label.custom_minimum_size.x = 60
	find_row.add_child(find_label)
	_find_input = LineEdit.new()
	_find_input.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_find_input.placeholder_text = "Search..."
	_find_input.tree_entered.connect(func(): _style_popup_menu(_find_input.get_menu()))
	find_row.add_child(_find_input)
	var find_next_btn = Button.new()
	find_next_btn.text = "Next"
	find_next_btn.pressed.connect(_on_find_next)
	find_row.add_child(find_next_btn)
	var find_prev_btn = Button.new()
	find_prev_btn.text = "Prev"
	find_prev_btn.pressed.connect(_on_find_prev)
	find_row.add_child(find_prev_btn)
	var close_btn = Button.new()
	close_btn.text = "✕"
	close_btn.pressed.connect(func(): _find_replace_bar.visible = false)
	find_row.add_child(close_btn)
	_find_replace_bar.add_child(find_row)
	
	# Replace row
	var replace_row = HBoxContainer.new()
	replace_row.name = "ReplaceRow"
	replace_row.add_theme_constant_override("separation", 4)
	var replace_label = Label.new()
	replace_label.text = "Replace:"
	replace_label.custom_minimum_size.x = 60
	replace_row.add_child(replace_label)
	_replace_input = LineEdit.new()
	_replace_input.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_replace_input.placeholder_text = "Replace with..."
	_replace_input.tree_entered.connect(func(): _style_popup_menu(_replace_input.get_menu()))
	replace_row.add_child(_replace_input)
	var replace_btn = Button.new()
	replace_btn.text = "Replace"
	replace_btn.pressed.connect(_on_replace_one)
	replace_row.add_child(replace_btn)
	var replace_all_btn = Button.new()
	replace_all_btn.text = "All"
	replace_all_btn.pressed.connect(_on_replace_all)
	replace_row.add_child(replace_all_btn)
	_find_replace_bar.add_child(replace_row)
	
	# Enter key triggers find next
	_find_input.text_submitted.connect(func(_t): _on_find_next())
	_find_input.gui_input.connect(func(event: InputEvent) -> void:
		if event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
			_find_replace_bar.visible = false
			var ce := _get_active_code_edit()
			if ce:
				ce.grab_focus()
	)


func _find_bar_visible() -> bool:
	return is_instance_valid(_find_replace_bar) and _find_replace_bar.visible

func _on_find_next() -> void:
	var ce = _get_active_code_edit()
	if not ce or _find_input.text.is_empty():
		return
	var text = ce.text
	var search_str = _find_input.text
	var caret_line = ce.get_caret_line()
	var caret_col = ce.get_caret_column()
	# Search forward from caret
	var start_offset = 0
	var lines = text.split("\n")
	for i in caret_line:
		start_offset += lines[i].length() + 1
	start_offset += caret_col
	var pos = text.findn(search_str, start_offset + 1)
	if pos == -1:
		pos = text.findn(search_str, 0)  # Wrap around
	if pos >= 0:
		_navigate_to_offset(ce, pos, search_str.length())

func _on_find_prev() -> void:
	var ce = _get_active_code_edit()
	if not ce or _find_input.text.is_empty():
		return
	var text = ce.text
	var search_str = _find_input.text
	var caret_line = ce.get_caret_line()
	var caret_col = ce.get_caret_column()
	var start_offset = 0
	var lines = text.split("\n")
	for i in caret_line:
		start_offset += lines[i].length() + 1
	start_offset += caret_col
	# Search backward
	var search_from = start_offset - 1
	if search_from < 0:
		search_from = text.length() - 1
	var lower_text = text.to_lower()
	var lower_search = search_str.to_lower()
	var pos = lower_text.rfind(lower_search, search_from)
	if pos == -1:
		pos = lower_text.rfind(lower_search)  # Wrap
	if pos >= 0:
		_navigate_to_offset(ce, pos, search_str.length())

func _navigate_to_offset(ce: CodeEdit, offset: int, sel_length: int) -> void:
	var lines = ce.text.split("\n")
	var current_offset = 0
	for i in lines.size():
		var line_len = lines[i].length() + 1
		if current_offset + line_len > offset:
			var col = offset - current_offset
			ce.set_caret_line(i)
			ce.set_caret_column(col)
			ce.select(i, col, i, col + sel_length)
			ce.center_viewport_to_caret()
			return
		current_offset += line_len

func _on_replace_one() -> void:
	var ce = _get_active_code_edit()
	if not ce or _find_input.text.is_empty():
		return
	if ce.has_selection() and ce.get_selected_text().to_lower() == _find_input.text.to_lower():
		ce.insert_text_at_caret(_replace_input.text)
	_on_find_next()

func _on_replace_all() -> void:
	var ce = _get_active_code_edit()
	if not ce or _find_input.text.is_empty():
		return
	var old_text = ce.text
	# Case-insensitive replace
	var new_text = ""
	var search_lower = _find_input.text.to_lower()
	var search_len = _find_input.text.length()
	var i = 0
	var count = 0
	var lower_old = old_text.to_lower()
	while i < old_text.length():
		var pos = lower_old.find(search_lower, i)
		if pos == -1:
			new_text += old_text.substr(i)
			break
		new_text += old_text.substr(i, pos - i) + _replace_input.text
		i = pos + search_len
		count += 1
	if count > 0:
		ce.text = new_text
		_flash_status_message(str(count) + " replacement(s) made")

## Comment selected lines by prepending '
func _comment_selected_lines(ce: CodeEdit) -> void:
	if not ce.has_selection():
		# Comment current line
		var line = ce.get_caret_line()
		var text = ce.get_line(line)
		ce.set_line(line, "'" + text)
		return
	var from_line = ce.get_selection_from_line()
	var to_line = ce.get_selection_to_line()
	ce.begin_complex_operation()
	for i in range(from_line, to_line + 1):
		var text = ce.get_line(i)
		ce.set_line(i, "'" + text)
	ce.end_complex_operation()

## Uncomment selected lines by removing leading '
func _uncomment_selected_lines(ce: CodeEdit) -> void:
	if not ce.has_selection():
		var line = ce.get_caret_line()
		var text = ce.get_line(line)
		if text.begins_with("'"):
			ce.set_line(line, text.substr(1))
		elif text.strip_edges().begins_with("'"):
			var idx = text.find("'")
			ce.set_line(line, text.substr(0, idx) + text.substr(idx + 1))
		return
	var from_line = ce.get_selection_from_line()
	var to_line = ce.get_selection_to_line()
	ce.begin_complex_operation()
	for i in range(from_line, to_line + 1):
		var text = ce.get_line(i)
		if text.begins_with("'"):
			ce.set_line(i, text.substr(1))
		elif text.strip_edges().begins_with("'"):
			var idx = text.find("'")
			ce.set_line(i, text.substr(0, idx) + text.substr(idx + 1))
	ce.end_complex_operation()

## Indent selected lines by adding 4 spaces
func _indent_selected_lines(ce: CodeEdit) -> void:
	var from_line = ce.get_caret_line()
	var to_line = from_line
	if ce.has_selection():
		from_line = ce.get_selection_from_line()
		to_line = ce.get_selection_to_line()
	ce.begin_complex_operation()
	for i in range(from_line, to_line + 1):
		ce.set_line(i, "    " + ce.get_line(i))
	ce.end_complex_operation()

## Outdent selected lines by removing up to 4 leading spaces
func _outdent_selected_lines(ce: CodeEdit) -> void:
	var from_line = ce.get_caret_line()
	var to_line = from_line
	if ce.has_selection():
		from_line = ce.get_selection_from_line()
		to_line = ce.get_selection_to_line()
	ce.begin_complex_operation()
	for i in range(from_line, to_line + 1):
		var text = ce.get_line(i)
		var spaces_to_remove = 0
		for j in range(mini(4, text.length())):
			if text[j] == " ":
				spaces_to_remove += 1
			elif text[j] == "\t":
				spaces_to_remove += 1
				break
			else:
				break
		if spaces_to_remove > 0:
			ce.set_line(i, text.substr(spaces_to_remove))
	ce.end_complex_operation()

## Toggle bookmark on current line
func _toggle_bookmark(ce: CodeEdit) -> void:
	var line = ce.get_caret_line()
	if ce.is_line_bookmarked(line):
		ce.set_line_as_bookmarked(line, false)
	else:
		ce.set_line_as_bookmarked(line, true)

## Jump to next bookmark
func _goto_next_bookmark(ce: CodeEdit) -> void:
	var bookmarks = ce.get_bookmarked_lines()
	if bookmarks.is_empty():
		_flash_status_message("No bookmarks set")
		return
	var caret_line = ce.get_caret_line()
	for bm in bookmarks:
		if bm > caret_line:
			ce.set_caret_line(bm)
			ce.center_viewport_to_caret()
			return
	# Wrap around to first bookmark
	ce.set_caret_line(bookmarks[0])
	ce.center_viewport_to_caret()

## Jump to previous bookmark
func _goto_prev_bookmark(ce: CodeEdit) -> void:
	var bookmarks = ce.get_bookmarked_lines()
	if bookmarks.is_empty():
		_flash_status_message("No bookmarks set")
		return
	var caret_line = ce.get_caret_line()
	var i = bookmarks.size() - 1
	while i >= 0:
		if bookmarks[i] < caret_line:
			ce.set_caret_line(bookmarks[i])
			ce.center_viewport_to_caret()
			return
		i -= 1
	# Wrap around to last bookmark
	ce.set_caret_line(bookmarks[bookmarks.size() - 1])
	ce.center_viewport_to_caret()

## Clear all bookmarks
func _clear_all_bookmarks(ce: CodeEdit) -> void:
	var bookmarks = ce.get_bookmarked_lines()
	for bm in bookmarks:
		ce.set_line_as_bookmarked(bm, false)
	_flash_status_message("All bookmarks cleared")

# =============================================================================
# FORMAT MENU HELPERS — Form Designer layout operations
# =============================================================================

## Space selected controls equally in horizontal direction.
func _format_space_equally_h() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	if selected.size() < 3:
		_flash_status_message("Select at least 3 controls for Space Equally")
		return
	# Sort by X position
	selected.sort_custom(func(a, b): return a.position.x < b.position.x)
	var first_x = selected[0].position.x
	var last_right = selected[selected.size() - 1].position.x + selected[selected.size() - 1].size.x
	var total_width = 0.0
	for ctrl in selected:
		total_width += ctrl.size.x
	var gap = (last_right - first_x - total_width) / (selected.size() - 1)
	var x_pos = first_x
	for ctrl in selected:
		ctrl.position.x = x_pos
		x_pos += ctrl.size.x + gap
	_flash_status_message("Spaced equally horizontal")

## Space selected controls equally in vertical direction.
func _format_space_equally_v() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	if selected.size() < 3:
		_flash_status_message("Select at least 3 controls for Space Equally")
		return
	selected.sort_custom(func(a, b): return a.position.y < b.position.y)
	var first_y = selected[0].position.y
	var last_bottom = selected[selected.size() - 1].position.y + selected[selected.size() - 1].size.y
	var total_height = 0.0
	for ctrl in selected:
		total_height += ctrl.size.y
	var gap = (last_bottom - first_y - total_height) / (selected.size() - 1)
	var y_pos = first_y
	for ctrl in selected:
		ctrl.position.y = y_pos
		y_pos += ctrl.size.y + gap
	_flash_status_message("Spaced equally vertical")

## Snap all selected controls to the grid.
func _format_size_to_grid() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	var grid_size = 8.0  # Default grid snap
	if _form_designer.has_method("get_grid_size"):
		grid_size = _form_designer.get_grid_size()
	for ctrl in selected:
		ctrl.position.x = round(ctrl.position.x / grid_size) * grid_size
		ctrl.position.y = round(ctrl.position.y / grid_size) * grid_size
		ctrl.size.x = max(grid_size, round(ctrl.size.x / grid_size) * grid_size)
		ctrl.size.y = max(grid_size, round(ctrl.size.y / grid_size) * grid_size)
	_flash_status_message("Sized to grid")

## Move all selected controls to the end of their parent's child list so
## they render (and receive mouse input) above their siblings. Godot Controls
## have no native VisualGasicFormDesigner-side "bring_to_front"/"send_to_back"
## binding (confirmed via src/visual_gasic_form_designer.cpp) -- the previous
## has_method() guards always failed silently, so these menu items did
## nothing at all. Implemented purely in GDScript via the same
## get_selected_controls() API the other Format actions already use.
func _format_bring_to_front() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	if selected.is_empty():
		_flash_status_message("Select a control first")
		return
	for ctrl in selected:
		var parent = ctrl.get_parent()
		if parent:
			parent.move_child(ctrl, parent.get_child_count() - 1)
	_flash_status_message("Brought to front")

## Move all selected controls to the start of their parent's child list so
## they render (and receive mouse input) below their siblings. See
## _format_bring_to_front() above for why this couldn't rely on a native
## VisualGasicFormDesigner method.
func _format_send_to_back() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	if selected.is_empty():
		_flash_status_message("Select a control first")
		return
	for ctrl in selected:
		var parent = ctrl.get_parent()
		if parent:
			parent.move_child(ctrl, 0)
	_flash_status_message("Sent to back")

## Center selected controls horizontally within the form.
func _format_center_in_form_h() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	var form_width = 640.0
	if _form_designer.has_method("get_form_size"):
		form_width = _form_designer.get_form_size().x
	for ctrl in selected:
		ctrl.position.x = (form_width - ctrl.size.x) / 2.0
	_flash_status_message("Centered horizontally")

## Center selected controls vertically within the form.
func _format_center_in_form_v() -> void:
	if not _form_designer or not _form_designer.has_method("get_selected_controls"):
		return
	var selected = _form_designer.get_selected_controls()
	var form_height = 480.0
	if _form_designer.has_method("get_form_size"):
		form_height = _form_designer.get_form_size().y
	for ctrl in selected:
		ctrl.position.y = (form_height - ctrl.size.y) / 2.0
	_flash_status_message("Centered vertically")

# =============================================================================
# TIP OF THE DAY
# =============================================================================

## Returns the array of tips shown in the Tip of the Day dialog.
func _get_tips() -> PackedStringArray:
	return PackedStringArray([
		"Press Ctrl+Arrow keys to nudge selected controls by 1 pixel for precise positioning.",
		"Use Ctrl+Mouse Wheel to zoom the form canvas in and out.",
		"Press Ctrl+G in the Code Editor to jump to a specific line number.",
		"Ctrl+Shift+S saves all open forms and modules at once.",
		"Type in the Property Filter box (at the top of the Properties panel) to quickly find any property by name.",
		"Hover over any property label in the Properties panel to see a description tooltip.",
		"Press Shift+Up or Shift+Down on a numeric property field to step the value by ±1.",
		"Use Edit > Bring to Front / Send to Back to change control Z-order on the form.",
		"Right-click a control and choose Lock Position to prevent accidental moves.",
		"Double-click any control on the form to jump straight to its event handler code.",
		"The form canvas supports snap-to-grid — change the grid size in the Format menu.",
		"An asterisk (*) in the title bar means you have unsaved changes.",
		"Ctrl+A selects all controls on the current form.",
		"Ctrl+Z and Ctrl+Y provide full undo and redo for form editing.",
		"Right-click in the Project Explorer to add, rename, or delete forms and modules.",
		"Press F7 to switch to Code View, and Shift+F7 to switch back to Form View.",
		"Click a control type in the Toolbox, then click on the form to place it.",
		"The Immediate Window (bottom panel) lets you evaluate expressions at runtime.",
		"Use the Alignment toolbar to align, size, and distribute multiple selected controls.",
		"Ctrl+S saves the current form. Forms are also auto-saved when you switch views.",
		"Resize the form itself by dragging the resize handles on its edges and corners.",
		"The Code Navigator dropdowns above the code editor let you jump between Subs and Functions.",
		"Use the Color Palette toolbar for quick ForeColor and BackColor changes.",
		"Import existing VB6 forms (.frm) and projects (.vbp) from Project > Tools.",
		"The Snippet Browser (Project > Tools > VG: Snippet Browser) provides ready-made code templates.",
		"Use the Theme Picker (Project > Tools > VG: Theme Picker) to customize IDE colors.",
		"Right-click a control on the form to access context menu options like Cut, Copy, Paste, and Delete.",
		"Hold Shift and click to select multiple controls for group operations.",
		"The Menu Editor (Project > Tools) lets you build VB6-style menu bars visually.",
		"Check the documentation at Help > Visual Gasic Documentation for guides and tutorials.",

		# ── Tweak Overlay (live runtime editing) ──
		"Press Ctrl+Shift+T while your game runs to open the Tweak Overlay — edit nodes and draw commands live, without stopping the game.",
		"In the Tweak Overlay, click '→ Source' to write color changes (Color(...) or Color.NAME) back into the originating .vg file.",
		"Tweak Overlay's 'Save' button persists every override to user://vg_tweaks.json; 'Save Sel' only saves the currently selected target.",
		"Use the Tweak Overlay's Place row to add a new rect/ellipse/line/text directly into a running canvas — perfect for prototyping HUD layouts in motion.",
		"The Tweak Overlay's Pause button freezes physics and _process so you can fine-tune values while the world holds still.",
		"In the Tweak Overlay, right-click a target → Copy color / fill / position, then paste it onto another target to clone visual settings.",
		"The Tweak Overlay enumerates each vg.Draw* call queued at runtime as its own target — you can recolor a procedural shape that doesn't exist as a node.",
		"The Tweak Overlay's undo stack remembers 64 edits — experiment freely.",
		"Alt+click in the Tweak Overlay picks one individual draw command inside a BeginGroup — useful when you want to recolor just the outline, not the fill.",
		"See docs/guides/TWEAK_OVERLAY.md for the full Tweak Overlay guide, including why it beats a basic WYSIWYG editor for procedural and runtime content.",

		# ── 2D Scene Editor (Instance / Reparent / Change Type) ──
		"In the 2D Scene Editor, click the 🔗 button (or right-click → Instance Child Scene…) to nest an existing .tscn under the selected node.",
		"Drag any node in the 2D Scene Tree onto another row to reparent it — global transforms are preserved automatically for Node2D moves.",
		"Dropping a node *between* two rows in the Scene Tree makes it a sibling at that index. Dropping it *onto* a row makes it a child.",
		"Right-click a node in the 2D Scene Tree → Change Type… to convert between Sprite2D, Area2D, RigidBody2D, etc. without losing children or transforms.",
		"Instanced child scenes survive Save → Reload as proper [instance=ExtResource(...)] references, not flattened overrides.",

		# ── Export / Make EXE ──
		"File > Make EXE… now preserves presets for every other platform — exporting Linux no longer wipes your Windows or Web preset.",
		"You can build standalone Linux, Windows, macOS, and Web exports back-to-back from Make EXE… without touching export_presets.cfg by hand.",
		"The Browser Dashboard (vg-dashboard) shows live build logs from every Make EXE job — great for watching multi-platform exports finish in the background.",

		# ── Debugging / Data Tips ──
		"While paused at a breakpoint, hover over any variable name in the code editor to see its live value — VB6-style Data Tips.",
		"Press F9 in the code editor to toggle a breakpoint on the current line; F5 runs, F10 steps over, F11 steps into.",
		"The Immediate Window understands full VG expressions — call functions, mutate variables, or inspect deeply nested values inline.",
		"Print to the Immediate Window from running code with Debug.Print expr — output is queued even if the window is closed.",

		# ── AI / Narcea ──
		"The AI panel (View > AI Assistant) can patch your code in place — describe the change in natural language and review the diff before accepting.",
		"Narcea is VG's local AI agent — it reads your project tree, runs grep/edit/test cycles, and reports back without leaving the IDE.",
		"Voice mode (Ctrl+Shift+V) opens the realtime voice channel — talk to the AI while VAD auto-stops your turn when you pause speaking.",
		"AI patches always show a diff with accept/reject buttons. Reject is non-destructive; the AI keeps your context for the next try.",

		# ── Browser dashboard / launcher ──
		"Run ./vg-dashboard (or vg-dashboard.ps1 on Windows) for a browser-based project switcher with live build logs and a file explorer.",
		"The system-tray dashboard (vg-dashboard-tray) keeps a small icon running so you can launch any VG project with two clicks.",
		"The IDE remembers your recent VG projects — relaunching ./vg-ide skips Godot's Project Manager and reopens the last project directly.",

		# ── VectorCanvas / Drawing ──
		"vg.DrawRect / DrawEllipse / DrawLine queue commands on the active VectorCanvas — each is independently editable from the Tweak Overlay.",
		"Every queued draw command is stamped with __src_file and __src_line so the Tweak Overlay can jump straight to the line that produced it.",
		"Color.NAME constants (Color.RED, Color.SKY_BLUE…) work everywhere a Color() constructor does — and the Tweak Overlay knows how to rewrite either form back to source.",

		# ── Code editor power ──
		"Right-click a symbol in the code editor → Rename to refactor it across the whole project safely.",
		"Type a function name followed by '(' to trigger parameter signature hints — works for built-ins and your own Subs/Functions.",
		"Ctrl+Space forces autocomplete at the caret — useful when intellisense hasn't kicked in yet.",
		"Use the Snippet Browser (Project > Tools > VG: Snippet Browser) to insert ready-made loops, file I/O, HTTP requests, and threading scaffolds.",

		# ── Project organization ──
		"VG projects live anywhere on disk — there's no enforced project root. Symlink an addon folder to share code between projects.",
		"Keep secrets out of res:// — VG's user:// folder maps to a per-user writable path on every platform, perfect for API keys and tweak bags.",
		"Add a custom shortcut by editing Project > Tools > Customize Shortcuts — every IDE action is rebindable.",
	])

## Builds the Tip of the Day Window dialog with VB6/Win95 styling.
func _create_tip_of_day_dialog() -> void:
	var dialog = Window.new()
	dialog.name = "TipOfTheDay"
	dialog.title = "Tip of the Day"
	dialog.size = Vector2i(520, 310)
	dialog.exclusive = true
	dialog.unresizable = true
	dialog.wrap_controls = true
	dialog.transient = true
	dialog.close_requested.connect(dialog.hide)

	# Background panel — dark theme matching the Godot editor
	var panel = PanelContainer.new()
	panel.set_anchors_preset(Control.PRESET_FULL_RECT)
	var panel_sb = StyleBoxFlat.new()
	panel_sb.bg_color = Color("#2B2B2B")
	panel_sb.border_color = Color("#555555")
	panel_sb.border_width_top = 1
	panel_sb.border_width_bottom = 1
	panel_sb.border_width_left = 1
	panel_sb.border_width_right = 1
	panel.add_theme_stylebox_override("panel", panel_sb)
	dialog.add_child(panel)

	var margin = MarginContainer.new()
	margin.add_theme_constant_override("margin_left", 20)
	margin.add_theme_constant_override("margin_right", 20)
	margin.add_theme_constant_override("margin_top", 16)
	margin.add_theme_constant_override("margin_bottom", 16)
	panel.add_child(margin)

	var vbox = VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 10)
	margin.add_child(vbox)

	# ── Header: light-bulb + title ──
	var header = Label.new()
	header.text = "\ud83d\udca1  Did you know?"
	header.add_theme_font_size_override("font_size", 17)
	header.add_theme_color_override("font_color", Color("#FFD866"))
	vbox.add_child(header)

	# Separator
	var sep = HSeparator.new()
	vbox.add_child(sep)

	# ── Tip text ──
	_tip_label = Label.new()
	_tip_label.name = "TipText"
	_tip_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_tip_label.custom_minimum_size = Vector2(460, 80)
	_tip_label.add_theme_font_size_override("font_size", 14)
	_tip_label.add_theme_color_override("font_color", Color("#E0E0E0"))
	_tip_label.vertical_alignment = VERTICAL_ALIGNMENT_TOP
	_tip_label.size_flags_vertical = Control.SIZE_EXPAND_FILL
	vbox.add_child(_tip_label)

	# ── Checkbox: "Show tips at startup" ──
	_tip_checkbox = CheckBox.new()
	_tip_checkbox.name = "ShowTipsCheckBox"
	_tip_checkbox.text = "  Show tips at startup"
	_tip_checkbox.button_pressed = _show_tips_on_startup
	_tip_checkbox.add_theme_font_size_override("font_size", 12)
	_tip_checkbox.add_theme_color_override("font_color", Color("#C0C0C0"))
	_tip_checkbox.toggled.connect(_on_tip_checkbox_toggled)
	vbox.add_child(_tip_checkbox)

	# ── Button row: [spacer] [Next Tip] [Close] ──
	var btn_row = HBoxContainer.new()
	btn_row.alignment = BoxContainer.ALIGNMENT_END
	btn_row.add_theme_constant_override("separation", 10)

	var next_btn = Button.new()
	next_btn.text = "Next Tip"
	next_btn.custom_minimum_size = Vector2(100, 30)
	next_btn.add_theme_font_size_override("font_size", 12)
	next_btn.pressed.connect(_on_next_tip)
	btn_row.add_child(next_btn)

	var close_btn = Button.new()
	close_btn.text = "Close"
	close_btn.custom_minimum_size = Vector2(100, 30)
	close_btn.add_theme_font_size_override("font_size", 12)
	close_btn.pressed.connect(dialog.hide)
	btn_row.add_child(close_btn)

	vbox.add_child(btn_row)

	_tip_of_day_dialog = dialog
	dialog.visible = false          # Don't auto-show; _show_tip_of_day() will popup_centered() when wanted
	add_child(dialog)

## Shows the Tip of the Day dialog, advancing to the current tip index.
## Reused Window instance for Help > About Visual Gasic...
var _about_dialog: AcceptDialog = null

## Help > About Visual Gasic... — was a dead "pass # About dialog" stub with
## no implementation anywhere (found during a full dropdown-menu audit, Aug
## 2026). Reads the version straight from this addon's own plugin.cfg so it
## can't drift out of sync with a hardcoded string.
func _show_about_dialog() -> void:
	if not is_instance_valid(_about_dialog):
		_about_dialog = AcceptDialog.new()
		_about_dialog.title = "About Visual Gasic"
		_about_dialog.min_size = Vector2i(420, 200)
		_about_dialog.ok_button_text = "OK"

		var vbox = VBoxContainer.new()
		vbox.add_theme_constant_override("separation", 6)

		var title_label = Label.new()
		title_label.text = "VisualGasic"
		title_label.add_theme_font_size_override("font_size", 20)
		vbox.add_child(title_label)

		var version := "unknown"
		var cfg := ConfigFile.new()
		if cfg.load("res://addons/visual_gasic/plugin.cfg") == OK:
			version = str(cfg.get_value("plugin", "version", "unknown"))
		var version_label = Label.new()
		version_label.text = "Version %s" % version
		vbox.add_child(version_label)

		vbox.add_child(HSeparator.new())

		var desc_label = Label.new()
		desc_label.text = "VB6-style programming language and IDE for Godot 4.\nWrite game logic in plain-English BASIC (.vg files)."
		desc_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		vbox.add_child(desc_label)

		var link_button = LinkButton.new()
		link_button.text = "github.com/nickshouse/VisualGasic"
		link_button.uri = "https://github.com/nickshouse/VisualGasic"
		link_button.pressed.connect(func(): OS.shell_open(link_button.uri))
		vbox.add_child(link_button)

		_about_dialog.add_child(vbox)
		get_editor_interface().get_base_control().add_child(_about_dialog)

	_about_dialog.popup_centered()

func _show_tip_of_day() -> void:
	print("[VG-TIP] _show_tip_of_day called, _show_tips_on_startup=", _show_tips_on_startup)
	# NOTE: this used to bail out early whenever _show_tips_on_startup was
	# false — but this function is ONLY ever called from the manual Help >
	# Tip of the Day... menu action (no separate auto-startup call site
	# exists), so unchecking "show tips on startup" once permanently killed
	# this menu item forever with zero feedback. That preference should only
	# gate an automatic startup popup, never a deliberate manual click.
	# Found during a full dropdown-menu audit, Aug 2026.
	if not is_instance_valid(_tip_of_day_dialog):
		_create_tip_of_day_dialog()
	var tips := _get_tips()
	if tips.is_empty():
		return
	_tip_index = _tip_index % tips.size()
	_tip_label.text = tips[_tip_index]
	if is_instance_valid(_tip_checkbox):
		_tip_checkbox.button_pressed = _show_tips_on_startup
	_tip_of_day_dialog.popup_centered()

## "Next Tip" button handler — advance and display the next tip.
func _on_next_tip() -> void:
	var tips := _get_tips()
	if tips.is_empty():
		return
	_tip_index = (_tip_index + 1) % tips.size()
	_tip_label.text = tips[_tip_index]
	_save_tip_config()

## Checkbox toggled — update preference and persist immediately.
func _on_tip_checkbox_toggled(pressed: bool) -> void:
	print("[VG-TIP] Checkbox toggled: pressed=", pressed)
	_show_tips_on_startup = pressed
	_save_tip_config()

## Loads Tip of the Day preferences from a per-project config file.
func _load_tip_config() -> void:
	var config := ConfigFile.new()
	var path := "user://vg_tip_config.cfg"
	var err := config.load(path)
	print("[VG-TIP] _load_tip_config: path=", path, " err=", err)
	if err == OK:
		_show_tips_on_startup = config.get_value("tip_of_day", "show_on_startup", true)
		_tip_index = config.get_value("tip_of_day", "last_index", 0)
		print("[VG-TIP] Loaded: show_on_startup=", _show_tips_on_startup, " tip_index=", _tip_index)
	else:
		# First run — default is true, will be saved when user toggles checkbox
		_show_tips_on_startup = true
		_tip_index = 0
		print("[VG-TIP] Config not found, using defaults")

## Saves Tip of the Day preferences to a per-project config file.
func _save_tip_config() -> void:
	var config := ConfigFile.new()
	config.set_value("tip_of_day", "show_on_startup", _show_tips_on_startup)
	config.set_value("tip_of_day", "last_index", _tip_index)
	config.save("user://vg_tip_config.cfg")

# =============================================================================
# VB6 STATUS BAR
# =============================================================================

## Creates a VB6-style status bar at the bottom of the center panel.
func _create_vb6_status_bar() -> Label:
	var lbl = Label.new()
	lbl.name = "StatusBar"
	lbl.text = "  Form1  |  600 x 400  |  Grid: 8 px"
	lbl.custom_minimum_size.y = 22
	lbl.add_theme_font_size_override("font_size", 11)
	lbl.add_theme_color_override("font_color", Color(0.1, 0.1, 0.1))
	# Sunken 3D look
	var sb = StyleBoxFlat.new()
	sb.bg_color = _theme.get("panel_background", Color("#F0EDE8"))
	sb.border_color = Color(0.55, 0.55, 0.55)
	sb.border_width_top = 1
	sb.content_margin_left = 6
	sb.content_margin_right = 6
	sb.content_margin_top = 2
	sb.content_margin_bottom = 2
	lbl.add_theme_stylebox_override("normal", sb)
	return lbl

## Updates the status bar text based on form designer state.
func _update_status_bar() -> void:
	if not is_instance_valid(_status_bar) or not is_instance_valid(_form_designer):
		return
	var form_name = _form_designer.get_form_name() if _form_designer.has_method("get_form_name") else "Form1"
	var dirty_mark = " *" if _form_dirty else ""
	var status_text = _form_designer.get_status_text() if _form_designer.has_method("get_status_text") else ""
	var grid_size = _form_designer.get_grid_size() if _form_designer.has_method("get_grid_size") else 8
	_status_bar.text = "  %s%s  |  %s  |  Grid: %d px  |  Zoom: %d%%" % [form_name, dirty_mark, status_text, grid_size, int(_canvas_zoom * 100)]

## Track a form path in the recent forms list.
func _track_recent_form(path: String) -> void:
	if path.is_empty():
		return
	_recent_forms.erase(path)
	_recent_forms.push_front(path)
	while _recent_forms.size() > MAX_RECENT_FORMS:
		_recent_forms.pop_back()

## Called by C++ when control position/size changes or selection changes.
func _on_fd_status_changed(text: String) -> void:
	if is_instance_valid(_coord_label):
		_coord_label.text = text
	_update_status_bar()

## Called by C++ when form is resized via drag handles.
func _on_fd_form_resized(size: Vector2i) -> void:
	if is_instance_valid(_coord_label):
		_coord_label.text = "%d x %d" % [size.x, size.y]
	_update_status_bar()

## Finds Godot editor chrome that needs manual hiding (menu bar, title bar, status bar, bottom panel).
## Docks (left/right/bottom) are handled by EditorInterface.set_distraction_free_mode().
func _find_godot_chrome() -> void:
	var base = get_editor_interface().get_base_control()

	# ── Menu bar (File/Scene/Project/Debug/Editor/Help) ──
	if not is_instance_valid(_godot_menu_bar):
		_godot_menu_bar = _find_node_by_class_recursive(base, "MenuBar", 4)

	# ── Title bar HBox (run/pause/stop buttons, renderer dropdown, etc.) ──
	if not is_instance_valid(_godot_title_bar_hbox):
		_godot_title_bar_hbox = _find_title_bar_hbox(base)

	# ── Status bar at the very bottom ──
	if not is_instance_valid(_godot_status_bar):
		_godot_status_bar = _find_status_bar(base)

	# ── Bottom panel (Output/Debugger/Audio/Animation/etc.) ──
	if not is_instance_valid(_godot_bottom_panel):
		_godot_bottom_panel = _find_bottom_panel(base)

	# ── Main VSplitContainer (viewport vs bottom panel) ──
	# In Godot 4.5+, the container is a DockSplitContainer (inherits SplitContainer).
	# Walk UP from the found bottom panel to locate it.
	if not is_instance_valid(_godot_main_vsplit) and is_instance_valid(_godot_bottom_panel):
		var node = _godot_bottom_panel
		for i in range(12):
			var parent = node.get_parent()
			if not parent:
				break
			# Check for DockSplitContainer or VSplitContainer by class name
			var cls = parent.get_class()
			if cls == "DockSplitContainer" or parent is VSplitContainer:
				# Verify it's the vertical one (DockVSplitCenter)
				if parent is SplitContainer and (parent as SplitContainer).vertical:
					_godot_main_vsplit = parent as SplitContainer
					print("[VG] Main VSplit found: ", cls, "(", parent.name, ") at depth ", i + 1)
					break
			node = parent
	# Fallback: breadth-first search from root
	if not is_instance_valid(_godot_main_vsplit):
		_godot_main_vsplit = _find_main_vsplit(base, 0)
		if is_instance_valid(_godot_main_vsplit):
			print("[VG] Main VSplit found via root search")

## Recursively find a node with a given class name, limited by depth.
func _find_node_by_class_recursive(node: Node, cls: String, max_depth: int) -> Control:
	if max_depth <= 0:
		return null
	if node.get_class() == cls:
		return node as Control
	for child in node.get_children():
		var result = _find_node_by_class_recursive(child, cls, max_depth - 1)
		if result:
			return result
	return null

## Adds direct "Import VB6..." items to Godot's top Project menu.
## Falls back silently if the editor chrome isn't ready yet.
## Finds the title bar HBox that contains run/stop buttons and renderer dropdown.
## This is typically the first HBoxContainer child of the root VBoxContainer.
func _find_title_bar_hbox(base: Control) -> Control:
	# Walk the root of the editor: EditorNode → VBoxContainer → first HBox is the title bar
	var root_vbox = _find_node_by_class_recursive(base, "VBoxContainer", 3)
	if not root_vbox:
		return null
	# The title bar is typically a child HBox that contains buttons like "Run"/"Pause"/"Stop"
	for child in root_vbox.get_children():
		if child is HBoxContainer:
			# Check if it has run/play buttons (identifying mark of the title bar)
			for gc in child.get_children():
				if gc is Button:
					var btn := gc as Button
					if btn.tooltip_text.to_lower().contains("run") or btn.tooltip_text.to_lower().contains("play"):
						return child
				# Also check nested HBoxContainers (title bar can be split)
				if gc is HBoxContainer:
					for ggc in gc.get_children():
						if ggc is Button:
							var btn2 := ggc as Button
							if btn2.tooltip_text.to_lower().contains("run") or btn2.tooltip_text.to_lower().contains("play"):
								return child
	return null

## Finds the status bar at the very bottom of the editor.
func _find_status_bar(base: Control) -> Control:
	# The editor root is typically a VBoxContainer; the last child is the status bar.
	var root_vbox = _find_node_by_class_recursive(base, "VBoxContainer", 3)
	if not root_vbox:
		return null
	var count = root_vbox.get_child_count()
	if count == 0:
		return null
	# Walk from the bottom up to find a small HBox or Panel that looks like a status bar
	for i in range(count - 1, max(count - 4, -1), -1):
		var child = root_vbox.get_child(i)
		if child is HBoxContainer:
			# Status bar is usually a small HBox with labels/version info
			if child.custom_minimum_size.y < 40 or child.size.y < 40:
				return child
		if child is MarginContainer or child is PanelContainer:
			if child.size.y < 40:
				return child
	return null

## Finds the Godot editor's bottom panel (Output/Debugger/Audio/Animation tabs).
## In Godot 4.5+ this is an EditorBottomPanel node inside a DockSplitContainer.
func _find_bottom_panel(base: Control) -> Control:
	# Strategy 1: Find EditorBottomPanel by class name directly
	var ebp = _find_node_by_class_recursive(base, "EditorBottomPanel", 12)
	if ebp:
		print("[VG] Bottom panel found via EditorBottomPanel class")
		return ebp

	# Strategy 2: Find a Button with text "Output", walk up to EditorBottomPanel
	var output_btn = _find_button_by_text_recursive(base, "Output", 0)
	if output_btn:
		var node = output_btn
		for i in range(8):
			var parent = node.get_parent()
			if not parent:
				break
			if parent.get_class() == "EditorBottomPanel":
				print("[VG] Bottom panel found via Output button → EditorBottomPanel")
				return parent as Control
			if parent is SplitContainer and node is Control:
				# Found the split; the node is the bottom panel side
				print("[VG] Bottom panel found via Output button → SplitContainer child")
				return node as Control
			node = parent
		# Fallback: return the button's grandparent
		var hbox = output_btn.get_parent()
		if hbox:
			var vbox = hbox.get_parent()
			if vbox is Control:
				print("[VG] Bottom panel found via Output button → grandparent")
				return vbox as Control

	# Strategy 3: Find node containing "Filter Messages" text (visible in output panel)
	var filter_node = _find_node_with_text_recursive(base, "Filter Messages", 0)
	if filter_node:
		# Walk up to find a sizeable container
		var node = filter_node
		for i in range(5):
			var parent = node.get_parent()
			if not parent:
				break
			if parent is VSplitContainer:
				print("[VG] Bottom panel found via Filter Messages → parent of VSplit child")
				return node as Control
			node = parent

	print("[VG] Bottom panel: NOT found with any strategy")
	return null

## Find the main editor VSplitContainer (the one splitting viewport from bottom panel).
func _find_main_vsplit(node: Node, depth: int) -> VSplitContainer:
	if depth > 10:
		return null
	if node is VSplitContainer:
		# Check if this VSplit has at least 2 children and is tall (main editor area)
		if node.get_child_count() >= 2:
			var ctrl = node as Control
			if ctrl.size.y > 300:
				return node as VSplitContainer
	for child in node.get_children():
		var result = _find_main_vsplit(child, depth + 1)
		if result:
			return result
	return null

## Recursively find a node that has a property or child Label/Button with given text.
func _find_node_with_text_recursive(node: Node, txt: String, depth: int) -> Control:
	if depth > 16:
		return null
	if node is Label and (node as Label).text.strip_edges().begins_with(txt):
		return node as Control
	if node is Button and (node as Button).text.strip_edges().begins_with(txt):
		return node as Control
	for child in node.get_children():
		var result = _find_node_with_text_recursive(child, txt, depth + 1)
		if result:
			return result
	return null

## Recursively find a Button whose .text matches the given string.
func _find_button_by_text_recursive(node: Node, txt: String, depth: int) -> Button:
	if depth > 16:
		return null
	if node is Button:
		var btn_text: String = (node as Button).text.strip_edges()
		if btn_text == txt:
			return node as Button
	for child in node.get_children():
		var result = _find_button_by_text_recursive(child, txt, depth + 1)
		if result:
			return result
	return null

## Recursive helper to locate the bottom panel button bar.
func _search_bottom_panel_recursive(node: Node, depth: int) -> Control:
	if depth > 14:
		return null
	if node is HBoxContainer:
		var has_output := false
		var has_debugger := false
		for child in node.get_children():
			if child is Button:
				var btn_txt: String = (child as Button).text.strip_edges()
				if btn_txt == "Output":
					has_output = true
				elif btn_txt == "Debugger":
					has_debugger = true
		if has_output and has_debugger:
			var parent = node.get_parent()
			if parent is Control:
				return parent as Control
			return node as Control
	for child in node.get_children():
		var result = _search_bottom_panel_recursive(child, depth + 1)
		if result:
			return result
	return null

## Hides ALL Godot editor chrome for a clean VB6 experience.
## Uses EditorInterface.set_distraction_free_mode() for docks (left/right/bottom)
## and additionally hides menu bar, title bar, status bar, and bottom panel via _process().
func _hide_godot_panels() -> void:
	if _godot_docks_hidden:
		return

	# Use Godot's built-in distraction-free mode to hide all docks properly
	if not EditorInterface.is_distraction_free_mode_enabled():
		EditorInterface.set_distraction_free_mode(true)

	# Find and hide the additional chrome (menu bar, title bar, status bar, bottom panel)
	_find_godot_chrome()
	_chrome_to_keep_hidden = []
	if is_instance_valid(_godot_menu_bar):
		_chrome_to_keep_hidden.append(_godot_menu_bar)
	if is_instance_valid(_godot_title_bar_hbox):
		_chrome_to_keep_hidden.append(_godot_title_bar_hbox)
	if is_instance_valid(_godot_status_bar):
		_chrome_to_keep_hidden.append(_godot_status_bar)
	if is_instance_valid(_godot_bottom_panel):
		_chrome_to_keep_hidden.append(_godot_bottom_panel)
	else:
		print("[VG] WARNING: Bottom panel NOT found — Output window will remain visible")
	for ctrl in _chrome_to_keep_hidden:
		ctrl.visible = false

	# Collapse the main VSplitContainer to push the bottom panel out of view
	if is_instance_valid(_godot_main_vsplit):
		_godot_main_vsplit_offset = _godot_main_vsplit.split_offset
		_godot_main_vsplit.split_offset = int(_godot_main_vsplit.size.y)
		# Also hide the second child directly
		if _godot_main_vsplit.get_child_count() >= 2:
			var bottom_child = _godot_main_vsplit.get_child(1)
			if bottom_child is Control:
				bottom_child.visible = false
		print("[VG] Main VSplit collapsed (offset ", _godot_main_vsplit_offset, " → ", _godot_main_vsplit.split_offset, ")")

	print("[VG] Chrome to keep hidden: ", _chrome_to_keep_hidden.size(), " (bottom_panel=", is_instance_valid(_godot_bottom_panel), ")")

	# ── Window title ──
	if _godot_original_title.is_empty():
		var pname = ProjectSettings.get_setting("application/config/name", "")
		_godot_original_title = "Godot Engine" + (" - " + pname if not pname.is_empty() else "")
	var proj_name = ProjectSettings.get_setting("application/config/name", "Project1")
	var title_prefix: String = _theme.get("window_title_prefix", "Visual Gasic")
	DisplayServer.window_set_title(title_prefix + " - " + proj_name)

	_godot_docks_hidden = true

## Restores ALL Godot editor chrome when leaving Form Designer.
func _show_godot_panels() -> void:
	if not _godot_docks_hidden:
		return

	# Stop persistent hiding FIRST (so _process doesn't re-hide)
	_godot_docks_hidden = false

	# Restore distraction-free mode (brings back all docks)
	if EditorInterface.is_distraction_free_mode_enabled():
		EditorInterface.set_distraction_free_mode(false)

	# Restore menu/title/status bars
	for ctrl in _chrome_to_keep_hidden:
		if is_instance_valid(ctrl):
			ctrl.visible = true
	_chrome_to_keep_hidden = []

	# Restore the main VSplitContainer
	if is_instance_valid(_godot_main_vsplit):
		if _godot_main_vsplit.get_child_count() >= 2:
			var bottom_child = _godot_main_vsplit.get_child(1)
			if bottom_child is Control:
				bottom_child.visible = true
		_godot_main_vsplit.split_offset = _godot_main_vsplit_offset
		_godot_main_vsplit = null

	# ── Restore window title ──
	if not _godot_original_title.is_empty():
		DisplayServer.window_set_title(_godot_original_title)

	# Clear cached chrome references so they're re-discovered fresh next time
	_godot_menu_bar = null
	_godot_title_bar_hbox = null
	_godot_status_bar = null
	_godot_bottom_panel = null
	_bottom_panel_search_done = false

## Ensures a .tscn file on disk has the VB6 Classic Theme.
## If the file predates the theme feature (no "vb6_theme" marker),
## re-saves it through the C++ serializer which injects all StyleBoxes.
## This is a GDScript-side fallback that works even when the .so hasn't
## been reloaded (GDScript is hot-reloaded by the editor).
func _ensure_vb6_theme(tscn_path: String) -> void:
	if not FileAccess.file_exists(tscn_path):
		return
	var file = FileAccess.open(tscn_path, FileAccess.READ)
	if not file:
		return
	var text = file.get_as_text()
	file.close()
	if "vb6_theme" in text:
		return  # Already themed
	# The file is pre-theme — re-save through C++ serializer to inject it.
	# open_form() already loaded the controls; save_form_as() writes them
	# back with the full VB6 theme sub_resources.
	print("[VisualGasic] Auto-injecting VB6 Classic Theme into: ", tscn_path)
	_form_designer.save_form_as(tscn_path)
	# Force Godot to reload the scene from disk so the 2D viewport
	# picks up the new theme resources.
	EditorInterface.get_resource_filesystem().update_file(tscn_path)
	get_tree().create_timer(0.3).timeout.connect(_force_godot_scene_reload.bind(tscn_path))

## Syncs the currently edited scene into the C++ Form Designer canvas.
## Called by _make_visible(true) when user switches to Form Designer tab.
## Reads the scene root's .tscn path and loads it into the designer.
func _sync_scene_to_form_designer() -> void:
	if not _form_designer:
		return
	var scene_root = EditorInterface.get_edited_scene_root()
	if not scene_root:
		return
	# Only sync Window or CanvasLayer roots — never Node2D game scenes
	if not (scene_root is Window) and not (scene_root is CanvasLayer):
		return
	var scene_path = scene_root.scene_file_path
	if scene_path.is_empty():
		scene_path = scene_root.get_meta("_edit_scene_file_path", "") if scene_root.has_meta("_edit_scene_file_path") else ""
	if scene_path.is_empty():
		return
	if not scene_path.ends_with(".tscn") and not scene_path.ends_with(".scn"):
		return
	var form_path = _form_designer.get_form_path()
	# Only reload if the path changed (avoid re-parsing the same scene)
	if form_path == scene_path:
		# Safety fallback: if the C++ controls vector was somehow emptied
		# (e.g. by a stale reload race) but the .tscn exists on disk,
		# force a re-read so we recover the user's controls.
		if _form_designer.get_control_count() == 0 and FileAccess.file_exists(scene_path):
			print("VisualGasic: Controls lost — recovering from disk: ", scene_path)
			_form_designer.open_form(scene_path)
			_fixup_form_size_from_tscn(scene_path)
		return

	# Path mismatch — but if the designer already has controls in memory and
	# the form_path was simply lost (cleared to ""), we must NOT call
	# open_form() because that starts with controls.clear() and re-parses
	# the .tscn from disk (which may have 0 user controls).
	# Instead, re-establish the path by saving the current state to disk.
	if form_path.is_empty() and _form_designer.get_control_count() > 0:
		print("VisualGasic: form_path lost — re-establishing via save_form_as('", scene_path, "')  controls=", _form_designer.get_control_count())
		_form_designer.save_form_as(scene_path)
		return

	_form_designer.open_form(scene_path)
	_fixup_form_size_from_tscn(scene_path)
	print("VisualGasic: Synced scene '", scene_path, "' into Form Designer")
	# Apply VB6 Classic Theme directly to the live scene tree.
	# This ensures Godot's 2D viewport shows VB6 styling and Godot's own
	# save serializer will persist the theme into the .tscn.
	_apply_vb6_theme_to_scene_root()
	# Auto-populate the Properties panel with form-level properties so it
	# isn't empty on initial load (VB6 always shows the form's props).
	_populate_properties_for_form()

## Helper: populate the Properties panel with form-level properties.
## Called after a form is loaded into the C++ designer so the user
## immediately sees the form's props (like VB6) instead of an empty grid.
func _populate_properties_for_form() -> void:
	if is_instance_valid(_properties_inspector) and is_instance_valid(_form_designer):
		if _properties_inspector.has_method("show_form_properties"):
			_properties_inspector.show_form_properties(_form_designer)

## Signal: A control was selected in the C++ Form Designer canvas.
func _on_fd_control_selected(index: int) -> void:
	if not _form_designer:
		return
	_fd_last_selected_index = index
	var info = _form_designer.get_control_info(index)
	print("FormDesigner: Selected ", info.get("name", "?"), " (", info.get("type", "?"), ")")
	# Update properties inspector if available — pass designer ref + index
	if is_instance_valid(_properties_inspector) and _properties_inspector.has_method("show_control_properties"):
		_properties_inspector.show_control_properties(info, _form_designer, index)
	# Reset toolbox to pointer after a control is placed
	var cpp_toolbox = _get_toolbox_instance()
	if cpp_toolbox and cpp_toolbox.has_method("reset_to_pointer"):
		cpp_toolbox.reset_to_pointer()

## Signal: All controls deselected in the C++ Form Designer.
## Show form-level properties (VB6-style) instead of clearing.
func _on_fd_control_deselected() -> void:
	if is_instance_valid(_properties_inspector) and _properties_inspector.has_method("show_form_properties") and is_instance_valid(_form_designer):
		_properties_inspector.show_form_properties(_form_designer)
	elif is_instance_valid(_properties_inspector) and _properties_inspector.has_method("clear_properties"):
		_properties_inspector.clear_properties()

## Signal: Form was modified (dirty flag set) in the C++ Form Designer.
func _on_fd_form_modified() -> void:
	_form_dirty = true
	_update_dirty_indicator()

## Switches the toolbox tab to "Game UI" or back to "VG Forms".
## @param enabled: Whether Game UI mode is now active
func _on_game_ui_mode_changed(enabled: bool) -> void:
	var real_toolbox = _get_toolbox_instance()
	if real_toolbox:
		for c in real_toolbox.get_children():
			if c is TabContainer:
				if enabled:
					c.current_tab = TOOLBOX_TAB_GAME_UI
				else:
					c.current_tab = TOOLBOX_TAB_VG_FORMS
				break

## Update the title/status with a * dirty indicator when unsaved changes exist.
func _update_dirty_indicator() -> void:
	if not is_instance_valid(_status_bar) or not is_instance_valid(_form_designer):
		return
	var form_name = _form_designer.get_form_name() if _form_designer.has_method("get_form_name") else "Form1"
	var dirty_mark = " *" if _form_dirty else ""
	var status_text = _form_designer.get_status_text() if _form_designer.has_method("get_status_text") else ""
	var grid_size = _form_designer.get_grid_size() if _form_designer.has_method("get_grid_size") else 8
	_status_bar.text = "  %s%s  |  %s  |  Grid: %d px  |  Zoom: %d%%" % [form_name, dirty_mark, status_text, grid_size, int(_canvas_zoom * 100)]

## Flash a temporary message in the status bar, then restore after 2 seconds.
func _flash_status_message(msg: String) -> void:
	if not is_instance_valid(_status_bar):
		return
	var prev_text = _status_bar.text
	_status_bar.text = "  " + msg
	get_tree().create_timer(2.0).timeout.connect(func():
		if is_instance_valid(_status_bar):
			_update_status_bar()
	)

## Signal: Right-click on the form designer canvas.
## Shows a context menu with type-specific actions.
## @param index: Control index (-1 if right-clicked empty form area)
## @param position: Global screen position for popup placement
var _fd_context_menu: PopupMenu = null
var _fd_context_ctrl_index: int = -1
var _fd_last_selected_index: int = -1
var _editing_external_scene: bool = false
var _saving_external: bool = false  ## reentrancy guard for _save_external_data
var _switching_to_code_editor: bool = false  ## suppress reload in _make_visible(false) during double-click
var _pending_reload_path: String = ""  ## path to reload after main_screen_changed

func _on_fd_control_right_clicked(index: int, position: Vector2) -> void:
	# Clean up previous context menu if any
	if is_instance_valid(_fd_context_menu):
		_fd_context_menu.queue_free()
	
	_fd_context_ctrl_index = index
	_fd_context_menu = PopupMenu.new()
	_fd_context_menu.name = "FDContextMenu"
	
	if index >= 0:
		var info = _form_designer.get_control_info(index)
		var ctrl_type: String = info.get("type", "")
		var ctrl_name: String = info.get("name", "")
		var scene_path: String = info.get("scene_path", "")
		
		# Type-specific actions
		if ctrl_type == "MenuBar":
			_fd_context_menu.add_item("Edit Menus...", 100)
			_fd_context_menu.add_separator()
		
		# Common actions
		_fd_context_menu.add_item("View Code (" + ctrl_name + "_Click)\tF7", 10)
		_fd_context_menu.add_separator()
		_fd_context_menu.add_item("Cut\tCtrl+X", 31)
		_fd_context_menu.add_item("Copy\tCtrl+C", 32)
		_fd_context_menu.add_item("Delete\tDel", 30)
		_fd_context_menu.add_separator()
		_fd_context_menu.add_item("Bring to Front", 60)
		_fd_context_menu.add_item("Send to Back", 61)
		_fd_context_menu.add_separator()
		var is_locked = _locked_controls.has(ctrl_name)
		_fd_context_menu.add_check_item("Lock Controls", 70)
		_fd_context_menu.set_item_checked(_fd_context_menu.get_item_index(70), is_locked)
		_fd_context_menu.add_separator()
		_fd_context_menu.add_item("Edit Control Scene...", 20)
		var idx = _fd_context_menu.get_item_index(20)
		_fd_context_menu.set_item_disabled(idx, true)
		_fd_context_menu.add_separator()
		_fd_context_menu.add_item("Properties\tF4", 40)
	else:
		# Right-clicked on empty form area
		_fd_context_menu.add_item("View Code\tF7", 11)
		_fd_context_menu.add_item("Paste\tCtrl+V", 50)
		_fd_context_menu.add_separator()
		_fd_context_menu.add_item("Form Properties\tF4", 41)
	
	_fd_context_menu.id_pressed.connect(_on_fd_context_menu_pressed)
	_style_popup_menu(_fd_context_menu)
	get_editor_interface().get_base_control().add_child(_fd_context_menu)
	_fd_context_menu.popup(Rect2(position, Vector2.ZERO))

func _on_fd_context_menu_pressed(id: int) -> void:
	var index = _fd_context_ctrl_index
	match id:
		10: # View Code (control event handler)
			_on_fd_control_double_clicked(index)
		11: # View Code (form-level)
			_on_view_code()
		20: # Edit Control Scene
			_edit_control_scene(index)
		30: # Delete
			if _form_designer:
				_form_designer.remove_selected()
		31: # Cut
			if _form_designer:
				_form_designer.cut()
		32: # Copy
			if _form_designer:
				_form_designer.copy()
		40: # Properties (control)
			if is_instance_valid(_properties_inspector) and _properties_inspector.has_method("show_control_properties") and _form_designer:
				var info = _form_designer.get_control_info(index)
				_properties_inspector.show_control_properties(info, _form_designer, index)
		41: # Form Properties
			if is_instance_valid(_properties_inspector) and _properties_inspector.has_method("show_form_properties") and _form_designer:
				_properties_inspector.show_form_properties(_form_designer)
		50: # Paste
			if _form_designer:
				_form_designer.paste()
		60: # Bring to Front
			# NOTE: VisualGasicFormDesigner never bound bring_to_front/
			# send_to_back natively (confirmed via src/visual_gasic_form_designer.cpp),
			# so this and case 61 below always fell through to the
			# "else" status message and never actually moved anything.
			# Found during a full dropdown-menu audit, Aug 2026.
			if _form_designer:
				var info = _form_designer.get_control_info(index)
				var ctrl_name: String = info.get("name", "")
				var root = get_editor_interface().get_edited_scene_root()
				var node = root.find_child(ctrl_name, true, false) if root else null
				if node and node.get_parent():
					node.get_parent().move_child(node, node.get_parent().get_child_count() - 1)
					_flash_status_message(ctrl_name + " brought to front")
				else:
					_flash_status_message("Bring to Front: control not found")
		61: # Send to Back
			if _form_designer:
				var info = _form_designer.get_control_info(index)
				var ctrl_name: String = info.get("name", "")
				var root = get_editor_interface().get_edited_scene_root()
				var node = root.find_child(ctrl_name, true, false) if root else null
				if node and node.get_parent():
					node.get_parent().move_child(node, 0)
					_flash_status_message(ctrl_name + " sent to back")
				else:
					_flash_status_message("Send to Back: control not found")
		70: # Lock Position toggle
			if _form_designer:
				var info = _form_designer.get_control_info(index)
				var cname: String = info.get("name", "")
				if _locked_controls.has(cname):
					_locked_controls.erase(cname)
					_flash_status_message(cname + " unlocked")
				else:
					_locked_controls[cname] = true
					_flash_status_message(cname + " locked")
		100: # Edit Menus (MenuBar-specific)
			_open_menu_editor_for_fd(index)

## Opens a control's prototype scene for editing in the Godot scene editor.
## Built-in prototypes are copied to a user-editable location first.
func _edit_control_scene(index: int) -> void:
	if not _form_designer:
		return
	var info = _form_designer.get_control_info(index)
	var scene_path: String = info.get("scene_path", "")
	var ctrl_name: String = info.get("name", "")
	var ctrl_type: String = info.get("type", "")
	
	# Fall back to prototype if scene_path is empty or the file was deleted
	if scene_path.is_empty() or not FileAccess.file_exists(scene_path):
		scene_path = "res://addons/visual_gasic/prototypes/" + ctrl_type + ".tscn"
		if not FileAccess.file_exists(scene_path):
			push_error("No prototype scene found for control type '" + ctrl_type + "'")
			return
		_form_designer.set_control_property(index, "scene_path", scene_path)
	
	# Check if this is a built-in prototype (under addons/visual_gasic/)
	var is_builtin := scene_path.begins_with("res://addons/visual_gasic/")
	var edit_path := scene_path
	
	if is_builtin:
		# Copy to a user-editable location: res://custom_controls/<ControlName>.tscn
		var dir = DirAccess.open("res://")
		if dir and not dir.dir_exists("custom_controls"):
			dir.make_dir("custom_controls")
		
		var basename = scene_path.get_file()  # e.g. "MenuBar.tscn"
		edit_path = "res://custom_controls/" + ctrl_name + ".tscn"
		
		if not FileAccess.file_exists(edit_path):
			# Copy the prototype
			var src = FileAccess.open(scene_path, FileAccess.READ)
			if src:
				var content = src.get_as_text()
				src.close()
				var dst = FileAccess.open(edit_path, FileAccess.WRITE)
				if dst:
					dst.store_string(content)
					dst.close()
					print("VisualGasic: Copied built-in prototype to ", edit_path)
				else:
					push_error("Cannot write to " + edit_path)
					return
			else:
				push_error("Cannot read " + scene_path)
				return
		
		# Update the control's scene_path to point to the custom copy
		_form_designer.set_control_property(index, "scene_path", edit_path)
		# Also update scene_path in the control info struct via C++ API
		# (The C++ set_control_property stores in the properties dict,
		#  but scene_path is a separate field — we need a dedicated setter)
	
	# Open the scene in Godot's editor and switch to 2D
	_editing_external_scene = true
	get_editor_interface().open_scene_from_path(edit_path)
	EditorInterface.set_main_screen_editor("2D")
	print("VisualGasic: Opened control scene: ", edit_path)

## Signal: A control was double-clicked — generate event handler stub.
func _on_fd_control_double_clicked(index: int) -> void:
	if not _form_designer:
		return
	var info = _form_designer.get_control_info(index)
	var ctrl_name = info.get("name", "")
	var ctrl_type = info.get("type", "")
	if ctrl_name.is_empty():
		push_warning("VisualGasic: Double-click — control has no name")
		return
	# Determine default event suffix and parameters based on control type
	var event_suffix = "Click"
	var event_params = ""  # VB6-style parameter list
	if ctrl_type in ["LineEdit", "TextEdit"]:
		event_suffix = "Change"
	elif ctrl_type in ["HScrollBar", "VScrollBar", "HSlider", "VSlider", "SpinBox"]:
		event_suffix = "Change"
	elif ctrl_type == "Timer":
		event_suffix = "Timer"
	elif ctrl_type == "RadioButton":
		event_suffix = "Click"
	elif ctrl_type in ["StatusBar", "Toolbar"]:
		event_suffix = "Click"
	elif ctrl_type == "ListView":
		event_suffix = "Click"
	else:
		# --- Game UI prototype detection ---
		# Check if a prototype script exists for this type and has custom signals.
		# If so, use the primary signal (first one with parameters) as the event.
		var proto_script: GDScript = null
		var scene_path = info.get("scene_path", "")
		if not scene_path.is_empty() and FileAccess.file_exists(scene_path):
			var gd_path = scene_path.replace(".tscn", ".gd")
			if FileAccess.file_exists(gd_path):
				proto_script = load(gd_path) as GDScript
		if proto_script == null:
			# Try standard lookup paths
			for dir in ["res://addons/visual_gasic/prototypes/game_ui/", "res://addons/visual_gasic/prototypes/"]:
				var gd_path = dir + ctrl_type + ".gd"
				if FileAccess.file_exists(gd_path):
					proto_script = load(gd_path) as GDScript
					break
		if proto_script:
			var sig_list = proto_script.get_script_signal_list()
			if sig_list.size() > 0:
				# Prefer first signal with parameters (more useful as a handler)
				var best_sig = null
				for sig in sig_list:
					if sig.has("args") and sig["args"].size() > 0:
						best_sig = sig
						break
				if best_sig == null:
					best_sig = sig_list[0]
				event_suffix = best_sig["name"]
				# Build VB6-style parameter list
				if best_sig.has("args") and best_sig["args"].size() > 0:
					var parts: PackedStringArray = []
					for arg in best_sig["args"]:
						var vb_type = _godot_type_to_vb6(arg.get("type", 0))
						parts.append(arg["name"] + " As " + vb_type)
					event_params = ", ".join(parts)
	# VB6 control-array convention: if this control has an Index property set
	# (control_array_index >= 0), every event handler receives `Index As Integer`
	# as the first argument so the same Sub can serve all elements of the array.
	if int(info.get("control_array_index", -1)) >= 0:
		event_params = "Index As Integer" + ("" if event_params.is_empty() else ", " + event_params)
	# Get form path — try multiple fallbacks
	var form_path = _form_designer.get_form_path()
	if form_path.is_empty():
		# Try syncing from the currently edited scene
		_sync_scene_to_form_designer()
		form_path = _form_designer.get_form_path()
	if form_path.is_empty():
		# Still empty — auto-save form to a default location
		var form_name = _form_designer.get_form_name() if _form_designer.has_method("get_form_name") else "Form1"
		var default_path = "res://" + form_name + ".tscn"
		print("VisualGasic: Form not saved yet — auto-saving to ", default_path)
		_form_designer.save_form_as(default_path)
		form_path = _form_designer.get_form_path()
	if form_path.is_empty():
		push_warning("VisualGasic: Cannot open code — form has no save path. Save the form first (File > Save).")
		return

	# ── Read existing .tscn signal connections BEFORE save_form() overwrites the file.
	# save_form() rewrites the .tscn from _serialize_to_tscn() which preserves
	# [connection] lines, but we read here first as a belt-and-suspenders guard.
	var tscn_method := _get_tscn_connection_method(form_path, ctrl_name)

	# ── Persist controls to disk BEFORE switching to the code editor ──
	# This guarantees the .tscn is up-to-date regardless of what deferred
	# operations or Godot save cycles happen during the view switch.
	_form_designer.save_form()

	var vg_path := _get_vg_path_from_tscn(form_path)
	if vg_path.is_empty():
		vg_path = form_path.get_basename() + ".vg"
	var sub_name = ctrl_name + "_" + event_suffix
	# ── Check if the .tscn already wires this control to a differently-named method.
	# This handles the case where the connection was added manually or by VS Code/AI
	# rather than through the VG form designer.
	if not tscn_method.is_empty():
		sub_name = tscn_method
	print("VisualGasic: Double-click → opening ", sub_name, " in ", vg_path)

	# ── Use embedded code editor (VB6 style: stays within Form Designer) ──
	if is_instance_valid(_embedded_code_editor):
		_open_in_embedded_editor(vg_path, sub_name, event_params)
	else:
		# Fallback: open in Godot's Script editor (old behavior)
		_switching_to_code_editor = true
		_open_or_create_event_handler(vg_path, sub_name)

## Returns the .vg script path declared in a .tscn's ext_resource block,
## or "" if not found. Handles projects where the .vg basename differs from the .tscn.
## Example: [ext_resource type="Script" path="res://infoview_companion.vg" id="1"]
func _get_vg_path_from_tscn(tscn_path: String) -> String:
	if tscn_path.is_empty():
		return ""
	var abs_path := ProjectSettings.globalize_path(tscn_path) if tscn_path.begins_with("res://") else tscn_path
	var read_path := abs_path if FileAccess.file_exists(abs_path) else tscn_path
	if not FileAccess.file_exists(read_path):
		return ""
	var f := FileAccess.open(read_path, FileAccess.READ)
	if not f:
		return ""
	var text := f.get_as_text()
	f.close()
	var rx := RegEx.new()
	rx.compile("\\[ext_resource[^\\]]*type=\"Script\"[^\\]]*path=\"([^\"]+\\.vg)\"")
	var m := rx.search(text)
	if m:
		var res_path: String = m.get_string(1)
		# Convert res:// to absolute if needed
		if res_path.begins_with("res://"):
			return ProjectSettings.globalize_path(res_path)
		return res_path
	return ""

## Returns the method name wired to `ctrl_name`'s primary signal in the .tscn,
## or "" if no connection is found. Handles both full-path and short-name from= values.
## Example match: [connection signal="pressed" from="Shell/Row/btnOK" to="." method="btnOK_Click"]
func _get_tscn_connection_method(tscn_path: String, ctrl_name: String) -> String:
	if tscn_path.is_empty() or ctrl_name.is_empty():
		return ""
	var abs_path := ProjectSettings.globalize_path(tscn_path) if tscn_path.begins_with("res://") else tscn_path
	if not FileAccess.file_exists(abs_path) and not FileAccess.file_exists(tscn_path):
		return ""
	var f := FileAccess.open(abs_path if FileAccess.file_exists(abs_path) else tscn_path, FileAccess.READ)
	if not f:
		return ""
	var text := f.get_as_text()
	f.close()
	# Scan every [connection ...] line
	for line in text.split("\n"):
		var stripped := line.strip_edges()
		if not stripped.begins_with("[connection "):
			continue
		# from= value ends with the control name (may be a path like "Shell/Row/btnOK")
		var from_match := false
		var from_idx := stripped.find("from=\"")
		if from_idx >= 0:
			var from_start := from_idx + 6
			var from_end := stripped.find("\"", from_start)
			if from_end > from_start:
				var from_val := stripped.substr(from_start, from_end - from_start)
				# Match if the path ends with /ctrl_name or equals ctrl_name
				if from_val == ctrl_name or from_val.ends_with("/" + ctrl_name):
					from_match = true
		if not from_match:
			continue
		# to="." only — skip connections to other nodes
		if stripped.find("to=\".\"") < 0:
			continue
		# Extract method=
		var method_idx := stripped.find("method=\"")
		if method_idx < 0:
			continue
		var method_start := method_idx + 8
		var method_end := stripped.find("\"", method_start)
		if method_end > method_start:
			return stripped.substr(method_start, method_end - method_start)
	return ""

# =============================================================================
# 3D SCENE EDITOR — Double-click / View Code → VG event handler (v4.4.0)
# =============================================================================

## Signal: A 3D object was double-clicked (or "View Code" chosen) — generate
## the default event handler stub and switch to the code editor, exactly like
## the form designer does for 2D controls.
##
## If the 3D scene hasn't been saved yet (no .tscn path), the user is prompted
## to save first via a "Save Scene As" dialog.  The pending double-click info
## is stashed and replayed automatically after the save completes.
func _on_3d_node_double_clicked(node: Node3D) -> void:
	if not is_instance_valid(node):
		return

	var node_name: String = node.name
	if node_name.is_empty():
		return

	var event_suffix := VGIntelliSense.get_default_event_for_node(node)
	var event_params := _ECE_SCRIPT._get_event_params(event_suffix)

	# ── Check whether the 3D scene has been saved ──
	# Each 3D scene needs its own .tscn (and therefore its own .vg).
	# If the scene has never been saved, prompt the user now.
	var scene_path := ""
	if is_instance_valid(_vg_3d_editor) and _vg_3d_editor.has_method("get_scene_path"):
		scene_path = _vg_3d_editor.get_scene_path()

	if scene_path.is_empty():
		# Stash the double-click info so we can replay it after saving
		_pending_3d_dblclick = {
			"node_name": node_name,
			"event_suffix": event_suffix,
			"event_params": event_params,
		}
		print("VisualGasic: 3D scene not saved yet — prompting Save As before opening code")
		if _vg_3d_editor.has_method("save_scene_as"):
			_vg_3d_editor.save_scene_as()
		else:
			push_warning("VisualGasic: 3D editor does not support save_scene_as()")
		return

	# ── Scene is saved — derive .vg path from the .tscn ──
	var vg_path: String = scene_path.get_basename() + ".vg"

	var sub_name = node_name + "_" + event_suffix
	print("VisualGasic: 3D double-click → opening ", sub_name, " in ", vg_path)

	# ── Open in embedded code editor ──
	if is_instance_valid(_embedded_code_editor):
		_open_in_embedded_editor(vg_path, sub_name, event_params)
		# Feed 3D node names AFTER open so they override any form designer names
		_feed_3d_node_names_to_editor()
		# Explicitly select the correct object and event in the dropdowns
		if _embedded_code_editor.has_method("select_object_and_event"):
			_embedded_code_editor.select_object_and_event(node_name, event_suffix)
	else:
		_switching_to_code_editor = true
		_open_or_create_event_handler(vg_path, sub_name)

## Called when a node is selected in the 3D editor — update Properties panel.
func _on_3d_node_selected(node: Node3D) -> void:
	if is_instance_valid(_properties_inspector) and is_instance_valid(node):
		_properties_inspector.update_properties(node)

## Called when the 3D editor clears its selection — clear Properties panel.
func _on_3d_selection_cleared() -> void:
	if is_instance_valid(_properties_inspector):
		_properties_inspector.clear_properties()

## Called when the 3D editor successfully saves a scene (Save or Save As).
## If there was a pending double-click, replay it now that we have a path.
func _on_3d_scene_saved(path: String) -> void:
	if _pending_3d_dblclick.is_empty():
		return
	var info = _pending_3d_dblclick
	_pending_3d_dblclick = {}

	var vg_path: String = path.get_basename() + ".vg"
	var node_name: String = info.get("node_name", "")
	var event_suffix: String = info.get("event_suffix", "Ready")
	var event_params: String = info.get("event_params", "")
	var sub_name = node_name + "_" + event_suffix

	print("VisualGasic: 3D scene saved → resuming code-open: ", sub_name, " in ", vg_path)

	if is_instance_valid(_embedded_code_editor):
		_open_in_embedded_editor(vg_path, sub_name, event_params)
		_feed_3d_node_names_to_editor()
		if _embedded_code_editor.has_method("select_object_and_event"):
			_embedded_code_editor.select_object_and_event(node_name, event_suffix)
	else:
		_switching_to_code_editor = true
		_open_or_create_event_handler(vg_path, sub_name)

## Feed 3D scene node names to the embedded code editor's Object dropdown,
## so the user can navigate between objects just like form controls.
func _feed_3d_node_names_to_editor() -> void:
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(_vg_3d_editor):
		return
	# Use get_scene_node_info() which returns name + type in one call
	if _vg_3d_editor.has_method("get_scene_node_info"):
		var node_info: Array = _vg_3d_editor.get_scene_node_info()
		if node_info.size() > 0:
			var names: Array[String] = []
			var info_list: Array[Dictionary] = []
			for entry in node_info:
				var n: String = entry.get("name", "")
				var t: String = entry.get("type", "Node3D")
				names.append(n)
				info_list.append({"name": n, "type": t})
			_embedded_code_editor.set_control_names(names)
			_embedded_code_editor.set_control_info_list(info_list)
			return
	# Fallback: names only (no type info)
	if _vg_3d_editor.has_method("get_scene_node_names"):
		var names: Array = _vg_3d_editor.get_scene_node_names()
		if names.size() > 0:
			var combined: Array[String] = []
			for n in names:
				combined.append(n)
			_embedded_code_editor.set_control_names(combined)

# =============================================================================
# 2D SCENE EDITOR CALLBACKS
# =============================================================================

## Called when user double-clicks a node in the 2D editor — open code.
func _on_2d_node_double_clicked(node: Node) -> void:
	if not is_instance_valid(node):
		return

	var node_name: String = node.name
	if node_name.is_empty():
		return

	var event_suffix := VGIntelliSense.get_default_event_for_node(node)
	var event_params := _ECE_SCRIPT._get_event_params(event_suffix)

	# ── Check whether the 2D scene has been saved ──
	var scene_path := ""
	if is_instance_valid(_vg_2d_editor) and _vg_2d_editor.has_method("get_scene_path"):
		scene_path = _vg_2d_editor.get_scene_path()

	if scene_path.is_empty():
		_pending_2d_dblclick = {
			"node_name": node_name,
			"event_suffix": event_suffix,
			"event_params": event_params,
		}
		print("VisualGasic: 2D scene not saved yet — prompting Save As before opening code")
		if _vg_2d_editor.has_method("save_scene_as"):
			_vg_2d_editor.save_scene_as()
		return

	# ── Scene is saved — derive .vg path from the .tscn ──
	# Prefer the Script resource declared in the .tscn over the basename convention,
	# so projects where the .vg name differs from the .tscn name work correctly.
	var vg_path: String = _get_vg_path_from_tscn(scene_path)
	if vg_path.is_empty():
		vg_path = scene_path.get_basename() + ".vg"
	var sub_name = node_name + "_" + event_suffix

	# ── Check .tscn [connection] entries first ──
	var tscn_method := _get_tscn_connection_method(scene_path, node_name)
	if not tscn_method.is_empty():
		sub_name = tscn_method

	# ── Scan .vg for an existing Connect() wiring this node to a handler ──
	# AGCK generates: Connect(GetNode("Path/NodeName"), "pressed", "OnHandler")
	# We look for the actual handler name so double-click navigates to real code.
	# Also check for Sub NodeName_Click / NodeName_Pressed as VB6 conventions.
	if FileAccess.file_exists(vg_path):
		var vg_text := FileAccess.open(vg_path, FileAccess.READ).get_as_text()
		# 1) Look for Connect() wiring — handles AGCK-style and any explicit connect
		var safe_name := node_name.replace("(", "\\(").replace(")", "\\)")
		var rx := RegEx.new()
		rx.compile("Connect\\s*\\(\\s*GetNode\\s*\\(\\s*\"(?:[^\"]*/)?%s\"\\s*\\)\\s*,\\s*\"[^\"]*\"\\s*,\\s*\"([^\"]+)\"" % safe_name)
		var m = rx.search(vg_text)
		if m:
			sub_name = m.get_string(1)
			print("VisualGasic: Found connected handler '", sub_name, "' for node '", node_name, "'")
		else:
			# 2) Fallback: look for Sub NodeName_Click (VB6 convention for buttons)
			var candidates: Array[String] = [
				node_name + "_Click",
				node_name + "_Pressed",
				node_name + "_" + event_suffix,
			]
			for candidate in candidates:
				if vg_text.contains("Sub " + candidate):
					sub_name = candidate
					print("VisualGasic: Found existing sub '", sub_name, "' for node '", node_name, "'")
					break

	print("VisualGasic: 2D double-click → opening ", sub_name, " in ", vg_path)

	if is_instance_valid(_embedded_code_editor):
		# Derive the event part from the resolved sub_name so the dropdown matches.
		var resolved_event := event_suffix
		if sub_name.begins_with(node_name + "_"):
			resolved_event = sub_name.substr(node_name.length() + 1)
		_open_in_embedded_editor(vg_path, sub_name, event_params)
		_feed_2d_node_names_to_editor()
		# Defer select_object_and_event so it runs AFTER ensure_event_handler's
		# deferred center_viewport_to_caret — otherwise the dropdown rebuild
		# resets the caret to line 0 before the scroll fires.
		if _embedded_code_editor.has_method("select_object_and_event"):
			_embedded_code_editor.select_object_and_event.call_deferred(node_name, resolved_event)
	else:
		_switching_to_code_editor = true
		_open_or_create_event_handler(vg_path, sub_name)

## Called when a node is selected in the 2D editor — update Properties panel.
func _on_2d_node_selected(node: Node) -> void:
	if is_instance_valid(_properties_inspector) and is_instance_valid(node):
		_properties_inspector.update_properties(node)

## Called when the 2D editor clears its selection — clear Properties panel.
func _on_2d_selection_cleared() -> void:
	if is_instance_valid(_properties_inspector):
		_properties_inspector.clear_properties()

## Called when the 2D editor successfully saves a scene.
func _on_2d_scene_saved(path: String) -> void:
	if _pending_2d_dblclick.is_empty():
		return
	var info = _pending_2d_dblclick
	_pending_2d_dblclick = {}

	var vg_path: String = path.get_basename() + ".vg"
	var node_name: String = info.get("node_name", "")
	var event_suffix: String = info.get("event_suffix", "Ready")
	var event_params: String = info.get("event_params", "")
	var sub_name = node_name + "_" + event_suffix

	print("VisualGasic: 2D scene saved → resuming code-open: ", sub_name, " in ", vg_path)

	if is_instance_valid(_embedded_code_editor):
		_open_in_embedded_editor(vg_path, sub_name, event_params)
		_feed_2d_node_names_to_editor()
		if _embedded_code_editor.has_method("select_object_and_event"):
			_embedded_code_editor.select_object_and_event(node_name, event_suffix)
	else:
		_switching_to_code_editor = true
		_open_or_create_event_handler(vg_path, sub_name)

## Feed 2D scene node names to the embedded code editor's Object dropdown.
func _feed_2d_node_names_to_editor() -> void:
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(_vg_2d_editor):
		return
	if _vg_2d_editor.has_method("get_scene_node_info"):
		var node_info: Array = _vg_2d_editor.get_scene_node_info()
		if node_info.size() > 0:
			var names: Array[String] = []
			var info_list: Array[Dictionary] = []
			for entry in node_info:
				var n: String = entry.get("name", "")
				var t: String = entry.get("type", "Node2D")
				names.append(n)
				info_list.append({"name": n, "type": t})
			_embedded_code_editor.set_control_names(names)
			_embedded_code_editor.set_control_info_list(info_list)
			return
	if _vg_2d_editor.has_method("get_scene_node_names"):
		var names: Array = _vg_2d_editor.get_scene_node_names()
		if names.size() > 0:
			var combined: Array[String] = []
			for n in names:
				combined.append(n)
			_embedded_code_editor.set_control_names(combined)

# =============================================================================
# CONTROLS INSPECTOR — Visual Form Debugger callbacks (v4.3.0)
# =============================================================================

## Called when the debugger plugin receives form control data from the game process.
func _on_form_controls_received(controls: Array) -> void:
	if is_instance_valid(_controls_inspector):
		_controls_inspector.receive_controls(controls)

## Called when the debugger hits a breakpoint — activates the Controls Inspector.
func _on_debug_break_for_controls_inspector(_file: String, _line: int) -> void:
	if is_instance_valid(_controls_inspector):
		_controls_inspector.set_debugging(true)
		# Use instance 0 by default (first attached script)
		_controls_inspector.set_instance_id(0)

## Called when the debugger hits a breakpoint on a .vg script — navigate
## to the correct file and line in the embedded VG code editor.
var _debug_nav_queued := false
var _debug_nav_file := ""
var _debug_nav_line := 0
var _debug_raise_queued := false

func _debug_code_editor_is_open() -> bool:
	if not is_instance_valid(_embedded_code_editor):
		return false
	if is_instance_valid(_vg_code_editor_float) and _vg_code_editor_float.visible:
		return true
	return _embedded_code_editor.is_visible_in_tree()

func _queue_debug_editor_raise() -> void:
	# grab_focus() here re-enters the editor from the debugger callback and
	# steals F11 from the code editor. Raise once, after this message returns,
	# and only when the game window is actually covering the editor.
	var editor_root := get_editor_interface().get_base_control()
	var editor_window: Window = editor_root.get_window() if editor_root else null
	if editor_window and editor_window.has_focus():
		return
	if _debug_raise_queued:
		return
	_debug_raise_queued = true
	_raise_debug_editor_window.call_deferred()

func _raise_debug_editor_window() -> void:
	_debug_raise_queued = false
	var editor_root := get_editor_interface().get_base_control()
	if editor_root:
		var editor_window := editor_root.get_window()
		if editor_window:
			if not editor_window.has_focus():
				editor_window.move_to_foreground()
			return
	DisplayServer.window_move_to_foreground()

func _on_debug_break_navigate(file: String, line: int) -> void:
	if not file.ends_with(".vg"):
		return
	_queue_debug_editor_raise()
	if not is_instance_valid(_embedded_code_editor):
		return

	# Editor already up: swap the buffer if the step crossed into another
	# module, then move the arrow. Rebuilding the float, refreshing the
	# navigator, and arming layout timers on every F11 stacked up while
	# tracing _Input into PlayHandleKey until the editor stopped answering.
	if _debug_code_editor_is_open():
		if _embedded_code_editor.is_dirty() and not vg_script_paths_equal(_embedded_code_editor.get_file_path(), file):
			_embedded_code_editor.save_file()
		if not vg_script_paths_equal(_embedded_code_editor.get_file_path(), file):
			_embedded_code_editor.load_file(file)
		_apply_embedded_debug_caret(file, line, false)
		return

	# If we're already showing code for a different file, save first
	if _embedded_code_editor.is_dirty() and not vg_script_paths_equal(_embedded_code_editor.get_file_path(), file):
		_embedded_code_editor.save_file()

	# Load only when switching files — res:// vs absolute must not reload (VB6 keeps breakpoints)
	if not vg_script_paths_equal(_embedded_code_editor.get_file_path(), file):
		_embedded_code_editor.load_file(file)
		_feed_control_names_to_editor()

	# First stop in this file still waits one frame so Godot's debugger
	# can finish selecting the Script editor before we pull the VG view
	# forward. Later steps in the same file take the fast path above.
	if _debug_nav_queued and vg_script_paths_equal(_debug_nav_file, file):
		_debug_nav_line = line
		return
	_debug_nav_queued = true
	_debug_nav_file = file
	_debug_nav_line = line
	_switching_to_code_editor = true
	get_tree().create_timer(0.05).timeout.connect(_flush_deferred_debug_nav, CONNECT_ONE_SHOT)

## First break in a file: open the VG code view after Godot's debugger
## has finished selecting the Script editor. Later steps skip this.
func _flush_deferred_debug_nav() -> void:
	_debug_nav_queued = false
	if _debug_nav_file.is_empty():
		_switching_to_code_editor = false
		return
	_deferred_switch_to_vg_code_view(_debug_nav_file, _debug_nav_line)


func _deferred_switch_to_vg_code_view(file: String, line: int) -> void:
	if not is_inside_tree():
		_switching_to_code_editor = false
		return
	_switching_to_code_editor = true
	_open_vg_script_for_debug_automation(file, line)
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_immediate"):
		_embedded_code_editor.focus_immediate()
	_switching_to_code_editor = false

func _connect_code_edit_debug_step_signals(code_edit: CodeEdit) -> void:
	if not is_instance_valid(code_edit):
		return
	if code_edit.has_signal("debug_continue_requested") \
			and not code_edit.debug_continue_requested.is_connected(_on_code_edit_debug_continue):
		code_edit.debug_continue_requested.connect(_on_code_edit_debug_continue)
	if code_edit.has_signal("debug_step_over_requested") \
			and not code_edit.debug_step_over_requested.is_connected(_on_code_edit_debug_step_over):
		code_edit.debug_step_over_requested.connect(_on_code_edit_debug_step_over)
	if code_edit.has_signal("debug_step_into_requested") \
			and not code_edit.debug_step_into_requested.is_connected(_on_code_edit_debug_step_into):
		code_edit.debug_step_into_requested.connect(_on_code_edit_debug_step_into)
	if code_edit.has_signal("debug_step_out_requested") \
			and not code_edit.debug_step_out_requested.is_connected(_on_code_edit_debug_step_out):
		code_edit.debug_step_out_requested.connect(_on_code_edit_debug_step_out)

func _on_code_edit_debug_continue() -> void:
	if is_instance_valid(immediate_window) and immediate_window.has_method("_on_debug_continue"):
		immediate_window._on_debug_continue()

func _on_code_edit_debug_step_over() -> void:
	if is_instance_valid(immediate_window) and immediate_window.has_method("_on_debug_step_over"):
		immediate_window._on_debug_step_over()

func _on_code_edit_debug_step_into() -> void:
	if is_instance_valid(immediate_window) and immediate_window.has_method("_on_debug_step_into"):
		immediate_window._on_debug_step_into()

func _on_code_edit_debug_step_out() -> void:
	if is_instance_valid(immediate_window) and immediate_window.has_method("_on_debug_step_out"):
		immediate_window._on_debug_step_out()

## Called when the game continues from a breakpoint.
func _on_debug_continued_for_controls_inspector() -> void:
	if is_instance_valid(_controls_inspector):
		_controls_inspector.set_debugging(false)
	# Clear the VB6-style yellow arrow
	_clear_executing_line_indicator()

## Called when the debug session ends entirely.
func _on_debug_stopped_for_controls_inspector() -> void:
	if is_instance_valid(_controls_inspector):
		_controls_inspector.set_debugging(false)
	# Clear the VB6-style yellow arrow
	_clear_executing_line_indicator()

## Clear the yellow executing line arrow from the code editor.
func _clear_executing_line_indicator() -> void:
	if is_instance_valid(_embedded_code_editor):
		var code_edit = _embedded_code_editor.get_code_edit()
		if code_edit and code_edit.has_method("clear_executing_line"):
			code_edit.clear_executing_line()

## Called when the user drags the yellow arrow to a new line (Set Next Statement).
func _on_set_next_statement(target_line_1based: int) -> void:
	if debugger_plugin and debugger_plugin.is_session_active():
		var script_path := ""
		if is_instance_valid(_embedded_code_editor):
			script_path = _embedded_code_editor.get_file_path()
		print("VisualGasic: Set Next Statement → ", script_path.get_file() if not script_path.is_empty() else "(root)", ":", target_line_1based)
		debugger_plugin.set_next_statement(target_line_1based, script_path)
	else:
		push_warning("VisualGasic: Set Next Statement — no active debug session")

## Called when the VM reports the Set Next Statement target was not found in
## the current bytecode chunk (defense-in-depth; the editor guard should have
## caught this already, but race conditions or edge cases are possible).
func _on_set_next_statement_failed(requested_line: int, actual_line: int) -> void:
	push_warning("Set Next Statement: line %d not in current procedure. Reverting to line %d." % [requested_line, actual_line])
	if is_instance_valid(_embedded_code_editor):
		var code_edit = _embedded_code_editor.get_code_edit()
		if code_edit and code_edit.has_method("set_executing_line"):
			# actual_line is 1-based from VM, set_executing_line expects 0-based
			code_edit.set_executing_line(actual_line - 1)

# =============================================================================
# DATA TIPS — hover-to-inspect wiring
# =============================================================================

func _on_data_tips_variables_received(variables: Dictionary) -> void:
	if is_instance_valid(_data_tips):
		_data_tips.set_debug_variables(variables)
	_wire_data_tips_to_embedded_editor()
	if is_instance_valid(_embedded_code_editor):
		var code_edit: CodeEdit = _embedded_code_editor.get_code_edit()
		if code_edit and code_edit.has_method("set_debug_paused"):
			code_edit.set_debug_paused(true)
	# Also update pinned inline values with the same data
	_update_pinned_inline_values(variables)

func _on_data_tips_debug_ended() -> void:
	if is_instance_valid(_data_tips):
		_data_tips.clear_debug_state()

# =============================================================================
# RUN TO CURSOR — set temp breakpoint, continue, auto-remove on hit
# =============================================================================

var _run_to_cursor_file: String = ""
var _run_to_cursor_line: int = -1
var _run_to_cursor_added_temp: bool = false

func _on_run_to_cursor(target_line_1based: int) -> void:
	if not debugger_plugin or not debugger_plugin.is_session_active():
		push_warning("VisualGasic: Run to Cursor — no active debug session")
		return
	# Get the current script path from the embedded code editor
	var script_path := ""
	if is_instance_valid(_embedded_code_editor):
		script_path = _embedded_code_editor.get_file_path()
	if script_path.is_empty():
		push_warning("VisualGasic: Run to Cursor — no script file")
		return
	# Remember the temp breakpoint so we can remove it when hit
	_run_to_cursor_file = normalize_vg_script_path(script_path)
	_run_to_cursor_line = target_line_1based
	_run_to_cursor_added_temp = false
	# Inject a temporary breakpoint at the target line (only if not already set)
	if not debugger_plugin._breakpoints.has(_run_to_cursor_file):
		debugger_plugin._breakpoints[_run_to_cursor_file] = []
	var bp_list: Array = debugger_plugin._breakpoints[_run_to_cursor_file]
	if target_line_1based not in bp_list:
		bp_list.append(target_line_1based)
		_run_to_cursor_added_temp = true
	# Sync to game and continue execution
	debugger_plugin._sync_breakpoints_to_game()
	debugger_plugin.debug_continue()
	print("VisualGasic: Run to Cursor → ", script_path.get_file(), ":", target_line_1based)

func _on_run_to_cursor_break_hit(file: String, line: int) -> void:
	## Check if this break was from our Run-to-Cursor temp breakpoint.
	if _run_to_cursor_line <= 0 or not vg_script_paths_equal(file, _run_to_cursor_file) or line != _run_to_cursor_line:
		return
	# Remove only a breakpoint we injected for Run-to-Cursor — never a user F9 breakpoint (VB6)
	if _run_to_cursor_added_temp:
		if debugger_plugin._breakpoints.has(_run_to_cursor_file):
			var bp_list: Array = debugger_plugin._breakpoints[_run_to_cursor_file]
			bp_list.erase(_run_to_cursor_line)
			debugger_plugin._sync_breakpoints_to_game()
		if is_instance_valid(_embedded_code_editor):
			var code_edit = _embedded_code_editor.get_code_edit()
			if code_edit:
				var zero_line := _run_to_cursor_line - 1
				if zero_line >= 0 and zero_line < code_edit.get_line_count() \
					and code_edit.is_line_breakpointed(zero_line):
					code_edit.set_line_as_breakpoint(zero_line, false)
		print("VisualGasic: Run to Cursor → hit, temp breakpoint removed")
	_run_to_cursor_file = ""
	_run_to_cursor_line = -1
	_run_to_cursor_added_temp = false

# =============================================================================
# EXCEPTION ASSISTANT — VB6-style unhandled error popup
# =============================================================================

var _last_error_variables: Dictionary = {}
var _last_error_file: String = ""
var _last_error_line: int = 0

func _on_error_break_received(file: String, line: int, message: String, code: int) -> void:
	## Show the Exception Assistant popup when an unhandled runtime error breaks.
	_last_error_file = file
	_last_error_line = line
	print("VisualGasic: Exception Assistant → %s:%d — Error %d: %s" % [file.get_file(), line, code, message])
	# Collect current variables from the Data Tips cache (they're sent with the break)
	_last_error_variables.clear()
	if is_instance_valid(_data_tips) and _data_tips.has_method("get_debug_variables"):
		_last_error_variables = _data_tips.get_debug_variables()
	# Defer the popup show — the error_break message arrives before
	# Godot's debug_enter is fully processed, so showing immediately
	# can get buried behind editor panels.  A short delay lets the break
	# state settle before we pop the dialog to the front.
	if is_instance_valid(_exception_assistant):
		_exception_assistant.call_deferred("show_error", file, line, message, code, _last_error_variables)
	# Log to the Errors tab so it persists after the popup is dismissed
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("log_runtime_error"):
		_embedded_code_editor.log_runtime_error(file, line, message, code)
	# Also update Vibe Code panel's error context silently
	if is_instance_valid(_ai_help_panel):
		_ai_help_panel.set_error_context(file, line, message, _last_error_variables)

func _on_exception_debug() -> void:
	## User chose Debug — navigate to the error site in the VG code editor.
	print("VisualGasic: Exception Assistant → Debug (navigating to error site)")
	if not _last_error_file.is_empty() and _last_error_line > 0:
		_on_debug_break_navigate(_last_error_file, _last_error_line)

func _on_exception_continue() -> void:
	## User chose Continue — resume execution past the error.
	print("VisualGasic: Exception Assistant → Continue")
	if debugger_plugin and debugger_plugin.is_session_active():
		debugger_plugin.debug_continue()

func _on_exception_end() -> void:
	## User chose End — stop the running game.
	print("VisualGasic: Exception Assistant → End (stopping game)")
	if debugger_plugin:
		debugger_plugin.debug_stop()

func _on_exception_ask_ai(file: String, line: int, message: String, code: int, variables: Dictionary) -> void:
	## User chose Ask AI — send error context to the Vibe Code panel.
	print("VisualGasic: Exception Assistant → Ask AI")
	if is_instance_valid(_ai_help_panel):
		_ai_help_panel.set_error_context(file, line, message, variables)
		# Auto-trigger the "Explain Last Error" action
		_ai_help_panel._on_explain_error()
		# Switch to the Vibe Code tab in the IDE's bottom tabs
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_bottom_tab"):
			_embedded_code_editor.focus_bottom_tab(_ai_help_panel)

func _on_exception_ai_repair(file: String, line: int, message: String, code: int, variables: Dictionary) -> void:
	## User chose Fix with AI — open the repair dialog (Tier 2 of AI roadmap).
	print("VisualGasic: Exception Assistant → Fix with AI (%s:%d)" % [file.get_file(), line])
	if _ai_repair_dialog == null or not is_instance_valid(_ai_repair_dialog):
		var repair_script = load("res://addons/visual_gasic/vg_ai_repair.gd")
		if repair_script == null:
			push_error("VisualGasic: vg_ai_repair.gd not found")
			return
		_ai_repair_dialog = repair_script.new()
		# Host the dialog on the editor's base control so it floats over the IDE.
		var host = EditorInterface.get_base_control() if Engine.is_editor_hint() else null
		if host:
			host.add_child(_ai_repair_dialog)
		else:
			add_child(_ai_repair_dialog)
		if _ai_repair_dialog.has_signal("repair_applied"):
			_ai_repair_dialog.repair_applied.connect(_on_ai_repair_applied)
	_ai_repair_dialog.request_repair(file, line, message, code, variables)

func _on_ai_repair_applied(file: String, line_count_changed: int) -> void:
	print("VisualGasic: AI Repair applied to %s (%+d lines)" % [file.get_file(), line_count_changed])
	# If the patched file is open in the embedded editor, reload it from disk.
	if is_instance_valid(_embedded_code_editor):
		var current: String = ""
		if _embedded_code_editor.has_method("get_file_path"):
			current = _embedded_code_editor.get_file_path()
		if current == file and _embedded_code_editor.has_method("reload_from_disk"):
			_embedded_code_editor.reload_from_disk()
		elif current == file and _embedded_code_editor.has_method("open_file"):
			_embedded_code_editor.open_file(file)

# =============================================================================
# CALL STACK NAVIGATION — frame-level variable inspection
# =============================================================================

func _on_stack_level_locals_received(level: int, locals: Dictionary) -> void:
	if level == 0 and is_instance_valid(_data_tips) and _data_tips.has_method("merge_debug_variables"):
		_data_tips.merge_debug_variables(locals)
	## Update the Immediate Window's variables panel with locals from a specific frame.
	if is_instance_valid(immediate_window):
		# Temporarily replace variables with this frame's locals
		immediate_window._variables = locals
		if immediate_window.has_method("_refresh_variables_tree"):
			immediate_window._refresh_variables_tree()
		elif immediate_window._var_tree:
			# Manual refresh if no dedicated method
			immediate_window._update_watch_expressions()
		print("VisualGasic: Stack frame %d locals → %d variables" % [level, locals.size()])

# =============================================================================
# BOOKMARKS — save/load sidecar files on file save/open
# =============================================================================

func _save_bookmarks_for_current_file() -> void:
	## Save bookmarks for the currently open file in the embedded code editor.
	if not is_instance_valid(_embedded_code_editor):
		return
	var file_path: String = ""
	if _embedded_code_editor.has_method("get_file_path"):
		file_path = _embedded_code_editor.get_file_path()
	if file_path.is_empty():
		return
	var code_edit = _embedded_code_editor.get_code_edit()
	if code_edit and code_edit.has_method("save_bookmarks"):
		code_edit.save_bookmarks(file_path)

func _load_bookmarks_for_current_file() -> void:
	## Load bookmarks for the currently open file in the embedded code editor.
	if not is_instance_valid(_embedded_code_editor):
		return
	var file_path: String = ""
	if _embedded_code_editor.has_method("get_file_path"):
		file_path = _embedded_code_editor.get_file_path()
	if file_path.is_empty():
		return
	var code_edit = _embedded_code_editor.get_code_edit()
	if code_edit and code_edit.has_method("load_bookmarks"):
		code_edit.load_bookmarks(file_path)

# =============================================================================
# TRACEPOINTS (LOG POINTS) — breakpoints that log instead of pausing
# =============================================================================

func _on_tracepoint_set(line: int, message: String) -> void:
	## Called when the user sets/changes a tracepoint in the code editor.
	## Sends to the running game so the debug handler can log-and-continue.
	var script_path := ""
	if is_instance_valid(_embedded_code_editor):
		script_path = _embedded_code_editor.get_file_path()
	if script_path.is_empty():
		return
	var line_1based := line + 1  # CodeEdit is 0-based, debugger is 1-based
	if debugger_plugin and debugger_plugin.is_session_active():
		if message.is_empty():
			debugger_plugin.remove_tracepoint(script_path, line_1based)
			print("VisualGasic: Tracepoint removed → ", script_path.get_file(), ":", line_1based)
		else:
			debugger_plugin.set_tracepoint(script_path, line_1based, message)
			print("VisualGasic: Tracepoint set → ", script_path.get_file(), ":", line_1based, " msg='", message, "'")

# =============================================================================
# EDIT AND CONTINUE — VB6 signature feature: apply edits while debug-paused
# =============================================================================

func _on_edit_and_continue() -> void:
	## Called when the user presses Ctrl+Shift+Enter (or the toolbar button).
	## Sends the current editor source to the running game for hot-reload.
	if not debugger_plugin or not debugger_plugin.is_session_active():
		push_warning("VisualGasic: Edit & Continue — no active debug session")
		return
	if not is_instance_valid(_embedded_code_editor):
		return
	var script_path: String = _embedded_code_editor.get_file_path()
	if script_path.is_empty():
		return
	var code_edit = _embedded_code_editor.get_code_edit()
	if not code_edit:
		return
	var new_source: String = code_edit.text
	debugger_plugin.edit_and_continue(script_path, new_source)
	print("VisualGasic: Edit & Continue → sent ", script_path.get_file(), " (", new_source.length(), " chars)")
	# Visual feedback: flash the status bar
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("show_status_message"):
		_embedded_code_editor.show_status_message("✓ Edit & Continue applied")

# =============================================================================
# PINNED INLINE VALUES — live variable values next to source lines
# =============================================================================

func _on_pin_inline_value(line: int, variable: String) -> void:
	## Called when the user pins/unpins an inline value (Ctrl+Shift+Alt+P).
	print("VisualGasic: Pin inline value → line ", line, " var '", variable, "'")

func _update_pinned_inline_values(variables: Dictionary) -> void:
	## Forward current debug variables to the code editor's pinned values overlay.
	if is_instance_valid(_embedded_code_editor):
		var code_edit = _embedded_code_editor.get_code_edit()
		if code_edit and code_edit.has_method("update_pinned_values"):
			code_edit.update_pinned_values(variables)

## Called when the user double-clicks a control in the Controls Inspector to
## navigate to its event handler (e.g. Command1_Click).
func _on_controls_navigate_to_event(control_name: String, event_suffix: String) -> void:
	if control_name.is_empty() or event_suffix.is_empty():
		return
	# Determine the .vg file path from the current form
	var vg_path := ""
	if _form_designer:
		var form_path = _form_designer.get_form_path()
		if not form_path.is_empty():
			vg_path = form_path.get_basename() + ".vg"
	# Fallback: use the embedded code editor's current file
	if vg_path.is_empty() and is_instance_valid(_embedded_code_editor):
		vg_path = _embedded_code_editor.get_file_path()
	if vg_path.is_empty():
		push_warning("VisualGasic: Controls Inspector — no .vg file associated with the current form.")
		return
	var sub_name = control_name + "_" + event_suffix
	# Check .tscn for an existing wired method name
	if _form_designer:
		var tscn_method := _get_tscn_connection_method(_form_designer.get_form_path(), control_name)
		if not tscn_method.is_empty():
			sub_name = tscn_method
	print("VisualGasic: Controls Inspector → opening ", sub_name, " in ", vg_path)
	if is_instance_valid(_embedded_code_editor):
		_open_in_embedded_editor(vg_path, sub_name)
	else:
		_switching_to_code_editor = true
		_open_or_create_event_handler(vg_path, sub_name)

# =============================================================================
# EMBEDDED CODE EDITOR — VB6-style in-place code view
# =============================================================================

## Opens a .vg file in the embedded code editor and navigates to a sub.
## Switches the canvas area to code view while keeping all VB6 panels.
func _open_in_embedded_editor(vg_path: String, sub_name: String, params: String = "") -> void:
	if not is_instance_valid(_embedded_code_editor):
		return

	# If we're already showing code for a different file, save first
	if _embedded_code_editor.is_dirty() and _embedded_code_editor.get_file_path() != vg_path:
		_embedded_code_editor.save_file()

	# Load the file (only reloads if path changed)
	if _embedded_code_editor.get_file_path() != vg_path:
		_embedded_code_editor.load_file(vg_path)
		# Feed control names to the Object dropdown
		_feed_control_names_to_editor()

	# Ensure the event handler stub exists and navigate to it
	_embedded_code_editor.ensure_event_handler(sub_name, params)

	_open_vg_script_in_editor(vg_path, -1, true)

	# Push vg path to Code Navigator so both dropdowns work inside the VG IDE
	# (the file isn't open in Godot's native script editor, so the navigator
	# can't derive the path from get_current_script()).
	var _nav_ece = _get_navigator()
	if _nav_ece and _nav_ece.has_method("set_override_vg_path"):
		_nav_ece.set_override_vg_path(vg_path)
		_nav_ece.refresh_objects()

## Opens a standalone .vg module file in the embedded code editor (no form needed).
## Called from the Project Explorer when double-clicking a module or clicking View Code.
func open_module_in_embedded_editor(vg_path: String, line: int = -1) -> void:
	_open_vg_script_in_editor(vg_path, line, true)

## Feed the current form's control names and form name to the embedded code editor.
func _feed_control_names_to_editor() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var names: Array[String] = []
	var form_name: String = "Form1"
	var info_list: Array[Dictionary] = []

	# Primary source: the C++ form designer (if loaded and has controls)
	if is_instance_valid(_form_designer):
		var count = _form_designer.get_control_count()
		for i in count:
			var info = _form_designer.get_control_info(i)
			if typeof(info) != TYPE_DICTIONARY:
				continue
			var n := str(info.get("name", ""))
			if not n.is_empty():
				names.append(n)
				info_list.append(info)
		if _form_designer.has_method("get_form_name"):
			form_name = str(_form_designer.get_form_name())

	# Fallback: if the form designer has no controls, read them from the
	# currently edited scene tree. Skip while asset editors are active —
	# walking the scene during grid/hex/sprite editing can crash Godot.
	if names.is_empty() and not _asset_editor_view_active():
		var scene_root = EditorInterface.get_edited_scene_root()
		if is_instance_valid(scene_root):
			form_name = scene_root.name
			var child_count := scene_root.get_child_count()
			for i in child_count:
				var child = scene_root.get_child(i)
				if not is_instance_valid(child):
					continue
				var n: String = str(child.name)
				# Skip internal chrome (_FormBackground, etc.)
				if n.is_empty() or n.begins_with("_"):
					continue
				names.append(n)
				info_list.append({"name": n, "type": child.get_class()})

	if not is_instance_valid(_embedded_code_editor):
		return
	_embedded_code_editor.set_control_names(names)
	if _embedded_code_editor.has_method("set_form_name"):
		_embedded_code_editor.set_form_name(form_name)
	if _embedded_code_editor.has_method("set_control_info_list"):
		_embedded_code_editor.set_control_info_list(info_list)


func _asset_editor_view_active() -> bool:
	if is_instance_valid(_vg_grid_editor) and _vg_grid_editor.visible:
		return true
	if is_instance_valid(_vg_sprite_editor) and _vg_sprite_editor.visible:
		return true
	return false

## Wire the Output and System Console tabs to live data sources.
## Called deferred so the code editor's UI is fully built.
func _wire_output_tabs() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return

	# 1) Route Debug.Print from running game → Output tab
	if debugger_plugin and debugger_plugin.has_signal("debug_print_received"):
		if not debugger_plugin.debug_print_received.is_connected(_on_debug_print_to_output):
			debugger_plugin.debug_print_received.connect(_on_debug_print_to_output)

	# 2) Route profiler data summaries → Output tab
	if debugger_plugin and debugger_plugin.has_signal("profiler_data_received"):
		if not debugger_plugin.profiler_data_received.is_connected(_on_profiler_to_output):
			debugger_plugin.profiler_data_received.connect(_on_profiler_to_output)

	if is_instance_valid(_profiler_panel) and debugger_plugin:
		_profiler_panel.set_debugger_plugin(debugger_plugin)

	# 3) Log an initial message so the Output tab isn't empty
	var ts = Time.get_datetime_string_from_system(false, true)
	_embedded_code_editor.append_output("Session started: " + ts, Color(0.3, 0.3, 0.6))

	print("VisualGasic: Output and System Console tabs wired")

## Profiler tab only — safe to call from _sync_bottom_panel_mount (no hex / duplicate tabs).
func _ensure_profiler_bottom_tab() -> void:
	if not _use_legacy_vg_ide_main_screen():
		return
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(_profiler_panel):
		return
	if _profiler_panel.get_meta("vg_embedded_bottom", false):
		return
	if not _embedded_code_editor.has_method("add_bottom_tab"):
		return
	_embedded_code_editor.add_bottom_tab("Profiler", _profiler_panel)
	_profiler_panel.set_meta("vg_embedded_bottom", true)
	print("VisualGasic: Profiler embedded in IDE bottom tabs")


## Embed VG panels into the IDE's bottom TabContainer (deferred after IDE layout is built).
func _embed_ide_bottom_panels() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	if not _embedded_code_editor.has_method("add_bottom_tab"):
		push_warning("VisualGasic: Embedded code editor missing add_bottom_tab — panels stay parked")
		return

	_ensure_profiler_bottom_tab()

	if _use_legacy_vg_ide_main_screen():
		if is_instance_valid(_controls_inspector) and not _controls_inspector.get_meta("vg_embedded_bottom", false):
			_embedded_code_editor.add_bottom_tab("Controls", _controls_inspector)
			_controls_inspector.set_meta("vg_embedded_bottom", true)
		if is_instance_valid(_package_browser) and not _package_browser.get_meta("vg_embedded_bottom", false):
			_embedded_code_editor.add_bottom_tab("Packages", _package_browser)
			_package_browser.set_meta("vg_embedded_bottom", true)

	_ensure_ai_pair_bottom_tab()

	# Create and embed the Hex Editor here so it is guaranteed to run after
	# the IDE layout and bottom tab container are fully built.
	if not is_instance_valid(_hex_editor):
		var hex_editor_script = load("res://addons/visual_gasic/vg_hex_editor.gd")
		if hex_editor_script:
			_hex_editor = hex_editor_script.new()
			_hex_editor.request_open_dialog.connect(_on_hex_request_open_dialog)
			_hex_editor.request_save_as_dialog.connect(_on_hex_request_save_as_dialog)
			_hex_editor.request_compare_dialog.connect(_on_hex_request_compare_dialog)
			# Register as an enabled-but-low-priority generic byte editor.
			# Priority 1 means it loses to every typed editor (sprite, code,
			# scene) for known extensions but wins by default for unknown
			# binary types (.bin, .dat, .save, etc.) that nothing else handles.
			VGPluginRegistry.get_instance().register_provider(
				"hex_editor",
				{
					"name": "VG Hex Editor",
					"provides": ["asset_editor.binary", "asset_editor.bytes"],
					"handles_extensions": ["bin", "dat", "save", "hex"],
					"priority": 1,
					"enabled": true,
				},
				_hex_editor
			)
			print("VisualGasic: Hex Editor instance created OK")
		else:
			push_error("VisualGasic: FAILED to load vg_hex_editor.gd")
	if is_instance_valid(_hex_editor):
		_embedded_code_editor.add_bottom_tab("Hex Editor", _hex_editor)
		print("VisualGasic: Hex Editor tab added — tab count now: " + str(_embedded_code_editor.get_node("BottomPanel/BottomTabs").get_tab_count()) if _embedded_code_editor.has_node("BottomPanel/BottomTabs") else "VisualGasic: Hex Editor tab added")
	else:
		push_error("VisualGasic: Hex Editor still invalid after creation attempt")
	call_deferred("_sync_bottom_panel_mount")


func get_narcea_live_capture():
	return _narcea_live_capture


func _ensure_narcea_live_capture() -> void:
	if is_instance_valid(_narcea_live_capture):
		return
	var script := load("res://addons/visual_gasic/vg_narcea_live_capture.gd")
	if script == null:
		push_warning("VisualGasic: vg_narcea_live_capture.gd missing")
		return
	_narcea_live_capture = script.new()
	_narcea_live_capture.name = "VGNarceaLiveCapture"
	add_child(_narcea_live_capture)
	if debugger_plugin:
		_narcea_live_capture.setup(debugger_plugin, self)
	if is_instance_valid(_ai_help_panel) and _ai_help_panel.has_method("bind_narcea_live_capture"):
		_ai_help_panel.bind_narcea_live_capture(_narcea_live_capture)
	if is_instance_valid(immediate_window) and immediate_window.has_method("set_narcea_live_capture"):
		immediate_window.set_narcea_live_capture(_narcea_live_capture)


func _ensure_ai_help_panel() -> void:
	if is_instance_valid(_ai_help_panel):
		return
	var ai_help_script = load("res://addons/visual_gasic/vg_ai_help.gd")
	if ai_help_script == null:
		push_error("VisualGasic: failed to load vg_ai_help.gd — Vibe Code disabled")
		return
	_ai_help_panel = ai_help_script.new()
	if not is_instance_valid(_ai_help_panel):
		push_error("VisualGasic: vg_ai_help.gd failed to instantiate — Vibe Code disabled")
		_ai_help_panel = null
		return
	add_child(_ai_help_panel)
	_ai_help_panel.visible = false
	if is_instance_valid(_narcea_live_capture) and _ai_help_panel.has_method("bind_narcea_live_capture"):
		_ai_help_panel.bind_narcea_live_capture(_narcea_live_capture)
	print("VisualGasic: Vibe Code panel created")


func _ai_pair_is_embedded() -> bool:
	if not is_instance_valid(_ai_help_panel) or not is_instance_valid(_embedded_code_editor):
		return false
	if not ("_bottom_tabs" in _embedded_code_editor):
		return false
	var tabs: Variant = _embedded_code_editor.get("_bottom_tabs")
	if tabs == null or not is_instance_valid(tabs):
		return false
	return _ai_help_panel.get_parent() == tabs


func _ensure_ai_pair_bottom_tab() -> void:
	_ensure_ai_help_panel()
	if not is_instance_valid(_ai_help_panel) or not is_instance_valid(_embedded_code_editor):
		return
	if not _embedded_code_editor.has_method("add_bottom_tab"):
		return
	if _ai_pair_is_embedded():
		return
	_embedded_code_editor.add_bottom_tab("Vibe Code", _ai_help_panel)
	print("VisualGasic: Vibe Code embedded in IDE bottom tabs")

## Debug.Print output from running game → Output tab
func _on_debug_print_to_output(text: String) -> void:
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.append_output("[Debug.Print] " + text, Color(0.0, 0.4, 0.5))

## Profiler report summary → Output tab
func _on_profiler_to_output(report: Dictionary) -> void:
	if is_instance_valid(_embedded_code_editor):
		var profiles: Dictionary = report.get("profiles", {})
		var counters: Dictionary = report.get("counters", {})
		var summary := "Profiler: %d function entries, %d counters" % [profiles.size(), counters.size()]
		if report.get("profiling_enabled", false):
			summary += " (recording)"
		_embedded_code_editor.append_output(summary, Color(0.4, 0.4, 0.2))

## Log a message to the Output tab (callable from anywhere in the plugin).
func _log_output(msg: String, color: Color = Color(0.1, 0.1, 0.1)) -> void:
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("append_output"):
		_embedded_code_editor.append_output(msg, color)

## Show/hide the toolbar widgets that only make sense in the Form Designer
## (alignment tools, color palette, Indexes toggle, Live/Freeze toggle).
## The unified ▶ Play MenuButton and the mode-toggle buttons (Code/Form/3D/
## 2D/Sprite) stay visible in every view — only the form-specific extras
## get hidden in Code/3D/2D/Sprite views. Also honors the
## vg/form_designer_enabled opt-out: when disabled they stay hidden
## everywhere.
func _set_form_designer_widgets_visible(show_form_widgets: bool) -> void:
	var enabled := true
	if ProjectSettings.has_setting("vg/form_designer_enabled"):
		enabled = bool(ProjectSettings.get_setting("vg/form_designer_enabled", true))
	var vis := show_form_widgets and enabled
	if is_instance_valid(alignment_toolbar):
		alignment_toolbar.visible = vis
	if is_instance_valid(_color_palette):
		_color_palette.visible = vis
	if is_instance_valid(_ide_layout):
		var row := _ide_layout.get_node_or_null("ToolbarPanel/ToolbarScroll/ToolbarRow")
		if row:
			var idx_btn := row.get_node_or_null("ShowIndexesBtn")
			if idx_btn:
				idx_btn.visible = vis
			var freeze_btn := row.get_node_or_null("FreezePreviewsBtn")
			if freeze_btn:
				freeze_btn.visible = vis
			# The "▣ Form" mode-toggle button follows the enabled flag only
			# (it's a mode switch, not a form-only widget): hidden when the
			# designer is opted-out, visible in every other view otherwise.
			var form_btn := row.get_node_or_null("ViewObjectBtn")
			if form_btn:
				form_btn.visible = enabled

## Opens a project file from the FileSystem browser in the appropriate VG editor.
func _on_file_browser_open_requested(path: String) -> void:
	var ext := path.get_extension().to_lower()
	if ext == "vg" or ext == "gd":
		_open_vg_script_in_editor(path, -1, true)
	elif ext == "tscn" or ext == "scn":
		# Open scene in the form designer / 3D editor via Godot's editor interface
		get_editor_interface().open_scene_from_path(path)
	# Other file types: no special handler, signal already emitted for plugins

## Returns true if the hex editor is ready to use.
func _ensure_hex_editor() -> bool:
	if is_instance_valid(_hex_editor):
		return true
	push_warning("VisualGasic: Hex Editor not available — IDE not fully loaded yet")
	return false

func _on_hex_request_open_dialog() -> void:
	var fd := FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access    = FileDialog.ACCESS_FILESYSTEM
	fd.title     = "Open File — VG Hex Editor"
	var abs : String = ProjectSettings.globalize_path("res://")
	if DirAccess.dir_exists_absolute(abs):
		fd.current_dir = abs
	fd.file_selected.connect(_hex_editor.open_file)
	fd.file_selected.connect(func(_p): fd.queue_free())
	fd.canceled.connect(fd.queue_free)
	get_editor_interface().get_base_control().add_child(fd)
	fd.call_deferred("popup_centered_ratio", 0.7)

func _on_hex_request_save_as_dialog(current_path: String) -> void:
	var fd := FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_SAVE_FILE
	fd.access    = FileDialog.ACCESS_FILESYSTEM
	fd.title     = "Save As — VG Hex Editor"
	if not current_path.is_empty():
		var abs : String = current_path
		if current_path.begins_with("res://"):
			abs = ProjectSettings.globalize_path(current_path)
		fd.current_path = abs
	fd.file_selected.connect(_hex_editor._save_to_path)
	fd.file_selected.connect(func(_p): fd.queue_free())
	fd.canceled.connect(fd.queue_free)
	get_editor_interface().get_base_control().add_child(fd)
	fd.call_deferred("popup_centered_ratio", 0.7)

func _on_hex_request_compare_dialog() -> void:
	var fd := FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access    = FileDialog.ACCESS_FILESYSTEM
	fd.title     = "Open File to Compare — VG Hex Editor"
	fd.file_selected.connect(_hex_editor._load_compare_file)
	fd.file_selected.connect(func(_p): fd.queue_free())
	fd.canceled.connect(fd.queue_free)
	get_editor_interface().get_base_control().add_child(fd)
	fd.call_deferred("popup_centered_ratio", 0.7)

## Opens a file in the VG Hex Editor.  Called from the FileSystem browser right-click.
func _on_hex_editor_open(path: String) -> void:
	if not _ensure_hex_editor():
		return
	_hex_editor.open_file(path)
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_bottom_tab"):
		_embedded_code_editor.focus_bottom_tab(_hex_editor)


func _on_hex_editor_open_grid(path: String, grid_width: int, elem_size: int) -> void:
	if not _ensure_hex_editor():
		return
	if _hex_editor.has_method("open_file_with_grid") and grid_width > 0 and elem_size > 0:
		_hex_editor.open_file_with_grid(path, grid_width, elem_size)
	else:
		_hex_editor.open_file(path)
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_bottom_tab"):
		_embedded_code_editor.focus_bottom_tab(_hex_editor)


func _on_reveal_in_file_browser(path: String) -> void:
	if path.is_empty():
		return
	_show_code_view()
	if is_instance_valid(_vg_file_browser):
		_vg_file_browser.visible = true
		if _vg_file_browser.has_method("reveal_path"):
			_vg_file_browser.reveal_path(path)


func _on_open_path_external(path: String) -> void:
	if path.is_empty() or not FileAccess.file_exists(path):
		return
	_DatafileExternal.open_file(ProjectSettings.globalize_path(path))

## Opens the Hex Editor with a file-picker dialog.  Called from the Tools menu.
func _on_hex_editor_menu() -> void:
	if not _ensure_hex_editor():
		return
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.has_method("focus_bottom_tab"):
		_embedded_code_editor.focus_bottom_tab(_hex_editor)
	_hex_editor.open_with_dialog()

## Toggles the embedded Browser Dashboard server and opens the URL in the
## default browser.  Phase-1 server lives in `vg_dashboard_server.gd` — see
## that file for the security model (loopback-only, GET-only).
var _vg_dashboard_server = null
var _vg_mcp_server = null

func _start_mcp_server() -> void:
	if _vg_mcp_server != null and is_instance_valid(_vg_mcp_server):
		return
	var McpCls = load("res://addons/visual_gasic/vg_mcp_server.gd")
	if McpCls == null:
		push_warning("[VG] Cannot load vg_mcp_server.gd — MCP server unavailable")
		return
	_vg_mcp_server = McpCls.new()
	_vg_mcp_server.name = "VGMcpServer"
	add_child(_vg_mcp_server)
	if is_instance_valid(_narcea_live_capture):
		_vg_mcp_server.narcea_live_capture = _narcea_live_capture
	_vg_mcp_server.start_server()
func _on_browser_dashboard() -> void:
	if _vg_dashboard_server == null:
		var DashCls = load("res://addons/visual_gasic/vg_dashboard_server.gd")
		if DashCls == null:
			push_error("[VG] Cannot load vg_dashboard_server.gd")
			return
		_vg_dashboard_server = DashCls.new()
		_vg_dashboard_server.name = "VGDashboardServer"
		add_child(_vg_dashboard_server)
	if _vg_dashboard_server.is_running():
		var url := String(_vg_dashboard_server.get_url())
		OS.shell_open(url)
		print("[VG] Dashboard already running — opening %s" % url)
		return
	if _vg_dashboard_server.start_server():
		var url := String(_vg_dashboard_server.get_url())
		OS.shell_open(url)

const _TOOLBOX_DEFAULT_W := 180

## Mount or hide the Context rail in the left ToolboxPanel (Code view sidecar).
func _set_code_context_rail_in_toolbox(toolbox_panel: Control, show_rail: bool) -> void:
	if not toolbox_panel or not is_instance_valid(_embedded_code_editor):
		return
	var rail: Control = _embedded_code_editor.get_context_rail()
	if not rail:
		return
	if show_rail:
		var enabled: bool = _embedded_code_editor.is_context_rail_enabled()
		var rail_w: int = _embedded_code_editor.get_context_rail_width()
		if rail.get_parent() != toolbox_panel:
			if rail.get_parent():
				rail.get_parent().remove_child(rail)
			toolbox_panel.add_child(rail)
		rail.visible = enabled
		rail.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		rail.size_flags_vertical = Control.SIZE_EXPAND_FILL
		if toolbox_panel is PanelContainer:
			toolbox_panel.custom_minimum_size.x = rail_w if enabled else _TOOLBOX_DEFAULT_W
	else:
		if rail:
			rail.visible = false
		if toolbox_panel is PanelContainer:
			toolbox_panel.custom_minimum_size.x = _TOOLBOX_DEFAULT_W

## Switch the center panel from form canvas to code editor.
func _show_code_view() -> void:
	if not _use_legacy_vg_ide_main_screen():
		return
	if is_instance_valid(_vg_code_editor_float) and _vg_code_editor_float.visible:
		_vg_code_editor_float.visible = false
	_restore_embedded_code_editor_to_ide_mount(false)
	if _showing_code_view:
		# Already in code view — just make sure the right panel is visible
		# (Working Nodes may have hidden it on its way out).
		var rp = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
		if rp:
			rp.visible = true
		var tb = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
		if tb:
			_set_code_context_rail_in_toolbox(tb, true)
		call_deferred("_poll_dual_editor_stale")
		return
	_showing_code_view = true
	_showing_3d_view = false
	_showing_2d_view = false
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_plugin_view = false

	# Deactivate any active plugin
	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	# Hide the canvas scroll, 3D editor, 2D editor, and sprite editor — show the code editor
	# Re-show CenterStack itself (plugin view hid it so its empty space wouldn't
	# claim half of CanvasRightSplit).
	var center_stack_code = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_code:
		center_stack_code.visible = true
	var canvas_scroll = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll:
		canvas_scroll.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = true
		call_deferred("_sync_bottom_panel_mount")
		call_deferred("_poll_dual_editor_stale")
		# Deferred focus so layout settles
		var ce = _embedded_code_editor.get_code_edit()
		if ce:
			ce.grab_focus.call_deferred()

	# Swap left panel: hide Toolbox (wrapper + header), show Context rail
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel:
		toolbox_panel.visible = true  # Ensure panel is visible (3D view hides it)
		# Hide the ToolboxWrapper (contains VB6 header + toolbox content)
		var wrapper = toolbox_panel.get_node_or_null("ToolboxWrapper")
		if wrapper:
			wrapper.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		_set_code_context_rail_in_toolbox(toolbox_panel, true)

	# Restore the right panel (Project Explorer + Properties). The plugin
	# view hides it to give plugins the full width, and the old code-view
	# switcher forgot to turn it back on — which made it look like the
	# right panel had vanished after returning from Working Nodes.
	var right_panel_code = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_code:
		right_panel_code.visible = true

	# Swap bottom panel: hide Properties, show FileSystem browser
	if is_instance_valid(_properties_inspector):
		_properties_inspector.visible = false
	if is_instance_valid(_vg_file_browser):
		_vg_file_browser.visible = true
		_vg_file_browser.refresh()

	# Update status bar
	if is_instance_valid(_status_bar):
		var path = _embedded_code_editor.get_file_path() if is_instance_valid(_embedded_code_editor) else ""
		_status_bar.text = "  Code: " + path.get_file()

	_set_form_designer_widgets_visible(false)

	print("VisualGasic: Switched to Code View")

## Open the Working Nodes editor for a sibling .wnodes file. Wired to the
## code editor's edit_in_working_nodes_requested signal. Routes through
## VGPluginRegistry so the registered .wnodes provider does the actual open.
func _open_working_nodes_for_path(wnodes_path: String) -> void:
	if wnodes_path.is_empty() or not FileAccess.file_exists(wnodes_path):
		return
	var registry = VGPluginRegistry.get_instance()
	if registry and registry.has_method("open_asset"):
		registry.open_asset(wnodes_path)
	else:
		push_warning("VGPluginRegistry unavailable; cannot open " + wnodes_path)

## Switch the center panel from code editor or 3D editor back to form canvas.
func _show_form_view() -> void:
	if not _showing_code_view and not _showing_3d_view and not _showing_2d_view and not _showing_sprite_view and not _showing_vector_view and not _showing_grid_view and not _showing_plugin_view:
		return
	if not is_instance_valid(_ide_layout):
		_showing_code_view = false
		_showing_3d_view = false
		_showing_2d_view = false
		_showing_sprite_view = false
		_showing_vector_view = false
		_showing_grid_view = false
		_showing_plugin_view = false
		return

	# Save any unsaved code first
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
		_embedded_code_editor.save_file()

	_showing_code_view = false
	_showing_3d_view = false
	_showing_2d_view = false
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_plugin_view = false

	# Deactivate any active plugin
	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	# Show the canvas scroll, hide the code editor, 3D editor, 2D editor, and sprite editor
	# Re-show CenterStack itself — plugin view hides it so its empty space
	# doesn't claim half of CanvasRightSplit.
	var center_stack_form = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_form:
		center_stack_form.visible = true
	var canvas_scroll = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll:
		canvas_scroll.visible = true
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false

	# Swap left panel: hide Context rail, show Toolbox (wrapper + header)
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel:
		toolbox_panel.visible = true  # Ensure panel is visible (3D view hides it)
		_set_code_context_rail_in_toolbox(toolbox_panel, false)
		# Show the ToolboxWrapper (contains VB6 header + toolbox content)
		var wrapper = toolbox_panel.get_node_or_null("ToolboxWrapper")
		if wrapper:
			wrapper.visible = true
		elif is_instance_valid(toolbox):
			toolbox.visible = true

	# Restore the right panel (Project Explorer + Properties) for Form view.
	var right_panel_form = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_form:
		right_panel_form.visible = true

	# Swap bottom panel: hide FileSystem browser, show Properties
	if is_instance_valid(_vg_file_browser):
		_vg_file_browser.visible = false
	if is_instance_valid(_properties_inspector):
		_properties_inspector.visible = true

	# Update status bar
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Ready"

	_set_form_designer_widgets_visible(true)

	call_deferred("_sync_bottom_panel_mount")

	print("VisualGasic: Switched to Form View")

## True when IDE 2D/3D buttons should open VG's embedded simple editors.
func _use_simple_scene_editors() -> bool:
	if ProjectSettings.has_setting(SETTING_USE_SIMPLE_SCENE_EDITORS):
		return bool(ProjectSettings.get_setting(SETTING_USE_SIMPLE_SCENE_EDITORS, false))
	if ProjectSettings.has_setting(LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS):
		return bool(ProjectSettings.get_setting(LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS, false))
	return false

func _on_vg_project_settings_changed() -> void:
	_refresh_scene_view_button_tooltips()
	call_deferred("_sync_floating_vg_code_editor_from_script_tab")

func _refresh_scene_view_button_tooltips() -> void:
	if not is_instance_valid(_view_2d_btn) or not is_instance_valid(_view_3d_btn):
		return
	if _use_simple_scene_editors():
		_view_2d_btn.tooltip_text = (
			"Simple 2D Scene Editor (VG) — experimental embedded viewport. "
			+ "Disable in Project Settings → Vg → Scene Editors → Simple 2d 3d."
		)
		_view_3d_btn.tooltip_text = (
			"Simple 3D Scene Editor (VG) — experimental embedded viewport. "
			+ "Disable in Project Settings → Vg → Scene Editors → Simple 2d 3d."
		)
	else:
		_view_2d_btn.tooltip_text = "Godot 2D Editor — edit scenes with Godot's native 2D viewport"
		_view_3d_btn.tooltip_text = "Godot 3D Editor — edit scenes with Godot's native 3D viewport"

## Route 2D toolbar button to Godot native or VG simple editor (project setting).
func _show_2d_view() -> void:
	if _use_simple_scene_editors():
		_show_vg_2d_view()
	else:
		_show_godot_2d_view()

## Route 3D toolbar button to Godot native or VG simple editor (project setting).
func _show_3d_view() -> void:
	if _use_simple_scene_editors():
		_show_vg_3d_view()
	else:
		_show_godot_3d_view()

func _reset_vg_canvas_view_flags() -> void:
	if _showing_plugin_view and _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()
	_showing_code_view = false
	_showing_2d_view = false
	_showing_3d_view = false
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_plugin_view = false

func _hide_vg_embedded_scene_editors() -> void:
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false

func _resolve_scene_path_for_godot_editor() -> String:
	var edited = EditorInterface.get_edited_scene_root()
	if edited and not edited.scene_file_path.is_empty():
		return edited.scene_file_path
	if is_instance_valid(_vg_2d_editor) and _vg_2d_editor.has_method("get_scene_path"):
		var p2d: String = _vg_2d_editor.get_scene_path()
		if not p2d.is_empty():
			return p2d
	if is_instance_valid(_vg_3d_editor) and _vg_3d_editor.has_method("get_scene_path"):
		var p3d: String = _vg_3d_editor.get_scene_path()
		if not p3d.is_empty():
			return p3d
	return _find_first_scene_in_project()

## Switch to Godot's native 2D editor (default for IDE 2D button).
func _show_godot_2d_view() -> void:
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
		_embedded_code_editor.save_file()
	_reset_vg_canvas_view_flags()
	_hide_vg_embedded_scene_editors()
	_show_godot_panels()
	var scene_path := _resolve_scene_path_for_godot_editor()
	if not scene_path.is_empty():
		EditorInterface.open_scene_from_path(scene_path)
	EditorInterface.set_main_screen_editor("2D")
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Godot 2D Editor"
	print("VisualGasic: Switched to Godot 2D Editor")

## Switch to Godot's native 3D editor (default for IDE 3D button).
func _show_godot_3d_view() -> void:
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
		_embedded_code_editor.save_file()
	_reset_vg_canvas_view_flags()
	_hide_vg_embedded_scene_editors()
	_show_godot_panels()
	var scene_path := _resolve_scene_path_for_godot_editor()
	if not scene_path.is_empty():
		EditorInterface.open_scene_from_path(scene_path)
	EditorInterface.set_main_screen_editor("3D")
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Godot 3D Editor"
	print("VisualGasic: Switched to Godot 3D Editor")

## Switch the center panel to the embedded 3D Scene Editor (simple mode only).
func _show_vg_3d_view() -> void:
	# If already in 3D view, still try auto-load in case the scene
	# failed to load on the first attempt, then return.
	if _showing_3d_view:
		var rp3 = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
		if rp3:
			rp3.visible = true
		_auto_load_3d_scene()
		return

	# If we're in code view, save first
	if _showing_code_view:
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()
		_showing_code_view = false

	_showing_3d_view = true
	_showing_2d_view = false
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_plugin_view = false

	# Deactivate any active plugin
	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	# Hide the canvas scroll, code editor, 2D editor, and sprite editor — show the 3D editor
	# Re-show CenterStack itself (plugin view hides it).
	var center_stack_3d = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_3d:
		center_stack_3d.visible = true
	var canvas_scroll = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll:
		canvas_scroll.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = true
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false

	# Swap left panel: hide Toolbox and Context rail — the 3D editor has its own toolbox
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel:
		var wrapper = toolbox_panel.get_node_or_null("ToolboxWrapper")
		if wrapper:
			wrapper.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		if is_instance_valid(_embedded_code_editor):
			_set_code_context_rail_in_toolbox(toolbox_panel, false)
		# Hide the entire left panel since the 3D editor has its own left panel
		toolbox_panel.visible = false

	# Keep the right panel (Project Explorer + Properties) visible in 3D view.
	var right_panel_3d = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_3d:
		right_panel_3d.visible = true

	# Auto-load the project scene if the 3D editor has nothing loaded yet
	_auto_load_3d_scene()

	# Update status bar
	if is_instance_valid(_status_bar):
		_status_bar.text = "  3D Scene Editor"

	print("VisualGasic: Switched to 3D View")
	_set_form_designer_widgets_visible(false)

## Try to auto-load the main .tscn into the 3D editor if nothing is loaded yet.
func _auto_load_3d_scene() -> void:
	print("[VG-AUTOLOAD-3D] _auto_load_3d_scene called")
	if is_instance_valid(_vg_3d_editor) and _vg_3d_editor.get_scene_path().is_empty():
		var scene_path := _find_first_scene_in_project()
		print("[VG-AUTOLOAD-3D]   scene_path: '", scene_path, "'")
		if not scene_path.is_empty():
			print("[VG-AUTOLOAD-3D]   Calling _vg_3d_editor.load_scene(...)")
			_vg_3d_editor.load_scene(scene_path)
	else:
		print("[VG-AUTOLOAD-3D]   Skipped: editor invalid or scene already loaded")

## Switch the center panel to the embedded 2D Scene Editor (simple mode only).
func _show_vg_2d_view() -> void:
	print("[VG-SHOW2D] _show_vg_2d_view called. _showing_2d_view=", _showing_2d_view)
	# If already in 2D view, still try auto-load in case the scene
	# failed to load on the first attempt, then return.
	if _showing_2d_view:
		print("[VG-SHOW2D]   Already showing — calling _auto_load_2d_scene")
		var rp2 = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
		if rp2:
			rp2.visible = true
		_auto_load_2d_scene()
		return

	# If we're in code view, save first
	if _showing_code_view:
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()
		_showing_code_view = false

	_showing_2d_view = true
	_showing_3d_view = false
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_plugin_view = false

	# Deactivate any active plugin
	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	# Hide the canvas scroll, code editor, 3D editor, and sprite editor — show the 2D editor
	# Re-show CenterStack itself (plugin view hides it; without this the 2D
	# viewport stays invisible after AGCK → 2D and the right panels stretch
	# into the empty half of CanvasRightSplit).
	var center_stack_2d = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_2d:
		center_stack_2d.visible = true
	var canvas_scroll = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll:
		canvas_scroll.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = true
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false

	# Swap left panel: hide Toolbox and Context rail — the 2D editor has its own toolbox
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel:
		var wrapper = toolbox_panel.get_node_or_null("ToolboxWrapper")
		if wrapper:
			wrapper.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		if is_instance_valid(_embedded_code_editor):
			_set_code_context_rail_in_toolbox(toolbox_panel, false)
		# Hide the entire left panel since the 2D editor has its own left panel
		toolbox_panel.visible = false

	# Keep the right panel (Project Explorer + Properties) visible in 2D view.
	var right_panel_2d = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_2d:
		right_panel_2d.visible = true

	# Swap bottom panel: hide FileSystem, show Properties so clicking a node
	# in the 2D viewport updates the inspector live.
	if is_instance_valid(_vg_file_browser):
		_vg_file_browser.visible = false
	if is_instance_valid(_properties_inspector):
		_properties_inspector.visible = true

	# Auto-load the project scene if the 2D editor has nothing loaded yet
	call_deferred("_auto_load_2d_scene")

	# Update status bar
	if is_instance_valid(_status_bar):
		_status_bar.text = "  2D Scene Editor"

	print("VisualGasic: Switched to 2D View")
	_set_form_designer_widgets_visible(false)

## Try to auto-load the main .tscn into the 2D editor if nothing is loaded yet.
func _auto_load_2d_scene() -> void:
	print("[VG-AUTOLOAD-2D] _auto_load_2d_scene called")
	print("[VG-AUTOLOAD-2D]   _vg_2d_editor valid: ", is_instance_valid(_vg_2d_editor))
	if is_instance_valid(_vg_2d_editor):
		print("[VG-AUTOLOAD-2D]   get_scene_path(): '", _vg_2d_editor.get_scene_path(), "'")
	if is_instance_valid(_vg_2d_editor) and _vg_2d_editor.get_scene_path().is_empty():
		var scene_path := _find_first_scene_in_project()
		print("[VG-AUTOLOAD-2D]   _find_first_scene_in_project returned: '", scene_path, "'")
		if not scene_path.is_empty():
			print("[VG-AUTOLOAD-2D]   file_exists: ", FileAccess.file_exists(scene_path))
			print("[VG-AUTOLOAD-2D]   Calling _vg_2d_editor.load_scene(...)")
			_vg_2d_editor.load_scene(scene_path)
			print("[VG-AUTOLOAD-2D]   After load_scene, get_scene_path(): '", _vg_2d_editor.get_scene_path(), "'")
		else:
			print("[VG-AUTOLOAD-2D]   No scene found in project!")
	else:
		print("[VG-AUTOLOAD-2D]   Skipped: editor invalid or scene already loaded")

## Switch the center panel to the embedded Sprite Editor (pixel art).
func _show_sprite_view() -> void:
	if not _legacy_vg_ide_shell_is_active():
		_show_floating_sprite_editor()
		return
	_restore_sprite_editor_mount()
	if _showing_sprite_view:
		var rps = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
		if rps:
			rps.visible = true
		return

	# If we're in code view, save first
	if _showing_code_view:
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()
		_showing_code_view = false

	_showing_sprite_view = true
	_showing_vector_view = false
	_showing_grid_view = false
	_showing_3d_view = false
	_showing_2d_view = false
	_showing_plugin_view = false

	# Deactivate any active plugin
	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	# Hide everything except the sprite editor
	# Re-show CenterStack itself (plugin view hides it).
	var center_stack_sp = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_sp:
		center_stack_sp.visible = true
	var canvas_scroll = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll:
		canvas_scroll.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = true
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false

	# Hide the left toolbox panel — sprite editor has its own left panel
	var toolbox_panel = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel:
		var wrapper = toolbox_panel.get_node_or_null("ToolboxWrapper")
		if wrapper:
			wrapper.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		if is_instance_valid(_embedded_code_editor):
			_set_code_context_rail_in_toolbox(toolbox_panel, false)
		toolbox_panel.visible = false

	# Keep the right panel (Project Explorer + Properties) visible in Sprite view.
	var right_panel_sprite = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_sprite:
		right_panel_sprite.visible = true

	# Update status bar
	if is_instance_valid(_status_bar):
		_status_bar.text = "  Sprite Editor"

	print("VisualGasic: Switched to Sprite Editor View")
	_set_form_designer_widgets_visible(false)


## Switch the center panel to the Vector Editor.
func _show_vector_view() -> void:
	if _showing_vector_view:
		var rps = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
		if rps:
			rps.visible = true
		return

	if _showing_code_view:
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()
		_showing_code_view = false

	_showing_vector_view = true
	_showing_sprite_view = false
	_showing_grid_view = false
	_showing_3d_view = false
	_showing_2d_view = false
	_showing_plugin_view = false

	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	var center_stack_ve = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_ve:
		center_stack_ve.visible = true
	var canvas_scroll_ve = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll_ve:
		canvas_scroll_ve.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = true
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = false

	var toolbox_panel_ve = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel_ve:
		var wrapper_ve = toolbox_panel_ve.get_node_or_null("ToolboxWrapper")
		if wrapper_ve:
			wrapper_ve.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		if is_instance_valid(_embedded_code_editor):
			_set_code_context_rail_in_toolbox(toolbox_panel_ve, false)
		toolbox_panel_ve.visible = false

	var right_panel_ve = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_ve:
		right_panel_ve.visible = true

	if is_instance_valid(_status_bar):
		_status_bar.text = "  Vector Editor"

	print("VisualGasic: Switched to Vector Editor View")
	_set_form_designer_widgets_visible(false)


## Switch the center panel to the DataFile Grid Editor.
func _show_grid_view() -> void:
	if _showing_grid_view:
		return

	if _showing_code_view:
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.is_dirty():
			_embedded_code_editor.save_file()
		_showing_code_view = false

	_showing_grid_view = true
	_showing_sprite_view = false
	_showing_vector_view = false
	_showing_3d_view = false
	_showing_2d_view = false
	_showing_plugin_view = false

	if _vg_plugin_manager:
		_vg_plugin_manager.deactivate_all()

	var center_stack_ge = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack")
	if center_stack_ge:
		center_stack_ge.visible = true
	var canvas_scroll_ge = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack/CanvasScroll")
	if canvas_scroll_ge:
		canvas_scroll_ge.visible = false
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = false
	if is_instance_valid(_vg_3d_editor):
		_vg_3d_editor.visible = false
	if is_instance_valid(_vg_2d_editor):
		_vg_2d_editor.visible = false
	if is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.visible = false
	if is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.visible = false
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.visible = true

	var toolbox_panel_ge = _ide_layout.get_node_or_null("MainHSplit/ToolboxPanel")
	if toolbox_panel_ge:
		var wrapper_ge = toolbox_panel_ge.get_node_or_null("ToolboxWrapper")
		if wrapper_ge:
			wrapper_ge.visible = false
		elif is_instance_valid(toolbox):
			toolbox.visible = false
		if is_instance_valid(_embedded_code_editor):
			_set_code_context_rail_in_toolbox(toolbox_panel_ge, false)
		toolbox_panel_ge.visible = false

	var right_panel_ge = _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/RightPanelSplit")
	if right_panel_ge:
		right_panel_ge.visible = true

	if is_instance_valid(_status_bar):
		_status_bar.text = "  Grid Editor"

	print("VisualGasic: Switched to Grid Editor View")
	_set_form_designer_widgets_visible(false)

## Toggle between code view and form view (VB6 F7 behavior).
func _toggle_code_form_view() -> void:
	if _showing_code_view or _showing_3d_view or _showing_2d_view or _showing_sprite_view or _showing_grid_view or _showing_plugin_view:
		_show_form_view()
	else:
		# If no file loaded yet, try to derive from current form
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.get_file_path().is_empty():
			var form_path = ""
			if _form_designer:
				form_path = _form_designer.get_form_path()
			if form_path.is_empty():
				var scene_root = EditorInterface.get_edited_scene_root()
				if scene_root and not scene_root.scene_file_path.is_empty():
					form_path = scene_root.scene_file_path
			if not form_path.is_empty():
				var vg_path = form_path.get_basename() + ".vg"
				_embedded_code_editor.load_file(vg_path)
				_feed_control_names_to_editor()
			else:
				# Formless fallback: check Project Explorer or scan project
				var pe_vg := _get_selected_module_from_project_explorer()
				if not pe_vg.is_empty():
					_embedded_code_editor.load_file(pe_vg)
					_embedded_code_editor.set_control_names([])
				else:
					var first_vg := _find_first_vg_in_project()
					if not first_vg.is_empty():
						_embedded_code_editor.load_file(first_vg)
						_embedded_code_editor.set_control_names([])
		_show_code_view()

## Opens the code view for the current form (View → Code menu or F7).
## Now also supports formless projects — if no form is loaded, the editor
## falls back to: (a) the file already in the embedded editor, (b) the
## module selected in the Project Explorer, or (c) the first .vg it finds.
func _on_view_code() -> void:
	if is_instance_valid(_embedded_code_editor):
		# Try to derive .vg path from form
		var form_path = ""
		if _form_designer:
			form_path = _form_designer.get_form_path()
		if form_path.is_empty():
			var scene_root = EditorInterface.get_edited_scene_root()
			if scene_root and not scene_root.scene_file_path.is_empty():
				form_path = scene_root.scene_file_path
		if not form_path.is_empty():
			var vg_path = form_path.get_basename() + ".vg"
			if _embedded_code_editor.get_file_path() != vg_path:
				if _embedded_code_editor.is_dirty():
					_embedded_code_editor.save_file()
				_embedded_code_editor.load_file(vg_path)
				_feed_control_names_to_editor()
			_show_code_view()
		else:
			# --- Formless fallback ---
			# (a) If the embedded editor already has a file loaded, just show it
			if not _embedded_code_editor.get_file_path().is_empty():
				_show_code_view()
				return
			# (b) Check if the Project Explorer has a module selected
			var pe_vg := _get_selected_module_from_project_explorer()
			if not pe_vg.is_empty():
				open_module_in_embedded_editor(pe_vg)
				return
			# (c) Scan project for the first standalone .vg file
			var first_vg := _find_first_vg_in_project()
			if not first_vg.is_empty():
				open_module_in_embedded_editor(first_vg)
				return
			# (d) Empty project — scaffold a starter Module1.vg so View Code
			# never silently no-ops on a fresh project.
			var starter := _scaffold_starter_module()
			if not starter.is_empty():
				open_module_in_embedded_editor(starter)
				return
			push_warning("VisualGasic: No form or module found — cannot open code view")
	else:
		# Fallback: switch to Godot Script editor
		EditorInterface.set_main_screen_editor("Script")

## Opens the form view (View → Object menu or Shift+F7).
func _on_view_object() -> void:
	_show_form_view()

## Toggles the "Show Indexes" overlay on the form designer canvas.
func _on_show_indexes_toggled(pressed: bool) -> void:
	if _form_designer and _form_designer.has_method("set_show_indexes"):
		_form_designer.set_show_indexes(pressed)

# =============================================================================
# FORMLESS PROJECT HELPERS
# =============================================================================

## Returns the .vg path of the currently selected module in the Project Explorer,
## or "" if nothing suitable is selected.
func _get_selected_module_from_project_explorer() -> String:
	if not is_instance_valid(_project_explorer):
		return ""
	var sel = _project_explorer.tree.get_selected()
	if not sel:
		return ""
	var meta = sel.get_metadata(0)
	if meta is Dictionary:
		var t = meta.get("type", "")
		var p = meta.get("path", "")
		if t in ["module", "form"] and p.ends_with(".vg"):
			return p
	return ""

## Recursively scans res:// for the first .vg file (prefers standalone modules
## over form scripts).  Used as a last-resort fallback.
func _find_first_vg_in_project() -> String:
	var modules: Array[String] = []
	var forms: Array[String] = []
	_collect_vg_files("res://", modules, forms)
	if modules.size() > 0:
		return modules[0]
	if forms.size() > 0:
		return forms[0]
	return ""

## Helper: collect all .vg paths under a directory tree.
func _collect_vg_files(path: String, modules: Array[String], forms: Array[String]) -> void:
	var dir = DirAccess.open(path)
	if not dir:
		return
	dir.list_dir_begin()
	var file_name = dir.get_next()
	while file_name != "":
		var full_path = path.path_join(file_name)
		if dir.current_is_dir():
			if not file_name.begins_with(".") and file_name != "addons" and file_name != ".godot":
				_collect_vg_files(full_path, modules, forms)
		elif file_name.ends_with(".vg"):
			# A standalone module has no companion .tscn
			var scene_path = full_path.get_basename() + ".tscn"
			if FileAccess.file_exists(scene_path):
				forms.append(full_path)
			else:
				modules.append(full_path)
		file_name = dir.get_next()
	dir.list_dir_end()

## Returns the set of lowercased filenames present in `dir_path` (a res://
## or absolute path). Used for case-insensitive collision checks on
## case-sensitive filesystems (Linux), where FileAccess.file_exists() will
## happily report `Module1.vg` as missing when only `module1.vg` is on disk.
func _list_dir_names_lowercased(dir_path: String) -> Dictionary:
	var out: Dictionary = {}
	var dir := DirAccess.open(dir_path)
	if dir == null:
		return out
	dir.list_dir_begin()
	var entry := dir.get_next()
	while entry != "":
		if entry != "." and entry != "..":
			out[entry.to_lower()] = true
		entry = dir.get_next()
	dir.list_dir_end()
	return out

## Create a starter `Module1.vg` at res:// when the user clicks View Code on
## a fresh project that has no modules or forms yet. Returns the new path
## (or "" on failure).
func _scaffold_starter_module() -> String:
	var base := "res://"
	var existing := _list_dir_names_lowercased(base)
	# If a Module1.vg (any casing) already exists, just return it instead
	# of creating a Module2.vg duplicate. This avoids the situation where a
	# form-script stub `module1.vg` is created early in startup and then a
	# second `Module1.vg` starter gets scaffolded right next to it.
	if existing.has("module1.vg"):
		# Find the actual on-disk casing so we open the real file.
		var dir := DirAccess.open(base)
		if dir != null:
			dir.list_dir_begin()
			var entry := dir.get_next()
			while entry != "":
				if entry.to_lower() == "module1.vg":
					dir.list_dir_end()
					return base + entry
				entry = dir.get_next()
			dir.list_dir_end()
	var name := "Module1"
	var i := 1
	while existing.has((name + ".vg").to_lower()):
		i += 1
		name = "Module" + str(i)
	var path := base + name + ".vg"
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		push_warning("VisualGasic: cannot create starter module at " + path)
		return ""
	# Include Sub _Ready() so pressing F5 actually runs the code.
	# The VG runtime calls _Ready() automatically (like Godot's _ready).
	# Without it, Sub Main() is never invoked when the scene starts.
	var code := "' " + name + ".vg \u2014 VisualGasic module\n"
	code += "' Type your code here.\n\n"
	code += "Sub _Ready()\n\tMain()\nEnd Sub\n\n"
	code += "Sub Main()\n\tPrint(\"Hello from \" & \"" + name + "\")\nEnd Sub\n"
	f.store_string(code)
	f.close()

	# Create a matching launcher scene (Node2D root + this script) and register
	# it as run/main_scene so F5 / the Run button works immediately.
	# Uses Node2D (not Node) so users can add 2D objects in the editor.
	var tscn_path := base + name + ".tscn"
	if not FileAccess.file_exists(tscn_path):
		var vg_res_path := "res://" + name + ".vg"
		var tscn_text := "[gd_scene load_steps=2 format=3]\n\n"
		tscn_text += "[ext_resource type=\"Script\" path=\"" + vg_res_path + "\" id=\"1\"]\n\n"
		tscn_text += "[node name=\"App\" type=\"Node2D\"]\n"
		tscn_text += "script = ExtResource(\"1\")\n"
		var tf := FileAccess.open(tscn_path, FileAccess.WRITE)
		if tf != null:
			tf.store_string(tscn_text)
			tf.close()
			print("VisualGasic: Created launcher scene: ", tscn_path)

	# Set as main scene if none configured yet.
	if ProjectSettings.get_setting("application/run/main_scene", "") == "":
		ProjectSettings.set_setting("application/run/main_scene", tscn_path)
		ProjectSettings.save()
		print("VisualGasic: Set run/main_scene = ", tscn_path)

	# Refresh the editor's filesystem dock so the new file appears.
	# IMPORTANT: defer the scan().  When _scaffold_starter_module is called
	# from inside _auto_open_formless_module (itself a call_deferred
	# callback), invoking fs.scan() synchronously kicks off the editor's
	# progress-dialog system *while the message queue is being flushed* —
	# Godot 4.6 then logs "Do not use progress dialog (task) while flushing
	# the message queue or using call_deferred()!" and the cascading
	# plugin/editor reloads have crashed the editor with SIGSEGV in deep
	# recursion.  Deferring the scan to the next idle frame lets the
	# current message flush complete first.
	var fs := EditorInterface.get_resource_filesystem()
	if fs != null:
		fs.call_deferred("scan")
	return path


## Called on deferred when the Form Designer opens.
## If no form is loaded in the C++ form designer, automatically find and open
## the first form in the project.  For formless projects (no .vg with
## Form_Load), open the first .vg module in the embedded code editor.
func _auto_open_formless_module() -> void:
	# Check whether the C++ form designer already has a form loaded
	if is_instance_valid(_form_designer) and not _form_designer.get_form_path().is_empty():
		return  # A form is already loaded — nothing to do

	# ── First-run welcome / project-type picker (optional) ───────────────
	# Empty new projects default to code-first without a modal. The wizard
	# remains available via Project → Project Setup Wizard… and can auto-show
	# when vg/auto_show_project_wizard is true (Project Settings).
	var first_run_completed := false
	if ProjectSettings.has_setting("vg/first_run_completed"):
		first_run_completed = bool(ProjectSettings.get_setting("vg/first_run_completed", false))
	if not first_run_completed and _project_is_empty_for_first_run():
		_show_code_view()
		var auto_wizard := true
		if ProjectSettings.has_setting("vg/auto_show_project_wizard"):
			auto_wizard = bool(ProjectSettings.get_setting("vg/auto_show_project_wizard", true))
		if auto_wizard:
			_show_first_run_dialog()
			return  # Dialog re-invokes us after the choice is applied.
		_finish_first_run_fallback()
		return

	# ── Default-mode decision ─────────────────────────────────────────────
	# "code" → open a .vg module first (form detection only runs as fallback)
	# "forms" → legacy behaviour: prefer form scenes, fall back to modules
	# Auto-detect: a project with ANY .frm/.vgform forms is treated as "forms"
	# even when no explicit setting is stored. This keeps legacy projects
	# behaving as they always did while new projects created by the
	# bootstrap installer (which sets default_mode="code") land in the
	# code editor on first open.
	var default_mode: String = ProjectSettings.get_setting("vg/default_mode", "") if ProjectSettings.has_setting("vg/default_mode") else ""
	if default_mode.is_empty():
		default_mode = "forms" if _project_has_any_forms() else "code"

	# If the user has disabled the Form Designer pseudo-plugin, force
	# code-first regardless of default_mode / form presence — otherwise
	# the IDE ignores the opt-out and still auto-opens a form on launch.
	var form_designer_enabled := true
	if ProjectSettings.has_setting("vg/form_designer_enabled"):
		form_designer_enabled = bool(ProjectSettings.get_setting("vg/form_designer_enabled", true))
	if not form_designer_enabled:
		default_mode = "code"

	if default_mode == "code":
		# Code-first: open a module straight away, skip form auto-open.
		if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.get_file_path().is_empty():
			var first_vg := _find_first_vg_in_project()
			if first_vg.is_empty():
				# Brand-new code-mode project with no module yet — scaffold a
				# Module1.vg starter so the user lands in the code editor
				# instead of the empty form canvas.
				first_vg = _scaffold_starter_module()
			if not first_vg.is_empty():
				print("VisualGasic: default_mode=code — auto-opening module: ", first_vg)
				open_module_in_embedded_editor(first_vg)
				return
		# Still nothing → at least flip the visual state to code view so the
		# Form Designer canvas isn't shown by default.
		_show_code_view()
		return

	# Try to find and auto-open the first form in the project
	if not form_designer_enabled:
		# User has opted out of the Form Designer — never auto-open a form.
		# Fall through to .vg module detection below.
		pass
	else:
		var first_form := _find_first_form_scene_in_project()
		if not first_form.is_empty():
			print("VisualGasic: Auto-opening first form: ", first_form)
			call_deferred("open_form_in_designer", first_form)
			return
		# Brand-new forms-mode project: no .tscn on disk yet, but the C++
		# designer already has a blank Form1 in memory from new_form("Form1").
		# Save it now so (a) the user sees their form persisted and (b) the
		# project has a run/main_scene set — without this pressing F5 shows
		# "Can't run project: no main scene defined."
		if is_instance_valid(_form_designer) and _form_designer.get_form_path().is_empty():
			print("VisualGasic: New forms project — scaffolding Form1.tscn as main scene")
			call_deferred("_do_save_form")
			return

	# No forms → try to find a standalone .vg module for formless projects
	if is_instance_valid(_embedded_code_editor) and _embedded_code_editor.get_file_path().is_empty():
		var first_vg := _find_first_vg_in_project()
		if not first_vg.is_empty():
			print("VisualGasic: No form detected — auto-opening module: ", first_vg)
			open_module_in_embedded_editor(first_vg)


## Quick scan: does the project contain any .frm/.vgform files, or a .vg
## file paired with a .tscn containing form content? Used only to pick a
## sensible default_mode when the user hasn't set one.
func _project_has_any_forms() -> bool:
	return not _find_first_form_scene_in_project().is_empty()


## True when the project contains nothing the IDE could open: no .vg modules
## and no forms. Used to gate the first-run welcome dialog so it never
## appears on existing projects.
func _project_is_empty_for_first_run() -> bool:
	if not _find_first_vg_in_project().is_empty():
		return false
	if not _find_first_form_scene_in_project().is_empty():
		return false
	return true


## Show the optional project-type wizard (Project → Project Setup Wizard…).
## The user's choice is applied to ProjectSettings and we re-invoke
## `_auto_open_formless_module` when launched from the first-run path.
func _show_first_run_dialog() -> void:
	var dlg_script := load("res://addons/visual_gasic/vg_first_run_dialog.gd")
	if dlg_script == null:
		# Script missing → silently skip; legacy auto-open logic still runs.
		_finish_first_run_fallback()
		return
	var dlg = dlg_script.new()
	dlg.project_type_chosen.connect(_on_first_run_type_chosen)
	EditorInterface.get_base_control().add_child(dlg)
	dlg.popup_centered(Vector2i(600, 340))
	dlg.size = Vector2i(600, 340)
	call_deferred("_force_first_run_dialog_size", dlg, Vector2i(600, 340))


func _force_first_run_dialog_size(dlg: Window, sz: Vector2i) -> void:
	if not is_instance_valid(dlg):
		return
	dlg.size = sz
	var base := EditorInterface.get_base_control()
	var host_size := Vector2i(base.size) if base != null else Vector2i(get_viewport().get_visible_rect().size)
	dlg.position = (host_size - sz) / 2


func _on_first_run_type_chosen(kind: String, plugins_to_enable: Array = [], plugins_to_disable: Array = []) -> void:
	var dlg_script := load("res://addons/visual_gasic/vg_first_run_dialog.gd")
	if dlg_script and dlg_script.has_method("apply_choice"):
		dlg_script.apply_choice(kind, plugins_to_enable, plugins_to_disable)
	# Live-activate each requested plugin via the plugin manager so the
	# toolbar buttons appear immediately without an editor restart.
	for pid in plugins_to_enable:
		if _vg_plugin_manager and _vg_plugin_manager.has_method("set_plugin_enabled"):
			_vg_plugin_manager.set_plugin_enabled(pid, true)
	# Live-deactivate unchecked plugins.
	for pid in plugins_to_disable:
		if _vg_plugin_manager and _vg_plugin_manager.has_method("set_plugin_enabled"):
			_vg_plugin_manager.set_plugin_enabled(pid, false)
	# Defer so the dialog's own queue_free finishes before we run the
	# normal startup path (which may itself open editors / create windows).
	call_deferred("_auto_open_formless_module")


func _finish_first_run_fallback() -> void:
	# Called when the picker can't be loaded for any reason. Mark first run
	# done with sane defaults so the IDE keeps moving.
	ProjectSettings.set_setting("vg/default_mode", "code")
	ProjectSettings.set_setting("vg/first_run_completed", true)
	ProjectSettings.save()
	call_deferred("_auto_open_formless_module")


## Register a project setting with hint info and a default value. No-op if
## already registered (preserves the user's saved value across editor runs).
func _register_project_setting(path: String, default, type: int, hint: int = PROPERTY_HINT_NONE, hint_string: String = "") -> void:
	if not ProjectSettings.has_setting(path):
		ProjectSettings.set_setting(path, default)
	ProjectSettings.set_initial_value(path, default)
	ProjectSettings.add_property_info({
		"name": path,
		"type": type,
		"hint": hint,
		"hint_string": hint_string,
	})

## Register IDE scene-editor mode (Godot native vs VG simple SubViewport editors).
func _ensure_scene_editor_project_settings() -> void:
	if ProjectSettings.has_setting(LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS) \
			and not ProjectSettings.has_setting(SETTING_USE_SIMPLE_SCENE_EDITORS):
		ProjectSettings.set_setting(
			SETTING_USE_SIMPLE_SCENE_EDITORS,
			ProjectSettings.get_setting(LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS)
		)
	if ProjectSettings.has_setting(LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS):
		ProjectSettings.set_setting(LEGACY_SETTING_USE_SIMPLE_SCENE_EDITORS, null)
	_register_project_setting(SETTING_USE_SIMPLE_SCENE_EDITORS, false, TYPE_BOOL)

func _ensure_vg_editor_project_settings() -> void:
	# When true, VG Tools / menu can show the script-tab float; never auto-opens on editor launch.
	_register_project_setting(SETTING_FLOATING_VG_CODE_EDITOR, false, TYPE_BOOL)
	_register_project_setting(SETTING_FLOAT_EXTENDED_BOUNDS, true, TYPE_BOOL)
	if not ProjectSettings.has_setting("vg/editor/context_rail_enabled"):
		_register_project_setting("vg/editor/context_rail_enabled", true, TYPE_BOOL)
	if not ProjectSettings.has_setting("vg/editor/context_rail_width"):
		_register_project_setting("vg/editor/context_rail_width", 260, TYPE_INT, PROPERTY_HINT_RANGE, "160,480")
	# *Sprite / *Vector Data fold policy in the VG Code Editor.
	_register_project_setting(
		"vg/editor/sprite_data_fold",
		"on_change",
		TYPE_STRING,
		PROPERTY_HINT_ENUM,
		"on_change,on_open,never"
	)


func _register_narcea_live_project_settings() -> void:
	_register_project_setting("vg/narcea/live_debug_capture", false, TYPE_BOOL)
	_register_project_setting("vg/narcea/live_debug_capture_max_frames", 32, TYPE_INT, PROPERTY_HINT_RANGE, "4,128")
	_register_project_setting("vg/narcea/live_debug_capture_max_png_width", 960, TYPE_INT, PROPERTY_HINT_RANGE, "320,1920")
	_register_project_setting("vg/narcea/live_debug_capture_while_running", false, TYPE_BOOL)
	_register_project_setting("vg/narcea/live_debug_capture_ui_tree", true, TYPE_BOOL)
	_register_project_setting("vg/narcea/live_debug_capture_consent", false, TYPE_BOOL)
	_register_project_setting("vg/narcea/live_debug_capture_audio", false, TYPE_BOOL)
	_register_project_setting("vg/narcea/live_debug_capture_audio_ms", 250, TYPE_INT, PROPERTY_HINT_RANGE, "50,500")
	_register_project_setting("vg/narcea/live_debug_capture_drive_mode", false, TYPE_BOOL)


func _register_evidence_project_settings() -> void:
	_register_project_setting("vg/evidence/runtime_ring", false, TYPE_BOOL)
	_register_project_setting("vg/evidence/runtime_ring_capacity", 512, TYPE_INT, PROPERTY_HINT_RANGE, "64,4096")
	_register_project_setting("vg/evidence/watch", PackedStringArray(), TYPE_PACKED_STRING_ARRAY)

## Document Python bridge Tier B toggle (registered in C++; add_property_info here for editor UI).
func _register_python_project_settings() -> void:
	const KEY := "vg/python/embedded_enabled"
	if not ProjectSettings.has_setting(KEY):
		ProjectSettings.set_setting(KEY, false)
	ProjectSettings.set_initial_value(KEY, false)
	ProjectSettings.add_property_info({
		"name": KEY,
		"type": TYPE_BOOL,
		"hint": PROPERTY_HINT_NONE,
		"hint_string": "",
	})

## Register an editor setting in EditorSettings with hint info and a default
## value. No-op if already registered, preserving the user's saved value.
func _register_editor_setting(es: EditorSettings, path: String, default, type: int, hint: int = PROPERTY_HINT_NONE, hint_string: String = "") -> void:
	if not es.has_setting(path):
		es.set_setting(path, default)
	es.set_initial_value(path, default, false)
	es.add_property_info({
		"name": path,
		"type": type,
		"hint": hint,
		"hint_string": hint_string,
	})


## Scan the project for the first .vg file that has form content with a
## matching .tscn scene.  Returns the .tscn path, or "" if none found.
func _find_first_form_scene_in_project() -> String:
	return _scan_for_first_form("res://")

func _scan_for_first_form(path: String) -> String:
	var dir = DirAccess.open(path)
	if not dir:
		return ""
	dir.list_dir_begin()
	var file_name = dir.get_next()
	# Collect subdirs to scan after files (prefer root-level forms)
	var subdirs: PackedStringArray = []
	while file_name != "":
		var full_path = path.path_join(file_name)
		if dir.current_is_dir():
			if not file_name.begins_with(".") and file_name != "addons" and file_name != ".godot":
				subdirs.append(full_path)
		elif file_name.ends_with(".vg"):
			var tscn_path = full_path.get_basename() + ".tscn"
			if FileAccess.file_exists(tscn_path):
				# Check for form content (Sub Form_Load, etc.)
				var f = FileAccess.open(full_path, FileAccess.READ)
				if f:
					var content = f.get_as_text()
					f.close()
					if content.find("Sub Form_Load") != -1 or content.find("Sub Form_") != -1:
						dir.list_dir_end()
						return tscn_path
		file_name = dir.get_next()
	dir.list_dir_end()
	# Recurse into subdirs
	for subdir in subdirs:
		var result = _scan_for_first_form(subdir)
		if not result.is_empty():
			return result
	return ""

## Find the first .tscn scene file in the project (for auto-loading into 2D/3D editors).
## Prefers the Godot main scene, then scenes paired with .vg files, then any scene.
func _find_first_scene_in_project() -> String:
	# 1) Try the Godot main scene setting
	var main_scene: String = ProjectSettings.get_setting("application/run/main_scene", "")
	if not main_scene.is_empty() and FileAccess.file_exists(main_scene):
		return main_scene
	# 2) Try the currently edited scene in Godot editor
	var scene_root = EditorInterface.get_edited_scene_root()
	if scene_root and not scene_root.scene_file_path.is_empty():
		return scene_root.scene_file_path
	# 3) Scan for any .tscn paired with a .vg, then any .tscn
	return _scan_for_first_tscn("res://")

func _scan_for_first_tscn(path: String) -> String:
	var dir = DirAccess.open(path)
	if not dir:
		return ""
	var paired: String = ""
	var any_scene: String = ""
	var subdirs: PackedStringArray = []
	dir.list_dir_begin()
	var file_name = dir.get_next()
	while file_name != "":
		var full_path = path.path_join(file_name)
		if dir.current_is_dir():
			if not file_name.begins_with(".") and file_name != "addons" and file_name != ".godot":
				subdirs.append(full_path)
		elif file_name.ends_with(".tscn"):
			if any_scene.is_empty():
				any_scene = full_path
			# Prefer scenes with a paired .vg
			var vg_path = full_path.get_basename() + ".vg"
			if paired.is_empty() and FileAccess.file_exists(vg_path):
				paired = full_path
		file_name = dir.get_next()
	dir.list_dir_end()
	if not paired.is_empty():
		return paired
	if not any_scene.is_empty():
		return any_scene
	for subdir in subdirs:
		var result = _scan_for_first_tscn(subdir)
		if not result.is_empty():
			return result
	return ""

## Opens the .vg file in the embedded code editor directly (View Code context menu on control)
func _open_in_embedded_editor_for_control(index: int) -> void:
	if not _form_designer or not is_instance_valid(_embedded_code_editor):
		return
	var info = _form_designer.get_control_info(index)
	var ctrl_name = info.get("name", "")
	var ctrl_type = info.get("type", "")
	if ctrl_name.is_empty():
		return
	var event_suffix = "Click"
	if ctrl_type in ["LineEdit", "TextEdit"]:
		event_suffix = "Change"
	elif ctrl_type in ["HScrollBar", "VScrollBar", "HSlider", "VSlider"]:
		event_suffix = "Change"
	var form_path = _form_designer.get_form_path()
	if form_path.is_empty():
		return
	_form_designer.save_form()
	var vg_path = form_path.get_basename() + ".vg"
	var sub_name = ctrl_name + "_" + event_suffix
	_open_in_embedded_editor(vg_path, sub_name)

## Opens the .vg script and creates/navigates to the given Sub stub.
## Reuses the existing _open_and_inject infrastructure.
## (Legacy fallback — used only when embedded code editor is unavailable)
func _open_or_create_event_handler(vg_path: String, sub_name: String) -> void:
	# Split sub_name into obj + event parts for _open_and_inject
	var parts = sub_name.split("_", true, 1)
	if parts.size() < 2:
		return
	var obj = parts[0]
	var event = parts[1]

	# Create file if missing
	if not FileAccess.file_exists(vg_path):
		var f = FileAccess.open(vg_path, FileAccess.WRITE)
		if f:
			f.store_string("' Visual Gasic Form Script\nOption Explicit\n\n")
			f.close()
		get_editor_interface().get_resource_filesystem().scan()

	_open_and_inject(vg_path, obj, event)

## Called from Project > Tools > Toggle VG IDE Layout menu item.
func _on_toggle_vb6_layout():
	if is_instance_valid(_layout_manager):
		_layout_manager.toggle()
	else:
		push_warning("VisualGasic: Layout manager not available")

func _on_toggle_tweak_overlay() -> void:
	if debugger_plugin and debugger_plugin.has_method("toggle_tweak_overlay"):
		debugger_plugin.toggle_tweak_overlay()
	else:
		push_warning("VisualGasic: Cannot toggle tweak overlay — debugger plugin unavailable or no active session.")

## Save floating bottom-panels window size and position to EditorSettings.
func _floating_panels_allow_extended_bounds() -> bool:
	return bool(ProjectSettings.get_setting(SETTING_FLOAT_EXTENDED_BOUNDS, true))


func _clamp_vg_floating_panel(panel: Control) -> void:
	if not is_instance_valid(panel):
		return
	if _floating_panels_allow_extended_bounds():
		return
	var base := get_editor_interface().get_base_control()
	if base == null:
		return
	var rect := base.get_rect()
	var pos := panel.position
	pos.x = clampf(pos.x, 0.0, maxf(0.0, rect.size.x - 80.0))
	pos.y = clampf(pos.y, 0.0, maxf(0.0, rect.size.y - 40.0))
	panel.position = pos


func _save_vg_bottom_float_geometry() -> void:
	if not is_instance_valid(_vg_bottom_float):
		return
	var es := get_editor_interface().get_editor_settings()
	es.set_setting(ES_PANELS_FLOAT_X, _vg_bottom_float.position.x)
	es.set_setting(ES_PANELS_FLOAT_Y, _vg_bottom_float.position.y)
	es.set_setting(ES_PANELS_FLOAT_W, _vg_bottom_float.size.x)
	es.set_setting(ES_PANELS_FLOAT_H, _vg_bottom_float.size.y)
	_mark_vg_bottom_float_user_customized()


func _mark_vg_bottom_float_user_customized() -> void:
	var es := get_editor_interface().get_editor_settings()
	es.set_setting(ES_PANELS_FLOAT_USER, true)


func _vg_bottom_float_user_customized() -> bool:
	var es := get_editor_interface().get_editor_settings()
	if not es.has_setting(ES_PANELS_FLOAT_USER):
		return false
	return bool(es.get_setting(ES_PANELS_FLOAT_USER))


## Large default for the floating Immediate / Output / debugger tab stack (~90% × ~86% of editor).
func _vg_bottom_float_default_size() -> Vector2:
	var base := get_editor_interface().get_base_control()
	if base == null:
		return Vector2(1280, 720)
	var rect := base.get_rect().size
	var w := clampf(rect.x * 0.90, 640.0, maxf(640.0, rect.x - 32.0))
	var h := clampf(rect.y * 0.86, 320.0, maxf(320.0, rect.y - 56.0))
	return Vector2(w, h)


func _vg_bottom_float_default_position(panel_size: Vector2) -> Vector2:
	var base := get_editor_interface().get_base_control()
	if base == null:
		return Vector2(48, 72)
	var rect := base.get_rect().size
	var x := maxf(16.0, (rect.x - panel_size.x) * 0.5)
	var y := 64.0
	return Vector2(x, y)


func _resolve_vg_bottom_float_size(es: EditorSettings) -> Vector2:
	var default_size := _vg_bottom_float_default_size()
	if not es.has_setting(ES_PANELS_FLOAT_W) or not es.has_setting(ES_PANELS_FLOAT_H):
		return default_size
	var w := float(es.get_setting(ES_PANELS_FLOAT_W))
	var h := float(es.get_setting(ES_PANELS_FLOAT_H))
	if w < 200.0 or h < 150.0:
		return default_size
	if not _vg_bottom_float_user_customized() and w <= 720.0 and h <= 400.0:
		return default_size
	return Vector2(w, h)


## True when bottom tabs belong in the code-editor split (VG IDE Code view).
func _bottom_panel_should_embed() -> bool:
	return is_instance_valid(_ide_layout) and _ide_layout.visible and _showing_code_view


## Reparent bottom tabs between the code-editor split and the Godot IDE float.
func _sync_bottom_panel_mount() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	if not _embedded_code_editor.has_method("get_bottom_panel"):
		return
	_ensure_profiler_bottom_tab()
	_ensure_ai_pair_bottom_tab()
	if _bottom_panel_should_embed():
		_mount_bottom_panel_embedded()
	else:
		_mount_bottom_panel_floating()


func _mount_bottom_panel_embedded() -> void:
	if is_instance_valid(_vg_bottom_float):
		_vg_bottom_float.visible = false
	if _embedded_code_editor.has_method("attach_bottom_panel_to_split"):
		_embedded_code_editor.attach_bottom_panel_to_split()
	var bp: Variant = _embedded_code_editor.get_bottom_panel()
	if bp is Control:
		(bp as Control).visible = true


func _mount_bottom_panel_floating() -> void:
	_ensure_vg_bottom_float_window()
	if not is_instance_valid(_vg_bottom_float):
		return
	var content_area: Control = _vg_bottom_float.get_meta("_content")
	if content_area and _embedded_code_editor.has_method("attach_bottom_panel_to"):
		_embedded_code_editor.attach_bottom_panel_to(content_area)
	var bp: Variant = _embedded_code_editor.get_bottom_panel()
	if bp is Control:
		(bp as Control).visible = true


func _ensure_vg_bottom_float_window() -> void:
	if is_instance_valid(_vg_bottom_float):
		return
	var es := get_editor_interface().get_editor_settings()
	var resolved := _resolve_vg_bottom_float_size(es)
	var saved_w: float = resolved.x
	var saved_h: float = resolved.y
	var saved_x: float = -1.0
	var saved_y: float = -1.0
	if es.has_setting(ES_PANELS_FLOAT_X):
		saved_x = float(es.get_setting(ES_PANELS_FLOAT_X))
	if es.has_setting(ES_PANELS_FLOAT_Y):
		saved_y = float(es.get_setting(ES_PANELS_FLOAT_Y))
	_vg_bottom_float = _create_floating_panel(VG_PANELS_FLOAT_TITLE, Vector2(saved_w, saved_h))
	var content_area: Control = _vg_bottom_float.get_meta("_content")
	if content_area:
		content_area.custom_minimum_size = Vector2(400, 180)
	_vg_bottom_float.visibility_changed.connect(func():
		if is_instance_valid(_vg_bottom_float) and not _vg_bottom_float.visible:
			_save_vg_bottom_float_geometry()
	)
	get_editor_interface().get_base_control().add_child(_vg_bottom_float)
	_vg_bottom_float.visible = false
	if saved_x >= 0.0 and saved_y >= 0.0:
		_vg_bottom_float.position = Vector2(saved_x, saved_y)
	else:
		_vg_bottom_float.position = _vg_bottom_float_default_position(Vector2(saved_w, saved_h))
	_clamp_vg_bottom_float_to_editor()


func _clamp_vg_bottom_float_to_editor() -> void:
	_clamp_vg_floating_panel(_vg_bottom_float)


func _code_float_user_customized() -> bool:
	var es := get_editor_interface().get_editor_settings()
	if not es.has_setting(ES_CODE_FLOAT_USER):
		return false
	return bool(es.get_setting(ES_CODE_FLOAT_USER))


func _mark_vg_code_float_user_customized() -> void:
	var es := get_editor_interface().get_editor_settings()
	es.set_setting(ES_CODE_FLOAT_USER, true)


func _save_vg_code_float_geometry() -> void:
	if not is_instance_valid(_vg_code_editor_float):
		return
	var es := get_editor_interface().get_editor_settings()
	es.set_setting(ES_CODE_FLOAT_X, _vg_code_editor_float.position.x)
	es.set_setting(ES_CODE_FLOAT_Y, _vg_code_editor_float.position.y)
	es.set_setting(ES_CODE_FLOAT_W, _vg_code_editor_float.size.x)
	es.set_setting(ES_CODE_FLOAT_H, _vg_code_editor_float.size.y)
	_mark_vg_code_float_user_customized()


func _active_native_script_code_edit() -> CodeEdit:
	if _current_code_edit and is_instance_valid(_current_code_edit):
		return _current_code_edit
	var script_editor := get_editor_interface().get_script_editor()
	if script_editor == null:
		return null
	var current_editor = script_editor.get_current_editor()
	if current_editor == null:
		return null
	return current_editor.get_base_editor() as CodeEdit


## Right-hand script column (code + nav), excluding the script file list split pane.
func _find_script_editor_code_column(code_edit: CodeEdit) -> Control:
	if code_edit == null or not is_instance_valid(code_edit):
		return null
	var script_editor := get_editor_interface().get_script_editor()
	var best: Control = null
	var node: Node = code_edit
	while node and node != script_editor:
		var parent := node.get_parent()
		if parent is HSplitContainer and node is Control:
			best = node as Control
		node = parent
	if best:
		return best
	# Fallback: expand a few levels so we include VB6 navigator + CodeEdit stack.
	var fallback: Control = code_edit
	for _i in 4:
		var p := fallback.get_parent()
		if p == null or p == script_editor:
			break
		if p is Control:
			fallback = p as Control
	return fallback


func _get_script_code_viewport_global_rect() -> Rect2:
	var script_editor := get_editor_interface().get_script_editor()
	if script_editor == null:
		return Rect2()
	var code_edit := _active_native_script_code_edit()
	if code_edit and is_instance_valid(code_edit) and code_edit.is_visible_in_tree():
		var column := _find_script_editor_code_column(code_edit)
		if column and is_instance_valid(column):
			return column.get_global_rect()
	if script_editor is Control:
		return (script_editor as Control).get_global_rect()
	return Rect2()


func _global_rect_to_base_local(grect: Rect2) -> Rect2:
	var base := get_editor_interface().get_base_control()
	if base == null or grect.size.x < 1.0 or grect.size.y < 1.0:
		return Rect2()
	var inv := base.get_global_transform().affine_inverse()
	var p0: Vector2 = inv * grect.position
	var p1: Vector2 = inv * (grect.position + grect.size)
	return Rect2(p0, p1 - p0)


func _hook_vg_code_float_layout_refresh() -> void:
	if _vg_code_float_layout_hooked:
		return
	var base := get_editor_interface().get_base_control()
	if base == null:
		return
	if not base.resized.is_connected(_on_editor_layout_changed_for_code_float):
		base.resized.connect(_on_editor_layout_changed_for_code_float)
	_vg_code_float_layout_hooked = true


func _on_editor_layout_changed_for_code_float() -> void:
	if _vg_workspace_session_active:
		if not _workspace_user_customized():
			_apply_vg_script_workspace_default_layout()
		return
	if not is_instance_valid(_vg_code_editor_float) or not _vg_code_editor_float.visible:
		return
	if _code_float_user_customized():
		return
	_layout_vg_code_float_over_script()


func _should_use_floating_vg_code_editor() -> bool:
	if not bool(ProjectSettings.get_setting(SETTING_FLOATING_VG_CODE_EDITOR, false)):
		return false
	if is_instance_valid(_ide_layout) and _ide_layout.visible:
		return false
	return true


func _get_ece_ide_mount() -> Control:
	if not is_instance_valid(_ide_layout):
		return null
	return _ide_layout.get_node_or_null("MainHSplit/CanvasRightSplit/CenterStack") as Control


func _reparent_embedded_code_editor_to(parent: Control) -> void:
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(parent):
		return
	if _embedded_code_editor.get_parent() == parent:
		return
	if _embedded_code_editor.get_parent():
		_embedded_code_editor.get_parent().remove_child(_embedded_code_editor)
	parent.add_child(_embedded_code_editor)
	_embedded_code_editor.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_embedded_code_editor.size_flags_vertical = Control.SIZE_EXPAND_FILL


func _restore_embedded_code_editor_to_ide_mount(hide: bool = true) -> void:
	var mount := _get_ece_ide_mount()
	if mount:
		_reparent_embedded_code_editor_to(mount)
	if is_instance_valid(_embedded_code_editor):
		_embedded_code_editor.visible = not hide or _showing_code_view


func _layout_vg_code_float_over_script() -> void:
	if not is_instance_valid(_vg_code_editor_float):
		return
	if _vg_workspace_session_active:
		return
	if _code_float_user_customized():
		var es := get_editor_interface().get_editor_settings()
		if es.has_setting(ES_CODE_FLOAT_X):
			_vg_code_editor_float.position.x = float(es.get_setting(ES_CODE_FLOAT_X))
		if es.has_setting(ES_CODE_FLOAT_Y):
			_vg_code_editor_float.position.y = float(es.get_setting(ES_CODE_FLOAT_Y))
		if es.has_setting(ES_CODE_FLOAT_W):
			var sw := float(es.get_setting(ES_CODE_FLOAT_W))
			if sw >= 320.0:
				_vg_code_editor_float.size.x = sw
		if es.has_setting(ES_CODE_FLOAT_H):
			var sh := float(es.get_setting(ES_CODE_FLOAT_H))
			if sh >= 240.0:
				_vg_code_editor_float.size.y = sh
		return
	var viewport_global := _get_script_code_viewport_global_rect()
	var local := _global_rect_to_base_local(viewport_global)
	if local.size.x < 80.0 or local.size.y < 80.0:
		_vg_code_editor_float.position = Vector2(120, 80)
		return
	# Flush with the native code column (script list stays visible on the left).
	const INSET := 1.0
	_vg_code_editor_float.position = local.position + Vector2(INSET, INSET)
	_vg_code_editor_float.size = Vector2(
		maxf(320.0, local.size.x - INSET * 2.0),
		maxf(240.0, local.size.y - INSET * 2.0)
	)


func _ensure_vg_code_editor_float_window() -> void:
	if is_instance_valid(_vg_code_editor_float):
		return
	var es := get_editor_interface().get_editor_settings()
	var saved_w: float = 900.0
	var saved_h: float = 560.0
	if es.has_setting(ES_CODE_FLOAT_W):
		saved_w = float(es.get_setting(ES_CODE_FLOAT_W))
	if es.has_setting(ES_CODE_FLOAT_H):
		saved_h = float(es.get_setting(ES_CODE_FLOAT_H))
	if saved_w < 320.0:
		saved_w = 900.0
	if saved_h < 240.0:
		saved_h = 560.0
	_vg_code_editor_float = _create_floating_panel("VG Code Editor", Vector2(saved_w, saved_h))
	_vg_code_editor_float.set_meta(
		"_geom_save_callable",
		Callable(self, "_save_vg_workspace_geometry") if _vg_workspace_session_active
		else Callable(self, "_save_vg_code_float_geometry")
	)
	var content: Control = _vg_code_editor_float.get_meta("_content")
	if content:
		content.custom_minimum_size = Vector2(320, 240)
	_vg_code_editor_float.visibility_changed.connect(func():
		if is_instance_valid(_vg_code_editor_float) and not _vg_code_editor_float.visible:
			if _vg_code_editor_float.get_meta("_skip_geom_save", false):
				_vg_code_editor_float.set_meta("_skip_geom_save", false)
			elif _code_float_user_customized():
				_save_vg_code_float_geometry()
			_restore_embedded_code_editor_to_ide_mount(true)
			_sync_bottom_panel_mount()
	)
	get_editor_interface().get_base_control().add_child(_vg_code_editor_float)
	_vg_code_editor_float.visible = false
	_layout_vg_code_float_over_script()
	_clamp_vg_floating_panel(_vg_code_editor_float)


func _open_floating_vg_code_editor(vg_path: String, line: int = -1) -> void:
	if not is_instance_valid(_embedded_code_editor) or vg_path.is_empty():
		return
	if _embedded_code_editor.is_dirty() and _embedded_code_editor.get_file_path() != vg_path:
		_embedded_code_editor.save_file()
	if _embedded_code_editor.get_file_path() != vg_path:
		_embedded_code_editor.load_file(vg_path)
		_embedded_code_editor.set_control_names([])
	_ensure_vg_code_editor_float_window()
	var content: Control = _vg_code_editor_float.get_meta("_content")
	_reparent_embedded_code_editor_to(content)
	_embedded_code_editor.visible = true
	_hook_vg_code_float_layout_refresh()
	_layout_vg_code_float_over_script()
	_clamp_vg_floating_panel(_vg_code_editor_float)
	_vg_code_editor_float.visible = true
	_vg_code_editor_float.move_to_front()
	_sync_vg_code_editor_toggle_buttons()
	_sync_bottom_panel_mount()
	if _vg_workspace_session_active:
		_vg_code_editor_float.set_meta("_geom_save_callable", Callable(self, "_save_vg_workspace_geometry"))
		_hook_embedded_vg_help_assist()
		if not _workspace_user_customized():
			call_deferred("_apply_vg_script_workspace_default_layout")
			get_tree().create_timer(0.12).timeout.connect(func():
				if _vg_workspace_session_active and not _workspace_user_customized():
					_apply_vg_script_workspace_default_layout()
			)
	else:
		call_deferred("_layout_vg_code_float_over_script")
		get_tree().create_timer(0.12).timeout.connect(func():
			if is_instance_valid(_vg_code_editor_float) and _vg_code_editor_float.visible:
				if not _code_float_user_customized():
					_layout_vg_code_float_over_script()
		)
	call_deferred("_poll_dual_editor_stale")
	if line >= 0 and _embedded_code_editor.has_method("navigate_to_line"):
		_embedded_code_editor.call_deferred("navigate_to_line", line)
	var nav_fce = _get_navigator()
	if nav_fce and nav_fce.has_method("set_override_vg_path"):
		nav_fce.set_override_vg_path(vg_path)
		nav_fce.refresh_objects()


func _hide_floating_vg_code_editor() -> void:
	if is_instance_valid(_vg_code_editor_float) and _vg_code_editor_float.visible:
		_vg_code_editor_float.set_meta("_skip_geom_save", true)
		_vg_code_editor_float.visible = false
	else:
		_restore_embedded_code_editor_to_ide_mount(true)
	_sync_vg_code_editor_toggle_buttons()


func _vg_on_editor_startup() -> void:
	## Godot restores Script + last .vg; do not auto-show VG panels until the user toggles VGasic.
	if not _vg_workspace_session_active:
		if is_instance_valid(_vg_code_editor_float):
			_vg_code_editor_float.visible = false
		if is_instance_valid(_vg_help_window):
			_vg_help_window.visible = false
		if is_instance_valid(_ui_forms_toolbox_window):
			_ui_forms_toolbox_window.visible = false
		if is_instance_valid(_ui_forms_props_window):
			_ui_forms_props_window.visible = false
		if is_instance_valid(_vg_project_explorer_window):
			_vg_project_explorer_window.visible = false
			_restore_project_explorer_from_float()
		_sync_vg_ui_forms_toggle_button(false)
	_vg_editor_startup_complete = true


func _sync_floating_vg_code_editor_from_script_tab() -> void:
	if not _vg_editor_startup_complete:
		return
	if _vg_workspace_session_active:
		return
	if not _should_use_floating_vg_code_editor():
		return
	if not is_instance_valid(_vg_code_editor_float) or not _vg_code_editor_float.visible:
		return
	if _current_main_screen != "Script":
		_hide_floating_vg_code_editor()
		return
	var script_path := _current_script_vg_path()
	if script_path.is_empty():
		_hide_floating_vg_code_editor()
		return
	if is_instance_valid(_embedded_code_editor) and not vg_script_paths_equal(_embedded_code_editor.get_file_path(), script_path):
		_open_floating_vg_code_editor(script_path)


func _get_godot_script_workspace_rect() -> Rect2:
	var base := get_editor_interface().get_base_control()
	if base == null:
		return Rect2()
	var inv := base.get_global_transform().affine_inverse()
	var work := Rect2()
	var main_screen := get_editor_interface().get_editor_main_screen()
	if main_screen != null and main_screen is Control:
		var g_main := (main_screen as Control).get_global_rect()
		var p0: Vector2 = inv * g_main.position
		var p1: Vector2 = inv * (g_main.position + g_main.size)
		work = Rect2(p0, p1 - p0)
	if work.size.x < 400.0 or work.size.y < 200.0:
		var ems := _find_node_by_class_recursive(base, "EditorMainScreen", 14)
		if ems is Control:
			var g_ems := (ems as Control).get_global_rect()
			var q0: Vector2 = inv * g_ems.position
			var q1: Vector2 = inv * (g_ems.position + g_ems.size)
			var alt := Rect2(q0, q1 - q0)
			if alt.size.x * alt.size.y > work.size.x * work.size.y:
				work = alt
	var bp := _find_bottom_panel(base)
	if bp and bp is Control:
		var bp_top: Vector2 = inv * (bp as Control).get_global_rect().position
		if bp_top.y > work.position.y + 100.0:
			work.size.y = bp_top.y - work.position.y - 3.0
	const PAD := 3.0
	work.position += Vector2(PAD, PAD)
	work.size -= Vector2(PAD * 2.0, PAD * 2.0)
	return work


func _workspace_user_customized() -> bool:
	var es := get_editor_interface().get_editor_settings()
	if not es.has_setting(ES_WORKSPACE_USER):
		return false
	return bool(es.get_setting(ES_WORKSPACE_USER))


func _mark_vg_workspace_user_customized() -> void:
	get_editor_interface().get_editor_settings().set_setting(ES_WORKSPACE_USER, true)


func _save_vg_workspace_geometry() -> void:
	var es := get_editor_interface().get_editor_settings()
	if is_instance_valid(_vg_help_window):
		es.set_setting(ES_WS_HELP_X, _vg_help_window.position.x)
		es.set_setting(ES_WS_HELP_Y, _vg_help_window.position.y)
		es.set_setting(ES_WS_HELP_W, _vg_help_window.size.x)
		es.set_setting(ES_WS_HELP_H, _vg_help_window.size.y)
	if is_instance_valid(_ui_forms_toolbox_window):
		es.set_setting(ES_WS_TOOLBOX_X, _ui_forms_toolbox_window.position.x)
		es.set_setting(ES_WS_TOOLBOX_Y, _ui_forms_toolbox_window.position.y)
		es.set_setting(ES_WS_TOOLBOX_W, _ui_forms_toolbox_window.size.x)
		es.set_setting(ES_WS_TOOLBOX_H, _ui_forms_toolbox_window.size.y)
	if is_instance_valid(_ui_forms_props_window):
		es.set_setting(ES_WS_PROPS_X, _ui_forms_props_window.position.x)
		es.set_setting(ES_WS_PROPS_Y, _ui_forms_props_window.position.y)
		es.set_setting(ES_WS_PROPS_W, _ui_forms_props_window.size.x)
		es.set_setting(ES_WS_PROPS_H, _ui_forms_props_window.size.y)
	if is_instance_valid(_vg_code_editor_float):
		es.set_setting(ES_WS_CODE_X, _vg_code_editor_float.position.x)
		es.set_setting(ES_WS_CODE_Y, _vg_code_editor_float.position.y)
		es.set_setting(ES_WS_CODE_W, _vg_code_editor_float.size.x)
		es.set_setting(ES_WS_CODE_H, _vg_code_editor_float.size.y)
	if is_instance_valid(_vg_project_explorer_window):
		es.set_setting(ES_WS_EXPLORER_X, _vg_project_explorer_window.position.x)
		es.set_setting(ES_WS_EXPLORER_Y, _vg_project_explorer_window.position.y)
		es.set_setting(ES_WS_EXPLORER_W, _vg_project_explorer_window.size.x)
		es.set_setting(ES_WS_EXPLORER_H, _vg_project_explorer_window.size.y)
	_mark_vg_workspace_user_customized()


func _apply_panel_rect_from_settings(panel: Control, px: String, py: String, pw: String, ph: String) -> bool:
	if not is_instance_valid(panel):
		return false
	var es := get_editor_interface().get_editor_settings()
	if not es.has_setting(px) or not es.has_setting(py):
		return false
	var x := float(es.get_setting(px))
	var y := float(es.get_setting(py))
	if x < 0.0 or y < 0.0:
		return false
	panel.position = Vector2(x, y)
	if es.has_setting(pw):
		var w := float(es.get_setting(pw))
		if w >= 120.0:
			panel.size.x = w
	if es.has_setting(ph):
		var h := float(es.get_setting(ph))
		if h >= 100.0:
			panel.size.y = h
	return true


func _scale_baked_ws_rect(baked: Rect2, work: Rect2) -> Rect2:
	var sx := work.size.x / DEFAULT_WS_REF.size.x
	var sy := work.size.y / DEFAULT_WS_REF.size.y
	var pos := work.position + Vector2(
		(baked.position.x - DEFAULT_WS_REF.position.x) * sx,
		(baked.position.y - DEFAULT_WS_REF.position.y) * sy
	)
	return Rect2(pos, Vector2(baked.size.x * sx, baked.size.y * sy))


func _apply_baked_panel_rect(panel: Control, baked: Rect2, work: Rect2) -> void:
	if not is_instance_valid(panel):
		return
	var r := _scale_baked_ws_rect(baked, work)
	panel.position = r.position
	panel.size = r.size


func _apply_vg_script_workspace_default_layout() -> void:
	var work := _get_godot_script_workspace_rect()
	if work.size.x < 400.0 or work.size.y < 200.0:
		push_warning("VisualGasic: workspace rect too small (%s) — retry deferred" % str(work.size))
		return
	_apply_baked_panel_rect(_vg_help_window, DEFAULT_WS_HELP, work)
	_apply_baked_panel_rect(_vg_code_editor_float, DEFAULT_WS_CODE, work)
	_apply_baked_panel_rect(_vg_project_explorer_window, DEFAULT_WS_EXPLORER, work)
	_apply_baked_panel_rect(_ui_forms_toolbox_window, DEFAULT_WS_TOOLBOX, work)
	_apply_baked_panel_rect(_ui_forms_props_window, DEFAULT_WS_PROPS, work)
	for panel in [_vg_help_window, _vg_code_editor_float, _vg_project_explorer_window, _ui_forms_toolbox_window, _ui_forms_props_window]:
		if is_instance_valid(panel):
			panel.move_to_front()


func _apply_vg_workspace_geometry() -> void:
	if _workspace_user_customized():
		var all := true
		all = _apply_panel_rect_from_settings(_vg_help_window, ES_WS_HELP_X, ES_WS_HELP_Y, ES_WS_HELP_W, ES_WS_HELP_H) and all
		all = _apply_panel_rect_from_settings(_vg_code_editor_float, ES_WS_CODE_X, ES_WS_CODE_Y, ES_WS_CODE_W, ES_WS_CODE_H) and all
		all = _apply_panel_rect_from_settings(_ui_forms_toolbox_window, ES_WS_TOOLBOX_X, ES_WS_TOOLBOX_Y, ES_WS_TOOLBOX_W, ES_WS_TOOLBOX_H) and all
		all = _apply_panel_rect_from_settings(_ui_forms_props_window, ES_WS_PROPS_X, ES_WS_PROPS_Y, ES_WS_PROPS_W, ES_WS_PROPS_H) and all
		var work := _get_godot_script_workspace_rect()
		if not _apply_panel_rect_from_settings(_vg_project_explorer_window, ES_WS_EXPLORER_X, ES_WS_EXPLORER_Y, ES_WS_EXPLORER_W, ES_WS_EXPLORER_H):
			_apply_baked_panel_rect(_vg_project_explorer_window, DEFAULT_WS_EXPLORER, work)
		if all:
			return
	_apply_vg_script_workspace_default_layout()


func _ensure_vg_help_window_for_workspace() -> void:
	_ensure_float_assist()
	if not is_instance_valid(_vg_help_window):
		_vg_help_window = _create_floating_panel("VG Help", Vector2(200, 520))
		_vg_help_window.set_meta("_geom_save_callable", Callable(self, "_save_vg_workspace_geometry"))
		var content: VBoxContainer = _vg_help_window.get_meta("_content")
		if _float_assist.has("root") and content.get_child_count() == 0:
			content.add_child(_float_assist["root"])
		get_editor_interface().get_base_control().add_child(_vg_help_window)
	_vg_help_window.visible = true
	_vg_help_window.move_to_front()


func _show_vg_toolbox_window() -> void:
	if is_instance_valid(_ui_forms_toolbox_window):
		_ui_forms_toolbox_window.visible = true
		_ui_forms_toolbox_window.move_to_front()
		return
	_ui_forms_show_toolbox_window()


func _show_vg_props_window() -> void:
	if is_instance_valid(_ui_forms_props_window):
		_ui_forms_props_window.visible = true
		_ui_forms_props_refresh()
		_ui_forms_props_window.move_to_front()
		return
	_ui_forms_show_props_window()


func _open_vg_script_workspace_default() -> void:
	_vg_workspace_session_active = true
	call_deferred("_open_vg_script_workspace_deferred")


func _open_vg_script_workspace_deferred() -> void:
	var vg_path := _current_script_vg_path()
	if vg_path.is_empty():
		vg_path = _find_first_project_vg_path()
	_ensure_vg_help_window_for_workspace()
	_show_vg_project_explorer_for_workspace()
	_show_vg_toolbox_window()
	_show_vg_props_window()
	if not vg_path.is_empty():
		_open_floating_vg_code_editor(vg_path)
	elif is_instance_valid(_embedded_code_editor):
		var cur: String = str(_embedded_code_editor.get_file_path())
		if not cur.is_empty():
			_open_floating_vg_code_editor(cur)
	if is_instance_valid(_vg_code_editor_float):
		_vg_code_editor_float.set_meta("_geom_save_callable", Callable(self, "_save_vg_workspace_geometry"))
	_hook_embedded_vg_help_assist()
	if _workspace_user_customized():
		_apply_vg_workspace_geometry()
	else:
		_apply_vg_script_workspace_default_layout()
	call_deferred("_apply_vg_workspace_geometry_after_layout")
	get_tree().create_timer(0.2).timeout.connect(func():
		if _vg_workspace_session_active:
			_apply_vg_workspace_geometry_after_layout()
			_refresh_vg_help_from_embedded_editor()
	)
	get_tree().create_timer(0.45).timeout.connect(func():
		if _vg_workspace_session_active:
			_apply_vg_workspace_geometry_after_layout()
			_refresh_vg_help_from_embedded_editor()
	)


func _apply_vg_workspace_geometry_after_layout() -> void:
	if _workspace_user_customized():
		_apply_vg_workspace_geometry()
	else:
		_apply_vg_script_workspace_default_layout()


func _find_first_project_vg_path() -> String:
	return _find_first_vg_in_project()


func _hide_vg_script_workspace() -> void:
	_vg_workspace_session_active = false
	_sync_vg_ui_forms_toggle_button(false)
	if is_instance_valid(_vg_help_window):
		_vg_help_window.visible = false
	_hide_floating_vg_code_editor()
	if is_instance_valid(_vg_sprite_float):
		_vg_sprite_float.hide()
	if is_instance_valid(_ui_forms_toolbox_window):
		_ui_forms_toolbox_window.visible = false
	if is_instance_valid(_ui_forms_props_window):
		_ui_forms_props_window.visible = false
	if is_instance_valid(_vg_project_explorer_window):
		_vg_project_explorer_window.visible = false
		_restore_project_explorer_from_float()
	_sync_vg_code_editor_toggle_buttons()


func _reset_vg_workspace_layout() -> void:
	var es := get_editor_interface().get_editor_settings()
	es.set_setting(ES_WORKSPACE_USER, false)
	_apply_vg_script_workspace_default_layout()
	_flash_status_message("VG window layout reset to default")


func _hook_embedded_vg_help_assist() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var ce: CodeEdit = _embedded_code_editor.get_code_edit()
	if ce == null:
		return
	if _embedded_assist_caret_hooked and is_instance_valid(_embedded_assist_caret_hooked):
		if _embedded_assist_caret_hooked.caret_changed.is_connected(_on_embedded_vg_help_caret):
			_embedded_assist_caret_hooked.caret_changed.disconnect(_on_embedded_vg_help_caret)
	_embedded_assist_caret_hooked = ce
	if not ce.caret_changed.is_connected(_on_embedded_vg_help_caret):
		ce.caret_changed.connect(_on_embedded_vg_help_caret)
	_refresh_vg_help_from_embedded_editor()


func _on_embedded_vg_help_caret() -> void:
	call_deferred("_refresh_vg_help_from_embedded_editor")


func _refresh_vg_help_from_embedded_editor() -> void:
	if not is_instance_valid(_vg_help_window) or not _vg_help_window.visible:
		return
	var ce := _get_vg_assist_code_edit()
	if ce:
		_update_native_editor_assist(ce)


func _show_vg_bottom_float_window(focus_ai_pair: bool = false) -> void:
	_sync_bottom_panel_mount()
	_ensure_vg_bottom_float_window()
	if not is_instance_valid(_vg_bottom_float):
		return
	_clamp_vg_bottom_float_to_editor()
	_vg_bottom_float.visible = true
	_vg_bottom_float.move_to_front()
	if focus_ai_pair:
		call_deferred("_focus_ai_pair_in_bottom_panel")


func _toggle_vg_bottom_float_window(focus_ai_pair: bool = false) -> void:
	_ensure_vg_bottom_float_window()
	if not is_instance_valid(_vg_bottom_float):
		return
	_sync_bottom_panel_mount()
	if _vg_bottom_float.visible:
		_save_vg_bottom_float_geometry()
		_vg_bottom_float.visible = false
	else:
		_show_vg_bottom_float_window(focus_ai_pair)


func _focus_ai_pair_in_bottom_panel() -> void:
	if not is_instance_valid(_embedded_code_editor) or not is_instance_valid(_ai_help_panel):
		return
	if _embedded_code_editor.has_method("focus_bottom_tab"):
		_embedded_code_editor.focus_bottom_tab(_ai_help_panel)
	if is_instance_valid(_ai_help_panel):
		_ai_help_panel.visible = true
		_focus_ai_help_panel_deferred(_ai_help_panel)


## Toggle Narcea Vibe Code — VG IDE tab embeds in Code view; Godot 2D/3D/Script floats.
## Keyboard shortcut: Ctrl+Shift+N.
func _on_toggle_narcea_panel() -> void:
	_ensure_ai_help_panel()
	if not is_instance_valid(_ai_help_panel):
		push_warning("VisualGasic: Vibe Code panel unavailable — check Errors for vg_ai_help.gd issues")
		return
	# VG IDE main screen: open Code view + embedded Vibe Code tab (never float here).
	if is_instance_valid(_ide_layout) and _ide_layout.visible:
		_open_ai_pair_in_vg_ide()
		return
	# Godot native screens: floating bottom tabs (Immediate, Output, Vibe Code, …).
	_toggle_vg_bottom_float_window(true)


func _open_ai_pair_in_vg_ide() -> void:
	if not is_instance_valid(_ide_layout) or not _ide_layout.visible:
		return
	if not _showing_code_view:
		_show_code_view()
	_sync_bottom_panel_mount()
	if is_instance_valid(_embedded_code_editor):
		if "_bottom_panel" in _embedded_code_editor:
			var bp: Variant = _embedded_code_editor.get("_bottom_panel")
			if bp is Control:
				(bp as Control).visible = true
	_focus_ai_pair_in_bottom_panel()

## Opens the Snippet Browser dialog (v2.4.1)
func _on_open_snippet_browser():
	if _snippet_browser and is_instance_valid(_snippet_browser):
		_snippet_browser.popup_centered()

## Inserts a snippet at the current cursor position in the code editor.
## Checks the native Godot script editor first, then falls back to the
## VB6 IDE embedded code editor.
func _on_snippet_insert(text: String):
	var target: CodeEdit = null

	# 1. Try the Godot script editor's active CodeEdit
	if _current_code_edit and is_instance_valid(_current_code_edit):
		target = _current_code_edit
	# 2. Fall back to the VB6 IDE embedded code editor
	elif is_instance_valid(_embedded_code_editor):
		target = _embedded_code_editor.get_code_edit()

	if target and is_instance_valid(target):
		target.insert_text_at_caret(text)
		target.grab_focus()

## Opens the Theme Picker dialog (v2.4.1)
func _on_open_theme_picker():
	if _theme_picker and is_instance_valid(_theme_picker):
		_theme_picker.popup_centered()

## Applies a new theme to the active code editor AND IDE chrome (v3.5)
func _on_theme_changed(theme_name: String):
	var theme_mgr_script = load("res://addons/visual_gasic/vg_theme_manager.gd")
	if theme_mgr_script and _current_code_edit and is_instance_valid(_current_code_edit):
		theme_mgr_script.apply_to_code_edit(_current_code_edit)

	# Also apply theme to the embedded code editor
	if theme_mgr_script and is_instance_valid(_embedded_code_editor):
		var ece_edit = _embedded_code_editor.get_code_edit()
		if ece_edit and is_instance_valid(ece_edit):
			theme_mgr_script.apply_to_code_edit(ece_edit)

	# Also update the IDE chrome colors from the new theme
	var td = VGThemeManager.get_current_theme()
	if td:
		# Update the _theme dictionary with IDE chrome values
		_theme["panel_background"] = td.ide_panel_bg
		_theme["panel_border"] = td.ide_panel_border
		_theme["header_background"] = td.ide_header_bg
		_theme["header_border"] = td.ide_header_border
		_theme["header_text"] = td.ide_header_text
		_theme["toolbox_btn_normal"] = td.ide_panel_bg
		_theme["toolbox_btn_hover"] = td.ide_toolbox_btn_hover
		_theme["toolbox_btn_pressed"] = td.ide_toolbox_btn_pressed
		_theme["toolbox_text"] = td.ide_text_color
		_theme["toolbox_text_pressed"] = td.ide_toolbox_text_pressed
	
	# Rebuild the IDE Theme from the new colors
	if is_instance_valid(_ide_layout):
		_ide_layout.theme = _build_vb6_theme()
	_apply_vb6_theme()
	_restyle_toolbox_buttons()
	print("VisualGasic: Applied theme '", theme_name, "' (code + IDE)")


## Updates the Form Designer button pressed state when mode changes.
func _on_vb6_mode_changed(is_vb6: bool) -> void:
	_update_main_screen_buttons(is_vb6)

## Signal: A tool was clicked in the Toolbox (click-to-place mode).
## Sets the FormDesigner's active tool so the next click on the canvas
## creates the control at the click position.
func _on_toolbox_tool_selected(ctrl_class: String, scene_path: String) -> void:
	if not is_instance_valid(_form_designer):
		return
	if ctrl_class.is_empty():
		_form_designer.clear_active_tool()
	elif _VGGodotToolbox.is_godot_native_scene_path(scene_path):
		_form_designer.clear_active_tool()
	elif _VGGodotToolbox.is_form_toolbox_class(ctrl_class):
		_form_designer.set_active_tool(ctrl_class, scene_path)
	else:
		_form_designer.clear_active_tool()
		print("VisualGasic: Toolbox → native Godot node '", ctrl_class, "' (use 2D/3D scene editor to place)")
		return
	print("VisualGasic: Toolbox → FormDesigner active tool = '", ctrl_class, "'")

## Button pressed-state is now handled by Godot's built-in main screen system.
func _update_main_screen_buttons(_form_designer_active: bool) -> void:
	pass  # Godot manages the auto-created button state

## Finds the HBoxContainer holding the main screen buttons (2D, 3D, Script, AssetLib).
func _find_main_screen_bar() -> HBoxContainer:
	var base = get_editor_interface().get_base_control()
	return _search_main_screen_bar(base)

func _search_main_screen_bar(node: Node) -> HBoxContainer:
	if not is_instance_valid(node):
		return null
	if node is HBoxContainer:
		for child in node.get_children():
			if child is Button and child.text == "AssetLib":
				return node
	for child in node.get_children():
		if not is_instance_valid(child):
			continue
		var result = _search_main_screen_bar(child)
		if result:
			return result
	return null

## Applies icon + font styling to the Form Designer button.
## Copies the exact font from a sibling button so it matches perfectly,
## then adds a subtle gold tint so it stands out.
func _style_form_designer_button() -> void:
	if not is_instance_valid(_vb6_toggle_button):
		return
	
	# Copy font + font size from a sibling button (e.g. AssetLib) for exact match
	var bar = _vb6_toggle_button.get_parent()
	if bar:
		for child in bar.get_children():
			if child is Button and child != _vb6_toggle_button and child.text != "":
				var font = child.get_theme_font("font")
				var font_size = child.get_theme_font_size("font_size")
				if font:
					_vb6_toggle_button.add_theme_font_override("font", font)
				if font_size > 0:
					_vb6_toggle_button.add_theme_font_size_override("font_size", font_size)
				break
	
	# Get editor icon (Window = form shape)
	var theme = get_editor_interface().get_base_control().get_theme()
	if theme:
		var icon = theme.get_icon("Window", "EditorIcons")
		if not icon:
			icon = theme.get_icon("Control", "EditorIcons")
		if icon:
			_vb6_toggle_button.icon = icon
	
	# Gold tint to stand out (customizable via vg_form_designer_theme.gd)
	_vb6_toggle_button.add_theme_color_override("font_color", _theme.get("toggle_button_text", Color(0.95, 0.82, 0.2)))
	_vb6_toggle_button.add_theme_color_override("font_hover_color", _theme.get("toggle_button_hover", Color(1.0, 0.9, 0.3)))
	_vb6_toggle_button.add_theme_color_override("font_pressed_color", _theme.get("toggle_button_pressed", Color(1.0, 1.0, 0.5)))
	_vb6_toggle_button.add_theme_color_override("font_focus_color", _theme.get("toggle_button_pressed", Color(1.0, 1.0, 0.5)))

func _register_vg_file_icon() -> void:
	"""Register the custom .vg file icon so it appears in the FileSystem dock."""
	var icon_path := "res://addons/visual_gasic/vg_file_icon.svg"
	if not ResourceLoader.exists(icon_path):
		return
	var icon_texture: Texture2D = load(icon_path)
	if icon_texture == null:
		return
	# Inject into the editor theme so the FileSystem dock picks it up
	var theme := get_editor_interface().get_base_control().get_theme()
	if theme:
		# Godot maps file extension icons via "res://path.ext" → icon lookup
		# The most reliable way is overriding the GDExtension script icon
		theme.set_icon("VisualGasicScript", "EditorIcons", icon_texture)
		print("VisualGasic: Registered .vg file icon")

# =============================================================================
# FORM & MODULE CREATION
# =============================================================================

## Opens a dialog to add a new Form (scene + .vg script) — like VB6 Project > Add Form.
## Delegates to the full New Form dialog with VB6, Game, Platform, and Custom templates.
func _on_add_form():
	_on_new_form()

## Creates a new form: .tscn scene file + companion .vg script.
## @param form_name: Name for the form (without extension)
func _create_new_form(form_name: String):
	# Generate unique filenames
	var base_path = "res://" + form_name
	var scene_path = base_path + ".tscn"
	var script_path = base_path + ".vg"
	var idx = 1
	while FileAccess.file_exists(scene_path) or FileAccess.file_exists(script_path):
		idx += 1
		form_name = form_name.rstrip("0123456789") + str(idx)
		base_path = "res://" + form_name
		scene_path = base_path + ".tscn"
		script_path = base_path + ".vg"

	# Create the .vg script with VB6-style form boilerplate
	var vg_code = "' %s — Visual Gasic Form\n" % form_name
	vg_code += "' Created: %s\n\n" % Time.get_datetime_string_from_system()
	vg_code += "Option Explicit\n\n"
	vg_code += "Sub Form_Load()\n"
	vg_code += "    ' Initialize the form here\n"
	vg_code += "    Me.Caption = \"%s\"\n" % form_name
	vg_code += "End Sub\n\n"
	vg_code += "Sub Form_Unload(Cancel As Integer)\n"
	vg_code += "    ' Clean up before the form closes\n"
	vg_code += "End Sub\n"

	var f = FileAccess.open(script_path, FileAccess.WRITE)
	if not f:
		push_error("VisualGasic: Could not create form script: " + script_path)
		return
	f.store_string(vg_code)
	f.close()

	# Create a minimal .tscn scene (Panel root with the form name)
	var tscn_content = '[gd_scene format=3]\n\n'
	tscn_content += '[node name="%s" type="Panel"]\n' % form_name
	tscn_content += 'anchors_preset = 15\n'
	tscn_content += 'anchor_right = 1.0\n'
	tscn_content += 'anchor_bottom = 1.0\n'
	tscn_content += 'grow_horizontal = 2\n'
	tscn_content += 'grow_vertical = 2\n'

	var sf = FileAccess.open(scene_path, FileAccess.WRITE)
	if not sf:
		push_error("VisualGasic: Could not create form scene: " + scene_path)
		return
	sf.store_string(tscn_content)
	sf.close()

	print("VisualGasic: Created form '%s' at %s + %s" % [form_name, scene_path, script_path])

	# Refresh filesystem and open the scene
	get_editor_interface().get_resource_filesystem().scan()

	var timer = Timer.new()
	timer.wait_time = 0.5
	timer.one_shot = true
	timer.timeout.connect(func():
		timer.queue_free()
		# Open the scene in the editor
		get_editor_interface().open_scene_from_path(scene_path)
		if _use_legacy_vg_ide_main_screen():
			EditorInterface.set_main_screen_editor(_get_plugin_name())
		else:
			_activate_vg_ui_forms_workspace()
		# Refresh Project Explorer
		if is_instance_valid(_project_explorer) and _project_explorer.has_method("refresh"):
			_project_explorer.refresh()
		print("VisualGasic: Opened form '%s'" % form_name)
	)
	get_editor_interface().get_base_control().add_child(timer)
	timer.start()

# =============================================================================

## Opens a dialog to create a new Visual Gasic module (.vg code file).
## Modules are standalone code files without a form — like VB6 .bas modules.
func _on_new_module():
	var dlg = AcceptDialog.new()
	dlg.title = "New Module"
	dlg.ok_button_text = "Create"
	
	var vbox = VBoxContainer.new()
	
	var desc_label = Label.new()
	desc_label.text = "Enter a name for the new module:"
	vbox.add_child(desc_label)
	
	var name_label = Label.new()
	name_label.text = "Module Name:"
	vbox.add_child(name_label)
	
	var name_edit = LineEdit.new()
	name_edit.text = "Module1"
	name_edit.placeholder_text = "Module1"
	name_edit.select_all_on_focus = true
	name_edit.tree_entered.connect(func(): _style_popup_menu(name_edit.get_menu()))
	vbox.add_child(name_edit)
	
	var sep = HSeparator.new()
	vbox.add_child(sep)
	
	var type_label = Label.new()
	type_label.text = "Module Type:"
	vbox.add_child(type_label)
	
	var type_option = OptionButton.new()
	type_option.add_item("Standard Module (.bas style)")
	type_option.add_item("Class Module")
	type_option.add_item("Game Module")
	type_option.add_item("Utility Module")
	type_option.tree_entered.connect(func(): _style_popup_menu(type_option.get_popup()))
	vbox.add_child(type_option)
	
	dlg.add_child(vbox)
	dlg.min_size = Vector2i(350, 200)
	
	get_editor_interface().get_base_control().add_child(dlg)
	
	dlg.confirmed.connect(func():
		var module_name = name_edit.text.strip_edges()
		var module_type = type_option.selected
		dlg.queue_free()
		if not module_name.is_empty():
			_create_new_module(module_name, module_type)
	)
	
	dlg.canceled.connect(func():
		dlg.queue_free()
	)
	
	dlg.popup_centered()
	name_edit.grab_focus()

## Creates a new .vg module file with boilerplate code.
## @param module_name: Name for the module (without extension)
## @param module_type: 0=Standard, 1=Class, 2=Game, 3=Utility
func _create_new_module(module_name: String, module_type: int):
	# Generate unique filename (case-insensitive — on Linux FileAccess is
	# case-sensitive, but treating `module1.vg` and `Module1.vg` as separate
	# files just produces confusing duplicates).
	var existing := _list_dir_names_lowercased("res://")
	var path = "res://" + module_name + ".vg"
	var idx = 1
	while existing.has((module_name + ".vg").to_lower()):
		idx += 1
		module_name = module_name.rstrip("0123456789") + str(idx)
		path = "res://" + module_name + ".vg"
	
	var code = _generate_module_code(module_name, module_type)
	
	var f = FileAccess.open(path, FileAccess.WRITE)
	if not f:
		push_error("VisualGasic: Could not create module file: " + path)
		return
	f.store_string(code)
	f.close()
	
	print("VisualGasic: Created module at ", path)
	
	# Refresh filesystem and open the script
	get_editor_interface().get_resource_filesystem().scan()
	
	# Defer opening to allow filesystem scan
	var timer = Timer.new()
	timer.wait_time = 0.3
	timer.one_shot = true
	timer.timeout.connect(func():
		timer.queue_free()
		# Open in embedded VB6 code editor instead of Godot's Script editor
		open_module_in_embedded_editor(path)
		print("VisualGasic: Opened module for editing: ", path)
		_add_to_recent_projects(path)
		# Refresh Project Explorer so the new module appears
		if is_instance_valid(_project_explorer):
			_project_explorer.refresh()
	)
	get_editor_interface().get_base_control().add_child(timer)
	timer.start()

## Generates boilerplate code for a new module.
## @param module_name: Name of the module
## @param module_type: 0=Standard, 1=Class, 2=Game, 3=Utility
func _generate_module_code(module_name: String, module_type: int) -> String:
	match module_type:
		0:  # Standard Module (.bas style)
			return """' %s.vg - Standard Module
' A standard code module (like VB6 .bas files)
' Contains reusable functions and subroutines
Option Explicit

' Module-level variables
Dim initialized As Boolean

' ====== Public Functions ======

Sub Main()
    ' Entry point for the module
    Print "%s module loaded"
    initialized = True
End Sub

Function GetModuleName() As String
    GetModuleName = "%s"
End Function

' ====== Helper Functions ======

' Add your module functions below

""" % [module_name, module_name, module_name]
		1:  # Class Module
			return """' %s.vg - Class Module
' A class-style module with initialization and cleanup
Option Explicit

' Private module data
Dim m_name As String
Dim m_initialized As Boolean

' ====== Lifecycle ======

Sub Class_Initialize()
    ' Called when module is first loaded
    m_name = "%s"
    m_initialized = True
    Print m_name & " initialized"
End Sub

Sub Class_Terminate()
    ' Called when module is unloaded
    m_initialized = False
    Print m_name & " terminated"
End Sub

' ====== Properties ======

Function GetName() As String
    GetName = m_name
End Function

Function IsInitialized() As Boolean
    IsInitialized = m_initialized
End Function

' ====== Methods ======

' Add your class methods below

""" % [module_name, module_name]
		2:  # Game Module
			return """' %s.vg - Game Module
' Game logic module with state management
Option Explicit

' Game state variables
Dim score As Integer
Dim lives As Integer
Dim level As Integer
Dim gameRunning As Boolean

' ====== Game Lifecycle ======

Sub Game_Init()
    score = 0
    lives = 3
    level = 1
    gameRunning = True
    Print "Game initialized - Level " & level
End Sub

Sub Game_Update()
    ' Called each frame - put game logic here
    If Not gameRunning Then Exit Sub
    
    ' Check for input
    If Input.IsActionJustPressed("ui_accept") Then
        score = score + 10
        Print "Score: " & score
    End If
End Sub

Sub Game_Reset()
    Game_Init()
    Print "Game reset!"
End Sub

' ====== Score Management ======

Function GetScore() As Integer
    GetScore = score
End Function

Sub AddScore(points As Integer)
    score = score + points
    
    ' Level up every 100 points
    If score >= level * 100 Then
        level = level + 1
        Print "Level Up! Now at level " & level
    End If
End Sub

Sub LoseLife()
    lives = lives - 1
    Print "Lives remaining: " & lives
    If lives <= 0 Then
        gameRunning = False
        Print "Game Over! Final Score: " & score
    End If
End Sub

""" % [module_name]
		3:  # Utility Module
			return """' %s.vg - Utility Module
' Common utility functions
Option Explicit

' ====== String Utilities ======

Function PadLeft(s As String, totalWidth As Integer, padChar As String) As String
    Dim result As String
    result = s
    Do While Len(result) < totalWidth
        result = padChar & result
    Loop
    PadLeft = result
End Function

Function PadRight(s As String, totalWidth As Integer, padChar As String) As String
    Dim result As String
    result = s
    Do While Len(result) < totalWidth
        result = result & padChar
    Loop
    PadRight = result
End Function

' ====== Math Utilities ======

Function Clamp(value As Double, minVal As Double, maxVal As Double) As Double
    If value < minVal Then
        Clamp = minVal
    ElseIf value > maxVal Then
        Clamp = maxVal
    Else
        Clamp = value
    End If
End Function

Function Lerp(a As Double, b As Double, t As Double) As Double
    Lerp = a + (b - a) * t
End Function

Function RandRange(minVal As Integer, maxVal As Integer) As Integer
    RandRange = Int(Rnd() * (maxVal - minVal + 1)) + minVal
End Function

' ====== Array Utilities ======

Function ArrayContains(arr() As Variant, value As Variant) As Boolean
    Dim i As Integer
    For i = LBound(arr) To UBound(arr)
        If arr(i) = value Then
            ArrayContains = True
            Exit Function
        End If
    Next i
    ArrayContains = False
End Function

""" % [module_name]
		_:
			return "' %s.vg\nOption Explicit\n\nSub Main()\n    ' Your code here\nEnd Sub\n" % [module_name]

# =============================================================================
# EDITOR DIALOGS
# =============================================================================

## Opens the visual Menu Editor for the selected MenuBar node.
## Allows drag-and-drop menu item arrangement and property editing.
## Works with both Form Designer MenuBar controls and real scene tree MenuBars.
func _on_menu_editor():
	# First, check if we have a Form Designer MenuBar selected (design-time)
	if is_instance_valid(_form_designer):
		var mb_index := -1
		# Look for a selected MenuBar control
		for i in range(_form_designer.get_control_count()):
			var info = _form_designer.get_control_info(i)
			if info.get("type", "") == "MenuBar" and info.get("selected", false):
				mb_index = i
				break
		# If none selected, find the first MenuBar on the form
		if mb_index < 0:
			for i in range(_form_designer.get_control_count()):
				var info = _form_designer.get_control_info(i)
				if info.get("type", "") == "MenuBar":
					mb_index = i
					break
		if mb_index >= 0:
			_open_menu_editor_for_fd(mb_index)
			return
	
	# Fallback: try Godot scene tree selection (runtime/scene editing)
	var selected = get_editor_interface().get_selection().get_selected_nodes()
	if not selected.is_empty() and selected[0] is MenuBar:
		var dlg = load("res://addons/visual_gasic/menu_editor.gd").new()
		dlg.set_menu_bar(selected[0])
		dlg.menu_applied.connect(_on_menu_applied.bind(selected[0]))
		get_editor_interface().get_base_control().add_child(dlg)
		dlg.popup_centered()
		return
	
	push_error("No MenuBar found. Add a MenuBar to the form first, or select one in the Scene Tree.")

## Opens the Menu Editor for a form designer MenuBar control by index.
## Creates a temporary real MenuBar from stored properties, edits it,
## and serializes the result back to the form designer on apply.
func _open_menu_editor_for_fd(fd_index: int) -> void:
	# Build a temporary real MenuBar from stored menu data
	var temp_mb = MenuBar.new()
	temp_mb.name = "TempMenuBar"
	
	# Load existing menu structure from the control's properties
	var menu_data = _form_designer.get_control_property(fd_index, "_menu_data")
	if menu_data is Array and menu_data.size() > 0:
		_rebuild_menubar_from_data(temp_mb, menu_data)
	else:
		# No stored menu data yet — add default File/Edit/View
		for menu_name in ["File", "Edit", "View"]:
			var popup = PopupMenu.new()
			popup.name = menu_name
			temp_mb.add_child(popup)
	
	# Add to tree temporarily so signals work
	get_editor_interface().get_base_control().add_child(temp_mb)
	temp_mb.visible = false
	
	# Open menu editor
	var dlg = load("res://addons/visual_gasic/menu_editor.gd").new()
	dlg.set_menu_bar(temp_mb)
	dlg.menu_applied.connect(_on_fd_menu_applied.bind(fd_index, temp_mb))
	dlg.close_requested.connect(func(): temp_mb.queue_free())
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

## Called when the Menu Editor applies changes back to a form designer MenuBar.
## Serializes the MenuBar's PopupMenu hierarchy into the control's properties.
func _on_fd_menu_applied(fd_index: int, temp_mb: MenuBar) -> void:
	var menu_data: Array = []
	for i in range(temp_mb.get_child_count()):
		var popup = temp_mb.get_child(i)
		if popup is PopupMenu:
			menu_data.append(_serialize_popup_menu(popup))
	# Store the menu structure in the form designer control's properties
	_form_designer.set_control_property(fd_index, "_menu_data", menu_data)
	# Update the design-time label to reflect actual menu names
	var labels := PackedStringArray()
	for m in menu_data:
		labels.append(m.get("name", "?"))
	_form_designer.set_control_property(fd_index, "_menu_labels", "|".join(labels))
	print("Menu Editor: Saved ", menu_data.size(), " menus to form designer control #", fd_index)
	# Clean up the temporary MenuBar
	temp_mb.queue_free()

## Serializes a PopupMenu and its items into a Dictionary.
func _serialize_popup_menu(popup: PopupMenu) -> Dictionary:
	var result := {
		"name": popup.name,
		"items": []
	}
	for i in range(popup.item_count):
		var item := {
			"text": popup.get_item_text(i),
			"separator": popup.is_item_separator(i),
			"checked": popup.is_item_checked(i),
			"disabled": popup.is_item_disabled(i),
		}
		# Check for submenus
		var sub_name = popup.get_item_submenu(i)
		if not sub_name.is_empty():
			var sub_popup = popup.get_node_or_null(NodePath(sub_name))
			if sub_popup is PopupMenu:
				item["submenu"] = _serialize_popup_menu(sub_popup)
		result["items"].append(item)
	return result

## Rebuilds a real MenuBar from serialized menu data.
func _rebuild_menubar_from_data(mb: MenuBar, menu_data: Array) -> void:
	for menu_dict in menu_data:
		if not menu_dict is Dictionary:
			continue
		var popup = PopupMenu.new()
		popup.name = menu_dict.get("name", "Menu")
		_rebuild_popup_items(popup, menu_dict.get("items", []))
		mb.add_child(popup)

## Rebuilds PopupMenu items from serialized item data.
func _rebuild_popup_items(popup: PopupMenu, items: Array) -> void:
	for item_dict in items:
		if not item_dict is Dictionary:
			continue
		if item_dict.get("separator", false):
			popup.add_separator()
		else:
			var text: String = item_dict.get("text", "")
			popup.add_item(text)
			var idx = popup.item_count - 1
			if item_dict.get("checked", false):
				popup.set_item_checked(idx, true)
			if item_dict.get("disabled", false):
				popup.set_item_disabled(idx, true)
			# Handle submenus
			if item_dict.has("submenu"):
				var sub_data: Dictionary = item_dict["submenu"]
				var sub_popup = PopupMenu.new()
				sub_popup.name = sub_data.get("name", "SubMenu")
				_rebuild_popup_items(sub_popup, sub_data.get("items", []))
				popup.add_child(sub_popup)
				popup.set_item_submenu(idx, sub_popup.name)

## Callback when menu changes are applied from the Menu Editor.
## Forces the editor to refresh the MenuBar display.
## @param menu_bar: The MenuBar that was modified
func _on_menu_applied(menu_bar: MenuBar):
	# Force editor to update
	get_editor_interface().get_selection().clear()
	get_editor_interface().get_selection().add_node(menu_bar)
	get_editor_interface().edit_node(menu_bar)

## Opens the Project Properties dialog.
## Configure app name, version, icon, and other project settings.
func _on_proj_props():
	var dlg = load("res://addons/visual_gasic/project_properties.gd").new()
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

## Opens the Object Browser.
## Browse available classes, methods, properties, and constants.
func _on_obj_browser():
	var dlg = load("res://addons/visual_gasic/object_browser.gd").new()
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

## Opens the Tab Order Editor.
## Set the focus order for controls in a form (like VB6 TabIndex).
func _on_tab_order():
	# NOTE: this used to also call get_editor_interface().get_selected_paths()
	# into an unused `root` variable — get_selected_paths() doesn't exist on
	# EditorInterface (it's a FileSystemDock method), so this threw a script
	# error every time Tab Order was opened. Found during a full dropdown-menu
	# audit, Aug 2026.
	var sel = get_editor_interface().get_selection().get_selected_nodes()
	
	var target = null
	if sel.size() > 0:
		target = sel[0]
	else:
		target = get_editor_interface().get_edited_scene_root()
		
	if not target:
		print("Select a container or form to edit tab order.")
		return
		
	var dlg = load("res://addons/visual_gasic/tab_order_editor.gd").new()
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.set_root(target)
	dlg.popup_centered()

## Opens the Components dialog.
## Add/remove VB6-style components and custom controls to the toolbox.
func _on_components():
	var dlg = load("res://addons/visual_gasic/components_dialog.gd").new()
	dlg.components_changed.connect(_on_components_changed)
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

# =============================================================================
# NEW CUSTOM CONTROL WIZARD
# =============================================================================

## Opens the Custom Control Designer to create a new custom control.
## The designer provides a WYSIWYG surface for composing child nodes,
## setting properties, and saving as a reusable .tscn control.
func _on_new_custom_control():
	var DesignerClass = load("res://addons/visual_gasic/custom_control_designer.gd")
	if not DesignerClass:
		push_error("VisualGasic: Could not load custom_control_designer.gd")
		return

	var dlg = DesignerClass.new()
	dlg.control_saved.connect(func(ctrl_name: String, save_path: String):
		_register_custom_control_in_config(ctrl_name, save_path)
		_on_components_changed()
		_generate_preview_for_custom_control(ctrl_name, save_path)
		print("VisualGasic: Custom control '", ctrl_name, "' registered in toolbox.")
	)
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

## Opens a file picker to select an existing custom control .tscn, then
## opens it in the Custom Control Designer for visual editing.
func _on_edit_custom_control():
	var fd = FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access = FileDialog.ACCESS_RESOURCES
	fd.filters = ["*.tscn ; Scene Files"]
	fd.title = "Select Custom Control to Edit"
	fd.size = Vector2i(600, 400)

	# Default to custom_controls folder if it exists
	if DirAccess.dir_exists_absolute("res://custom_controls"):
		fd.current_dir = "res://custom_controls"

	fd.file_selected.connect(func(path: String):
		var DesignerClass = load("res://addons/visual_gasic/custom_control_designer.gd")
		if not DesignerClass:
			push_error("VisualGasic: Could not load custom_control_designer.gd")
			fd.queue_free()
			return

		var dlg = DesignerClass.new()
		dlg.load_from_scene(path)
		dlg.control_saved.connect(func(ctrl_name: String, save_path: String):
			_register_custom_control_in_config(ctrl_name, save_path)
			_on_components_changed()
			_generate_preview_for_custom_control(ctrl_name, save_path)
		)
		get_editor_interface().get_base_control().add_child(dlg)
		dlg.popup_centered()
		fd.queue_free()
	)

	fd.canceled.connect(func(): fd.queue_free())
	get_editor_interface().get_base_control().add_child(fd)
	fd.popup_centered()

## Opens the Documentation Generator dialog to scan .vg files and produce
## Markdown / HTML API reference pages.
func _on_generate_docs():
	var DocGenClass = load("res://addons/visual_gasic/doc_generator.gd")
	if not DocGenClass:
		push_error("VisualGasic: Could not load doc_generator.gd")
		return
	var dlg = DocGenClass.new()
	dlg.docs_generated.connect(func(out_path: String):
		print("VisualGasic: Documentation generated → ", out_path)
	)
	get_editor_interface().get_base_control().add_child(dlg)
	dlg.popup_centered()

## Creates a minimal .tscn file for a new custom control, registers it, and refreshes the toolbox.
## @param ctrl_name: The name of the new custom control (e.g. "WobblyButton")
## @param root_type: The Godot node type for the root (e.g. "Panel")
func _create_custom_control_scene(ctrl_name: String, root_type: String) -> void:
	var dir_path = "res://custom_controls"
	var scene_path = dir_path + "/" + ctrl_name + ".tscn"

	# Ensure directory exists
	if not DirAccess.dir_exists_absolute(dir_path):
		DirAccess.make_dir_recursive_absolute(dir_path)

	# Check if file already exists
	if FileAccess.file_exists(scene_path):
		push_warning("VisualGasic: '" + scene_path + "' already exists. Skipping creation.")
		return

	# Generate minimal .tscn content
	var tscn_content := '[gd_scene format=3]\n\n'
	tscn_content += '[node name="' + ctrl_name + '" type="' + root_type + '"]\n'
	# Give it a visible default size
	if root_type in ["Control", "Panel", "PanelContainer", "MarginContainer",
					  "HBoxContainer", "VBoxContainer", "TextureRect", "Button"]:
		tscn_content += 'custom_minimum_size = Vector2(100, 60)\n'

	# Write the .tscn file
	var f = FileAccess.open(scene_path, FileAccess.WRITE)
	if not f:
		push_error("VisualGasic: Failed to write " + scene_path)
		return
	f.store_string(tscn_content)
	f.close()

	# Register in Components config
	_register_custom_control_in_config(ctrl_name, scene_path)

	# Refresh toolbox
	_on_components_changed()

	# Tell the editor to rescan so the new file appears in FileSystem dock
	EditorInterface.get_resource_filesystem().scan()

	print("VisualGasic: Created custom control '", ctrl_name, "' at ", scene_path)
	print("VisualGasic: Design it in Godot's Scene tab, then use it in your forms!")

## Registers a new custom control in the custom_components.cfg file.
## @param ctrl_name: The display name
## @param scene_path: Path to the .tscn file
func _register_custom_control_in_config(ctrl_name: String, scene_path: String) -> void:
	var config = ConfigFile.new()
	var cfg_path = "res://addons/visual_gasic/custom_components.cfg"
	if FileAccess.file_exists(cfg_path):
		config.load(cfg_path)

	# Save as a custom component (enabled by default)
	var data := {
		"name": ctrl_name,
		"scene": scene_path,
		"icon": "Control",
		"class": "Control",
		"enabled": true,
		"category": "2D"
	}
	config.set_value("custom", ctrl_name, data)
	config.save(cfg_path)

## Called when a .tscn file is dragged from the FileSystem dock onto the form designer canvas.
## Auto-registers the scene as a custom component and refreshes the toolbox.
## @param scene_path: The res:// path of the dropped .tscn file
## @param control_name: The inferred control name (filename without extension)
func _on_fd_scene_file_dropped(scene_path: String, control_name: String) -> void:
	print("VisualGasic: Scene file dropped on canvas: ", scene_path, " → ", control_name)
	# Register in config if not already present
	_register_custom_control_in_config(control_name, scene_path)
	# Refresh toolbox so the new control appears
	_on_components_changed()
	# Generate a live preview for design-time rendering
	if _live_preview_mgr:
		_live_preview_mgr.register_control(control_name, scene_path)
	else:
		_generate_preview_for_custom_control(control_name, scene_path)

# =============================================================================
# THUMBNAIL / PREVIEW TEXTURE GENERATION
# =============================================================================

## Generates a design-time preview texture for a custom control by instantiating
## its .tscn in a hidden SubViewport, waiting one frame, then capturing the image.
## The resulting ImageTexture is passed to the C++ form designer for WYSIWYG rendering,
## and a 20×20 icon version is set on the toolbox button.
## @param ctrl_name: The custom control type name
## @param scene_path: Path to the .tscn file
func _generate_preview_for_custom_control(ctrl_name: String, scene_path: String) -> void:
	if not FileAccess.file_exists(scene_path):
		return

	var packed = load(scene_path)
	if not packed or not packed is PackedScene:
		return

	var instance = packed.instantiate()
	if not instance or not instance is Control:
		if instance:
			instance.queue_free()
		return

	# Create a SubViewport to render into
	var vp = SubViewport.new()
	vp.size = Vector2i(200, 150)  # Reasonable capture size
	vp.transparent_bg = true
	vp.render_target_update_mode = SubViewport.UPDATE_ONCE

	vp.add_child(instance)
	# Ensure the instance fills the viewport
	if instance is Control:
		instance.set_anchors_preset(Control.PRESET_FULL_RECT)

	# Add viewport to tree so it renders
	add_child(vp)

	# Wait two frames for rendering to complete, then capture
	await get_tree().process_frame
	await get_tree().process_frame

	var img: Image = vp.get_texture().get_image()
	if img and not img.is_empty():
		# Design-time preview texture (full size for canvas rendering)
		var preview_tex = ImageTexture.create_from_image(img)
		if _form_designer and _form_designer.has_method("set_control_preview_texture"):
			_form_designer.set_control_preview_texture(ctrl_name, preview_tex)

		# NOTE: We no longer overwrite the toolbox button icon here.
		# SVG icons from vb6_toolbox_icons.gd (or the _CustomControl gear
		# fallback) are set by _restyle_toolbox_buttons() and should not
		# be replaced by a blurry 20×20 scene capture.

	# Cleanup
	vp.remove_child(instance)
	instance.queue_free()
	remove_child(vp)
	vp.queue_free()

## Sets a custom icon on a toolbox button by name.
## @param tool_name: The toolbox button's node name
## @param icon: The texture to set as the icon
func _set_toolbox_button_icon(tool_name: String, icon: Texture2D) -> void:
	var real_toolbox = _get_toolbox_instance()
	if not real_toolbox:
		return
	for c in real_toolbox.get_children():
		if c is TabContainer:
			for tab_idx in range(c.get_tab_count()):
				var grid = c.get_child(tab_idx)
				if grid is GridContainer:
					for btn_idx in range(grid.get_child_count()):
						var btn = grid.get_child(btn_idx)
						if btn is Button and btn.name == tool_name:
							btn.icon = icon
							return

## Generates preview textures for all enabled custom components.
## Called after toolbox refresh to provide design-time rendering and toolbox icons.
func _generate_all_custom_previews() -> void:
	var ComponentsDialog = load("res://addons/visual_gasic/components_dialog.gd")
	var enabled = ComponentsDialog.load_enabled_components()
	for comp in enabled:
		var cname: String = comp["name"]
		var scene: String = comp.get("scene", "")
		# Only generate for non-builtin custom controls with a scene path
		if not comp.get("builtin", false) and not scene.is_empty():
			_generate_preview_for_custom_control(cname, scene)

## Callback when components are added/removed via the Components dialog.
## Clears custom tools and reloads only enabled ones.
func _on_components_changed():
	# Clear existing custom tools from toolbox
	var real_toolbox = _get_toolbox_instance()
	if real_toolbox:
		real_toolbox.clear_custom_tools()
	
	# Re-add the GDScript extended tools (FlexGrid, Form, etc.)
	_register_extended_tools()
	
	# Load enabled components from config
	_load_custom_components()
	
	# Re-apply VB6 icons and labels to the new buttons
	_restyle_toolbox_buttons()
	
	# Generate live previews for all custom components
	if _live_preview_mgr:
		_live_preview_mgr.register_all_enabled()
	else:
		_generate_all_custom_previews()

## Registers the GDScript-extended tools (not in C++ defaults)
func _register_extended_tools():
	# NOTE: VGComboBox, RadioButton, MenuBar, PictureButton, Line, DriveListBox
	# are registered by _load_custom_components() via the Components dialog.
	# Do NOT register them here to avoid duplicate toolbox buttons.
	if not _get_toolbox_instance():
		return  # C++ extension not loaded — skip silently
	register_tool("FlexGrid", "Tree", "Tree", "res://custom_widgets/FlexGrid.tscn")
	register_tool("Form", "Panel", "Window", "res://custom_widgets/Form.tscn")
	register_tool("Option", "CheckBox", "CheckBox", "res://custom_widgets/Option.tscn")
	register_tool("CommonDialog", "Control", "FileDialog", "res://custom_widgets/CommonDialog.tscn")
	register_tool("ColorBtn", "ColorPickerButton", "ColorPickerButton", "res://custom_widgets/ColorBtn.tscn")
	register_tool("Video", "VideoStreamPlayer", "VideoStreamPlayer", "res://custom_widgets/Video.tscn")
	register_tool("Viewport", "SubViewportContainer", "SubViewportContainer", "res://custom_widgets/Viewport.tscn")
	# Godot 3D native tools → _register_godot_native_tools()

## Register native Godot CanvasItem (2D) and Node3D toolbox entries.
func _register_godot_native_tools_on(tb) -> void:
	if not tb or not tb.has_method("add_tool"):
		return
	_VGGodotToolbox.register_all(func(name, godot_class, icon, scene_path, category, group):
		tb.add_tool(name, godot_class, icon, scene_path, category, group)
	)
	if tb.has_method("mark_defaults"):
		tb.mark_defaults()

func _register_godot_native_tools() -> void:
	var tb = _get_toolbox_instance()
	if tb:
		_register_godot_native_tools_on(tb)

## Loads enabled components from the config file and adds them to the toolbox.
func _load_custom_components():
	var ComponentsDialog = load("res://addons/visual_gasic/components_dialog.gd")
	var enabled = ComponentsDialog.load_enabled_components()

	# Collect existing tool names to avoid duplicates
	var existing_names := {}
	var real_toolbox = _get_toolbox_instance()
	if real_toolbox:
		for c in real_toolbox.get_children():
			if c is TabContainer:
				for tab_idx in range(c.get_tab_count()):
					var grid = c.get_child(tab_idx)
					if grid is GridContainer:
						for btn_idx in range(grid.get_child_count()):
							existing_names[grid.get_child(btn_idx).name] = true

	var added := 0
	for comp in enabled:
		var cname: String = comp["name"]
		if existing_names.has(cname):
			continue  # Already in toolbox
		register_tool(cname, comp["class"], comp.get("icon", "Control"), comp["scene"], comp.get("category", "2D"))
		added += 1

	print("VisualGasic: Loaded ", added, " custom/optional components (", enabled.size(), " enabled, ", enabled.size() - added, " already present)")


# =============================================================================
# HELPER LOADERS
# =============================================================================

## Loads and instantiates the Property Inspector panel.
## @returns: Inspector instance or null if not found
func loading_inspector():
	if FileAccess.file_exists("res://addons/visual_gasic/simple_inspector.gd"):
		var s = load("res://addons/visual_gasic/simple_inspector.gd")
		var inst = s.new()
		return inst
	return null

## Loads and instantiates the FileSystem Browser panel.
## @returns: VGFileSystemPanel instance or null if not found
func loading_file_browser():
	if FileAccess.file_exists("res://addons/visual_gasic/vg_file_browser.gd"):
		var s = load("res://addons/visual_gasic/vg_file_browser.gd")
		var inst = s.new()
		return inst
	return null

## Loads and instantiates the Hex Editor window.
## @returns: VGHexEditor instance or null if not found
func loading_hex_editor():
	if FileAccess.file_exists("res://addons/visual_gasic/vg_hex_editor.gd"):
		var s = load("res://addons/visual_gasic/vg_hex_editor.gd")
		var inst = s.new()
		return inst
	return null

## Loads and instantiates the Code Navigator panel.
## @returns: Navigator instance or null if not found
func loading_code_navigator():
	if FileAccess.file_exists("res://addons/visual_gasic/code_navigator.gd"):
		var s = load("res://addons/visual_gasic/code_navigator.gd")
		var inst = s.new()
		return inst
	return null

# =============================================================================
# TOOLBOX INITIALIZATION
# =============================================================================

## Post-initialization setup.
## Registers additional toolbox controls (beyond C++ defaults) and connects editor signals.
## NOTE: C++ toolbox already provides: Pointer, Picture, Label, TextBox, Button, CheckBox,
##       ComboBox, Frame, GroupBox, ListBox, TreeView, HScroll, VScroll, ProgressBar,
##       HSlider, VSlider, SpinBox, Shape, HLine, VLine, RichText, TextArea, TabStrip, Timer, Files
func _post_init():
	# Register extended components not in C++ toolbox
	_register_extended_tools()
	
	# Load custom/optional components from Components dialog config
	_load_custom_components()
	
	# Immediately restyle ALL toolbox buttons (including just-added custom ones)
	# This is the PRIMARY restyle; the deferred call in _setup_ide_split_ratios
	# acts as a backup after _apply_vb6_theme() reparents the toolbox.
	_restyle_toolbox_buttons()
	
	# Generate preview textures for custom controls (live animation)
	if _live_preview_mgr:
		_live_preview_mgr.register_all_enabled()
	else:
		call_deferred("_generate_all_custom_previews")
	
	# Connect to screen change signal
	main_screen_changed.connect(_on_main_screen_changed)
	
	# Connect to scene change (tab switch)
	scene_changed.connect(_on_scene_changed)
	
	# Fix nesting behavior by monitoring selection
	get_editor_interface().get_selection().selection_changed.connect(_on_selection_changed)
	
	# Hook into node_added to catch drops inside MenuBar and reparent them
	get_tree().node_added.connect(_on_node_added)

	# Enable always-on canvas input forwarding so _forward_canvas_gui_input
	# fires regardless of what _handles() returns. Without this, Godot only
	# calls _forward_canvas_gui_input when _handles() returns true for the
	# currently edited object — which is unreliable for our mixed use case.
	set_input_event_forwarding_always_enabled()

	call_deferred("_hook_scene_tree_double_click")

	print("VisualGasic: Initialized. Monitoring nesting & double-click events.")

## Called when the editor switches between 2D, 3D, Script, and AssetLib screens.
## Automatically switches toolbox tabs to show relevant controls.
## @param scene_root: The root node of the newly active scene
func _on_scene_changed(scene_root: Node):
	# Safety net: if Godot somehow opened a VG prototype scene (e.g. via
	# scene-tree right-click → Open), close it immediately and stay put.
	# The correct action (event wiring) is triggered via double-click in the
	# 2D canvas which goes through _forward_canvas_gui_input instead.
	if scene_root and scene_root.scene_file_path.contains("addons/visual_gasic/prototypes/"):
		print("[VG] Blocked accidental open of prototype scene: ", scene_root.scene_file_path)
		get_editor_interface().reload_scene_from_path(scene_root.scene_file_path)
		call_deferred("_close_prototype_scene_tab", scene_root.scene_file_path)
		return

	# Auto-refresh navigator when switching scenes
	var nav = _get_navigator()
	if nav:
		nav.refresh_objects()
	
	# Disable mouse input on any MenuBars in the scene (prevents drop interception)
	if scene_root:
		_disable_menubar_mouse_in_editor(scene_root)
		# Clear scene_file_path on any VG-placed controls that still link to prototypes.
		# This fixes nodes placed before the post-commit clear was introduced.
		_clear_prototype_scene_file_paths(scene_root)
	
	# If the Form Designer is visible, sync the newly active scene into it
	if _form_designer and is_instance_valid(_form_designer) and _form_designer.visible:
		_sync_scene_to_form_designer()

	# If the 2D editor is visible, sync it to the newly active scene tab
	if _showing_2d_view and is_instance_valid(_vg_2d_editor) and scene_root:
		var new_path: String = scene_root.scene_file_path
		if not new_path.is_empty() and new_path != _vg_2d_editor.get_scene_path():
			print("[VG-SYNC] scene_changed → loading '", new_path, "' into 2D editor")
			_vg_2d_editor.load_scene(new_path)

## Closes an editor tab for a prototype scene that was accidentally opened.
func _close_prototype_scene_tab(proto_path: String) -> void:
	# Discard the prototype scene without saving — it was never modified
	var ei = get_editor_interface()
	# Reloading is sufficient; Godot will have already switched back.
	# If the tab is still open, close it via reload (discards unsaved state).
	if ei.get_edited_scene_root() and ei.get_edited_scene_root().scene_file_path == proto_path:
		ei.reload_scene_from_path(proto_path)

## Determines if this plugin handles input for the given object.
## Returns true for:
## - Node objects: enables _forward_canvas_gui_input for 2D canvas interaction
##   (double-click event wiring, drag-drop, armed placement)
## - Texture2D: double-clicking a PNG opens VG's Sprite Editor
## @param object: The object being edited
## @returns: true if this plugin wants to handle input for this object
func _handles(object):
	if object is Texture2D:
		return true
	return false


## Called when the user double-clicks a resource that _handles() accepted.
## Routes image resources to the Sprite Editor.
func _edit(object):
	if object is Texture2D:
		var path: String = object.resource_path
		if not path.is_empty():
			open_sprite_editor(path)


## Public API: switch to the Sprite Editor and optionally open a file.
## Can be called by plugins (AGCK, etc.) via the host_plugin reference
## or via EditorInterface.get_base_control().get_meta("visual_gasic_plugin_instance").
func open_sprite_editor(path: String = "") -> void:
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null and is_instance_valid(_embedded_code_editor):
		code_edit = _embedded_code_editor.get_code_edit()
	_show_sprite_view()
	if code_edit and is_instance_valid(_vg_sprite_editor) \
			and _vg_sprite_editor.has_method("bind_code_edit_for_data_bridge"):
		_vg_sprite_editor.bind_code_edit_for_data_bridge(code_edit)
	if not path.is_empty() and is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.open_file(path)


## Open the full Sprite Editor bound to a labeled *Sprite Data block.
## Save writes palette indices back into the CodeEdit Data statements.
func open_sprite_data_editor(code_edit: CodeEdit, section: Dictionary) -> void:
	if code_edit == null or section.is_empty() or not is_instance_valid(_vg_sprite_editor):
		push_warning("VisualGasic: Open a valid Sprite Data block before opening the Sprite Editor.")
		return
	if _vg_sprite_editor.has_method("bind_code_edit_for_data_bridge"):
		_vg_sprite_editor.bind_code_edit_for_data_bridge(code_edit)
	if _vg_sprite_editor.open_sprite_data(code_edit, section):
		_show_sprite_view()


func _show_floating_sprite_editor() -> void:
	if not is_instance_valid(_vg_sprite_editor):
		push_warning("VisualGasic: Sprite Editor is unavailable.")
		return
	if not is_instance_valid(_vg_sprite_float):
		_vg_sprite_float = _create_floating_panel("Sprite Editor", Vector2(1000, 650))
		_vg_sprite_float.theme = get_editor_interface().get_base_control().get_theme()
		var background: StyleBoxFlat = _vg_sprite_float.get_theme_stylebox("panel").duplicate()
		background.bg_color = Color(0.12, 0.12, 0.14)
		_vg_sprite_float.add_theme_stylebox_override("panel", background)
		get_editor_interface().get_base_control().add_child(_vg_sprite_float)
		var workspace := _get_godot_script_workspace_rect()
		_vg_sprite_float.position = workspace.position
		_vg_sprite_float.size = workspace.size.max(Vector2(800, 500))
	var content: Control = _vg_sprite_float.get_meta("_content")
	if _vg_sprite_editor.get_parent() != content:
		_sprite_editor_mount = _vg_sprite_editor.get_parent()
		_vg_sprite_editor.reparent(content)
	_vg_sprite_editor.show()
	_vg_sprite_float.show()
	_vg_sprite_float.move_to_front()


func _restore_sprite_editor_mount() -> void:
	if is_instance_valid(_sprite_editor_mount) and is_instance_valid(_vg_sprite_editor):
		_vg_sprite_editor.reparent(_sprite_editor_mount)
		_vg_sprite_editor.hide()
	_sprite_editor_mount = null
	if is_instance_valid(_vg_sprite_float):
		_vg_sprite_float.hide()


func _on_sprite_data_edit_requested(section: Dictionary) -> void:
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null and is_instance_valid(_embedded_code_editor):
		code_edit = _embedded_code_editor.get_code_edit()
	open_sprite_data_editor(code_edit, section)


func open_vector_editor(path: String = "") -> void:
	_show_vector_view()
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null and is_instance_valid(_embedded_code_editor):
		code_edit = _embedded_code_editor.get_code_edit()
	if code_edit and is_instance_valid(_vg_vector_editor) \
			and _vg_vector_editor.has_method("bind_code_edit_for_data_bridge"):
		_vg_vector_editor.bind_code_edit_for_data_bridge(code_edit)
	if not path.is_empty() and is_instance_valid(_vg_vector_editor):
		_vg_vector_editor.open_file(path)


func open_vector_data_editor(code_edit: CodeEdit, section: Dictionary) -> void:
	if code_edit == null or section.is_empty() or not is_instance_valid(_vg_vector_editor):
		return
	_show_vector_view()
	if _vg_vector_editor.has_method("bind_code_edit_for_data_bridge"):
		_vg_vector_editor.bind_code_edit_for_data_bridge(code_edit)
	_vg_vector_editor.open_vector_data(code_edit, section)


func _on_vector_data_edit_requested(section: Dictionary) -> void:
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null and is_instance_valid(_embedded_code_editor):
		code_edit = _embedded_code_editor.get_code_edit()
	open_vector_data_editor(code_edit, section)


func open_grid_editor(ref: Dictionary) -> void:
	_show_grid_view()
	if is_instance_valid(_vg_grid_editor):
		_vg_grid_editor.open_ref(ref)


func _on_grid_editor_back_to_code() -> void:
	if _legacy_vg_ide_shell_is_active():
		_show_code_view()
	else:
		var p: String = ""
		if is_instance_valid(_embedded_code_editor):
			p = str(_embedded_code_editor.get_file_path())
		if not p.is_empty():
			_open_vg_script_in_editor(p, -1, true)
	_refresh_datafile_sidecar()


func _on_grid_editor_saved(_path: String) -> void:
	if is_instance_valid(_vg_file_browser):
		_vg_file_browser.refresh()
	_refresh_datafile_sidecar()


func _on_grid_editor_goto_source(file: String, line: int) -> void:
	if file.is_empty() or not is_instance_valid(_embedded_code_editor):
		return
	var res_path := file.replace("\\", "/")
	if res_path.begins_with("/"):
		var proj := ProjectSettings.globalize_path("res://")
		if res_path.begins_with(proj):
			res_path = "res://" + res_path.substr(proj.length())
	_open_vg_script_in_editor(res_path, line if line >= 0 else -1, true)


func _on_grid_source_fixes_applied(files: PackedStringArray) -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	call_deferred("_reload_vg_files_after_grid_fixes", files)


func _reload_vg_files_after_grid_fixes(files: PackedStringArray) -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var cur: String = _embedded_code_editor.get_file_path().replace("\\", "/")
	for raw in files:
		var p := str(raw).replace("\\", "/")
		if cur == p or cur.ends_with("/" + p.get_file()):
			_embedded_code_editor.load_file(cur)
			_refresh_datafile_sidecar()
			break


func _refresh_datafile_sidecar() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var rail = _embedded_code_editor.get_context_rail()
	if rail and rail.has_method("update_from_caret"):
		rail.update_from_caret()

## Intercepts canvas GUI input for:
## 1. Custom vg_control drag-drop handling (avoids MenuBar issues)
## 2. Double-click event handler generation
## @param event: The input event
## @returns: true if event was consumed
## Tracks canvas zoom level for Ctrl+Scroll
var _canvas_zoom: float = 1.0

## Locked control names — prevents dragging in the form designer
var _locked_controls: Dictionary = {}  # name -> true

## Dirty flag for unsaved form changes
var _form_dirty: bool = false

## Recent forms list (paths)
var _recent_forms: Array[String] = []
const MAX_RECENT_FORMS := 5

## Timer-based double-click detection for 2D canvas.
## Godot 4.6.1 does NOT forward double_click events to _forward_canvas_gui_input
## or _input() for the 2D viewport. But mouse presses ARE forwarded via
## set_input_event_forwarding_always_enabled(). Two rapid left-presses on the
## same selected Control node are detected in _forward_canvas_gui_input.
var _last_canvas_click_time: int = 0  # msec
var _last_canvas_click_node: Node = null
const _DOUBLE_CLICK_MS := 400

func _forward_canvas_gui_input(event):
	# ── UI Forms: armed placement — intercept left-click to place ──────────
	if _ui_forms_armed_type != "":
		if event is InputEventMouseButton and event.pressed:
			if event.button_index == MOUSE_BUTTON_LEFT:
				var godot_type := _ui_forms_armed_type
				_ui_forms_disarm()
				# MUST defer — adding children to the scene tree during input dispatch
				# violates Godot 4.6.1's thread-group rules and causes SIGSEGV via
				# "The caller thread can't call propagate_notification()".
				call_deferred("_ui_forms_place_at_screen", godot_type, event.position)
				return true
			elif event.button_index == MOUSE_BUTTON_RIGHT:
				_ui_forms_disarm()
				return true
		if event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
			_ui_forms_disarm()
			return true
		return false

	# ── VG Ctrl: armed prototype placement — intercept left-click ───────────
	if _vg_ctrl_armed_path != "":
		if event is InputEventMouseButton and event.pressed:
			if event.button_index == MOUSE_BUTTON_LEFT:
				var proto_path := _vg_ctrl_armed_path
				_vg_ctrl_disarm()
				# Fake drop_data so _handle_vg_drop_delayed applies VB6 naming + theme.
				var world_pos := _ui_forms_screen_to_world(event.position)
				call_deferred("_handle_vg_drop_delayed", {
					"type": "vg_control",
					"scene_path": proto_path,
					"drop_position": world_pos,
				})
				return true
			elif event.button_index == MOUSE_BUTTON_RIGHT:
				_vg_ctrl_disarm()
				return true
		if event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
			_vg_ctrl_disarm()
			return true
		return false

	# ── Ctrl+Arrow: nudge selected control by 1 pixel (ignoring snap) ──
	if event is InputEventKey and event.pressed and event.ctrl_pressed and not event.shift_pressed:
		var nudge := Vector2.ZERO
		match event.keycode:
			KEY_UP:    nudge = Vector2(0, -1)
			KEY_DOWN:  nudge = Vector2(0,  1)
			KEY_LEFT:  nudge = Vector2(-1, 0)
			KEY_RIGHT: nudge = Vector2( 1, 0)
		if nudge != Vector2.ZERO and _form_designer:
			_form_designer.nudge_selected(nudge)
			return true

	# ── Shift+Ctrl+Arrow: nudge by grid size ──
	if event is InputEventKey and event.pressed and event.ctrl_pressed and event.shift_pressed:
		var nudge := Vector2.ZERO
		var grid := 8
		if _form_designer and _form_designer.has_method("get_grid_size"):
			grid = _form_designer.get_grid_size()
		match event.keycode:
			KEY_UP:    nudge = Vector2(0, -grid)
			KEY_DOWN:  nudge = Vector2(0,  grid)
			KEY_LEFT:  nudge = Vector2(-grid, 0)
			KEY_RIGHT: nudge = Vector2( grid, 0)
		if nudge != Vector2.ZERO and _form_designer:
			_form_designer.nudge_selected(nudge)
			return true

	# ── Ctrl+Scroll: canvas zoom (legacy C++ form designer only) ──
	# Guarded so it never consumes Godot's native 2D zoom when the mothballed
	# VB6 form designer isn't the active surface.
	if event is InputEventMouseButton and event.ctrl_pressed and is_instance_valid(_form_designer):
		if event.button_index == MOUSE_BUTTON_WHEEL_UP and event.pressed:
			_canvas_zoom = clampf(_canvas_zoom + 0.1, 0.25, 4.0)
			_apply_canvas_zoom()
			return true
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN and event.pressed:
			_canvas_zoom = clampf(_canvas_zoom - 0.1, 0.25, 4.0)
			_apply_canvas_zoom()
			return true

	# Handle mouse button events for vg_control drag-drop.
	# NOTE: double-click detection lives ONLY in _on_canvas_viewport_gui_input()
	# (hooked directly to the canvas viewport's gui_input signal). Doing it here as
	# well would mutate the shared _last_canvas_click_* state and cause false/again
	# double-clicks. This handler now only finalizes toolbox drag-drops.
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_LEFT:
			if not event.pressed:
				# Mouse released - check if we have active vg_control drag from C++ toolbox
				if Engine.has_meta("_vg_active_drag"):
					var drag_data = Engine.get_meta("_vg_active_drag")
					if drag_data is Dictionary and drag_data.get("type") == "vg_control":
						var result = _handle_vg_control_drop(event.position, drag_data)
						Engine.remove_meta("_vg_active_drag")
						if result:
							return true
	
	return false

## Apply zoom level to the canvas viewport
func _apply_canvas_zoom() -> void:
	var viewport = get_editor_interface().get_editor_viewport_2d()
	if viewport:
		var xform = viewport.get_canvas_transform()
		xform = Transform2D(0.0, Vector2(_canvas_zoom, _canvas_zoom), 0.0, xform.origin)
		# Note: The 2D editor manages its own transform; we update the status bar
	_update_status_bar()

## Handles dropping a vg_control onto the 2D canvas.
## Computes form-local position and delegates to _handle_vg_drop_delayed.
## @param canvas_pos: The position in the canvas where drop occurred
## @param drag_data: The drag data dictionary from C++ toolbox
## @returns: true if drop was handled
func _handle_vg_control_drop(canvas_pos: Vector2, drag_data: Dictionary) -> bool:
	var root = get_editor_interface().get_edited_scene_root()
	if not root:
		return false
	
	# Transform canvas viewport position to form-local coordinates
	var viewport = get_editor_interface().get_editor_viewport_2d()
	if viewport:
		var canvas_xform = viewport.get_canvas_transform()
		var world_pos = canvas_xform.affine_inverse() * canvas_pos
		var form_offset = Vector2.ZERO
		if root is Window:
			form_offset = Vector2(root.position)
		elif root is Control:
			form_offset = root.position
		drag_data["drop_position"] = (world_pos - form_offset).snapped(Vector2(8, 8))
	else:
		drag_data["drop_position"] = canvas_pos.snapped(Vector2(8, 8))
	
	_handle_vg_drop_delayed(drag_data)
	return true

## Checks if a double-click should wire a VB6 event handler.
## Called from _input() to intercept double-clicks that CanvasItemEditor
## would otherwise consume (preventing _forward_canvas_gui_input from seeing them).
## Returns true if an event was wired (caller should consume the input event).
## Identical to the "Wire Event" right-click menu action.
func _try_wire_event_on_double_click() -> bool:
	# Must have exactly one selected node
	var sel = get_editor_interface().get_selection().get_selected_nodes()
	if sel.size() != 1:
		return false
	var node = sel[0]
	# Only intercept for Controls (Button, Label, etc.) — not Camera2D, Sprite, etc.
	if not (node is Control):
		return false
	# Don't intercept if the node IS the scene root
	var root = get_editor_interface().get_edited_scene_root()
	if node == root:
		return false
	# Don't intercept if a text field has focus (user is typing, not clicking viewport)
	var focused = get_viewport().gui_get_focus_owner()
	if focused is LineEdit or focused is TextEdit or focused is CodeEdit:
		return false
	print("[VG-DBL] _input double-click → wiring event for: ", node.name)
	_generate_event_handler(node)
	return true

## Generates an event handler for the given node.
## Creates or opens the .vg script and inserts a Sub based on node type:
## - Button: NodeName_Click()
## - LineEdit/TextEdit: NodeName_Change()
## - Slider/ScrollBar: NodeName_Change()
## @param node: The control node to generate a handler for
func _generate_event_handler(node):
	print("VisualGasic: Event Gen Request for " + node.name)
	var sub_suffix := ""
	var sub_params := ""  # VB6-style parameter list for the Sub signature

	# Godot native toolbox nodes (CPUParticles2D, Area2D, Camera2D, …) use the
	# same event catalog as the procedure dropdown — never fall back to Click.
	if not VGIntelliSense.has_catalog_events_for_node(node):
		# Game UI prototype controls with custom signals (no catalog entry).
		var ctrl_script = node.get_script()
		if ctrl_script and not (node is BaseButton or node is LineEdit or node is TextEdit or node is ScrollBar or node is Slider):
			var sig_list = ctrl_script.get_script_signal_list()
			if sig_list.size() > 0:
				var best_sig = null
				for sig in sig_list:
					if sig.has("args") and sig["args"].size() > 0:
						best_sig = sig
						break
				if best_sig == null:
					best_sig = sig_list[0]
				sub_suffix = best_sig["name"]
				if best_sig.has("args") and best_sig["args"].size() > 0:
					var parts: PackedStringArray = []
					for arg in best_sig["args"]:
						var vb_type = _godot_type_to_vb6(arg.get("type", 0))
						parts.append(arg["name"] + " As " + vb_type)
					sub_params = ", ".join(parts)

	if sub_suffix.is_empty():
		sub_suffix = VGIntelliSense.get_default_event_for_node(node)
		sub_params = _ECE_SCRIPT._get_event_params(sub_suffix)

	var root = get_editor_interface().get_edited_scene_root()
	if not root: 
		printerr("VisualGasic: No active scene root. Save the scene first.")
		return
		
	var scene_path = root.scene_file_path
	if scene_path.is_empty():
		# Scene hasn't been saved yet — just set the path so we can compute the
		# .vg filename. DO NOT call save_scene() or ResourceSaver here — any scene
		# modification during the wiring flow corrupts the root's state and breaks
		# all subsequent placements (even Godot's own controls fail).
		# The scene will be saved when the user presses Ctrl+S or Godot auto-saves.
		var auto_name = root.name if not root.name.is_empty() else "Form1"
		scene_path = "res://" + auto_name + ".tscn"
		root.scene_file_path = scene_path
		print("VisualGasic: Set scene path to ", scene_path, " for code generation")
	
	var vg_path := _get_vg_path_from_tscn(scene_path)
	if vg_path.is_empty():
		vg_path = scene_path.get_basename() + ".vg"

	print("VisualGasic: Targeting Script " + vg_path)

	# Create file if missing
	if not FileAccess.file_exists(vg_path):
		var f = FileAccess.open(vg_path, FileAccess.WRITE)
		f.store_string("' Visual Gasic Form Script\nOption Explicit\n\n")
		f.close()
		print("VisualGasic: Created new script file.")
		get_editor_interface().get_resource_filesystem().scan()

	var sub_name: String = str(node.name) + "_" + sub_suffix
	var tscn_method := _get_tscn_connection_method(scene_path, node.name)
	if not tscn_method.is_empty():
		sub_name = tscn_method

	if is_instance_valid(_embedded_code_editor):
		_open_in_embedded_editor(vg_path, sub_name, sub_params)
		_feed_control_names_to_editor()
		var resolved_event := sub_suffix
		if sub_name.begins_with(node.name + "_"):
			resolved_event = sub_name.substr(node.name.length() + 1)
		if _embedded_code_editor.has_method("select_object_and_event"):
			_embedded_code_editor.select_object_and_event.call_deferred(node.name, resolved_event)
	else:
		_open_and_inject(vg_path, node.name, sub_suffix, sub_params)

## Converts Godot Variant.Type id to a VB6-style type name for Sub parameters.
func _godot_type_to_vb6(type_id: int) -> String:
	match type_id:
		TYPE_BOOL: return "Boolean"
		TYPE_INT: return "Integer"
		TYPE_FLOAT: return "Double"
		TYPE_STRING: return "String"
		_: return "Variant"

## Opens the script file and injects the event handler code.
## Uses deferred polling to wait for filesystem scan completion.
## @param path: Path to the .vg script file
## @param obj: Name of the control (e.g., "Button1")
## @param event: Event suffix (e.g., "Click", "Change")
## @param params: VB6-style parameter list (e.g., "index As Integer")
func _open_and_inject(path: String, obj: String, event: String, params: String = ""):
	# We rely on async scan, but we can't block here easily.
	_poll_for_inject.call_deferred(path, obj, event, 0, params)

## Polls for script resource availability and injects event handler code.
## Retries up to 20 times (2 seconds) waiting for filesystem scan.
## @param path: Path to the .vg script file
## @param obj: Name of the control
## @param event: Event suffix
## @param attempts: Current retry count
## @param params: VB6-style parameter list (e.g., "index As Integer")
func _poll_for_inject(path: String, obj: String, event: String, attempts: int, params: String = ""):
	# Max retries: 20 * 0.1s = 2 seconds
	if attempts > 20:
		printerr("VisualGasic: Timeout waiting for script resource. Opening externally.")
		OS.shell_open(ProjectSettings.globalize_path(path))
		return
		
	if ResourceLoader.exists(path):
		var res = load(path)
		if res:
			# DO NOT modify the scene root here (no set_script, no save_scene).
			# Any modification to the edited scene root during the wiring flow
			# corrupts its state — even Godot's own controls can't be placed
			# afterward. The VG runtime finds scripts by naming convention
			# (same basename as the .tscn), so attachment is not required.
			var root = get_editor_interface().get_edited_scene_root()
			
			# Pre-populate the navigator cache while scene root is still valid,
			# then switch screens. After the switch, schedule the dropdown selection
			# deferred so it runs AFTER _on_main_screen_changed's refresh fires.
			var nav = _get_navigator()
			if is_instance_valid(nav):
				if nav.has_method("set_cached_controls_from_scene") and root:
					nav.set_cached_controls_from_scene(root)

			# Open in Editor — switch to Script view
			get_editor_interface().edit_resource(res)
			# Switch to the Script editor screen so the CodeEdit is visible
			EditorInterface.set_main_screen_editor("Script")
			print("VisualGasic: Opened script in Godot Editor -> " + path)

			# Select the dropdown AFTER the screen switch so _pending_obj is still
			# set when _on_main_screen_changed's deferred refreshes fire.
			if is_instance_valid(nav) and nav.has_method("select_object_and_event"):
				nav.select_object_and_event.call_deferred(obj, event)
			
			# INJECT CODE INTO BUFFER
			var sub_name = "Sub " + obj + "_" + event
			var param_str = "(" + params + ")" if not params.is_empty() else "()"
			var script_editor = get_editor_interface().get_script_editor()
			var current_editor = script_editor.get_current_editor()
			
			if current_editor:
				var code_edit = current_editor.get_base_editor()
				if code_edit:
					var text = code_edit.text
					
					if text.find(sub_name) == -1:
						# Generate event handler stub with correct parameter signature
						var new_code = "\n" + sub_name + param_str + "\n    \nEnd Sub\n"
						code_edit.text += new_code
						text = code_edit.text # Refresh for search
					
					# Navigate to the Sub body line (the blank line inside the Sub)
					var lines = text.split("\n")
					for i in lines.size():
						if lines[i].strip_edges().begins_with(sub_name):
							# Position caret on the line INSIDE the Sub body
							var body_line = i + 1
							code_edit.set_caret_line(body_line)
							code_edit.set_caret_column(4)
							break
					
					# Deferred scroll — wait for the editor to finish layout
					_deferred_scroll_to_caret.call_deferred(code_edit)

			return  # Injection complete — do not retry
	else:
		await get_tree().create_timer(0.1).timeout
		_poll_for_inject(path, obj, event, attempts + 1, params)

## Deferred helper: scrolls the CodeEdit viewport to the caret position.
## Uses a short timer to let the Script editor fully lay out after a screen switch,
## then centers the viewport on the caret and grabs focus.
func _deferred_scroll_to_caret(code_edit: CodeEdit) -> void:
	if not is_instance_valid(code_edit):
		return
	# Wait for the Script editor to finish its layout after the screen switch.
	# A single call_deferred is too early — the editor needs ~150ms to resize.
	var timer = get_tree().create_timer(0.15)
	await timer.timeout
	if is_instance_valid(code_edit):
		code_edit.center_viewport_to_caret()
		code_edit.grab_focus()
		# Second pass after another short delay for robustness
		var timer2 = get_tree().create_timer(0.15)
		await timer2.timeout
		if is_instance_valid(code_edit):
			code_edit.center_viewport_to_caret()

## Called when the main editor screen changes (2D, 3D, Script, AssetLib).
## Switches toolbox tab to match the current view.
## Also: if Form Designer mode is active and user clicked a different screen,
## deactivate Form Designer (like switching away from any main screen).
## @param screen_name: Name of the screen ("2D", "3D", "Script", etc.)
func _on_main_screen_changed(screen_name: String):
	_current_main_screen = screen_name
	if _use_legacy_vg_ide_main_screen():
		if _vg_workspace_session_active and screen_name != _get_plugin_name():
			_hide_vg_script_workspace()
		elif screen_name == _get_plugin_name():
			_sync_vg_ui_forms_toggle_button(true)
		elif not _vg_workspace_session_active:
			_sync_vg_ui_forms_toggle_button(false)
	# ── Handle pending Form Designer → Godot reload ──
	# _make_visible(false) saved the .tscn but couldn't reload because
	# Godot was mid-scene-transition (is_changing_scene() == true).
	# Now the transition is complete, so the reload will actually work.
	if not _pending_reload_path.is_empty():
		var reload_path = _pending_reload_path
		_pending_reload_path = ""
		print("[VG-SYNC] main_screen_changed('", screen_name, "') → reloading '", reload_path, "'")
		_force_godot_scene_reload(reload_path)
	# VB6 mode is STICKY — it stays active when switching between
	# Form Designer / 2D / Script / 3D.  Only the explicit
	# "Toggle VG IDE Layout" menu item deactivates it.
	# This keeps Toolbox, Properties, and Project Explorer docked.
	
	var real_toolbox = _get_toolbox_instance()
	if real_toolbox:
		var tabs = null
		# Find the TabContainer (should be the first child if C++ constructor is correct)
		for c in real_toolbox.get_children():
			if c is TabContainer:
				tabs = c
				break
		
		if tabs:
			# Check if the current form is Game UI mode
			if _form_designer and _form_designer.has_method("get_game_ui_mode") and _form_designer.get_game_ui_mode():
				tabs.current_tab = TOOLBOX_TAB_GAME_UI
			elif screen_name == "3D":
				tabs.current_tab = TOOLBOX_TAB_GODOT_3D
			elif screen_name == "2D":
				tabs.current_tab = TOOLBOX_TAB_GODOT_2D
			elif screen_name == _get_plugin_name() or screen_name == "VisualGasic" or screen_name == "VB6":
				tabs.current_tab = TOOLBOX_TAB_VG_FORMS
	
	# Update Code Navigator on Screen Change (e.g. entering Script view)
	var nav = _get_navigator()
	if nav:
		nav.refresh_objects()
		# Deferred retry: get_current_script() may be null mid-transition.
		# 0.5s later the script editor is stable and returns the correct path.
		get_tree().create_timer(0.5).timeout.connect(nav.refresh_objects)

	# Refresh Project Explorer on screen change
	if _project_explorer and is_instance_valid(_project_explorer) and _project_explorer.visible:
		_project_explorer.refresh()

	call_deferred("_sync_bottom_panel_mount")
	call_deferred("_sync_floating_vg_code_editor_from_script_tab")

	# Throttle live previews when Form Designer is not the active screen
	if _live_preview_mgr:
		var is_form_screen := (screen_name == "VisualGasic" or screen_name == "VB6")
		_live_preview_mgr.set_frozen(not is_form_screen)
		_live_preview_mgr.set_focused(is_form_screen)

## Sets up the toolbox control palette.
## Instantiates the C++ VisualGasicToolbox class if available,
## otherwise shows an error message.
func setup_toolbox():
	if ClassDB.class_exists("VisualGasicToolbox"):
		var real_toolbox = ClassDB.instantiate("VisualGasicToolbox")
		real_toolbox.size_flags_vertical = Control.SIZE_EXPAND_FILL
		real_toolbox.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		# No minimum size - let the dock be resizable
		real_toolbox.visible = true
		toolbox.add_child(real_toolbox)
		# Wire tool_selected signal → FormDesigner active tool
		if real_toolbox.has_signal("tool_selected"):
			real_toolbox.tool_selected.connect(_on_toolbox_tool_selected)
			print("VisualGasic: Toolbox tool_selected signal connected")
		# Register the GDScript-only "extras" — modern controls + game UI
		# progress styles. Done after the C++ defaults so they slot in
		# cleanly without a recompile.
		_register_extra_tools()
		_register_godot_native_tools()
		# Wrap each tab's GridContainer in a ScrollContainer so the tool
		# list can scroll vertically when the panel is shorter than its
		# content.  Deferred so the nodes are in the scene tree first.
		call_deferred("_wrap_toolbox_grids_in_scroll")
	else:
		var err = Label.new()
		err.text = "VisualGasicToolbox Missing!"
		toolbox.add_child(err)
		
	# Fallback/Additional Logic if needed
	pass


## Register the GDScript-only modern controls and game UI progress styles.
## Standard controls (2D) cover gaps in classic VB6 / Godot palettes that
## modern apps expect. Game UI bars are kept in their own tab so the eye
## clutter doesn't bleed into regular OS-style forms.
func _register_extra_tools() -> void:
	var rt = _get_toolbox_instance()
	if rt == null:
		return
	# ── Standard controls (2D tab) ─────────────────────────────────
	rt.add_tool("Spinner",          "Control",          "ProgressBar",       "res://addons/visual_gasic/prototypes/Spinner.tscn")
	rt.add_tool("BusyDots",         "Control",          "ProgressBar",       "res://addons/visual_gasic/prototypes/BusyDots.tscn")
	rt.add_tool("ToggleSwitch",     "Control",          "CheckBox",          "res://addons/visual_gasic/prototypes/ToggleSwitch.tscn")
	rt.add_tool("ColorPicker",      "ColorPickerButton","ColorPickerButton", "res://addons/visual_gasic/prototypes/ColorPickerButton.tscn")
	rt.add_tool("LinkButton",       "LinkButton",       "LinkButton",        "res://addons/visual_gasic/prototypes/LinkButton.tscn")
	rt.add_tool("HSplit",           "HSplitContainer",  "HSplitContainer",   "res://addons/visual_gasic/prototypes/HSplit.tscn")
	rt.add_tool("VSplit",           "VSplitContainer",  "VSplitContainer",   "res://addons/visual_gasic/prototypes/VSplit.tscn")
	rt.add_tool("VideoPlayer",      "VideoStreamPlayer","VideoStreamPlayer", "res://addons/visual_gasic/prototypes/VideoPlayer.tscn")
	rt.add_tool("Expander",         "VBoxContainer",    "VBoxContainer",     "res://addons/visual_gasic/prototypes/Expander.tscn")
	rt.add_tool("Breadcrumbs",      "HBoxContainer",    "HBoxContainer",     "res://addons/visual_gasic/prototypes/Breadcrumbs.tscn")
	# ── Game UI progress styles + badge (Game UI tab) ──────────────
	rt.add_tool("PixelProgressBar",     "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/PixelProgressBar.tscn",     "Game UI")
	rt.add_tool("SegmentedProgressBar", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/SegmentedProgressBar.tscn", "Game UI")
	rt.add_tool("RetroLifeBar",         "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/RetroLifeBar.tscn",         "Game UI")
	rt.add_tool("CircularProgress",     "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/CircularProgress.tscn",     "Game UI")
	rt.add_tool("Badge",                "Control", "Label",       "res://addons/visual_gasic/prototypes/game_ui/Badge.tscn",                "Game UI")
	# Re-mark defaults so clear_custom_tools() preserves these too.
	if rt.has_method("mark_defaults"):
		rt.mark_defaults()

## Sets up a right-click context menu on the Toolbox with "Components..." shortcut.
## This mirrors VB6's toolbox behavior where right-clicking opens the Components dialog.
func _setup_toolbox_context_menu():
	if not toolbox:
		return
	
	var popup = PopupMenu.new()
	popup.name = "ToolboxContextMenu"
	popup.add_item("Components...", 0)
	popup.add_separator()
	popup.add_item("Add Tab...", 1)
	_style_popup_menu(popup)
	popup.id_pressed.connect(func(id):
		match id:
			0: _on_components()
			1: pass  # Future: Add custom toolbox tab
	)
	toolbox.add_child(popup)
	
	# Connect right-click on the toolbox container
	toolbox.gui_input.connect(func(event):
		if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
			popup.position = Vector2i(DisplayServer.mouse_get_position())
			popup.popup()
	)

## Registers a tool in the toolbox control palette.
## @param name: Display name in the toolbox (e.g., "Button", "TextEdit")
## @param create_class: Godot class to instantiate when dropped
## @param icon_name: Icon to display (usually same as create_class)
## @param scene_path: Optional .tscn scene to instantiate instead
## @param category: Toolbox tab category ("2D" or "3D")
func register_tool(name: String, create_class: String, icon_name: String = "", scene_path: String = "", category: String = "2D", subcategory: String = ""):
	var real_toolbox = _get_toolbox_instance()
	if real_toolbox:
		real_toolbox.add_tool(name, create_class, icon_name, scene_path, category, subcategory)

## Gets the C++ VisualGasicToolbox instance from the toolbox container.
## @returns: The toolbox instance or null if not found
func _get_toolbox_instance():
	if toolbox:
		for c in toolbox.get_children():
			if c.get_class() == "VisualGasicToolbox":
				return c
	return null

## Wraps each tab's GridContainer inside the VisualGasicToolbox in a
## ScrollContainer so the tool list scrolls vertically when the panel is
## shorter than its content.  Godot 2D/3D tabs use nested sub-tabs; each
## sub-tab grid gets its own scroll area.
func _wrap_toolbox_grids_in_scroll() -> void:
	var tb = _get_toolbox_instance()
	if tb == null:
		return
	var tab_container: TabContainer = null
	for c in tb.get_children():
		if c is TabContainer:
			tab_container = c
			break
	if tab_container == null:
		return
	for c in tab_container.get_children():
		if c is GridContainer:
			_wrap_single_toolbox_grid(tab_container, c)
		elif c is TabContainer:
			_wrap_nested_toolbox_subtabs(c as TabContainer)
	_restyle_toolbox_buttons()

func _wrap_single_toolbox_grid(tab_container: TabContainer, grid: GridContainer) -> void:
	if grid.get_parent() is ScrollContainer:
		return
	var idx: int = grid.get_index()
	var tab_title: String = tab_container.get_tab_title(idx)
	var scroll := ScrollContainer.new()
	scroll.name = grid.name
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_SHOW_NEVER
	scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO
	tab_container.remove_child(grid)
	grid.show()
	grid.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	grid.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	scroll.add_child(grid)
	tab_container.add_child(scroll)
	tab_container.move_child(scroll, idx)
	tab_container.set_tab_title(idx, tab_title)
	_style_toolbox_scroll(scroll)

func _wrap_nested_toolbox_subtabs(sub_tabs: TabContainer) -> void:
	for i in sub_tabs.get_tab_count():
		var grid = sub_tabs.get_tab_control(i)
		if grid is GridContainer:
			_wrap_single_toolbox_grid(sub_tabs, grid)

## Applies visible scrollbar styling to a toolbox ScrollContainer.
## The editor theme's default grabber StyleBox is near-transparent —
## the track is visible but the thumb is not.  Override grabber,
## grabber_highlight and grabber_pressed with opaque StyleBoxFlats.
## See gdscript_landmines.md § "ScrollContainer grabber invisible".
func _style_toolbox_scroll(sc: ScrollContainer) -> void:
	if not is_instance_valid(sc):
		return
	var track := StyleBoxFlat.new()
	track.bg_color = Color(0.12, 0.12, 0.15)
	track.set_corner_radius_all(2)
	var grab := StyleBoxFlat.new()
	grab.bg_color = Color(0.50, 0.50, 0.60)
	grab.set_corner_radius_all(3)
	grab.content_margin_left = 2; grab.content_margin_right = 2
	grab.content_margin_top = 2;  grab.content_margin_bottom = 2
	var grab_hi: StyleBoxFlat = grab.duplicate()
	grab_hi.bg_color = Color(0.65, 0.65, 0.78)
	var grab_pr: StyleBoxFlat = grab.duplicate()
	grab_pr.bg_color = Color(0.80, 0.80, 0.92)
	for bar in [sc.get_v_scroll_bar(), sc.get_h_scroll_bar()]:
		if bar == null:
			continue
		bar.add_theme_stylebox_override("scroll", track)
		bar.add_theme_stylebox_override("scroll_focus", track)
		bar.add_theme_stylebox_override("grabber", grab)
		bar.add_theme_stylebox_override("grabber_highlight", grab_hi)
		bar.add_theme_stylebox_override("grabber_pressed", grab_pr)
		if bar is VScrollBar:
			bar.custom_minimum_size.x = 12
		elif bar is HScrollBar:
			bar.custom_minimum_size.y = 12

## Disables mouse input on all MenuBars in a scene tree.
## This prevents MenuBars from intercepting editor drag-drop operations.
## Called when a scene is opened for editing.
## @param root: The root node to search from
func _disable_menubar_mouse_in_editor(root: Node):
	if not root:
		return
	# Find all MenuBars in the scene
	_find_and_disable_menubars(root)

## Clears scene_file_path on any VG controls whose path still points to a prototype
## .tscn inside the plugin. Called on scene load to fix nodes placed before the
## post-commit clear was introduced (those would still open a new Godot session
## on double-click via Godot's native subscene-open handler).
func _clear_prototype_scene_file_paths(root: Node) -> void:
	for child in root.get_children():
		if child is Control and child.scene_file_path.contains("addons/visual_gasic/prototypes/"):
			child.scene_file_path = ""

## Recursively finds MenuBars and disables their mouse input.
## @param node: Current node to check
func _find_and_disable_menubars(node: Node):
	if node is MenuBar:
		# Disable mouse input on MenuBar and all its children
		_set_mouse_filter_recursive(node, Control.MOUSE_FILTER_IGNORE)
	# Check children
	for child in node.get_children():
		_find_and_disable_menubars(child)

## Recursively sets mouse_filter on a Control and all its Control children.
## @param node: The node to modify
## @param filter: The mouse filter to set
func _set_mouse_filter_recursive(node: Node, filter: Control.MouseFilter):
	if node is Control:
		node.mouse_filter = filter
	for child in node.get_children():
		_set_mouse_filter_recursive(child, filter)

# =============================================================================
# NODE ADDED HANDLER (Early MenuBar detection)
# =============================================================================

## Called when ANY node is added to the scene tree.
## This catches drops inside MenuBar BEFORE owner is set, preventing errors.
## Only redirects user controls (Button, Label, etc.) - NOT PopupMenu or internal nodes.
## @param node: The node that was added
func _on_node_added(node: Node):
	# Only process in editor
	if not Engine.is_editor_hint():
		return
	
	# Skip invalid nodes
	if not is_instance_valid(node):
		return
	
	# Skip internal nodes (start with _ or @)
	var node_name = node.name
	if node_name.begins_with("_") or node_name.begins_with("@"):
		return
	
	# Skip PopupMenu and its children - these are LEGITIMATE MenuBar children
	if node is PopupMenu:
		return
	
	# Check if node is inside a PopupMenu (internal components) - skip those
	var parent = node.get_parent()
	if not parent:
		return
	if parent is PopupMenu:
		return
	
	# Only process common VB6-style controls that could be accidentally dropped
	var is_user_control = (
		node is Button or
		node is Label or
		node is LineEdit or
		node is TextEdit or
		node is CheckBox or
		node is CheckButton or
		node is ProgressBar or
		node is SpinBox or
		node is HSlider or
		node is VSlider or
		node is Panel or
		node is TextureRect or
		node is ColorRect
	)
	
	if not is_user_control:
		return
	
	# Walk up to check if parent is inside a MenuBar
	var check_node = parent
	var root = get_editor_interface().get_edited_scene_root()
	if not root:
		return
	
	var is_inside_menubar = false
	while check_node and check_node != root:
		if check_node is MenuBar:
			is_inside_menubar = true
			break
		check_node = check_node.get_parent()
	
	if is_inside_menubar:
		# This is a user control dropped inside MenuBar - reparent IMMEDIATELY
		# We MUST do this before the editor tries to set owner, which would fail
		print("VisualGasic: Redirecting user control from MenuBar: ", node.name)
		_immediate_reparent_to_root(node, root)

## Immediate reparenting for nodes dropped in wrong places like MenuBar.
## Must be called synchronously during node_added to prevent owner errors.
## @param node: The node to reparent
## @param root: The scene root to reparent to
func _immediate_reparent_to_root(node: Node, root: Node):
	if not is_instance_valid(node) or not is_instance_valid(root):
		return
	
	var parent = node.get_parent()
	if not parent or parent == root:
		return  # Already at root or no parent
	
	var node_pos = Vector2.ZERO
	if node is Control:
		node_pos = node.position
	
	print("VisualGasic: Reparenting ", node.name, " from ", parent.name, " to ", root.name)
	
	# Remove from bad parent and add to root
	parent.remove_child(node)
	root.add_child(node)
	node.owner = root
	
	# Restore position (relative to root now)
	if node is Control:
		node.position = node_pos
	
	# Select the reparented node on next frame
	call_deferred("_select_node", node)

## Selects a node in the editor (deferred to avoid conflicts)
func _select_node(node: Node):
	if is_instance_valid(node):
		get_editor_interface().get_selection().clear()
		get_editor_interface().get_selection().add_node(node)

## Deferred reparenting to avoid issues during node_added signal.
## @param node: The node to reparent
## @param root: The scene root to reparent to
func _deferred_reparent_to_root(node: Node, root: Node):
	if not is_instance_valid(node) or not is_instance_valid(root):
		return
	if not node.is_inside_tree():
		return
	
	var parent = node.get_parent()
	if parent == root:
		return  # Already at root
	
	var global_pos = Vector2.ZERO
	if node is Control:
		global_pos = node.global_position
	
	print("VisualGasic: Reparenting ", node.name, " from ", parent.name, " to ", root.name)
	
	parent.remove_child(node)
	root.add_child(node)
	node.owner = root
	
	if node is Control and global_pos != Vector2.ZERO:
		node.global_position = global_pos
	
	# Select the reparented node
	get_editor_interface().get_selection().clear()
	get_editor_interface().get_selection().add_node(node)


# =============================================================================
# SELECTION & NESTING MANAGEMENT
# =============================================================================

## Hooks into the Scene Tree dock's internal Tree widget to intercept
## item_activated (double-click). This is more reliable than
## _forward_canvas_gui_input for double-clicks because CanvasItemEditor
## may consume the event before forwarding to plugins.
var _scene_tree_dock_tree: Tree = null

func _hook_scene_tree_double_click() -> void:
	# ── Strategy 1: Hook the Scene Tree dock's Tree widget ──
	var base = get_editor_interface().get_base_control()
	var tree = _find_scene_tree_widget(base)
	if tree:
		_scene_tree_dock_tree = tree
		if not tree.item_activated.is_connected(_on_scene_tree_item_activated):
			tree.item_activated.connect(_on_scene_tree_item_activated)
		print("[VG] Hooked Scene Tree double-click (item_activated)")
	else:
		print("[VG] Could not find Scene Tree dock's Tree widget")

	# ── Strategy 2: Hook the 2D canvas viewport's gui_input ──
	# _forward_canvas_gui_input does NOT receive double-clicks in Godot 4.6.1.
	# But the CanvasItemEditor's viewport SubViewportContainer DOES process them.
	# Find it and connect to its gui_input signal.
	var canvas_viewport = _find_canvas_item_editor_viewport(base)
	if canvas_viewport:
		if not canvas_viewport.gui_input.is_connected(_on_canvas_viewport_gui_input):
			canvas_viewport.gui_input.connect(_on_canvas_viewport_gui_input)
		print("[VG] Hooked 2D canvas viewport gui_input for double-click detection")
	else:
		print("[VG] Could not find CanvasItemEditor viewport — trying deferred")
		# The viewport may not exist yet; retry after 1 second
		get_tree().create_timer(1.0).timeout.connect(_retry_hook_canvas_viewport)

func _retry_hook_canvas_viewport() -> void:
	var base = get_editor_interface().get_base_control()
	var canvas_viewport = _find_canvas_item_editor_viewport(base)
	if canvas_viewport:
		if not canvas_viewport.gui_input.is_connected(_on_canvas_viewport_gui_input):
			canvas_viewport.gui_input.connect(_on_canvas_viewport_gui_input)
		print("[VG] Hooked 2D canvas viewport gui_input (deferred)")

func _find_canvas_item_editor_viewport(node: Node) -> Control:
	# The CanvasItemEditor contains a Control that receives all 2D input.
	# In Godot 4.6, it's typically: CanvasItemEditor → CanvasItemEditorViewport
	# We look for a Control whose class is "CanvasItemEditorViewport" or similar.
	# Guard: during project open/switch, internal nodes may be freed mid-walk.
	if not is_instance_valid(node):
		return null
	if node.get_class() == "CanvasItemEditorViewport":
		return node as Control
	# Also try by name — Godot uses this internally
	if node.get_class() == "Control" and node.name == "CanvasItemEditorViewport":
		return node as Control
	# Look for SubViewportContainer children of CanvasItemEditor
	if node.get_class() == "CanvasItemEditor":
		for child in node.get_children():
			if not is_instance_valid(child):
				continue
			if child is SubViewportContainer:
				return child
			if child is Control and child.get_class().contains("Viewport"):
				return child
			# The direct drawing surface is usually the first large Control child
			if child is Control and child.size.x > 100 and child.size.y > 100:
				return child
	for child in node.get_children():
		if not is_instance_valid(child):
			continue
		var result = _find_canvas_item_editor_viewport(child)
		if result:
			return result
	return null

func _on_canvas_viewport_gui_input(event: InputEvent) -> void:
	# This receives ALL input events from the 2D canvas viewport.
	if not (event is InputEventMouseButton):
		return
	if event.button_index != MOUSE_BUTTON_LEFT or not event.pressed:
		return
	
	# Timer-based double-click: two presses within 400ms on the same Control
	var now = Time.get_ticks_msec()
	var sel = get_editor_interface().get_selection().get_selected_nodes()
	var current_node: Node = sel[0] if sel.size() == 1 else null
	
	if current_node and (current_node is Control or current_node is Node2D or current_node is Node3D):
		var root = get_editor_interface().get_edited_scene_root()
		if current_node != root:
			if current_node == _last_canvas_click_node and (now - _last_canvas_click_time) < _DOUBLE_CLICK_MS:
				# Double-click detected. The CanvasItemEditor connected to this
				# viewport's gui_input signal BEFORE we did, so by now it has already
				# armed a node-move drag on this press. Because we're about to switch
				# to the Script screen, that drag would never receive its matching
				# button-release and the control would "stick" to the mouse when you
				# return to the 2D editor. Feed a synthetic LEFT-button release into
				# the viewport now so the editor ends the drag cleanly. No mouse motion
				# happened between the press and this release, so the node does not move.
				_last_canvas_click_node = null
				_last_canvas_click_time = 0
				var vp := get_viewport()
				if vp:
					var release := InputEventMouseButton.new()
					release.button_index = MOUSE_BUTTON_LEFT
					release.pressed = false
					release.position = event.position
					release.global_position = event.global_position
					vp.push_input(release)
					vp.set_input_as_handled()
				print("[VG-DBL] Canvas viewport double-click → wiring: ", current_node.name)
				# Defer the screen switch so it happens after this input event (and the
				# synthetic release above) are fully processed — no reentrancy.
				call_deferred("_generate_event_handler", current_node)
				return
	
	_last_canvas_click_time = now
	_last_canvas_click_node = current_node

func _find_scene_tree_widget(node: Node) -> Tree:
	# The Scene Tree dock contains a SceneTreeEditor which contains a Tree.
	# We identify it by class name hints in the node path.
	if not is_instance_valid(node):
		return null
	if node is Tree:
		# Check if this tree is inside something that looks like the SceneTreeDock
		var parent = node.get_parent()
		while parent:
			if parent.get_class() == "SceneTreeEditor" or (parent.name.contains("Scene") and parent.name.contains("Tree")):
				return node
			parent = parent.get_parent()
	for child in node.get_children():
		if not is_instance_valid(child):
			continue
		var result = _find_scene_tree_widget(child)
		if result:
			return result
	return null

func _on_scene_tree_item_activated() -> void:
	# item_activated fires when the user double-clicks in the Scene Tree dock.
	# Wire the VG event handler instead of the default Godot behavior.
	var sel = get_editor_interface().get_selection().get_selected_nodes()
	if sel.size() != 1:
		return
	var node = sel[0]
	# Wire VG / Godot native nodes (Controls, Node2D, Node3D) — not sub-scene instances.
	var root = get_editor_interface().get_edited_scene_root()
	if not root or node == root:
		return
	if not (node is Control or node is Node2D or node is Node3D):
		return
	# Don't intercept if it's a sub-scene instance (user might legitimately want to open it)
	if not node.scene_file_path.is_empty() and not node.scene_file_path.contains("visual_gasic/prototypes"):
		return
	print("[VG-DBL] Scene Tree double-click → wiring event for: ", node.name)
	_generate_event_handler(node)

## Called when the editor selection changes.
## Handles VB6-style nesting restrictions and auto-text updates.
func _on_selection_changed():
	var sel = get_editor_interface().get_selection().get_selected_nodes()
	if sel.size() == 1:
		call_deferred("_check_nesting", sel[0])
		call_deferred("_auto_set_text_from_name", sel[0])
	
	# Update Code Navigator
	var nav = _get_navigator()
	if nav:
		# Does not auto-refresh on simple selection to avoid flicker/perf, 
		# but refreshing the list when nodes are added/renamed is wise.
		# For now, just a button, but can call nav.refresh_objects() if hierarchy changed?
		pass

## Gets the Code Navigator instance.
## @returns: The navigator panel or null
func _get_navigator():
	return _code_navigator

## Automatically sets control's text property to match its name.
## Only applies when text is a default value like "Button" or "Label".
## @param node: The node to check and update
func _auto_set_text_from_name(node: Node):
	if not is_instance_valid(node): return
	# Don't process nodes that aren't fully in the tree yet
	if not node.is_inside_tree(): return
	
	# Only applies to controls with a 'text' property
	if "text" in node:
		var current = node.text
		# Defaults defined in our prototypes
		if current == "Button" or current == "Check1" or current == "Label" or current == "CheckBox":
			if node.name != current:
				print("VisualGasic: Auto-setting text to match name -> " + node.name)
				node.text = node.name

## Checks and enforces VB6-style nesting restrictions.
## In VB6, most controls cannot contain other controls.
## Only explicit containers (Panel, TabContainer, etc.) allow children.
## Non-container parents cause the node to be reparented to the form root.
## @param node: The node to check
func _check_nesting(node: Node):
	if not is_instance_valid(node): return
	# Don't process nodes that aren't fully in the tree yet (e.g. during drag-drop)
	if not node.is_inside_tree(): return
	
	# CHECK FOR MISSING ROOT (Empty Scene)
	var root = get_editor_interface().get_edited_scene_root()
	if not root:
		# If there is no root, but we have a node, this node IS the root candidates?
		# No, Godot usually sets the dropped node as root automatically if empty.
		# But if we drop subsequent nodes, we need a valid root.
		return

	# If the node IS the new root (because scene was empty), enable "Form" preset for it?
	if node == root:
		print("VisualGasic: New Root Node Created -> " + node.name)
		# Optional: Auto-rename to "Form" if it's a Control/Panel?
		return

	var parent = node.get_parent()
	if not parent: return
	
	var is_bad = false
	
	# AllowList Strategy: Only specific nodes can be parents
	var is_container = false
	
	# 1. Root is always valid
	if parent == root:
		is_container = true
	
	# 2. Check if parent is inside a MenuBar - these are internal containers, NOT valid
	var is_inside_menubar = false
	var check_node = parent
	while check_node and check_node != root:
		if check_node is MenuBar:
			is_inside_menubar = true
			break
		check_node = check_node.get_parent()
	
	if is_inside_menubar:
		# This is a MenuBar's internal container - redirect to root
		print("VisualGasic: Blocked drop inside MenuBar. Reparenting to Root.")
		_reparent_node(node, root)
		return
	
	# 3. Check if parent is a PopupMenu - these are also not valid drop targets  
	if parent is PopupMenu:
		print("VisualGasic: Blocked drop inside PopupMenu. Reparenting to Root.")
		_reparent_node(node, root)
		return
		
	# 4. explicit Containers (user-created)
	if parent is Panel: is_container = true
	elif parent is TabContainer: is_container = true
	elif parent is ScrollContainer: is_container = true
	elif parent is VBoxContainer: is_container = true
	elif parent is HBoxContainer: is_container = true
	elif parent is GridContainer: is_container = true
	elif parent is Control and parent.name == "Form": is_container = true
	
	# If it's not a container, it's BAD.
	if not is_container:
		print("VisualGasic: Blocked Nesting in " + parent.name + " (" + parent.get_class() + "). Reparenting to Root.")
		# Move to Root (Form) directly, as that is the safest "VB6" behavior
		_reparent_node(node, root)
	else:
		print("VisualGasic: Allowed Nesting in " + parent.name)

## Moves a node to a new parent while preserving global position.
## Used by _check_nesting to fix invalid parent relationships.
## @param node: The node to reparent
## @param new_parent: The target parent node
func _reparent_node(node: Node, new_parent: Node):
	if not new_parent: return
	
	var global_pos = Vector2.ZERO
	if node is Node2D or node is Control:
		global_pos = node.global_position
		
	print("VisualGasic: Moving " + node.name + " from " + node.get_parent().name + " to " + new_parent.name + " at " + str(global_pos))
	
	# Capture owner before removing
	var owner_node = node.owner
	if not owner_node:
		owner_node = get_editor_interface().get_edited_scene_root()
		
	node.get_parent().remove_child(node)
	new_parent.add_child(node)
	
	node.owner = owner_node
	
	if node is Node2D or node is Control:
		# If Position is 0,0, try to guess or leave it
		if global_pos == Vector2.ZERO and new_parent is Control:
             # Just leave it, Godot might have failed to set pos
			pass
		else:
			node.global_position = global_pos
		
	# Restore selection
	get_editor_interface().get_selection().clear()
	get_editor_interface().get_selection().add_node(node)

# =============================================================================
# RECENT PROJECTS
# =============================================================================

## Sets up the recent projects menu in the Tools menu.
func _setup_recent_projects_menu():
	"""Setup recent projects tracking and menu"""
	# Load the recent projects manager
	var manager_script = load("res://addons/visual_gasic/vg_recent_projects.gd")
	if manager_script:
		_recent_projects_manager = manager_script.new()
	
	# Create the popup menu
	var menu_script = load("res://addons/visual_gasic/recent_projects_menu.gd")
	if menu_script:
		_recent_projects_menu = menu_script.new()
		_recent_projects_menu.project_selected.connect(_on_recent_project_selected)
		# Note: add_tool_submenu_item handles parenting, don't add to base_control
		add_tool_submenu_item("Recent Projects", _recent_projects_menu)
		print("VisualGasic: Added Recent Projects menu")

## Called when a recent project is selected from the menu.
func _on_recent_project_selected(path: String) -> void:
	if path.ends_with(".vbp"):
		# Import VB6 project
		_do_import_vbp(path)
	elif path.ends_with(".vg"):
		# Open VG script
		var script = load(path)
		if script:
			get_editor_interface().edit_resource(script)
	elif path.ends_with(".tscn") or path.ends_with(".scn"):
		# Open scene
		get_editor_interface().open_scene_from_path(path)

## Adds a project to the recent projects list.
func _add_to_recent_projects(path: String) -> void:
	if _recent_projects_manager:
		_recent_projects_manager.add_project(path)

## Creates a dedicated VGasic Tools submenu under Project > Tools.
## This makes VG features stand out without changing Godot's built-in menu labels.
func _setup_vgasic_tools_menu() -> void:
	_vgasic_tools_menu = PopupMenu.new()
	_vgasic_tools_menu.add_item("Add Form...", _VGTOOLS_ADD_FORM_ID)
	_vgasic_tools_menu.add_item("New Module...", _VGTOOLS_NEW_MODULE_ID)
	_vgasic_tools_menu.add_item("New VG Project...", _VGTOOLS_NEW_PROJECT_ID)
	_vgasic_tools_menu.add_separator()
	_vgasic_tools_menu.add_item("Import VB6 Form...", _VGTOOLS_IMPORT_VB6_FORM_ID)
	_vgasic_tools_menu.add_item("Import VB6 Project...", _VGTOOLS_IMPORT_VB6_PROJECT_ID)
	_vgasic_tools_menu.add_separator()
	_vgasic_tools_menu.add_item("Visual Gasic Menu Editor", _VGTOOLS_MENU_EDITOR_ID)
	_vgasic_tools_menu.add_item("Visual Gasic Project Properties...", _VGTOOLS_PROJ_PROPS_ID)
	_vgasic_tools_menu.add_item("Visual Gasic Object Browser", _VGTOOLS_OBJECT_BROWSER_ID)
	_vgasic_tools_menu.add_item("Visual Gasic Tab Order", _VGTOOLS_TAB_ORDER_ID)
	_vgasic_tools_menu.add_item("Visual Gasic Components...", _VGTOOLS_COMPONENTS_ID)
	_vgasic_tools_menu.add_item("Visual Gasic Hex Editor...", _VGTOOLS_HEX_EDITOR_ID)
	_vgasic_tools_menu.add_item("VG: Browser Dashboard...", _VGTOOLS_BROWSER_DASH_ID)
	_vgasic_tools_menu.add_separator()
	_vgasic_tools_menu.add_item("Toggle VG IDE Layout", _VGTOOLS_TOGGLE_VG_LAYOUT_ID)
	_vgasic_tools_menu.add_item("Toggle Tweak Overlay", _VGTOOLS_TOGGLE_TWEAK_OVERLAY_ID)
	_vgasic_tools_menu.add_item("Narcea Vibe Code (Ctrl+Shift+N)", _VGTOOLS_NARCEA_ID)
	_vgasic_tools_menu.add_separator()
	_vgasic_tools_menu.add_item("VG: Snippet Browser", _VGTOOLS_SNIPPET_BROWSER_ID)
	_vgasic_tools_menu.add_item("VG: Theme Picker", _VGTOOLS_THEME_PICKER_ID)
	_vgasic_tools_menu.add_separator()
	_vgasic_tools_menu.add_item("Save VG Window Layout", _VGTOOLS_SAVE_WORKSPACE_LAYOUT_ID)
	_vgasic_tools_menu.add_item("Reset VG Window Layout to Default", _VGTOOLS_RESET_WORKSPACE_LAYOUT_ID)
	_vgasic_tools_menu.id_pressed.connect(_on_vgasic_tools_menu_pressed)

func _on_vgasic_tools_menu_pressed(id: int) -> void:
	match id:
		_VGTOOLS_ADD_FORM_ID:
			_on_add_form()
		_VGTOOLS_NEW_MODULE_ID:
			_on_new_module()
		_VGTOOLS_NEW_PROJECT_ID:
			_on_new_project()
		_VGTOOLS_IMPORT_VB6_FORM_ID:
			_on_import_vb6_form()
		_VGTOOLS_IMPORT_VB6_PROJECT_ID:
			_on_import_vb6_project()
		_VGTOOLS_MENU_EDITOR_ID:
			_on_menu_editor()
		_VGTOOLS_PROJ_PROPS_ID:
			_on_proj_props()
		_VGTOOLS_OBJECT_BROWSER_ID:
			_on_obj_browser()
		_VGTOOLS_TAB_ORDER_ID:
			_on_tab_order()
		_VGTOOLS_COMPONENTS_ID:
			_on_components()
		_VGTOOLS_HEX_EDITOR_ID:
			_on_hex_editor_menu()
		_VGTOOLS_BROWSER_DASH_ID:
			_on_browser_dashboard()
		_VGTOOLS_TOGGLE_VG_LAYOUT_ID:
			_on_toggle_vb6_layout()
		_VGTOOLS_TOGGLE_TWEAK_OVERLAY_ID:
			_on_toggle_tweak_overlay()
		_VGTOOLS_NARCEA_ID:
			_on_toggle_narcea_panel()
		_VGTOOLS_SNIPPET_BROWSER_ID:
			_on_open_snippet_browser()
		_VGTOOLS_THEME_PICKER_ID:
			_on_open_theme_picker()
		_VGTOOLS_SAVE_WORKSPACE_LAYOUT_ID:
			_save_vg_workspace_geometry()
			_flash_status_message("VG window layout saved")
		_VGTOOLS_RESET_WORKSPACE_LAYOUT_ID:
			_reset_vg_workspace_layout()

## Injects VGasic Tools as a submenu directly in Godot's Project dropdown, below Tools.
func _inject_vgasic_into_project_menu() -> void:
	if _shutting_down:
		return
	if _godot_project_hook_retries > 10:
		# Fallback: add to Project > Tools so it shows up somewhere
		add_tool_submenu_item("VGasic Tools", _vgasic_tools_menu)
		_vgasic_tools_menu_in_tools = true
		return
	var base := get_editor_interface().get_base_control()
	if base == null:
		_godot_project_hook_retries += 1
		call_deferred("_inject_vgasic_into_project_menu")
		return
	var menu_bar := _find_node_by_class_recursive(base, "MenuBar", 6) as MenuBar
	if not is_instance_valid(menu_bar):
		_godot_project_hook_retries += 1
		call_deferred("_inject_vgasic_into_project_menu")
		return
	# Use MenuBar API to get the Project popup directly
	var project_popup: PopupMenu = null
	for i in range(menu_bar.get_menu_count()):
		if menu_bar.get_menu_title(i) == "Project":
			project_popup = menu_bar.get_menu_popup(i)
			break
	if not is_instance_valid(project_popup):
		_godot_project_hook_retries += 1
		call_deferred("_inject_vgasic_into_project_menu")
		return
	# Guard against double injection
	for i in range(project_popup.get_item_count()):
		if project_popup.get_item_text(i) == "VGasic Tools":
			_godot_project_popup = project_popup
			return
	_godot_project_popup = project_popup
	# add_submenu_node_item requires the node to already be a child
	project_popup.add_child(_vgasic_tools_menu)
	project_popup.add_separator()
	project_popup.add_submenu_node_item("VGasic Tools", _vgasic_tools_menu, 9900)
	# PopupMenu.move_item() does not exist in Godot 4 — VGasic Tools appends at bottom (with separator above it)

func _remove_vgasic_from_project_menu() -> void:
	if _vgasic_tools_menu_in_tools:
		# Godot owns and deletes Tools submenus on removal.
		remove_tool_menu_item("VGasic Tools")
		_vgasic_tools_menu_in_tools = false
	elif is_instance_valid(_godot_project_popup):
		for i in range(_godot_project_popup.get_item_count() - 1, -1, -1):
			if _godot_project_popup.get_item_text(i) == "VGasic Tools":
				_godot_project_popup.remove_item(i)
				if i - 1 >= 0 and _godot_project_popup.is_item_separator(i - 1):
					_godot_project_popup.remove_item(i - 1)
				break
	if is_instance_valid(_vgasic_tools_menu):
		if _vgasic_tools_menu.get_parent():
			_vgasic_tools_menu.get_parent().remove_child(_vgasic_tools_menu)
		_vgasic_tools_menu.queue_free()
	_vgasic_tools_menu = null
	_godot_project_popup = null
	_godot_project_hook_retries = 0

# =============================================================================
# SCRIPT EDITOR RENAME REFACTORING
# =============================================================================

## Sets up the script editor context menu for rename refactoring.
## Creates a popup menu with scope-aware rename options and starts
## a timer to monitor for .vg files in the script editor.
func _setup_script_editor_context_menu():
	"""Setup timer to monitor script editor for .vg files"""
	# Create context menu
	_script_context_menu = PopupMenu.new()
	_script_context_menu.add_item("Rename in Current Scope...", 0)
	_script_context_menu.add_item("Rename in Entire Script...", 1)
	_script_context_menu.add_item("Rename Everywhere...", 2)
	_script_context_menu.id_pressed.connect(_on_script_context_menu_selected)
	get_editor_interface().get_base_control().add_child(_script_context_menu)
	
	# Timer to periodically check for .vg script in editor
	_script_editor_check_timer = Timer.new()
	_script_editor_check_timer.wait_time = 0.5
	_script_editor_check_timer.timeout.connect(_check_script_editor_for_vg)
	get_editor_interface().get_base_control().add_child(_script_editor_check_timer)
	_script_editor_check_timer.start()

## Periodically checks if a .vg file is being edited in the script editor.
## If found, hooks into the CodeEdit for keyboard shortcut handling and
## injects the Code Navigator bar above the code editor (VB6-style).
func _check_script_editor_for_vg():
	"""Check if a .vg file is being edited and hook into its CodeEdit"""
	var script_editor = get_editor_interface().get_script_editor()
	if not script_editor:
		return
	
	var current_script = script_editor.get_current_script()
	if not current_script:
		# No script open — hide navigator
		if _code_navigator:
			_code_navigator.visible = false
		return
	
	var script_path = current_script.resource_path
	if not script_path.ends_with(".vg") and not script_path.ends_with(".gd"):
		if _native_assist_connected and is_instance_valid(_native_assist_connected):
			_SpriteHighlight.clear_native_lines(_native_assist_connected, _native_sprite_lines)
			_VectorHighlight.clear_native_lines(_native_assist_connected, _native_vector_lines)
		_native_sprite_lines.clear()
		_native_vector_lines.clear()
		_current_code_edit = null
		# Not a navigable script — hide navigator
		if _code_navigator:
			_code_navigator.visible = false
		return

	# Get the CodeEdit for this script
	var current_editor = script_editor.get_current_editor()
	if not current_editor:
		return

	var code_edit = current_editor.get_base_editor() as CodeEdit
	if not code_edit:
		return

	# --- Inject Code Navigator above the code editor (VB6-style) ---
	if _code_navigator and is_instance_valid(_code_navigator):
		# Find the VBoxContainer parent of the CodeEdit — this is the
		# script editor's internal layout that holds the code area.
		var code_parent = code_edit.get_parent()
		if code_parent and code_parent != _nav_injected_parent:
			# Reparent navigator to the new script tab's container
			if _code_navigator.get_parent():
				_code_navigator.get_parent().remove_child(_code_navigator)
			code_parent.add_child(_code_navigator)
			# Move to index 0 so it appears ABOVE the CodeEdit
			code_parent.move_child(_code_navigator, 0)
			_nav_injected_parent = code_parent
		_code_navigator.visible = true
	
	if code_edit == _current_code_edit:
		if _vg_assist_prefers_embedded_code_editor():
			_refresh_vg_help_from_embedded_editor()
		else:
			_update_native_editor_assist(code_edit)
		if script_path.ends_with(".vg"):
			var is_vg_embedded_same := false
			if code_edit.get_script():
				is_vg_embedded_same = str(code_edit.get_script().resource_path).ends_with("vg_code_edit.gd")
			if not is_vg_embedded_same:
				_schedule_native_vg_validation(script_path, code_edit)
		return
	
	# New CodeEdit — clear any VG IDE override so the native editor path wins.
	# If _override_vg_path pointed to (e.g.) main.vg from a previous VG IDE
	# session, it would silently hijack every _get_current_vg_path() call and
	# return 0 procedures regardless of which .vg is open here.
	if _code_navigator and _code_navigator.has_method("set_override_vg_path"):
		_code_navigator.set_override_vg_path("")
	
	# New CodeEdit — hook into it
	_current_code_edit = code_edit
	_hook_native_assist_caret(code_edit)
	if not code_edit.gui_input.is_connected(_on_code_edit_gui_input):
		code_edit.gui_input.connect(_on_code_edit_gui_input)

	# Enable VG code completion on the native Script editor CodeEdit.
	# This provides form control names, VB6 keywords, and variables as
	# suggestions when editing .vg files outside the VG IDE.
	if script_path.ends_with(".vg"):
		# Only hook Godot's native Script editor CodeEdit — not VGCodeEdit.
		var is_vg_embedded := false
		if code_edit.get_script():
			is_vg_embedded = str(code_edit.get_script().resource_path).ends_with("vg_code_edit.gd")
		if not is_vg_embedded:
			_setup_native_code_completion(code_edit)
			var VGNativeEditorIndent = load("res://addons/visual_gasic/vg_native_editor_indent.gd")
			if VGNativeEditorIndent:
				VGNativeEditorIndent.attach(code_edit)
			# Disconnect any stale completion handler from prior plugin loads.
			_disconnect_native_code_completion(code_edit)
			if not code_edit.breakpoint_toggled.is_connected(_on_native_vg_breakpoint_toggled):
				code_edit.breakpoint_toggled.connect(_on_native_vg_breakpoint_toggled)
			_hook_native_vg_validation(code_edit)
			call_deferred("_schedule_native_vg_validation", script_path, code_edit)

	# Refresh navigator for the new script.
	# Schedule a second refresh 0.3s later in case the CodeEdit text buffer
	# wasn't populated yet on the first tick (Godot fills it async on open).
	if _code_navigator:
		_code_navigator.refresh_objects()
		get_tree().create_timer(0.3).timeout.connect(_code_navigator.refresh_objects)

	if _vg_assist_prefers_embedded_code_editor():
		_refresh_vg_help_from_embedded_editor()
	else:
		_update_native_editor_assist(code_edit)
	call_deferred("_poll_dual_editor_stale")
	call_deferred("_sync_floating_vg_code_editor_from_script_tab")
	# Godot's script editor uses the ScriptLanguageExtension's built-in
	# highlighting methods (_get_comment_delimiters, _get_string_delimiters).
	# Assigning a CodeHighlighter conflicts with this and causes crash.
	# The C++ extension handles syntax highlighting natively.


func _hook_native_vg_validation(code_edit: CodeEdit) -> void:
	if code_edit == null or not is_instance_valid(code_edit):
		return
	if code_edit.has_meta("vg_native_validate_hooked"):
		return
	code_edit.text_changed.connect(_on_native_vg_text_changed)
	code_edit.set_meta("vg_native_validate_hooked", true)


func _on_native_vg_text_changed() -> void:
	var script_editor := get_editor_interface().get_script_editor()
	if script_editor == null:
		return
	var current_script: Script = script_editor.get_current_script()
	if current_script == null:
		return
	var path := str(current_script.resource_path)
	if not path.ends_with(".vg"):
		return
	var code_edit := _active_native_script_code_edit()
	if code_edit:
		_schedule_native_vg_validation(path, code_edit)


func _ensure_native_vg_validate_timer() -> void:
	if is_instance_valid(_native_vg_validate_timer):
		return
	_native_vg_validate_timer = Timer.new()
	_native_vg_validate_timer.one_shot = true
	_native_vg_validate_timer.wait_time = 0.4
	_native_vg_validate_timer.timeout.connect(_flush_native_vg_validation)
	add_child(_native_vg_validate_timer)


func _schedule_native_vg_validation(path: String, code_edit: CodeEdit) -> void:
	if path.is_empty() or code_edit == null or not is_instance_valid(code_edit):
		return
	_native_vg_validate_path = path
	_native_vg_validate_edit = code_edit
	_ensure_native_vg_validate_timer()
	_native_vg_validate_timer.start()


func _flush_native_vg_validation() -> void:
	if _native_vg_validate_path.is_empty() or not is_instance_valid(_native_vg_validate_edit):
		return
	if not is_instance_valid(_embedded_code_editor):
		return
	if not _embedded_code_editor.has_method("show_validation_for_external_editor"):
		return
	_embedded_code_editor.show_validation_for_external_editor(
		_native_vg_validate_path,
		_native_vg_validate_edit.text,
		_native_vg_validate_edit,
		false
	)


## Handles keyboard shortcuts in the code editor.
## Ctrl+R triggers the rename refactoring dialog for the word under cursor.
## @param event: The input event
func _on_code_edit_gui_input(event: InputEvent):
	"""Handle keyboard shortcuts in the code editor"""
	if not _current_code_edit:
		return
	
	# Use Ctrl+R for rename (like many IDEs)
	if event is InputEventKey and event.pressed:
		var key_event = event as InputEventKey
		if key_event.ctrl_pressed and key_event.keycode == KEY_R:
			# Get the word under cursor
			var word = _get_word_under_cursor(_current_code_edit)
			if not word.is_empty() and _is_valid_identifier(word):
				# Store the word for later use
				_script_context_menu.set_meta("selected_word", word)
				_script_context_menu.set_meta("script_path", get_editor_interface().get_script_editor().get_current_script().resource_path)
				
				# Show menu at caret position
				var caret_pos = _current_code_edit.get_caret_draw_pos()
				_script_context_menu.position = Vector2i(_current_code_edit.get_screen_position()) + Vector2i(caret_pos)
				_script_context_menu.popup()
				_current_code_edit.accept_event()  # Consume the event

## Extracts the word under the cursor in a CodeEdit.
## Scans left and right from cursor position to find word boundaries.
## @param code_edit: The CodeEdit control
## @returns: The word under cursor, or empty string if none
func _get_word_under_cursor(code_edit: CodeEdit) -> String:
	"""Get the word under the cursor in a CodeEdit"""
	var line = code_edit.get_caret_line()
	var col = code_edit.get_caret_column()
	var text = code_edit.get_line(line)
	
	if col > text.length():
		col = text.length()
	
	# Find word start
	var start = col
	while start > 0 and _is_identifier_char(text[start - 1]):
		start -= 1
	
	# Find word end
	var end = col
	while end < text.length() and _is_identifier_char(text[end]):
		end += 1
	
	if start >= end:
		return ""
	
	return text.substr(start, end - start)

## Checks if a character is valid for identifiers (letters, digits, underscore).
## @param c: Single character string
## @returns: true if valid identifier character
func _is_identifier_char(c: String) -> bool:
	return c.is_valid_identifier() or c == "_" or (c >= "0" and c <= "9")

## Validates that a string is a valid identifier name.
## Must not be empty, start with a digit, or contain invalid characters.
## @param name: The identifier to validate
## @returns: true if valid identifier
func _is_valid_identifier(name: String) -> bool:
	if name.is_empty():
		return false
	if name[0] >= "0" and name[0] <= "9":
		return false
	for c in name:
		if not _is_identifier_char(c):
			return false
	return true


## Enable VG code completion on a native Script editor CodeEdit for .vg files.
## DISABLED: GDScript completion augmentation crashes Godot (signal 11) when
## combined with VisualGasic ScriptLanguageExtension's own _complete_code path.
## Native .vg completions come from the C++ extension; use VGCodeEdit in the
## embedded IDE for the full VB6-style completion experience.
func _setup_native_code_completion(_code_edit: CodeEdit) -> void:
	pass


## Remove legacy code_completion_requested hooks that crash with the C++ extension.
func _disconnect_native_code_completion(code_edit: CodeEdit) -> void:
	if not is_instance_valid(code_edit):
		return
	for conn in code_edit.code_completion_requested.get_connections():
		var callable: Callable = conn["callable"]
		if callable.get_method() == "_on_native_code_completion_requested":
			code_edit.code_completion_requested.disconnect(callable)


## Provides VG-aware completions in the native Script editor's CodeEdit.
## Adds form controls, VB6 keywords, and local variables. Godot's own
## completions (from the C++ language extension) are preserved — we only
## append additional items.
func _on_native_code_completion_requested(code_edit: CodeEdit) -> void:
	if not is_instance_valid(code_edit):
		return
	if not code_edit.is_inside_tree():
		return
	if code_edit.get_script() and str(code_edit.get_script().resource_path).ends_with("vg_code_edit.gd"):
		return

	var caret_line := code_edit.get_caret_line()
	if caret_line < 0 or caret_line >= code_edit.get_line_count():
		return

	var line_text: String = code_edit.get_line(code_edit.get_caret_line())
	var col: int = code_edit.get_caret_column()
	if col < 0:
		return

	# Build a map of control names → Godot class for dot-completion
	var control_map: Dictionary = {}  # { "TextBox1": "LineEdit", ... }
	var scene_root = EditorInterface.get_edited_scene_root()
	if is_instance_valid(scene_root):
		for child in scene_root.get_children():
			if not is_instance_valid(child):
				continue
			var n: String = child.name
			if not n.is_empty() and n != "VGASIC":
				control_map[n] = child.get_class()
	if is_instance_valid(_form_designer):
		var count = _form_designer.get_control_count()
		for i in count:
			var info = _form_designer.get_control_info(i)
			var n = info.get("name", "")
			if not n.is_empty() and not control_map.has(n):
				control_map[n] = info.get("type", "Control")

	# Detect dot-completion: "TextBox1." → show properties of TextBox1
	var dot_pos: int = line_text.rfind(".", col - 1)
	if dot_pos >= 0 and dot_pos == col - 1:
		# Extract the object name before the dot
		var obj_end: int = dot_pos
		var obj_start: int = obj_end
		while obj_start > 0 and _is_identifier_char(line_text[obj_start - 1]):
			obj_start -= 1
		var obj_name: String = line_text.substr(obj_start, obj_end - obj_start)

		if control_map.has(obj_name):
			var godot_class: String = control_map[obj_name]
			_add_control_properties(code_edit, godot_class)
			code_edit.update_code_completion_options(false)
			return
		elif obj_name == "Me" or obj_name == (scene_root.name if scene_root else ""):
			# Me. or Form1. → show controls + form members
			for ctrl_name in control_map.keys():
				code_edit.add_code_completion_option(
					CodeEdit.KIND_MEMBER, ctrl_name, ctrl_name,
					Color(0.4, 0.9, 1.0), null, null, 100)
			var VGIntelliSense = load("res://addons/visual_gasic/vg_intellisense.gd")
			if VGIntelliSense:
				for m in VGIntelliSense.get_form_members():
					code_edit.add_code_completion_option(
						CodeEdit.KIND_MEMBER, m["text"], m["text"],
						Color(0.7, 0.85, 1.0), null, null, 50)
			code_edit.update_code_completion_options(false)
			return

	# --- Regular (non-dot) completion ---
	# Extract the word being typed
	var start: int = col
	while start > 0 and _is_identifier_char(line_text[start - 1]):
		start -= 1
	var word: String = line_text.substr(start, col - start).to_lower()

	# Add matching form controls (high priority so they appear first)
	for ctrl_name in control_map.keys():
		if word.is_empty() or ctrl_name.to_lower().begins_with(word):
			code_edit.add_code_completion_option(
				CodeEdit.KIND_MEMBER, ctrl_name, ctrl_name,
				Color(0.4, 0.9, 1.0), null, null, 100)

	# Add matching VB6 keywords (lower priority than controls)
	var keywords: Array[String] = [
		"Dim", "As", "String", "Integer", "Long", "Boolean", "Double", "Single",
		"Sub", "End Sub", "Function", "End Function", "If", "Then", "Else",
		"ElseIf", "End If", "For", "To", "Step", "Next", "Do", "While", "Loop",
		"Until", "Wend", "Select", "Case", "End Select", "With", "End With",
		"Set", "New", "Nothing", "True", "False", "And", "Or", "Not", "Mod",
		"Call", "Exit", "GoTo", "GoSub", "Return", "On", "Error", "Resume",
		"ReDim", "Preserve", "Erase", "Let", "Private", "Public", "Static",
		"ByVal", "ByRef", "Optional", "ParamArray", "Property", "Get",
		"MsgBox", "InputBox", "Print", "Debug.Print", "Me", "Import",
	]
	for kw in keywords:
		if word.is_empty() or kw.to_lower().begins_with(word):
			code_edit.add_code_completion_option(
				CodeEdit.KIND_PLAIN_TEXT, kw, kw,
				Color(0.6, 0.7, 1.0), null, null, 50)

	# Add local variables parsed from the current file
	var text: String = code_edit.text
	var var_pattern := RegEx.new()
	var_pattern.compile("(?i)\\bDim\\s+(\\w+)")
	for m in var_pattern.search_all(text):
		var vname: String = m.get_string(1)
		if word.is_empty() or vname.to_lower().begins_with(word):
			code_edit.add_code_completion_option(
				CodeEdit.KIND_VARIABLE, vname, vname,
				Color(0.9, 0.85, 0.6), null, null, 80)

	# Use force=false so Godot's own completions (from the C++
	# ScriptLanguageExtension) are preserved alongside ours.
	code_edit.update_code_completion_options(false)


## Add VB6-style property/method completions for a Godot control class.
## Uses ClassDB to enumerate properties and methods with VB6-friendly names.
func _add_control_properties(code_edit: CodeEdit, godot_class: String) -> void:
	# Common VB6 property aliases that apply to most controls
	var common_props: Array[Dictionary] = [
		{"text": "Text", "detail": "String — Control text content"},
		{"text": "Caption", "detail": "String — Display text / caption"},
		{"text": "Enabled", "detail": "Boolean — Whether control accepts input"},
		{"text": "Visible", "detail": "Boolean — Whether control is shown"},
		{"text": "Left", "detail": "Integer — X position"},
		{"text": "Top", "detail": "Integer — Y position"},
		{"text": "Width", "detail": "Integer — Control width"},
		{"text": "Height", "detail": "Integer — Control height"},
		{"text": "Name", "detail": "String — Control name"},
		{"text": "TabStop", "detail": "Boolean — Included in Tab order"},
		{"text": "TabIndex", "detail": "Integer — Tab order index"},
		{"text": "ToolTipText", "detail": "String — Tooltip text"},
		{"text": "BackColor", "detail": "Color — Background color"},
		{"text": "ForeColor", "detail": "Color — Foreground/text color"},
		{"text": "Font", "detail": "Font — Control font"},
		{"text": "FontSize", "detail": "Integer — Font size in points"},
	]

	# Type-specific properties
	var type_props: Dictionary = {
		"LineEdit": [
			{"text": "MaxLength", "detail": "Integer — Maximum character count"},
			{"text": "PasswordMode", "detail": "Boolean — Mask input as bullets"},
			{"text": "PlaceholderText", "detail": "String — Placeholder when empty"},
			{"text": "Alignment", "detail": "Integer — Text alignment (0=Left,1=Center,2=Right)"},
			{"text": "ReadOnly", "detail": "Boolean — Prevent editing"},
			{"text": "SelStart", "detail": "Integer — Selection start position"},
			{"text": "SelLength", "detail": "Integer — Selection length"},
			{"text": "SelText", "detail": "String — Selected text"},
		],
		"Button": [
			{"text": "Default", "detail": "Boolean — Responds to Enter key"},
			{"text": "Cancel", "detail": "Boolean — Responds to Escape key"},
		],
		"CheckBox": [
			{"text": "Value", "detail": "Integer — 0=Unchecked, 1=Checked"},
			{"text": "Checked", "detail": "Boolean — Whether checked"},
		],
		"Label": [
			{"text": "Alignment", "detail": "Integer — Text alignment"},
			{"text": "AutoSize", "detail": "Boolean — Auto-resize to fit text"},
			{"text": "WordWrap", "detail": "Boolean — Wrap text at boundaries"},
		],
		"OptionButton": [
			{"text": "ListIndex", "detail": "Integer — Selected item index"},
			{"text": "ListCount", "detail": "Integer — Number of items"},
			{"text": "ItemData", "detail": "Variant — Data for selected item"},
			{"text": "AddItem", "detail": "AddItem(text) — Add an option"},
			{"text": "RemoveItem", "detail": "RemoveItem(index) — Remove an option"},
			{"text": "Clear", "detail": "Clear() — Remove all items"},
		],
		"ItemList": [
			{"text": "ListIndex", "detail": "Integer — Selected item index"},
			{"text": "ListCount", "detail": "Integer — Number of items"},
			{"text": "List", "detail": "String() — Array of items"},
			{"text": "AddItem", "detail": "AddItem(text) — Add an item"},
			{"text": "RemoveItem", "detail": "RemoveItem(index) — Remove an item"},
			{"text": "Clear", "detail": "Clear() — Remove all items"},
		],
		"ProgressBar": [
			{"text": "Value", "detail": "Integer — Current value"},
			{"text": "Min", "detail": "Integer — Minimum value"},
			{"text": "Max", "detail": "Integer — Maximum value"},
		],
		"Timer": [
			{"text": "Interval", "detail": "Integer — Timer interval (ms)"},
			{"text": "Enabled", "detail": "Boolean — Whether timer is running"},
		],
		"TextureRect": [
			{"text": "Picture", "detail": "Texture — Image displayed"},
			{"text": "Stretch", "detail": "Boolean — Stretch image to fit"},
		],
	}

	# Add common properties
	for prop in common_props:
		code_edit.add_code_completion_option(
			CodeEdit.KIND_MEMBER, prop["text"], prop["text"],
			Color(0.7, 0.85, 1.0), null, null, 10)

	# Add type-specific properties
	if type_props.has(godot_class):
		for prop in type_props[godot_class]:
			code_edit.add_code_completion_option(
				CodeEdit.KIND_MEMBER, prop["text"], prop["text"],
				Color(0.85, 0.95, 0.6), null, null, 5)

	# Add common methods
	var methods: Array[Dictionary] = [
		{"text": "SetFocus", "detail": "SetFocus() — Give this control focus"},
		{"text": "Refresh", "detail": "Refresh() — Force repaint"},
		{"text": "Move", "detail": "Move(left, top, [width], [height])"},
	]
	for meth in methods:
		code_edit.add_code_completion_option(
			CodeEdit.KIND_FUNCTION, meth["text"], meth["text"],
			Color(0.9, 0.75, 0.5), null, null, 15)

	# Add Godot native properties/methods from ClassDB (lower priority)
	var already_added: Dictionary = {}
	for prop in common_props:
		already_added[prop["text"].to_lower()] = true
	if type_props.has(godot_class):
		for prop in type_props[godot_class]:
			already_added[prop["text"].to_lower()] = true
	for meth in methods:
		already_added[meth["text"].to_lower()] = true

	if ClassDB.class_exists(godot_class):
		var props := ClassDB.class_get_property_list(godot_class)
		for p in props:
			var pname: String = p["name"]
			if pname.is_empty() or pname.begins_with("_") or already_added.has(pname.to_lower()):
				continue
			# Skip internal/meta properties
			if pname in ["script", "resource_path", "resource_name", "resource_local_to_scene"]:
				continue
			code_edit.add_code_completion_option(
				CodeEdit.KIND_MEMBER, pname, pname,
				Color(0.55, 0.65, 0.8), null, null, 100)

		var mlist := ClassDB.class_get_method_list(godot_class)
		for mi in mlist:
			var mname: String = mi["name"]
			if mname.is_empty() or mname.begins_with("_") or already_added.has(mname.to_lower()):
				continue
			code_edit.add_code_completion_option(
				CodeEdit.KIND_FUNCTION, mname, mname,
				Color(0.55, 0.6, 0.75), null, null, 200)


## Applies VisualGasic syntax highlighting to a CodeEdit.
## NOTE: This function is DISABLED because assigning a CodeHighlighter
## to a CodeEdit editing a ScriptLanguageExtension script causes Godot to crash.
## The C++ extension provides highlighting via _get_comment_delimiters() etc.
## @param code_edit: The CodeEdit to apply highlighting to
func _apply_vg_syntax_highlighting(_code_edit: CodeEdit) -> void:
	# DISABLED - causes Godot crash (signal 11)
	# Godot's script editor already uses VisualGasicLanguage's built-in methods
	pass

## Handles script editor context menu item selection.
## Triggers the appropriate rename dialog based on selected option.
## @param id: Menu item ID (0=scope, 1=script, 2=everywhere)
func _on_script_context_menu_selected(id: int):
	"""Handle script editor context menu selection"""
	var word = _script_context_menu.get_meta("selected_word", "")
	var script_path = _script_context_menu.get_meta("script_path", "")
	
	if word.is_empty():
		return
	
	# id: 0 = current scope, 1 = entire script, 2 = everywhere
	_show_rename_dialog_for_script(word, script_path, id)

## Shows the rename dialog for a variable in script files.
## @param old_name: Current variable/identifier name
## @param script_path: Path to the current .vg script
## @param mode: Rename scope (0=current Sub/Function, 1=entire script, 2=all .vg files)
func _show_rename_dialog_for_script(old_name: String, script_path: String, mode: int):
	"""Show dialog to rename a variable in script files
	   mode: 0 = current scope, 1 = entire script, 2 = everywhere"""
	var mode_names = ["Current Scope", "Entire Script", "Everywhere"]
	var dialog = AcceptDialog.new()
	dialog.title = "Rename '%s' (%s)" % [old_name, mode_names[mode]]
	
	var vbox = VBoxContainer.new()
	dialog.add_child(vbox)
	
	var label = Label.new()
	label.text = "Rename '%s' to:" % old_name
	vbox.add_child(label)
	
	var input = LineEdit.new()
	input.text = old_name
	input.select_all()
	vbox.add_child(input)
	
	if mode == 2:
		var warning = Label.new()
		warning.text = "⚠ This will rename in ALL .vg files!"
		warning.add_theme_color_override("font_color", Color.YELLOW)
		vbox.add_child(warning)
	elif mode == 1:
		var info = Label.new()
		info.text = "ℹ This will rename in the entire script file"
		info.add_theme_color_override("font_color", Color.CYAN)
		vbox.add_child(info)
	else:
		var info = Label.new()
		info.text = "ℹ This will rename only in the current Sub/Function"
		info.add_theme_color_override("font_color", Color.LIME_GREEN)
		vbox.add_child(info)
	
	dialog.confirmed.connect(func():
		var new_name = input.text.strip_edges()
		if new_name.is_empty() or new_name == old_name:
			return
		if not _is_valid_identifier(new_name):
			push_warning("'%s' is not a valid identifier" % new_name)
			return
		_perform_rename_in_scripts(old_name, new_name, script_path, mode)
		dialog.queue_free()
	)
	
	get_editor_interface().get_base_control().add_child(dialog)
	dialog.popup_centered(Vector2(350, 150))
	input.grab_focus()

## Performs the actual rename operation in script files.
## Handles three modes: current scope, entire script, or all .vg files.
## Uses word-boundary aware regex to avoid partial matches.
## @param old_name: Current variable name
## @param new_name: New variable name
## @param script_path: Path to the current .vg script
## @param mode: Rename scope (0=scope, 1=script, 2=everywhere)
func _perform_rename_in_scripts(old_name: String, new_name: String, script_path: String, mode: int):
	"""Perform the actual rename operation in script files
	   mode: 0 = current scope, 1 = entire script, 2 = everywhere"""
	
	if mode == 2:
		# All files
		var files_to_search: Array[String] = _find_all_vg_files("res://")
		var total_replacements = 0
		var files_modified = 0
		
		for file_path in files_to_search:
			var result = _rename_in_file(file_path, old_name, new_name)
			if result > 0:
				total_replacements += result
				files_modified += 1
		
		if total_replacements > 0:
			print("Renamed '%s' → '%s': %d replacements in %d file(s)" % [
				old_name, new_name, total_replacements, files_modified
			])
		else:
			print("No occurrences of '%s' found" % old_name)
	elif mode == 1:
		# Entire script
		var result = _rename_in_file(script_path, old_name, new_name)
		if result > 0:
			print("Renamed '%s' → '%s': %d replacements" % [old_name, new_name, result])
		else:
			print("No occurrences of '%s' found in script" % old_name)
	else:
		# Current scope - need cursor position
		var caret_line = 0
		if _current_code_edit:
			caret_line = _current_code_edit.get_caret_line()
		var result = _rename_in_scope(script_path, old_name, new_name, caret_line)
		if result > 0:
			print("Renamed '%s' → '%s': %d replacements in current scope" % [old_name, new_name, result])
		else:
			print("No occurrences of '%s' found in current scope" % old_name)
	
	# Reload the script in the editor
	_reload_current_script()

## Reloads the current script in the editor to show changes.
func _reload_current_script():
	"""Reload the current script to show changes"""
	var script_editor = get_editor_interface().get_script_editor()
	if script_editor:
		var current = script_editor.get_current_script()
		if current:
			current.reload()

## Renames a variable only within the current Sub/Function scope.
## Finds the enclosing procedure based on cursor position and only
## replaces occurrences within that scope.
## @param file_path: Path to the .vg script file
## @param old_name: Current variable name
## @param new_name: New variable name
## @param caret_line: Current cursor line (0-based)
## @returns: Number of replacements made
func _rename_in_scope(file_path: String, old_name: String, new_name: String, caret_line: int) -> int:
	"""Rename variable only within the current Sub/Function scope."""
	var file = FileAccess.open(file_path, FileAccess.READ)
	if not file:
		return 0
	
	var content = file.get_as_text()
	file.close()
	
	var lines = content.split("\n")
	var proc_start = -1
	var proc_end = -1
	
	# Find the enclosing Sub/Function based on caret position
	for i in range(caret_line, -1, -1):
		if i >= lines.size():
			continue
		var line_upper = lines[i].strip_edges().to_upper()
		if line_upper.begins_with("SUB ") or line_upper.begins_with("FUNCTION ") or \
		   line_upper.begins_with("PRIVATE SUB ") or line_upper.begins_with("PUBLIC SUB ") or \
		   line_upper.begins_with("PRIVATE FUNCTION ") or line_upper.begins_with("PUBLIC FUNCTION "):
			proc_start = i
			break
	
	if proc_start == -1:
		# Caret is at module level - rename only module-level occurrences
		for i in range(lines.size()):
			var line_upper = lines[i].strip_edges().to_upper()
			if line_upper.begins_with("SUB ") or line_upper.begins_with("FUNCTION ") or \
			   line_upper.begins_with("PRIVATE SUB ") or line_upper.begins_with("PUBLIC SUB ") or \
			   line_upper.begins_with("PRIVATE FUNCTION ") or line_upper.begins_with("PUBLIC FUNCTION "):
				proc_end = i  # Stop before first procedure
				break
		if proc_end == -1:
			proc_end = lines.size()
		proc_start = 0
	else:
		# Find END SUB or END FUNCTION
		for i in range(proc_start, lines.size()):
			var line_upper = lines[i].strip_edges().to_upper()
			if line_upper == "END SUB" or line_upper == "END FUNCTION":
				proc_end = i + 1
				break
		if proc_end == -1:
			proc_end = lines.size()
	
	# Rename only within proc_start to proc_end
	var regex = RegEx.new()
	regex.compile("(?<![A-Za-z0-9_])" + old_name + "(?![A-Za-z0-9_])")
	
	var replacements = 0
	var new_lines = lines.duplicate()
	
	for i in range(proc_start, proc_end):
		var line = new_lines[i]
		var matches = regex.search_all(line)
		if matches.is_empty():
			continue
		
		var new_line = line
		for j in range(matches.size() - 1, -1, -1):
			var m = matches[j]
			if not _is_inside_string_or_comment(line, m.get_start()):
				new_line = new_line.substr(0, m.get_start()) + new_name + new_line.substr(m.get_end())
				replacements += 1
		new_lines[i] = new_line
	
	if replacements > 0:
		var write_file = FileAccess.open(file_path, FileAccess.WRITE)
		if write_file:
			write_file.store_string("\n".join(new_lines))
			write_file.close()
	
	return replacements

## Recursively finds all .vg files in a directory.
## @param path: Directory path to search
## @returns: Array of .vg file paths
func _find_all_vg_files(path: String) -> Array[String]:
	"""Recursively find all .vg files in a directory"""
	var files: Array[String] = []
	var dir = DirAccess.open(path)
	if dir:
		dir.list_dir_begin()
		var file_name = dir.get_next()
		while file_name != "":
			var full_path = path.path_join(file_name)
			if dir.current_is_dir():
				if not file_name.begins_with("."):
					files.append_array(_find_all_vg_files(full_path))
			elif file_name.ends_with(".vg"):
				files.append(full_path)
			file_name = dir.get_next()
		dir.list_dir_end()
	return files

## Renames a variable in a single file using word-boundary matching.
## Skips occurrences inside strings and comments.
## @param file_path: Path to the .vg file
## @param old_name: Current variable name
## @param new_name: New variable name
## @returns: Number of replacements made
func _rename_in_file(file_path: String, old_name: String, new_name: String) -> int:
	"""Rename variable in a single file. Returns number of replacements."""
	var file = FileAccess.open(file_path, FileAccess.READ)
	if not file:
		return 0
	
	var content = file.get_as_text()
	file.close()
	
	# Use word-boundary aware replacement
	var regex = RegEx.new()
	regex.compile("(?<![A-Za-z0-9_])" + old_name + "(?![A-Za-z0-9_])")
	
	var matches = regex.search_all(content)
	if matches.is_empty():
		return 0
	
	# Filter out matches inside strings and comments
	var valid_matches: Array = []
	for m in matches:
		if not _is_inside_string_or_comment(content, m.get_start()):
			valid_matches.append(m)
	
	if valid_matches.is_empty():
		return 0
	
	# Replace from end to start to preserve positions
	var new_content = content
	for i in range(valid_matches.size() - 1, -1, -1):
		var m = valid_matches[i]
		new_content = new_content.substr(0, m.get_start()) + new_name + new_content.substr(m.get_end())
	
	# Write back
	var write_file = FileAccess.open(file_path, FileAccess.WRITE)
	if write_file:
		write_file.store_string(new_content)
		write_file.close()
		return valid_matches.size()
	return 0

## Checks if a position in the content is inside a string or comment.
## Used to avoid renaming text within strings or comments.
## @param content: The full file content
## @param pos: Character position to check
## @returns: true if position is inside string or comment
func _is_inside_string_or_comment(content: String, pos: int) -> bool:
	"""Check if a position in the content is inside a string or comment"""
	var line_start = content.rfind("\n", pos)
	if line_start == -1:
		line_start = 0
	else:
		line_start += 1
	
	var line_portion = content.substr(line_start, pos - line_start)
	
	# Check for comment
	var comment_pos = line_portion.find("'")
	if comment_pos >= 0:
		var in_string = false
		for i in range(comment_pos):
			if line_portion[i] == '"':
				in_string = not in_string
		if not in_string:
			return true
	
	# Check if inside string
	var quote_count = 0
	for i in range(line_portion.length()):
		if line_portion[i] == '"':
			quote_count += 1
	
	return quote_count % 2 == 1



# ─── Command Palette / Quick Open ───────────────────────────

## Lazily create and show VGCommandPalette. Both Ctrl+P (file quick-open)
## and Ctrl+Shift+P (command list) route here; the only difference is the
## initial query string ("> " puts the palette into command mode).
func _open_command_palette(initial_query: String = "") -> void:
	if not is_instance_valid(_vg_command_palette):
		var script = load("res://addons/visual_gasic/vg_command_palette.gd")
		if script == null:
			push_warning("VisualGasic: command palette script missing")
			return
		_vg_command_palette = script.new()
		# Parent under the EditorInterface base so the popup z-orders above
		# every IDE panel (Form Designer, code editor, plugin views, etc.)
		# and survives view switches without being destroyed.
		var base := EditorInterface.get_base_control() if Engine.has_singleton("EditorInterface") else null
		if base == null:
			# Fallback — main scene root will do.
			base = get_tree().root if Engine.is_editor_hint() else self
		base.add_child(_vg_command_palette)
	_vg_command_palette.open_palette(initial_query)


# =============================================================================
# UI FORMS — Godot native 2D toolbar button + control picker
# =============================================================================

func _sync_vg_ui_forms_toggle_button(on: bool) -> void:
	if is_instance_valid(_vg_ui_forms_toggle_btn):
		_vg_ui_forms_toggle_btn.set_pressed_no_signal(on)


func _on_vg_ui_forms_toggle_toggled(pressed: bool) -> void:
	if pressed:
		if not _vg_workspace_session_active:
			_activate_vg_ui_forms_workspace()
		else:
			call_deferred("_apply_vg_workspace_geometry_after_layout")
	else:
		if _vg_workspace_session_active:
			_hide_vg_script_workspace()
		if _use_legacy_vg_ide_main_screen():
			get_editor_interface().set_main_screen_editor("Script")


func _on_vg_tools_menu_id_pressed(id: int) -> void:
	match id:
		_VG_MENU_CODE:
			_on_toggle_vg_code_editor_pressed()
		_VG_MENU_CTRL:
			_on_vg_ctrl_btn_pressed()
		_VG_MENU_PROPS:
			_on_vg_props_btn_pressed()
		_VG_MENU_PROJECT:
			_toggle_vg_project_explorer_window()
		_VG_MENU_WIRE:
			_on_wire_event_btn_pressed()


func _sync_vg_code_editor_toggle_buttons() -> void:
	pass


func _current_script_vg_path() -> String:
	var script_editor := get_editor_interface().get_script_editor()
	if script_editor == null:
		return ""
	var current_script = script_editor.get_current_script()
	if current_script == null:
		return ""
	var path := str(current_script.resource_path)
	if path.ends_with(".vg"):
		return path
	return ""


func _on_toggle_vg_code_editor_pressed() -> void:
	if is_instance_valid(_vg_code_editor_float) and _vg_code_editor_float.visible:
		_hide_floating_vg_code_editor()
		return
	var vg_path := _current_script_vg_path()
	if vg_path.is_empty():
		_flash_status_message("Open a .vg file in the Script editor to use the VG Code Editor")
		return
	_open_floating_vg_code_editor(vg_path)


func _stash_project_explorer_from_current_parent() -> void:
	if not is_instance_valid(_project_explorer):
		return
	var parent: Node = _project_explorer.get_parent()
	if parent == null:
		return
	_project_explorer_stow = {
		"parent": parent,
		"visible": _project_explorer.visible,
	}
	parent.remove_child(_project_explorer)


func _restore_project_explorer_from_float() -> void:
	if not is_instance_valid(_project_explorer):
		_project_explorer_stow.clear()
		return
	if _project_explorer.get_parent():
		_project_explorer.get_parent().remove_child(_project_explorer)
	var parent: Node = _project_explorer_stow.get("parent", null)
	if is_instance_valid(parent):
		parent.add_child(_project_explorer)
		_project_explorer.visible = bool(_project_explorer_stow.get("visible", false))
	elif not _project_explorer.get_parent():
		add_child(_project_explorer)
		_project_explorer.visible = false
	_project_explorer_stow.clear()


func _ensure_vg_project_explorer_float_window() -> bool:
	if not is_instance_valid(_project_explorer):
		return false
	if not is_instance_valid(_vg_project_explorer_window):
		_vg_project_explorer_window = _create_floating_panel("Project Explorer", Vector2(320, 520))
		get_editor_interface().get_base_control().add_child(_vg_project_explorer_window)
		_vg_project_explorer_window.position = Vector2(40, 80)
		_vg_project_explorer_window.visibility_changed.connect(func():
			if not is_instance_valid(_vg_project_explorer_window) or _vg_project_explorer_window.visible:
				return
			if _vg_workspace_session_active:
				return
			_restore_project_explorer_from_float()
		)
	return true


func _mount_project_explorer_in_float_window() -> void:
	if not is_instance_valid(_vg_project_explorer_window) or not is_instance_valid(_project_explorer):
		return
	var content: Control = _vg_project_explorer_window.get_meta("_content")
	if _project_explorer.get_parent() != content:
		_stash_project_explorer_from_current_parent()
		content.add_child(_project_explorer)
	_project_explorer.visible = true
	_project_explorer.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_project_explorer.size_flags_vertical = Control.SIZE_EXPAND_FILL
	if _project_explorer.has_method("refresh"):
		_project_explorer.refresh()


func _show_vg_project_explorer_for_workspace() -> void:
	if not _ensure_vg_project_explorer_float_window():
		return
	_vg_project_explorer_window.set_meta("_geom_save_callable", Callable(self, "_save_vg_workspace_geometry"))
	_mount_project_explorer_in_float_window()
	_vg_project_explorer_window.visible = true
	_vg_project_explorer_window.move_to_front()
	_clamp_vg_floating_panel(_vg_project_explorer_window)


func _toggle_vg_project_explorer_window() -> void:
	if is_instance_valid(_vg_project_explorer_window) and _vg_project_explorer_window.visible:
		_vg_project_explorer_window.visible = false
		if not _vg_workspace_session_active:
			_restore_project_explorer_from_float()
		return
	if not _ensure_vg_project_explorer_float_window():
		_flash_status_message("VG Project Explorer is not available")
		return
	_mount_project_explorer_in_float_window()
	_vg_project_explorer_window.visible = true
	_vg_project_explorer_window.move_to_front()
	_clamp_vg_floating_panel(_vg_project_explorer_window)


func _setup_ui_forms_toolbar_button() -> void:
	if is_instance_valid(_vg_ui_forms_toggle_btn):
		return

	_vg_ui_forms_toggle_btn = Button.new()
	_vg_ui_forms_toggle_btn.text = VGASIC_MAIN_SCREEN
	_vg_ui_forms_toggle_btn.tooltip_text = "Toggle VGasic workspace (Help, Code, Project Explorer, Toolbox, Properties)"
	_vg_ui_forms_toggle_btn.flat = true
	_vg_ui_forms_toggle_btn.toggle_mode = true
	_vg_ui_forms_toggle_btn.toggled.connect(_on_vg_ui_forms_toggle_toggled)
	add_control_to_container(EditorPlugin.CONTAINER_TOOLBAR, _vg_ui_forms_toggle_btn)

	_vg_tools_menu_btn = MenuButton.new()
	_vg_tools_menu_btn.text = "VG Tools ▾"
	_vg_tools_menu_btn.tooltip_text = "VG Code, Toolbox, Properties, Project Explorer, Wire Event"
	_vg_tools_menu_btn.flat = true
	var tools_popup := _vg_tools_menu_btn.get_popup()
	tools_popup.add_item("VG Code Editor (Ctrl+Shift+E)", _VG_MENU_CODE)
	tools_popup.add_item("Add VG Control — Toolbox", _VG_MENU_CTRL)
	tools_popup.add_item("VG Properties", _VG_MENU_PROPS)
	tools_popup.add_item("VG Project Explorer", _VG_MENU_PROJECT)
	tools_popup.add_separator()
	tools_popup.add_item("Wire Event", _VG_MENU_WIRE)
	tools_popup.id_pressed.connect(_on_vg_tools_menu_id_pressed)
	add_control_to_container(EditorPlugin.CONTAINER_TOOLBAR, _vg_tools_menu_btn)

	_vg_canvas_tools_menu = MenuButton.new()
	_vg_canvas_tools_menu.text = "VG Tools ▾"
	_vg_canvas_tools_menu.flat = true
	var canvas_popup := _vg_canvas_tools_menu.get_popup()
	canvas_popup.add_item("VG Code Editor", _VG_MENU_CODE)
	canvas_popup.add_item("Add VG Control", _VG_MENU_CTRL)
	canvas_popup.add_item("VG Properties", _VG_MENU_PROPS)
	canvas_popup.add_item("VG Project Explorer", _VG_MENU_PROJECT)
	canvas_popup.add_item("Wire Event", _VG_MENU_WIRE)
	canvas_popup.id_pressed.connect(_on_vg_tools_menu_id_pressed)
	add_control_to_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_canvas_tools_menu)

	_vg_panels_btn = Button.new()
	_vg_panels_btn.text = "📊 VG Panels"
	_vg_panels_btn.tooltip_text = "Open VG Panels (Immediate, Output, debugger, Vibe Code, …)"
	_vg_panels_btn.flat = true
	_vg_panels_btn.pressed.connect(_on_vg_panels_btn_pressed)
	add_control_to_container(EditorPlugin.CONTAINER_CANVAS_EDITOR_MENU, _vg_panels_btn)

	# ── VG Panels — injected into main screen tab row next to VG UI Forms ──
	_narcea_toolbar_btn = Button.new()
	_narcea_toolbar_btn.text = "📊 VG Panels"
	_narcea_toolbar_btn.tooltip_text = "Open VG Panels (Immediate, Output, debugger, Vibe Code, …). Narcea: Ctrl+Shift+N"
	_narcea_toolbar_btn.flat = true
	_narcea_toolbar_btn.pressed.connect(_on_vg_panels_btn_pressed)
	# Find the "Visual Gasic IDE" tab button and insert Narcea right after it
	var vg_ide_btn := _find_button_in_editor_tree(get_editor_interface().get_base_control(), _get_plugin_name())
	if vg_ide_btn and is_instance_valid(vg_ide_btn.get_parent()):
		var tab_parent := vg_ide_btn.get_parent()
		tab_parent.add_child(_narcea_toolbar_btn)
		tab_parent.move_child(_narcea_toolbar_btn, vg_ide_btn.get_index() + 1)
	else:
		# Fallback: add to the top toolbar if tree search failed
		add_control_to_container(EditorPlugin.CONTAINER_TOOLBAR, _narcea_toolbar_btn)

	# Now that VG toolbar is compact, append a button for every
	# enabled plugin so they appear to the right of the VG toolbar group.
	if _vg_plugin_manager and _vg_plugin_manager.has_method("setup_canvas_toolbar_buttons"):
		_vg_plugin_manager.setup_canvas_toolbar_buttons()

	# Register context menu items into Godot's native 2D editor right-click popup
	if not _ui_forms_ctx_plugin:
		var CtxScript = load("res://addons/visual_gasic/plugins/ui_forms/vg_canvas_context_menu.gd")
		if CtxScript:
			_ui_forms_ctx_plugin = CtxScript.new()
			_ui_forms_ctx_plugin.host_plugin = self
			add_context_menu_plugin(EditorContextMenuPlugin.CONTEXT_SLOT_2D_EDITOR, _ui_forms_ctx_plugin)

func _on_ui_forms_btn_pressed() -> void:
	# Create the picker Window on first use.
	if not is_instance_valid(_ui_forms_picker):
		var PickerScript = load("res://addons/visual_gasic/plugins/ui_forms/ui_forms_control_picker.gd")
		if not PickerScript:
			push_warning("[UI Forms] Could not load control picker script")
			return
		_ui_forms_picker = PickerScript.new()
		# Add to the editor base so it appears over Godot's 2D viewport
		get_editor_interface().get_base_control().add_child(_ui_forms_picker)
		_ui_forms_picker.control_chosen.connect(_on_ui_forms_control_chosen)
	_ui_forms_picker.popup_picker()

func _on_ui_forms_control_chosen(godot_type: String) -> void:
	# Arm placement — the next left-click on the 2D canvas will place.
	_ui_forms_armed_type = godot_type
	# Update the toolbar button to show what's being placed.
	if is_instance_valid(_ui_forms_btn):
		_ui_forms_btn.text = "🧩 Placing: %s (click canvas)" % godot_type


## Disarm placement mode and reset the toolbar button text.
func _ui_forms_disarm() -> void:
	_ui_forms_armed_type = ""
	if is_instance_valid(_ui_forms_btn):
		_ui_forms_btn.text = "🧩 Add Control"


# ─── Add VG Control ──────────────────────────────────────────────────────────

## VG prototype palette: [display label, prototype filename, VB6 category].
const VG_PROTOTYPE_PALETTE := [
	["Command Button", "Button.tscn"],
	["TextBox",        "LineEdit.tscn"],
	["Label",          "Label.tscn"],
	["CheckBox",       "CheckBox.tscn"],
	["ComboBox",       "OptionButton.tscn"],
	["ListBox",        "ItemList.tscn"],
	["TextEdit",       "TextEdit.tscn"],
	["Image",          "TextureRect.tscn"],
	["ProgressBar",    "ProgressBar.tscn"],
	["HSlider",        "HSlider.tscn"],
	["VSlider",        "VSlider.tscn"],
	["Panel",          "Panel.tscn"],
	["RichText",       "RichTextLabel.tscn"],
	["Timer",          "Timer.tscn"],
	["SpinBox",        "SpinBox.tscn"],
]

func _on_vg_ctrl_btn_pressed() -> void:
	_ui_forms_show_toolbox_window()

func _vg_ctrl_disarm() -> void:
	_vg_ctrl_armed_path = ""


# ─── VG Properties ───────────────────────────────────────────────────────────

func _on_vg_props_btn_pressed() -> void:
	_ui_forms_show_props_window()


func _on_vg_help_btn_pressed() -> void:
	_ensure_float_assist()
	if is_instance_valid(_vg_help_window):
		if _vg_help_window.visible:
			_vg_help_window.visible = false
			return
		_vg_help_window.visible = true
		if _current_code_edit and is_instance_valid(_current_code_edit):
			_update_native_editor_assist(_current_code_edit)


func _ensure_float_assist() -> void:
	if not _float_assist.is_empty() and is_instance_valid(_vg_help_window):
		return
	if not is_instance_valid(_vg_help_window):
		_vg_help_window = _create_floating_panel("VG Help", Vector2(320, 520))
		_vg_help_window.visible = false
		var content: VBoxContainer = _vg_help_window.get_meta("_content")
		_float_assist = _AssistFactory.create_panel()
		content.add_child(_float_assist["root"])
		get_editor_interface().get_base_control().add_child(_vg_help_window)
		_vg_help_window.position = Vector2(640, 60)
		_wire_float_assist_sprite_panel()
	elif _float_assist.is_empty():
		var content: VBoxContainer = _vg_help_window.get_meta("_content")
		_float_assist = _AssistFactory.create_panel()
		content.add_child(_float_assist["root"])
		_wire_float_assist_sprite_panel()


func _wire_float_assist_sprite_panel() -> void:
	var sp: VBoxContainer = _float_assist.get("sprite_panel")
	if sp != null and sp.has_signal("edit_in_sprite_editor_requested") \
			and not sp.has_meta("_vg_sprite_edit_wired"):
		sp.set_meta("_vg_sprite_edit_wired", true)
		sp.edit_in_sprite_editor_requested.connect(_on_sprite_data_edit_requested)
	var vp: VBoxContainer = _float_assist.get("vector_panel")
	if vp != null and vp.has_signal("edit_in_vector_editor_requested") \
			and not vp.has_meta("_vg_vector_edit_wired"):
		vp.set_meta("_vg_vector_edit_wired", true)
		vp.edit_in_vector_editor_requested.connect(_on_vector_data_edit_requested)


func _ensure_vg_help_window() -> void:
	_ensure_float_assist()


func _hook_native_assist_caret(code_edit: CodeEdit) -> void:
	if _native_assist_connected == code_edit:
		return
	if _native_assist_connected and is_instance_valid(_native_assist_connected):
		if _native_assist_connected.caret_changed.is_connected(_on_native_script_caret_moved):
			_native_assist_connected.caret_changed.disconnect(_on_native_script_caret_moved)
		if _native_assist_connected.text_changed.is_connected(_on_native_code_edit_text_changed):
			_native_assist_connected.text_changed.disconnect(_on_native_code_edit_text_changed)
		_SpriteHighlight.clear_native_lines(_native_assist_connected, _native_sprite_lines)
		_VectorHighlight.clear_native_lines(_native_assist_connected, _native_vector_lines)
		_native_sprite_lines.clear()
		_native_vector_lines.clear()
	_native_assist_connected = code_edit
	if not code_edit.caret_changed.is_connected(_on_native_script_caret_moved):
		code_edit.caret_changed.connect(_on_native_script_caret_moved)
	if not code_edit.text_changed.is_connected(_on_native_code_edit_text_changed):
		code_edit.text_changed.connect(_on_native_code_edit_text_changed)
	_ensure_float_assist()
	var sp: VBoxContainer = _float_assist.get("sprite_panel")
	if sp and sp.has_method("bind_code_edit"):
		sp.bind_code_edit(code_edit)
	var vp: VBoxContainer = _float_assist.get("vector_panel")
	if vp and vp.has_method("bind_code_edit"):
		vp.bind_code_edit(code_edit)
	_wire_float_assist_sprite_panel()
	_hook_native_sprite_context_menu(code_edit)


func _hook_native_sprite_context_menu(code_edit: CodeEdit) -> void:
	if code_edit.has_meta("_vg_sprite_ctx_hooked"):
		return
	code_edit.set_meta("_vg_sprite_ctx_hooked", true)
	var attach := func() -> void:
		var menu := code_edit.get_menu()
		if menu == null:
			return
		const VGThemeUtil = preload("res://addons/visual_gasic/vg_theme_utils.gd")
		VGThemeUtil.style_popup(menu)
		if menu.has_meta("_vg_sprite_popup_hooked"):
			return
		menu.set_meta("_vg_sprite_popup_hooked", true)
		menu.about_to_popup.connect(_on_native_code_menu_about_to_popup.bind(code_edit))
		if not menu.id_pressed.is_connected(_on_native_code_menu_id_pressed):
			menu.id_pressed.connect(_on_native_code_menu_id_pressed)
	if code_edit.is_inside_tree():
		attach.call()
	else:
		code_edit.tree_entered.connect(attach, CONNECT_ONE_SHOT)


func _on_native_code_menu_about_to_popup(code_edit: CodeEdit) -> void:
	var menu := code_edit.get_menu()
	if menu == null:
		return
	for i in range(menu.item_count - 1, -1, -1):
		if menu.get_item_id(i) == NATIVE_SPRITE_MENU_ID:
			if i > 0 and menu.is_item_separator(i - 1):
				menu.remove_item(i - 1)
				i -= 1
			menu.remove_item(i)
			break
	var script_path := ""
	var se := get_editor_interface().get_script_editor()
	if se and se.get_current_script():
		script_path = se.get_current_script().resource_path
	if not script_path.ends_with(".vg"):
		return
	var sec := _SpriteResolver.resolve_at_line(code_edit.text, code_edit.get_caret_line())
	if sec.is_empty():
		return
	menu.add_separator()
	menu.add_item("Edit Sprite Data as Image…", NATIVE_SPRITE_MENU_ID)


func _on_native_code_menu_id_pressed(id: int) -> void:
	if id != NATIVE_SPRITE_MENU_ID:
		return
	_open_native_sprite_data_editor()


func _open_native_sprite_data_editor() -> void:
	var code_edit := _get_vg_assist_code_edit()
	if code_edit == null:
		_on_vg_help_btn_pressed()
		var tabs: TabContainer = _float_assist.get("tabs")
		if tabs:
			tabs.current_tab = 1
		return
	var sec := _SpriteResolver.resolve_at_line(code_edit.text, code_edit.get_caret_line())
	if sec.is_empty():
		_on_vg_help_btn_pressed()
		var tabs2: TabContainer = _float_assist.get("tabs")
		if tabs2:
			tabs2.current_tab = 1
		return
	open_sprite_data_editor(code_edit, sec)


func _on_native_script_caret_moved() -> void:
	if _vg_assist_prefers_embedded_code_editor():
		return
	if _current_code_edit and is_instance_valid(_current_code_edit):
		_update_native_editor_assist(_current_code_edit)


func _vg_assist_prefers_embedded_code_editor() -> bool:
	if not is_instance_valid(_embedded_code_editor):
		return false
	if _vg_workspace_session_active:
		return true
	if is_instance_valid(_vg_code_editor_float) and _vg_code_editor_float.visible:
		return true
	return false


func _get_vg_assist_code_edit() -> CodeEdit:
	if _vg_assist_prefers_embedded_code_editor() and is_instance_valid(_embedded_code_editor):
		var ce: CodeEdit = _embedded_code_editor.get_code_edit()
		if ce and is_instance_valid(ce):
			return ce
	if _current_code_edit and is_instance_valid(_current_code_edit):
		return _current_code_edit
	return null


func _resolve_vg_assist_script_path(fallback_code_edit: CodeEdit) -> String:
	if _vg_assist_prefers_embedded_code_editor() and is_instance_valid(_embedded_code_editor):
		var emb: String = ""
		if _embedded_code_editor.has_method("get_file_path"):
			emb = str(_embedded_code_editor.get_file_path())
		if not emb.is_empty():
			return emb
	var se := get_editor_interface().get_script_editor()
	if se and se.get_current_script():
		return str(se.get_current_script().resource_path)
	if fallback_code_edit and is_instance_valid(fallback_code_edit):
		return str(fallback_code_edit.get_meta("vg_script_path", ""))
	return ""


func _update_native_editor_assist(code_edit: CodeEdit) -> void:
	var active := _get_vg_assist_code_edit()
	if active:
		code_edit = active
	if code_edit == null:
		return
	_ensure_float_assist()
	if _float_assist.is_empty():
		return
	var script_path := _resolve_vg_assist_script_path(code_edit)
	var is_vg := script_path.ends_with(".vg")
	var help_label: RichTextLabel = _float_assist.get("help_label")
	var help_scroll: ScrollContainer = _float_assist.get("help_scroll")
	var sprite_panel: Control = _float_assist.get("sprite_panel")
	var vector_panel: Control = _float_assist.get("vector_panel")
	var tabs: TabContainer = _float_assist.get("tabs")
	var state: Dictionary = _float_assist.get("state", {})
	if is_vg:
		_EditorAssist.caret_assist_update(code_edit, help_label, sprite_panel, state, help_scroll, vector_panel)
	else:
		_EditorAssist.caret_assist_update(code_edit, help_label, null, state, help_scroll, null)
		if sprite_panel and sprite_panel.has_method("clear_section"):
			sprite_panel.clear_section()
		if vector_panel and vector_panel.has_method("clear_section"):
			vector_panel.clear_section()
	_float_assist["state"] = state
	if is_vg and tabs:
		_AssistFactory.update_context_tab(tabs, state)
	_apply_native_data_highlights(code_edit, script_path)


func _apply_native_data_highlights(code_edit: CodeEdit, script_path: String) -> void:
	if code_edit == null:
		return
	_SpriteHighlight.clear_native_lines(code_edit, _native_sprite_lines)
	_VectorHighlight.clear_native_lines(code_edit, _native_vector_lines)
	_native_sprite_lines.clear()
	_native_vector_lines.clear()
	if not script_path.ends_with(".vg"):
		return
	var caret := code_edit.get_caret_line()
	_native_sprite_lines = _SpriteHighlight.paint_native_lines(code_edit, code_edit.text, caret)
	_native_vector_lines = _VectorHighlight.paint_native_lines(code_edit, code_edit.text, caret)


func _on_native_code_edit_text_changed() -> void:
	if _current_code_edit and is_instance_valid(_current_code_edit):
		var path := ""
		var se := get_editor_interface().get_script_editor()
		if se and se.get_current_script():
			path = se.get_current_script().resource_path
		if not _native_stale_applying and path.ends_with(".vg"):
			_dual_editor_bridge.note_modified(path, _DualEditorBridge.SIDE_NATIVE)
		_apply_native_data_highlights(_current_code_edit, path)
	_poll_dual_editor_stale.call_deferred()


func _on_embedded_buffer_edited(path: String) -> void:
	if path.ends_with(".vg"):
		_dual_editor_bridge.note_modified(path, _DualEditorBridge.SIDE_EMBEDDED)
	_poll_dual_editor_stale.call_deferred()


func _on_embedded_file_loaded(path: String) -> void:
	if is_instance_valid(_project_explorer) and _project_explorer.has_method("select_file"):
		_project_explorer.select_file(path)


func _on_embedded_stale_banner_dismissed(path: String) -> void:
	_dual_editor_bridge.dismiss_warning(path, _DualEditorBridge.SIDE_EMBEDDED)


func _native_vg_editor_state() -> Dictionary:
	var out := {"path": "", "text": "", "open": false}
	var se := get_editor_interface().get_script_editor()
	if se == null:
		return out
	var scr = se.get_current_script()
	if scr == null:
		return out
	var path: String = scr.resource_path
	if not path.ends_with(".vg"):
		return out
	out["path"] = path
	out["open"] = true
	if _current_code_edit and is_instance_valid(_current_code_edit):
		out["text"] = _current_code_edit.text
	return out


func _poll_dual_editor_stale() -> void:
	if not is_instance_valid(_embedded_code_editor):
		return
	var emb_path: String = _embedded_code_editor.get_file_path() if _embedded_code_editor.has_method("get_file_path") else ""
	var emb_text: String = _embedded_code_editor.get_buffer_text() if _embedded_code_editor.has_method("get_buffer_text") else ""
	var native := _native_vg_editor_state()
	if emb_path.is_empty() or not bool(native.get("open", false)):
		if _embedded_code_editor.has_method("set_dual_editor_stale"):
			_embedded_code_editor.set_dual_editor_stale(false)
		_hide_native_stale_strip()
		return
	if str(native.get("path", "")) != emb_path:
		if _embedded_code_editor.has_method("set_dual_editor_stale"):
			_embedded_code_editor.set_dual_editor_stale(false)
		_hide_native_stale_strip()
		return
	var verdict: Dictionary = _dual_editor_bridge.evaluate(
		emb_path, emb_text, str(native.get("text", "")), true)
	if _embedded_code_editor.has_method("set_dual_editor_stale"):
		_embedded_code_editor.set_dual_editor_stale(
			bool(verdict.get("embedded_stale", false)) and not _dual_editor_bridge.is_warning_dismissed(emb_path, _DualEditorBridge.SIDE_EMBEDDED),
			str(verdict.get("authority_label", ""))
		)
	if bool(verdict.get("native_stale", false)) and not _dual_editor_bridge.is_warning_dismissed(emb_path, _DualEditorBridge.SIDE_NATIVE):
		_show_native_stale_strip(str(verdict.get("authority_label", "")))
	else:
		_hide_native_stale_strip()


func _refresh_embedded_from_native_editor() -> void:
	if not is_instance_valid(_embedded_code_editor) or _current_code_edit == null:
		return
	var native := _native_vg_editor_state()
	var path: String = _embedded_code_editor.get_file_path()
	if path.is_empty() or str(native.get("path", "")) != path:
		return
	if _embedded_code_editor.has_method("apply_peer_buffer"):
		_embedded_code_editor.apply_peer_buffer(str(native.get("text", "")))
	_poll_dual_editor_stale()


func _refresh_native_from_embedded_editor() -> void:
	if not is_instance_valid(_embedded_code_editor) or _current_code_edit == null:
		return
	var path: String = _embedded_code_editor.get_file_path()
	var native := _native_vg_editor_state()
	if path.is_empty() or str(native.get("path", "")) != path:
		return
	_native_stale_applying = true
	_current_code_edit.text = _embedded_code_editor.get_buffer_text()
	_native_stale_applying = false
	_hide_native_stale_strip()
	_poll_dual_editor_stale()


func _ensure_native_stale_strip(code_edit: CodeEdit) -> void:
	if _native_stale_strip == null:
		_native_stale_strip = PanelContainer.new()
		_native_stale_strip.name = "NativeStaleStrip"
		var sb := StyleBoxFlat.new()
		sb.bg_color = Color(0.95, 0.82, 0.45, 0.95)
		sb.border_color = Color(0.72, 0.52, 0.12)
		sb.set_border_width_all(1)
		sb.content_margin_left = 8
		sb.content_margin_right = 8
		sb.content_margin_top = 4
		sb.content_margin_bottom = 4
		_native_stale_strip.add_theme_stylebox_override("panel", sb)
		var row := HBoxContainer.new()
		row.add_theme_constant_override("separation", 8)
		var icon := Label.new()
		icon.text = "⚠"
		_VGThemeUtils.style_light_toolbar_label(icon)
		row.add_child(icon)
		var lbl := Label.new()
		lbl.name = "StaleLabel"
		lbl.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		lbl.add_theme_font_size_override("font_size", 11)
		_VGThemeUtils.style_light_toolbar_label(lbl)
		row.add_child(lbl)
		var refresh_btn := Button.new()
		refresh_btn.text = "Refresh"
		refresh_btn.pressed.connect(_refresh_native_from_embedded_editor)
		row.add_child(refresh_btn)
		var dismiss_btn := Button.new()
		dismiss_btn.text = "Dismiss"
		dismiss_btn.pressed.connect(_on_native_stale_banner_dismissed)
		row.add_child(dismiss_btn)
		_native_stale_strip.add_child(row)
	var parent := code_edit.get_parent()
	if parent == null:
		return
	if _native_stale_injected_parent != parent:
		if _native_stale_strip.get_parent():
			_native_stale_strip.get_parent().remove_child(_native_stale_strip)
		parent.add_child(_native_stale_strip)
		parent.move_child(_native_stale_strip, 0)
		_native_stale_injected_parent = parent


func _show_native_stale_strip(authority_label: String) -> void:
	if _current_code_edit == null:
		return
	_ensure_native_stale_strip(_current_code_edit)
	var where := authority_label if not authority_label.is_empty() else "VG Code view"
	var lbl := _native_stale_strip.find_child("StaleLabel", true, false) as Label
	if lbl:
		lbl.text = "Out of date — %s has newer changes. Refresh to match." % where
	_native_stale_strip.visible = true


func _hide_native_stale_strip() -> void:
	if is_instance_valid(_native_stale_strip):
		_native_stale_strip.visible = false


func _on_native_stale_banner_dismissed() -> void:
	_hide_native_stale_strip()
	var native := _native_vg_editor_state()
	var path: String = str(native.get("path", ""))
	if not path.is_empty():
		_dual_editor_bridge.dismiss_warning(path, _DualEditorBridge.SIDE_NATIVE)


func _on_vg_panels_btn_pressed() -> void:
	if is_instance_valid(_ide_layout) and _ide_layout.visible and _showing_code_view:
		# Already in VG IDE Code view — bottom tabs are embedded; just show them.
		if is_instance_valid(_embedded_code_editor):
			var bp: Variant = _embedded_code_editor.get_bottom_panel() if _embedded_code_editor.has_method("get_bottom_panel") else null
			if bp is Control:
				(bp as Control).visible = true
		return
	_toggle_vg_bottom_float_window(false)


# ─── Wire Event ──────────────────────────────────────────────────────────────

func _on_wire_event_btn_pressed() -> void:
	var sel := get_editor_interface().get_selection().get_selected_nodes()
	if sel.is_empty():
		OS.alert("Select a control in the Scene tree first.", "No Selection")
		return
	var node: Node = sel[0]
	if not (node is Control):
		OS.alert("'%s' is not a Control node. Select a Button, TextBox, etc." % node.name, "Not a Control")
		return
	var ctrl := node as Control
	var godot_type := ctrl.get_class()
	_ui_forms_wire_stub(ctrl, godot_type)
	# Open the .vg file in the code editor and navigate to the stub.
	var scene_root := get_editor_interface().get_edited_scene_root()
	if scene_root:
		var scene_path := scene_root.scene_file_path
		if not scene_path.is_empty():
			var vg_path := scene_path.get_basename() + ".vg"
			if FileAccess.file_exists(vg_path):
				var primary_event: String = {
					"Button": "Click", "CheckBox": "Click", "OptionButton": "Click",
					"LineEdit": "Change", "TextEdit": "Change", "ItemList": "Click",
					"Label": "Click",
				}.get(godot_type, "Click")
				var sub_name := "%s_%s" % [ctrl.name, primary_event]
				if has_method("_open_in_embedded_editor"):
					_open_in_embedded_editor(vg_path, sub_name, "")
				elif is_instance_valid(_embedded_code_editor):
					_embedded_code_editor.load_file(vg_path)
				print("[Wire Event] Wired %s → %s" % [ctrl.name, sub_name])
			else:
				OS.alert("No .vg script found for this scene.\nExpected: %s" % vg_path, "No .vg Script")


static func _ui_forms_default_world_size(godot_type: String) -> Vector2:
	match godot_type:
		"Label":        return Vector2(96,  24)
		"LineEdit":     return Vector2(140, 30)
		"CheckBox":     return Vector2(120, 28)
		"OptionButton": return Vector2(140, 30)
		"ItemList":     return Vector2(140, 100)
		_:              return Vector2(100, 30)


## Convert 2D canvas event position to world coordinates.
func _ui_forms_screen_to_world(screen_pos: Vector2) -> Vector2:
	var vp := get_editor_interface().get_editor_viewport_2d()
	if vp:
		return vp.get_canvas_transform().affine_inverse() * screen_pos
	return screen_pos


## Instantiate godot_type at the world position that corresponds to screen_pos.
func _ui_forms_place_at_screen(godot_type: String, screen_pos: Vector2) -> void:
	var edited := get_editor_interface().get_edited_scene_root()
	if not edited:
		print("[UI Forms] No scene open — create a root node first, then place controls")
		OS.alert("Create a root node first (2D Scene / User Interface), then place controls.", "No Scene Open")
		return

	var world_pos := _ui_forms_screen_to_world(screen_pos)

	var parent: Node = edited
	if not (edited is Control):
		for child in edited.get_children():
			if child is Control:
				parent = child
				break

	var ctrl: Control = ClassDB.instantiate(godot_type) as Control
	if not ctrl:
		push_warning("[UI Forms] %s is not a Control" % godot_type)
		return

	# VB6 naming: count siblings of the same type using the prefix map
	const VB6_PREFIX_MAP := {
		"Button": "Command", "Label": "Label", "LineEdit": "Text", "TextEdit": "Text",
		"CheckBox": "Check", "OptionButton": "Combo", "ItemList": "List",
	}
	var vb6_prefix: String = VB6_PREFIX_MAP.get(godot_type, godot_type)
	var count := 0
	for c in parent.get_children():
		if c.name.begins_with(vb6_prefix):
			count += 1
	ctrl.name = vb6_prefix + str(count + 1)
	ctrl.position = world_pos
	ctrl.custom_minimum_size = _ui_forms_default_world_size(godot_type)
	ctrl.size = ctrl.custom_minimum_size
	if ctrl.has_method("set_text"):
		ctrl.set_text(ctrl.name)

	# Integrate with editor undo/redo so Ctrl+Z works and scene is marked modified.
	var undo_redo := get_undo_redo()
	undo_redo.create_action("Place %s" % ctrl.name)
	undo_redo.add_do_method(parent, "add_child", ctrl, true)
	undo_redo.add_do_method(ctrl, "set_owner", edited)
	undo_redo.add_undo_method(parent, "remove_child", ctrl)
	undo_redo.commit_action()

	get_editor_interface().get_selection().clear()
	get_editor_interface().get_selection().add_node(ctrl)
	print("[UI Forms] Placed %s at %s" % [ctrl.name, world_pos])


func _ui_forms_wire_stub(ctrl: Control, godot_type: String) -> void:
	var scene_path := get_editor_interface().get_edited_scene_root().scene_file_path
	if scene_path.is_empty():
		return
	var vg_path := scene_path.get_basename() + ".vg"
	if not FileAccess.file_exists(vg_path):
		return

	var primary_event := {
		"Button": "Click", "CheckBox": "Click", "OptionButton": "Click",
		"LineEdit": "Change", "TextEdit": "Change", "ItemList": "Click",
		"Label": "Click",
	}.get(godot_type, "Click")

	var stub := "\nSub %s_%s()\n\nEnd Sub\n" % [ctrl.name, primary_event]
	var existing := FileAccess.get_file_as_string(vg_path)
	if stub.strip_edges() in existing:
		return
	var f := FileAccess.open(vg_path, FileAccess.READ_WRITE)
	if f:
		f.seek_end()
		f.store_string(stub)
		f.close()
		EditorInterface.get_resource_filesystem().update_file(vg_path)


# =============================================================================
# UI FORMS — Floating Toolbox + floating Properties (opened from context menu)
# =============================================================================

## Creates a draggable, resizable floating panel (PanelContainer in same viewport,
## NOT a Window). This enables drag-and-drop to work — the C++ Toolbox's drag
## data flows through the same viewport as the 2D canvas, so _process polling
## detects it via gui_is_dragging() + Engine._vg_active_drag meta.
func _create_floating_panel(title: String, panel_size: Vector2) -> PanelContainer:
	var panel := PanelContainer.new()
	panel.theme = _build_vb6_theme()
	panel.custom_minimum_size = Vector2(200, 200)
	panel.size = panel_size
	# VB6 light background matching the IDE
	var panel_bg: Color = _theme.get("panel_background", Color("#F0EDE8"))
	var panel_border: Color = _theme.get("panel_border", Color(0.72, 0.71, 0.68))
	var sb := StyleBoxFlat.new()
	sb.bg_color = panel_bg
	sb.border_color = panel_border
	sb.set_border_width_all(1)
	sb.set_corner_radius_all(2)
	sb.content_margin_left = 2; sb.content_margin_right = 2
	sb.content_margin_top = 2; sb.content_margin_bottom = 2
	panel.add_theme_stylebox_override("panel", sb)

	var vbox := VBoxContainer.new()
	vbox.size_flags_vertical = Control.SIZE_EXPAND_FILL
	vbox.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	panel.add_child(vbox)

	# Title bar (draggable + close button)
	var title_bar := HBoxContainer.new()
	title_bar.custom_minimum_size = Vector2(0, 22)
	var title_bar_sb := StyleBoxFlat.new()
	title_bar_sb.bg_color = Color(0.25, 0.35, 0.60)
	title_bar_sb.content_margin_left = 4; title_bar_sb.content_margin_right = 2
	title_bar_sb.content_margin_top = 1; title_bar_sb.content_margin_bottom = 1
	title_bar.add_theme_stylebox_override("panel", title_bar_sb)
	# HBoxContainer doesn't use "panel" stylebox; wrap in a PanelContainer
	var title_panel := PanelContainer.new()
	title_panel.add_theme_stylebox_override("panel", title_bar_sb)
	title_panel.add_child(title_bar)
	vbox.add_child(title_panel)

	var title_label := Label.new()
	title_label.text = title
	title_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	title_label.add_theme_color_override("font_color", Color.WHITE)
	title_bar.add_child(title_label)
	var close_btn := Button.new()
	close_btn.text = "✕"
	close_btn.flat = true
	close_btn.custom_minimum_size = Vector2(20, 20)
	close_btn.add_theme_color_override("font_color", Color.WHITE)
	close_btn.pressed.connect(func(): panel.visible = false)
	title_bar.add_child(close_btn)

	# Make title bar draggable
	title_panel.set_meta("_dragging", false)
	title_panel.set_meta("_drag_offset", Vector2.ZERO)
	title_panel.gui_input.connect(func(event: InputEvent):
		if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
			if event.pressed:
				title_panel.set_meta("_dragging", true)
				title_panel.set_meta("_drag_offset", event.global_position - panel.position)
				title_panel.accept_event()
			else:
				title_panel.set_meta("_dragging", false)
				if panel.has_meta("_geom_save_callable"):
					var save_cb: Callable = panel.get_meta("_geom_save_callable")
					if save_cb.is_valid():
						save_cb.call()
		elif event is InputEventMouseMotion and title_panel.get_meta("_dragging"):
			panel.position = event.global_position - title_panel.get_meta("_drag_offset")
			title_panel.accept_event()
	)

	# Content area (where the actual toolbox/inspector goes)
	var content := VBoxContainer.new()
	content.size_flags_vertical = Control.SIZE_EXPAND_FILL
	content.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	vbox.add_child(content)
	panel.set_meta("_content", content)

	# Resize handle (bottom-right corner)
	var resize_handle := Control.new()
	resize_handle.custom_minimum_size = Vector2(12, 12)
	resize_handle.size_flags_horizontal = Control.SIZE_SHRINK_END
	resize_handle.mouse_default_cursor_shape = Control.CURSOR_FDIAGSIZE
	resize_handle.set_meta("_resizing", false)
	resize_handle.gui_input.connect(func(event: InputEvent):
		if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
			if event.pressed:
				resize_handle.set_meta("_resizing", true)
				resize_handle.accept_event()
			else:
				resize_handle.set_meta("_resizing", false)
				if panel.has_meta("_geom_save_callable"):
					var save_cb: Callable = panel.get_meta("_geom_save_callable")
					if save_cb.is_valid():
						save_cb.call()
		elif event is InputEventMouseMotion and resize_handle.get_meta("_resizing"):
			var new_size = event.global_position - panel.position + Vector2(4, 4)
			new_size.x = maxf(new_size.x, 200.0)
			new_size.y = maxf(new_size.y, 150.0)
			panel.size = new_size
			resize_handle.accept_event()
	)
	vbox.add_child(resize_handle)

	return panel


## Recursively find the first Button with the given text in the editor UI tree.
## Used to locate main screen tab buttons (2D, 3D, Visual Gasic IDE, etc.)
## so we can inject the Vibe Code button directly next to them.
func _find_button_in_editor_tree(node: Node, text: String) -> Button:
	if node is Button and (node as Button).text == text:
		return node as Button
	for child in node.get_children():
		var result := _find_button_in_editor_tree(child, text)
		if result:
			return result
	return null

# ─── Floating Toolbox Panel (same viewport — drag-and-drop works) ────────────

func _ui_forms_show_toolbox_window() -> void:
	if is_instance_valid(_ui_forms_toolbox_window):
		if _ui_forms_toolbox_window.visible:
			_ui_forms_toolbox_window.visible = false
		else:
			_ui_forms_toolbox_window.visible = true
		return

	_ui_forms_toolbox_window = _create_floating_panel("Toolbox", Vector2(280, 560))
	_ui_forms_toolbox_window.set_meta("_geom_save_callable", Callable(self, "_save_vg_workspace_geometry"))

	# Use the same C++ VisualGasicToolbox + VB6 restyling as the IDE
	var content_area = _ui_forms_toolbox_window.get_meta("_content")
	if ClassDB.class_exists("VisualGasicToolbox"):
		var real_tb = ClassDB.instantiate("VisualGasicToolbox")
		real_tb.size_flags_vertical = Control.SIZE_EXPAND_FILL
		real_tb.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		content_area.add_child(real_tb)
		# Register extras (same as IDE)
		if real_tb.has_method("add_tool"):
			_register_extra_tools_on(real_tb)
			_register_godot_native_tools_on(real_tb)
		# Wire tool_selected → FormDesigner (VG IDE) or direct placement (Godot 2D)
		if real_tb.has_signal("tool_selected"):
			real_tb.tool_selected.connect(_on_floating_toolbox_selected)
		# Apply VB6 list-style restyling (deferred so nodes are in tree)
		call_deferred("_restyle_toolbox_instance", real_tb)
	else:
		var lbl := Label.new()
		lbl.text = "VisualGasicToolbox not available\n(GDExtension not loaded)"
		content_area.add_child(lbl)

	get_editor_interface().get_base_control().add_child(_ui_forms_toolbox_window)
	# Position near top-left of editor viewport
	_ui_forms_toolbox_window.position = Vector2(180, 60)


## Handle tool selection from the floating Toolbox window.
## Since drag-and-drop can't cross Godot Windows, we place the control
## directly at the center of the visible 2D viewport (like VB6 double-click).
func _on_floating_toolbox_selected(ctrl_class: String, scene_path: String) -> void:
	if ctrl_class.is_empty() or scene_path.is_empty():
		return
	# If C++ FormDesigner is active and visible on screen, route to it normally
	if is_instance_valid(_form_designer) and _form_designer.is_visible_in_tree():
		_on_toolbox_tool_selected(ctrl_class, scene_path)
		return
	# Direct placement: compute viewport center in world coords.
	# MUST defer — this signal fires from the C++ VisualGasicToolbox during its
	# own processing. Calling load(), add_child(), or set_main_screen_editor()
	# synchronously inside the signal callback can trigger a SIGSEGV (the C++
	# extension is still mid-call and Godot re-enters internal state).
	call_deferred("_floating_toolbox_place_deferred", ctrl_class, scene_path)


## Deferred handler for floating toolbox placement (called outside signal dispatch).
func _floating_toolbox_place_deferred(ctrl_class: String, scene_path: String) -> void:
	var root = get_editor_interface().get_edited_scene_root()
	if not root:
		push_warning("[VG Toolbox] No edited scene root")
		return
	var drag_data := {
		"type": "vg_control",
		"scene_path": scene_path,
		"control_class": ctrl_class,
		"class_name": ctrl_class,
	}
	if _is_godot_3d_tool_drop(drag_data):
		drag_data["category"] = "Godot 3D"
		EditorInterface.set_main_screen_editor("3D")
		drag_data["drop_position_3d"] = _compute_3d_drop_position()
	else:
		var viewport = get_editor_interface().get_editor_viewport_2d()
		if not viewport:
			push_warning("[VG Toolbox] No 2D viewport")
			return
		var vp_center = viewport.size / 2.0
		var canvas_xform = viewport.get_canvas_transform()
		var world_pos = canvas_xform.affine_inverse() * Vector2(vp_center)
		var form_offset := Vector2.ZERO
		if root is Window:
			form_offset = Vector2(root.position)
		elif root is Control:
			form_offset = root.position
		drag_data["drop_position"] = (world_pos - form_offset).snapped(Vector2(8, 8))
	_handle_vg_drop_delayed(drag_data)


## Register extra GDScript tools on a given VisualGasicToolbox instance.
func _register_extra_tools_on(tb) -> void:
	tb.add_tool("Spinner", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/Spinner.tscn")
	tb.add_tool("BusyDots", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/BusyDots.tscn")
	tb.add_tool("ToggleSwitch", "Control", "CheckBox", "res://addons/visual_gasic/prototypes/ToggleSwitch.tscn")
	tb.add_tool("ColorPicker", "ColorPickerButton", "ColorPickerButton", "res://addons/visual_gasic/prototypes/ColorPickerButton.tscn")
	tb.add_tool("LinkButton", "LinkButton", "LinkButton", "res://addons/visual_gasic/prototypes/LinkButton.tscn")
	tb.add_tool("HSplit", "HSplitContainer", "HSplitContainer", "res://addons/visual_gasic/prototypes/HSplit.tscn")
	tb.add_tool("VSplit", "VSplitContainer", "VSplitContainer", "res://addons/visual_gasic/prototypes/VSplit.tscn")
	tb.add_tool("VideoPlayer", "VideoStreamPlayer", "VideoStreamPlayer", "res://addons/visual_gasic/prototypes/VideoPlayer.tscn")
	tb.add_tool("Expander", "VBoxContainer", "VBoxContainer", "res://addons/visual_gasic/prototypes/Expander.tscn")
	tb.add_tool("Breadcrumbs", "HBoxContainer", "HBoxContainer", "res://addons/visual_gasic/prototypes/Breadcrumbs.tscn")
	tb.add_tool("PixelProgressBar", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/PixelProgressBar.tscn", "Game UI")
	tb.add_tool("SegmentedProgressBar", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/SegmentedProgressBar.tscn", "Game UI")
	tb.add_tool("RetroLifeBar", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/RetroLifeBar.tscn", "Game UI")
	tb.add_tool("CircularProgress", "Control", "ProgressBar", "res://addons/visual_gasic/prototypes/game_ui/CircularProgress.tscn", "Game UI")
	tb.add_tool("Badge", "Control", "Label", "res://addons/visual_gasic/prototypes/game_ui/Badge.tscn", "Game UI")
	if tb.has_method("mark_defaults"):
		tb.mark_defaults()


## Restyle a VisualGasicToolbox instance to VB6 TwinBasic list layout.
## Replicates _restyle_toolbox_buttons() + _wrap_toolbox_grids_in_scroll()
## from the VG IDE, applying the same VB6 theme, button styles, and scroll wrap.
func _restyle_toolbox_instance(cpp_toolbox) -> void:
	if not is_instance_valid(cpp_toolbox):
		return

	# ── 1. Apply the full VB6 theme (fixes dark bg, tab colors, text) ──
	var toolbox_theme := _build_vb6_theme()
	var tooltip_sb := StyleBoxFlat.new()
	tooltip_sb.bg_color = Color(1.0, 1.0, 0.94)
	tooltip_sb.border_color = Color(0.0, 0.0, 0.0)
	tooltip_sb.set_border_width_all(1)
	tooltip_sb.set_content_margin_all(4)
	toolbox_theme.set_stylebox("panel", "TooltipPanel", tooltip_sb)
	toolbox_theme.set_color("font_color", "TooltipLabel", Color.BLACK)
	cpp_toolbox.theme = toolbox_theme

	# ── 2. Override PanelContainer panel style ──
	var panel_bg: Color = _theme.get("panel_background", Color("#F0EDE8"))
	var toolbox_panel_sb := StyleBoxFlat.new()
	toolbox_panel_sb.bg_color = panel_bg
	toolbox_panel_sb.set_content_margin_all(0)
	cpp_toolbox.add_theme_stylebox_override("panel", toolbox_panel_sb)

	# ── 3. Find TabContainer ──
	var tabs: TabContainer = null
	for c in cpp_toolbox.get_children():
		if c is TabContainer:
			tabs = c
			break
	if not tabs:
		return
	tabs.size_flags_vertical = Control.SIZE_EXPAND_FILL
	tabs.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	# Style TabContainer panel
	var tab_panel_sb := StyleBoxFlat.new()
	tab_panel_sb.bg_color = panel_bg
	tab_panel_sb.content_margin_left = 2
	tab_panel_sb.content_margin_right = 2
	tab_panel_sb.content_margin_top = 2
	tab_panel_sb.content_margin_bottom = 2
	tabs.add_theme_stylebox_override("panel", tab_panel_sb)
	_style_toolbox_tab_panels(tabs, panel_bg)

	# ── 4. Load icons and display names ──
	var _VB6Icons = load("res://addons/visual_gasic/vb6_toolbox_icons.gd")
	if not _VB6Icons:
		return
	var vb6_icons: Dictionary = _VB6Icons.create_all(20)

	var display_names := {
		"Pointer": "Pointer", "Picture": "PictureBox", "ScreenBox": "ScreenBox", "Label": "Label",
		"TextBox": "TextBox", "Button": "CommandButton", "CheckBox": "CheckBox",
		"ComboBox": "ComboBox", "Frame": "Frame", "GroupBox": "GroupBox",
		"ListBox": "ListBox", "TreeView": "TreeView", "HScroll": "HScrollBar",
		"VScroll": "VScrollBar", "ProgressBar": "ProgressBar", "HSlider": "HSlider",
		"VSlider": "VSlider", "SpinBox": "SpinBox", "Shape": "Shape",
		"HLine": "Line", "VLine": "Line", "RichText": "RichTextBox",
		"TextArea": "TextArea", "TabStrip": "TabStrip", "Timer": "Timer",
		"Files": "FileDialog", "VGComboBox": "VGComboBox",
		"RadioButton": "RadioButton", "MenuBar": "MenuBar",
		"PictureButton": "PictureButton", "Line": "Line",
		"DriveListBox": "DriveListBox", "FlexGrid": "FlexGrid",
		"Form": "Form", "Option": "Option", "CommonDialog": "CommonDialog",
		"ColorBtn": "ColorBtn", "Video": "Video", "Viewport": "Viewport",
		"Spinner": "Spinner", "BusyDots": "BusyDots",
		"ToggleSwitch": "ToggleSwitch", "ColorPicker": "ColorPicker",
		"LinkButton": "LinkButton", "HSplit": "HSplit", "VSplit": "VSplit",
		"VideoPlayer": "VideoPlayer", "Expander": "Expander",
		"Breadcrumbs": "Breadcrumbs",
	}
	var icon_key_map := {"DriveListBox": "DriveList"}
	var tool_tips := {}
	var comp_descriptions := {}

	# ── 5. Style all grids (including nested Godot 2D/3D sub-tabs) ──
	_foreach_toolbox_grid(tabs, func(grid: GridContainer):
		_style_toolbox_grid_buttons(grid, display_names, tool_tips, vb6_icons, icon_key_map, comp_descriptions)
	)

	# ── 6. Wrap grids in ScrollContainers ──
	for c in tabs.get_children():
		if c is GridContainer:
			_wrap_single_toolbox_grid(tabs, c)
		elif c is TabContainer:
			_wrap_nested_toolbox_subtabs(c as TabContainer)


# ─── Floating VG Properties Panel ─────────────────────────────────────────────

func _ui_forms_show_props_window() -> void:
	if is_instance_valid(_ui_forms_props_window):
		if _ui_forms_props_window.visible:
			_ui_forms_props_window.visible = false
		else:
			_ui_forms_props_window.visible = true
			_ui_forms_props_refresh()
		return

	_ui_forms_props_window = _create_floating_panel("Properties", Vector2(300, 700))
	_ui_forms_props_window.set_meta("_geom_save_callable", Callable(self, "_save_vg_workspace_geometry"))

	var content_area = _ui_forms_props_window.get_meta("_content")
	var inspector_script = load("res://addons/visual_gasic/simple_inspector.gd")
	if inspector_script:
		var inspector = inspector_script.new()
		inspector.size_flags_vertical = Control.SIZE_EXPAND_FILL
		inspector.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		# Apply VB6 theme so colors match the IDE
		inspector.theme = _build_vb6_theme()
		if inspector.has_method("setup"):
			inspector.setup(self)
		content_area.add_child(inspector)
		_ui_forms_props_window.set_meta("_inspector", inspector)
	else:
		var lbl := Label.new()
		lbl.text = "Properties inspector not found"
		content_area.add_child(lbl)

	get_editor_interface().get_base_control().add_child(_ui_forms_props_window)
	_ui_forms_props_window.position = Vector2(900, 60)

	# Connect to editor selection changes
	get_editor_interface().get_selection().selection_changed.connect(_ui_forms_props_refresh)
	_ui_forms_props_refresh()


## Refresh the floating properties window for the currently selected node.
func _ui_forms_props_refresh() -> void:
	if not is_instance_valid(_ui_forms_props_window) or not _ui_forms_props_window.visible:
		return
	var inspector = _ui_forms_props_window.get_meta("_inspector") if _ui_forms_props_window.has_meta("_inspector") else null
	if not inspector:
		return
	var sel = get_editor_interface().get_selection().get_selected_nodes()
	if sel.size() == 1 and inspector.has_method("update_properties"):
		inspector.update_properties(sel[0])
	elif inspector.has_method("clear_properties"):
		inspector.clear_properties()


# =============================================================================
# HOVER LINK WATCHER — open https:// [url] clicks from VG tooltip docs in
# the user's real browser instead of Godot's internal help browser.
# =============================================================================

func _on_node_added_for_help_links(node: Node) -> void:
	# EditorHelpBit is the tooltip widget Godot's script editor uses for
	# hover documentation. We defer so its children are fully constructed.
	if node.get_class() == "EditorHelpBit":
		call_deferred("_wire_help_bit_rtl", node)


func _wire_help_bit_rtl(help_bit: Node) -> void:
	if not is_instance_valid(help_bit):
		return
	_connect_rtl_meta_recursive(help_bit)


func _connect_rtl_meta_recursive(node: Node) -> void:
	if node is RichTextLabel:
		if not node.meta_clicked.is_connected(_on_help_link_meta_clicked):
			node.meta_clicked.connect(_on_help_link_meta_clicked)
	for child in node.get_children():
		_connect_rtl_meta_recursive(child)


func _on_help_link_meta_clicked(meta: Variant) -> void:
	# Godot 4.4+ already handles http:// and https:// URLs natively in
	# EditorHelpBit::_meta_clicked → OS.shell_open. We only need to handle
	# the "ref:LINE" scheme that Godot silently ignores.
	var url := str(meta)
	if url.begins_with("goto:"):
		var line_str := url.substr(5)
		if line_str.is_valid_int():
			var target_line := line_str.to_int() - 1
			var code_edit := _get_vg_assist_code_edit()
			if code_edit and target_line >= 0 and target_line < code_edit.get_line_count():
				code_edit.set_caret_line(target_line)
				code_edit.set_caret_column(0)
				code_edit.center_viewport_to_caret()
				code_edit.grab_focus()
		return
	if url.begins_with("ref:"):
		_open_vg_language_reference(url.substr(4))


func _open_vg_language_reference(anchor: String) -> void:
	# Open the Language Reference on GitHub at the exact heading anchor.
	# The ref: value is a pre-computed GitHub slug (e.g. "left", "instr", "lcase").
	# GitHub renders the Markdown and scrolls directly to the ## Heading.
	const BASE_URL := "https://github.com/xgreenrx-star/VisualGasic/blob/main/docs/VisualGasic_Language_Reference.md"
	OS.shell_open(BASE_URL + "#" + anchor)
