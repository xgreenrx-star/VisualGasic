@tool
extends RefCounted
## VisualGasic Code Formatter
##
## Automatic code formatting for .vg files in VB6 style:
## - Auto-indent based on blocks (Sub/End Sub, If/End If, etc.)
## - Consistent spacing around operators
## - Keyword capitalization (configurable)
## - Blank line normalization
## - Format on save option
## - Format selection only

class_name VGFormatter

# =============================================================================
# CONFIGURATION
# =============================================================================

## Formatting options
class FormatOptions:
	## Indent size in spaces (0 = use tabs)
	var indent_size: int = 4
	## Use tabs instead of spaces
	var use_tabs: bool = true
	## Capitalize VB6 keywords
	var capitalize_keywords: bool = true
	## Add space around operators
	var space_around_operators: bool = true
	## Add space after commas
	var space_after_comma: bool = true
	## Max consecutive blank lines
	var max_blank_lines: int = 2
	## Remove trailing whitespace
	var trim_trailing_whitespace: bool = true
	## Ensure newline at end of file
	var ensure_final_newline: bool = true
	
	func to_dict() -> Dictionary:
		return {
			"indent_size": indent_size,
			"use_tabs": use_tabs,
			"capitalize_keywords": capitalize_keywords,
			"space_around_operators": space_around_operators,
			"space_after_comma": space_after_comma,
			"max_blank_lines": max_blank_lines,
			"trim_trailing_whitespace": trim_trailing_whitespace,
			"ensure_final_newline": ensure_final_newline
		}
	
	static func from_dict(data: Dictionary) -> FormatOptions:
		var opts = FormatOptions.new()
		opts.indent_size = data.get("indent_size", 4)
		opts.use_tabs = data.get("use_tabs", true)
		opts.capitalize_keywords = data.get("capitalize_keywords", true)
		opts.space_around_operators = data.get("space_around_operators", true)
		opts.space_after_comma = data.get("space_after_comma", true)
		opts.max_blank_lines = data.get("max_blank_lines", 2)
		opts.trim_trailing_whitespace = data.get("trim_trailing_whitespace", true)
		opts.ensure_final_newline = data.get("ensure_final_newline", true)
		return opts

# =============================================================================
# KEYWORD LISTS
# =============================================================================

const INDENT_KEYWORDS: Array[String] = [
	"Sub", "Function", "Property", "Class", "Type", "Enum", "Interface",
	"If", "ElseIf", "Else", "For", "While", "Do", "Select Case",
	"Try", "Catch", "Finally", "With", "Using", "Whenever"
]

const DEDENT_KEYWORDS: Array[String] = [
	"End Sub", "End Function", "End Property", "End Class", "End Type", "End Enum",
	"End If", "Next", "Wend", "Loop", "End Select",
	"End Try", "End With", "End Using", "End Whenever", "End Class", "End Interface"
]

const DEDENT_BEFORE_KEYWORDS: Array[String] = [
	"ElseIf", "Else", "Catch", "Finally"
]

const VB6_KEYWORDS_PROPER_CASE: Dictionary = {
	# Declaration
	"dim": "Dim", "global": "Global", "private": "Private", "public": "Public", "static": "Static",
	"const": "Const", "redim": "ReDim", "preserve": "Preserve",
	"as": "As", "new": "New", "set": "Set", "let": "Let", "get": "Get",
	"property": "Property", "type": "Type", "end type": "End Type", "enum": "Enum", "end enum": "End Enum",
	
	# Procedures
	"sub": "Sub", "function": "Function", "byval": "ByVal", "byref": "ByRef",
	"optional": "Optional", "paramarray": "ParamArray", "return": "Return", "call": "Call",
	"end sub": "End Sub", "end function": "End Function",
	"exit sub": "Exit Sub", "exit function": "Exit Function",
	
	# Control Flow
	"if": "If", "then": "Then", "else": "Else", "elseif": "ElseIf", "elif": "Elif", "end if": "End If",
	"select case": "Select Case", "select match": "Select Match", "case": "Case", "case else": "Case Else",
	"end select": "End Select",
	"for": "For", "to": "To", "step": "Step", "next": "Next",
	"for each": "For Each", "in": "In",
	"do": "Do", "loop": "Loop", "while": "While", "wend": "Wend", "until": "Until",
	"exit for": "Exit For", "exit do": "Exit Do", "exit while": "Exit While",
	"continue": "Continue", "pass": "Pass",
	"goto": "GoTo", "gosub": "GoSub", "on error": "On Error",
	"resume": "Resume", "resume next": "Resume Next",
	
	# OOP
	"class": "Class", "end class": "End Class", "me": "Me",
	"mybase": "MyBase", "myclass": "MyClass",
	"implements": "Implements", "interface": "Interface", "end interface": "End Interface",
	"inherits": "Inherits", "extends": "Extends",
	"withevents": "WithEvents", "raiseevent": "RaiseEvent",
	"event": "Event", "handles": "Handles",
	
	# Try/Catch
	"try": "Try", "catch": "Catch", "finally": "Finally", "end try": "End Try",
	"throw": "Throw",
	
	# Modern - Async/Parallel
	"async": "Async", "await": "Await", "task": "Task", "parallel": "Parallel",
	
	# Modern - Pattern Matching
	"match": "Match", "when": "When", "where": "Where",
	"typeof": "TypeOf", "hasvalue": "HasValue", "value": "Value",
	
	# Modern - Whenever/Reactive
	"whenever": "Whenever", "end whenever": "End Whenever",
	"section": "Section", "local": "Local",
	"changes": "Changes", "becomes": "Becomes", "exceeds": "Exceeds",
	"below": "Below", "between": "Between", "contains": "Contains",
	"suspend": "Suspend",
	
	# Modern - Other
	"with": "With", "end with": "End With",
	"using": "Using", "end using": "End Using",
	"yield": "Yield", "iterator": "Iterator",
	"lambda": "Lambda", "fn": "Fn", "of": "Of", "iif": "IIf",
	
	# Operators
	"and": "And", "or": "Or", "not": "Not", "xor": "Xor", "mod": "Mod",
	"is": "Is", "isnot": "IsNot", "like": "Like",
	"andalso": "AndAlso", "orelse": "OrElse",
	
	# Literals
	"true": "True", "false": "False", "nothing": "Nothing",
	"null": "Null", "empty": "Empty",
	
	# File Operations
	"open": "Open", "close": "Close", "input": "Input", "output": "Output",
	"append": "Append", "line": "Line",
	
	# Data/Other
	"data": "Data", "read": "Read", "restore": "Restore",
	"doevents": "DoEvents", "include": "Include",
	"dictionary": "Dictionary",
	
	# Options
	"option explicit": "Option Explicit", "option compare": "Option Compare",
	
	# Print
	"print": "Print", "debug.print": "Debug.Print",
}

# =============================================================================
# OPERATORS FOR SPACING
# =============================================================================

const OPERATORS: Array[String] = [
	"=", "<>", "<=", ">=", "<", ">",
	"+", "-", "*", "/", "\\", "^", "&",
]

# =============================================================================
# FORMATTING METHODS
# =============================================================================

## Formats an entire VG file
static func format_text(text: String, options: FormatOptions = null) -> String:
	if options == null:
		options = FormatOptions.new()
	
	var lines = text.split("\n")
	var result_lines: Array[String] = []
	var indent_level = 0
	var blank_count = 0
	var select_case_stack: Array[int] = []
	var interface_stack: Array[int] = []
	
	for i in range(lines.size()):
		var line = lines[i]
		var stripped = line.strip_edges()
		
		# Handle blank lines
		if stripped.is_empty():
			blank_count += 1
			if blank_count <= options.max_blank_lines:
				result_lines.append("")
			continue
		
		blank_count = 0
		
		var stmt_upper := _vg_stmt_upper(stripped)
		var block_upper := stmt_upper
		for prefix in ["PUBLIC ", "PRIVATE ", "STATIC ", "FRIEND ", "ASYNC "]:
			if block_upper.begins_with(prefix):
				block_upper = block_upper.substr(prefix.length())
		var is_select_case := stmt_upper.begins_with("SELECT CASE")
		var is_case_line := _is_vg_case_line(stmt_upper)
		var is_end_select := stmt_upper.begins_with("END SELECT")
		var is_interface := _stmt_starts_block(block_upper, "Interface")
		var is_end_interface := _stmt_starts_block(stmt_upper, "End Interface")
		
		if is_end_interface and not interface_stack.is_empty():
			indent_level = interface_stack.pop_back()
		elif is_end_select and select_case_stack.size() > 0:
			indent_level = select_case_stack.pop_back()
		elif is_case_line and select_case_stack.size() > 0:
			indent_level = select_case_stack[-1] + 1
		else:
			# Check for dedent before (ElseIf, Else, Catch, Finally)
			for keyword in DEDENT_BEFORE_KEYWORDS:
				if _stmt_starts_block(stmt_upper, keyword):
					indent_level = maxi(0, indent_level - 1)
					break
			# Check for dedent (End statements) — End Select handled above
			if not is_end_select and not is_end_interface:
				for keyword in DEDENT_KEYWORDS:
					if _stmt_starts_block(stmt_upper, keyword):
						indent_level = maxi(0, indent_level - 1)
						break
		
		# Apply formatting to the line
		var is_data := _stmt_starts_block(stmt_upper, "Data")
		var formatted_line = stripped if is_data else _format_line(stripped, options)
		
		# Apply indentation
		var line_indent: int = maxi(1, indent_level) if is_data else indent_level
		var indent_str = "\t".repeat(line_indent) if options.use_tabs else " ".repeat(line_indent * options.indent_size)
		formatted_line = indent_str + formatted_line
		
		# Trim trailing whitespace
		if options.trim_trailing_whitespace:
			formatted_line = formatted_line.rstrip(" \t")
		
		result_lines.append(formatted_line)
		
		if is_interface:
			interface_stack.append(indent_level)
			indent_level += 1
		elif not interface_stack.is_empty() or is_end_interface:
			pass
		elif is_select_case:
			select_case_stack.append(indent_level)
			indent_level += 1
		elif is_case_line and select_case_stack.size() > 0:
			indent_level = select_case_stack[-1] + 2
		elif is_end_select:
			pass
		else:
			# Check for indent (Sub, If, For, etc.) - excluding single-line If
			for keyword in INDENT_KEYWORDS:
				if _stmt_starts_block(block_upper, keyword):
					if keyword == "Whenever" and block_upper.begins_with("WHENEVER SECTION "):
						break
					# Special case: single-line If (If x Then y)
					if keyword == "If" and "THEN" in stmt_upper:
						var after_then = stmt_upper.split("THEN", true, 1)
						if after_then.size() > 1 and not after_then[1].strip_edges().is_empty():
							# Single-line If, don't indent
							break
					indent_level += 1
					break
	
	var result = "\n".join(result_lines)
	
	# Ensure final newline
	if options.ensure_final_newline and not result.ends_with("\n"):
		result += "\n"
	
	return result

## Statement text for indent/keyword rules — ignore comments and string literals so
## Import "…ShowcaseMeta.vg" does not look like a Case statement.
static func _vg_stmt_upper(stripped: String) -> String:
	if stripped.is_empty():
		return ""
	var probe := stripped
	var comment_pos := _find_comment_start(probe)
	if comment_pos >= 0:
		probe = probe.substr(0, comment_pos).strip_edges()
	if probe.is_empty():
		return ""
	if probe.begins_with("'") or probe.to_upper().begins_with("REM "):
		return ""
	var out := PackedStringArray()
	var i := 0
	while i < probe.length():
		if probe[i] == '"':
			var j := i + 1
			while j < probe.length() and probe[j] != '"':
				j += 1
			if j < probe.length():
				i = j + 1
			else:
				i = probe.length()
		else:
			out.append(probe[i])
			i += 1
	return "".join(out).strip_edges().to_upper()

## True when stmt_upper starts a block keyword (avoids Randomize→Do, Format→For, etc.).
static func _stmt_starts_block(stmt_upper: String, keyword: String) -> bool:
	if stmt_upper.is_empty() or keyword.is_empty():
		return false
	var ku := keyword.to_upper()
	if ku.contains(" "):
		return stmt_upper.begins_with(ku)
	if not stmt_upper.begins_with(ku):
		return false
	if stmt_upper.length() == ku.length():
		return true
	var next_c := stmt_upper[ku.length()]
	return next_c == " " or next_c == "("

static func _is_vg_case_line(stripped_upper: String) -> bool:
	if stripped_upper.is_empty():
		return false
	if stripped_upper == "CASE ELSE":
		return true
	if stripped_upper.begins_with("CASE ELSE "):
		return true
	return stripped_upper.begins_with("CASE ")

## Formats a single line
static func _format_line(line: String, options: FormatOptions) -> String:
	if line.to_upper() == "REM" or line.to_upper().begins_with("REM "):
		return line
	var result = line
	
	# Skip comments
	var comment_pos = _find_comment_start(result)
	var code_part = result.substr(0, comment_pos) if comment_pos >= 0 else result
	var comment_part = result.substr(comment_pos) if comment_pos >= 0 else ""
	
	# Capitalize keywords
	if options.capitalize_keywords:
		code_part = _capitalize_keywords(code_part)
	
	# Auto-replace Lambda(...) => with Function(...) for consistency
	code_part = _normalize_lambda_syntax(code_part)
	
	# Add spacing around operators
	if options.space_around_operators:
		code_part = _space_operators(code_part)
	
	# Add space after commas
	if options.space_after_comma:
		code_part = _space_commas(code_part)
	
	return code_part + comment_part

## Normalizes lambda syntax: Lambda/Fn(...) => expr → Function(...) expr
static func _normalize_lambda_syntax(line: String) -> String:
	var result = line
	# Replace Lambda(...) => with Function(...)
	var regex = RegEx.new()
	regex.compile("(?i)\\b(Lambda|Fn)\\s*(\\([^)]*\\))\\s*=>")
	var m = regex.search(result)
	while m:
		var start = m.get_start()
		if not _is_in_string(result, start):
			var params = m.get_string(2)
			var replacement = "Function" + params
			result = result.substr(0, start) + replacement + result.substr(m.get_end())
			m = regex.search(result, start + replacement.length())
		else:
			m = regex.search(result, m.get_end())
	
	# Also replace Lambda/Fn without arrow: Lambda(x) expr → Function(x) expr
	var regex2 = RegEx.new()
	regex2.compile("(?i)\\b(Lambda|Fn)\\s*(\\([^)]*\\))")
	var m2 = regex2.search(result)
	while m2:
		var start = m2.get_start()
		if not _is_in_string(result, start):
			var params = m2.get_string(2)
			var replacement = "Function" + params
			result = result.substr(0, start) + replacement + result.substr(m2.get_end())
			m2 = regex2.search(result, start + replacement.length())
		else:
			m2 = regex2.search(result, m2.get_end())
	
	return result

## Finds the start of a comment ('), considering string literals
static func _find_comment_start(line: String) -> int:
	var in_string = false
	for i in range(line.length()):
		var c = line[i]
		if c == '"':
			in_string = not in_string
		elif c == "'" and not in_string:
			return i
	return -1

## Capitalizes VB6 keywords in proper case
static func _capitalize_keywords(line: String) -> String:
	var result = line
	
	# Sort keywords by length (longest first) to avoid partial replacements
	var keywords_sorted: Array[String] = []
	for key in VB6_KEYWORDS_PROPER_CASE:
		keywords_sorted.append(key)
	keywords_sorted.sort_custom(func(a, b): return a.length() > b.length())
	
	for keyword in keywords_sorted:
		var proper = VB6_KEYWORDS_PROPER_CASE[keyword]
		var regex = RegEx.new()
		regex.compile("(?i)(?<![A-Za-z0-9_])" + keyword.replace(" ", "\\s+") + "(?![A-Za-z0-9_])")
		
		var regex_match = regex.search(result)
		while regex_match:
			var start = regex_match.get_start()
			var end = regex_match.get_end()
			
			# Don't replace inside strings
			if not _is_in_string(result, start):
				result = result.substr(0, start) + proper + result.substr(end)
			
			regex_match = regex.search(result, start + proper.length())
	
	return result

## Checks if a position is inside a string literal
static func _is_in_string(line: String, pos: int) -> bool:
	var in_string = false
	for i in range(mini(pos, line.length())):
		if line[i] == '"':
			in_string = not in_string
	return in_string

## Adds spaces around operators
static func _space_operators(line: String) -> String:
	var result = line
	var compound := RegEx.new()
	compound.compile("<[ \\t]+[>=]|>[ \\t]+=")
	var split_operator := compound.search(result)
	while split_operator:
		if not _is_in_string(result, split_operator.get_start()):
			var joined := split_operator.get_string().replace(" ", "").replace("\t", "")
			result = result.substr(0, split_operator.get_start()) + joined + result.substr(split_operator.get_end())
			split_operator = compound.search(result, split_operator.get_start() + joined.length())
		else:
			split_operator = compound.search(result, split_operator.get_end())
	
	# Handle multi-character operators first
	result = _space_operator(result, "<>")
	result = _space_operator(result, "<=")
	result = _space_operator(result, ">=")
	
	# Single character operators (be careful with context)
	result = _space_operator(result, "=")
	result = _space_operator(result, "<")
	result = _space_operator(result, ">")
	result = _space_operator(result, "+")
	result = _space_operator(result, "-")
	result = _space_operator(result, "*")
	result = _space_operator(result, "/")
	result = _space_operator(result, "&")
	
	return result

## Adds space around a specific operator
static func _space_operator(line: String, op: String) -> String:
	var result = ""
	var i = 0
	
	while i < line.length():
		# Check if we're at this operator
		if i + op.length() <= line.length() and line.substr(i, op.length()) == op:
			# Don't modify if inside a string
			if _is_in_string(line, i):
				result += op
				i += op.length()
				continue
			# A later single-character pass must not split a compound operator.
			if op.length() == 1 and op in ["<", ">", "="]:
				if (i > 0 and line[i - 1] in ["<", ">", "="]) \
						or (i + 1 < line.length() and line[i + 1] in ["<", ">", "="]):
					result += op
					i += 1
					continue
			if op in ["+", "-"]:
				var previous := result.rstrip(" \t")
				if previous.is_empty() or previous[-1] in "(,=<>+-*/\\^&":
					result += op
					i += 1
					while i < line.length() and line[i] in [" ", "\t"]:
						i += 1
					continue
			
			# Don't treat '&' as the concatenation operator when it begins a VB
			# numeric literal: &H (hex), &O (octal), &B (binary). Splitting these
			# -- e.g. "&HFFFF" -> "& HFFFF" -- corrupts the literal and makes the
			# file fail to parse, so copy the '&' verbatim and let the following
			# base digits pass through untouched. A real concatenation ("a & b"
			# or "a&b") is followed by whitespace or an operand whose first two
			# chars are not a valid based-literal prefix+digit, so it is still
			# spaced normally.
			if op == "&" and i + 2 < line.length() \
					and _is_based_literal_prefix(line[i + 1], line[i + 2]):
				result += op
				i += op.length()
				continue
			
			# Don't add space before if already has space
			if not result.is_empty() and not result.ends_with(" "):
				result += " "
			
			result += op
			
			# Don't add space after if already has space or at end
			if i + op.length() < line.length() and line[i + op.length()] != " ":
				result += " "
			
			i += op.length()
		else:
			result += line[i]
			i += 1
	
	return result

## Returns true when 'prefix'+'digit' begin a VB based-numeric literal
## (&H<hex>, &O<octal>, &B<binary>), meaning a leading '&' is part of the
## literal rather than the string-concatenation operator.
static func _is_based_literal_prefix(prefix: String, digit: String) -> bool:
	match prefix:
		"H", "h":
			return digit in "0123456789ABCDEFabcdef"
		"O", "o":
			return digit in "01234567"
		"B", "b":
			return digit in "01"
	return false

## Adds space after commas
static func _space_commas(line: String) -> String:
	var result = ""
	
	for i in range(line.length()):
		result += line[i]
		if line[i] == "," and not _is_in_string(line, i):
			if i + 1 < line.length() and line[i + 1] != " ":
				result += " "
	
	return result

## Formats only a selection of lines
static func format_selection(text: String, start_line: int, end_line: int, options: FormatOptions = null) -> String:
	if options == null:
		options = FormatOptions.new()
	
	var lines = text.split("\n")
	
	# Format only the selected lines
	var selected_text = "\n".join(lines.slice(start_line, end_line + 1))
	var formatted = format_text(selected_text, options)
	
	# Reconstruct the full text
	var result_lines: Array[String] = []
	for i in range(lines.size()):
		if i < start_line or i > end_line:
			result_lines.append(lines[i])
		elif i == start_line:
			# Insert all formatted lines
			var formatted_lines = formatted.split("\n")
			for fl in formatted_lines:
				result_lines.append(fl)
	
	return "\n".join(result_lines)

## Loads format options from a .vgformat file
static func load_options(path: String) -> FormatOptions:
	var options = FormatOptions.new()
	
	if not FileAccess.file_exists(path):
		return options
	
	var file = FileAccess.open(path, FileAccess.READ)
	if not file:
		return options
	
	var content = file.get_as_text()
	file.close()
	
	var parsed = JSON.parse_string(content)
	if parsed is Dictionary:
		return FormatOptions.from_dict(parsed)
	
	return options

## Saves format options to a .vgformat file
static func save_options(path: String, options: FormatOptions) -> void:
	var file = FileAccess.open(path, FileAccess.WRITE)
	if file:
		file.store_string(JSON.stringify(options.to_dict(), "\t"))
		file.close()
