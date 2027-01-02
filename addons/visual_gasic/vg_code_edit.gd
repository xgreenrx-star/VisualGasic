@tool
extends CodeEdit
## VisualGasic CodeEdit with IntelliSense support
##
## Custom CodeEdit for .vg files that provides:
## - VB6 syntax highlighting
## - Auto-completion via VGIntelliSense
## - Bracket matching
## - Auto-indentation
## - Parameter hints

class_name VGCodeEdit

# =============================================================================
# SIGNALS
# =============================================================================

signal code_changed(text: String)
signal parse_requested()
signal set_next_statement_requested(line: int)  ## Emitted when user drags the yellow arrow
signal run_to_cursor_requested(line: int)       ## Emitted for Run to Cursor (Ctrl+F10)
signal tracepoint_set(line: int, message: String) ## Emitted when user sets/changes a tracepoint log message
signal edit_and_continue_requested()             ## Emitted for Edit & Continue (Ctrl+Shift+Enter)
signal debug_continue_requested()                ## F5 while paused
signal debug_step_over_requested()               ## F10 while paused
signal debug_step_into_requested()               ## F11 while paused
signal debug_step_out_requested()                ## Shift+F11 while paused
signal pin_inline_value_requested(line: int, variable: String) ## Emitted when user pins an inline value
signal bookmark_toggled(line: int, enabled: bool)              ## Emitted when user toggles a bookmark
signal go_to_definition_requested(symbol: String, line: int, file_path: String)   ## Cross-file Go To Definition (file_path empty = same file)
signal find_references_requested(symbol: String)               ## Emitted for Find All References (Ctrl+Shift+F)
signal find_callers_requested(symbol: String)                  ## Emitted for Call Hierarchy (Ctrl+Shift+H)
signal find_in_file_requested(show_replace: bool)              ## In-file Find (false) or Replace (true) — Ctrl+F / Ctrl+H
signal find_in_file_nav_requested(advance: bool)             ## F3 (true) / Shift+F3 (false) — next/prev match
signal edit_sprite_data_requested()                            ## Emitted from context menu / thumb / gutter in a *Sprite Data block
signal edit_sprite_data_at_line_requested(line: int)           ## Open Sprite Editor for block containing this 0-based line
signal edit_vector_data_requested()                            ## Context menu / chip → Vector Editor
signal edit_vector_data_at_line_requested(line: int)           ## Open Vector Editor for block containing this 0-based line
signal migrate_data_indents_requested()                        ## Indent legacy flat *Sprite/*Vector Data blocks
signal insert_sprite_draw_helpers_requested()                  ## Insert DataToArray + DrawDataSprite stubs for active sprite
signal sprite_blocks_changed()                                 ## *Sprite block list/thumbs changed (Code Navigator)
signal file_path_action(action: int, ref: Dictionary)          ## Open-path context menu (see vg_open_path_resolver.gd)

# =============================================================================
# VARIABLES
# =============================================================================

var _intellisense: VGIntelliSense
var _known_controls: Array[String] = []
var _known_variables: Array[String] = []
var _control_info_list: Array[Dictionary] = []  ## Full control info from form designer (name, type, rect, etc.)
var _variable_types: Dictionary = {}             ## Variable name → declared type (from Dim x As Type)
var _known_enums: Dictionary = {}                ## Enum name → Array[String] of member names
var _known_udts: Dictionary = {}                 ## Type name → Array[Dictionary] of {name, type} fields
var _known_functions: Dictionary = {}            ## Function name (lower) → return type (String)
var _imported_modules: Array[Dictionary] = []    ## [{name, path, subs, variables, constants}]
var _current_vg_path: String = ""                ## Loaded .vg path — used to resolve Import paths
var _form_name: String = ""                       ## Current form name (e.g. "Form1") — treated like Me
var _completion_active: bool = false
var _last_word: String = ""
var _prev_caret_line: int = -1  # Track line changes for auto-capitalize
var _highlight_word: String = ""  # Word under cursor — all occurrences are highlighted
var _context_click_line: int = -1
var _context_click_col: int = -1
var _highlight_scope: Vector2i = Vector2i(-1, -1)  # Scope range for scope-aware highlighting
var _sprite_block_ranges: Array = []  # labeled *Sprite Data blocks for background tint
var _sprite_active_label: String = ""
var _sprite_thumb_cache: Dictionary = {}  # label → {sig, tex, w, h, full_w, full_h, palette_id, transparent}
var _sprite_fold_sig: Dictionary = {}     # label → content sig last seen
var _sprite_pending_fold: Dictionary = {} # label → true when we should fold after caret leaves Data rows
var _sprite_thumb_hits: Array = []        # {label, line, rect} for click / hover
var _sprite_gutter_hits: Array = []       # {label, line, rect}
var _sprite_peek_popup: PopupPanel = null
var _sprite_peek_tex_rect: TextureRect = null
var _sprite_peek_label: Label = null
var _sprite_peek_label_name: String = ""
var _sprite_open_migrated: bool = false
var _vector_block_ranges: Array = []  # labeled *Vector Data blocks for background tint
var _vector_active_label: String = ""
var _vector_fold_sig: Dictionary = {}
var _vector_pending_fold: Dictionary = {}
var _vector_thumb_hits: Array = []
var _file_path_ranges: Array = []     # Actionable path literals (right-click menu)
var _string_literal_ranges: Array = [] # Ordinary "..." strings (warm tint only)
var _file_path_hover: Dictionary = {}

const _SpriteResolver := preload("res://addons/visual_gasic/vg_sprite_data_resolver.gd")
const _SpriteHighlight := preload("res://addons/visual_gasic/vg_sprite_data_highlight.gd")
const _SpriteSync := preload("res://addons/visual_gasic/vg_sprite_data_sync.gd")
const _SpriteUx := preload("res://addons/visual_gasic/vg_sprite_data_ux.gd")
const _VectorResolver := preload("res://addons/visual_gasic/vg_vector_data_resolver.gd")
const _WireResolver := preload("res://addons/visual_gasic/vg_wire_model_resolver.gd")
const _VectorHighlight := preload("res://addons/visual_gasic/vg_vector_data_highlight.gd")
const _OpenPathResolver := preload("res://addons/visual_gasic/vg_open_path_resolver.gd")
const _OpenPathHighlight := preload("res://addons/visual_gasic/vg_open_path_highlight.gd")
const _VGTheme := preload("res://addons/visual_gasic/vg_theme_utils.gd")
var _snippet_regex: RegEx = null  # Lazy-init for snippet placeholder expansion
var _prev_line_count: int = 0    # Track line count for auto-indent on real Enter

# Change tracking gutter — yellow = unsaved, green = saved-since-open
var _change_base_lines: PackedStringArray = []   # Text lines at last save (or initial load)
var _change_saved_lines: PackedStringArray = []  # Text lines after last save (for green markers)
var _change_base_set: bool = false               # Whether base has been captured

# Sticky scroll — shows enclosing Sub/Function at top of editor
var _sticky_scroll_panel: PanelContainer = null
var _sticky_scroll_label: Label = null
var _sticky_scroll_proc: String = ""             # Current procedure text shown

# Semantic token data — parsed per text change
var _semantic_params: Dictionary = {}    # param_name(lower) → true — parameters of current procs
var _semantic_locals: Dictionary = {}    # var_name(lower) → line_idx — Dim inside a Sub/Function
var _semantic_module_vars: Dictionary = {} # var_name(lower) → true — Dim/Public at module level
var _semantic_consts: Dictionary = {}    # const_name(lower) → true — Const declarations
var _selection_stack: Array = []          # Stack of [from_line, from_col, to_line, to_col] for expand/shrink selection

# VB6-style yellow arrow (Set Next Statement) state
var _executing_line: int = -1         # Current executing line (0-based), -1 = none
var _is_debug_paused: bool = false    # Whether the debugger is currently paused
var _arrow_dragging: bool = false     # True while user is dragging the yellow arrow
var _arrow_drag_line: int = -1        # Line being dragged to (0-based)
var _arrow_hover: bool = false        # True when mouse is over the arrow gutter area
var _arrow_overlay: Control = null    # Overlay drawn ON TOP of CodeEdit for the arrow

# Data Tips — hover-to-inspect variables during debugging
var _data_tips_ref = null              # Reference to VGDataTips (set by plugin)

# Tracepoints (log points) — breakpoints that log instead of pausing
var _tracepoints: Dictionary = {}     # line_number → log message string
var _tp_dialog: AcceptDialog = null
var _tp_input: LineEdit = null
var _tp_line: int = -1

# Pinned Inline Values — show live variable values next to code lines
var _pinned_values: Dictionary = {}   # line_number(0-based) → variable_name
var _pinned_data: Dictionary = {}     # variable_name → last known value (String)
var _pin_overlay: Control = null      # Overlay drawn ON TOP of CodeEdit for pins

# Bookmarks — VB6-style code bookmarks (Ctrl+B to toggle)
var _bookmarks: Dictionary = {}       # line_number(0-based) → true
var _bookmark_overlay: Control = null  # Overlay drawn in gutter for bookmark icons
var _features_overlay: Control = null  # Overlay for rainbow brackets, highlights, change tracking

# VB6 keywords with correct casing (for auto-capitalize on line leave)
const VB6_KEYWORD_CASING: Dictionary = {
	"dim": "Dim", "sub": "Sub", "function": "Function", "end": "End",
	"if": "If", "then": "Then", "else": "Else", "elseif": "ElseIf",
	"select": "Select", "case": "Case", "for": "For", "to": "To",
	"step": "Step", "next": "Next", "each": "Each", "in": "In",
	"do": "Do", "loop": "Loop", "while": "While", "wend": "Wend",
	"until": "Until", "with": "With", "using": "Using", "exit": "Exit", "goto": "GoTo",
	"gosub": "GoSub", "call": "Call", "return": "Return",
	"and": "And", "or": "Or", "not": "Not", "xor": "Xor",
	"mod": "Mod", "is": "Is", "like": "Like", "as": "As",
	"new": "New", "set": "Set", "let": "Let", "get": "Get",
	"private": "Private", "public": "Public", "static": "Static",
	"const": "Const", "redim": "ReDim", "preserve": "Preserve",
	"byval": "ByVal", "byref": "ByRef", "optional": "Optional",
	"paramarray": "ParamArray", "property": "Property",
	"true": "True", "false": "False", "nothing": "Nothing",
	"null": "Null", "empty": "Empty", "me": "Me",
	"on": "On", "error": "Error", "resume": "Resume",
	"print": "Print", "debug": "Debug",
	"try": "Try", "catch": "Catch", "finally": "Finally",
	"throw": "Throw", "raise": "Raise",
	"type": "Type", "enum": "Enum", "struct": "Struct",
	"class": "Class", "inherits": "Inherits", "implements": "Implements",
	"whenever": "Whenever", "section": "Section",
	"suspend": "Suspend", "local": "Local",
	"option": "Option", "explicit": "Explicit",
	"open": "Open", "close": "Close", "input": "Input",
	"output": "Output", "append": "Append", "line": "Line",
	"write": "Write", "read": "Read",
	"doevents": "DoEvents", "erase": "Erase",
	"integer": "Integer", "long": "Long", "single": "Single",
	"double": "Double", "string": "String", "boolean": "Boolean",
	"byte": "Byte", "date": "Date", "variant": "Variant",
	"object": "Object", "dictionary": "Dictionary",
	"iif": "IIf",
}

# Cross-language keyword translations (modern languages → VB6 equivalents)
# Applied in _auto_capitalize_line() when the user leaves a line.
const CROSS_LANG_TRANSLATIONS: Dictionary = {
	"var": "Dim",
	"func": "Function",
	"def": "Function",
	"void": "Sub",
	"elif": "ElseIf",
	"elsif": "ElseIf",
	"switch": "Select Case",
	"foreach": "For Each",
	"none": "Nothing",
	"undefined": "Nothing",
	"nil": "Nothing",
}

# Auto-indent settings
# These are checked against the *stripped* previous line.  The matching logic
# in _handle_auto_indent uses _line_starts_block() which handles optional
# access modifiers (Public/Private/Static/Friend) before the keyword.
var _block_start_keywords: Array[String] = [
	"Sub", "Function", "Property", "Class", "Type", "Enum",
	"For", "While", "Do", "Select Case", "With", "Using", "Try", "Whenever"
]
var _dedent_triggers: Array[String] = [
	"End Sub", "End Function", "End If", "Next", "Wend", "Loop",
	"End Select", "End Class", "End Try", "End Whenever", "End With", "End Using",
	"End Property", "End Type", "End Enum",
	"Else", "ElseIf", "Case", "Catch", "Finally"
]

# CBM two-letter abbreviation mappings (Commodore-style shortcuts)
# Unambiguous: always expand.  Ambiguous: show completion menu.
const CBM_UNAMBIGUOUS: Dictionary = {
	"IF": "If", "TH": "Then", "WE": "Wend", "LO": "Loop",
	"DO": "Do", "NE": "Next", "AS": "As", "TO": "To",
	"ST": "Step", "GO": "GoTo", "GS": "GoSub", "CA": "Case",
	"TR": "Try", "FI": "Finally", "EX": "Exit", "CO": "Continue",
	"IS": "Is", "OF": "Of", "ME": "Me", "BY": "ByVal",
	"BR": "ByRef", "OP": "Option", "MO": "Module", "US": "Using",
	"NA": "Namespace", "IM": "Implements", "IN": "Inherits",
	"OV": "Overrides", "MU": "MustOverride", "NO": "NotOverridable",
	"SH": "Shared", "PA": "Parallel", "AW": "Await",
	"TA": "Task", "MA": "Match",
}
const CBM_AMBIGUOUS: Dictionary = {
	"PR": ["Print", "Private", "Property"],
	"FO": ["For", "Format"],
	"FU": ["Function"],
	"SU": ["Sub"],
	"EN": ["End", "Enum"],
	"WH": ["While", "With", "When"],
	"SE": ["Select", "Set"],
	"DI": ["Dim"],
	"RE": ["Return", "ReDim"],
	"EL": ["Else", "ElseIf"],
	"CL": ["Class"],
	"PU": ["Public"],
	"FR": ["Friend"],
	"EA": ["Each"],
	"GE": ["Get"],
	"UN": ["Until"],
	"TY": ["TypeOf", "Type"],
	"CH": ["Catch"],
	"TW": ["Throw"],
	"SR": ["Static", "String", "Structure"],
	"AN": ["And", "AndAlso"],
	"OR": ["Or", "OrElse"],
	"NT": ["Not"],
	"XO": ["Xor"],
}

# =============================================================================
# LIFECYCLE
# =============================================================================

var _context_menu: PopupMenu
var _file_menu: PopupMenu
var _file_path_popup: PopupMenu  # Standalone popup for right-click on path literals
var _active_file_ref: Dictionary = {}
var _file_menu_item_idx: int = -1

func _ready() -> void:
	_setup_syntax_highlighter()
	_setup_code_completion()
	_setup_auto_indent()
	_setup_context_menu()
	_setup_sticky_scroll()
	_setup_change_tracking_gutter()
	_connect_signals()
	_setup_features_overlay()
	_prev_line_count = get_line_count()
	# Godot's built-in CodeEdit menu hides our custom items (Wrap in Comment Block, File…).
	context_menu_enabled = false
	call_deferred("_refresh_sprite_data_highlights")

func _setup_syntax_highlighter() -> void:
	var highlighter := VGCodeHighlighter.new()
	var hl: CodeHighlighter = highlighter.base
	
	# Keywords (blue)
	for keyword in VGIntelliSense.VB6_KEYWORDS:
		hl.add_keyword_color(keyword, Color(0.4, 0.6, 1.0))
	
	# Types (cyan)
	for type_name in VGIntelliSense.VB6_TYPES:
		hl.add_keyword_color(type_name, Color(0.4, 0.8, 0.8))
	
	for type_name in VGIntelliSense.GODOT_TYPES:
		hl.add_keyword_color(type_name, Color(0.4, 0.8, 0.8))
	
	# Built-in functions (yellow)
	for func_info in VGIntelliSense.BUILTIN_FUNCTIONS:
		hl.add_keyword_color(func_info["name"], Color(0.9, 0.8, 0.4))
	
	# Built-in constants (magenta-pink — distinct from variables, keywords, and functions)
	for const_info in VGIntelliSense.VB6_CONSTANTS:
		hl.add_keyword_color(const_info["name"], Color(0.85, 0.55, 0.85))
	
	# String color (orange)
	hl.add_color_region("\"", "\"", Color(0.9, 0.6, 0.4))
	
	# Comment color — muted green, distinct from strings and keywords
	hl.add_color_region("'", "", Color(0.28, 0.52, 0.36), true)
	
	# Number color
	hl.number_color = Color(0.7, 0.9, 0.7)
	
	# Symbol color
	hl.symbol_color = Color(0.8, 0.8, 0.8)
	
	# Function color
	hl.function_color = Color(0.9, 0.8, 0.4)
	
	# Member color
	hl.member_variable_color = Color(0.8, 0.7, 0.9)
	
	syntax_highlighter = highlighter

func _setup_code_completion() -> void:
	# Enable code completion
	code_completion_enabled = true
	# Trigger on dot (member access), space (after keywords), and all letters
	# so completion fires as the user types identifiers/keywords/CBM abbreviations
	var prefixes: Array[String] = [".", " "]
	for ch_code in range("a".unicode_at(0), "z".unicode_at(0) + 1):
		prefixes.append(String.chr(ch_code))
	for ch_code in range("A".unicode_at(0), "Z".unicode_at(0) + 1):
		prefixes.append(String.chr(ch_code))
	code_completion_prefixes = prefixes
	
	# Set up auto-complete delay (lower = faster response)
	# auto_brace_completion_enabled = true
	# auto_brace_completion_pairs = {
	# 	"(": ")",
	# 	"[": "]",
	# 	"\"": "\"",
	# }

func _setup_auto_indent() -> void:
	# NOTE: Do NOT set indent_automatic = true — Godot's built-in auto-indent
	# fires on Enter *before* our _handle_auto_indent runs via call_deferred,
	# causing double-indentation.  We handle it ourselves in _handle_auto_indent.
	indent_automatic = false
	indent_size = 4
	indent_use_spaces = false  # VB6 traditionally uses tabs
	auto_brace_completion_enabled = true
	# Explicit pairs — omit "\"": "\"" to prevent completions being wrapped in quotes
	auto_brace_completion_pairs = {
		"(": ")",
		"[": "]",
	}
	
	# ── Fix VB6 delimiter semantics ──
	# Godot's CodeEdit constructor registers both " and ' as *string* delimiters.
	# In VB6, ' is a *comment* prefix, NOT a string delimiter.  Leaving the
	# default causes is_in_string() to return true after any ' comment, which
	# confuses the code-completion filter and can wrap completions in quotes.
	clear_string_delimiters()
	clear_comment_delimiters()
	add_string_delimiter("\"", "\"", false)   # "..." = string literal
	add_comment_delimiter("'", "", true)       # '    = line comment
	
	# Enable line numbers in the gutter
	gutters_draw_line_numbers = true
	
	# Enable code folding (indent-based)
	# Property names: "line_folding" (NOT "line_folding_enabled"),
	#                 "gutters_draw_fold_gutter" (NOT "gutters_draw_folding")
	set("line_folding", true)
	set("gutters_draw_fold_gutter", true)
	
	# Enable built-in breakpoint gutter (VB6 F9 behavior)
	gutters_draw_breakpoints_gutter = true
	
	# Disable built-in executing line gutter — we draw our own yellow arrow overlay
	gutters_draw_executing_lines = false

	# ── Feature #5: Multiple Cursors / Multi-Caret Editing ──
	# Alt+Click adds a cursor; Ctrl+D selects next occurrence
	set("caret_multiple", true)

	# ── Feature #6: Line Length Guideline (80 columns — VB6 convention) ──
	line_length_guidelines = [80]

	# ── Feature #7: Code Regions ('Region / 'End Region — VB.NET style) ──
	set_code_region_tags("Region", "End Region")

	# ── Feature #8: Scroll Past End of File ──
	scroll_past_end_of_file = true

	# ── Feature #11: Smooth Scrolling ──
	scroll_smooth = true
	scroll_v_scroll_speed = 80.0

	# ── Feature #13: Drag and Drop Text Selection ──
	drag_and_drop_selection_enabled = true

	# ── Feature #4: Ctrl+Click Go To Definition ──
	symbol_lookup_on_click = true
	# Godot 4.6 native symbol tooltips use TooltipPanel (dark editor chrome).
	# VG shows Data Tips instead (cream / black). Keep native hover off.
	if "symbol_tooltip_on_hover" in self:
		symbol_tooltip_on_hover = false
	if has_method("set_tooltip_request_func"):
		set_tooltip_request_func(_vg_native_tooltip_request)

	# ── Feature #14: Highlight Current Line ──
	highlight_current_line = true

	# ── Feature #15: Code Minimap ──
	minimap_draw = true
	minimap_width = 80

	# ── Feature #16: Caret Blink ──
	caret_blink = true
	caret_blink_interval = 0.5

	# ── Add custom gutter for change tracking (leftmost, before line numbers) ──
	add_gutter(0)
	set_gutter_type(0, TextEdit.GUTTER_TYPE_CUSTOM)
	set_gutter_width(0, 4)
	set_gutter_draw(0, true)
	set_gutter_name(0, "change_tracking")
	add_gutter(1)
	set_gutter_type(1, TextEdit.GUTTER_TYPE_CUSTOM)
	set_gutter_width(1, int(_SpriteHighlight.GUTTER_ICON_W) + 4)
	set_gutter_draw(1, true)
	set_gutter_name(1, "sprite_data")

## IDs for the right-click context menu items.
enum ContextMenuItem {
	CUT,
	COPY,
	PASTE,
	SELECT_ALL,
	FIX_INDENTATION,
	COMMENT_TOGGLE,
	COMMENT_BLOCK,
	GOTO_LINE,
	FIND_IN_FILE,
	REPLACE_IN_FILE,
	GOTO_DEFINITION,
	FIND_REFERENCES,
	FIND_CALLERS,
	TOGGLE_BREAKPOINT,
	TOGGLE_BOOKMARK,
	FOLD_ALL,
	UNFOLD_ALL,
	MOVE_LINES_UP,
	MOVE_LINES_DOWN,
	DUPLICATE_LINES,
	DELETE_LINES,
	TOGGLE_WORD_WRAP,
	TOGGLE_WHITESPACE,
	SORT_LINES,
	SURROUND_IF,
	SURROUND_FOR,
	SURROUND_SUB,
	SURROUND_TRY,
	SURROUND_WITH_BLOCK,
	SURROUND_SELECT_CASE,
	TOGGLE_MINIMAP,
	EDIT_SPRITE_DATA,
	EDIT_VECTOR_DATA,
	MIGRATE_DATA_INDENTS,
	INSERT_SPRITE_DRAW_HELPERS,
}

func _setup_context_menu() -> void:
	_context_menu = PopupMenu.new()
	_context_menu.name = "VGContextMenu"
	_context_menu.add_item("Cut                     Ctrl+X", ContextMenuItem.CUT)
	_context_menu.add_item("Copy                    Ctrl+C", ContextMenuItem.COPY)
	_context_menu.add_item("Paste                   Ctrl+V", ContextMenuItem.PASTE)
	_context_menu.add_separator()
	_context_menu.add_item("Select All              Ctrl+A", ContextMenuItem.SELECT_ALL)
	_context_menu.add_separator()
	_context_menu.add_item("Fix Indentation       Ctrl+Shift+I", ContextMenuItem.FIX_INDENTATION)
	_context_menu.add_item("Comment/Uncomment     Ctrl+'", ContextMenuItem.COMMENT_TOGGLE)
	_context_menu.add_item("Wrap in Comment Block", ContextMenuItem.COMMENT_BLOCK)
	_context_menu.add_separator()
	_context_menu.add_item("Go To Line...           Ctrl+G", ContextMenuItem.GOTO_LINE)
	_context_menu.add_item("Find...                 Ctrl+F", ContextMenuItem.FIND_IN_FILE)
	_context_menu.add_item("Replace...              Ctrl+H", ContextMenuItem.REPLACE_IN_FILE)
	_context_menu.add_item("Go To Definition     Ctrl+Click", ContextMenuItem.GOTO_DEFINITION)
	_context_menu.add_item("Find All References  Ctrl+Shift+F", ContextMenuItem.FIND_REFERENCES)
	_context_menu.add_item("Call Hierarchy       Ctrl+Shift+H", ContextMenuItem.FIND_CALLERS)
	_context_menu.add_item("Toggle Breakpoint       F9", ContextMenuItem.TOGGLE_BREAKPOINT)
	_context_menu.add_item("Toggle Bookmark         Ctrl+B", ContextMenuItem.TOGGLE_BOOKMARK)
	_context_menu.add_separator()
	_context_menu.add_item("Move Lines Up         Alt+Up", ContextMenuItem.MOVE_LINES_UP)
	_context_menu.add_item("Move Lines Down       Alt+Down", ContextMenuItem.MOVE_LINES_DOWN)
	_context_menu.add_item("Duplicate Lines    Ctrl+Shift+D", ContextMenuItem.DUPLICATE_LINES)
	_context_menu.add_item("Delete Lines       Ctrl+Shift+K", ContextMenuItem.DELETE_LINES)
	_context_menu.add_separator()
	_context_menu.add_item("Fold All Procedures", ContextMenuItem.FOLD_ALL)
	_context_menu.add_item("Unfold All", ContextMenuItem.UNFOLD_ALL)
	_context_menu.add_separator()
	_context_menu.add_item("Sort Lines", ContextMenuItem.SORT_LINES)
	_context_menu.add_separator()
	_context_menu.add_item("Edit Sprite Data as Image…", ContextMenuItem.EDIT_SPRITE_DATA)
	_context_menu.add_item("Edit Vector Data as Image…", ContextMenuItem.EDIT_VECTOR_DATA)
	_context_menu.add_item("Insert DrawDataSprite helpers…", ContextMenuItem.INSERT_SPRITE_DRAW_HELPERS)
	_context_menu.add_item("Indent *Sprite/*Vector Data for folding…", ContextMenuItem.MIGRATE_DATA_INDENTS)
	_file_menu = PopupMenu.new()
	_file_menu.name = "FilePathMenu"
	_file_menu.id_pressed.connect(_on_file_menu_item)
	_context_menu.add_child(_file_menu)
	_context_menu.add_submenu_item("File…", "FilePathMenu")
	_file_menu_item_idx = _context_menu.item_count - 1
	_file_path_popup = PopupMenu.new()
	_file_path_popup.name = "FilePathPopup"
	_file_path_popup.id_pressed.connect(_on_file_menu_item)
	add_child(_file_path_popup)
	_context_menu.add_separator()
	# ── Surround With submenu ──
	var surround_menu := PopupMenu.new()
	surround_menu.name = "SurroundWithMenu"
	surround_menu.add_item("If...End If", ContextMenuItem.SURROUND_IF)
	surround_menu.add_item("For...Next", ContextMenuItem.SURROUND_FOR)
	surround_menu.add_item("Sub...End Sub", ContextMenuItem.SURROUND_SUB)
	surround_menu.add_item("Try...Catch", ContextMenuItem.SURROUND_TRY)
	surround_menu.add_item("With...End With", ContextMenuItem.SURROUND_WITH_BLOCK)
	surround_menu.add_item("Select Case...End Select", ContextMenuItem.SURROUND_SELECT_CASE)
	surround_menu.id_pressed.connect(_on_context_menu_item)
	_context_menu.add_child(surround_menu)
	_context_menu.add_submenu_item("Surround With", "SurroundWithMenu")
	_context_menu.add_separator()
	_context_menu.add_check_item("Word Wrap", ContextMenuItem.TOGGLE_WORD_WRAP)
	_context_menu.add_check_item("Show Whitespace", ContextMenuItem.TOGGLE_WHITESPACE)
	_context_menu.add_check_item("Minimap", ContextMenuItem.TOGGLE_MINIMAP)
	_context_menu.id_pressed.connect(_on_context_menu_item)
	add_child(_context_menu)
	_VGTheme.style_popup(_context_menu)
	_VGTheme.style_popup(_file_menu)
	_VGTheme.style_popup(_file_path_popup)

func _on_context_menu_item(id: int) -> void:
	match id:
		ContextMenuItem.CUT:
			cut()
		ContextMenuItem.COPY:
			copy()
		ContextMenuItem.PASTE:
			paste()
		ContextMenuItem.SELECT_ALL:
			select_all()
		ContextMenuItem.FIX_INDENTATION:
			fix_indentation()
		ContextMenuItem.COMMENT_TOGGLE:
			toggle_comment_selection()
		ContextMenuItem.COMMENT_BLOCK:
			wrap_comment_block()
		ContextMenuItem.GOTO_LINE:
			_show_goto_line_dialog()
		ContextMenuItem.FIND_IN_FILE:
			find_in_file_requested.emit(false)
		ContextMenuItem.REPLACE_IN_FILE:
			find_in_file_requested.emit(true)
		ContextMenuItem.TOGGLE_BREAKPOINT:
			toggle_breakpoint(get_caret_line())
		ContextMenuItem.TOGGLE_BOOKMARK:
			toggle_bookmark(get_caret_line())
		ContextMenuItem.GOTO_DEFINITION:
			_go_to_definition_at_caret()
		ContextMenuItem.FIND_REFERENCES:
			var fr_sym := _get_word_under_caret()
			if fr_sym != "":
				find_references_requested.emit(fr_sym)
		ContextMenuItem.FIND_CALLERS:
			var fc_sym := _get_word_under_caret()
			if fc_sym != "":
				find_callers_requested.emit(fc_sym)
		ContextMenuItem.MOVE_LINES_UP:
			move_lines_up()
		ContextMenuItem.MOVE_LINES_DOWN:
			move_lines_down()
		ContextMenuItem.DUPLICATE_LINES:
			duplicate_lines()
		ContextMenuItem.DELETE_LINES:
			delete_lines()
		ContextMenuItem.FOLD_ALL:
			fold_all_procedures()
		ContextMenuItem.UNFOLD_ALL:
			unfold_all()
		ContextMenuItem.TOGGLE_WORD_WRAP:
			_toggle_word_wrap()
		ContextMenuItem.TOGGLE_WHITESPACE:
			_toggle_whitespace()
		ContextMenuItem.SORT_LINES:
			_sort_selected_lines()
		ContextMenuItem.SURROUND_IF:
			_surround_with("If ${1:condition} Then", "End If")
		ContextMenuItem.SURROUND_FOR:
			_surround_with("For ${1:i} = ${2:0} To ${3:10}", "Next")
		ContextMenuItem.SURROUND_SUB:
			_surround_with("Sub ${1:Name}()", "End Sub")
		ContextMenuItem.SURROUND_TRY:
			_surround_with("Try", "Catch ex As Exception\nEnd Try")
		ContextMenuItem.SURROUND_WITH_BLOCK:
			_surround_with("With ${1:object}", "End With")
		ContextMenuItem.SURROUND_SELECT_CASE:
			_surround_with("Select Case ${1:expression}", "End Select")
		ContextMenuItem.TOGGLE_MINIMAP:
			_toggle_minimap()
		ContextMenuItem.EDIT_SPRITE_DATA:
			edit_sprite_data_requested.emit()
		ContextMenuItem.EDIT_VECTOR_DATA:
			edit_vector_data_requested.emit()
		ContextMenuItem.INSERT_SPRITE_DRAW_HELPERS:
			insert_sprite_draw_helpers_requested.emit()
		ContextMenuItem.MIGRATE_DATA_INDENTS:
			migrate_data_indents_requested.emit()


func get_file_ref_at_caret() -> Dictionary:
	return _OpenPathResolver.resolve_at_caret(text, get_caret_line(), get_caret_column())


func get_file_ref_at_pos(local_pos: Vector2) -> Dictionary:
	var lc := _line_column_at_pos(local_pos)
	if lc.x < 0:
		return {}
	return _OpenPathResolver.resolve_at_caret(text, lc.x, lc.y)


func _popup_menu_at_mouse(menu: PopupMenu) -> void:
	if menu == null:
		return
	menu.reset_size()
	menu.position = Vector2i(DisplayServer.mouse_get_position())
	menu.popup()


func _deferred_show_context_menu(at_position: Vector2, file_ref: Dictionary) -> void:
	if not file_ref.is_empty():
		_active_file_ref = file_ref.duplicate(true)
		_populate_file_menu(_file_path_popup, file_ref)
		_popup_menu_at_mouse(_file_path_popup)
	else:
		_show_context_menu(at_position)


func _on_file_menu_item(id: int) -> void:
	if _active_file_ref.is_empty():
		return
	file_path_action.emit(id, _active_file_ref.duplicate(true))


func _rebuild_file_submenu(ref: Dictionary) -> void:
	_populate_file_menu(_file_menu, ref)


func _populate_file_menu(menu: PopupMenu, ref: Dictionary) -> void:
	menu.clear()
	if ref.is_empty():
		return
	var kind: String = str(ref.get("kind", "unknown"))
	var exists: bool = bool(ref.get("exists", false))
	var mode: String = str(ref.get("mode", ""))
	menu.add_item("Select file…", _OpenPathResolver.FileMenuAction.SELECT_FILE)
	menu.add_separator()
	if kind == "audio":
		menu.add_item("Play audio", _OpenPathResolver.FileMenuAction.PLAY_AUDIO)
	elif kind == "image":
		menu.add_item("Preview image", _OpenPathResolver.FileMenuAction.PREVIEW)
	elif kind == "text":
		menu.add_item("Preview as text", _OpenPathResolver.FileMenuAction.PREVIEW)
	elif kind == "vector":
		menu.add_item("Open in Vector Editor", _OpenPathResolver.FileMenuAction.OPEN_VECTOR)
	if kind == "binary" or mode == "binary" or kind == "unknown":
		menu.add_item("Open in Hex Editor", _OpenPathResolver.FileMenuAction.OPEN_HEX)
	if kind == "image":
		menu.add_item("Open in Sprite Editor", _OpenPathResolver.FileMenuAction.OPEN_SPRITE)
	if not exists and mode in ["output", "append"]:
		menu.add_item("Create file if missing", _OpenPathResolver.FileMenuAction.CREATE_IF_MISSING)
	menu.add_separator()
	menu.add_item("Reveal in File Browser", _OpenPathResolver.FileMenuAction.REVEAL_BROWSER)
	menu.add_item("Show in folder", _OpenPathResolver.FileMenuAction.SHOW_IN_FOLDER)
	menu.add_item("Copy path", _OpenPathResolver.FileMenuAction.COPY_PATH)
	menu.add_item("Open externally", _OpenPathResolver.FileMenuAction.OPEN_EXTERNAL)
	menu.add_separator()
	menu.add_item("Find other uses of this path", _OpenPathResolver.FileMenuAction.FIND_USAGES)
	for i in menu.item_count:
		var item_id := menu.get_item_id(i)
		if item_id == _OpenPathResolver.FileMenuAction.OPEN_HEX \
				or item_id == _OpenPathResolver.FileMenuAction.OPEN_SPRITE \
				or item_id == _OpenPathResolver.FileMenuAction.OPEN_VECTOR \
				or item_id == _OpenPathResolver.FileMenuAction.PREVIEW \
				or item_id == _OpenPathResolver.FileMenuAction.PLAY_AUDIO \
				or item_id == _OpenPathResolver.FileMenuAction.OPEN_EXTERNAL:
			menu.set_item_disabled(i, not exists and item_id != _OpenPathResolver.FileMenuAction.PREVIEW)


func _sync_file_submenu_in_context_menu(ref: Dictionary) -> void:
	_active_file_ref = {} if ref.is_empty() else ref.duplicate(true)
	if _file_menu_item_idx < 0:
		return
	if ref.is_empty():
		_context_menu.set_item_disabled(_file_menu_item_idx, true)
		_context_menu.set_item_text(_file_menu_item_idx, "File…")
		_file_menu.clear()
		return
	_context_menu.set_item_disabled(_file_menu_item_idx, false)
	_context_menu.set_item_text(_file_menu_item_idx, 'File "' + _short_file_label(ref) + '"')
	_rebuild_file_submenu(ref)


func _short_file_label(ref: Dictionary) -> String:
	var short := str(ref.get("path", "?"))
	if short.length() > 28:
		short = short.substr(0, 25) + "…"
	return short

func _show_context_menu(at_position: Vector2) -> void:
	# Do not move the caret — that scrolls the viewport and fights the menu.
	# Remember the click so Go To Definition uses that word, not a stale caret.
	var lc := _line_column_at_pos(at_position)
	_context_click_line = lc.x
	_context_click_col = lc.y
	var file_ref := get_file_ref_at_pos(at_position)
	if file_ref.is_empty():
		file_ref = get_file_ref_at_caret()
	_sync_file_submenu_in_context_menu(file_ref)
	var sel_active := has_selection()
	_context_menu.set_item_disabled(_context_menu.get_item_index(ContextMenuItem.CUT), not sel_active)
	_context_menu.set_item_disabled(_context_menu.get_item_index(ContextMenuItem.COPY), not sel_active)
	# Update check states for toggle items
	var wrap_idx := _context_menu.get_item_index(ContextMenuItem.TOGGLE_WORD_WRAP)
	if wrap_idx >= 0:
		_context_menu.set_item_checked(wrap_idx, get_line_wrapping_mode() != TextEdit.LINE_WRAPPING_NONE)
	var ws_idx := _context_menu.get_item_index(ContextMenuItem.TOGGLE_WHITESPACE)
	if ws_idx >= 0:
		_context_menu.set_item_checked(ws_idx, draw_spaces or draw_tabs)
	var mm_idx := _context_menu.get_item_index(ContextMenuItem.TOGGLE_MINIMAP)
	if mm_idx >= 0:
		_context_menu.set_item_checked(mm_idx, minimap_draw)
	# Disable Sort Lines when no multi-line selection
	var sort_idx := _context_menu.get_item_index(ContextMenuItem.SORT_LINES)
	if sort_idx >= 0:
		var multi_line_sel := sel_active and get_selection_from_line() != get_selection_to_line()
		_context_menu.set_item_disabled(sort_idx, not multi_line_sel)
	var in_sprite := not _SpriteResolver.resolve_at_line(text, get_caret_line()).is_empty()
	var in_vector := not _VectorResolver.resolve_at_line(text, get_caret_line()).is_empty()
	var sprite_idx := _context_menu.get_item_index(ContextMenuItem.EDIT_SPRITE_DATA)
	if sprite_idx >= 0:
		_context_menu.set_item_disabled(sprite_idx, not in_sprite)
	var vector_idx := _context_menu.get_item_index(ContextMenuItem.EDIT_VECTOR_DATA)
	if vector_idx >= 0:
		_context_menu.set_item_disabled(vector_idx, not in_vector)
	var draw_idx := _context_menu.get_item_index(ContextMenuItem.INSERT_SPRITE_DRAW_HELPERS)
	if draw_idx >= 0:
		_context_menu.set_item_disabled(draw_idx, not in_sprite and _sprite_block_ranges.is_empty())
	_popup_menu_at_mouse(_context_menu)

# =============================================================================
# FIX INDENTATION — VB6-aware whole-document re-indenter
# =============================================================================

## Re-indent the entire document (or selection) according to VB6 block structure.
## Walks each line, tracking indent depth by recognising block openers/closers.
func fix_indentation() -> void:
	var from_line := 0
	var to_line := get_line_count() - 1
	
	# If there is a selection, only reindent the selected lines
	if has_selection():
		from_line = get_selection_from_line()
		to_line = get_selection_to_line()
		if to_line > from_line and get_selection_to_column() == 0:
			to_line -= 1
	
	var indent_level := 0
	var replacement_lines: Array[int] = []
	var replacement_text: Array[String] = []
	
	for i in range(0, to_line + 1):
		var raw_line := get_line(i)
		var stripped := raw_line.strip_edges()
		
		# Skip completely blank lines — don't add whitespace
		if stripped.is_empty():
			if i >= from_line and raw_line != "":
				replacement_lines.append(i)
				replacement_text.append("")
			continue
		
		# Check if this line is a dedent trigger (closer or mid-block keyword)
		var is_closer := _is_indent_closer(stripped)
		var is_mid_block := _is_mid_block_keyword(stripped)
		
		# Dedent BEFORE writing this line for closers/mid-block
		if is_closer or is_mid_block:
			indent_level = maxi(0, indent_level - 1)
		
		# Apply indent
		if i >= from_line:
			var updated := "\t".repeat(indent_level) + raw_line.strip_edges(true, false)
			if updated != raw_line:
				replacement_lines.append(i)
				replacement_text.append("\t".repeat(indent_level))
		
		# Re-indent AFTER for mid-block keywords (Else, Case, etc.)
		if is_mid_block:
			indent_level += 1
		
		# If this line opens a block, increase indent for following lines
		if _is_indent_opener(stripped):
			indent_level += 1
	
	if not replacement_lines.is_empty():
		begin_complex_operation()
		for index in replacement_lines.size():
			_set_line_indent_raw(replacement_lines[index], replacement_text[index])
		end_complex_operation()

## Returns true if `stripped_line` opens a new indentation block.
## Handles: Sub, Function, Property, For, While, Do, Select Case, With, Try,
## Whenever, Class, Type, Enum, If...Then (multi-line).
func _is_indent_opener(stripped_line: String) -> bool:
	# First check multi-line If...Then (line begins with If, ends with Then)
	var sl := VGFormatter._vg_stmt_upper(stripped_line).to_lower()
	if sl.begins_with("if ") and sl.ends_with(" then"):
		return true
	# Use existing _line_starts_block (handles access modifiers)
	return _line_starts_block(stripped_line)

## Returns true if `stripped_line` is a block closer that should decrease indent.
func _is_indent_closer(stripped_line: String) -> bool:
	var sl := VGFormatter._vg_stmt_upper(stripped_line).to_lower()
	for trigger in ["end sub", "end function", "end if", "next", "wend", "loop",
					 "end select", "end class", "end try", "end whenever",
					 "end with", "end using", "end property", "end type", "end enum", "end interface"]:
		if sl == trigger or sl.begins_with(trigger + " "):
			return true
	return false

## Returns true if `stripped_line` is a mid-block keyword (Else, ElseIf, Case, Catch, Finally).
## These lines dedent to match the parent, then re-indent for the following block.
func _is_mid_block_keyword(stripped_line: String) -> bool:
	var sl := VGFormatter._vg_stmt_upper(stripped_line).to_lower()
	if sl == "else":
		return true
	if sl.begins_with("elseif "):
		return true
	if sl.begins_with("case ") or sl == "case else":
		return true
	if sl == "catch" or sl.begins_with("catch "):
		return true
	if sl == "finally":
		return true
	return false

## Low-level: replace a line's leading whitespace with an exact string.
func _set_line_indent_raw(line_idx: int, indent_str: String) -> void:
	var line := get_line(line_idx)
	# Find first non-whitespace character
	var first_non_ws := 0
	for c in line:
		if c == "\t" or c == " ":
			first_non_ws += 1
		else:
			break
	var content := line.substr(first_non_ws)
	var new_line := indent_str + content
	if new_line != line:
		# Explicit positions preserve hidden text and undo without moving the caret.
		if first_non_ws > 0:
			remove_text(line_idx, 0, line_idx, first_non_ws)
		if not indent_str.is_empty():
			insert_text(indent_str, line_idx, 0)

# =============================================================================
# TOGGLE COMMENT — VB6 ' prefix
# =============================================================================

## Toggle line comments (' prefix) on the current line or selected lines.
func toggle_comment_selection() -> void:
	var from_line := get_caret_line()
	var to_line := from_line
	
	if has_selection():
		from_line = get_selection_from_line()
		to_line = get_selection_to_line()
	
	begin_complex_operation()
	
	# Determine whether to comment or uncomment: if ALL lines are commented, uncomment.
	var all_commented := true
	for i in range(from_line, to_line + 1):
		var stripped := get_line(i).strip_edges()
		if stripped.is_empty():
			continue
		if not stripped.begins_with("'"):
			all_commented = false
			break
	
	for i in range(from_line, to_line + 1):
		var line := get_line(i)
		if all_commented:
			# Uncomment: remove first ' (and optional trailing space)
			var idx := line.find("'")
			if idx >= 0:
				var remove_len := 1
				if idx + 1 < line.length() and line[idx + 1] == " ":
					remove_len = 2
				var new_line := line.substr(0, idx) + line.substr(idx + remove_len)
				select(i, 0, i, line.length())
				insert_text_at_caret(new_line)
		else:
			# Comment: insert ' after leading whitespace
			var indent_end := 0
			for c in line:
				if c == "\t" or c == " ":
					indent_end += 1
				else:
					break
			if line.strip_edges().is_empty():
				continue  # skip blank lines
			var new_line := line.substr(0, indent_end) + "' " + line.substr(indent_end)
			select(i, 0, i, line.length())
			insert_text_at_caret(new_line)
	
	end_complex_operation()


const COMMENT_BLOCK_WIDTH := 52


## Wrap the selection (or current line) in a VB6-style star comment block.
func wrap_comment_block() -> void:
	var from_line := get_caret_line()
	var to_line := from_line
	if has_selection():
		from_line = get_selection_from_line()
		to_line = get_selection_to_line()
	var bar := "'" + "*".repeat(COMMENT_BLOCK_WIDTH)
	var body_lines: PackedStringArray = PackedStringArray()
	body_lines.append(bar)
	for i in range(from_line, to_line + 1):
		var raw := get_line(i).strip_edges()
		if raw.begins_with("'"):
			raw = raw.substr(1).strip_edges()
		var inner := "* " + raw
		if inner.length() > COMMENT_BLOCK_WIDTH - 1:
			inner = "* " + raw.substr(0, maxi(0, COMMENT_BLOCK_WIDTH - 4))
		var pad := COMMENT_BLOCK_WIDTH - inner.length() - 1
		if pad < 0:
			pad = 0
		body_lines.append("'" + inner + " ".repeat(pad) + "*")
	body_lines.append(bar)
	begin_complex_operation()
	select(from_line, 0, to_line, get_line(to_line).length())
	insert_text_at_caret("\n".join(body_lines))
	end_complex_operation()

func _setup_sticky_scroll() -> void:
	# Create a small panel overlay at the top of the editor that shows
	# the enclosing Sub/Function declaration (VS Code-style sticky scroll).
	_sticky_scroll_panel = PanelContainer.new()
	_sticky_scroll_panel.name = "StickyScrollPanel"
	_sticky_scroll_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_sticky_scroll_panel.clip_contents = true
	# Style: dark semi-transparent background
	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.15, 0.15, 0.2, 0.92)
	style.border_color = Color(0.3, 0.3, 0.4, 0.6)
	style.border_width_bottom = 1
	style.content_margin_left = 8
	style.content_margin_right = 8
	style.content_margin_top = 2
	style.content_margin_bottom = 2
	_sticky_scroll_panel.add_theme_stylebox_override("panel", style)
	
	_sticky_scroll_label = Label.new()
	_sticky_scroll_label.name = "StickyLabel"
	_sticky_scroll_label.add_theme_color_override("font_color", Color(0.6, 0.75, 1.0, 0.9))
	_sticky_scroll_label.add_theme_font_size_override("font_size", 12)
	_sticky_scroll_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_sticky_scroll_label.custom_minimum_size.x = 0
	_sticky_scroll_label.clip_text = true
	_sticky_scroll_label.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	_sticky_scroll_panel.add_child(_sticky_scroll_label)
	
	add_child(_sticky_scroll_panel)
	_sticky_scroll_panel.visible = false
	# Position at top of the code area (past gutter)
	_sticky_scroll_panel.set_anchors_preset(Control.PRESET_TOP_WIDE)

func _setup_change_tracking_gutter() -> void:
	# Capture the initial text as our "saved" baseline for change tracking
	call_deferred("_capture_change_base")

func _capture_change_base() -> void:
	_change_base_lines = get_text().split("\n")
	_change_saved_lines = _change_base_lines.duplicate()
	_change_base_set = true

## Call this when the file is saved to update change-tracking state.
## Yellow bars (unsaved changes) become green (saved changes), and
## lines that match the original revert to no marker.
func mark_saved() -> void:
	_change_saved_lines = get_text().split("\n")
	queue_redraw()

func _setup_features_overlay() -> void:
	_features_overlay = Control.new()
	_features_overlay.name = "FeaturesOverlay"
	_features_overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_features_overlay.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(_features_overlay)
	_features_overlay.draw.connect(_on_features_overlay_draw)

func _on_features_overlay_draw() -> void:
	var first_visible: int = get_first_visible_line()
	var last_visible: int = get_last_full_visible_line()
	last_visible += get_next_visible_line_offset_from(last_visible, 1)
	last_visible = mini(last_visible, get_line_count())
	_sprite_thumb_hits.clear()
	_sprite_gutter_hits.clear()
	_vector_thumb_hits.clear()
	_draw_sprite_data_block_highlights(first_visible, last_visible)
	_draw_sprite_data_gutter_icons(first_visible, last_visible)
	_draw_sprite_data_thumbnails(first_visible, last_visible)
	_draw_vector_data_block_highlights(first_visible, last_visible)
	_draw_vector_data_chips(first_visible, last_visible)
	_draw_string_literal_highlights(first_visible, last_visible)
	_draw_file_path_links(first_visible, last_visible)
	_draw_procedure_separators(first_visible, last_visible)
	_draw_occurrence_highlights(first_visible, last_visible)
	_draw_rainbow_brackets(first_visible, last_visible)
	_draw_semantic_underlines(first_visible, last_visible)
	_draw_change_tracking(first_visible, last_visible)
	_draw_minimap_markers()

func _connect_signals() -> void:
	text_changed.connect(_on_text_changed)
	code_completion_requested.connect(_on_code_completion_requested)
	caret_changed.connect(_on_caret_changed)
	breakpoint_toggled.connect(_on_breakpoint_toggled)
	# Feature #4: Ctrl+Click Go To Definition
	symbol_validate.connect(_on_symbol_validate)
	symbol_lookup.connect(_on_symbol_lookup)
	mouse_exited.connect(_on_code_edit_mouse_exited)

func _on_code_edit_mouse_exited() -> void:
	if _data_tips_ref and _data_tips_ref.has_method("hide_tip"):
		_data_tips_ref.hide_tip()

# =============================================================================
# CODE COMPLETION
# =============================================================================

func _on_code_completion_requested() -> void:
	var line = get_line(get_caret_line())
	var column = get_caret_column()
	var word = _get_word_at_position(line, column)
	
	# Get context for completions
	var context = {
		"controls": _known_controls,
		"variables": _known_variables,
		"line": line,
		"column": column
	}
	
	# Check if we're after a dot (member access)
	var before_cursor = line.substr(0, column)
	if "." in before_cursor and _is_dot_in_current_expr(before_cursor):
		# ── With block context: bare .Property inside With...End With ──
		# If the text before cursor is just a dot or starts with a dot-chain
		# (e.g. ".Text1."), resolve the enclosing With object.
		var stripped_bc := before_cursor.strip_edges()
		if stripped_bc == "." or stripped_bc.begins_with("."):
			var _bc_no_ws := before_cursor.lstrip(" \t")
			if _bc_no_ws.begins_with("."):
				var with_type := _resolve_with_context()
				if not with_type.is_empty():
					# Count dots to determine depth: bare "." → 1st level,
					# ".Text1." → chained resolution needed
					var dot_expr := _bc_no_ws.substr(1)  # Strip leading dot
					if dot_expr.is_empty() or not "." in dot_expr:
						# Simple bare .  or  .partial — show With object members
						_show_member_completions_for_type(with_type)
						return
					else:
						# Chained: .Text1.  → resolve With_type.Text1
						# Strip trailing dot and split the chain
						if dot_expr.ends_with("."):
							dot_expr = dot_expr.substr(0, dot_expr.length() - 1)
						var chain_parts := dot_expr.split(".")
						# Walk from with_type through each member
						var cur_type := with_type
						for part in chain_parts:
							if part.is_empty():
								continue
							var member_clean := part
							if "(" in member_clean:
								member_clean = member_clean.get_slice("(", 0).strip_edges()
							if cur_type == "Form" and member_clean in _known_controls:
								cur_type = _get_control_type(member_clean)
							else:
								var resolved := VGIntelliSense.resolve_member_type(cur_type, member_clean)
								if resolved.is_empty() or resolved == "void":
									cur_type = "Variant"
									break
								cur_type = resolved
						_show_member_completions_for_type(cur_type)
						return
		# Extract the dot-chain expression before cursor.
		# e.g. "  Me.Text1." → ["Me", "Text1"]
		#      "  x = obj.Method." → ["obj", "Method"]
		#      "  Text1." → ["Text1"]
		var parts = before_cursor.rsplit(".", true, 1)
		if parts.size() > 0:
			# Get the full expression before the last dot
			# Note: get_slice() doesn't support negative indices, use split()[-1]
			var stripped_lhs := parts[0].strip_edges()
			var expr := stripped_lhs.split(" ")[-1] if " " in stripped_lhs else stripped_lhs
			# Also strip away any leading = or ( for cases like "x = obj."
			for strip_char in ["=", "(", ",", "+", "-", "*", "/", "&"]:
				if strip_char in expr:
					expr = expr.rsplit(strip_char, true, 1)[-1].strip_edges()
			
			# ── Array element dot: arr(0). or col(key). ──
			# If expr ends with ), extract the base and resolve element type
			if expr.ends_with(")"):
				var paren_pos := expr.rfind("(")
				if paren_pos > 0:
					var arr_name := expr.substr(0, paren_pos).strip_edges()
					# Strip leading operators from arr_name too
					for sc in ["=", "(", ",", "+", "-", "*", "/", "&"]:
						if sc in arr_name:
							arr_name = arr_name.rsplit(sc, true, 1)[-1].strip_edges()
					var elem_type := _infer_array_element_type(arr_name)
					if not elem_type.is_empty() and elem_type != "Variant" and elem_type != "Object":
						_show_member_completions_for_type(elem_type)
						return
			
			# ── Function return type dot: GetName(). ──
			# If expr ends with ) and is a known function, resolve its return type
			if expr.ends_with(")"):
				var paren_pos := expr.rfind("(")
				if paren_pos > 0:
					var func_name := expr.substr(0, paren_pos).strip_edges()
					for sc in ["=", "(", ",", "+", "-"]:
						if sc in func_name:
							func_name = func_name.rsplit(sc, true, 1)[-1].strip_edges()
					var ret_type := _get_function_return_type(func_name)
					if not ret_type.is_empty() and ret_type != "Variant":
						_show_member_completions_for_type(ret_type)
						return
			
			# Handle chained dots: Me.Text1. → resolve Me → get Text1's type
			if "." in expr:
				var chain := expr.split(".")
				var resolved_type := _resolve_dot_chain(chain)
				_show_member_completions_for_type(resolved_type)
			elif not expr.is_empty():
				_show_member_completions(expr)
			else:
				# Empty expr after stripping operators — could be With context
				# e.g. "x = .Text" or "If .Visible Then" inside a With block
				var with_type := _resolve_with_context()
				if not with_type.is_empty():
					_show_member_completions_for_type(with_type)
			return
	
	# ── CBM abbreviation check ──
	# If the user typed exactly 2 uppercase letters at a statement boundary,
	# offer CBM expansion(s) before regular completions.
	if word.length() == 2 and word == word.to_upper() and _is_cbm_boundary(line, column):
		var upper_word = word.to_upper()
		if CBM_UNAMBIGUOUS.has(upper_word):
			var expansion: String = CBM_UNAMBIGUOUS[upper_word]
			add_code_completion_option(
				CodeEdit.KIND_PLAIN_TEXT,
				expansion + " (CBM: " + upper_word + ")",
				expansion,
				Color(0.5, 1.0, 0.5),  # green tint for CBM
				null, null, 0
			)
			update_code_completion_options(true)
			return
		if CBM_AMBIGUOUS.has(upper_word):
			var options: Array = CBM_AMBIGUOUS[upper_word]
			for opt in options:
				add_code_completion_option(
					CodeEdit.KIND_PLAIN_TEXT,
					opt + " (CBM: " + upper_word + ")",
					opt,
					Color(0.5, 1.0, 0.5),
					null, null, 0
				)
			update_code_completion_options(true)
			return
	
	# ── GoTo / GoSub label completion ──
	# If the text before cursor ends with  GoTo <partial>  or  GoSub <partial>,
	# offer only labels defined in the current script.
	var _goto_re := RegEx.new()
	_goto_re.compile("(?i)\\b(goto|gosub)\\s+(\\w*)$")
	var goto_match := _goto_re.search(before_cursor)
	if goto_match:
		var label_prefix := goto_match.get_string(2).to_lower()
		var labels := _scan_labels()
		# Collect labels that match the typed prefix
		var matching_labels: Array[String] = []
		for lbl in labels:
			if label_prefix.is_empty() or lbl.to_lower().begins_with(label_prefix):
				matching_labels.append(lbl)
		# If the only match is an exact match for what's already typed the
		# user has finished the label — don't re-pop the completion list
		# (otherwise Enter / Tab get swallowed by the popup forever).
		var already_complete := false
		if not label_prefix.is_empty() and matching_labels.size() == 1 \
				and matching_labels[0].to_lower() == label_prefix:
			already_complete = true
		if not already_complete and not matching_labels.is_empty():
			for lbl in matching_labels:
				add_code_completion_option(
					CodeEdit.KIND_PLAIN_TEXT,
					lbl + "  (Label)",
					lbl,
					Color(1.0, 0.85, 0.4),  # gold tint for labels
					null, null, 0
				)
			update_code_completion_options(true)
			return
		# Already complete or no labels — fall through to regular completions
		# so the user still gets keyword / variable suggestions.
	
	# Regular completions
	var completions = VGIntelliSense.get_completions(word, context)
	
	for completion in completions:
		var kind = _convert_kind(completion.get("kind", "text"))
		var insert_text = completion.get("insert_text", completion["text"])
		
		# Expand snippet placeholders (${N:default} → default, ${0} → "")
		if completion.get("kind", "") == "snippet":
			insert_text = _expand_snippet_text(insert_text)
		
		add_code_completion_option(
			kind,
			completion["text"],
			insert_text,
			Color.WHITE,
			null,
			null,
			0
		)
	
	update_code_completion_options(true)

func _show_member_completions(obj_name: String) -> void:
	# ── 1. VB6 Global Objects: App., Screen., Clipboard., Err., Debug., Printer. ──
	var global_members := VGIntelliSense.get_global_object_members(obj_name)
	if not global_members.is_empty():
		for member in global_members:
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"],
				member["text"],
				Color(0.9, 0.85, 0.6),  # gold tint for global objects
				null, null, 0
			)
		update_code_completion_options(true)
		return
	
	# ── 2. Enum members: MyEnum. → show enum values ──
	if _known_enums.has(obj_name):
		var members: Array = _known_enums[obj_name]
		for member_name in members:
			add_code_completion_option(
				CodeEdit.KIND_CONSTANT,
				member_name,
				member_name,
				Color(0.7, 0.9, 0.7),  # green tint for enum members
				null, null, 0
			)
		update_code_completion_options(true)
		return
	
	# ── 2b. UDT/Type members: Dim p As Player → p. shows x, y, score ──
	var udt_type := _variable_types.get(obj_name.to_lower(), "")
	if not udt_type.is_empty() and _known_udts.has(udt_type):
		var udt_fields: Array = _known_udts[udt_type]
		for field in udt_fields:
			add_code_completion_option(
				CodeEdit.KIND_MEMBER,
				field["name"],
				field["name"],
				Color(0.7, 0.85, 1.0),  # light blue for UDT fields
				null, null, 0
			)
		update_code_completion_options(true)
		return
	# Also check if obj_name itself is a UDT type name (static member access)
	if _known_udts.has(obj_name):
		var udt_fields: Array = _known_udts[obj_name]
		for field in udt_fields:
			add_code_completion_option(
				CodeEdit.KIND_MEMBER,
				field["name"],
				field["name"],
				Color(0.7, 0.85, 1.0),
				null, null, 0
			)
		update_code_completion_options(true)
		return
	
	# ── 2c. Module dot-completion: Module1. → show public subs/vars/consts ──
	for mod_info in _imported_modules:
		if mod_info.get("name", "").nocasecmp_to(obj_name) == 0:
			# Subs/Functions
			if mod_info.has("subs"):
				for sub_name in mod_info["subs"]:
					add_code_completion_option(
						CodeEdit.KIND_FUNCTION,
						sub_name,
						sub_name,
						Color(0.6, 0.9, 0.6),  # green for module functions
						null, null, 0
					)
			# Variables
			if mod_info.has("variables"):
				for var_name in mod_info["variables"]:
					add_code_completion_option(
						CodeEdit.KIND_VARIABLE,
						var_name,
						var_name,
						Color(0.8, 0.8, 0.6),  # warm for module variables
						null, null, 0
					)
			# Constants
			if mod_info.has("constants"):
				for const_name in mod_info["constants"]:
					add_code_completion_option(
						CodeEdit.KIND_CONSTANT,
						const_name,
						const_name,
						Color(0.9, 0.7, 0.5),  # orange for constants
						null, null, 0
					)
			update_code_completion_options(true)
			return
	
	# ── 3. Me. / Form. / Form1. — show form controls + form-level properties/methods ──
	var _is_form_ref := (obj_name.nocasecmp_to("Me") == 0
		or obj_name.nocasecmp_to("Form") == 0
		or (not _form_name.is_empty() and obj_name.nocasecmp_to(_form_name) == 0))
	if _is_form_ref:
		# Form's own controls
		for ctrl_name in _known_controls:
			var ctrl_type := _get_control_type(ctrl_name)
			add_code_completion_option(
				CodeEdit.KIND_MEMBER,
				ctrl_name,
				ctrl_name,
				Color(0.6, 0.9, 1.0),  # cyan tint for controls
				null, null, 0
			)
		# Form-level members (Caption, Width, Height, Show, Hide, etc.)
		for member in VGIntelliSense.get_form_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "property")),
				member["text"],
				member["text"],
				Color(0.85, 0.85, 1.0),  # light blue for form members
				null, null, 0
			)
		update_code_completion_options(true)
		return
	
	# ── 3. Resolve the object's type ──
	var obj_type := _infer_type(obj_name)
	
	# ── 5. VB6 String members ──
	if obj_type == "String":
		for member in VGIntelliSense.get_string_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"],
				member["text"],
				Color(0.9, 0.8, 0.5),
				null, null, 0
			)
		update_code_completion_options(true)
		return
	
	# ── 6. VB6 Collection / Dictionary members ──
	if obj_type == "Collection":
		for member in VGIntelliSense.get_collection_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"],
				member["text"],
				Color(0.9, 0.8, 0.5),
				null, null, 0
			)
		update_code_completion_options(true)
		return
	if obj_type == "Dictionary":
		for member in VGIntelliSense.get_dictionary_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"],
				member["text"],
				Color(0.9, 0.8, 0.5),
				null, null, 0
			)
		update_code_completion_options(true)
		return
	
	# ── 7. Resolve VB6 control type → Godot class for ClassDB lookup ──
	var godot_type := VGIntelliSense.resolve_control_type(obj_type)
	
	# ── 8. VB6-friendly property aliases (Caption, Value, Text, etc.) ──
	# Show these first so VB6 users see familiar names at the top.
	var vb6_aliases := VGIntelliSense.get_vb6_property_aliases(godot_type)
	for alias in vb6_aliases:
		add_code_completion_option(
			_convert_kind(alias.get("kind", "property")),
			alias["text"],
			alias["text"],
			Color(1.0, 0.95, 0.7),  # warm yellow for VB6 aliases
			null, null, 0
		)
	
	# ── 9. ClassDB / Variant methods + properties ──
	var methods := VGIntelliSense.get_method_completions(godot_type)
	for method in methods:
		add_code_completion_option(
			_convert_kind(method.get("kind", "method")),
			method["text"],
			method["text"],
			Color.WHITE,
			null, null, 0
		)
	
	var properties := VGIntelliSense.get_property_completions(godot_type)
	for prop in properties:
		add_code_completion_option(
			_convert_kind(prop.get("kind", "property")),
			prop["text"],
			prop["text"],
			Color.WHITE,
			null, null, 0
		)
	
	update_code_completion_options(true)

## Shows member completions for an already-resolved type name (used for chained dots).
func _show_member_completions_for_type(type_name: String) -> void:
	# UDT/Type members: if the type is a known UDT, show its fields
	if _known_udts.has(type_name):
		var udt_fields: Array = _known_udts[type_name]
		for field in udt_fields:
			add_code_completion_option(
				CodeEdit.KIND_MEMBER,
				field["name"], field["name"],
				Color(0.7, 0.85, 1.0), null, null, 0)
		update_code_completion_options(true)
		return
	# String type
	if type_name == "String":
		for member in VGIntelliSense.get_string_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"], member["text"],
				Color(0.9, 0.8, 0.5), null, null, 0)
		update_code_completion_options(true)
		return
	# Collection / Dictionary
	if type_name == "Collection":
		for member in VGIntelliSense.get_collection_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"], member["text"],
				Color(0.9, 0.8, 0.5), null, null, 0)
		update_code_completion_options(true)
		return
	if type_name == "Dictionary":
		for member in VGIntelliSense.get_dictionary_members():
			add_code_completion_option(
				_convert_kind(member.get("kind", "method")),
				member["text"], member["text"],
				Color(0.9, 0.8, 0.5), null, null, 0)
		update_code_completion_options(true)
		return
	# Global objects (App, Screen, Clipboard, Err, Debug, Printer)
	if type_name.begins_with("GlobalObject:"):
		var obj_name := type_name.substr(len("GlobalObject:"))
		for member in VGIntelliSense.get_global_object_members(obj_name):
			add_code_completion_option(
				_convert_kind(member.get("kind", "property")),
				member["text"], member["text"],
				Color(0.95, 0.85, 0.6), null, null, 0)
		update_code_completion_options(true)
		return
	# Resolve to Godot type
	var godot_type := VGIntelliSense.resolve_control_type(type_name)
	# VB6 aliases first
	var vb6_aliases := VGIntelliSense.get_vb6_property_aliases(godot_type)
	for alias in vb6_aliases:
		add_code_completion_option(
			_convert_kind(alias.get("kind", "property")),
			alias["text"], alias["text"],
			Color(1.0, 0.95, 0.7), null, null, 0)
	# ClassDB / Variant methods + properties
	for method in VGIntelliSense.get_method_completions(godot_type):
		add_code_completion_option(
			_convert_kind(method.get("kind", "method")),
			method["text"], method["text"],
			Color.WHITE, null, null, 0)
	for prop in VGIntelliSense.get_property_completions(godot_type):
		add_code_completion_option(
			_convert_kind(prop.get("kind", "property")),
			prop["text"], prop["text"],
			Color.WHITE, null, null, 0)
	update_code_completion_options(true)

## Resolves a chained dot expression like ["Me", "Text1"] to a final type.
## Me.Text1. → resolve "Me" finds "Text1" is a control → return its Godot type.
func _resolve_dot_chain(chain: Array) -> String:
	if chain.is_empty():
		return "Object"
	
	# Start with the first element
	var current_name: String = chain[0]
	var current_type := ""
	
	# Strip parentheses from first element too (e.g. GetName().ToUpper.)
	var first_clean := current_name
	var first_had_parens := false
	if "(" in first_clean:
		first_clean = first_clean.get_slice("(", 0).strip_edges()
		first_had_parens = true
	
	# Is first element Me/Form/Form1?
	if (first_clean.nocasecmp_to("Me") == 0
		or first_clean.nocasecmp_to("Form") == 0
		or (not _form_name.is_empty() and first_clean.nocasecmp_to(_form_name) == 0)):
		current_type = "Form"
	elif VGIntelliSense.is_global_object(first_clean):
		current_type = "GlobalObject:" + first_clean
	elif first_had_parens:
		# First element is a function call — resolve its return type
		var ret := _get_function_return_type(first_clean)
		if not ret.is_empty() and ret != "Variant":
			current_type = ret
		else:
			current_type = _infer_type(first_clean)
	else:
		current_type = _infer_type(first_clean)
	
	# Walk the rest of the chain, resolving each member's return type
	for i in range(1, chain.size()):
		var member_name: String = chain[i]
		if member_name.is_empty():
			continue
		
		# Strip parentheses from method calls in chains:
		# e.g. "get_parent()" → "get_parent",  "Item(1)" → "Item"
		var member_clean := member_name
		if "(" in member_clean:
			member_clean = member_clean.get_slice("(", 0).strip_edges()
		
		# If current context is a Form, the member might be a control name
		if current_type == "Form":
			if member_clean in _known_controls:
				current_type = _get_control_type(member_clean)
				continue
			# Check Form members (Show, Hide, Caption, etc.)
			var form_resolved := VGIntelliSense.resolve_member_type("Form", member_clean)
			if not form_resolved.is_empty() and form_resolved != "void":
				current_type = form_resolved
			else:
				current_type = "Variant"
		elif _known_udts.has(current_type):
			# UDT chain: player.pos → look up "pos" field → get its type
			var udt_fields: Array = _known_udts[current_type]
			var found := false
			for field in udt_fields:
				if field["name"].nocasecmp_to(member_clean) == 0:
					current_type = field.get("type", "Variant")
					found = true
					break
			if not found:
				current_type = "Variant"
		else:
			# Resolve member return type via VGIntelliSense (ClassDB, VB6 aliases, etc.)
			var resolved := VGIntelliSense.resolve_member_type(current_type, member_clean)
			if resolved.is_empty() or resolved == "void":
				current_type = "Variant"
			else:
				current_type = resolved
	
	return current_type

## Scans the entire script text for VB6-style labels.
## A label is an identifier followed by a colon at the start of a line
## (with optional leading whitespace), e.g.  MyLabel:
## Returns an Array[String] of unique label names (preserving original casing).
func _scan_labels() -> Array[String]:
	var labels: Array[String] = []
	var seen := {}  # lowercase → true, to avoid duplicates
	var label_re := RegEx.new()
	# Match:  optional whitespace, then an identifier, then a colon.
	# Negative lookahead avoids matching  Sub Foo():  or  Function Bar():
	# by requiring the colon to come right after the identifier (with
	# optional whitespace), NOT after parentheses.
	label_re.compile("^[ \\t]*([A-Za-z_]\\w*)\\s*:")
	
	# Keywords that might appear with a colon in other contexts
	var excluded := {
		"sub": true, "function": true, "property": true, "end": true,
		"private": true, "public": true, "friend": true, "static": true,
		"dim": true, "redim": true, "const": true, "type": true,
		"enum": true, "class": true, "if": true, "elseif": true,
		"else": true, "select": true, "case": true, "for": true,
		"do": true, "while": true, "with": true, "get": true,
		"set": true, "let": true, "default": true, "rem": true,
	}
	
	for i in range(get_line_count()):
		var line_text := get_line(i)
		var m := label_re.search(line_text)
		if m:
			var name := m.get_string(1)
			var lower := name.to_lower()
			if lower not in excluded and lower not in seen:
				seen[lower] = true
				labels.append(name)
	return labels

func _convert_kind(kind_string: String) -> int:
	match kind_string:
		"keyword": return CodeEdit.KIND_PLAIN_TEXT  # No specific keyword kind
		"function": return CodeEdit.KIND_FUNCTION
		"type": return CodeEdit.KIND_CLASS
		"variable": return CodeEdit.KIND_VARIABLE
		"field": return CodeEdit.KIND_MEMBER
		"snippet": return CodeEdit.KIND_PLAIN_TEXT
		"method": return CodeEdit.KIND_FUNCTION
		"property": return CodeEdit.KIND_MEMBER
		"signal": return CodeEdit.KIND_SIGNAL
		"constant": return CodeEdit.KIND_CONSTANT
		"module": return CodeEdit.KIND_CLASS
		_: return CodeEdit.KIND_PLAIN_TEXT

func _is_dot_in_current_expr(before_cursor: String) -> bool:
	## Check whether the last dot in before_cursor belongs to the current
	## sub-expression.  If an expression-breaking operator (=, +, (, etc.)
	## appears *after* the last dot, the dot is in a previous sub-expression
	## and we should fall through to global completions instead.
	## Example: "me.BackColor=vb" → dot is before '=' → return false
	##          "Me."            → dot at end        → return true
	var last_dot_pos := before_cursor.rfind(".")
	if last_dot_pos < 0:
		return false
	var text_after_dot := before_cursor.substr(last_dot_pos + 1)
	for bc in ["=", "(", ")", ",", "+", "-", "*", "/", "&", "<", ">"]:
		if bc in text_after_dot:
			return false
	return true

func _get_word_at_position(line: String, column: int) -> String:
	if column == 0:
		return ""
	
	var start = column - 1
	while start > 0 and _is_word_char(line[start - 1]):
		start -= 1
	
	return line.substr(start, column - start)

func _is_word_char(c: String) -> bool:
	# A single digit is not a valid identifier (cannot start a name), but it is
	# part of names like B256_DrawMenuHub. Stopping there made Go to Definition
	# look up "_DrawMenuHub" and miss the imported Sub.
	if c.is_empty():
		return false
	if c >= "0" and c <= "9":
		return true
	return c.is_valid_identifier() or c == "_"

func _infer_type(var_name: String) -> String:
	# 0. Form name reference (Form1 → Form type, same as Me)
	if not _form_name.is_empty() and var_name.nocasecmp_to(_form_name) == 0:
		return "Form"
	
	# 1. Check the parsed variable type map first (Dim x As Type)
	var lower_name := var_name.to_lower()
	if _variable_types.has(lower_name):
		return _variable_types[lower_name]
	
	# 2. Check if it's a known control — resolve to its actual type
	if var_name in _known_controls:
		return _get_control_type(var_name)
	
	# 3. Try Dim regex as fallback for dynamically typed vars
	var text = get_text()
	var regex = RegEx.new()
	regex.compile("(?i)(?:Dim|Private|Public|Static)\\s+" + var_name + "\\s+As\\s+(\\w+)")
	var match = regex.search(text)
	if match:
		return match.get_string(1)
	
	# 4. Check if it's a Godot type name (for static member access like Vector2.ZERO)
	if ClassDB.class_exists(var_name):
		return var_name
	
	return "Object"

## Returns the Godot-equivalent type name for a form control by looking up
## its "type" field from the control info list.
func _get_control_type(ctrl_name: String) -> String:
	for info in _control_info_list:
		if info.get("name", "") == ctrl_name:
			var vb6_type: String = info.get("type", "")
			if not vb6_type.is_empty():
				return VGIntelliSense.resolve_control_type(vb6_type)
	return "Control"

## Resolves the With context at the cursor position by walking backwards
## through lines to find the enclosing With <expression> statement.
## Returns the type of the With object, or "" if not inside a With block.
func _resolve_with_context() -> String:
	var caret_line := get_caret_line()
	var with_depth := 0  # Track nested With/End With
	
	for i in range(caret_line, -1, -1):
		var line_stripped := get_line(i).strip_edges().to_lower()
		# Count End With (increases nesting when walking backwards)
		if line_stripped == "end with":
			with_depth += 1
			continue
		# Found a With statement
		if line_stripped.begins_with("with "):
			if with_depth > 0:
				with_depth -= 1  # This With is paired with an End With we saw
				continue
			# This is our enclosing With — extract the object expression
			var with_line := get_line(i).strip_edges()
			var with_expr := with_line.substr(5).strip_edges()  # Skip "With "
			# Resolve the With expression to a type
			if with_expr.nocasecmp_to("Me") == 0:
				return "Form"
			# Check if it's a known variable
			var with_type := _infer_type(with_expr)
			if with_type != "Object":
				return with_type
			# Check if it's a known control
			if with_expr in _known_controls:
				return _get_control_type(with_expr)
			# Could be a chained expression: With Me.Text1
			if "." in with_expr:
				var chain := with_expr.split(".")
				return _resolve_dot_chain(chain)
			return with_type
	
	return ""  # Not inside a With block

## Returns the element type for an array or collection variable.
## e.g. Dim arr() As String → "String", Dim items As Collection → "Variant"
func _infer_array_element_type(var_name: String) -> String:
	var lower_name := var_name.to_lower()
	# Check parsed variable types first — arrays declared as Dim arr() As Type
	# store the element type directly
	if _variable_types.has(lower_name):
		return _variable_types[lower_name]
	# Fallback: scan for Dim arr(...) As Type
	var text := get_text()
	var regex := RegEx.new()
	regex.compile("(?i)(?:Dim|Private|Public|Static)\\s+" + var_name + "\\s*\\([^)]*\\)\\s+As\\s+(\\w+)")
	var m := regex.search(text)
	if m:
		return m.get_string(1)
	return "Variant"

## Returns the return type of a Function by scanning declarations.
## e.g. Function GetName() As String → "String"
func _get_function_return_type(func_name: String) -> String:
	var lower_name := func_name.to_lower()
	# Check the parsed function return types cache
	if _known_functions.has(lower_name):
		return _known_functions[lower_name]
	# Fallback: regex scan
	var text := get_text()
	var regex := RegEx.new()
	regex.compile("(?i)(?:Public\\s+|Private\\s+|Static\\s+|Friend\\s+)?Function\\s+" + func_name + "\\s*\\([^)]*\\)\\s+As\\s+(\\w+)")
	var m := regex.search(text)
	if m:
		return m.get_string(1)
	# Check for Property Get with return type
	regex.compile("(?i)(?:Public\\s+|Private\\s+)?Property\\s+Get\\s+" + func_name + "\\s*\\([^)]*\\)\\s+As\\s+(\\w+)")
	m = regex.search(text)
	if m:
		return m.get_string(1)
	return ""

# =============================================================================
# SNIPPET EXPANSION
# =============================================================================

## Expands snippet template placeholders into clean VB6 code.
## ${N:default} → default, ${0} → removed.
## Adds the current line's indentation to continuation lines.
func _expand_snippet_text(code: String) -> String:
	if _snippet_regex == null:
		_snippet_regex = RegEx.new()
		_snippet_regex.compile("\\$\\{\\d+:([^}]*)\\}")
	var result := _snippet_regex.sub(code, "$1", true)
	result = result.replace("${0}", "")
	# Strip trailing whitespace left by ${0} removal
	var lines := result.split("\n")
	if lines.size() <= 1:
		return result
	# Add current line's indentation to continuation lines
	var base_indent := "\t".repeat(_get_line_indent(get_caret_line()))
	var indented: PackedStringArray = []
	for i in range(lines.size()):
		if i == 0:
			indented.append(lines[i])
		else:
			indented.append(base_indent + lines[i])
	return "\n".join(indented)

# =============================================================================
# AUTO-INDENTATION
# =============================================================================

func _on_text_changed() -> void:
	var cur_line_count := get_line_count()
	# Detect a real Enter press (exactly +1 line).  Multi-line snippet
	# insertions add >1 line and already include closing keywords.
	if cur_line_count == _prev_line_count + 1:
		call_deferred("_handle_auto_indent")
	_prev_line_count = cur_line_count
	
	_parse_variables()
	_parse_semantic_tokens()
	_refresh_sprite_data_highlights()
	code_changed.emit(get_text())
	# Explicitly request code completion — the built-in prefix auto-trigger
	# is unreliable in @tool / embedded editor contexts.  Deferred so the
	# caret position has settled after the text change.
	call_deferred("_request_completion_deferred")

func _request_completion_deferred() -> void:
	if not has_focus():
		return
	# Trigger when the caret is at the end of a word, right after a dot (member
	# access), or right after '(' so that parameter hints fire immediately.
	var line := get_line(get_caret_line())
	var col := get_caret_column()
	if col > 0:
		var last_char := line[col - 1]
		if _is_word_char(last_char) or last_char == "." or last_char == "(":
			request_code_completion(true)

func _handle_auto_indent() -> void:
	var line_idx = get_caret_line()
	if line_idx == 0:
		return
	
	var prev_line = get_line(line_idx - 1).strip_edges()
	var current_indent = _get_line_indent(line_idx - 1)
	
	# Check if previous line should increase indent
	if _line_starts_block(prev_line):
		_set_line_indent(line_idx, current_indent + 1)
		# Auto-insert closing keyword (End Sub, Next, Wend, etc.)
		var closer := _get_block_closer(prev_line)
		if not closer.is_empty() and _should_insert_closer(line_idx, current_indent, closer):
			_insert_block_closer(line_idx, current_indent, closer)
		return
	
	# Check If...Then on same line (single-line If — no indent increase)
	# Multi-line If ends with "Then" and nothing after → indent
	var pl = prev_line.to_lower()
	if pl.begins_with("if ") and pl.ends_with(" then"):
		_set_line_indent(line_idx, current_indent + 1)
		if _should_insert_closer(line_idx, current_indent, "End If"):
			_insert_block_closer(line_idx, current_indent, "End If")
		return
	if pl == "else" or pl.begins_with("elseif ") or pl.begins_with("case ") or pl == "case else":
		_set_line_indent(line_idx, current_indent + 1)
		return
	
	# Check if current line should decrease indent
	var current_line = get_line(line_idx).strip_edges()
	for trigger in _dedent_triggers:
		if current_line.begins_with(trigger):
			_set_line_indent(line_idx, maxi(0, current_indent - 1))
			return
	
	# Keep same indent
	_set_line_indent(line_idx, current_indent)

## Returns true if `line` is a block-opening statement, handling optional
## access modifiers: Public Sub, Private Function, Static Property Get, etc.
func _line_starts_block(line: String) -> bool:
	var work := VGFormatter._vg_stmt_upper(line)
	if work.begins_with("WHENEVER SECTION "):
		return false
	# Strip optional access modifier prefix
	for prefix in ["PUBLIC ", "PRIVATE ", "STATIC ", "FRIEND "]:
		if work.begins_with(prefix):
			work = work.substr(prefix.length())
	# Now check against block keywords
	for keyword in _block_start_keywords + ["Interface"]:
		var kw: String = keyword.to_upper()
		if work.begins_with(kw + " ") or work.begins_with(kw + "(") or work == kw:
			return true
	return false

## Check if a two-letter abbreviation is at a valid CBM expansion point
func _is_cbm_boundary(line: String, col: int) -> bool:
	if col < 2:
		return false
	# Must be at start of statement (start of line, after space, after Then/Else/:)
	var before = line.substr(0, col - 2).strip_edges()
	if before.is_empty():
		return true
	var last_char = before[-1]
	if last_char == ":" or last_char == " ":
		return true
	var bl = before.to_lower()
	if bl.ends_with("then") or bl.ends_with("else"):
		return true
	return false

func _get_line_indent(line_idx: int) -> int:
	var line = get_line(line_idx)
	var indent = 0
	for c in line:
		if c == "\t":
			indent += 1
		elif c == " ":
			# Count spaces as partial tabs
			indent += 1.0 / indent_size
		else:
			break
	return int(indent)

func _set_line_indent(line_idx: int, indent_level: int) -> void:
	_set_line_indent_raw(line_idx, "\t".repeat(indent_level))

# =============================================================================
# BLOCK AUTO-CLOSE HELPERS
# =============================================================================

## Returns the matching closing keyword for a block-opening statement.
func _get_block_closer(line: String) -> String:
	var work := line
	# Strip optional access modifier prefix
	for prefix in ["Public ", "Private ", "Static ", "Friend "]:
		if work.begins_with(prefix):
			work = work.substr(prefix.length())
			break
	if work.begins_with("Sub ") or work.begins_with("Sub(") or work == "Sub":
		return "End Sub"
	if work.begins_with("Function ") or work.begins_with("Function(") or work == "Function":
		return "End Function"
	if work.begins_with("Property "):
		return "End Property"
	if work.begins_with("Class ") or work == "Class":
		return "End Class"
	if work.begins_with("Type ") or work == "Type":
		return "End Type"
	if work.begins_with("Enum ") or work == "Enum":
		return "End Enum"
	if work.begins_with("For Each ") or work.begins_with("For "):
		return "Next"
	if work.begins_with("While ") or work == "While":
		return "Wend"
	if work.begins_with("Do ") or work == "Do":
		return "Loop"
	if work.begins_with("Select Case") or work.begins_with("Select Match"):
		return "End Select"
	if work.begins_with("With ") or work == "With":
		return "End With"
	if work.begins_with("Using "):
		return "End Using"
	if work == "Try" or work.begins_with("Try "):
		return "End Try"
	if work.begins_with("Whenever ") or work == "Whenever":
		return "End Whenever"
	return ""

## Returns true if a block closer should be auto-inserted (not already present).
func _should_insert_closer(from_line: int, parent_indent: int, closer: String) -> bool:
	for i in range(from_line + 1, get_line_count()):
		var lt := get_line(i)
		var line_stripped := lt.strip_edges()
		if line_stripped.is_empty():
			continue
		var line_indent := _get_line_indent(i)
		# Found matching closer at same indent — don't duplicate
		if line_indent == parent_indent and line_stripped.nocasecmp_to(closer) == 0:
			return false
		# Hit content at same or lower indent that isn't the closer — block is unclosed
		if line_indent <= parent_indent:
			break
	return true

## Inserts a closing keyword below the current cursor line.
func _insert_block_closer(cursor_line: int, parent_indent: int, closer: String) -> void:
	var close_text := "\t".repeat(parent_indent) + closer
	var save_col := get_line(cursor_line).length()
	set_caret_line(cursor_line)
	set_caret_column(save_col)
	insert_text_at_caret("\n" + close_text)
	# Restore cursor to the middle line (between opener and closer)
	set_caret_line(cursor_line)
	set_caret_column(save_col)

# =============================================================================
# VARIABLE PARSING
# =============================================================================

func _parse_variables() -> void:
	_known_variables.clear()
	_variable_types.clear()
	
	var text = get_text()
	var regex = RegEx.new()
	
	# Match Dim/Private/Public/Static declarations, capturing optional As Type
	# Also handles array declarations: Dim arr(10) As Integer, Dim arr() As String
	regex.compile("(?i)(?:Dim|Private|Public|Static)\\s+(\\w+)(?:\\s*\\([^)]*\\))?(?:\\s+As\\s+(?:New\\s+)?(\\w+))?")
	var matches = regex.search_all(text)
	
	for m in matches:
		var var_name = m.get_string(1)
		if var_name not in _known_variables:
			_known_variables.append(var_name)
		# Store the declared type if present
		var type_str := m.get_string(2)
		if not type_str.is_empty():
			_variable_types[var_name.to_lower()] = type_str

	# Parameters: ByVal keycode As Integer
	var param_regex := RegEx.new()
	param_regex.compile("(?i)(?:ByVal|ByRef)\\s+(\\w+)(?:\\s+As\\s+(\\w+))?")
	var param_matches := param_regex.search_all(text)
	for pm in param_matches:
		var pname = pm.get_string(1)
		if pname not in _known_variables:
			_known_variables.append(pname)
		var ptype := pm.get_string(2)
		if not ptype.is_empty():
			_variable_types[pname.to_lower()] = ptype
	
	# Also catch "Set x = New Type" patterns for type inference
	var set_regex := RegEx.new()
	set_regex.compile("(?i)Set\\s+(\\w+)\\s*=\\s*New\\s+(\\w+)")
	var set_matches := set_regex.search_all(text)
	for sm in set_matches:
		var var_name := sm.get_string(1)
		var type_str := sm.get_string(2)
		if not var_name.is_empty() and not type_str.is_empty():
			_variable_types[var_name.to_lower()] = type_str
	
	# ── Scan for Enum blocks: _known_enums[EnumName] = [Member1, Member2, ...] ──
	_known_enums.clear()
	var lines := text.split("\n")
	var in_enum := false
	var enum_name := ""
	var enum_members: Array[String] = []
	for line_text in lines:
		var stripped := line_text.strip_edges()
		var sl := stripped.to_lower()
		if not in_enum:
			if sl.begins_with("enum ") or (sl.begins_with("public enum ") or sl.begins_with("private enum ")):
				in_enum = true
				var enum_re := RegEx.new()
				enum_re.compile("(?i)(?:Public\\s+|Private\\s+)?Enum\\s+(\\w+)")
				var em := enum_re.search(stripped)
				if em:
					enum_name = em.get_string(1)
					enum_members = []
		else:
			if sl == "end enum":
				if not enum_name.is_empty():
					_known_enums[enum_name] = enum_members.duplicate()
				in_enum = false
				enum_name = ""
			elif not stripped.is_empty() and not sl.begins_with("'"):
				var member := stripped.get_slice("=", 0).get_slice(" ", 0).strip_edges()
				if not member.is_empty():
					enum_members.append(member)
	
	# ── Scan for Type/Struct (UDT) blocks: _known_udts[TypeName] = [{name, type}] ──
	_known_udts.clear()
	var in_type := false
	var type_name := ""
	var type_fields: Array[Dictionary] = []
	for line_text in lines:
		var stripped := line_text.strip_edges()
		var sl := stripped.to_lower()
		if not in_type:
			if sl.begins_with("type ") or sl.begins_with("public type ") or sl.begins_with("private type "):
				in_type = true
				var type_re := RegEx.new()
				type_re.compile("(?i)(?:Public\\s+|Private\\s+)?Type\\s+(\\w+)")
				var tm := type_re.search(stripped)
				if tm:
					type_name = tm.get_string(1)
					type_fields = []
		else:
			if sl == "end type":
				if not type_name.is_empty():
					_known_udts[type_name] = type_fields.duplicate()
				in_type = false
				type_name = ""
			elif not stripped.is_empty() and not sl.begins_with("'"):
				# UDT field: "fieldName As Type" or just "fieldName"
				var field_re := RegEx.new()
				field_re.compile("(?i)(\\w+)(?:\\s+As\\s+(\\w+))?")
				var fm := field_re.search(stripped)
				if fm:
					type_fields.append({
						"name": fm.get_string(1),
						"type": fm.get_string(2) if not fm.get_string(2).is_empty() else "Variant"
					})
	
	# ── Scan for Function return types: _known_functions[name_lower] = ReturnType ──
	_known_functions.clear()
	var func_re := RegEx.new()
	func_re.compile("(?i)(?:Public\\s+|Private\\s+|Static\\s+|Friend\\s+)?Function\\s+(\\w+)\\s*\\([^)]*\\)\\s+As\\s+(\\w+)")
	var func_matches := func_re.search_all(text)
	for fm in func_matches:
		var fn_name := fm.get_string(1)
		var fn_ret := fm.get_string(2)
		if not fn_name.is_empty() and not fn_ret.is_empty():
			_known_functions[fn_name.to_lower()] = fn_ret
	# Also scan Property Get return types
	var prop_re := RegEx.new()
	prop_re.compile("(?i)(?:Public\\s+|Private\\s+)?Property\\s+Get\\s+(\\w+)\\s*\\([^)]*\\)\\s+As\\s+(\\w+)")
	var prop_matches := prop_re.search_all(text)
	for pm in prop_matches:
		var pn := pm.get_string(1)
		var pt := pm.get_string(2)
		if not pn.is_empty() and not pt.is_empty():
			_known_functions[pn.to_lower()] = pt
	
	# ── Scan for Import directives and parse imported module symbols ──
	_scan_imported_modules(lines)

## Sets the current form name (e.g. "Form1") so Form1. works like Me.
func set_form_name(form_name: String) -> void:
	_form_name = form_name

## Sets the known form controls for IntelliSense
func set_known_controls(controls: Array[String]) -> void:
	_known_controls = controls

## Sets the full control info list (name, type, rect, etc.) from the form designer.
## This enables type-aware dot-completion: Text1. → LineEdit properties.
func set_control_info(info_list: Array[Dictionary]) -> void:
	_control_info_list = info_list

## Adds a known control for IntelliSense
func add_known_control(control_name: String) -> void:
	if control_name not in _known_controls:
		_known_controls.append(control_name)

## Gets the current list of known variables
func get_known_variables() -> Array[String]:
	return _known_variables

## Sets pre-parsed imported module info (from plugin).
## Each entry: {name: String, path: String, subs: Array, variables: Array, constants: Array}
func set_imported_modules(modules: Array[Dictionary]) -> void:
	_imported_modules = modules

## Path of the .vg file shown in this editor (for Import resolution and Go To Definition).
func set_current_vg_path(path: String) -> void:
	_current_vg_path = path

func get_current_vg_path() -> String:
	return _current_vg_path

## Scans Import directives in the current file and parses the referenced .vg
## files to extract their public symbols for Module. dot-completion.
func _scan_imported_modules(lines: PackedStringArray) -> void:
	_imported_modules.clear()
	_imported_modules.assign(VGGoToDefinition.parse_imports("\n".join(lines), _current_vg_path))
	# Also scan for Module...End Module blocks within the current file
	var in_module := false
	var current_mod_name := ""
	var mod_subs: Array[String] = []
	var mod_vars: Array[String] = []
	var mod_consts: Array[String] = []
	for line_text in lines:
		var stripped := line_text.strip_edges()
		var sl := stripped.to_lower()
		if not in_module:
			if sl.begins_with("module ") or sl.begins_with("public module ") or sl.begins_with("private module "):
				in_module = true
				var mod_re := RegEx.new()
				mod_re.compile("(?i)(?:Public\\s+|Private\\s+)?Module\\s+(\\w+)")
				var mm := mod_re.search(stripped)
				if mm:
					current_mod_name = mm.get_string(1)
					mod_subs = []
					mod_vars = []
					mod_consts = []
		else:
			if sl == "end module":
				if not current_mod_name.is_empty():
					_imported_modules.append({
						"name": current_mod_name,
						"subs": mod_subs.duplicate(),
						"variables": mod_vars.duplicate(),
						"constants": mod_consts.duplicate()
					})
				in_module = false
				current_mod_name = ""
			elif not stripped.is_empty() and not sl.begins_with("'"):
				# Extract sub/function/variable/const from inside the Module block
				var sub_re := RegEx.new()
				sub_re.compile("(?i)(?:Public\\s+|Private\\s+)?(?:Sub|Function)\\s+(\\w+)")
				var sm := sub_re.search(stripped)
				if sm:
					mod_subs.append(sm.get_string(1))
					continue
				var const_re := RegEx.new()
				const_re.compile("(?i)(?:Public\\s+)?Const\\s+(\\w+)")
				var cm := const_re.search(stripped)
				if cm:
					mod_consts.append(cm.get_string(1))
					continue
				var dim_re := RegEx.new()
				dim_re.compile("(?i)(?:Public\\s+|Dim\\s+)(\\w+)")
				var dm := dim_re.search(stripped)
				if dm:
					mod_vars.append(dm.get_string(1))
## Parses a .vg module file and extracts its public Subs, Functions, Variables, and Constants.
func _parse_module_symbols(file_path: String, mod_name: String) -> Dictionary:
	return VGGoToDefinition.parse_module_file(file_path, mod_name)

func _vg_native_tooltip_request(_at_pos: Variant) -> String:
	# Empty string disables Godot's TooltipPanel. Data Tips owns identifier hover.
	return ""

func _make_custom_tooltip(for_text: String) -> Object:
	if for_text.is_empty():
		return null
	return _VGTheme.make_tooltip_control(for_text)

# =============================================================================
# BRACKET MATCHING
# =============================================================================

func _gui_input(event: InputEvent) -> void:
	# ── Yellow arrow drag handling (Set Next Statement) ──
	if _is_debug_paused and _executing_line >= 0:
		# Handle ongoing drag first — release and motion anywhere on the control
		if _arrow_dragging:
			if event is InputEventMouseButton:
				var mb := event as InputEventMouseButton
				if mb.button_index == MOUSE_BUTTON_LEFT and not mb.pressed:
					# Release — commit the Set Next Statement
					var target_line := _arrow_drag_line
					_arrow_dragging = false
					mouse_default_cursor_shape = Control.CURSOR_IBEAM
					if target_line >= 0 and target_line != _executing_line:
						# VB6 rule: can only Set Next Statement within the current procedure
						var exec_range := _get_enclosing_procedure_range(_executing_line)
						var target_range := _get_enclosing_procedure_range(target_line)
						if exec_range != target_range:
							push_warning("Set Next Statement: can only move within the current procedure.")
						else:
							var target_line_1based := target_line + 1
							set_executing_line(target_line)
							set_next_statement_requested.emit(target_line_1based)
					_arrow_drag_line = -1
					queue_redraw()
					if _arrow_overlay:
						_arrow_overlay.queue_redraw()
					accept_event()
					return
			if event is InputEventMouseMotion:
				var mm := event as InputEventMouseMotion
				_arrow_drag_line = _get_line_at_y(mm.position.y)
				queue_redraw()
				if _arrow_overlay:
					_arrow_overlay.queue_redraw()
				accept_event()
				return
		
		# Start drag when clicking on the executing-line arrow in the gutter.
		# Only intercept clicks on the actual arrow line — clicks on other
		# lines must pass through so users can still toggle breakpoints (F9
		# behaviour / gutter click) while paused.
		if event is InputEventMouseButton:
			var mb := event as InputEventMouseButton
			var gutter_width := get_total_gutter_width() if has_method("get_total_gutter_width") else 48.0
			if mb.position.x < gutter_width and mb.button_index == MOUSE_BUTTON_LEFT and mb.pressed:
				var clicked_line := _get_line_at_y(mb.position.y)
				if clicked_line == _executing_line:
					_arrow_dragging = true
					_arrow_drag_line = clicked_line
					mouse_default_cursor_shape = Control.CURSOR_DRAG
					_ensure_arrow_overlay()
					queue_redraw()
					if _arrow_overlay:
						_arrow_overlay.queue_redraw()
					accept_event()
					return
	
	# ── File-path hyperlink cursor + sprite thumb / gutter hover ──
	if event is InputEventMouseMotion:
		var mm := event as InputEventMouseMotion
		if mm.button_mask & MOUSE_BUTTON_MASK_RIGHT:
			accept_event()
			return
		_update_file_path_link_cursor(mm.position)
		_update_sprite_thumb_hover(mm.position)
	
	# ── Sprite thumb / gutter / label click → Sprite Editor ──
	if event is InputEventMouseButton:
		var mb_sprite := event as InputEventMouseButton
		if mb_sprite.button_index == MOUSE_BUTTON_LEFT and mb_sprite.pressed:
			var hit := _sprite_hit_at(mb_sprite.position)
			if not hit.is_empty():
				edit_sprite_data_at_line_requested.emit(int(hit.get("line", get_caret_line())))
				accept_event()
				return
			var vhit := _vector_hit_at(mb_sprite.position)
			if not vhit.is_empty():
				edit_vector_data_at_line_requested.emit(int(vhit.get("line", get_caret_line())))
				accept_event()
				return
			# Double-click on a *Sprite / *Vector label line also opens the editor.
			if mb_sprite.double_click:
				var lc_dbl := _line_column_at_pos(mb_sprite.position)
				if lc_dbl.x >= 0:
					var sec_dbl := _SpriteResolver.resolve_at_line(text, lc_dbl.x)
					if not sec_dbl.is_empty() and int(sec_dbl.get("label_line", -1)) == lc_dbl.x:
						edit_sprite_data_at_line_requested.emit(lc_dbl.x)
						accept_event()
						return
					var vsec_dbl := _VectorResolver.resolve_at_line(text, lc_dbl.x)
					if not vsec_dbl.is_empty() and int(vsec_dbl.get("label_line", -1)) == lc_dbl.x:
						edit_vector_data_at_line_requested.emit(lc_dbl.x)
						accept_event()
						return

	# ── Right-click context menu ──
	if event is InputEventMouseButton:
		var mb := event as InputEventMouseButton
		if mb.button_index == MOUSE_BUTTON_RIGHT:
			accept_event()
			if mb.pressed:
				var file_ref := get_file_ref_at_pos(mb.position)
				call_deferred("_deferred_show_context_menu", mb.position, file_ref)
			return
	
	if event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_PARENLEFT:
				_show_parameter_hint()
			KEY_I:
				if event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
					# Ctrl+Shift+I = Fix Indentation
					fix_indentation()
					accept_event()
			KEY_APOSTROPHE:
				if event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					# Ctrl+' = Toggle Comment
					toggle_comment_selection()
					accept_event()
			KEY_G:
				if event.ctrl_pressed and not event.shift_pressed:
					_show_goto_line_dialog()
					accept_event()
			KEY_F:
				if event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					find_in_file_requested.emit(false)
					accept_event()
			KEY_H:
				if event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					find_in_file_requested.emit(true)
					accept_event()
			KEY_F3:
				if not event.ctrl_pressed and not event.alt_pressed:
					find_in_file_nav_requested.emit(not event.shift_pressed)
					accept_event()
			KEY_F5:
				if _is_debug_paused and not event.ctrl_pressed and not event.shift_pressed:
					debug_continue_requested.emit()
					accept_event()
			KEY_F9:
				if not event.ctrl_pressed and not event.shift_pressed:
					toggle_breakpoint(get_caret_line())
					accept_event()
				elif event.ctrl_pressed and event.shift_pressed:
					set_conditional_breakpoint(get_caret_line())
					accept_event()
			KEY_F10:
				if _is_debug_paused:
					if event.ctrl_pressed and event.shift_pressed:
						# Ctrl+Shift+F10 = Set Next Statement (VB6 shortcut)
						var target_line_0 := get_caret_line()
						var exec_range := _get_enclosing_procedure_range(_executing_line)
						var target_range := _get_enclosing_procedure_range(target_line_0)
						if exec_range != target_range:
							push_warning("Set Next Statement: can only move within the current procedure.")
						else:
							var target := target_line_0 + 1  # 1-based
							set_executing_line(target_line_0)
							set_next_statement_requested.emit(target)
						accept_event()
					elif event.ctrl_pressed and not event.shift_pressed:
						# Ctrl+F10 = Run to Cursor
						var target := get_caret_line() + 1  # 1-based
						run_to_cursor_requested.emit(target)
						accept_event()
					elif not event.ctrl_pressed and not event.shift_pressed:
						debug_step_over_requested.emit()
						accept_event()
			KEY_F11:
				if event.ctrl_pressed and event.shift_pressed:
					# Ctrl+Shift+F11 = Set/Edit Tracepoint (Log Point)
					set_tracepoint(get_caret_line())
					accept_event()
				elif _is_debug_paused and not event.ctrl_pressed:
					if event.shift_pressed:
						debug_step_out_requested.emit()
					else:
						debug_step_into_requested.emit()
					accept_event()
			KEY_ENTER:
				if event.ctrl_pressed and event.shift_pressed and _is_debug_paused:
					# Ctrl+Shift+Enter = Edit and Continue (VB6 signature)
					edit_and_continue_requested.emit()
					accept_event()
			KEY_P:
				if event.ctrl_pressed and event.shift_pressed and event.alt_pressed and _is_debug_paused:
					# Ctrl+Shift+Alt+P = Pin inline value at current line
					_pin_variable_at_caret()
					accept_event()
			KEY_B:
				if event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					# Ctrl+B = Toggle Bookmark
					toggle_bookmark(get_caret_line())
					accept_event()
				elif event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
					# Ctrl+Shift+B = Go to Next Bookmark
					goto_next_bookmark()
					accept_event()
				elif event.ctrl_pressed and not event.shift_pressed and event.alt_pressed:
					# Ctrl+Alt+B = Go to Previous Bookmark
					goto_prev_bookmark()
					accept_event()
			# ── Feature #1: Move Lines Up/Down (Alt+Up / Alt+Down) ──
			# ── Feature #23: Expand Selection (Alt+Shift+Up) ──
			KEY_UP:
				if event.alt_pressed and not event.ctrl_pressed and not event.shift_pressed:
					move_lines_up()
					accept_event()
				elif event.alt_pressed and event.shift_pressed and not event.ctrl_pressed:
					_expand_selection()
					accept_event()
			# ── Feature #23: Shrink Selection (Alt+Shift+Down) ──
			KEY_DOWN:
				if event.alt_pressed and not event.ctrl_pressed and not event.shift_pressed:
					move_lines_down()
					accept_event()
				elif event.alt_pressed and event.shift_pressed and not event.ctrl_pressed:
					_shrink_selection()
					accept_event()
			# ── Feature #2: Duplicate Lines (Ctrl+Shift+D) ──
			KEY_D:
				if event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
					duplicate_lines()
					accept_event()
				elif event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					# Feature #5: Ctrl+D = Select Next Occurrence (multi-cursor)
					add_selection_for_next_occurrence()
					accept_event()
			# ── Feature #3: Delete Entire Line (Ctrl+Shift+K) ──
			KEY_K:
				if event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
					delete_lines()
					accept_event()
			# ── Feature #12: Overtype/Insert Mode Toggle (Insert key) ──
			KEY_INSERT:
				if not event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					set_overtype_mode_enabled(not is_overtype_mode_enabled())
					accept_event()
			# ── Feature #17: Select Line (Ctrl+L) ──
			KEY_L:
				if event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					_select_line()
					accept_event()
			# ── Feature #18: Join Lines (Ctrl+J) ──
			KEY_J:
				if event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					_join_lines()
					accept_event()
			# ── Feature #19: Transform Case (Ctrl+Shift+U = upper, Ctrl+U = lower) ──
			KEY_U:
				if event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
					_transform_case_upper()
					accept_event()
				elif event.ctrl_pressed and not event.shift_pressed and not event.alt_pressed:
					_transform_case_lower()
					accept_event()
			# ── Feature #21: Go to Matching Block (Ctrl+Shift+]) ──
			KEY_BRACKETRIGHT:
				if event.ctrl_pressed and event.shift_pressed and not event.alt_pressed:
					_go_to_matching_block()
					accept_event()
			# ── Feature #23: Expand / Shrink Selection (Alt+Shift+Up / Alt+Shift+Down) ──
			# Note: Alt+Up without shift is Move Lines (feature #1)

# ── Data Tips: forward mouse motion to VGDataTips (cream overlay, not Godot tooltip)
	if event is InputEventMouseMotion and _data_tips_ref and not _arrow_dragging:
		var mm := event as InputEventMouseMotion
		_data_tips_ref.check_hover(self, mm.position)

## Show a small popup dialog to jump to a specific line number.
func _show_goto_line_dialog() -> void:
	var dialog := AcceptDialog.new()
	dialog.title = "Go To Line"
	dialog.ok_button_text = "Go"
	dialog.min_size = Vector2i(260, 0)
	dialog.exclusive = true

	var vbox := VBoxContainer.new()
	var info_label := Label.new()
	info_label.text = "Line number (1 – %d):" % get_line_count()
	vbox.add_child(info_label)

	var line_edit := LineEdit.new()
	line_edit.placeholder_text = str(get_caret_line() + 1)
	line_edit.select_all_on_focus = true
	line_edit.text = str(get_caret_line() + 1)
	vbox.add_child(line_edit)
	dialog.add_child(vbox)

	# Accept on Enter key inside the LineEdit
	line_edit.text_submitted.connect(func(_t):
		dialog.emit_signal("confirmed")
	)

	dialog.confirmed.connect(func():
		var target := line_edit.text.strip_edges().to_int()
		if target < 1:
			target = 1
		elif target > get_line_count():
			target = get_line_count()
		set_caret_line(target - 1)
		set_caret_column(0)
		center_viewport_to_caret()
		dialog.queue_free()
	)

	dialog.canceled.connect(func():
		dialog.queue_free()
	)

	add_child(dialog)
	dialog.popup_centered()
	line_edit.grab_focus()
	line_edit.select_all()

func _show_parameter_hint() -> void:
	var line = get_line(get_caret_line())
	var column = get_caret_column()
	
	# Find the function name before the paren
	var before_paren = line.substr(0, column - 1) if column > 0 else ""
	var func_name = _get_word_at_position(before_paren, before_paren.length())
	
	if func_name.is_empty():
		return
	
	# Look up function signature — do not use Control.tooltip_text (Godot dark tooltip).
	for func_info in VGIntelliSense.BUILTIN_FUNCTIONS:
		if func_info["name"].to_lower() == func_name.to_lower():
			return
	tooltip_text = ""

# =============================================================================
# AUTO-CAPITALIZE KEYWORDS ON LINE LEAVE
# =============================================================================

func _on_caret_changed() -> void:
	var current_line = get_caret_line()
	if _prev_caret_line >= 0 and _prev_caret_line != current_line:
		# Caret moved to a different line — capitalize keywords on the previous line
		_auto_capitalize_line(_prev_caret_line)
	_prev_caret_line = current_line
	
	# ── Scope-aware occurrence highlighting ──
	var old_hw := _highlight_word
	_highlight_word = _get_word_under_caret()
	# Determine the scope (Sub/Function range) the caret is in
	_highlight_scope = _get_enclosing_procedure_range(current_line)
	if _highlight_word != old_hw:
		queue_redraw()
	
	_refresh_sprite_data_highlights()
	
	# ── Sticky scroll: show enclosing procedure at top ──
	_update_sticky_scroll(current_line)

	# VB6 Data Tips — caret on identifier while paused
	if _is_debug_paused and _data_tips_ref:
		_data_tips_ref.check_caret(self)

func _auto_capitalize_line(line_idx: int) -> void:
	if line_idx < 0 or line_idx >= get_line_count():
		return
	var line_text: String = get_line(line_idx)
	var corrected := VGKeywordAutocorrect.autocorrect_line(line_text)
	if corrected != line_text:
		set_line(line_idx, corrected)

func _is_ident_char(ch: String) -> bool:
	var code: int = ch.unicode_at(0)
	return (code >= 65 and code <= 90) or (code >= 97 and code <= 122) \
		or (code >= 48 and code <= 57) or ch == "_"

# =============================================================================
# PROCEDURE SEPARATOR LINES
# =============================================================================

# Regex patterns for procedure boundaries
var _proc_separator_regex: RegEx = null

func _ready_separators() -> void:
	_proc_separator_regex = RegEx.new()
	# Match Sub, Function, Property declarations (with optional access modifier)
	_proc_separator_regex.compile("^\\s*(?:(?:Public|Private|Static)\\s+)?(?:Sub|Function|Property)\\s+")

func _draw() -> void:
	# ── Features overlay: trigger redraw of the child overlay that draws
	#    ON TOP of text (separator lines, rainbow brackets, highlights, etc.) ──
	# NOTE: _draw() in a CodeEdit subclass renders UNDERNEATH the text
	# (CanvasItem._draw() fires before TextEdit._notification), so all
	# visible overlays must be drawn on _features_overlay instead.
	if _features_overlay:
		_features_overlay.queue_redraw()
	
	# ── Keep overlay in sync with scrolling / redraws ──
	if _arrow_overlay and (_is_debug_paused or _arrow_dragging):
		_arrow_overlay.queue_redraw()
	if _bookmark_overlay and not _bookmarks.is_empty():
		_bookmark_overlay.queue_redraw()
	if _pin_overlay and not _pinned_values.is_empty():
		_pin_overlay.queue_redraw()

# =============================================================================
# OCCURRENCE HIGHLIGHTING — scope-aware, colours copies of word under caret
# =============================================================================

## Extract the full identifier word under the caret (expanding left and right).
func _get_word_under_caret() -> String:
	var line_text := get_line(get_caret_line())
	var col := get_caret_column()
	if line_text.is_empty():
		return ""
	if col > line_text.length():
		col = line_text.length()
	var start := col
	while start > 0 and _is_word_char(line_text[start - 1]):
		start -= 1
	var end_pos := col
	while end_pos < line_text.length() and _is_word_char(line_text[end_pos]):
		end_pos += 1
	if start == end_pos:
		return ""
	return line_text.substr(start, end_pos - start)

## Public accessor for the identifier under the caret. Used by the embedded
## editor's Find All References keybinding (Ctrl+Shift+F).
func get_symbol_under_caret() -> String:
	return _get_word_under_caret()

## Draw semi-transparent highlight rectangles behind every visible occurrence
## of _highlight_word.  Scope-aware: local variables only highlight within
## the enclosing Sub/Function; module-level variables highlight everywhere.
func _refresh_sprite_data_highlights() -> void:
	var src := get_text()
	_sprite_block_ranges = _SpriteResolver.enumerate_blocks(src)
	var sec := _SpriteResolver.resolve_at_line(src, get_caret_line())
	_sprite_active_label = str(sec.get("label", "")) if not sec.is_empty() else ""
	_refresh_sprite_thumbs_and_folds(src)
	_vector_block_ranges = _VectorResolver.enumerate_blocks(src)
	_vector_block_ranges.append_array(_WireResolver.enumerate_blocks(src))
	var vsec := _VectorResolver.resolve_at_line(src, get_caret_line())
	if vsec.is_empty():
		vsec = _WireResolver.resolve_at_line(src, get_caret_line())
	_vector_active_label = str(vsec.get("label", "")) if not vsec.is_empty() else ""
	_file_path_ranges = _OpenPathResolver.enumerate_path_literals(text)
	_string_literal_ranges = []
	for ref in _OpenPathHighlight.enumerate_quoted_strings(text):
		if not _OpenPathHighlight.is_actionable_literal(ref, _file_path_ranges):
			_string_literal_ranges.append(ref)
	if _features_overlay:
		_features_overlay.queue_redraw()


## Build / refresh label-line thumbnails and auto-fold indented *Sprite blocks.
## Fold policy: ProjectSettings vg/editor/sprite_data_fold = on_change|on_open|never.
func _refresh_sprite_thumbs_and_folds(src: String) -> void:
	if not _sprite_open_migrated:
		_sprite_open_migrated = true
		var migrated := _SpriteUx.migrate_all_indents(self)
		if migrated > 0:
			src = get_text()
			_sprite_block_ranges = _SpriteResolver.enumerate_blocks(src)
			_vector_block_ranges = _VectorResolver.enumerate_blocks(src)
			_vector_block_ranges.append_array(_WireResolver.enumerate_blocks(src))
	var seen: Dictionary = {}
	var caret := get_caret_line()
	var fold_on_change := _SpriteUx.should_auto_fold_on_change()
	var fold_on_open := _SpriteUx.should_auto_fold_on_open()
	for block in _sprite_block_ranges:
		var label := str(block.get("label", ""))
		if label.is_empty():
			continue
		seen[label] = true
		var label_line: int = int(block.get("label_line", -1))
		var end_line: int = int(block.get("end_line", label_line))
		var full := _SpriteResolver.resolve_at_line(src, label_line)
		if full.is_empty():
			continue
		var sig := _sprite_block_content_sig(full)
		_update_sprite_thumb_cache(label, full, sig)
		var first_sight := not _sprite_fold_sig.has(label)
		var sig_changed := str(_sprite_fold_sig.get(label, "")) != sig
		if sig_changed:
			_sprite_fold_sig[label] = sig
		var want_fold := false
		if fold_on_change and (sig_changed or first_sight):
			want_fold = true
		elif fold_on_open and first_sight:
			want_fold = true
		if want_fold:
			_sprite_pending_fold[label] = true
		var caret_on_data := caret > label_line and caret <= end_line
		if bool(_sprite_pending_fold.get(label, false)) and not caret_on_data:
			if can_fold_line(label_line) and not is_line_folded(label_line):
				fold_line(label_line)
			_sprite_pending_fold[label] = false
	for key in _sprite_thumb_cache.keys():
		if not seen.has(key):
			_sprite_thumb_cache.erase(key)
	for key in _sprite_fold_sig.keys():
		if not seen.has(key):
			_sprite_fold_sig.erase(key)
	for key in _sprite_pending_fold.keys():
		if not seen.has(key):
			_sprite_pending_fold.erase(key)
	_refresh_vector_folds(src, caret, fold_on_change, fold_on_open)
	sprite_blocks_changed.emit()


func _refresh_vector_folds(src: String, caret: int, fold_on_change: bool, fold_on_open: bool) -> void:
	var seen: Dictionary = {}
	for block in _vector_block_ranges:
		var label := str(block.get("label", ""))
		if label.is_empty():
			continue
		seen[label] = true
		var label_line: int = int(block.get("label_line", -1))
		var end_line: int = int(block.get("end_line", label_line))
		var sig := "%s|%d|%d" % [label, label_line, end_line]
		# Content fingerprint from raw lines
		var h := 0
		for li in range(label_line, end_line + 1):
			if li >= 0 and li < get_line_count():
				h = ((h * 33) + hash(get_line(li))) & 0x7fffffff
		sig += "|%d" % h
		var first_sight := not _vector_fold_sig.has(label)
		var sig_changed := str(_vector_fold_sig.get(label, "")) != sig
		if sig_changed:
			_vector_fold_sig[label] = sig
		var want_fold := false
		if fold_on_change and (sig_changed or first_sight):
			want_fold = true
		elif fold_on_open and first_sight:
			want_fold = true
		if want_fold:
			_vector_pending_fold[label] = true
		var caret_on_data := caret > label_line and caret <= end_line
		if bool(_vector_pending_fold.get(label, false)) and not caret_on_data:
			if can_fold_line(label_line) and not is_line_folded(label_line):
				fold_line(label_line)
			_vector_pending_fold[label] = false
	for key in _vector_fold_sig.keys():
		if not seen.has(key):
			_vector_fold_sig.erase(key)
	for key in _vector_pending_fold.keys():
		if not seen.has(key):
			_vector_pending_fold.erase(key)


func _sprite_block_content_sig(sec: Dictionary) -> String:
	var pixels: PackedInt32Array = sec.get("pixels", PackedInt32Array())
	var h := 0
	for p in pixels:
		h = ((h * 33) + int(p)) & 0x7fffffff
	return "%s|%d|%d|%d|%d|%d|%d" % [
		str(sec.get("label", "")),
		int(sec.get("w", 0)),
		int(sec.get("h", 0)),
		int(sec.get("transparent", 0)),
		int(sec.get("palette_id", 0)),
		pixels.size(),
		h,
	]


func _update_sprite_thumb_cache(label: String, sec: Dictionary, sig: String) -> void:
	var cur: Dictionary = _sprite_thumb_cache.get(label, {})
	if str(cur.get("sig", "")) == sig and cur.get("tex") != null:
		return
	var w: int = int(sec.get("w", 0))
	var h: int = int(sec.get("h", 0))
	if w < 1 or h < 1:
		return
	var img: Image = _SpriteSync.image_from_pixels(
		sec.get("pixels", PackedInt32Array()),
		w,
		h,
		int(sec.get("palette_id", 0)),
		int(sec.get("transparent", 0))
	)
	var edge := float(_SpriteHighlight.THUMB_MAX_EDGE)
	var scale := edge / float(maxi(w, h))
	var dw := maxi(1, int(ceil(float(w) * scale)))
	var dh := maxi(1, int(ceil(float(h) * scale)))
	if dw != w or dh != h:
		img.resize(dw, dh, Image.INTERPOLATE_NEAREST)
	var tex := ImageTexture.create_from_image(img)
	_sprite_thumb_cache[label] = {
		"sig": sig,
		"tex": tex,
		"w": dw,
		"h": dh,
		"full_w": w,
		"full_h": h,
		"palette_id": int(sec.get("palette_id", 0)),
		"transparent": int(sec.get("transparent", 0)),
		"pixels": sec.get("pixels", PackedInt32Array()),
	}


func _draw_sprite_data_gutter_icons(first_visible: int, last_visible: int) -> void:
	if _sprite_block_ranges.is_empty() or _features_overlay == null:
		return
	var row_height := float(get_line_height())
	var icon_w := _SpriteHighlight.GUTTER_ICON_W
	var x := get_theme_stylebox("normal").get_margin(SIDE_LEFT) + 2.0
	for gutter in get_gutter_count():
		if get_gutter_name(gutter) == "sprite_data":
			break
		if is_gutter_drawn(gutter):
			x += get_gutter_width(gutter)
	for block in _sprite_block_ranges:
		var label := str(block.get("label", ""))
		var label_line: int = int(block.get("label_line", -1))
		if label_line < first_visible or label_line > last_visible:
			continue
		var pos := get_pos_at_line_column(label_line, 0)
		if pos.y < 0:
			continue
		var y := float(pos.y) - row_height + (row_height - icon_w) * 0.5
		var rect := Rect2(x, y, icon_w, icon_w)
		var col := _SpriteHighlight.GUTTER_ICON_HOVER if label == _sprite_peek_label_name \
			else _SpriteHighlight.GUTTER_ICON_COLOR
		# Tiny paintbrush: square + tip.
		_features_overlay.draw_rect(rect.grow(-2.0), col)
		_features_overlay.draw_line(
			Vector2(rect.position.x + 2.0, rect.end.y - 2.0),
			Vector2(rect.end.x - 1.0, rect.position.y + 2.0),
			col, 1.5
		)
		_sprite_gutter_hits.append({"label": label, "line": label_line, "rect": rect})


func _draw_sprite_data_thumbnails(first_visible: int, last_visible: int) -> void:
	if _sprite_block_ranges.is_empty() or _features_overlay == null or _sprite_thumb_cache.is_empty():
		return
	var row_height := float(get_line_height())
	for block in _sprite_block_ranges:
		var label := str(block.get("label", ""))
		var label_line: int = int(block.get("label_line", -1))
		if label_line < first_visible or label_line > last_visible:
			continue
		var entry: Dictionary = _sprite_thumb_cache.get(label, {})
		var tex: Texture2D = entry.get("tex") as Texture2D
		if tex == null:
			continue
		var line_len := get_line(label_line).length()
		var pos := get_pos_at_line_column(label_line, line_len)
		if pos.y < 0:
			continue
		var tw: float = float(entry.get("w", _SpriteHighlight.THUMB_MAX_EDGE))
		var th: float = float(entry.get("h", _SpriteHighlight.THUMB_MAX_EDGE))
		var x := float(pos.x) + _SpriteHighlight.THUMB_PAD
		var y := float(pos.y) - row_height + (row_height - th) * 0.5
		var frame := Rect2(x - 1.0, y - 1.0, tw + 2.0, th + 2.0)
		_features_overlay.draw_rect(frame, _SpriteHighlight.THUMB_FRAME)
		# Tiny checkerboard so transparent pixels read on dark/light themes.
		var cell := 3.0
		var yy := y
		while yy < y + th:
			var xx := x
			var row_i := int((yy - y) / cell)
			while xx < x + tw:
				var col_i := int((xx - x) / cell)
				var cw := mini(cell, x + tw - xx)
				var ch := mini(cell, y + th - yy)
				var chk: Color = _SpriteHighlight.THUMB_CHECK_A if ((row_i + col_i) & 1) == 0 \
					else _SpriteHighlight.THUMB_CHECK_B
				_features_overlay.draw_rect(Rect2(xx, yy, cw, ch), chk)
				xx += cell
			yy += cell
		_features_overlay.draw_texture_rect(tex, Rect2(x, y, tw, th), false)
		_sprite_thumb_hits.append({"label": label, "line": label_line, "rect": frame})


func _draw_vector_data_chips(first_visible: int, last_visible: int) -> void:
	if _vector_block_ranges.is_empty() or _features_overlay == null:
		return
	var row_height := float(get_line_height())
	var edge := _VectorHighlight.THUMB_EDGE
	for block in _vector_block_ranges:
		var label := str(block.get("label", ""))
		var label_line: int = int(block.get("label_line", -1))
		if label_line < first_visible or label_line > last_visible:
			continue
		var line_len := get_line(label_line).length()
		var pos := get_pos_at_line_column(label_line, line_len)
		if pos.y < 0:
			continue
		var x := float(pos.x) + _VectorHighlight.THUMB_PAD
		var y := float(pos.y) - row_height + (row_height - edge) * 0.5
		var rect := Rect2(x, y, edge, edge)
		_features_overlay.draw_rect(rect, _VectorHighlight.THUMB_FRAME)
		_features_overlay.draw_rect(rect.grow(-2.0), _VectorHighlight.THUMB_FILL)
		# Simple polyline glyph
		_features_overlay.draw_line(
			Vector2(rect.position.x + 3.0, rect.end.y - 3.0),
			Vector2(rect.position.x + edge * 0.45, rect.position.y + 3.0),
			_VectorHighlight.THUMB_LINE, 1.2
		)
		_features_overlay.draw_line(
			Vector2(rect.position.x + edge * 0.45, rect.position.y + 3.0),
			Vector2(rect.end.x - 3.0, rect.end.y - 4.0),
			_VectorHighlight.THUMB_LINE, 1.2
		)
		_vector_thumb_hits.append({"label": label, "line": label_line, "rect": rect})


func _vector_hit_at(local_pos: Vector2) -> Dictionary:
	for hit in _vector_thumb_hits:
		var r: Rect2 = hit.get("rect", Rect2())
		if r.has_point(local_pos):
			return hit
	return {}


func _sprite_hit_at(local_pos: Vector2) -> Dictionary:
	for hit in _sprite_thumb_hits:
		var r: Rect2 = hit.get("rect", Rect2())
		if r.has_point(local_pos):
			return hit
	for hit in _sprite_gutter_hits:
		var r2: Rect2 = hit.get("rect", Rect2())
		if r2.has_point(local_pos):
			return hit
	return {}


func _update_sprite_thumb_hover(local_pos: Vector2) -> void:
	var hit := _sprite_hit_at(local_pos)
	if hit.is_empty():
		_hide_sprite_peek()
		return
	var label := str(hit.get("label", ""))
	if label == _sprite_peek_label_name and is_instance_valid(_sprite_peek_popup) and _sprite_peek_popup.visible:
		return
	_show_sprite_peek(label, local_pos)


func _ensure_sprite_peek_popup() -> void:
	if is_instance_valid(_sprite_peek_popup):
		return
	_sprite_peek_popup = PopupPanel.new()
	_sprite_peek_popup.name = "SpriteDataPeek"
	var vb := VBoxContainer.new()
	vb.mouse_filter = Control.MOUSE_FILTER_IGNORE
	vb.add_theme_constant_override("separation", 4)
	_sprite_peek_popup.add_child(vb)
	_sprite_peek_tex_rect = TextureRect.new()
	_sprite_peek_tex_rect.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_sprite_peek_tex_rect.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	_sprite_peek_tex_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	_sprite_peek_tex_rect.custom_minimum_size = Vector2(_SpriteHighlight.PEEK_MAX_EDGE, _SpriteHighlight.PEEK_MAX_EDGE)
	vb.add_child(_sprite_peek_tex_rect)
	_sprite_peek_label = Label.new()
	_sprite_peek_label.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_sprite_peek_label.add_theme_font_size_override("font_size", 11)
	vb.add_child(_sprite_peek_label)
	add_child(_sprite_peek_popup)


func _show_sprite_peek(label: String, local_pos: Vector2) -> void:
	var entry: Dictionary = _sprite_thumb_cache.get(label, {})
	if entry.is_empty():
		_hide_sprite_peek()
		return
	_ensure_sprite_peek_popup()
	var w: int = int(entry.get("full_w", 0))
	var h: int = int(entry.get("full_h", 0))
	var pid: int = int(entry.get("palette_id", 0))
	var pixels: PackedInt32Array = entry.get("pixels", PackedInt32Array())
	if w > 0 and h > 0 and pixels.size() >= w * h:
		var img: Image = _SpriteSync.image_from_pixels(
			pixels, w, h, pid, int(entry.get("transparent", 0))
		)
		var edge := float(_SpriteHighlight.PEEK_MAX_EDGE)
		var scale := edge / float(maxi(w, h))
		var dw := maxi(1, int(ceil(float(w) * scale)))
		var dh := maxi(1, int(ceil(float(h) * scale)))
		if dw != w or dh != h:
			img.resize(dw, dh, Image.INTERPOLATE_NEAREST)
		_sprite_peek_tex_rect.texture = ImageTexture.create_from_image(img)
		_sprite_peek_tex_rect.custom_minimum_size = Vector2(dw, dh)
	else:
		_sprite_peek_tex_rect.texture = entry.get("tex") as Texture2D
	_sprite_peek_label.text = "%s  %d×%d  %s" % [
		label, w, h, _SpriteUx.palette_name(pid)
	]
	_sprite_peek_label_name = label
	var gp := get_global_transform_with_canvas() * local_pos
	_sprite_peek_popup.reset_size()
	_sprite_peek_popup.popup(Rect2i(
		Vector2i(int(gp.x + 12), int(gp.y + 12)),
		Vector2i(int(_SpriteHighlight.PEEK_MAX_EDGE) + 24, int(_SpriteHighlight.PEEK_MAX_EDGE) + 40)
	))
	if _features_overlay:
		_features_overlay.queue_redraw()


func _hide_sprite_peek() -> void:
	_sprite_peek_label_name = ""
	if is_instance_valid(_sprite_peek_popup) and _sprite_peek_popup.visible:
		_sprite_peek_popup.hide()
	if _features_overlay:
		_features_overlay.queue_redraw()


## Public: sprite blocks for Code Navigator (label, line, w, h, palette).
func get_sprite_data_blocks() -> Array:
	var out: Array = []
	var src := get_text()
	for block in _SpriteResolver.enumerate_blocks(src):
		var label_line: int = int(block.get("label_line", -1))
		var full := _SpriteResolver.resolve_at_line(src, label_line)
		if full.is_empty():
			continue
		out.append({
			"label": str(full.get("label", "")),
			"line": label_line,
			"w": int(full.get("w", 0)),
			"h": int(full.get("h", 0)),
			"palette_id": int(full.get("palette_id", 0)),
			"transparent": int(full.get("transparent", 0)),
		})
	return out


## Reset migrate-once flag when a new buffer is loaded.
func reset_sprite_data_ux_state() -> void:
	_sprite_open_migrated = false
	_sprite_fold_sig.clear()
	_sprite_pending_fold.clear()
	_vector_fold_sig.clear()
	_vector_pending_fold.clear()
	_hide_sprite_peek()


func _draw_string_literal_highlights(first_visible: int, last_visible: int) -> void:
	if _string_literal_ranges.is_empty() or _features_overlay == null:
		return
	var row_height := get_line_height()
	var tint := _OpenPathHighlight.string_literal_colors(self)
	for ref in _string_literal_ranges:
		var line_idx: int = int(ref.get("line", -1))
		if line_idx < first_visible or line_idx > last_visible:
			continue
		var start: int = int(ref.get("literal_start", 0))
		var end: int = int(ref.get("literal_end", 0))
		_draw_word_rect(line_idx, start, end, row_height, tint, tint)


func _draw_file_path_links(first_visible: int, last_visible: int) -> void:
	if _file_path_ranges.is_empty() or _features_overlay == null:
		return
	var row_height := get_line_height()
	for ref in _file_path_ranges:
		var line_idx: int = int(ref.get("line", -1))
		if line_idx < first_visible or line_idx > last_visible:
			continue
		var start: int = int(ref.get("literal_start", 0))
		var end: int = int(ref.get("literal_end", 0))
		var active := _caret_on_path_literal(ref)
		var hover := _ref_matches_hover(ref)
		var colors := _OpenPathHighlight.actionable_link_colors(self, active, hover)
		_draw_word_rect(line_idx, start, end, row_height, colors["bg"], colors["bg"])
		_draw_path_link_accent(line_idx, start, row_height, colors["accent"])
		_draw_path_underline(line_idx, start, end, row_height, colors["underline"])


func _draw_path_link_accent(line_idx: int, col_start: int, row_height: float, color: Color) -> void:
	var line_len := get_line(line_idx).length()
	var pos := get_pos_at_line_column(line_idx, mini(col_start + 1, line_len))
	if pos.y < 0:
		return
	var x := float(pos.x) - 1.0
	var y0 := float(pos.y) - row_height + 2.0
	var y1 := float(pos.y) - 1.0
	_features_overlay.draw_rect(Rect2(x, y0, 2.5, y1 - y0), color)


func _draw_path_underline(line_idx: int, col_start: int, col_end: int, row_height: float, color: Color) -> void:
	var line_len := get_line(line_idx).length()
	var pos_start := get_pos_at_line_column(line_idx, mini(col_start + 1, line_len))
	var pos_end := get_pos_at_line_column(line_idx, mini(col_end + 1, line_len))
	if pos_start.y < 0:
		return
	var y := float(pos_start.y) - 1.0
	var x0 := float(pos_start.x)
	var x1 := float(pos_end.x)
	_features_overlay.draw_line(Vector2(x0, y), Vector2(x1, y), color, 1.5)


func _caret_on_path_literal(ref: Dictionary) -> bool:
	var line_idx: int = int(ref.get("line", -1))
	if get_caret_line() != line_idx:
		return false
	var cc := get_caret_column()
	return cc >= int(ref.get("literal_start", 0)) and cc <= int(ref.get("literal_end", 0))


func _ref_matches_hover(ref: Dictionary) -> bool:
	return not _file_path_hover.is_empty() \
		and int(_file_path_hover.get("line", -2)) == int(ref.get("line", -1)) \
		and int(_file_path_hover.get("literal_start", -1)) == int(ref.get("literal_start", -1))


func _update_file_path_link_cursor(at: Vector2) -> void:
	if _arrow_dragging:
		return
	var lc := _line_column_at_pos(at)
	var hover: Dictionary = {}
	if lc.x >= 0:
		for ref in _file_path_ranges:
			if lc.x == int(ref.get("line", -1)):
				var c0: int = int(ref.get("literal_start", 0))
				var c1: int = int(ref.get("literal_end", 0))
				if lc.y >= c0 and lc.y <= c1:
					hover = ref
					break
	var changed := (hover.is_empty() != _file_path_hover.is_empty()) \
		or (not hover.is_empty() and (
			int(hover.get("line", -1)) != int(_file_path_hover.get("line", -1))
			or int(hover.get("literal_start", -1)) != int(_file_path_hover.get("literal_start", -1))
		))
	_file_path_hover = hover
	mouse_default_cursor_shape = Control.CURSOR_POINTING_HAND if not hover.is_empty() else Control.CURSOR_IBEAM
	# Native tooltip_text retriggers on every mouse move; Data Tips overlay handles hover.
	if changed and _features_overlay:
		_features_overlay.queue_redraw()


func _draw_sprite_data_block_highlights(first_visible: int, last_visible: int) -> void:
	_draw_labeled_data_block_highlights(_sprite_block_ranges, _sprite_active_label, _SpriteHighlight, first_visible, last_visible)


func _draw_vector_data_block_highlights(first_visible: int, last_visible: int) -> void:
	_draw_labeled_data_block_highlights(_vector_block_ranges, _vector_active_label, _VectorHighlight, first_visible, last_visible)


func _draw_labeled_data_block_highlights(block_ranges: Array, active_label: String, highlight: RefCounted, first_visible: int, last_visible: int) -> void:
	if block_ranges.is_empty() or _features_overlay == null:
		return
	var row_height := get_line_height()
	var from_x := get_total_gutter_width() if has_method("get_total_gutter_width") else 48.0
	var to_x := size.x
	var colors: Dictionary = highlight.overlay_colors(self)
	for block in block_ranges:
		var start: int = block.get("label_line", -1)
		var end: int = block.get("end_line", -1)
		if start < 0 or end < start:
			continue
		var is_active: bool = block.get("label", "") == active_label
		var col: Color = colors["active"] if is_active else colors["block"]
		for line_idx in range(maxi(start, first_visible), mini(end + 1, last_visible)):
			var pos := get_pos_at_line_column(line_idx, 0)
			if pos.y < 0:
				continue
			var y := float(pos.y) - row_height
			_features_overlay.draw_rect(Rect2(from_x, y, to_x - from_x, row_height), col)


func _draw_procedure_separators(first_visible: int, last_visible: int) -> void:
	if _proc_separator_regex == null:
		_ready_separators()
	
	var separator_color: Color = Color(0.35, 0.35, 0.4, 0.6)
	var line_width: float = 1.0
	
	for line_idx in range(first_visible, last_visible):
		var line_text: String = get_line(line_idx)
		if _proc_separator_regex.search(line_text):
			# Don't draw separator above the very first line
			if line_idx == 0:
				continue
			var row_height: float = get_line_height()
			# get_pos_at_line_column returns the BOTTOM of the line (caret
			# baseline); subtract row_height to get the TOP of the line,
			# which is where the separator goes.
			var sep_pos := get_pos_at_line_column(line_idx, 0)
			if sep_pos.y < 0:
				continue
			var y_offset: float = float(sep_pos.y) - row_height
			# Draw the separator line across the full width
			var from_x: float = get_total_gutter_width() if has_method("get_total_gutter_width") else 48.0
			var to_x: float = size.x
			_features_overlay.draw_line(Vector2(from_x, y_offset), Vector2(to_x, y_offset), separator_color, line_width)

func _draw_occurrence_highlights(first_visible: int, last_visible: int) -> void:
	if _highlight_word.is_empty():
		return
	
	var hw_lower := _highlight_word.to_lower()
	var hw_len := _highlight_word.length()
	var row_height := get_line_height()
	# Adaptive colours: use a visible tint on both light and dark backgrounds
	var bg_lum := 0.15
	if has_theme_color("background_color"):
		bg_lum = get_theme_color("background_color").get_luminance()
	var highlight_color: Color
	var border_color: Color
	if bg_lum > 0.5:
		# Light background — use a warm peach/amber tint
		highlight_color = Color(0.95, 0.75, 0.2, 0.3)
		border_color = Color(0.8, 0.55, 0.1, 0.7)
	else:
		# Dark background — use a brighter gold tint
		highlight_color = Color(1.0, 0.85, 0.3, 0.25)
		border_color = Color(1.0, 0.85, 0.3, 0.6)
	
	# Scope-awareness: if the word is a local variable/param, restrict to procedure scope
	var scope_start := first_visible
	var scope_end := last_visible
	var is_local := _semantic_locals.has(hw_lower) or _semantic_params.has(hw_lower)
	if is_local and _highlight_scope.x >= 0:
		scope_start = maxi(first_visible, _highlight_scope.x)
		scope_end = mini(last_visible, _highlight_scope.y + 1)
	
	for line_idx in range(scope_start, scope_end):
		var line_text := get_line(line_idx)
		if line_text.is_empty():
			continue
		var line_lower := line_text.to_lower()
		var search_from := 0
		while true:
			var found := line_lower.find(hw_lower, search_from)
			if found < 0:
				break
			var before_ok := (found == 0) or not _is_word_char(line_text[found - 1])
			var after_pos := found + hw_len
			var after_ok := (after_pos >= line_text.length()) or not _is_word_char(line_text[after_pos])
			if before_ok and after_ok:
				if not _is_caret_inside(line_idx, found, after_pos):
					_draw_word_rect(line_idx, found, after_pos, row_height,
									highlight_color, border_color)
			search_from = found + 1

func _is_caret_inside(line_idx: int, col_start: int, col_end: int) -> bool:
	if get_caret_line() != line_idx:
		return false
	var cc := get_caret_column()
	return cc >= col_start and cc <= col_end

func _draw_word_rect(line_idx: int, col_start: int, col_end: int,
					 row_height: float, bg_color: Color, border_color: Color) -> void:
	# Workaround: Godot's shaped_text_get_grapheme_bounds has an inclusive-end
	# boundary check (end >= pos) that causes get_pos_at_line_column(line, col)
	# to return the position of character col-1 for col >= 1.  Adding +1 fixes it.
	var line_len := get_line(line_idx).length()
	var pos_start := get_pos_at_line_column(line_idx, mini(col_start + 1, line_len))
	var pos_end := get_pos_at_line_column(line_idx, mini(col_end + 1, line_len))
	if pos_start.y < 0 and pos_end.y < 0:
		return
	var x0 := float(pos_start.x)
	var x1 := float(pos_end.x)
	# pos.y is the BOTTOM (baseline) of the line; subtract row_height to get top
	var y := float(pos_start.y) - row_height
	var rect := Rect2(x0, y, x1 - x0, row_height)
	_features_overlay.draw_rect(rect, bg_color)
	_features_overlay.draw_rect(rect, border_color, false, 1.5)

# =============================================================================
# RAINBOW BRACKETS — colour () [] at different nesting depths
# =============================================================================

## Rainbow colour palette for bracket nesting depths.
const RAINBOW_COLORS: Array[Color] = [
	Color(0.85, 0.65, 0.1),  # Dark gold
	Color(0.45, 0.3, 0.85),  # Deep purple
	Color(0.1, 0.65, 0.65),  # Teal
	Color(0.85, 0.3, 0.3),   # Crimson
	Color(0.2, 0.7, 0.2),    # Forest green
	Color(0.85, 0.45, 0.1),  # Burnt orange
]

## Rainbow colour palette for dark backgrounds.
const RAINBOW_COLORS_DARK: Array[Color] = [
	Color(1.0, 0.85, 0.3),   # Gold
	Color(0.7, 0.6, 1.0),    # Purple
	Color(0.3, 0.9, 0.9),    # Cyan
	Color(1.0, 0.5, 0.5),    # Red-pink
	Color(0.5, 1.0, 0.5),    # Green
	Color(1.0, 0.65, 0.3),   # Orange
]

func _draw_rainbow_brackets(first_visible: int, last_visible: int) -> void:
	# Pre-scan from start to first_visible to get the running nesting depth
	var depth := 0
	var in_string := false
	var in_comment := false
	for i in range(0, first_visible):
		var lt := get_line(i)
		in_string = false
		in_comment = false
		for ch in lt:
			if in_comment:
				break
			if ch == "\"":
				in_string = not in_string
				continue
			if ch == "'" and not in_string:
				break
			if in_string:
				continue
			if ch == "(" or ch == "[":
				depth += 1
			elif ch == ")" or ch == "]":
				depth = maxi(0, depth - 1)
	
	var row_height := get_line_height()
	var font := get_theme_font("font") if has_theme_font("font") else ThemeDB.fallback_font
	var font_size := get_theme_font_size("font_size") if has_theme_font_size("font_size") else 14
	
	# Choose palette based on background luminance
	var bg_color := get_theme_color("background_color") if has_theme_color("background_color") else Color(0.12, 0.12, 0.15)
	var palette := RAINBOW_COLORS if bg_color.get_luminance() > 0.5 else RAINBOW_COLORS_DARK
	
	for line_idx in range(first_visible, last_visible):
		var line_text := get_line(line_idx)
		in_string = false
		in_comment = false
		for col in range(line_text.length()):
			var ch := line_text[col]
			if in_comment:
				break
			if ch == "\"":
				in_string = not in_string
				continue
			if ch == "'" and not in_string:
				break
			if in_string:
				continue
			
			if ch == "(" or ch == "[":
				var color := palette[depth % palette.size()]
				_draw_bracket_overlay(line_idx, col, ch, row_height, font, font_size, color)
				depth += 1
			elif ch == ")" or ch == "]":
				depth = maxi(0, depth - 1)
				var color := palette[depth % palette.size()]
				_draw_bracket_overlay(line_idx, col, ch, row_height, font, font_size, color)

func _draw_bracket_overlay(line_idx: int, col: int, ch: String,
						   row_height: float, font: Font, font_size: int,
						   color: Color) -> void:
	# +1 workaround: see _draw_word_rect comment for details.
	var line_len := get_line(line_idx).length()
	var pos := get_pos_at_line_column(line_idx, mini(col + 1, line_len))
	var pos_next := get_pos_at_line_column(line_idx, mini(col + 2, line_len))
	if pos.y < 0:
		return
	var x := float(pos.x)
	var w := float(pos_next.x) - x
	if w < 2.0:
		w = font.get_char_size(ch.unicode_at(0), font_size).x  # fallback
	# pos.y is the baseline (bottom of line); top = pos.y - row_height
	var top := float(pos.y) - row_height
	# Draw a thick coloured underline at the bottom of the bracket character
	var underline_y := float(pos.y) - 2.0
	_features_overlay.draw_line(Vector2(x, underline_y), Vector2(x + w, underline_y),
							   color, 2.5)
	# Draw a subtle coloured background tint behind the bracket
	var tint := Color(color.r, color.g, color.b, 0.15)
	_features_overlay.draw_rect(Rect2(x, top, w, row_height), tint)

# =============================================================================
# SEMANTIC TOKEN COLOURING — underlines for locals, params, module vars, consts
# =============================================================================

## Semantic token colours:
const SEMANTIC_COLOR_PARAM := Color(0.9, 0.65, 0.4, 0.7)     # Warm orange underline
const SEMANTIC_COLOR_LOCAL := Color(0.55, 0.75, 1.0, 0.6)     # Soft blue underline
const SEMANTIC_COLOR_MODULE := Color(0.7, 0.55, 0.85, 0.6)    # Soft purple underline
const SEMANTIC_COLOR_CONST := Color(0.85, 0.55, 0.85, 0.7)    # Magenta-pink underline

## Parse the document to classify identifiers by semantic role.
func _parse_semantic_tokens() -> void:
	_semantic_params.clear()
	_semantic_locals.clear()
	_semantic_module_vars.clear()
	_semantic_consts.clear()
	
	var in_proc := false
	var lc := get_line_count()
	
	for i in range(lc):
		var line_text := get_line(i)
		var stripped := line_text.strip_edges()
		var sl := stripped.to_lower()
		
		# Track procedure boundaries
		if _is_procedure_start(stripped):
			in_proc = true
			# Parse parameters from the signature: Sub Name(ByVal x As Integer, y As String)
			var paren_start := stripped.find("(")
			var paren_end := stripped.rfind(")")
			if paren_start >= 0 and paren_end > paren_start:
				var params_str := stripped.substr(paren_start + 1, paren_end - paren_start - 1)
				for param in params_str.split(","):
					var pt := param.strip_edges().to_lower()
					# Strip ByVal/ByRef/Optional/ParamArray
					for prefix in ["byval ", "byref ", "optional ", "paramarray "]:
						if pt.begins_with(prefix):
							pt = pt.substr(prefix.length()).strip_edges()
					# Get the name (before As or end)
					var pname := pt.get_slice(" ", 0).strip_edges()
					if not pname.is_empty():
						_semantic_params[pname] = true
		elif _is_procedure_end(stripped):
			in_proc = false
		
		# Const declarations
		if sl.begins_with("const ") or sl.begins_with("public const ") or sl.begins_with("private const "):
			var const_re := RegEx.new()
			const_re.compile("(?i)(?:Public\\s+|Private\\s+)?Const\\s+(\\w+)")
			var cm := const_re.search(stripped)
			if cm:
				_semantic_consts[cm.get_string(1).to_lower()] = true
		
		# Dim / Static inside a procedure = local; outside = module-level
		if sl.begins_with("dim ") or sl.begins_with("static "):
			var dim_re := RegEx.new()
			dim_re.compile("(?i)(?:Dim|Static)\\s+(\\w+)")
			var dm := dim_re.search(stripped)
			if dm:
				var vname := dm.get_string(1).to_lower()
				if in_proc:
					_semantic_locals[vname] = i
				else:
					_semantic_module_vars[vname] = true
		elif sl.begins_with("public ") or sl.begins_with("private "):
			# Module-level Public/Private var (not Sub/Function/Const)
			if not (_is_procedure_start(stripped) or sl.contains(" const ")):
				var mod_re := RegEx.new()
				mod_re.compile("(?i)(?:Public|Private)\\s+(\\w+)")
				var mm := mod_re.search(stripped)
				if mm:
					var vname := mm.get_string(1).to_lower()
					if not in_proc:
						_semantic_module_vars[vname] = true

## Draw thin underlines beneath identifiers based on their semantic role.
func _draw_semantic_underlines(first_visible: int, last_visible: int) -> void:
	if _semantic_params.is_empty() and _semantic_locals.is_empty() and \
	   _semantic_module_vars.is_empty() and _semantic_consts.is_empty():
		return
	
	var row_height := get_line_height()
	
	for line_idx in range(first_visible, last_visible):
		var line_text := get_line(line_idx)
		if line_text.is_empty():
			continue
		
		# Skip comment lines
		var stripped := line_text.strip_edges()
		if stripped.begins_with("'") or stripped.to_lower().begins_with("rem "):
			continue
		
		# Scan for identifiers in this line
		var col := 0
		var in_string := false
		while col < line_text.length():
			var ch := line_text[col]
			if ch == "\"":
				in_string = not in_string
				col += 1
				continue
			if ch == "'" and not in_string:
				break  # rest is comment
			if in_string:
				col += 1
				continue
			
			if _is_word_char(ch):
				var word_start := col
				while col < line_text.length() and _is_word_char(line_text[col]):
					col += 1
				var word := line_text.substr(word_start, col - word_start)
				var wl := word.to_lower()
				
				# Determine semantic colour
				var sem_color := Color.TRANSPARENT
				if _semantic_consts.has(wl):
					sem_color = SEMANTIC_COLOR_CONST
				elif _semantic_params.has(wl):
					sem_color = SEMANTIC_COLOR_PARAM
				elif _semantic_locals.has(wl):
					sem_color = SEMANTIC_COLOR_LOCAL
				elif _semantic_module_vars.has(wl):
					sem_color = SEMANTIC_COLOR_MODULE
				
				if sem_color.a > 0:
					_draw_underline(line_idx, word_start, col, row_height, sem_color)
			else:
				col += 1

func _draw_underline(line_idx: int, col_start: int, col_end: int,
					 row_height: float, color: Color) -> void:
	# +1 workaround: see _draw_word_rect comment for details.
	var line_len := get_line(line_idx).length()
	var pos_start := get_pos_at_line_column(line_idx, mini(col_start + 1, line_len))
	var pos_end := get_pos_at_line_column(line_idx, mini(col_end + 1, line_len))
	if pos_start.y < 0 and pos_end.y < 0:
		return
	var x0 := float(pos_start.x)
	var x1 := float(pos_end.x)
	# pos.y is the baseline; draw underline just above it
	var y := float(pos_start.y) - 1.0
	_features_overlay.draw_line(Vector2(x0, y), Vector2(x1, y), color, 1.5)

# =============================================================================
# CHANGE TRACKING GUTTER — yellow (unsaved) / green (saved-since-open)
# =============================================================================

func _draw_change_tracking(first_visible: int, last_visible: int) -> void:
	if not _change_base_set:
		return
	
	var current_lines := get_text().split("\n")
	var row_height := get_line_height()
	# Draw the change bar in the leftmost custom gutter (change_tracking, index 0, width=4)
	var gutter_x := 1.0
	var gutter_w := 3.0
	
	for line_idx in range(first_visible, last_visible):
		var current_text := current_lines[line_idx] if line_idx < current_lines.size() else ""
		var base_text := _change_base_lines[line_idx] if line_idx < _change_base_lines.size() else ""
		var saved_text := _change_saved_lines[line_idx] if line_idx < _change_saved_lines.size() else ""
		
		var pos := get_pos_at_line_column(line_idx, 0)
		if pos.y < 0:
			continue
		var y := float(pos.y) - row_height
		
		if current_text != base_text:
			if current_text == saved_text and saved_text != base_text:
				# Green: changed and saved (different from original, matches last save)
				_features_overlay.draw_rect(Rect2(gutter_x, y + 2, gutter_w, row_height - 4),
						  Color(0.3, 0.8, 0.3, 0.9))
			else:
				# Yellow: unsaved change (different from both base and last save)
				_features_overlay.draw_rect(Rect2(gutter_x, y + 2, gutter_w, row_height - 4),
						  Color(0.9, 0.8, 0.2, 0.9))

# =============================================================================
# MINIMAP OCCURRENCE MARKERS — thin markers on right edge showing all matches
# =============================================================================

func _draw_minimap_markers() -> void:
	if _highlight_word.is_empty():
		return
	
	var hw_lower := _highlight_word.to_lower()
	var total_lines := get_line_count()
	if total_lines <= 0:
		return
	
	# Draw on the right edge of the editor
	var marker_x := size.x - 12.0
	var marker_w := 8.0
	var usable_height := size.y - 4.0  # Margin
	var marker_h := maxf(2.0, usable_height / float(total_lines))
	var marker_color := Color(1.0, 0.85, 0.3, 0.5)
	
	for line_idx in range(total_lines):
		var line_text := get_line(line_idx)
		if line_text.is_empty():
			continue
		var line_lower := line_text.to_lower()
		if line_lower.find(hw_lower) >= 0:
			# Check whole-word
			var found := line_lower.find(hw_lower)
			var before_ok := (found == 0) or not _is_word_char(line_text[found - 1])
			var after_pos := found + hw_lower.length()
			var after_ok := (after_pos >= line_text.length()) or not _is_word_char(line_text[after_pos])
			if before_ok and after_ok:
				var y := 2.0 + (float(line_idx) / float(total_lines)) * usable_height
				_features_overlay.draw_rect(Rect2(marker_x, y, marker_w, marker_h), marker_color)

# =============================================================================
# STICKY SCROLL — shows enclosing Sub/Function at top of editor
# =============================================================================

func _update_sticky_scroll(current_line: int) -> void:
	if not _sticky_scroll_panel or not _sticky_scroll_label:
		return
	
	var proc_range := _get_enclosing_procedure_range(current_line)
	if proc_range.x < 0:
		# Not inside a procedure — hide
		if _sticky_scroll_panel.visible:
			_sticky_scroll_panel.visible = false
			_sticky_scroll_proc = ""
		return
	
	# Only show sticky scroll when the procedure header has scrolled off-screen
	var first_vis := get_first_visible_line()
	if proc_range.x >= first_vis:
		# Header is still visible — no need for sticky
		if _sticky_scroll_panel.visible:
			_sticky_scroll_panel.visible = false
			_sticky_scroll_proc = ""
		return
	
	var proc_text := get_line(proc_range.x).strip_edges()
	if proc_text != _sticky_scroll_proc:
		_sticky_scroll_proc = proc_text
		_sticky_scroll_label.text = proc_text
		_sticky_scroll_label.tooltip_text = proc_text
	
	if not _sticky_scroll_panel.visible:
		_sticky_scroll_panel.visible = true
	
	# Position: at the top of the code area, past the gutter (clip to editor width)
	var gw := get_total_gutter_width() if has_method("get_total_gutter_width") else 48.0
	var panel_w := maxf(0.0, size.x - gw)
	_sticky_scroll_panel.position = Vector2(gw, 0)
	_sticky_scroll_panel.custom_minimum_size = Vector2(panel_w, 0)
	_sticky_scroll_panel.size = Vector2(panel_w, _sticky_scroll_panel.get_combined_minimum_size().y)

# =============================================================================
# CODE FOLDING — ensure VB6 blocks are properly foldable
# =============================================================================

## CodeEdit's built-in folding is indent-based, which works for properly
## indented VB6 code.  The fold_line() / unfold_line() / is_line_folded()
## API is available.  We just need to make sure indent-based folding is on
## (done in _setup_auto_indent) and optionally provide "Fold All" / "Unfold All".

## Fold all top-level Sub/Function/Property blocks.
func fold_all_procedures() -> void:
	for i in range(get_line_count()):
		if _is_procedure_start(get_line(i).strip_edges()):
			if can_fold_line(i):
				fold_line(i)

## Unfold all lines.
func unfold_all() -> void:
	for i in range(get_line_count()):
		if is_line_folded(i):
			unfold_line(i)

## Create the arrow overlay Control (draws ON TOP of CodeEdit gutters/text).
func _ensure_arrow_overlay() -> void:
	if _arrow_overlay != null:
		return
	_arrow_overlay = Control.new()
	_arrow_overlay.name = "ArrowOverlay"
	_arrow_overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_arrow_overlay.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(_arrow_overlay)
	_arrow_overlay.draw.connect(_on_arrow_overlay_draw)

## Called when the overlay needs to repaint — draws arrows on top of everything.
func _on_arrow_overlay_draw() -> void:
	# get_pos_at_line_column() returns the BOTTOM of the line (caret baseline),
	# so we subtract row_height to obtain the TOP of the line for drawing.
	var rh: float = get_line_height()
	
	# ── Dragging: ghost at original + solid at drag target ──
	if _arrow_dragging and _arrow_drag_line >= 0:
		# Ghost arrow at the original executing line (dimmed)
		if _executing_line >= 0 and _executing_line < get_line_count():
			var opos := get_pos_at_line_column(_executing_line, 0)
			var oy := float(opos.y) - rh
			if opos.y >= 0 and oy < size.y:
				_draw_yellow_arrow_on(oy, rh, Color(1.0, 0.85, 0.0, 0.3))
		# Full-opacity arrow + highlight at drag destination
		if _arrow_drag_line != _executing_line:
			var dpos := get_pos_at_line_column(_arrow_drag_line, 0)
			var dy := float(dpos.y) - rh
			if dpos.y >= 0 and dy < size.y:
				var gw: float = get_total_gutter_width() if has_method("get_total_gutter_width") else 48.0
				_arrow_overlay.draw_rect(Rect2(gw, dy, size.x - gw, rh),
					Color(1.0, 1.0, 0.0, 0.22))
				_draw_yellow_arrow_on(dy, rh, Color(1.0, 0.85, 0.0, 1.0))
	
	# ── Not dragging: solid arrow at executing line ──
	elif _is_debug_paused and _executing_line >= 0 and _executing_line < get_line_count():
		var epos := get_pos_at_line_column(_executing_line, 0)
		var ey := float(epos.y) - rh
		if epos.y >= 0 and ey < size.y:
			_draw_yellow_arrow_on(ey, rh, Color(1.0, 0.85, 0.0, 1.0))

## Draw a VB6-style yellow right-pointing arrow on the overlay.
func _draw_yellow_arrow_on(y_pos: float, row_height: float, color: Color) -> void:
	var arrow_size: float = mini(row_height - 2, 16)
	var x_start: float = 4.0
	var y_center: float = y_pos + row_height * 0.5
	
	# Arrow body (rectangle)
	var body_width: float = arrow_size * 0.6
	var body_height: float = arrow_size * 0.5
	_arrow_overlay.draw_rect(Rect2(x_start, y_center - body_height * 0.5, body_width, body_height), color)
	
	# Arrow head (triangle pointing right)
	var head_x: float = x_start + body_width
	var head_half_h: float = arrow_size * 0.55
	var head_tip_x: float = head_x + arrow_size * 0.5
	var points := PackedVector2Array([
		Vector2(head_x, y_center - head_half_h),
		Vector2(head_tip_x, y_center),
		Vector2(head_x, y_center + head_half_h)
	])
	_arrow_overlay.draw_colored_polygon(points, color)
	
	# Dark outline for visibility
	var outline_color := Color(0.3, 0.25, 0.0, color.a)
	_arrow_overlay.draw_polyline(PackedVector2Array([
		Vector2(x_start, y_center - body_height * 0.5),
		Vector2(head_x, y_center - body_height * 0.5),
		Vector2(head_x, y_center - head_half_h),
		Vector2(head_tip_x, y_center),
		Vector2(head_x, y_center + head_half_h),
		Vector2(head_x, y_center + body_height * 0.5),
		Vector2(x_start, y_center + body_height * 0.5),
		Vector2(x_start, y_center - body_height * 0.5),
	]), outline_color, 1.0)

# =============================================================================
# SET NEXT STATEMENT — VB6-style yellow arrow helpers
# =============================================================================

## Convert a Y pixel position to a line index (0-based).
func _get_line_at_y(y: float) -> int:
	# Use Godot's built-in coordinate mapping which accounts for
	# StyleBox content margin and sub-line scroll offset.
	var lc := get_line_column_at_pos(Vector2i(0, int(y)), true)
	return clampi(lc.y, 0, get_line_count() - 1)

## Set the executing line indicator (0-based line index). Call with -1 to clear.
func set_executing_line(line: int) -> void:
	if line >= get_line_count():
		line = -1
	_executing_line = line
	if line >= 0:
		_ensure_arrow_overlay()
		if _arrow_overlay:
			_arrow_overlay.visible = true
	queue_redraw()
	if _arrow_overlay:
		_arrow_overlay.queue_redraw()

## Clear the executing line indicator and hide the arrow overlay.
func clear_executing_line() -> void:
	_executing_line = -1
	_is_debug_paused = false
	_arrow_dragging = false
	_arrow_drag_line = -1
	queue_redraw()
	if _arrow_overlay:
		_arrow_overlay.visible = false
		_arrow_overlay.queue_redraw()

## Set the debug paused state (enables/disables arrow dragging).
func set_debug_paused(paused: bool) -> void:
	_is_debug_paused = paused
	if not paused:
		clear_executing_line()

## Reset the yellow arrow back to the actual executing line (e.g. after a
## failed Set Next Statement attempt).  Called from the plugin when the VM
## reports that the target line was not found in the current bytecode chunk.
func reset_arrow_to_executing_line() -> void:
	if _executing_line >= 0:
		queue_redraw()
		if _arrow_overlay:
			_arrow_overlay.queue_redraw()

# =============================================================================
# PROCEDURE BOUNDARY DETECTION (for Set Next Statement guard)
# =============================================================================

## Returns true if `text` (stripped) is a Sub or Function declaration line.
func _is_procedure_start(text: String) -> bool:
	var lower := text.to_lower()
	# Strip optional Public/Private/Friend prefix
	for prefix in ["public ", "private ", "friend "]:
		if lower.begins_with(prefix):
			lower = lower.substr(prefix.length()).strip_edges()
			break
	# Strip optional Static prefix
	if lower.begins_with("static "):
		lower = lower.substr(7).strip_edges()
	return lower.begins_with("sub ") or lower.begins_with("function ")

## Returns true if `text` (stripped) is an End Sub or End Function line.
func _is_procedure_end(text: String) -> bool:
	var lower := text.to_lower().strip_edges()
	return lower == "end sub" or lower == "end function"

## Returns the 0-based line range [start, end] of the Sub/Function enclosing
## the given 0-based line, or Vector2i(-1, -1) if the line is outside any procedure.
func _get_enclosing_procedure_range(line_0based: int) -> Vector2i:
	var lc := get_line_count()
	if line_0based < 0 or line_0based >= lc:
		return Vector2i(-1, -1)
	# Scan backward to find the nearest Sub/Function declaration
	var proc_start := -1
	for i in range(line_0based, -1, -1):
		var stripped := get_line(i).strip_edges()
		if _is_procedure_start(stripped):
			proc_start = i
			break
		# If we hit End Sub/End Function before a start, we're between procedures
		if _is_procedure_end(stripped) and i < line_0based:
			return Vector2i(-1, -1)
	if proc_start < 0:
		return Vector2i(-1, -1)
	# Scan forward from proc_start to find the matching End Sub/End Function
	for i in range(proc_start + 1, lc):
		var stripped := get_line(i).strip_edges()
		if _is_procedure_end(stripped):
			return Vector2i(proc_start, i)
		# Another Sub/Function start means the first one wasn't closed properly
		if _is_procedure_start(stripped):
			return Vector2i(proc_start, i - 1)
	# Reached end of file without End Sub/Function
	return Vector2i(proc_start, lc - 1)

# =============================================================================
# BREAKPOINTS
# =============================================================================

## Breakpoint conditions: line_number → condition expression (empty = unconditional)
var _breakpoint_conditions: Dictionary = {}
## Conditional breakpoint dialog
var _bp_condition_dialog: AcceptDialog = null
var _bp_condition_input: LineEdit = null
var _bp_condition_line: int = -1

signal breakpoint_condition_set(line: int, condition: String)

func _on_breakpoint_toggled(line: int) -> void:
	# Godot emits this with the old line number when a longer file is replaced
	# by a shorter one. Touching that line raises TextEdit's out-of-bounds error.
	if line < 0 or line >= get_line_count():
		return
	if not is_line_breakpointed(line):
		_breakpoint_conditions.erase(line)

func toggle_breakpoint(line: int) -> void:
	set_line_as_breakpoint(line, not is_line_breakpointed(line))

func set_conditional_breakpoint(line: int) -> void:
	## Opens a dialog to set/edit a condition for a breakpoint on this line.
	## If no breakpoint exists, creates one first.
	if not is_line_breakpointed(line):
		set_line_as_breakpoint(line, true)
	
	if not _bp_condition_dialog:
		_bp_condition_dialog = AcceptDialog.new()
		_bp_condition_dialog.title = "Breakpoint Condition"
		_bp_condition_dialog.min_size = Vector2i(400, 120)
		var vb = VBoxContainer.new()
		var lbl = Label.new()
		lbl.text = "Break when this expression is True:"
		vb.add_child(lbl)
		_bp_condition_input = LineEdit.new()
		_bp_condition_input.placeholder_text = "e.g. counter > 10"
		vb.add_child(_bp_condition_input)
		_bp_condition_dialog.add_child(vb)
		_bp_condition_dialog.confirmed.connect(_on_bp_condition_confirmed)
		add_child(_bp_condition_dialog)
	
	_bp_condition_line = line
	_bp_condition_input.text = _breakpoint_conditions.get(line, "")
	_bp_condition_dialog.popup_centered()
	_bp_condition_input.grab_focus()

func _on_bp_condition_confirmed() -> void:
	if _bp_condition_line >= 0:
		var condition = _bp_condition_input.text.strip_edges()
		if condition.is_empty():
			_breakpoint_conditions.erase(_bp_condition_line)
		else:
			_breakpoint_conditions[_bp_condition_line] = condition
		breakpoint_condition_set.emit(_bp_condition_line, condition)

func get_breakpoint_condition(line: int) -> String:
	return _breakpoint_conditions.get(line, "")

func get_all_breakpoints() -> Dictionary:
	## Returns {line: condition} for all breakpoints. Unconditional = "".
	var result: Dictionary = {}
	for line in get_line_count():
		if is_line_breakpointed(line):
			result[line] = _breakpoint_conditions.get(line, "")
	return result

# =============================================================================
# TRACEPOINTS (LOG POINTS) — breakpoints that log a message instead of pausing
# =============================================================================

func set_tracepoint(line: int) -> void:
	## Opens a dialog to set/edit a tracepoint log message for this line.
	## If no breakpoint exists, creates one first.
	if not is_line_breakpointed(line):
		set_line_as_breakpoint(line, true)
	
	if not _tp_dialog:
		_tp_dialog = AcceptDialog.new()
		_tp_dialog.title = "Tracepoint — Log Message"
		_tp_dialog.min_size = Vector2i(450, 140)
		var vb = VBoxContainer.new()
		var lbl = Label.new()
		lbl.text = "Log message (use {variable} to interpolate values):"
		vb.add_child(lbl)
		_tp_input = LineEdit.new()
		_tp_input.placeholder_text = 'e.g. i = {i}, total = {total}'
		vb.add_child(_tp_input)
		var hint = Label.new()
		hint.text = "Leave empty to remove tracepoint (keeps breakpoint)."
		hint.add_theme_font_size_override("font_size", 11)
		hint.add_theme_color_override("font_color", Color(0.6, 0.6, 0.6))
		vb.add_child(hint)
		_tp_dialog.add_child(vb)
		_tp_dialog.confirmed.connect(_on_tp_confirmed)
		add_child(_tp_dialog)
	
	_tp_line = line
	_tp_input.text = _tracepoints.get(line, "")
	_tp_dialog.popup_centered()
	_tp_input.grab_focus()

func _on_tp_confirmed() -> void:
	if _tp_line >= 0:
		var msg = _tp_input.text.strip_edges()
		if msg.is_empty():
			_tracepoints.erase(_tp_line)
		else:
			_tracepoints[_tp_line] = msg
		tracepoint_set.emit(_tp_line, msg)

func is_tracepoint(line: int) -> bool:
	return _tracepoints.has(line)

func get_tracepoint_message(line: int) -> String:
	return _tracepoints.get(line, "")

func get_all_tracepoints() -> Dictionary:
	## Returns {line: log_message} for all tracepoints.
	return _tracepoints.duplicate()

# =============================================================================
# PINNED INLINE VALUES — show live variable values next to source lines
# =============================================================================

func _pin_variable_at_caret() -> void:
	## Pin the variable under/near the caret on the current line.
	## Extracts the word at the caret position and pins it.
	var line := get_caret_line()
	var col := get_caret_column()
	var line_text := get_line(line)
	if line_text.is_empty():
		return
	# Extract word at caret
	var start := col
	var end_pos := col
	while start > 0 and _is_ident_char(line_text[start - 1]):
		start -= 1
	while end_pos < line_text.length() and _is_ident_char(line_text[end_pos]):
		end_pos += 1
	var word := line_text.substr(start, end_pos - start).strip_edges()
	if word.is_empty():
		return
	_toggle_pin(line, word)

func _toggle_pin(line: int, variable: String) -> void:
	## Toggle a pinned inline value on/off for a line.
	if _pinned_values.has(line) and _pinned_values[line] == variable:
		_pinned_values.erase(line)
	else:
		_pinned_values[line] = variable
	_ensure_pin_overlay()
	if _pin_overlay:
		_pin_overlay.queue_redraw()
	pin_inline_value_requested.emit(line, variable)

func update_pinned_values(variables: Dictionary) -> void:
	## Called by the plugin when debug variables arrive.
	## variables is {name: value_string}.
	_pinned_data = variables
	if _pin_overlay:
		_pin_overlay.queue_redraw()

func get_pinned_variables() -> Dictionary:
	return _pinned_values.duplicate()

func clear_all_pins() -> void:
	_pinned_values.clear()
	if _pin_overlay:
		_pin_overlay.queue_redraw()

func _ensure_pin_overlay() -> void:
	if _pin_overlay and is_instance_valid(_pin_overlay):
		return
	_pin_overlay = Control.new()
	_pin_overlay.name = "PinOverlay"
	_pin_overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_pin_overlay.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	_pin_overlay.draw.connect(_draw_pinned_values)
	add_child(_pin_overlay)

func _draw_pinned_values() -> void:
	## Draw pinned variable values to the right of their source lines.
	if _pinned_values.is_empty() or not _pin_overlay:
		return
	var font := get_theme_font("font") if has_theme_font("font") else ThemeDB.fallback_font
	var font_size := get_theme_font_size("font_size") if has_theme_font_size("font_size") else 14
	var line_height := get_line_height()
	var scroll_v := get_v_scroll_bar().value if get_v_scroll_bar() else 0.0
	var first_visible := get_first_visible_line()
	var last_visible := first_visible + int(size.y / line_height) + 2

	var bg_color := Color(0.15, 0.15, 0.35, 0.85)   # Dark blue background
	var text_color := Color(0.7, 0.9, 1.0)            # Light cyan text
	var pin_color := Color(1.0, 0.85, 0.3)            # Gold pin icon
	var padding := 8.0

	for line_num in _pinned_values:
		if line_num < first_visible or line_num > last_visible:
			continue
		var var_name: String = _pinned_values[line_num]
		var value_str := "?"
		if var_name in _pinned_data:
			value_str = str(_pinned_data[var_name])
		elif var_name.to_lower() in _pinned_data:
			value_str = str(_pinned_data[var_name.to_lower()])
		var display := "📌 " + var_name + " = " + value_str

		# Position: to the right of the line text
		var line_text := get_line(line_num)
		var text_width := font.get_string_size(line_text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x
		var x_offset := _get_gutter_total_width() + text_width + 30.0
		var y_pos: float = float(line_num - first_visible) * line_height
		# Fallback y calculation is always used (CodeEdit doesn't have get_line_y_offset)

		var display_size := font.get_string_size(display, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size)
		var rect := Rect2(x_offset - padding, y_pos + 1, display_size.x + padding * 2, line_height - 2)

		# Draw background pill
		_pin_overlay.draw_rect(rect, bg_color, true)
		_pin_overlay.draw_rect(rect, pin_color * Color(1, 1, 1, 0.4), false, 1.0)
		# Draw text
		_pin_overlay.draw_string(font, Vector2(x_offset, y_pos + line_height * 0.75), display, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, text_color)

## Utility: get total gutter width (accounts for all gutters).
func _get_gutter_total_width() -> float:
	var total := 0.0
	for i in get_gutter_count():
		total += get_gutter_width(i)
	return total

# =============================================================================
# BOOKMARKS — VB6-style code bookmarks
# =============================================================================

func toggle_bookmark(line: int) -> void:
	## Toggle a bookmark on the given line (0-based).
	if line < 0 or line >= get_line_count():
		return
	if _bookmarks.has(line):
		_bookmarks.erase(line)
		bookmark_toggled.emit(line, false)
	else:
		_bookmarks[line] = true
		bookmark_toggled.emit(line, true)
	_ensure_bookmark_overlay()
	if _bookmark_overlay:
		_bookmark_overlay.queue_redraw()

func goto_next_bookmark() -> void:
	## Navigate to the next bookmark after the caret line.
	if _bookmarks.is_empty():
		return
	var sorted_lines := _bookmarks.keys()
	sorted_lines.sort()
	var current := get_caret_line()
	for bm_line in sorted_lines:
		if bm_line > current:
			set_caret_line(bm_line)
			center_viewport_to_caret()
			return
	# Wrap around to first bookmark
	set_caret_line(sorted_lines[0])
	center_viewport_to_caret()

func goto_prev_bookmark() -> void:
	## Navigate to the previous bookmark before the caret line.
	if _bookmarks.is_empty():
		return
	var sorted_lines := _bookmarks.keys()
	sorted_lines.sort()
	var current := get_caret_line()
	for i in range(sorted_lines.size() - 1, -1, -1):
		if sorted_lines[i] < current:
			set_caret_line(sorted_lines[i])
			center_viewport_to_caret()
			return
	# Wrap around to last bookmark
	set_caret_line(sorted_lines[-1])
	center_viewport_to_caret()

func clear_all_bookmarks() -> void:
	## Clear all bookmarks.
	_bookmarks.clear()
	if _bookmark_overlay:
		_bookmark_overlay.queue_redraw()

func get_bookmarks() -> Dictionary:
	## Return the bookmarks dictionary (line → true).
	return _bookmarks.duplicate()

func set_bookmarks(bookmarks: Dictionary) -> void:
	## Restore bookmarks from a saved dictionary.
	_bookmarks = bookmarks
	_ensure_bookmark_overlay()
	if _bookmark_overlay:
		_bookmark_overlay.queue_redraw()

func _ensure_bookmark_overlay() -> void:
	if _bookmark_overlay and is_instance_valid(_bookmark_overlay):
		return
	_bookmark_overlay = Control.new()
	_bookmark_overlay.name = "BookmarkOverlay"
	_bookmark_overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_bookmark_overlay.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	_bookmark_overlay.draw.connect(_draw_bookmarks)
	add_child(_bookmark_overlay)

func _draw_bookmarks() -> void:
	## Draw bookmark icons (blue rectangles) in the gutter area.
	if _bookmarks.is_empty() or not _bookmark_overlay:
		return
	var line_height := get_line_height()
	var first_visible := get_first_visible_line()
	var last_visible := first_visible + int(size.y / line_height) + 2
	# Draw in the gutter area (left-most 6 pixels)
	var bm_color := Color(0.2, 0.5, 1.0, 0.8)  # Blue bookmark
	var bm_outline := Color(0.4, 0.7, 1.0, 0.6)
	var icon_x := 2.0
	var icon_w := 10.0
	for line_num in _bookmarks:
		if line_num < first_visible or line_num > last_visible:
			continue
		var y_pos := float(line_num - first_visible) * line_height
		if y_pos < 0.0 or y_pos > size.y:
			continue
		var icon_h := line_height - 4.0
		var rect := Rect2(icon_x, y_pos + 2, icon_w, icon_h)
		# Draw a filled rectangle with a flag shape
		_bookmark_overlay.draw_rect(rect, bm_color, true)
		_bookmark_overlay.draw_rect(rect, bm_outline, false, 1.0)
		# Small triangle notch on the right side for flag effect
		var tri_points := PackedVector2Array([
			Vector2(icon_x + icon_w, y_pos + 2 + icon_h * 0.3),
			Vector2(icon_x + icon_w + 4, y_pos + 2 + icon_h * 0.5),
			Vector2(icon_x + icon_w, y_pos + 2 + icon_h * 0.7),
		])
		_bookmark_overlay.draw_colored_polygon(tri_points, bm_color)

func save_bookmarks(file_path: String) -> void:
	## Save bookmarks to a sidecar file (.vg.bookmarks).
	var bm_path := file_path + ".bookmarks"
	if _bookmarks.is_empty():
		if FileAccess.file_exists(bm_path):
			DirAccess.remove_absolute(bm_path)
		return
	var lines: PackedInt32Array = PackedInt32Array()
	for line_num in _bookmarks:
		lines.append(line_num)
	var config := ConfigFile.new()
	config.set_value("bookmarks", "lines", lines)
	config.save(bm_path)

func load_bookmarks(file_path: String) -> void:
	## Load bookmarks from a sidecar file (.vg.bookmarks).
	var bm_path := file_path + ".bookmarks"
	_bookmarks.clear()
	var config := ConfigFile.new()
	if config.load(bm_path) == OK:
		var lines = config.get_value("bookmarks", "lines", PackedInt32Array())
		for line_num in lines:
			if line_num >= 0 and line_num < get_line_count():
				_bookmarks[line_num] = true
	_ensure_bookmark_overlay()
	if _bookmark_overlay:
		_bookmark_overlay.queue_redraw()

# =============================================================================
# FEATURE #4: CTRL+CLICK GO TO DEFINITION
# =============================================================================

## Called when user hovers over a word with Ctrl held — validate it as a symbol.
func _on_symbol_validate(symbol: String) -> void:
	# Godot's lookup word splits on "_" and digits (B256_DrawMenuHub → B256).
	# Resolve the full identifier under the mouse before searching.
	var lc := _line_column_at_pos(get_local_mouse_position())
	var resolved := _goto_symbol_at(lc.x, lc.y)
	if not resolved.is_empty():
		symbol = resolved
	# Accept any word that matches a known Sub/Function, variable, enum, UDT,
	# control name, or label in the current code.
	var sym_lower := symbol.to_lower()
	# Check procedures (Sub/Function declarations)
	var proc_re := RegEx.new()
	proc_re.compile("(?i)^\\s*(?:Public\\s+|Private\\s+|Static\\s+|Friend\\s+)?(?:Sub|Function|Property)\\s+" + symbol + "\\b")
	for i in range(get_line_count()):
		if proc_re.search(get_line(i)):
			set_symbol_lookup_word_as_valid(true)
			return
	# Check Dim / Public / Private / Const variable declarations
	if sym_lower in _semantic_locals or sym_lower in _semantic_module_vars or sym_lower in _semantic_consts or sym_lower in _semantic_params:
		set_symbol_lookup_word_as_valid(true)
		return
	# Check Enum / Type names
	if sym_lower in _known_enums or sym_lower in _known_udts:
		set_symbol_lookup_word_as_valid(true)
		return
	# Check control names
	for ctrl_name in _known_controls:
		if ctrl_name.to_lower() == sym_lower:
			set_symbol_lookup_word_as_valid(true)
			return
	# Check labels (e.g. "ErrorHandler:")
	var label_re := RegEx.new()
	label_re.compile("(?i)^\\s*" + symbol + "\\s*:")
	for i in range(get_line_count()):
		if label_re.search(get_line(i)):
			set_symbol_lookup_word_as_valid(true)
			return
	# Imported module public symbols — use the hovered word, not the caret.
	_ensure_imports_scanned()
	var imported := VGGoToDefinition.find_in_imports(symbol, _imported_modules)
	if imported.found:
		set_symbol_lookup_word_as_valid(true)
		return
	set_symbol_lookup_word_as_valid(false)

## Called when user Ctrl+Clicks on a validated symbol — navigate to its definition.
func _on_symbol_lookup(symbol: String, line: int, column: int) -> void:
	var resolved := _goto_symbol_at(line, column)
	if not resolved.is_empty():
		_go_to_definition(resolved)
		return
	var ctx := _get_symbol_context_at_line_col(line, column)
	if not str(ctx.get("symbol", "")).is_empty():
		_go_to_definition(str(ctx["symbol"]), str(ctx.get("module_prefix", "")))
	else:
		_go_to_definition(symbol)

## Navigate to the definition of a symbol (Sub/Function, variable, enum, label).
func _go_to_definition(symbol: String, module_prefix: String = "") -> void:
	var sym_lower := symbol.to_lower()
	# 1) Check procedures (Sub/Function/Property declarations) in current file
	var proc_re := RegEx.new()
	proc_re.compile("(?i)^\\s*(?:Public\\s+|Private\\s+|Static\\s+|Friend\\s+)?(?:Sub|Function|Property)\\s+" + symbol + "\\b")
	for i in range(get_line_count()):
		if proc_re.search(get_line(i)):
			set_caret_line(i)
			set_caret_column(get_line(i).to_lower().find(sym_lower))
			center_viewport_to_caret()
			go_to_definition_requested.emit(symbol, i, "")
			return
	# 2) Check variable declarations (Dim, Public, Private, Const)
	var var_re := RegEx.new()
	var_re.compile("(?i)^\\s*(?:Dim|Public|Private|Static|Const|ReDim)\\s+.*\\b" + symbol + "\\b")
	for i in range(get_line_count()):
		if var_re.search(get_line(i)):
			set_caret_line(i)
			set_caret_column(get_line(i).to_lower().find(sym_lower))
			center_viewport_to_caret()
			go_to_definition_requested.emit(symbol, i, "")
			return
	# 3) Check Enum / Type blocks
	var block_re := RegEx.new()
	block_re.compile("(?i)^\\s*(?:Public\\s+|Private\\s+)?(?:Enum|Type)\\s+" + symbol + "\\b")
	for i in range(get_line_count()):
		if block_re.search(get_line(i)):
			set_caret_line(i)
			set_caret_column(get_line(i).to_lower().find(sym_lower))
			center_viewport_to_caret()
			go_to_definition_requested.emit(symbol, i, "")
			return
	# 4) Check labels (ErrorHandler:)
	var label_re := RegEx.new()
	label_re.compile("(?i)^\\s*" + symbol + "\\s*:")
	for i in range(get_line_count()):
		if label_re.search(get_line(i)):
			set_caret_line(i)
			set_caret_column(0)
			center_viewport_to_caret()
			go_to_definition_requested.emit(symbol, i, "")
			return
	# 5) Imported module symbols (Module.Member or flat Import namespace)
	var vg_path := _active_vg_path()
	var imports: Array = VGGoToDefinition.parse_imports(get_text(), vg_path)
	var imported := VGGoToDefinition.find_in_imports(symbol, imports, module_prefix)
	if imported.found and not imported.file_path.is_empty():
		var target_line := imported.line - 1
		if not _current_vg_path.is_empty() and imported.file_path == _current_vg_path:
			set_caret_line(target_line)
			set_caret_column(0)
			center_viewport_to_caret()
			go_to_definition_requested.emit(symbol, target_line, "")
		else:
			_reveal_imported_definition(symbol, target_line, imported.file_path)
		return
	# 6) Workspace fallback
	var found := VGGoToDefinition.find_definition(symbol, _current_vg_path)
	if found.found and not found.file_path.is_empty():
		var target_line := found.line - 1
		if not _current_vg_path.is_empty() and found.file_path == _current_vg_path:
			set_caret_line(target_line)
			set_caret_column(0)
			center_viewport_to_caret()
			go_to_definition_requested.emit(symbol, target_line, "")
		else:
			_reveal_imported_definition(symbol, target_line, found.file_path)
		return
	push_warning("Go To Definition: could not find '%s' in this file or its Import modules (%s)" % [symbol, _active_vg_path()])

## Go To Definition for the highlighted word, the right-click position, or the caret.
func _go_to_definition_at_caret() -> void:
	var line := get_caret_line()
	var column := get_caret_column()
	if _context_click_line >= 0 and _context_click_line < get_line_count():
		line = _context_click_line
		column = _context_click_col
	_context_click_line = -1
	var sym := ""
	if line >= 0 and line < get_line_count():
		sym = _goto_symbol_at(line, column)
		if sym.is_empty():
			sym = _call_target_on_line(get_line(line))
	if sym.is_empty() and has_selection():
		var selected := get_selected_text().strip_edges()
		if _is_identifier(selected):
			sym = selected
	if sym.is_empty():
		var ctx := _get_symbol_context_at_line_col(line, column)
		sym = str(ctx.get("symbol", ""))
	if sym.is_empty():
		return
	_go_to_definition(sym, "")


## Godot 4.6 get_line_column_at_pos returns x = column, y = line.
## This returns Vector2i(line, column). (-1, -1) when the position is outside the text.
func _line_column_at_pos(pos: Vector2) -> Vector2i:
	var lc := get_line_column_at_pos(pos)
	if lc.x < 0 and lc.y < 0:
		return Vector2i(-1, -1)
	return Vector2i(lc.y, lc.x)


## Identifier under a click, including `Call ProcName` when the click is on Call or the name.
func _goto_symbol_at(line: int, column: int) -> String:
	if line < 0 or line >= get_line_count():
		return ""
	var line_text := get_line(line)
	var call_re := RegEx.new()
	call_re.compile("(?i)\\bCall\\s+([A-Za-z_][A-Za-z0-9_]*)")
	var cm := call_re.search(line_text)
	if cm and column >= cm.get_start() and column <= cm.get_end(1):
		return cm.get_string(1)
	return _identifier_at(line_text, column)


## Open a definition that lives in another .vg file. The code editor cannot switch files itself.
func _reveal_imported_definition(symbol: String, line: int, file_path: String) -> void:
	var node: Node = get_parent()
	while node:
		if node.has_method("open_definition"):
			node.call("open_definition", file_path, line)
			return
		node = node.get_parent()
	go_to_definition_requested.emit(symbol, line, file_path)


func _identifier_at(line_text: String, column: int) -> String:
	if line_text.is_empty():
		return ""
	var col := clampi(column, 0, line_text.length())
	var start := col
	var end_pos := col
	while start > 0 and _is_word_char(line_text[start - 1]):
		start -= 1
	while end_pos < line_text.length() and _is_word_char(line_text[end_pos]):
		end_pos += 1
	if start == end_pos and start > 0:
		end_pos = start
		while start > 0 and _is_word_char(line_text[start - 1]):
			start -= 1
	if start >= end_pos:
		return ""
	return line_text.substr(start, end_pos - start)


func _call_target_on_line(line_text: String) -> String:
	var call_re := RegEx.new()
	call_re.compile("(?i)\\bCall\\s+([A-Za-z_][A-Za-z0-9_]*)")
	var m := call_re.search(line_text)
	if m:
		return m.get_string(1)
	return ""


func _active_vg_path() -> String:
	if not _current_vg_path.is_empty():
		return _current_vg_path
	var node: Node = self
	while node:
		if node.has_method("get_file_path"):
			var path := str(node.call("get_file_path"))
			if not path.is_empty():
				_current_vg_path = path
				return path
		node = node.get_parent()
	return ""

func _is_identifier(text: String) -> bool:
	if text.is_empty():
		return false
	var rx := RegEx.new()
	rx.compile("^\\w+$")
	return rx.search(text) != null

func _ensure_imports_scanned() -> void:
	if get_text().is_empty():
		return
	var unresolved := _imported_modules.is_empty()
	if not unresolved:
		for mod_info in _imported_modules:
			if str(mod_info.get("name", "")).is_empty():
				continue
			if str(mod_info.get("path", "")).is_empty():
				unresolved = true
				break
	if not unresolved:
		return
	_scan_imported_modules(get_text().split("\n"))

func _get_symbol_context_at_caret() -> Dictionary:
	return _get_symbol_context_at_line_col(get_caret_line(), get_caret_column())

func _get_symbol_context_at_line_col(line: int, column: int) -> Dictionary:
	var result := {"symbol": "", "module_prefix": ""}
	if line < 0 or line >= get_line_count():
		return result
	var line_text := get_line(line)
	if line_text.is_empty():
		return result
	var col := clampi(column, 0, line_text.length())
	# Call Target — Ctrl+Click / Go To Definition on `Call ProcName`
	var call_re := RegEx.new()
	call_re.compile("(?i)\\bCall\\s+(\\w+)")
	var cm := call_re.search(line_text)
	if cm:
		var name_start := cm.get_start(1)
		var name_end := cm.get_end(1)
		if col >= name_start and col <= name_end:
			result["symbol"] = cm.get_string(1)
			return result
	# Expand to word under column
	var start := col
	while start > 0 and _is_word_char(line_text[start - 1]):
		start -= 1
	var end_pos := col
	while end_pos < line_text.length() and _is_word_char(line_text[end_pos]):
		end_pos += 1
	if start >= end_pos:
		return result
	result["symbol"] = line_text.substr(start, end_pos - start)
	# Module.Member — caret may be on either side of the dot
	if start > 0 and line_text[start - 1] == ".":
		var mod_start := start - 1
		while mod_start > 0 and _is_word_char(line_text[mod_start - 1]):
			mod_start -= 1
		result["module_prefix"] = line_text.substr(mod_start, start - 1 - mod_start)
	elif end_pos < line_text.length() and line_text[end_pos] == ".":
		var member_end := end_pos + 1
		while member_end < line_text.length() and _is_word_char(line_text[member_end]):
			member_end += 1
		if member_end > end_pos + 1:
			result["symbol"] = line_text.substr(end_pos + 1, member_end - end_pos - 1)
			result["module_prefix"] = line_text.substr(start, end_pos - start)
	return result

# =============================================================================
# FEATURE #9: WORD WRAP TOGGLE
# =============================================================================

func _toggle_word_wrap() -> void:
	if get_line_wrapping_mode() == TextEdit.LINE_WRAPPING_NONE:
		set_line_wrapping_mode(TextEdit.LINE_WRAPPING_BOUNDARY)
	else:
		set_line_wrapping_mode(TextEdit.LINE_WRAPPING_NONE)

# =============================================================================
# FEATURE #10: SHOW WHITESPACE TOGGLE
# =============================================================================

func _toggle_whitespace() -> void:
	var show := not draw_spaces
	draw_spaces = show
	draw_tabs = show

# =============================================================================
# FEATURE #15: MINIMAP TOGGLE
# =============================================================================

func _toggle_minimap() -> void:
	minimap_draw = not minimap_draw

# =============================================================================
# FEATURE #17: SELECT LINE (Ctrl+L)
# =============================================================================

func _select_line() -> void:
	var line := get_caret_line()
	if line < get_line_count() - 1:
		# Select from start of current line to start of next line (includes newline)
		select(line, 0, line + 1, 0)
	else:
		# Last line — select from start to end of line
		select(line, 0, line, get_line(line).length())

# =============================================================================
# FEATURE #18: JOIN LINES (Ctrl+J)
# =============================================================================

func _join_lines() -> void:
	var from_line := get_caret_line()
	var to_line := from_line
	if has_selection():
		from_line = get_selection_from_line()
		to_line = get_selection_to_line()
	# Need at least two lines to join
	if to_line <= from_line:
		to_line = from_line + 1
	if to_line >= get_line_count():
		return
	begin_complex_operation()
	# Join lines from bottom up — append each next line to the line above
	for i in range(to_line, from_line, -1):
		var prev_text := get_line(i - 1).rstrip(" \t")
		var next_text := get_line(i).lstrip(" \t")
		var joined := prev_text
		if not joined.is_empty() and not next_text.is_empty():
			joined += " "
		joined += next_text
		set_line(i - 1, joined)
		# Remove the merged line
		set_caret_line(i)
		set_caret_column(0)
		select(i - 1, get_line(i - 1).length(), i, get_line(i).length())
		delete_selection()
	set_caret_line(from_line)
	end_complex_operation()

# =============================================================================
# FEATURE #19: TRANSFORM CASE (Ctrl+Shift+U = upper, Ctrl+U = lower)
# =============================================================================

func _transform_case_upper() -> void:
	if not has_selection():
		return
	var sel := get_selected_text()
	begin_complex_operation()
	insert_text_at_caret(sel.to_upper())
	end_complex_operation()

func _transform_case_lower() -> void:
	if not has_selection():
		return
	var sel := get_selected_text()
	begin_complex_operation()
	insert_text_at_caret(sel.to_lower())
	end_complex_operation()

# =============================================================================
# FEATURE #20: SORT LINES (Context Menu)
# =============================================================================

func _sort_selected_lines() -> void:
	if not has_selection():
		return
	var from_line := get_selection_from_line()
	var to_line := get_selection_to_line()
	if from_line == to_line:
		return
	begin_complex_operation()
	var lines: Array[String] = []
	for i in range(from_line, to_line + 1):
		lines.append(get_line(i))
	lines.sort()
	for i in range(from_line, to_line + 1):
		set_line(i, lines[i - from_line])
	end_complex_operation()

# =============================================================================
# FEATURE #21: GO TO MATCHING BLOCK (Ctrl+Shift+])
# =============================================================================

## Jump between matching VB6 block pairs:
## Sub ↔ End Sub, Function ↔ End Function, If ↔ End If, For ↔ Next,
## Do ↔ Loop, While ↔ Wend, Select Case ↔ End Select, With ↔ End With,
## Enum ↔ End Enum, Type ↔ End Type, Property ↔ End Property.
func _go_to_matching_block() -> void:
	var cur_line := get_caret_line()
	var line_text := get_line(cur_line).strip_edges().to_lower()

	# Block opener → closer patterns (case-insensitive)
	var openers := {
		"sub ": "end sub",
		"function ": "end function",
		"property ": "end property",
		"if ": "end if",
		"for ": "next",
		"for each ": "next",
		"do ": "loop",
		"do while ": "loop",
		"do until ": "loop",
		"while ": "wend",
		"select case ": "end select",
		"with ": "end with",
		"using ": "end using",
		"enum ": "end enum",
		"type ": "end type",
	}
	# Check some prefixed openers
	var prefixed_openers := {
		"public sub ": "end sub",
		"private sub ": "end sub",
		"static sub ": "end sub",
		"friend sub ": "end sub",
		"public function ": "end function",
		"private function ": "end function",
		"static function ": "end function",
		"friend function ": "end function",
		"public property ": "end property",
		"private property ": "end property",
		"public enum ": "end enum",
		"private enum ": "end enum",
		"public type ": "end type",
		"private type ": "end type",
	}

	# Check if we're on a closer — search backwards for the opener
	var closers := {
		"end sub": ["sub ", "public sub ", "private sub ", "static sub ", "friend sub "],
		"end function": ["function ", "public function ", "private function ", "static function ", "friend function "],
		"end property": ["property ", "public property ", "private property "],
		"end if": ["if "],
		"next": ["for ", "for each "],
		"loop": ["do ", "do while ", "do until "],
		"wend": ["while "],
		"end select": ["select case "],
		"end with": ["with "],
		"end using": ["using "],
		"end enum": ["enum ", "public enum ", "private enum "],
		"end type": ["type ", "public type ", "private type "],
	}

	# Try opener → search forward for closer
	var all_openers := {}
	all_openers.merge(openers)
	all_openers.merge(prefixed_openers)
	for opener_prefix in all_openers:
		if line_text.begins_with(opener_prefix):
			var closer_kw: String = all_openers[opener_prefix]
			# Search forward for matching closer
			var depth := 1
			for i in range(cur_line + 1, get_line_count()):
				var lt := get_line(i).strip_edges().to_lower()
				# Check if this line opens a nested block of the same type
				for op in all_openers:
					if lt.begins_with(op) and all_openers[op] == closer_kw:
						depth += 1
						break
				if lt.begins_with(closer_kw) or lt == closer_kw:
					depth -= 1
					if depth <= 0:
						set_caret_line(i)
						set_caret_column(0)
						center_viewport_to_caret()
						return
			return  # No match found

	# Try closer → search backward for opener
	for closer_kw in closers:
		if line_text.begins_with(closer_kw) or line_text == closer_kw:
			var opener_list: Array = closers[closer_kw]
			var depth := 1
			for i in range(cur_line - 1, -1, -1):
				var lt := get_line(i).strip_edges().to_lower()
				# Check if this is a nested closer
				if lt.begins_with(closer_kw) or lt == closer_kw:
					depth += 1
				# Check if this is an opener
				for op in opener_list:
					if lt.begins_with(op):
						depth -= 1
						if depth <= 0:
							set_caret_line(i)
							set_caret_column(0)
							center_viewport_to_caret()
							return
			return  # No match found

# =============================================================================
# FEATURE #22: SURROUND WITH (Context Menu Submenu)
# =============================================================================

## Wrap the current selection in a VB6 block structure.
## `header` is the opening line (e.g. "If condition Then"), `footer` is the closer.
## Placeholders like ${1:name} are stripped for clean output.
func _surround_with(header: String, footer: String) -> void:
	# Strip placeholder markers from header/footer
	var re := RegEx.new()
	re.compile("\\$\\{\\d+:([^}]+)\\}")
	var clean_header := re.sub(header, "$1", true)
	var clean_footer := re.sub(footer, "$1", true)

	if not has_selection():
		# No selection — insert empty block at caret
		var line := get_caret_line()
		var indent := _get_line_indent_str(line)
		var inner_indent := indent + "\t"
		var block_text := clean_header + "\n" + inner_indent + "\n" + indent + clean_footer
		begin_complex_operation()
		set_caret_column(0)
		insert_text_at_caret(indent + block_text + "\n")
		set_caret_line(line + 1)
		set_caret_column(inner_indent.length())
		end_complex_operation()
		return

	var from_line := get_selection_from_line()
	var to_line := get_selection_to_line()
	var indent := _get_line_indent_str(from_line)
	var inner_indent := indent + "\t"

	begin_complex_operation()
	# Collect selected lines and increase their indent
	var selected_lines: Array[String] = []
	for i in range(from_line, to_line + 1):
		var orig := get_line(i)
		var stripped := orig.lstrip(" \t")
		selected_lines.append(inner_indent + stripped)

	# Build block
	var block_lines: Array[String] = []
	block_lines.append(indent + clean_header)
	block_lines.append_array(selected_lines)
	# Footer may contain multiple lines separated by \n
	for footer_line in clean_footer.split("\n"):
		block_lines.append(indent + footer_line)

	# Replace the selected line range
	for i in range(from_line, to_line + 1):
		set_line(i, "")
	# Delete the now-empty lines (except the first one we'll overwrite)
	select(from_line, 0, to_line, get_line(to_line).length())
	delete_selection()

	# Insert the block
	set_caret_line(from_line)
	set_caret_column(0)
	insert_text_at_caret(block_lines.reduce(func(a, b): return a + "\n" + b) + "\n")
	set_caret_line(from_line + 1)
	end_complex_operation()

## Helper: get the leading whitespace of a line as a string.
func _get_line_indent_str(line_idx: int) -> String:
	var text := get_line(line_idx)
	var indent := ""
	for ch in text:
		if ch == "\t" or ch == " ":
			indent += ch
		else:
			break
	return indent

# =============================================================================
# FEATURE #23: EXPAND / SHRINK SELECTION (Alt+Shift+Up / Alt+Shift+Down)
# =============================================================================

## Progressively expand the selection: word → line → block → procedure → all.
func _expand_selection() -> void:
	# Save current selection state
	if has_selection():
		_selection_stack.append([
			get_selection_from_line(), get_selection_from_column(),
			get_selection_to_line(), get_selection_to_column()
		])
	else:
		_selection_stack.clear()
		_selection_stack.append([get_caret_line(), get_caret_column(), get_caret_line(), get_caret_column()])

	if not has_selection():
		# Step 1: Select current word
		var word := _get_word_under_caret()
		if not word.is_empty():
			var line := get_caret_line()
			var col := get_caret_column()
			var line_text := get_line(line)
			# Find word boundaries around caret
			var start := col
			var end_pos := col
			while start > 0 and _is_word_char(line_text[start - 1]):
				start -= 1
			while end_pos < line_text.length() and _is_word_char(line_text[end_pos]):
				end_pos += 1
			select(line, start, line, end_pos)
		else:
			# No word — select line
			_select_line()
		return

	var from_line := get_selection_from_line()
	var to_line := get_selection_to_line()
	var from_col := get_selection_from_column()
	var to_col := get_selection_to_column()

	# If selection is within a single line and doesn't cover the whole line
	if from_line == to_line and not (from_col == 0 and to_col == get_line(to_line).length()):
		# Step 2: Expand to whole line
		select(from_line, 0, from_line, get_line(from_line).length())
		return

	# If selection covers exactly one line, expand to enclosing block
	# Find the enclosing block (If...End If, Sub...End Sub, etc.)
	var block := _find_enclosing_block(from_line, to_line)
	if block.size() == 2 and (block[0] < from_line or block[1] > to_line):
		# Step 3: Select the enclosing block
		select(block[0], 0, block[1], get_line(block[1]).length())
		return

	# If already at block level, expand to enclosing procedure
	var proc_range := _get_enclosing_procedure_range(from_line)
	if proc_range.x >= 0 and proc_range.y >= 0 and (proc_range.x < from_line or proc_range.y > to_line):
		select(proc_range.x, 0, proc_range.y, get_line(proc_range.y).length())
		return

	# Step 4: Select all
	select(0, 0, get_line_count() - 1, get_line(get_line_count() - 1).length())

## Shrink the selection back to the previous level.
func _shrink_selection() -> void:
	if _selection_stack.is_empty():
		deselect()
		return
	var prev: Array = _selection_stack.pop_back()
	if prev[0] == prev[2] and prev[1] == prev[3]:
		# Was a caret position with no selection
		deselect()
		set_caret_line(prev[0])
		set_caret_column(prev[1])
	else:
		select(prev[0], prev[1], prev[2], prev[3])

## Find the innermost VB6 block enclosing the given line range.
## Returns [start_line, end_line] or [] if no enclosing block found.
func _find_enclosing_block(from_line: int, to_line: int) -> Array:
	# Search backwards from from_line for a block opener
	var block_pairs := [
		["(?i)^\\s*(?:public\\s+|private\\s+|static\\s+|friend\\s+)?sub\\s+", "(?i)^\\s*end\\s+sub"],
		["(?i)^\\s*(?:public\\s+|private\\s+|static\\s+|friend\\s+)?function\\s+", "(?i)^\\s*end\\s+function"],
		["(?i)^\\s*(?:public\\s+|private\\s+)?property\\s+", "(?i)^\\s*end\\s+property"],
		["(?i)^\\s*if\\s+.+\\s+then\\s*$", "(?i)^\\s*end\\s+if"],
		["(?i)^\\s*for\\s+", "(?i)^\\s*next"],
		["(?i)^\\s*do\\b", "(?i)^\\s*loop"],
		["(?i)^\\s*while\\s+", "(?i)^\\s*wend"],
		["(?i)^\\s*select\\s+case\\s+", "(?i)^\\s*end\\s+select"],
		["(?i)^\\s*with\\s+", "(?i)^\\s*end\\s+with"],
	]
	for pair in block_pairs:
		var open_re := RegEx.new()
		open_re.compile(pair[0])
		var close_re := RegEx.new()
		close_re.compile(pair[1])
		# Search backwards for opener
		for start_idx in range(from_line, -1, -1):
			if open_re.search(get_line(start_idx)):
				# Found opener — search forward for matching closer
				var depth := 1
				for end_idx in range(start_idx + 1, get_line_count()):
					if open_re.search(get_line(end_idx)):
						depth += 1
					if close_re.search(get_line(end_idx)):
						depth -= 1
						if depth <= 0:
							# Check if this block actually encloses our range
							if start_idx <= from_line and end_idx >= to_line and \
							   (start_idx < from_line or end_idx > to_line):
								return [start_idx, end_idx]
							break
				break  # Only check the nearest opener for this pattern
	return []
