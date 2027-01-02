#include "visual_gasic_parser.h"
#include "visual_gasic_vgd_loader.h"
#include "visual_gasic_memory_buffer.h"
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <stdio.h>

static void _check_interface_implementations(ModuleNode* module);

// ArrayLiteralNode and DictLiteralNode reuse ExpressionNode::LITERAL, so they
// are not LiteralNode instances. Casting them as LiteralNode left Optional
// defaults such as `= {}` and `= []` as Nil.
static Variant vg_eval_optional_default(ExpressionNode* expr) {
    if (!expr) {
        return Variant();
    }
    if (expr->is_array_literal()) {
        ArrayLiteralNode* arr = static_cast<ArrayLiteralNode*>(expr);
        Array result;
        for (int i = 0; i < arr->elements.size(); i++) {
            result.push_back(vg_eval_optional_default(arr->elements[i]));
        }
        return result;
    }
    if (expr->is_dict_literal()) {
        DictLiteralNode* dict = static_cast<DictLiteralNode*>(expr);
        Dictionary result;
        for (int i = 0; i < dict->keys.size(); i++) {
            Variant key = vg_eval_optional_default(dict->keys[i]);
            Variant val = (i < dict->values.size()) ? vg_eval_optional_default(dict->values[i]) : Variant();
            result[key] = val;
        }
        return result;
    }
    if (expr->type == ExpressionNode::LITERAL) {
        return static_cast<LiteralNode*>(expr)->value;
    }
    if (expr->type == ExpressionNode::VARIABLE) {
        String name = static_cast<VariableNode*>(expr)->name;
        if (name.nocasecmp_to("Nothing") == 0 || name.nocasecmp_to("Null") == 0) {
            return Variant();
        }
        if (name.nocasecmp_to("True") == 0) {
            return true;
        }
        if (name.nocasecmp_to("False") == 0) {
            return false;
        }
    }
    if (expr->type == ExpressionNode::UNARY_OP) {
        UnaryOpNode* u = static_cast<UnaryOpNode*>(expr);
        Variant v = vg_eval_optional_default(u->operand);
        if (u->op == "-") {
            if (v.get_type() == Variant::INT) {
                return Variant(-(int64_t)v);
            }
            return Variant(-((double)v));
        }
        if (u->op == "+") {
            return v;
        }
    }
    auto eval_ctor = [](const String& raw_name, const Vector<ExpressionNode*>& args) -> Variant {
        String name = raw_name.to_lower();
        if (name == "color" && args.size() >= 3) {
            double r = (double)vg_eval_optional_default(args[0]);
            double g = (double)vg_eval_optional_default(args[1]);
            double b = (double)vg_eval_optional_default(args[2]);
            double a = args.size() > 3 ? (double)vg_eval_optional_default(args[3]) : 1.0;
            return Variant(Color(r, g, b, a));
        }
        if (name == "vector2" && args.size() == 2) {
            return Variant(Vector2((double)vg_eval_optional_default(args[0]), (double)vg_eval_optional_default(args[1])));
        }
        if (name == "vector2i" && args.size() == 2) {
            return Variant(Vector2i((int)vg_eval_optional_default(args[0]), (int)vg_eval_optional_default(args[1])));
        }
        if (name == "vector3" && args.size() == 3) {
            return Variant(Vector3((double)vg_eval_optional_default(args[0]), (double)vg_eval_optional_default(args[1]), (double)vg_eval_optional_default(args[2])));
        }
        if (name == "vector4" && args.size() == 4) {
            return Variant(Vector4((double)vg_eval_optional_default(args[0]), (double)vg_eval_optional_default(args[1]), (double)vg_eval_optional_default(args[2]), (double)vg_eval_optional_default(args[3])));
        }
        return Variant();
    };
    if (expr->type == ExpressionNode::ARRAY_ACCESS) {
        ArrayAccessNode* aa = static_cast<ArrayAccessNode*>(expr);
        if (aa->base && aa->base->type == ExpressionNode::VARIABLE) {
            return eval_ctor(static_cast<VariableNode*>(aa->base)->name, aa->indices);
        }
    }
    if (expr->type == ExpressionNode::EXPRESSION_CALL) {
        CallExpression* call = static_cast<CallExpression*>(expr);
        if (!call->base_object) {
            return eval_ctor(call->method_name, call->arguments);
        }
    }
    return Variant();
}

VisualGasicParser::VisualGasicParser() : current_pos(0), error_count(0) {
}

VisualGasicParser::~VisualGasicParser() {
    // Free any parser-owned nodes that were not transferred to the
    // returned ModuleNode (i.e. parse failure paths that left
    // temporary allocations).
    for (int i = 0; i < allocated_nodes.size(); i++) {
        if (allocated_nodes[i]) delete allocated_nodes[i];
    }
    allocated_nodes.clear();

    for (int i = 0; i < allocated_expr_nodes.size(); i++) {
        if (allocated_expr_nodes[i]) delete allocated_expr_nodes[i];
    }
    allocated_expr_nodes.clear();
}

VisualGasicTokenizer::Token VisualGasicParser::peek(int offset) {
    if (current_pos + offset >= tokens.size()) {
        VisualGasicTokenizer::Token t;
        t.type = VisualGasicTokenizer::TOKEN_EOF;
        return t;
    }
    return tokens[current_pos + offset];
}

VisualGasicTokenizer::Token VisualGasicParser::advance() {
    if (!is_at_end()) current_pos++;
    if (current_pos > 0 && current_pos <= tokens.size()) return tokens[current_pos - 1];
    return peek();
}

bool VisualGasicParser::match(VisualGasicTokenizer::TokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

bool VisualGasicParser::check(VisualGasicTokenizer::TokenType type) {
    if (is_at_end()) return false;
    return peek().type == type;
}

bool VisualGasicParser::is_at_end() {
    return peek().type == VisualGasicTokenizer::TOKEN_EOF;
}

// Helper needed because I used 'previous' in advance but didn't define it
VisualGasicTokenizer::Token VisualGasicParser::previous() {
    if (current_pos > 0) return tokens[current_pos - 1];
    return VisualGasicTokenizer::Token();
}

void VisualGasicParser::check_duplicate_module_names(ModuleNode* module) {
    if (!module) {
        return;
    }
    HashMap<String, String> declared;
    auto remember = [&](const String &name, const String &kind, int line) {
        if (name.is_empty()) {
            return;
        }
        const String key = name.to_lower();
        if (declared.has(key)) {
            const String previous = declared[key];
            if (previous == "procedure" && kind == "procedure") {
                return;
            }
            error("Duplicate name '" + name + "': " + previous + " and " + kind +
                    " cannot share a name (VB names are case-insensitive)", line);
            return;
        }
        declared[key] = kind;
    };
    for (int i = 0; i < module->constants.size(); i++) {
        ConstStatement *c = module->constants[i];
        if (c) {
            remember(c->name, "Const", c->line);
        }
    }
    for (int i = 0; i < module->variables.size(); i++) {
        VariableDefinition *v = module->variables[i];
        if (v) {
            remember(v->name, "variable", 0);
        }
    }
    for (int i = 0; i < module->events.size(); i++) {
        EventDefinition *e = module->events[i];
        if (e) {
            remember(e->name, "Event", 0);
        }
    }
    for (int i = 0; i < module->subs.size(); i++) {
        SubDefinition *s = module->subs[i];
        if (s) {
            remember(s->name, "procedure", s->line);
        }
    }
}

void VisualGasicParser::error(const String& message, int p_line) {
    ParsingError err;
    VisualGasicTokenizer::Token t = peek();
    err.line = (p_line > 0) ? p_line : t.line;
    err.column = t.column;
    err.message = message;
    errors.push_back(err);
    error_count++;
    
    // Print the error for debugging
    UtilityFunctions::print("Parser Error (line ", err.line, "): ", message);
    
    // If we've hit too many errors, the parser state is likely corrupted
    if (error_count >= MAX_ERRORS) {
        UtilityFunctions::printerr("Parser Error: Too many errors (", error_count, "), stopping parse to prevent crash");
    }
}

// Error recovery: skip tokens until we reach a statement boundary
// (newline, EOF, or a keyword that starts a new statement)
void VisualGasicParser::synchronize() {
    while (!is_at_end()) {
        // Stop at newline — next line is a new statement
        if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
            advance();
            return;
        }
        if (check(VisualGasicTokenizer::TOKEN_EOF)) return;
        
        // Stop at keywords that start statements
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            String kw = String(peek().value).to_lower();
            if (kw == "sub" || kw == "function" || kw == "dim" || kw == "if" ||
                kw == "for" || kw == "do" || kw == "while" || kw == "select" ||
                kw == "end" || kw == "exit" || kw == "return" || kw == "print" ||
                kw == "set" || kw == "let" || kw == "call" || kw == "on" ||
                kw == "goto" || kw == "gosub" || kw == "redim" || kw == "erase" ||
                kw == "open" || kw == "close" || kw == "type" || kw == "enum" ||
                kw == "const" || kw == "public" || kw == "private" || kw == "static") {
                return;
            }
        }
        advance();
    }
}

// Reimplementing correct logic
ModuleNode* VisualGasicParser::parse(const Vector<VisualGasicTokenizer::Token>& p_tokens) {
    // Strip comment tokens so inline comments (e.g. "InitializePriorities ' setup")
    // don't confuse any parser path — comments are purely decorative.
    tokens.clear();
    for (int i = 0; i < p_tokens.size(); i++) {
        if (p_tokens[i].type != VisualGasicTokenizer::TOKEN_COMMENT) {
            tokens.push_back(p_tokens[i]);
        }
    }
    errors.clear();
    error_count = 0;
    current_pos = 0;
    
    ModuleNode* module = new ModuleNode();
    current_module = module;

        while (!is_at_end() && error_count < MAX_ERRORS) {
        VisualGasicTokenizer::Token t = peek();
        
        if (t.type == VisualGasicTokenizer::TOKEN_NEWLINE) {
            current_pos++; // Skip top level newlines
            continue;
        }

        // Attribute VB_Name = "..."
        if (t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER && String(t.value).nocasecmp_to("Attribute") == 0) {
            // Consume Attribute line
            while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                current_pos++;
            }
            continue;
        }

        // Inheritance (Inherits or Extends)
        String t_val_lower = String(t.value).to_lower();
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && (t_val_lower == "inherits" || t_val_lower == "extends")) {
            advance(); // consume keyword
            if (check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
                module->inherits_path = advance().value;
            } else if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                // Treat identifiers as simple class names or resource paths if possible?
                // VisualGasic doesn't have a global class map yet, so this might be just the name string.
                // But Godot usually expects a path for non-global classes.
                module->inherits_path = advance().value;
            } else {
                error("Expected string literal or class name after 'Inherits'");
            }
            continue;
        }
        
        // Event Definition (`Signal` is the Godot-style spelling)
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).to_lower() == "event")
                || (String(t.value).to_lower() == "signal" && peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            EventDefinition* evt = parse_event(); // We need to add this method in parser.h too or include it inline?
            // parse_event is defined above parse_statement now, but we need to declare it in the class or just add it to ModuleNode
            if (evt) {
                module->events.push_back(evt);
                unregister_node(evt);
            }
            continue;
        }

        // Whenever Section at module level - must be registered as global statement
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).to_lower() == "whenever") {
            WheneverSectionStatement* ws = parse_whenever();
            if (ws) {
                module->global_statements.push_back(ws);
                unregister_node(ws);
            }
            continue;
        }

        const String member_word = String(t.value).to_lower();
        const bool access_modifier = member_word == "public" || member_word == "private";
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD && member_word == "property") ||
                (access_modifier && String(peek(1).value).nocasecmp_to("Property") == 0)) {
            if (access_modifier) advance();
            PropertyDefinition* prop = parse_property();
            if (prop) {
                const int value_params = prop->property_type == PropertyDefinition::PROP_GET ? 0 : 1;
                if (prop->parameters.size() != value_params) {
                    error("Indexed module-level properties are not supported; use a Function and Sub");
                }
                module->properties.push_back(prop);
                unregister_node(prop);
            }
            continue;
        }

        if ((t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER || t.type == VisualGasicTokenizer::TOKEN_KEYWORD) && (String(t.value).nocasecmp_to("Sub") == 0 || String(t.value).nocasecmp_to("Function") == 0)) {
            SubDefinition* sub = parse_sub();
            if (sub) {
                module->subs.push_back(sub);
                unregister_node(sub);
            }
            continue;
        }

        // Static Function / Static Sub / Static Public Function
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("Static") == 0) {
            VisualGasicTokenizer::Token next_t = peek(1);
            String next_val = String(next_t.value).to_lower();
            int proc_offset = 1;
            if (next_val == "public" || next_val == "private") {
                next_t = peek(2);
                next_val = String(next_t.value).to_lower();
                proc_offset = 2;
            }
            if (next_val == "sub" || next_val == "function") {
                advance(); // Eat Static
                if (proc_offset == 2) {
                    advance(); // Eat Public/Private
                }
                SubDefinition* sub = parse_sub();
                if (sub) {
                    sub->is_static_method = true;
                    module->subs.push_back(sub);
                    unregister_node(sub);
                }
                continue;
            }
        }

        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("Type") == 0) {
            StructDefinition* def = parse_struct();
            if (def) {
                module->structs.push_back(def);
                unregister_node(def);
            }
            continue;
        }

        // Class Definition
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("class") == 0) {
            ClassDefinition* cls = parse_class();
            if (cls) {
                module->class_defs.push_back(cls);
                unregister_node(cls);
            }
            continue;
        }

        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("interface") == 0) {
            InterfaceDefinition* iface = parse_interface();
            if (iface) {
                module->interfaces.push_back(iface);
                unregister_node(iface);
            }
            continue;
        }

        // <Flags> attribute for Enum (module-level)
        if (t.type == VisualGasicTokenizer::TOKEN_OPERATOR && String(t.value) == "<") {
            if (current_pos + 2 < (int)tokens.size() &&
                String(tokens[current_pos + 1].value).nocasecmp_to("Flags") == 0 &&
                String(tokens[current_pos + 2].value) == ">") {
                advance(); // <
                advance(); // Flags
                advance(); // >
                while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("enum") == 0) {
                    parse_enum(true);
                }
                continue;
            }
        }

        // Enum Definition (module-level)
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("enum") == 0) {
            parse_enum();
            continue;
        }

        // Global prefix (v4.4.0) — Global Const X = Y / Global Dim x As Integer
        // Unlike a plain module-level Const/Dim (only visible to other files
        // via Import + qualified ModuleName.Symbol dot-access), a Global
        // declaration is published to a process-wide shared registry that
        // ANY VisualGasic script in the project can read by bare name,
        // without needing an explicit Import.
        String val = String(t.value).to_lower();
        bool pending_global = false;
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && val == "global") {
            pending_global = true;
            advance(); // Eat Global
            while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            t = peek();
            val = String(t.value).to_lower();
        }

        // Export prefix (v4.2.0) — Export Dim x As Integer / Export Public x As String
        bool pending_export = false;
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && val == "export") {
            pending_export = true;
            advance(); // Eat Export
            while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            t = peek(); // re-read for the Dim/Public/Private that follows
            val = String(t.value).to_lower();
        }

        // Variable Declaration (Dim, Public, Private)
        // But NOT if Public/Private is followed by Sub/Function — those are subs
        const bool bare_global = pending_global && t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER;
        if (bare_global || (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && (val == "public" || val == "private" || val == "dim"))) {
            // Peek ahead: if Public/Private is followed by Sub/Function, treat as a sub definition
            if (val == "public" || val == "private") {
                VisualGasicTokenizer::Token next_t = peek(1);
                String next_val = String(next_t.value).to_lower();
                bool public_static = false;
                if (next_val == "static") {
                    VisualGasicTokenizer::Token after_static = peek(2);
                    String after_val = String(after_static.value).to_lower();
                    public_static = (after_val == "sub" || after_val == "function");
                }
                if (next_val == "sub" || next_val == "function" || public_static) {
                    advance(); // Eat Public/Private
                    if (public_static) {
                        advance(); // Eat Static
                    }
                    SubDefinition* sub = parse_sub();
                    if (sub) {
                        sub->is_static_method = public_static;
                        module->subs.push_back(sub);
                        unregister_node(sub);
                    }
                    continue;
                }
                // VB6: Public Const Name [As Type] = expr  (not Dim Const ...)
                if (next_val == "const") {
                    advance(); // Eat Public/Private
                    ConstStatement* c = parse_const();
                    if (c) {
                        c->is_global = pending_global;
                        module->constants.push_back(c);
                        unregister_node(c);
                    }
                    continue;
                }
            }
            // Parse DimStatement logic but store as global VariableDefinition
             DimStatement* dim = parse_dim(false, bare_global);
             if (dim) {
                 VariableDefinition* v = static_cast<VariableDefinition*>(register_node(new VariableDefinition()));
                 v->name = dim->variable_name;
                 v->type = dim->type_name; // can be empty
                 v->visibility = (val == "public") ? VIS_PUBLIC : (val == "private" ? VIS_PRIVATE : VIS_DIM);
                 v->is_with_events = dim->is_with_events; // Propagate WithEvents (v3.5.0)
                 v->is_export = pending_export;            // Export to Inspector (v4.2.0)
                 v->is_global = pending_global;             // Global registry (v4.4.0)
                 
                 for(int i=0; i<dim->array_sizes.size(); i++) {
                     ExpressionNode* expr = dim->array_sizes[i];
                     if (expr && expr->type == ExpressionNode::LITERAL) {
                         v->array_sizes.push_back((int)((LiteralNode*)expr)->value);
                     } else {
                         // Error: Constant expression required or null expression
                         v->array_sizes.push_back(0); 
                     }
                 }
                 
                 module->variables.push_back(v);
                 unregister_node(v);
                 
                 // If DimStatement has an initializer or array sizes, also add it to global_statements
                 // so the initialization expression gets executed at runtime
                 // (array sizes may reference constants like MAX_PARTICLES that need evaluation)
                 if (dim->initializer || dim->array_sizes.size() > 0) {
                     module->global_statements.push_back(dim);
                     unregister_node(dim);
                 } else {
                     unregister_node(dim);
                     delete dim; // Don't need the statement wrapper if no initializer
                 }
             }
             continue;
        }

        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).to_lower() == "option") {
             advance(); // Eat Option
             // Compare / Text / Binary are identifiers, not keywords.
             auto option_word = [&]() -> String {
                 if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                     return String(peek().value).to_lower();
                 }
                 return String();
             };
             String kw = option_word();
             if (kw == "explicit") {
                 advance(); // Eat Explicit
                 module->option_explicit = true;
             } else if (kw == "compare") {
                 advance(); // Eat Compare
                 String mode = option_word();
                 if (mode == "text") {
                     module->option_compare_text = true;
                     advance();
                 } else if (mode == "binary") {
                     module->option_compare_text = false;
                     advance();
                 }
                 // else option compare database? ignore or error
             }
             // Handle "Option Base 1" etc? Not requested.
             continue;
        }

        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).to_lower() == "const") {
             ConstStatement* c = parse_const();
             if (c) {
                 c->is_global = pending_global;             // Global registry (v4.4.0)
                 module->constants.push_back(c);
                 unregister_node(c);
                 // Keep the ConstStatement wrapper as it holds the value expression
             }
             continue;
        }

        // Implements at module level (v3.5.0) — store in implements_list
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("implements") == 0) {
            advance(); // Eat Implements
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                module->implements_list.push_back(peek().value);
                advance();
            } else {
                error("Expected interface name after 'Implements'");
            }
            continue;
        }

        // Import at module level (v4.2.0) — Import "path/module.vg"
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("import") == 0) {
            advance(); // Eat Import
            if (check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
                module->imports.push_back(peek().value);
                advance();
            } else if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                // Allow Import ModuleName (no quotes — resolved by convention as ModuleName.vg)
                module->imports.push_back(String(peek().value) + ".vg");
                advance();
            } else {
                error("Expected module path string or identifier after 'Import'");
            }
            continue;
        }

        // Declare / DllImport FFI (M8)
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD) {
            String kw_top = String(t.value).to_lower();
            if (kw_top == "declare" || kw_top == "dllimport") {
                DeclareStatement* decl = parse_declare(kw_top == "dllimport");
                if (decl) {
                    module->ffi_declares.push_back(decl);
                    unregister_node(decl);
                }
                continue;
            }
        }

        // ClassName at module level (v4.2.0) — ClassName MyGlobalName
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).nocasecmp_to("classname") == 0) {
            advance(); // Eat ClassName
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                module->class_name_vg = peek().value;
                advance();
            } else {
                error("Expected name after 'ClassName'");
            }
            continue;
        }

        // Global Data/Labels support
        bool is_datafile = ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(t.value).to_lower() == "datafile");
        
        if (is_datafile) {
            Statement* s = parse_data_file();
            if (s) {
                module->global_statements.push_back(s);
                unregister_node(s);
            }
            continue;
        }

        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD && String(t.value).to_lower() == "data") || 
            (t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER && peek(1).type == VisualGasicTokenizer::TOKEN_COLON)) {
            Statement* s = parse_statement();
            if (s && s->type == STMT_DATA || (s && s->type == STMT_LABEL)) {
                module->global_statements.push_back(s);
            } else if (s) {
                unregister_node(s);
                delete s;
                error("Only Data and Labels are allowed at module level.");
            }
            continue;
        }

        // Skip unknown — use synchronize to find next valid statement boundary
        if (peek().type == VisualGasicTokenizer::TOKEN_ERROR) {
            error("Unexpected character at module level: " + String(peek().value));
            synchronize();
        } else {
            current_pos++;
        }
    }

    // If parsing recorded errors, we still return the module with the
    // successfully-parsed subs.  VB6-style: errors in one Sub should not
    // prevent the rest of the script from running.
    // Clear tracking lists to prevent double-free on parser destruction.
    allocated_nodes.clear();
    allocated_expr_nodes.clear();

    _check_interface_implementations(module);
    check_duplicate_module_names(module);

    return module;
}

ASTNode* VisualGasicParser::register_node(ASTNode* p_node) {
    if (p_node) {
        allocated_nodes.push_back(p_node);
        // parser registration (silenced in normal runs)
    }
    return p_node;
}

void VisualGasicParser::unregister_node(ASTNode* p_node) {
    if (!p_node) return;
    for (int i = 0; i < allocated_nodes.size(); i++) {
        if (allocated_nodes[i] == p_node) {
            allocated_nodes.remove_at(i);
            // parser unregister (silenced in normal runs)
            return;
        }
    }
}

ExpressionNode* VisualGasicParser::register_node(ExpressionNode* p_node) {
    if (p_node) {
        allocated_expr_nodes.push_back(p_node);
        // expression registration (silenced in normal runs)
    }
    return p_node;
}

void VisualGasicParser::unregister_node(ExpressionNode* p_node) {
    if (!p_node) return;
    for (int i = 0; i < allocated_expr_nodes.size(); i++) {
        if (allocated_expr_nodes[i] == p_node) {
            allocated_expr_nodes.remove_at(i);
            // expression unregister (silenced in normal runs)
            return;
        }
    }
}

void VisualGasicParser::clear_tracked_nodes() {
    allocated_nodes.clear();
    allocated_expr_nodes.clear();
}

ExpressionNode* VisualGasicParser::parse_call_argument(String &out_name) {
    out_name = "";
    bool named = (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD))
        && current_pos + 2 < tokens.size()
        && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_COLON
        && tokens[current_pos + 2].type == VisualGasicTokenizer::TOKEN_OPERATOR
        && String(tokens[current_pos + 2].value) == "=";
    if (named) {
        out_name = peek().value;
        advance();
        advance();
        advance();
    }
    return parse_expression();
}

static bool _token_is_word(const VisualGasicTokenizer::Token &t, const char *word) {
    return (t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER ||
            t.type == VisualGasicTokenizer::TOKEN_KEYWORD) &&
           String(t.value).to_lower() == word;
}

DeclareStatement* VisualGasicParser::parse_declare(bool dllimport_prefix) {
    if (dllimport_prefix) {
        advance();
    } else {
        if (!_token_is_word(peek(), "declare")) {
            error("Expected 'Declare'");
            return nullptr;
        }
        advance();
    }

    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        error("Expected 'Function' or 'Sub' after Declare/DllImport");
        return nullptr;
    }
    String kind = String(peek().value).to_lower();
    bool is_function = (kind == "function");
    bool is_sub = (kind == "sub");
    if (!is_function && !is_sub) {
        error("Expected 'Function' or 'Sub' after Declare/DllImport");
        return nullptr;
    }
    advance();

    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        error("Expected name after Declare Function/Sub");
        return nullptr;
    }
    DeclareStatement* decl = static_cast<DeclareStatement*>(register_node(new DeclareStatement()));
    decl->name = advance().value;

    if (!_token_is_word(peek(), "lib")) {
        error("Expected Lib \"...\" after Declare name");
        return nullptr;
    }
    advance();
    if (!check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
        error("Expected string literal after Lib");
        return nullptr;
    }
    decl->lib_name = advance().value;

    while (_token_is_word(peek(), "alias") || _token_is_word(peek(), "cdecl")) {
        if (_token_is_word(peek(), "alias")) {
            advance();
            if (!check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
                error("Expected string literal after Alias");
                return nullptr;
            }
            decl->alias_name = advance().value;
        } else {
            decl->use_cdecl = true;
            advance();
        }
    }

    if (!check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        error("Expected ( after Declare library clause");
        return nullptr;
    }
    advance();
    if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
        while (true) {
            bool byval = true;
            if (_token_is_word(peek(), "byval")) {
                byval = true;
                advance();
            } else if (_token_is_word(peek(), "byref")) {
                byval = false;
                advance();
            }
            if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                error("Expected parameter name in Declare");
                break;
            }
            String pname = advance().value;
            String ptype;
            if (_token_is_word(peek(), "as")) {
                advance();
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) ||
                    check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    ptype = advance().value;
                }
            }
            decl->param_names.push_back(pname);
            decl->param_types.push_back(ptype);
            decl->param_byval.push_back(byval);
            if (match(VisualGasicTokenizer::TOKEN_COMMA)) {
                continue;
            }
            break;
        }
    }
    if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
        error("Expected ) after Declare parameters");
    }

    if (is_function) {
        if (_token_is_word(peek(), "as")) {
            advance();
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) ||
                check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                decl->return_type = advance().value;
            } else {
                error("Expected return type after As");
            }
        } else {
            error("Declare Function requires As <Type>");
        }
    } else {
        decl->return_type = "Sub";
    }

    return decl;
}

void VisualGasicParser::consume_optional_next_variable() {
    // Next may name the loop variable. Keywords such as Line/Input are valid
    // names, matching Dim and For.
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        return;
    }
    String name = String(peek().value).to_lower();
    if (name == "next" || name == "for" || name == "end" || name == "loop" ||
            name == "wend" || name == "else" || name == "elseif" || name == "while") {
        return;
    }
    advance();
}

void VisualGasicParser::consume_array_parameter_parens(bool &is_array) {
    if (!check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        return;
    }
    // `slots() As Integer` is an array parameter. Leaving the '(' in the
    // token stream makes the parameter list look finished, so every later
    // parameter is discarded and the element type is never read.
    is_array = true;
    advance();
    int depth = 1;
    while (!is_at_end() && depth > 0) {
        VisualGasicTokenizer::TokenType ty = peek().type;
        if (ty == VisualGasicTokenizer::TOKEN_NEWLINE || ty == VisualGasicTokenizer::TOKEN_EOF) {
            error("Expected ) after array parameter");
            return;
        }
        if (ty == VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
            depth++;
        } else if (ty == VisualGasicTokenizer::TOKEN_PAREN_CLOSE) {
            depth--;
        }
        advance();
    }
}

SubDefinition* VisualGasicParser::parse_sub() {
	const int procedure_error_count = error_count;
    VisualGasicTokenizer::Token start_token = peek();
    bool is_function = (String(start_token.value).nocasecmp_to("Function") == 0);
    current_pos++; // Eat Sub or Function

    // Accept both identifiers and keywords as procedure names — VB6 allows
    // keywords like "Reset", "Name", etc. as Sub/Function names inside classes.
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        error("Expected procedure name");
        return nullptr;
    }
    
    String name = peek().value;
    current_pos++; // Eat Name

    Vector<Parameter> parameters;

    // Parse Parameters (arg1, arg2)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // Eat (
        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
             while (true) {
                 Parameter param;
                 
                 // Modifiers
                 bool modifier_found = true;
                 while (modifier_found) {
                     modifier_found = false;
                     if (peek().type == VisualGasicTokenizer::TOKEN_KEYWORD) {
                         String k = String(peek().value).to_lower();
                         if (k == "optional") {
                             param.is_optional = true;
                             advance();
                             modifier_found = true;
                         } else if (k == "byval") {
                             param.is_by_ref = false; // Default is ByRef(true)
                             advance();
                             modifier_found = true;
                         } else if (k == "byref") {
                             param.is_by_ref = true;
                             advance();
                             modifier_found = true;
                         } else if (k == "paramarray") {
                             param.is_param_array = true;
                             advance();
                             modifier_found = true;
                         }
                     }
                 }

                 if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                     param.name = peek().value;
                     advance();

                     // Array parameter: slots() As Integer, or ParamArray items().
                     consume_array_parameter_parens(param.is_array);

                     // Handle "As Type"
                     if (peek().type == VisualGasicTokenizer::TOKEN_KEYWORD && String(peek().value).nocasecmp_to("As") == 0) {
                          advance(); // Eat 'As'
                          // Eat Type (Identifier or Keyword like Integer, String)
                          if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                              param.type_hint = peek().value;
                              advance();
                          }
                          // As Integer() — parentheses on the type, same array.
                          consume_array_parameter_parens(param.is_array);
                     }

                     // Handle Default Value (= value) for Optional
                         if (param.is_optional && check(VisualGasicTokenizer::TOKEN_OPERATOR) && String(peek().value) == "=") {
                         advance(); // Eat =
                         ExpressionNode* expr = parse_expression();
                         if (expr) {
                             param.default_value = vg_eval_optional_default(expr);
                             unregister_node(expr);
                             delete expr;
                         }
                     }

                     parameters.push_back(param);
                 } else {
                     UtilityFunctions::print("Parser Error: Expected parameter name");
                     // Skip to closing paren or newline to recover
                     while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_PAREN_CLOSE && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                         advance();
                     }
                     break;
                 }
                 
                 if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                 break;
             }
        }
        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
             UtilityFunctions::print("Parser Error: Expected ) after parameters");
             // Skip to newline to recover
             while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                 advance();
             }
        }
    }
    
    // Capture the Function return type: `Function Foo(...) As <Type>`.
    // (VB6 rule: only Function may declare a return type; warn if a Sub does.)
    // Historically this was skipped entirely — sub->return_type was always left
    // empty, which disabled typed return-value init and the fast-call return
    // slot.  Capture it here so both work.
    String parsed_return_type;
    if (!is_at_end() && peek().type == VisualGasicTokenizer::TOKEN_KEYWORD
        && String(peek().value).nocasecmp_to("As") == 0) {
        if (!is_function) {
            UtilityFunctions::push_warning(
                "[VG] Warning: Sub '" + name + "' has a return type declaration — "
                "did you mean Function? Return type will be ignored.",
                __FUNCTION__, __FILE__, __LINE__);
        }
        advance(); // Eat 'As'
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            parsed_return_type = peek().value;
            advance();
            // Keep trailing () so `As String()` / `As Integer()` stay array
            // returns. Dropping them made `As Integer()` a scalar Integer and
            // hid typed-array returns from GDScript callers.
            if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                advance();
                if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    advance();
                    parsed_return_type += "()";
                }
            }
        }
    }

    String implements_interface;
    String implements_member;
    if (!is_at_end() && (peek().type == VisualGasicTokenizer::TOKEN_KEYWORD || peek().type == VisualGasicTokenizer::TOKEN_IDENTIFIER)
        && String(peek().value).nocasecmp_to("Implements") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            implements_interface = peek().value;
            advance();
            if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && String(peek().value) == ".") {
                advance();
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    implements_member = peek().value;
                    advance();
                }
            }
        }
    }

    // Skip any remaining tokens to the end of the declaration line.
    while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
          current_pos++;
    }

    SubDefinition* sub = static_cast<SubDefinition*>(register_node(new SubDefinition()));
    sub->line = start_token.line;
    sub->name = name;
    sub->type = is_function ? SubDefinition::TYPE_FUNCTION : SubDefinition::TYPE_SUB;
    sub->parameters = parameters;
    // Only Functions carry a return type (a Sub's stray `As` was warned + ignored).
    if (is_function) sub->return_type = parsed_return_type;
    sub->implements_interface = implements_interface;
    sub->implements_member = implements_member;

    // Body
    while (!is_at_end() && error_count < MAX_ERRORS) {
        VisualGasicTokenizer::Token t = peek();

        // Skip error tokens in Sub/Function body to prevent crashes
        if (t.type == VisualGasicTokenizer::TOKEN_ERROR) {
            error("Unexpected character in " + String(is_function ? "Function" : "Sub") + " " + name + ": " + String(t.value));
            synchronize();
            continue;
        }

        if ((t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER || t.type == VisualGasicTokenizer::TOKEN_KEYWORD) && String(t.value).nocasecmp_to("End") == 0) {
           VisualGasicTokenizer::Token next = peek(1);
           String end_type = next.value;
           
           if ((is_function && end_type.nocasecmp_to("Function") == 0) || (!is_function && end_type.nocasecmp_to("Sub") == 0)) {
               sub->end_line = t.line;
               current_pos += 2; // Eat End Sub/Function
               break;
           }
        }
        
        Statement* stmt = parse_statement();
        if (stmt) {
            sub->statements.push_back(stmt);
            unregister_node(stmt);
                    } else {
            current_pos++; // Skip unknown token to avoid infinite loop
        }
    }

	if (error_count > procedure_error_count) {
		unregister_node(sub);
		delete sub;
		return nullptr;
	}
    return sub;
}

// Helper declaration
bool VisualGasicParser::declares_procedure(const String &p_name) const {
    for (int i = 0; i + 1 < tokens.size(); i++) {
        const String kind = String(tokens[i].value).to_lower();
        if ((kind == "sub" || kind == "function") && String(tokens[i + 1].value).nocasecmp_to(p_name) == 0) {
            return true;
        }
    }
    return false;
}

RaiseEventStatement* VisualGasicParser::parse_raise_event() {
    RaiseEventStatement* stmt = static_cast<RaiseEventStatement*>(register_node(new RaiseEventStatement()));
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected event name after RaiseEvent");
        return stmt;
    }
    stmt->expression_name = advance().value;
    
    // Check for arguments (Optional parens in VB sometimes, but let's assume standard call style)
    // RaiseEvent EventName(Arg, Arg)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance();
        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
             while (true) {
                 ExpressionNode* arg = parse_expression();
                 if (arg) {
                     stmt->arguments.push_back(arg);
                     unregister_node(arg);
                 }
                
                 if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                     advance();
                 } else {
                     break;
                 }
             }
        }
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
    }
    
    return stmt;
}

EventDefinition* VisualGasicParser::parse_event() {
    // Event MyEvent(ByVal x As Integer)
    advance(); // consumes Event
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected identifier for Event");
        return nullptr;
    }
    
    EventDefinition* evt = static_cast<EventDefinition*>(register_node(new EventDefinition()));
    evt->name = advance().value;
    
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance();
        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
            while (true) {
                // Parse Arg
                // ByVal/ByRef optional
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                     String kw = String(peek().value).to_lower();
                     if (kw == "byval" || kw == "byref") advance();
                }
                
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                    String arg_name = advance().value;
                    evt->arguments.push_back(arg_name);
                    
                     // As Type?
                    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "as") {
                        advance();
                        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                             String type_name = advance().value;
                             evt->argument_types.push_back(type_name);
                        } else {
                             evt->argument_types.push_back("Variant");
                        }
                    } else {
                        evt->argument_types.push_back("Variant"); // Default type
                    }
                }
                
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                } else {
                    break;
                }
            }
        }
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
    }
    return evt;
}

Statement* VisualGasicParser::try_parse_qb_graphics() {
    VisualGasicTokenizer::Token t = peek();
    if (t.type != VisualGasicTokenizer::TOKEN_IDENTIFIER && t.type != VisualGasicTokenizer::TOKEN_KEYWORD) {
        return nullptr;
    }
    if (current_pos + 1 >= (int)tokens.size()) {
        return nullptr;
    }
    String name = String(t.value).to_lower();
    bool is_screen = name == "screen";
    bool is_pset = name == "pset";
    bool is_paint = name == "paint";
    bool is_play = name == "play";
    bool is_circle = name == "circle";
    bool is_line = name == "line";
    bool is_get = name == "get";
    bool is_put = name == "put";
    bool is_palette = name == "palette";
    bool is_pcopy = name == "pcopy";
    bool is_locate = name == "locate";
    bool is_color = name == "color";
    bool is_sound = name == "sound";
    bool is_beep = name == "beep";
    bool is_draw = name == "draw";
    bool is_view = name == "view";
    bool is_window = name == "window";
    bool is_wait = name == "wait";
    bool is_scroll = name == "scroll";
    bool is_qb64s = name == "_dest" || name == "_source" || name == "_freeimage" || name == "_display"
        || name == "_textat" || name == "_putimage" || name == "_sndplay" || name == "_sndstop" || name == "_sndclose";
    if (is_qb64s) {
        advance();
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = String(t.value);
        if (name == "_display" || name == "_textat") {
            if (name == "_textat") {
                if (!match(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                    error("Expected ( after _TEXTAT");
                    return cs;
                }
                auto take = [&](ExpressionNode *e) {
                    if (!e) {
                        return;
                    }
                    unregister_node(e);
                    cs->arguments.push_back(e);
                };
                do {
                    take(parse_expression());
                } while (match(VisualGasicTokenizer::TOKEN_COMMA));
                if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    error("Expected ) after _TEXTAT arguments");
                }
            }
            return cs;
        }
        if (name == "_putimage") {
            if (!match(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                error("Expected ( after _PUTIMAGE");
                return cs;
            }
            ExpressionNode* x = parse_expression();
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
            ExpressionNode* y = parse_expression();
            if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                error("Expected )");
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
            ExpressionNode* src = parse_expression();
            auto take = [&](ExpressionNode* e) {
                if (!e) return;
                unregister_node(e);
                cs->arguments.push_back(e);
            };
            take(x); take(y); take(src);
            return cs;
        }
        ExpressionNode* arg = parse_expression();
        if (arg) {
            unregister_node(arg);
            cs->arguments.push_back(arg);
        }
        return cs;
    }
    if (!is_screen && !is_pset && !is_paint && !is_play && !is_circle && !is_line && !is_get && !is_put
        && !is_palette && !is_pcopy && !is_locate && !is_color && !is_sound && !is_beep && !is_draw
        && !is_view && !is_window && !is_wait && !is_scroll) {
        return nullptr;
    }

    VisualGasicTokenizer::Token next = tokens[current_pos + 1];
    auto is_op = [](const VisualGasicTokenizer::Token &tk, const char *op) {
        return tk.type == VisualGasicTokenizer::TOKEN_OPERATOR && String(tk.value) == op;
    };
    auto at_end = [&]() {
        return check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF) || check(VisualGasicTokenizer::TOKEN_COLON);
    };
    auto is_box = [&]() {
        if (peek().type != VisualGasicTokenizer::TOKEN_IDENTIFIER && peek().type != VisualGasicTokenizer::TOKEN_KEYWORD) {
            return false;
        }
        String s = String(peek().value).to_lower();
        return s == "b" || s == "bf";
    };

    // Keep existing forms: Screen.Width, Line Input, Get # / Put #, PSet x, y.
    if (is_op(next, ".") || is_op(next, "=") || next.type == VisualGasicTokenizer::TOKEN_COLON) {
        return nullptr;
    }
    if (is_line) {
        bool line_step = (next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER || next.type == VisualGasicTokenizer::TOKEN_KEYWORD)
            && String(next.value).to_lower() == "step";
        bool line_cont = is_op(next, "-");
        if (!line_step && !line_cont && next.type != VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
            return nullptr;
        }
    }
    if ((is_paint || is_circle || is_get || is_put) && next.type != VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
        return nullptr;
    }
    if (is_pset) {
        // Accept classic QB `PSet (x, y)[, c]`, STEP form, and bare `PSet x, y[, c]`
        // (Narcea / AI scaffolds often omit the parentheses).
        bool step = (next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER || next.type == VisualGasicTokenizer::TOKEN_KEYWORD)
            && String(next.value).to_lower() == "step";
        bool expr_start = next.type == VisualGasicTokenizer::TOKEN_LITERAL_INTEGER
            || next.type == VisualGasicTokenizer::TOKEN_LITERAL_FLOAT
            || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER
            || next.type == VisualGasicTokenizer::TOKEN_KEYWORD
            || next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN
            || is_op(next, "-");
        if (!step && !expr_start) {
            return nullptr;
        }
    }
    if (is_color && next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
        return nullptr;
    }
    if (is_draw) {
        bool ok = next.type == VisualGasicTokenizer::TOKEN_LITERAL_STRING
            || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER
            || next.type == VisualGasicTokenizer::TOKEN_KEYWORD
            || next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN;
        if (!ok) {
            return nullptr;
        }
    }
    if (is_play) {
        bool expr_start = next.type == VisualGasicTokenizer::TOKEN_LITERAL_STRING
            || next.type == VisualGasicTokenizer::TOKEN_LITERAL_INTEGER
            || next.type == VisualGasicTokenizer::TOKEN_LITERAL_FLOAT
            || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER
            || next.type == VisualGasicTokenizer::TOKEN_KEYWORD
            || next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN
            || is_op(next, "-");
        if (!expr_start) {
            return nullptr;
        }
    }
    if (is_screen) {
        bool expr_start = next.type == VisualGasicTokenizer::TOKEN_LITERAL_INTEGER
            || next.type == VisualGasicTokenizer::TOKEN_LITERAL_FLOAT
            || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER
            || next.type == VisualGasicTokenizer::TOKEN_KEYWORD
            || next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN
            || is_op(next, "-");
        if (!expr_start) {
            return nullptr;
        }
    }

    auto lit_int = [&](int v) -> ExpressionNode* {
        LiteralNode* n = static_cast<LiteralNode*>(register_node(new LiteralNode()));
        n->value = v;
        return n;
    };
    auto lit_str = [&](const String &v) -> ExpressionNode* {
        LiteralNode* n = static_cast<LiteralNode*>(register_node(new LiteralNode()));
        n->value = v;
        return n;
    };
    auto take = [&](CallStatement* cs, ExpressionNode* e) {
        if (!e) return;
        unregister_node(e);
        cs->arguments.push_back(e);
    };
    auto drop = [&](ExpressionNode* e) {
        if (!e) return;
        unregister_node(e);
        delete e;
    };
    auto parse_point = [&](ExpressionNode*& x, ExpressionNode*& y) -> bool {
        if (!match(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
            error("Expected (");
            return false;
        }
        x = parse_expression();
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
        y = parse_expression();
        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
            error("Expected )");
            return false;
        }
        return x && y;
    };
    // Bare `x, y` point — AI scaffolds often emit `PSet x, y, c` without parens.
    // Keep separate from parse_point so Line (x1,y1)-(x2,y2) is unchanged.
    auto parse_point_bare = [&](ExpressionNode*& x, ExpressionNode*& y) -> bool {
        x = parse_expression();
        if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
            return false;
        }
        advance();
        y = parse_expression();
        return x && y;
    };

    advance(); // command name

    if (is_screen) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbScreen";
        take(cs, parse_expression());
        for (int slot = 0; slot < 3; slot++) {
            if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
                break;
            }
            advance();
            if (at_end() || check(VisualGasicTokenizer::TOKEN_COMMA)) {
                take(cs, lit_int(-1));
                continue;
            }
            take(cs, parse_expression());
        }
        return cs;
    }

    if (is_beep || is_wait) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = is_beep ? "QbBeep" : "QbWait";
        while (!at_end() && !check(VisualGasicTokenizer::TOKEN_COMMENT)) {
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                continue;
            }
            drop(parse_expression());
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
            } else {
                break;
            }
        }
        return cs;
    }

    if (is_sound || is_pcopy || is_locate || is_color) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        if (is_sound) cs->method_name = "QbSound";
        else if (is_pcopy) cs->method_name = "QbPCopy";
        else if (is_locate) cs->method_name = "QbLocate";
        else cs->method_name = "QbColorStmt"; // "QbColor" would collide with QBColor()
        take(cs, parse_expression());
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            if (!at_end()) take(cs, parse_expression());
        }
        return cs;
    }

    if (is_palette) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        bool using_kw = (peek().type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek().type == VisualGasicTokenizer::TOKEN_KEYWORD)
            && String(peek().value).to_lower() == "using";
        if (at_end()) {
            cs->method_name = "QbPaletteReset";
            return cs;
        }
        if (using_kw) {
            advance();
            cs->method_name = "QbPaletteUsing";
            take(cs, parse_expression());
            return cs;
        }
        cs->method_name = "QbPalette";
        take(cs, parse_expression());
        // PALETTE index, color&   or   PALETTE index, r, g, b
        for (int extra = 0; extra < 3 && check(VisualGasicTokenizer::TOKEN_COMMA); extra++) {
            advance();
            if (at_end()) {
                break;
            }
            take(cs, parse_expression());
        }
        return cs;
    }

    if (is_draw) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbDraw";
        take(cs, parse_expression());
        return cs;
    }

    if (is_scroll) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbScroll";
        if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
            ExpressionNode* x1 = nullptr;
            ExpressionNode* y1 = nullptr;
            if (!parse_point(x1, y1)) {
                drop(x1); drop(y1);
                return nullptr;
            }
            if (!is_op(peek(), "-")) {
                error("Expected -( after Scroll point");
                drop(x1); drop(y1);
                return nullptr;
            }
            advance();
            ExpressionNode* x2 = nullptr;
            ExpressionNode* y2 = nullptr;
            if (!parse_point(x2, y2)) {
                drop(x1); drop(y1); drop(x2); drop(y2);
                return nullptr;
            }
            take(cs, x1); take(cs, y1); take(cs, x2); take(cs, y2);
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                take(cs, parse_expression());
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                take(cs, parse_expression());
            }
            return cs;
        }
        take(cs, parse_expression());
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            take(cs, parse_expression());
        }
        return cs;
    }

    if (is_view || is_window) {
        bool screen_flag = false;
        if ((peek().type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek().type == VisualGasicTokenizer::TOKEN_KEYWORD)
            && String(peek().value).to_lower() == "screen") {
            screen_flag = true;
            advance();
        }
        if (at_end()) {
            CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
            cs->method_name = is_view ? "QbViewReset" : "QbWindowReset";
            return cs;
        }
        ExpressionNode* x1 = nullptr;
        ExpressionNode* y1 = nullptr;
        if (!parse_point(x1, y1)) {
            drop(x1); drop(y1);
            return nullptr;
        }
        if (!is_op(peek(), "-")) {
            error("Expected -( after point");
            drop(x1); drop(y1);
            return nullptr;
        }
        advance();
        ExpressionNode* x2 = nullptr;
        ExpressionNode* y2 = nullptr;
        if (!parse_point(x2, y2)) {
            drop(x1); drop(y1); drop(x2); drop(y2);
            return nullptr;
        }
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = is_view ? "QbView" : "QbWindow";
        take(cs, x1); take(cs, y1); take(cs, x2); take(cs, y2);
        if (is_window) {
            take(cs, lit_int(screen_flag ? 1 : 0));
        } else if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            if (!at_end() && !check(VisualGasicTokenizer::TOKEN_COMMA)) {
                take(cs, parse_expression());
            } else {
                take(cs, lit_int(-1));
            }
        }
        return cs;
    }

    if (is_play) {
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbPlay";
        take(cs, parse_expression());
        return cs;
    }

    auto is_step_tok = [&]() {
        return (peek().type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek().type == VisualGasicTokenizer::TOKEN_KEYWORD)
            && String(peek().value).to_lower() == "step";
    };
    bool step1 = false;
    bool missing_start = false;
    if ((is_pset || is_line) && is_step_tok()) {
        step1 = true;
        advance();
    }
    ExpressionNode* x1 = nullptr;
    ExpressionNode* y1 = nullptr;
    if (is_line && is_op(peek(), "-")) {
        missing_start = true;
        x1 = lit_int(0);
        y1 = lit_int(0);
        advance();
    } else if (is_pset || is_paint) {
        // Prefer (x, y); fall back to bare x, y for AI-generated PSet/Paint.
        if (peek().type == VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
            if (!parse_point(x1, y1)) {
                drop(x1);
                drop(y1);
                return nullptr;
            }
        } else if (!parse_point_bare(x1, y1)) {
            drop(x1);
            drop(y1);
            return nullptr;
        }
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = is_pset ? "QbPset" : "QbPaint";
        take(cs, x1);
        take(cs, y1);
        ExpressionNode* color = nullptr;
        ExpressionNode* border = nullptr;
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            if (!at_end()) color = parse_expression();
            if (is_paint && check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                if (!at_end()) border = parse_expression();
            }
        }
        take(cs, color ? color : lit_int(-1));
        if (is_paint) take(cs, border ? border : lit_int(-1));
        if (is_pset) take(cs, lit_int(step1 ? 1 : 0));
        return cs;
    } else if (!parse_point(x1, y1)) {
        drop(x1);
        drop(y1);
        return nullptr;
    }

    if (is_circle) {
        if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
            error("Expected , after Circle point");
            drop(x1);
            drop(y1);
            return nullptr;
        }
        advance();
        ExpressionNode* radius = parse_expression();
        ExpressionNode* color = nullptr;
        ExpressionNode* start = nullptr;
        ExpressionNode* endang = nullptr;
        ExpressionNode* aspect = nullptr;
        bool filled = false;
        auto take_opt = [&](ExpressionNode*& slot) {
            if (at_end()) return;
            if ((peek().type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek().type == VisualGasicTokenizer::TOKEN_KEYWORD)
                && String(peek().value).to_lower() == "f") {
                filled = true;
                advance();
                return;
            }
            if (!slot) slot = parse_expression();
            else drop(parse_expression());
        };
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            if (!at_end() && !check(VisualGasicTokenizer::TOKEN_COMMA)) color = parse_expression();
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                if (!check(VisualGasicTokenizer::TOKEN_COMMA)) take_opt(start);
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                if (!check(VisualGasicTokenizer::TOKEN_COMMA)) take_opt(endang);
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                if (!at_end()) take_opt(aspect);
            }
        }
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbCircle";
        take(cs, x1);
        take(cs, y1);
        take(cs, radius);
        take(cs, color ? color : lit_int(-1));
        take(cs, start ? start : lit_int(-1000000000));
        take(cs, endang ? endang : lit_int(-1000000000));
        take(cs, aspect ? aspect : lit_int(0));
        take(cs, lit_int(filled ? 1 : 0));
        return cs;
    }

    // LINE / GET / PUT : (x1,y1)-(x2,y2) or PUT (x,y), array
    if (is_line || is_get) {
        if (!missing_start) {
            if (!is_op(peek(), "-")) {
                error("Expected -( after point");
                drop(x1);
                drop(y1);
                return nullptr;
            }
            advance(); // -
        }
        bool step2 = false;
        if (is_line && is_step_tok()) {
            step2 = true;
            advance();
        }
        ExpressionNode* x2 = nullptr;
        ExpressionNode* y2 = nullptr;
        if (!parse_point(x2, y2)) {
            drop(x1); drop(y1); drop(x2); drop(y2);
            return nullptr;
        }
        if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
            // LINE color is optional. GET always needs the destination array.
            if (is_line) {
                CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
                cs->method_name = "QbLine";
                take(cs, x1); take(cs, y1); take(cs, x2); take(cs, y2);
                take(cs, lit_int(-1));
                take(cs, lit_str(""));
                int flags = (step1 ? 1 : 0) | (step2 ? 2 : 0) | (missing_start ? 4 : 0);
                take(cs, lit_int(flags));
                return cs;
            }
            error("Expected , array after Get");
            drop(x1); drop(y1); drop(x2); drop(y2);
            return nullptr;
        }
        advance(); // comma
        if (is_get) {
            ExpressionNode* dest = parse_expression();
            if (!dest) {
                drop(x1); drop(y1); drop(x2); drop(y2);
                return nullptr;
            }
            AssignmentStatement* asg = static_cast<AssignmentStatement*>(register_node(new AssignmentStatement()));
            unregister_node(dest);
            asg->target = dest;
            CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
            call->method_name = "QbGet";
            auto take_call = [&](ExpressionNode* e) {
                if (!e) return;
                unregister_node(e);
                call->arguments.push_back(e);
            };
            take_call(x1); take_call(y1); take_call(x2); take_call(y2);
            unregister_node(call);
            asg->value = call;
            return asg;
        }
        // LINE color and optional B/BF
        ExpressionNode* color = nullptr;
        String style = "";
        if (is_box()) {
            style = String(peek().value).to_upper();
            advance();
        } else if (!at_end()) {
            color = parse_expression();
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                if (is_box()) {
                    style = String(peek().value).to_upper();
                    advance();
                }
            }
        }
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbLine";
        take(cs, x1); take(cs, y1); take(cs, x2); take(cs, y2);
        take(cs, color ? color : lit_int(-1));
        take(cs, lit_str(style));
        int flags = (step1 ? 1 : 0) | (step2 ? 2 : 0) | (missing_start ? 4 : 0);
        take(cs, lit_int(flags));
        return cs;
    }

    if (is_put) {
        if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
            error("Expected , array after Put");
            drop(x1);
            drop(y1);
            return nullptr;
        }
        advance();
        ExpressionNode* src = parse_expression();
        String action = "XOR";
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            if (peek().type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek().type == VisualGasicTokenizer::TOKEN_KEYWORD) {
                action = String(peek().value).to_upper();
                advance();
            }
        }
        CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
        cs->method_name = "QbPut";
        take(cs, x1);
        take(cs, y1);
        take(cs, src);
        take(cs, lit_str(action));
        return cs;
    }

    return nullptr;
}

Statement* VisualGasicParser::parse_statement() {
    // Bail early if too many errors — prevents cascade crashes
    if (error_count >= MAX_ERRORS) return nullptr;

    if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) {
        return nullptr;
    }

    // A leading colon is an empty statement (classic VB allows "a=1: :b=2" and
    // a trailing colon before newline). Without this, the colon token falls
    // through to parse_assignment_or_call()'s unconditional "String name =
    // peek().value; advance();" head-parsing branch, which blindly treats the
    // colon's literal value (":") as an identifier name and consumes it as a
    // bogus zero-arg call/variable -- silently swallowing the colon AND
    // desynchronizing the rest of the statement list, causing every
    // subsequent colon-joined statement on the line to be dropped (each
    // stray leftover token then gets silently skipped one-by-one by the
    // caller's "unknown token" fallback with no error reported).
    // Deliberately do NOT advance here (same convention as the NEWLINE/EOF
    // check above) -- callers' own loops are responsible for consuming the
    // colon (either via an explicit colon-loop, or their generic "skip one
    // token on null" fallback).
    if (check(VisualGasicTokenizer::TOKEN_COLON)) {
        return nullptr;
    }

    // Skip TOKEN_ERROR tokens that slipped past _reload() — prevents segfault
    if (peek().type == VisualGasicTokenizer::TOKEN_ERROR) {
        error("Unexpected character: " + String(peek().value));
        synchronize();
        return nullptr;
    }
    
    VisualGasicTokenizer::Token t = peek();
    int statement_line = t.line; // Capture line number for debug support
    // UtilityFunctions::print("ParseStmt Token: ", t.value, " Type: ", t.type);

    if (t.type == VisualGasicTokenizer::TOKEN_COMMENT) {
        advance();
        return nullptr;
    }
    
    String val = t.value.operator String().to_lower();

	if ((val == "sub" || val == "function") &&
			(peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD)) {
		error("Nested procedure declarations are not allowed");
		while (!is_at_end() && !check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_COLON)) advance();
		return nullptr;
	}

    // Helper lambda to set line number on statement before returning
    auto set_line = [statement_line](Statement* s) -> Statement* {
        if (s) s->line = statement_line;
        return s;
    };

    // QuickBASIC graphics. Declined forms fall through: Screen.Width,
    // Line Input, and Get # / Put #.
    if (Statement *qb = try_parse_qb_graphics()) {
        return set_line(qb);
    }

    // Only treat reserved words as statements when the tokenizer classified them as KEYWORD.
    // <Flags> attribute for Enum (statement-level)
    if (t.type == VisualGasicTokenizer::TOKEN_OPERATOR && String(t.value) == "<") {
        if (current_pos + 2 < (int)tokens.size() &&
            String(tokens[current_pos + 1].value).nocasecmp_to("Flags") == 0 &&
            String(tokens[current_pos + 2].value) == ">") {
            advance(); // <
            advance(); // Flags
            advance(); // >
            while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("enum") == 0) {
                parse_enum(true);
            }
            return nullptr;
        }
    }

    if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD) {
        if (val == "enum") {
            parse_enum();
            return nullptr; // Enum is a definition, not a statement
        }
        if (val == "print") {
            return set_line(parse_print());
        }
        if (val == "open") return set_line(parse_open());
        if (val == "close") return set_line(parse_close());
        if (val == "seek") return set_line(parse_seek());
        if (val == "kill") return set_line(parse_kill());
        if (val == "name") return set_line(parse_name());
        if (val == "try") return set_line(parse_try());
        if (val == "write") return set_line(parse_write());
        // ── v3.3.0: Swap, Get#, Put#, Module, Assert ──
        if (val == "assert") {
            advance(); // Eat Assert
            CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
            cs->method_name = "Assert";
            { ExpressionNode* _t = parse_expression(); cs->arguments.push_back(_t); unregister_node(_t); }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                ExpressionNode* _t = parse_expression();
                cs->arguments.push_back(_t); unregister_node(_t);
            }
            return set_line(cs);
        }
        if (val == "swap") {
            advance(); // Eat Swap
            SwapStatement* swp = static_cast<SwapStatement*>(register_node(new SwapStatement()));
            { ExpressionNode* _t = parse_expression(); swp->left = _t; unregister_node(_t); }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
            { ExpressionNode* _t = parse_expression(); swp->right = _t; unregister_node(_t); }
            return set_line(swp);
        }
        if (val == "get") {
            // Get #filenum, [recno], var
            if (current_pos + 1 < tokens.size() && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_OPERATOR && String(tokens[current_pos + 1].value) == "#") {
                advance(); // Eat Get
                advance(); // Eat #
                GetFileStatement* gfs = static_cast<GetFileStatement*>(register_node(new GetFileStatement()));
                { ExpressionNode* _t = parse_expression(); gfs->file_number = _t; unregister_node(_t); }
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                    // Optional record number (can be empty: Get #1, , x)
                    if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
                        ExpressionNode* _t = parse_expression(); gfs->record_number = _t; unregister_node(_t);
                    }
                }
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
                { ExpressionNode* _t = parse_expression(); gfs->variable = _t; unregister_node(_t); }
                return set_line(gfs);
            }
            // Otherwise fall through to property Get in class context
        }
        if (val == "put") {
            // Put #filenum, [recno], expr
            if (current_pos + 1 < tokens.size() && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_OPERATOR && String(tokens[current_pos + 1].value) == "#") {
                advance(); // Eat Put
                advance(); // Eat #
                PutFileStatement* pfs = static_cast<PutFileStatement*>(register_node(new PutFileStatement()));
                { ExpressionNode* _t = parse_expression(); pfs->file_number = _t; unregister_node(_t); }
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                    if (!check(VisualGasicTokenizer::TOKEN_COMMA)) {
                        ExpressionNode* _t = parse_expression(); pfs->record_number = _t; unregister_node(_t);
                    }
                }
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
                { ExpressionNode* _t = parse_expression(); pfs->expression = _t; unregister_node(_t); }
                return set_line(pfs);
            }
        }
        if (val == "module") {
            advance(); // Eat Module
            ModuleStatement* mod = static_cast<ModuleStatement*>(register_node(new ModuleStatement()));
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                mod->module_name = peek().value;
                advance();
            }
            // Parse module body until End Module
            while (!is_at_end()) {
                while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("End") == 0) {
                    if (current_pos + 1 < tokens.size() && String(tokens[current_pos + 1].value).nocasecmp_to("Module") == 0) {
                        advance(); advance(); // Eat End Module
                        break;
                    }
                }
                Statement* s = parse_statement();
                if (s) { unregister_node(s); }
            }
            return set_line(mod);
        }
        if (val == "input") {
            // Check if this is Godot's Input singleton (Input.xxx) rather than VB Input statement
            if (current_pos + 1 < tokens.size() && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_OPERATOR && tokens[current_pos + 1].value == ".") {
                // Input.property or Input.method() — treat as identifier, fall through to assignment/call
                return set_line(parse_assignment_or_call());
            }
            return set_line(parse_input(false));
        }
        if (val == "line") {
            advance();
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("input") == 0) {
                 return set_line(parse_input(true));
            }
            // Not "Line Input" — treat as VB6-style Line drawing command.
            // Back up so parse_assignment_or_call sees "Line" as the method name.
            current_pos--;
            return set_line(parse_assignment_or_call());
        }
        // VB6-style Circle and Point commands — treat as function calls
        if (val == "circle" || val == "point" || val == "savepicture") {
            current_pos--;
            return set_line(parse_assignment_or_call());
        }
        // VB6 "Error n" statement — raises runtime error with the given number.
        // `error` is also a common identifier (`error.Text`, `error = x`). Treat
        // those forms as a variable/call so member access is not parsed as a
        // leading-dot With expression with a null base.
        if (val == "error") {
            const VisualGasicTokenizer::Token next = peek(1);
            const bool identifier_use =
                    next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN ||
                    (next.type == VisualGasicTokenizer::TOKEN_OPERATOR &&
                            (next.value == "." || next.value == "=" || next.value == "("));
            if (identifier_use) {
                return set_line(parse_assignment_or_call());
            }
            advance();
            // Check if this is the standalone "Error <expr>" statement (not part of "On Error")
            if (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF)) {
                // Parse the error number expression
                ExpressionNode* err_expr = parse_expression();
                CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
                cs->method_name = "Error";
                cs->arguments.push_back(err_expr);
                if (err_expr) unregister_node(err_expr);
                return set_line(cs);
            }
            // "Error" on its own — treat as call with no args
            CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
            cs->method_name = "Error";
            return set_line(cs);
        }
        // VB6 "Reset" statement — close all open files
        if (val == "reset") {
            advance();
            CallStatement* cs = static_cast<CallStatement*>(register_node(new CallStatement()));
            cs->method_name = "Reset";
            return set_line(cs);
        }

        if (val == "var") {
             return set_line(parse_dim()); // Helper alias for Var -> Dim
        }

        // Handle Dim with possible comma-separated declarations
        // Dim a, b, c As Integer - VB6 style: only c is Integer, a and b are Variant
        // Dim x As Integer, y As String - each has its own type
        if (val == "dim") {
            // We need to handle this specially to return all the DimStatements
            // Use the pending_dim_statements vector to store extras
            return set_line(parse_dim());
        }
        if (val == "let") {
            advance(); // Eat Let
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                int save = current_pos;
                advance(); // peek past identifier
                bool is_decl = check(VisualGasicTokenizer::TOKEN_KEYWORD) &&
                    String(peek().value).nocasecmp_to("As") == 0;
                bool is_assign = check(VisualGasicTokenizer::TOKEN_OPERATOR) &&
                    String(peek().value) == "=";
                current_pos = save;
                if (is_decl) {
                    return set_line(parse_dim(true, true));
                }
                if (is_assign) {
                    String var_name = peek().value;
                    advance(); // name
                    advance(); // =
                    VariableNode *var = static_cast<VariableNode *>(register_node(new VariableNode()));
                    var->name = var_name;
                    AssignmentStatement *asgn = static_cast<AssignmentStatement *>(register_node(new AssignmentStatement()));
                    asgn->target = var;
                    ExpressionNode *rhs = parse_expression();
                    if (rhs) {
                        asgn->value = rhs;
                        unregister_node(rhs);
                    }
                    unregister_node(var);
                    return set_line(asgn);
                }
            }
            UtilityFunctions::print("Parser Error: Expected identifier and As or = after Let");
            while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                advance();
            }
            return nullptr;
        }
        if (val == "static") {
            DimStatement* ds = parse_dim();
            if (ds) ds->is_static = true;
            return set_line(ds);
        }
        if (val == "const") return set_line(parse_const());
        if (val == "pass") {
            advance();
            return set_line(static_cast<PassStatement*>(register_node(new PassStatement())));
        }
        if (val == "doevents") {
            advance();
            return set_line(static_cast<DoEventsStatement*>(register_node(new DoEventsStatement())));
        }
        if (val == "stop") {
            advance();
            return set_line(static_cast<StopStatement*>(register_node(new StopStatement())));
        }
        if (val == "data") {
            // "data" is also a very common variable name (e.g. "data = BitAnd(data, 255)").
            // Only treat it as the classic BASIC Data-statement keyword when it isn't
            // immediately followed by an assignment/call/member-access token; otherwise
            // fall through to the generic identifier-based assignment/call parsing below.
            VisualGasicTokenizer::Token next = peek(1);
            bool looks_like_identifier_use =
                (next.type == VisualGasicTokenizer::TOKEN_OPERATOR && String(next.value) == "=") ||
                next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN ||
                (next.type == VisualGasicTokenizer::TOKEN_OPERATOR && String(next.value) == ".");
            if (!looks_like_identifier_use) {
                return set_line(parse_data());
            }
        }
        if (val == "datafile") return set_line(parse_data_file());
        if (val == "loaddata") return set_line(parse_load_data());
        if (val == "read") return set_line(parse_read());
        if (val == "restore") return set_line(parse_restore());
        if (val == "cleardata") return set_line(parse_clear_data());
        if (val == "datafromstring") return set_line(parse_data_from_string());
        if (val == "if") return set_line(parse_if());
        if (val == "for") return set_line(parse_for());
        if (val == "while") return set_line(parse_while());
        if (val == "do") return set_line(parse_do());
        if (val == "oscillate") return set_line(parse_oscillate());
        if (val == "repeat") return set_line(parse_repeat());
        if (val == "cycle") return set_line(parse_cycle());
        if (val == "every") return set_line(parse_every());
        if (val == "tween") return set_line(parse_tween());
        if (val == "select") {
            // Peek ahead: "Select Match" → pattern matching, "Select Case" → normal select
            if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD || peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER) {
                String next_kw = String(peek(1).value).to_lower();
                if (next_kw == "match") {
                    advance(); // consume "select"
                    advance(); // consume "match"
                    return set_line(parse_pattern_match());
                }
            }
            return set_line(parse_select());
        }
        if (val == "exit") return set_line(parse_exit());
        if (val == "redim") return set_line(parse_redim());
        if (val == "erase") return set_line(parse_erase());
        if (val == "with") return set_line(parse_with());
        if (val == "return") return set_line(parse_return());
        if (val == "continue") return set_line(parse_continue());
        if (val == "raise" || val == "throw") {
            return set_line(parse_raise());
        }
        if (val == "whenever") {
            return set_line(parse_whenever());
        }
        
        // Multitasking keywords - async/await/task/parallel
        if (val == "async") {
            advance(); // consume "async"
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && (String(peek().value).nocasecmp_to("sub") == 0 || String(peek().value).nocasecmp_to("function") == 0)) {
                return set_line(parse_async_function());
            }
            error("Expected 'Sub' or 'Function' after 'Async'");
            return nullptr;
        }
        if (val == "await") {
            return set_line(parse_await());
        }
        if (val == "task" || val == "thread") {
            // Task.Run / Task Run / Task Wait stay statements. A variable
            // named task (task = 4, task.Field) falls through like Data.
            VisualGasicTokenizer::Token next = peek(1);
            bool dotted = next.type == VisualGasicTokenizer::TOKEN_OPERATOR && String(next.value) == ".";
            String next_val = String(next.value).to_lower();
            bool task_stmt = dotted || next_val == "run" || next_val == "wait" ||
                    next_val == "waitall" || next_val == "waitany";
            if (task_stmt) {
                advance(); // consume "task" or "thread" (Thread is an alias for Task)
                // Handle both "Task Run" and "Task.Run" syntax
                if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && String(peek().value) == ".") {
                    advance(); // consume "."
                }
                next_val = String(peek().value).to_lower();
                if (next_val == "run") {
                    advance(); // consume "run"
                    return set_line(parse_task_run());
                } else if (next_val == "wait" || next_val == "waitall" || next_val == "waitany") {
                    return set_line(parse_task_wait());
                }
                error("Expected 'Run', 'Wait', 'WaitAll', or 'WaitAny' after 'Task'/'Thread'");
                return nullptr;
            }
        }
        if (val == "lock") {
            advance(); // consume "lock"
            return set_line(static_cast<Statement*>(register_node(new LockStatement())));
        }
        if (val == "unlock") {
            advance(); // consume "unlock"
            return set_line(static_cast<Statement*>(register_node(new UnlockStatement())));
        }
        if (val == "parallel") {
            advance(); // consume "parallel" 
            String next_val = String(peek().value).to_lower();
            if (next_val == "for") {
                advance(); // consume "for"
                return set_line(parse_parallel_for());
            } else if (next_val == "section") {
                advance(); // consume "section"
                return set_line(parse_parallel_section());
            }
            error("Expected 'For' or 'Section' after 'Parallel'");
            return nullptr;
        }
        
        // Advanced features - Select Match / Select Case
        if (val == "select") {
            advance(); // consume "select"
            String next_val = String(peek().value).to_lower();
            if (next_val == "match") {
                advance(); // consume "match"
                return set_line(parse_pattern_match());
            } else {
                // Regular select case - put token back
                current_pos--;
                return set_line(parse_select());
            }
        }
        
        if (val == "suspend") {
            advance();
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("whenever") == 0) {
                advance(); // consume "whenever"
                return set_line(parse_suspend_whenever());
            }
            error("Expected 'Whenever' after 'Suspend'");
            return nullptr;
        }
        if (val == "resume") {
            // `resume` is also a common identifier (`resume.Disabled`, `resume = btn`).
            // Treat those forms as a variable/call so member access is not parsed as
            // the On Error Resume statement.
            const VisualGasicTokenizer::Token next = peek(1);
            const bool identifier_use =
                    next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN ||
                    (next.type == VisualGasicTokenizer::TOKEN_OPERATOR &&
                            (next.value == "." || next.value == "=" || next.value == "("));
            if (identifier_use) {
                return set_line(parse_assignment_or_call());
            }
            advance();
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("whenever") == 0) {
                advance(); // consume "whenever"
                return set_line(parse_resume_whenever());
            }
            // Resume Next
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Next") == 0) {
                advance();
                ResumeStatement* s = static_cast<ResumeStatement*>(register_node(new ResumeStatement()));
                s->resume_type = ResumeStatement::RESUME_NEXT;
                return set_line(s);
            }
            // Resume <label>
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                ResumeStatement* s = static_cast<ResumeStatement*>(register_node(new ResumeStatement()));
                s->resume_type = ResumeStatement::RESUME_LABEL;
                s->label_name = peek().value;
                advance();
                return set_line(s);
            }
            // Plain Resume
            {
                ResumeStatement* s = static_cast<ResumeStatement*>(register_node(new ResumeStatement()));
                s->resume_type = ResumeStatement::RESUME_PLAIN;
                return set_line(s);
            }
        }
        if (val == "raiseevent") {
            advance();
            return set_line(parse_raise_event());
        }
        
        if (val == "set") {
            advance(); // Eat Set
            // Parse assignment: Target = Value
            return set_line(parse_assignment_or_call());
        }
    }
    if (val == "using" && (peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER || peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD)
            && !declares_procedure("using")) {
        return set_line(parse_using());
    }
    // `Emit Name(...)` is RaiseEvent, unless the module has its own Emit procedure.
    if (val == "emit" && peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER && !declares_procedure("emit")) {
        advance();
        return set_line(parse_raise_event());
    }
    if (val == "goto") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String label = peek().value;
            advance();
            GotoStatement* g = static_cast<GotoStatement*>(register_node(new GotoStatement()));
            g->label_name = label;
            return set_line(g);
        } else {
            error("Expected label name after GoTo");
            synchronize();
            return nullptr;
        }
    }

    if (val == "gosub") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String label = peek().value;
            advance();
            GoSubStatement* gs = static_cast<GoSubStatement*>(register_node(new GoSubStatement()));
            gs->label_name = label;
            return set_line(gs);
        }
    }

    if (val == "implements") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String iface = peek().value;
            advance();
            ImplementsStatement* impl = static_cast<ImplementsStatement*>(register_node(new ImplementsStatement()));
            impl->interface_name = iface;
            return set_line(impl);
        }
    }

    if (val == "on") {
        advance(); // On
        bool is_error = false;
        // Check for "Error"
        if (String(peek().value).nocasecmp_to("Error") == 0) {
            advance();
            is_error = true;
        }
        
        if (is_error) {
             if (String(peek().value).nocasecmp_to("Resume") == 0) {
                 advance();
                 if (String(peek().value).nocasecmp_to("Next") == 0) {
                     advance();
                     OnErrorStatement* s = static_cast<OnErrorStatement*>(register_node(new OnErrorStatement()));
                     s->mode = OnErrorStatement::RESUME_NEXT;
                     return set_line(s);
                 }
             } else if (String(peek().value).nocasecmp_to("Goto") == 0) {
                 advance();
                 if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                     String label = peek().value;
                     advance();
                     OnErrorStatement* s = static_cast<OnErrorStatement*>(register_node(new OnErrorStatement()));
                     s->mode = OnErrorStatement::GOTO_LABEL;
                     s->label_name = label;
                     return set_line(s);
                 }
                 if (check(VisualGasicTokenizer::TOKEN_LITERAL_INTEGER)) {
                      if ((int)peek().value == 0) {
                           advance();
                           OnErrorStatement* s = static_cast<OnErrorStatement*>(register_node(new OnErrorStatement()));
                           s->mode = OnErrorStatement::GOTO_LABEL;
                           s->label_name = "";
                           return set_line(s);
                      }
                 }
             }
        } else {
            // On expr GoTo label1, label2, ... OR On expr GoSub label1, label2, ...
            // We already consumed "On" and the next token is NOT "Error"
            // Back up: we need the expression. Current token is the first token of the expression.
            ExpressionNode* idx_expr = parse_expression();
            if (idx_expr) {
                String next_kw = String(peek().value);
                if (next_kw.nocasecmp_to("GoTo") == 0 || next_kw.nocasecmp_to("Goto") == 0) {
                    advance(); // Eat GoTo
                    OnGotoStatement* ogs = static_cast<OnGotoStatement*>(register_node(new OnGotoStatement()));
                    ogs->index_expression = idx_expr;
                    unregister_node(idx_expr);
                    // Parse comma-separated labels
                    while (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF)) {
                        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                            ogs->labels.push_back(peek().value);
                            advance();
                        }
                        if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
                        else break;
                    }
                    return set_line(ogs);
                } else if (next_kw.nocasecmp_to("GoSub") == 0 || next_kw.nocasecmp_to("Gosub") == 0) {
                    advance(); // Eat GoSub
                    OnGosubStatement* oss = static_cast<OnGosubStatement*>(register_node(new OnGosubStatement()));
                    oss->index_expression = idx_expr;
                    unregister_node(idx_expr);
                    while (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF)) {
                        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                            oss->labels.push_back(peek().value);
                            advance();
                        }
                        if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
                        else break;
                    }
                    return set_line(oss);
                } else {
                    delete idx_expr;
                }
            }
        }
    }

    if (val == "call") {
        advance();
        ExpressionNode* target = nullptr;
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Me") == 0) {
            target = static_cast<ExpressionNode*>(register_node(new ExpressionNode())); target->type = ExpressionNode::ME;
            advance();
        } else if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            // Keyword procedure names are legal (`Sub line`, `Call line(...)`).
            VariableNode* v = static_cast<VariableNode*>(register_node(new VariableNode())); v->name = peek().value;
            target = v;
            advance();
        } else { return nullptr; }
        
        // Call targets can be indexed: Call fields[key].Method(...)
        // The assignment/expression parsers already accept [index]; Call must too.
        while (true) {
            if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") {
                advance();
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    MemberAccessNode* ma = static_cast<MemberAccessNode*>(register_node(new MemberAccessNode())); ma->base_object = target;
                    ma->member_name = peek().value;
                    target = ma;
                    advance();
                } else {
                    error("Expected member name after '.'");
                    break;
                }
            } else if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "[") {
                advance(); // Eat [
                ArrayAccessNode* aa = static_cast<ArrayAccessNode*>(register_node(new ArrayAccessNode()));
                aa->base = target;
                if (!check(VisualGasicTokenizer::TOKEN_OPERATOR) || peek().value != "]") {
                    ExpressionNode* idx = parse_expression();
                    if (idx) { aa->indices.push_back(idx); unregister_node(idx); }
                }
                if (!(check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "]")) {
                    error("Expected ] after array subscript");
                    target = aa;
                    break;
                }
                advance(); // Eat ]
                target = aa;
            } else {
                break;
            }
        }
        
        // Allow parens: Call Method(Args)
        bool has_parens = false;
        // Check for LPAREN
        VisualGasicTokenizer::Token next_t = peek();
        if (next_t.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
            advance(); 
            has_parens = true;
        }
        
        Vector<ExpressionNode*> args;
        Vector<String> arg_names;
        if (has_parens && check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
            advance(); // empty
        } else if (has_parens || !check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
             // Parse args
             do {
                 if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                 {
                     String aname;
                     ExpressionNode* _tmp = parse_call_argument(aname);
                     if (_tmp) {
                         args.push_back(_tmp);
                         arg_names.push_back(aname);
                         unregister_node(_tmp);
                     }
                 }
                 if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                     advance();
                 } else {
                     break;
                 }
             } while (!is_at_end());
             
             if (has_parens) {
                 if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                     advance();
                 } else {
                     error("Expected )");
                 }
             }
        }
        
        CallStatement* call_stmt = static_cast<CallStatement*>(register_node(new CallStatement()));
        if (target->type == ExpressionNode::MEMBER_ACCESS) {
            MemberAccessNode* ma = (MemberAccessNode*)target;
            call_stmt->base_object = ma->base_object;
            call_stmt->method_name = ma->member_name;
            ma->base_object = nullptr; unregister_node(ma); delete ma;
        } else if (target->type == ExpressionNode::VARIABLE) {
            call_stmt->method_name = ((VariableNode*)target)->name;
            unregister_node(target); delete target;
        } else { unregister_node(target); delete target; unregister_node(call_stmt); delete call_stmt; return nullptr; }

        call_stmt->arguments = args;
        call_stmt->argument_names = arg_names;
        // Call GetTree().Quit() — parentheses end the first call, then further
        // .Member() chains are part of the same statement. Without this, the
        // dot starts an implicit With member and Quit runs on Nothing (error 91).
        while (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") {
            advance();
            if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                error("Expected member name after '.'");
                break;
            }
            String member = peek().value;
            advance();
            CallExpression* inner = static_cast<CallExpression*>(register_node(new CallExpression()));
            inner->method_name = call_stmt->method_name;
            inner->base_object = call_stmt->base_object;
            inner->arguments = call_stmt->arguments;
            inner->argument_names = call_stmt->argument_names;
            unregister_node(inner);
            call_stmt->base_object = inner;
            call_stmt->method_name = member;
            call_stmt->arguments.clear();
            call_stmt->argument_names.clear();
            if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                advance();
                if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    do {
                        if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                        String aname;
                        ExpressionNode* arg = parse_call_argument(aname);
                        if (arg) {
                            call_stmt->arguments.push_back(arg);
                            call_stmt->argument_names.push_back(aname);
                            unregister_node(arg);
                        }
                        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                            advance();
                        } else {
                            break;
                        }
                    } while (!is_at_end());
                }
                if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    advance();
                } else {
                    error("Expected )");
                }
            }
        }
        return set_line(call_stmt);
    }
    
    if (t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) {
        // Handle Debug.Print → routes output to Immediate Window
        if (t.value.operator String().nocasecmp_to("Debug") == 0 
            && current_pos + 2 < tokens.size()
            && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_OPERATOR
            && tokens[current_pos + 1].value == "."
            && tokens[current_pos + 2].value.operator String().nocasecmp_to("Print") == 0) {
            advance(); // consume "Debug"
            advance(); // consume "."
            advance(); // consume "Print"
            PrintStatement* ps = parse_print();
            if (ps) {
                ps->is_debug = true;
                ps->line = statement_line;
            }
            return ps;
        }
        
        // ── Err.Raise → STMT_RAISE (VB6 Err.Raise Number, Source, Description) ──
        if (String(t.value).nocasecmp_to("err") == 0
            && current_pos + 2 < (int)tokens.size()
            && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_OPERATOR
            && tokens[current_pos + 1].value == "."
            && String(tokens[current_pos + 2].value).nocasecmp_to("raise") == 0) {
            advance(); // Eat "Err"
            advance(); // Eat "."
            advance(); // Eat "Raise"
            RaiseStatement* s = static_cast<RaiseStatement*>(register_node(new RaiseStatement()));
            // Parse error code (first argument)
            {
                ExpressionNode* _tmp = parse_expression();
                s->error_code = _tmp;
                unregister_node(_tmp);
            }
            // VB6 Err.Raise signature: Number, [Source], [Description]
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance(); // Eat comma
                // Check for empty source (double comma: Err.Raise 5, , "msg")
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance(); // Skip second comma → Description
                    ExpressionNode* _tmp = parse_expression();
                    s->message = _tmp;
                    unregister_node(_tmp);
                } else if (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF) && !check(VisualGasicTokenizer::TOKEN_COLON)) {
                    // Retain Source and evaluate it before Description.
                    ExpressionNode* _source = parse_expression();
                    s->source = _source;
                    unregister_node(_source);
                    if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                        advance(); // Skip comma → Description
                        ExpressionNode* _tmp = parse_expression();
                        s->message = _tmp;
                        unregister_node(_tmp);
                    }
                }
            }
            return set_line(s);
        }

        // Check for Label: Identifier followed by Colon
        if (current_pos + 1 < tokens.size() && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_COLON) {
            String label_name = t.value;
            advance(); // Identifier
            advance(); // Colon
            LabelStatement* l = static_cast<LabelStatement*>(register_node(new LabelStatement()));
            l->name = label_name;
            return set_line(l);
        }

        // Keep LoadData usable as a variable, member, or parenthesized procedure call.
        if (val == "loaddata") {
            VisualGasicTokenizer::Token next = peek(1);
            bool identifier_use = next.type == VisualGasicTokenizer::TOKEN_PAREN_OPEN ||
                (next.type == VisualGasicTokenizer::TOKEN_OPERATOR && (next.value == "=" || next.value == "."));
            bool no_argument = next.type == VisualGasicTokenizer::TOKEN_NEWLINE ||
                next.type == VisualGasicTokenizer::TOKEN_EOF || next.type == VisualGasicTokenizer::TOKEN_COMMENT;
            if (!identifier_use && !no_argument) {
                return set_line(parse_load_data());
            }
        }

        return set_line(parse_assignment_or_call());
    }

    if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && t.value.operator String().nocasecmp_to("me") == 0) {
        return set_line(parse_assignment_or_call());
    }
    
    // Check for Leading Dot (Implicit With member access)
    if (t.type == VisualGasicTokenizer::TOKEN_OPERATOR && t.value == ".") {
        return set_line(parse_assignment_or_call());
    }
    
    // Unrecognized keyword used as a variable name (e.g., Seconds, Frames, Over, etc.)
    // Route to assignment/call handler so keywords can be used as identifiers.
    // BUT: boolean operator keywords (Or, And, Xor, Not) must NOT be treated as
    // identifiers — they indicate a condition continuation from the previous line
    // that the parser failed to consume. Emit a clear error instead of creating
    // a bogus CallStatement that causes Err 35 at runtime.
    if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD) {
        String kw_val = String(t.value);
        if (kw_val.nocasecmp_to("Or") == 0 || kw_val.nocasecmp_to("And") == 0 ||
            kw_val.nocasecmp_to("Xor") == 0 || kw_val.nocasecmp_to("Not") == 0 ||
            kw_val.nocasecmp_to("Eqv") == 0 || kw_val.nocasecmp_to("Imp") == 0) {
            error("Boolean operator '" + kw_val + "' at start of statement is invalid. "
                  "If this was meant to continue a condition, place it on the same line.");
            advance(); // skip the operator keyword to recover
            return nullptr;
        }
        return set_line(parse_assignment_or_call());
    }

    // Do not consume the token here. Callers already skip one token when
    // parse_statement returns null. Skipping here too ate the "(" of a leftover
    // expression and turned the next name (often a loop variable) into a call.
    return nullptr;
}

// --- Expression Parsing ---

ExpressionNode* VisualGasicParser::parse_expression() {
    ExpressionNode* expr = parse_null_coalesce();
    
    // Check for inline If (Pythonic Ternary)
    // Value If Condition Else OtherValue
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("If") == 0) {
        advance(); // Eat If
        ExpressionNode* cond = parse_expression(); // Recursive for precedence?
        // Actually usually ternary condition connects to 'Else' tightly.
        // Python: x if c else y
        // c is an expression.
        
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Else") == 0) {
            advance(); // Eat Else
            ExpressionNode* false_part = parse_expression(); // Recursive
            
            // Build IIfNode (Reuse IIfNode structure)
            IIfNode* iif = static_cast<IIfNode*>(register_node(new IIfNode()));
            iif->condition = cond;
            iif->true_part = expr;
            iif->false_part = false_part;
            return iif;
        } else {
            error("Expected 'Else' in inline If expression");
        }
    }
    
    return expr;
}

ExpressionNode* VisualGasicParser::parse_null_coalesce() {
    ExpressionNode* expr = parse_logical_or();
    
    // Check for ?? operator (null coalescing)
    while (check(VisualGasicTokenizer::TOKEN_OPERATOR) && String(peek().value) == "??") {
        advance(); // Eat ??
        ExpressionNode* right = parse_logical_or();
        BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
        if (expr) {
            ExpressionNode* ldup = expr->duplicate();
            if (ldup) bin->left = register_node(ldup); else bin->left = expr;
        } else bin->left = nullptr;
        if (right) {
            ExpressionNode* rdup = right->duplicate();
            if (rdup) bin->right = register_node(rdup); else bin->right = right;
        } else bin->right = nullptr;
        bin->op = "??";
        expr = bin;
    }
    
    return expr;
}

ExpressionNode* VisualGasicParser::parse_logical_or() {
    ExpressionNode* expr = parse_and();
    while (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        String op = String(peek().value);
        if (op.nocasecmp_to("Or") == 0 || op.nocasecmp_to("Xor") == 0 || op.nocasecmp_to("OrElse") == 0 ||
            op.nocasecmp_to("Eqv") == 0 || op.nocasecmp_to("Imp") == 0) {
            advance();
            ExpressionNode* right = parse_and();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = op;
            expr = bin;
        } else {
             break;
        }
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_and() {
    ExpressionNode* expr = parse_not();
    while ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_OPERATOR))) {
        String op = String(peek().value);
        if (op.nocasecmp_to("And") == 0 || op.nocasecmp_to("AndAlso") == 0) {
            advance();
            ExpressionNode* right = parse_not();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = op;
            expr = bin;
        } else {
             break;
        }
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_not() {
    if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_OPERATOR)) && String(peek().value).nocasecmp_to("Not") == 0) {
        String op = String(peek().value);
        advance();
        ExpressionNode* operand = parse_not();
        UnaryOpNode* unary = static_cast<UnaryOpNode*>(register_node(new UnaryOpNode()));
        unary->op = op;
        if (operand) {
            ExpressionNode* odup = operand->duplicate();
            if (odup) unary->operand = register_node(odup); else unary->operand = operand;
        } else unary->operand = nullptr;
        return unary;
    }
    return parse_comparison();
}

ExpressionNode* VisualGasicParser::parse_comparison() {
    ExpressionNode* expr = parse_shift();
    
    // Check for Operators and special Keyword 'Is'
    while (true) {
        if (check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
            String op = peek().value;
            if (op == "=" || op == "<" || op == ">" || op == "<=" || op == ">=" || op == "<>" || op == "!=") {
                advance();
                ExpressionNode* right = parse_shift();
                BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                if (expr) {
                    ExpressionNode* ldup = expr->duplicate();
                    if (ldup) bin->left = register_node(ldup); else bin->left = expr;
                } else bin->left = nullptr;
                if (right) {
                    ExpressionNode* rdup = right->duplicate();
                    if (rdup) bin->right = register_node(rdup); else bin->right = right;
                } else bin->right = nullptr;
                bin->op = op;
                expr = bin;
                continue;
            }
        }
        
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("IsNot") == 0) {
            advance();
            ExpressionNode* right = parse_shift();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = "IsNot";
            expr = bin;
            continue;
        }

        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Is") == 0) {
            advance();
            ExpressionNode* right = parse_shift();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            // Duplicate children when attaching to avoid sharing the same
            // ExpressionNode instance between multiple parents which causes
            // double-delete during AST teardown.
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = "Is";
            expr = bin;
            continue;
        }
        
        // Like operator for pattern matching
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Like") == 0) {
            advance();
            ExpressionNode* right = parse_shift();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = "Like";
            expr = bin;
            continue;
        }
        
        break;
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_shift() {
    ExpressionNode* expr = parse_addition();
    
    while (check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        String op = peek().value;
        if (op == "<<" || op == ">>") {
            advance();
            ExpressionNode* right = parse_addition();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = op;
            expr = bin;
        } else {
            break;
        }
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_addition() {
    ExpressionNode* expr = parse_term();
    
    while (check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        String op = peek().value;
        if (op == "+" || op == "-" || op == "&") {
            advance();
            ExpressionNode* right = parse_term();
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            if (expr) {
                ExpressionNode* ldup = expr->duplicate();
                if (ldup) bin->left = register_node(ldup); else bin->left = expr;
            } else bin->left = nullptr;
            if (right) {
                ExpressionNode* rdup = right->duplicate();
                if (rdup) bin->right = register_node(rdup); else bin->right = right;
            } else bin->right = nullptr;
            bin->op = op;
            expr = bin;
        } else {
            break;
        }
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_term() {
    ExpressionNode* expr = parse_unary();
    
    while (true) {
        String op;
        bool is_operator = false;
        
        // Check for operator tokens: *, /, //, \, %, or Mod keyword
        if (check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
            String peek_val = peek().value;
            if (peek_val == "*" || peek_val == "/" || peek_val == "//" || peek_val == "\\" || peek_val == "%") {
                op = peek_val;
                is_operator = true;
            }
        } else if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && 
                   String(peek().value).nocasecmp_to("Mod") == 0) {
            // Check for Mod keyword (case insensitive)
            op = "Mod";
            is_operator = true;
        }
        
        if (!is_operator) break;
        
        advance();
        ExpressionNode* right = parse_unary();
        BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
        if (expr) {
            ExpressionNode* ldup = expr->duplicate();
            if (ldup) bin->left = register_node(ldup); else bin->left = expr;
        } else bin->left = nullptr;
        if (right) {
            ExpressionNode* rdup = right->duplicate();
            if (rdup) bin->right = register_node(rdup); else bin->right = right;
        } else bin->right = nullptr;
        bin->op = op;
        expr = bin;
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_exponentiation() {
    ExpressionNode* expr = parse_factor();
    
    // Handle both ** (Python style) and ^ (VB style) exponentiation
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && (peek().value == "**" || peek().value == "^")) {
        String op = peek().value;
        advance();
        ExpressionNode* right = parse_exponentiation(); // Right Associative
        BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
        if (expr) {
            ExpressionNode* ldup = expr->duplicate();
            if (ldup) bin->left = register_node(ldup); else bin->left = expr;
        } else bin->left = nullptr;
        if (right) {
            ExpressionNode* rdup = right->duplicate();
            if (rdup) bin->right = register_node(rdup); else bin->right = right;
        } else bin->right = nullptr;
        bin->op = op;
        return bin;
    }
    return expr;
}

ExpressionNode* VisualGasicParser::parse_unary() {
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "-") {
        advance();
        ExpressionNode* operand = parse_unary();
        UnaryOpNode* u = static_cast<UnaryOpNode*>(register_node(new UnaryOpNode()));
        u->op = "-"; // Unary Minus
        if (operand) {
            ExpressionNode* odup = operand->duplicate();
            if (odup) u->operand = register_node(odup); else u->operand = operand;
        } else u->operand = nullptr;
        return u;
    }
    // Check for Not (Logical Not is usually higher than Relational but lower than Arithmetic? In VB Not is bitwise too)
    // Actually parse_not is separate.
    return parse_exponentiation();
}

ExpressionNode* VisualGasicParser::parse_postfix_chain(ExpressionNode* left) {
    // Postfix .member, (args), and [index] chains on any primary (ident or grouped expr).
    while (true) {
        if ((check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") ||
            (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "?.")) {
            bool is_optional = (peek().value == "?.");
            advance(); // Eat . or ?.

            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                if (is_optional) {
                    OptionalAccessExpression* opt = static_cast<OptionalAccessExpression*>(register_node(new OptionalAccessExpression()));
                    opt->object_expression = left;
                    opt->member_name = peek().value;
                    advance();
                    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                        opt->is_call = true;
                        advance();
                        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            while (true) {
                                String aname;
                                ExpressionNode* expr = parse_call_argument(aname);
                                if (expr) { opt->arguments.push_back(expr); unregister_node(expr); }
                                if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                                break;
                            }
                        }
                        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            error("Expected ) after ?. call");
                        }
                    }
                    left = opt;
                } else {
                    MemberAccessNode* member = static_cast<MemberAccessNode*>(register_node(new MemberAccessNode()));
                    member->base_object = left;
                    member->member_name = peek().value;
                    advance();
                    left = member;

                    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                        advance(); // Eat (
                        CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
                        call->base_object = member->base_object;
                        call->method_name = member->member_name;
                        member->base_object = nullptr; unregister_node(member); delete member;

                        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            while(true) {
                                String aname;
                                ExpressionNode* expr = parse_call_argument(aname);
                                if (expr) {
                                    call->arguments.push_back(expr);
                                    call->argument_names.push_back(aname);
                                    unregister_node(expr);
                                }
                                if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                                break;
                            }
                        }
                        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            UtilityFunctions::print("Parser Error: Expected ) after method call");
                        }
                        left = call;
                    }
                }
            } else {
                error(is_optional ? "Expected member name after ?." : "Expected member name after .");
                break;
            }
        } else if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "[") {
            advance(); // Eat [
            ArrayAccessNode* aa = static_cast<ArrayAccessNode*>(register_node(new ArrayAccessNode()));
            aa->base = left;
            if (!check(VisualGasicTokenizer::TOKEN_OPERATOR) || peek().value != "]") {
                ExpressionNode* idx = parse_expression();
                if (idx) { aa->indices.push_back(idx); unregister_node(idx); }
            }
            if (!(check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "]")) {
                error("Expected ] after array subscript");
                break;
            }
            advance(); // Eat ]
            left = aa;
        } else if (left && check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
            if (left->type == ExpressionNode::VARIABLE) {
                // arr(i) call syntax on a bare variable (VB6 array access)
                VariableNode* var = (VariableNode*)left;
                advance(); // Eat (
                CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
                call->method_name = var->name;
                left = nullptr; unregister_node(var); delete var;

                if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    while (true) {
                        String aname;
                        ExpressionNode* expr = parse_call_argument(aname);
                        if (expr) {
                            call->arguments.push_back(expr);
                            call->argument_names.push_back(aname);
                            unregister_node(expr);
                        }
                        if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                        break;
                    }
                }
                if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    UtilityFunctions::print("Parser Error: Expected ) after array access");
                }
                left = call;
            } else {
                // Chained subscript on an expression result: arr(i)("key")
                advance(); // Eat (
                ArrayAccessNode* aa = static_cast<ArrayAccessNode*>(register_node(new ArrayAccessNode()));
                aa->base = left;
                left = nullptr;

                if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    while (true) {
                        ExpressionNode* expr = parse_expression();
                        if (expr) { aa->indices.push_back(expr); unregister_node(expr); }
                        if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                        break;
                    }
                }
                if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    UtilityFunctions::print("Parser Error: Expected ) after subscript");
                }
                left = aa;
            }
        } else {
            break;
        }
    }

    return left;
}

ExpressionNode* VisualGasicParser::parse_factor() {
    // Check for Leading Dot (With Context) (e.g. .x)
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") {
        // This is a MemberAccess on "Implicit With"
        // We handle this by creating a MEMBER_ACCESS with NULL base
        // But parse_call_or_member expects a 'left' node.
        // We can create a dummy WITH_CONTEXT node as base.
        advance(); // Eat .
        
        ExpressionNode* base = static_cast<ExpressionNode*>(register_node(new ExpressionNode()));
        base->type = ExpressionNode::WITH_CONTEXT;
        
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
             MemberAccessNode* ma = static_cast<MemberAccessNode*>(register_node(new MemberAccessNode()));
             ma->base_object = base;
             ma->member_name = peek().value;
             advance();
             
             // Check for more dots? passed back to caller
             // But valid VB is .Prop.SubProp
             // The loop in parse_call_or_member handles that if we return 'ma'.
             return ma;
        } else {
             error("Expected member name after .");
             return nullptr;
        }
    }

    if (check(VisualGasicTokenizer::TOKEN_LITERAL_INTEGER) || 
        check(VisualGasicTokenizer::TOKEN_LITERAL_FLOAT) ||
        check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
        
        LiteralNode* node = static_cast<LiteralNode*>(register_node(new LiteralNode()));
        node->value = peek().value;
        advance();
        // "text".StripEdges() / 12.Max(3) — leftover .member was parsed as a
        // With-context call on Null (Runtime Error 91).
        return parse_postfix_chain(node);
    }
    
    if (check(VisualGasicTokenizer::TOKEN_STRING_INTERP)) {
         String raw = peek().value;
         advance();
         
         ExpressionNode* root = nullptr;
         int start = 0;
         int len = raw.length();
         
         while (start < len) {
             int open = raw.find("{", start);
             if (open == -1) {
                 String remainder = raw.substr(start);
                 if (!remainder.is_empty()) {
                     LiteralNode* lit = static_cast<LiteralNode*>(register_node(new LiteralNode())); lit->value = remainder;
                     if (!root) root = lit;
                     else {
                         BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                         bin->left = root; bin->right = lit; bin->op = "&";
                         root = bin;
                     }
                 }
                 break;
             }
             
             if (open > start) {
                 String prefix = raw.substr(start, open - start);
                 LiteralNode* lit = static_cast<LiteralNode*>(register_node(new LiteralNode())); lit->value = prefix;
                 if (!root) root = lit;
                 else {
                     BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                     bin->left = root; bin->right = lit; bin->op = "&";
                     root = bin;
                 }
             }
             
             int close = raw.find("}", open);
             if (close == -1) {
                 UtilityFunctions::print("Parser Error: Unclosed interpolation brace in string");
                 break;
             }
             
             String expr_str = raw.substr(open + 1, close - open - 1);
             
             VisualGasicTokenizer sub_tok;
             Vector<VisualGasicTokenizer::Token> sub_tokens = sub_tok.tokenize(expr_str);
             VisualGasicParser sub_parser;
             sub_parser.tokens = sub_tokens;
             
             ExpressionNode* sub_expr = sub_parser.parse_expression();
             if (sub_expr) {
                  // Transfer all expression nodes from sub_parser to this parser
                  // to prevent use-after-free when sub_parser destructor runs
                  for (int si = 0; si < sub_parser.allocated_expr_nodes.size(); si++) {
                      register_node(sub_parser.allocated_expr_nodes[si]);
                  }
                  sub_parser.allocated_expr_nodes.clear();
                  for (int si = 0; si < sub_parser.allocated_nodes.size(); si++) {
                      register_node(sub_parser.allocated_nodes[si]);
                  }
                  sub_parser.allocated_nodes.clear();
                  
                  if (!root) root = sub_expr;
                  else {
                      BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                      bin->left = root; bin->right = sub_expr; bin->op = "&";
                      root = bin;
                  }
             }
             
             start = close + 1;
         }
         
         if (!root) {
              LiteralNode* empty = static_cast<LiteralNode*>(register_node(new LiteralNode())); empty->value = "";
              return empty;
         }
         return root;
    }

    // $NodeName / $%UniqueNode shorthand (v4.2.0) — desugar to GetNode("name") call
    if (check(VisualGasicTokenizer::TOKEN_NODE_PATH)) {
        String node_name = peek().value;
        advance();
        
        // Build CallExpression: GetNode("node_name")
        CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
        call->method_name = "GetNode";
        LiteralNode* arg = static_cast<LiteralNode*>(register_node(new LiteralNode()));
        arg->value = node_name;
        call->arguments.push_back(arg);
        unregister_node(arg);
        return call;
    }


    // Check for True/False/Action Keys/OO
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        String k = peek().value;
        if (k.nocasecmp_to("True") == 0) {
            advance();
            LiteralNode* node = static_cast<LiteralNode*>(register_node(new LiteralNode()));
            node->value = true;
            return node;
        }
        if (k.nocasecmp_to("False") == 0) {
            advance();
            LiteralNode* node = static_cast<LiteralNode*>(register_node(new LiteralNode()));
            node->value = false;
            return node;
        }
        if (k.nocasecmp_to("Me") == 0) {
            advance();
            ExpressionNode* left = static_cast<MeNode*>(register_node(new MeNode()));
            
            // Handle member access chain after Me (Me.name, Me.prop, etc.)
            while (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") {
                advance(); // Eat .
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    MemberAccessNode* member = static_cast<MemberAccessNode*>(register_node(new MemberAccessNode()));
                    member->base_object = left;
                    member->member_name = peek().value;
                    advance();
                    left = member;
                    
                    // Check for method call syntax Me.Method(Args)
                    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                        advance(); // Eat (
                        CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
                        call->base_object = member->base_object;
                        call->method_name = member->member_name;
                        member->base_object = nullptr; unregister_node(member); delete member;
                        
                        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            while (true) {
                                ExpressionNode* expr = parse_expression();
                                if (expr) { call->arguments.push_back(expr); unregister_node(expr); }
                                if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                                break;
                            }
                        }
                        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            UtilityFunctions::print("Parser Error: Expected ) after method call");
                        }
                        left = call;
                    }
                } else {
                    UtilityFunctions::print("Parser Error: Expected member name after .");
                    break;
                }
            }
            return left;
        }
        if (k.nocasecmp_to("Super") == 0 || k.nocasecmp_to("MyBase") == 0) {
            advance();
            return static_cast<SuperNode*>(register_node(new SuperNode()));
        }
        if (k.nocasecmp_to("New") == 0) {
            advance();
             if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                 NewNode* n = static_cast<NewNode*>(register_node(new NewNode()));
                 n->class_name = peek().value;
                 advance();
                 
                 // Handle arguments for New Class(Args) - mainly for MemoryBlock
                 if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                     advance(); // Eat (
                     if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                         do {
                             if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                             {
                                 ExpressionNode* _tmp = parse_expression();
                                 if (_tmp) {
                                     n->args.push_back(_tmp);
                                     unregister_node(_tmp);
                                 }
                             }
                             if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                                 advance();
                             } else {
                                 break;
                             }
                         } while (!is_at_end());
                     }
                     if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) advance();
                 }
                 
                 return n;
             } else {
                 error("Expected Class Name after New");
                 return nullptr;
             }
        }

    }

    // Check for IIf
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("IIf") == 0) {
        advance(); // Eat IIf
        match(VisualGasicTokenizer::TOKEN_PAREN_OPEN);
        ExpressionNode* cond = parse_expression();
        match(VisualGasicTokenizer::TOKEN_COMMA);
        
        // Check optional "True ="
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("True") == 0) {
             if (current_pos+1 < tokens.size() && tokens[current_pos+1].type == VisualGasicTokenizer::TOKEN_OPERATOR && tokens[current_pos+1].value == "=") {
                  advance(); advance(); // Eat True =
             }
        }
        ExpressionNode* true_part = parse_expression();
        match(VisualGasicTokenizer::TOKEN_COMMA);

        // Check optional "False ="
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("False") == 0) {
             if (current_pos+1 < tokens.size() && tokens[current_pos+1].type == VisualGasicTokenizer::TOKEN_OPERATOR && tokens[current_pos+1].value == "=") {
                  advance(); advance(); // Eat False =
             }
        }
        ExpressionNode* false_part = parse_expression();
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
        
        IIfNode* iif = static_cast<IIfNode*>(register_node(new IIfNode()));
        iif->condition = cond;
        iif->true_part = true_part;
        iif->false_part = false_part;
        return iif;
    }
    
    // Check for Nothing
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Nothing") == 0) {
        LiteralNode* node = static_cast<LiteralNode*>(register_node(new LiteralNode()));
        node->value = Variant(); // Nil
        advance();
        return node; 
    }

    // Check for Lambda expression: Lambda/Fn/Function/Sub(params) [=>] expr
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        String kv = peek().value;
        if (kv.nocasecmp_to("Lambda") == 0 || kv.nocasecmp_to("Fn") == 0 ||
            kv.nocasecmp_to("Function") == 0 || kv.nocasecmp_to("Sub") == 0) {
            // Fn/Function/Sub as lambda require '(' so a variable named `fn`
            // (Connect src, "sig", fn) is not parsed as a block lambda that
            // swallows the rest of the enclosing Sub.
            bool needs_paren_check = (kv.nocasecmp_to("Function") == 0 || kv.nocasecmp_to("Sub") == 0
                || kv.nocasecmp_to("Fn") == 0);
            if (!needs_paren_check || (current_pos + 1 < tokens.size() && tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                ExpressionNode* lam = parse_lambda();
                if (lam) return lam;
            }
        }
    }

    // Check for New
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("New") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
             NewNode* n = static_cast<NewNode*>(register_node(new NewNode()));
             n->class_name = peek().value;
             advance();

             // Handle arguments for parameterized constructors: New Class(args)
             if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                 advance(); // Eat (
                 if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                     do {
                         if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                         {
                             ExpressionNode* _tmp = parse_expression();
                             if (_tmp) {
                                 n->args.push_back(_tmp);
                                 unregister_node(_tmp);
                             }
                         }
                         if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                             advance();
                         } else {
                             break;
                         }
                     } while (!is_at_end());
                 }
                 if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) advance();
             }

             return n;
        } else {
             error("Expected class name after New");
             return nullptr; 
        }
    }
    
    // Check for AddressOf <SubName> (VB6 callable reference syntax)
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("AddressOf") == 0) {
        advance(); // Eat AddressOf
        if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            error("Expected method name after 'AddressOf'");
            return nullptr;
        }
        String method_name = peek().value;
        advance();
        // Create a UnaryOpNode with op="AddressOf", operand = variable holding method name
        VariableNode* name_node = static_cast<VariableNode*>(register_node(new VariableNode()));
        name_node->name = method_name;
        UnaryOpNode* addr = static_cast<UnaryOpNode*>(register_node(new UnaryOpNode()));
        addr->op = "AddressOf";
        addr->operand = name_node;
        unregister_node(name_node);
        return addr;
    }

    // Check for TypeOf ... Is ... (VB6 type checking syntax)
    // The target is a full primary/postfix expression so keyword names
    // (`event`, `data`) and indexed values (`data("enabled")`) parse.
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("TypeOf") == 0) {
        advance(); // Eat TypeOf

        ExpressionNode* target = parse_factor();
        if (!target) {
            error("Expected expression after 'TypeOf'");
            return nullptr;
        }

        // Expect "Is"
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Is") == 0) {
            advance(); // Eat Is

            // Expect type name
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                String type_name = peek().value;
                advance();

                // Create a binary operation node for "TypeOf x Is Type"
                BinaryOpNode* typecheck = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                typecheck->op = "Is"; // Use "Is" as the operator
                typecheck->left = target;
                unregister_node(target);

                // Create a type node for the right side
                VariableNode* type_node = static_cast<VariableNode*>(register_node(new VariableNode()));
                type_node->name = type_name;
                typecheck->right = type_node;
                unregister_node(type_node);

                return typecheck;
            } else {
                error("Expected type name after 'TypeOf ... Is'");
                unregister_node(target);
                delete target;
                return nullptr;
            }
        } else {
            error("Expected 'Is' after 'TypeOf expression'");
            unregister_node(target);
            delete target;
            return nullptr;
        }
    }
    
    bool is_ident = check(VisualGasicTokenizer::TOKEN_IDENTIFIER);
    bool is_special_base = false;
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
         // Treat any unrecognized keyword as an identifier (variable name).
         // Keywords like True, False, Me, Nothing, New, IIf, TypeOf, Lambda
         // are already handled above; operator keywords (Mod, And, Or, Not, Xor)
         // are consumed by higher-precedence parsers.  If they somehow reach here
         // it means the expression structure is wrong — do NOT treat them as
         // variable/function names (that causes Err 35 at runtime).
         String kf = String(peek().value);
         if (kf.nocasecmp_to("Or") == 0 || kf.nocasecmp_to("And") == 0 ||
             kf.nocasecmp_to("Xor") == 0 || kf.nocasecmp_to("Not") == 0 ||
             kf.nocasecmp_to("Eqv") == 0 || kf.nocasecmp_to("Imp") == 0) {
             // Do NOT consume — return nullptr so higher-level parser can handle it
             return nullptr;
         }
         is_special_base = true;
    }

    if (is_ident || is_special_base) {
        String name = peek().value;
        advance();

        if (name.nocasecmp_to("Await") == 0 && (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD))) {
            error("'Await' is a statement and does not return a value; await the task, then read its Result");
        }
        
        ExpressionNode* left = nullptr;

        // Check if this is "Me" keyword - should create ME type node
        if (name.nocasecmp_to("Me") == 0) {
            left = static_cast<ExpressionNode*>(register_node(new ExpressionNode()));
            left->type = ExpressionNode::ME;
        }
        // Function Call? "Func(x)"
        else if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
            advance(); // Eat (
            CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
            call->method_name = name;
            
            if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                // Parse arguments
                while (true) {
                    String aname;
                    ExpressionNode* expr = parse_call_argument(aname);
                    if (expr) {
                        call->arguments.push_back(expr);
                        call->argument_names.push_back(aname);
                        unregister_node(expr);
                    }
                    
                    if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                    break;
                }
            }
            
            if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                 UtilityFunctions::print("Parser Error: Expected ) after function call arguments");
            }
            left = call;
        } else if (name.nocasecmp_to("Inkey$") == 0) {
            CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
            call->method_name = "Inkey";
            left = call;
        } else if (name.nocasecmp_to("_DesktopWidth") == 0 || name.nocasecmp_to("_DesktopHeight") == 0
            || name.nocasecmp_to("_MouseX") == 0 || name.nocasecmp_to("_MouseY") == 0
            || name.nocasecmp_to("_MouseInput") == 0 || name.nocasecmp_to("_Width") == 0
            || name.nocasecmp_to("_Height") == 0) {
            CallExpression* call = static_cast<CallExpression*>(register_node(new CallExpression()));
            call->method_name = name;
            left = call;
        } else {
            // Variable
            VariableNode* node = static_cast<VariableNode*>(register_node(new VariableNode()));
            node->name = name;
            left = node;
        }

        return parse_postfix_chain(left);
    }
    
    if (match(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        ExpressionNode* expr = parse_expression();
        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
             error("Expected )");
        }
        // (a - b).normalized() — postfix must attach to the grouped expression,
        // otherwise leftover `.normalized()` is parsed as a With-context call
        // on Null (Runtime Error 91).
        return parse_postfix_chain(expr);
    }
    
    // ── Array literal: [expr, expr, ...] ──
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "[") {
        advance(); // Eat [
        ArrayLiteralNode* arr = static_cast<ArrayLiteralNode*>(register_node(new ArrayLiteralNode()));
        while (!check(VisualGasicTokenizer::TOKEN_EOF)) {
            if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "]") {
                advance(); break;
            }
            ExpressionNode* elem = parse_expression();
            if (elem) { arr->elements.push_back(elem); unregister_node(elem); }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
            else if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "]") { advance(); break; }
            else break;
        }
        return parse_postfix_chain(arr);
    }
    
    // ── Dictionary literal: {key: val, key: val, ...} ──
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "{") {
        advance(); // Eat {
        DictLiteralNode* dict = static_cast<DictLiteralNode*>(register_node(new DictLiteralNode()));
        while (!check(VisualGasicTokenizer::TOKEN_EOF)) {
            if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "}") {
                advance(); break;
            }
            ExpressionNode* key = parse_expression();
            if (check(VisualGasicTokenizer::TOKEN_COLON)) advance(); // Eat :
            else if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ":") advance();
            ExpressionNode* val = parse_expression();
            if (key && val) {
                dict->keys.push_back(key); unregister_node(key);
                dict->values.push_back(val); unregister_node(val);
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
            else if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "}") { advance(); break; }
            else break;
        }
        return parse_postfix_chain(dict);
    }
    
    error("Unexpected token in expression: " + String(peek().value));
    advance();
    return nullptr;
}

// --- Statement Parsing ---

WithStatement* VisualGasicParser::parse_with() {
    advance(); // Eat With
    WithStatement* stmt = static_cast<WithStatement*>(register_node(new WithStatement()));
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->expression = _tmp;
        unregister_node(_tmp);
    }
    
    // Parse Block
    while (!match(VisualGasicTokenizer::TOKEN_EOF)) {
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("End") == 0) {
            VisualGasicTokenizer::Token next = peek(1);
            if (String(next.value).nocasecmp_to("With") == 0) {
                advance(); // Eat End
                advance(); // Eat With
                break;
            }
        }
        
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else {
             if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
             else if (!is_at_end()) advance();
        }
    }
    return stmt;
}

// Name, optional array bounds, optional type and optional initializer.
DimStatement* VisualGasicParser::parse_declarator(bool block_scoped) {
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        return nullptr;
    }

    DimStatement* stmt = static_cast<DimStatement*>(register_node(new DimStatement()));
    stmt->variable_name = peek().value;
    stmt->is_block_scoped = block_scoped;
    advance();

    // Check for Array declaration: A(10), A(5, 5), or A() for dynamic arrays
    if (match(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
            stmt->is_dynamic_array = true;
            advance();
        } else {
            do {
                ExpressionNode* _tmp = parse_expression();
                if (_tmp) { stmt->array_sizes.push_back(_tmp); unregister_node(_tmp); }
                else break;
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
                else break;
            } while (!is_at_end() && !check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE));
            if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                UtilityFunctions::print("Parser Error: Expected ) in array declaration");
            }
        }
    }

    // Optional: As [New] Type
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance(); // Eat As

        // Check for "As New ClassName" — VB6 auto-instantiation
        bool is_new = false;
        if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER))
            && String(peek().value).nocasecmp_to("New") == 0) {
            is_new = true;
            advance(); // Eat New
        }

        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            stmt->type_name = peek().value;
            advance();

            // Check for generic type parameter: Collection(Of T)
            if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                // Peek ahead to see if this is (Of ...) rather than constructor args or array dims
                int save_pos = current_pos;
                advance(); // Eat (
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Of") == 0) {
                    advance(); // Eat Of
                    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                        stmt->generic_type_param = peek().value;
                        advance();
                    }
                    if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) advance(); // Eat )
                } else {
                    // Not (Of ...) — rewind so the next section handles it
                    current_pos = save_pos;
                }
            }

            // If "As New ClassName", create a NewNode as the initializer
            if (is_new) {
                NewNode* nn = static_cast<NewNode*>(register_node(new NewNode()));
                nn->class_name = stmt->type_name;

                // Handle arguments for parameterized constructors: Dim x As New Class(args)
                if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                    advance(); // Eat (
                    if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                        do {
                            if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                            {
                                ExpressionNode* _tmp = parse_expression();
                                if (_tmp) {
                                    nn->args.push_back(_tmp);
                                    unregister_node(_tmp);
                                }
                            }
                            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                                advance();
                            } else {
                                break;
                            }
                        } while (!is_at_end());
                    }
                    if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) advance();
                }

                stmt->initializer = nn;
                unregister_node(nn);
            }
        } else {
            UtilityFunctions::print("Parser Error: Expected type name after As");
        }
    }

    // Optional: = Initializer
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "=") {
        advance(); // Eat =
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) {
            stmt->initializer = _tmp;
            unregister_node(_tmp);
        }
    }

    return stmt;
}

DimStatement* VisualGasicParser::parse_dim(bool block_scoped, bool keyword_already_eaten) {
    if (!keyword_already_eaten) {
        advance(); // Eat Dim
    }
    
    // Check for WithEvents modifier: Dim WithEvents obj As ClassName
    bool with_events = false;
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("WithEvents") == 0) {
        with_events = true;
        advance(); // Eat WithEvents
    }
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        UtilityFunctions::print("Parser Error: Expected variable name after Dim");
        // Skip to end of line to recover
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
            advance();
        }
        return nullptr;
    }
    
    const int name_pos = current_pos;
    DimStatement* stmt = parse_declarator(block_scoped);
    if (!stmt) return nullptr;
    stmt->is_with_events = with_events;

    if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
        split_multi_declaration(name_pos);
    }

    return stmt;
}

// Rewrites `Dim a, b` to `Dim a : Dim b` (keeping Public, Static, Let, …) so every
// block, class and module parser sees each declaration as its own statement.
void VisualGasicParser::split_multi_declaration(int p_name_pos) {
    Vector<VisualGasicTokenizer::Token> modifiers;
    for (int i = p_name_pos - 1; i >= 0; i--) {
        const String word = String(tokens[i].value).to_lower();
        if (word == "withevents") continue;
        if (word != "dim" && word != "public" && word != "private" && word != "static" &&
                word != "let" && word != "var" && word != "global" && word != "export") {
            break;
        }
        modifiers.insert(0, tokens[i]);
    }

    VisualGasicTokenizer::Token colon = tokens[current_pos];
    colon.type = VisualGasicTokenizer::TOKEN_COLON;
    colon.value = String(":");
    tokens.set(current_pos, colon);
    for (int i = 0; i < modifiers.size(); i++) {
        tokens.insert(current_pos + 1 + i, modifiers[i]);
    }
}

// Using r = expr [, r2 As New T] … End Using releases each resource on every exit path.
Statement* VisualGasicParser::parse_using() {
    advance(); // Eat Using

    Vector<DimStatement*> resources;
    while (true) {
        DimStatement* resource = nullptr;
        if (String(peek().value).nocasecmp_to("New") != 0) {
            resource = parse_declarator(false);
        }
        if (!resource) {
            error("Expected a variable name after Using");
            return nullptr;
        }
        resources.push_back(resource);
        if (!check(VisualGasicTokenizer::TOKEN_COMMA)) break;
        advance();
    }

    Vector<Statement*> body;
    bool closed = false;
    while (!is_at_end()) {
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("End") == 0 &&
                String(peek(1).value).nocasecmp_to("Using") == 0) {
            advance();
            advance();
            closed = true;
            break;
        }
        Statement* stmt = parse_statement();
        if (stmt) {
            body.push_back(stmt);
            unregister_node(stmt);
        } else {
            advance();
        }
    }
    if (!closed) {
        error("Using without End Using");
    }

    for (int i = resources.size() - 1; i >= 0; i--) {
        DimStatement* resource = resources[i];
        const String name = resource->variable_name;

        TryStatement* guard = static_cast<TryStatement*>(register_node(new TryStatement()));
        guard->line = resource->line;
        guard->try_block = body;

        CallStatement* dispose = static_cast<CallStatement*>(register_node(new CallStatement()));
        dispose->line = resource->line;
        dispose->method_name = "__VgDispose";
        VariableNode* disposed = new VariableNode();
        disposed->name = name;
        dispose->arguments.push_back(disposed);
        guard->finally_block.push_back(dispose);
        unregister_node(dispose);

        AssignmentStatement* release = static_cast<AssignmentStatement*>(register_node(new AssignmentStatement()));
        release->line = resource->line;
        VariableNode* target = new VariableNode();
        target->name = name;
        release->target = target;
        release->value = new LiteralNode();
        guard->finally_block.push_back(release);
        unregister_node(release);

        body.clear();
        // `Using existing` only releases; otherwise the resource is declared first.
        if (resource->initializer || !resource->type_name.is_empty()) {
            body.push_back(resource);
            unregister_node(resource);
        } else {
            unregister_node(resource);
            delete resource;
        }
        body.push_back(guard);
        unregister_node(guard);
    }

    IfStatement* block = static_cast<IfStatement*>(register_node(new IfStatement()));
    LiteralNode* always = new LiteralNode();
    always->value = true;
    block->condition = always;
    block->then_branch = body;
    return block;
}

IfStatement* VisualGasicParser::parse_if() {
    advance(); // Eat If
    
    IfStatement* stmt = static_cast<IfStatement*>(register_node(new IfStatement()));
    {
        ExpressionNode* _tmp = parse_expression();
        if (!_tmp) {
            // Failed to parse condition - return null to signal error
            return nullptr;
        }
        stmt->condition = _tmp;
        unregister_node(_tmp);
    }

    // Implicit line continuation for boolean operators in conditions.
    // VB6 allows: If a _\n Or b Then  but VG has no explicit _ continuation.
    // Handle the common pattern where a boolean operator starts the next line:
    //   If someCondition
    //      Or otherCondition Then
    // Without this, "Or" would be parsed as a statement (CallStatement) → Err 35.
    while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
        // Peek past the newline to see if next meaningful token is a boolean operator
        int saved_pos = current_pos;
        advance(); // skip newline
        // Skip additional newlines and comments
        while (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_COMMENT)) {
            advance();
        }
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            String kw = String(peek().value);
            if (kw.nocasecmp_to("Or") == 0 || kw.nocasecmp_to("And") == 0 ||
                kw.nocasecmp_to("Xor") == 0 || kw.nocasecmp_to("OrElse") == 0 ||
                kw.nocasecmp_to("AndAlso") == 0 || kw.nocasecmp_to("Eqv") == 0 ||
                kw.nocasecmp_to("Imp") == 0) {
                // Continue parsing: wrap existing condition with the boolean operator
                String op = peek().value;
                advance(); // eat the boolean operator keyword
                ExpressionNode* right = parse_expression();
                if (right) {
                    BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                    bin->left = stmt->condition;
                    bin->right = right;
                    unregister_node(right);
                    bin->op = op;
                    stmt->condition = bin;
                    // Loop again in case there are more continuation lines
                    continue;
                }
            }
        }
        // Not a boolean continuation — restore position and break
        current_pos = saved_pos;
        break;
    }
    
    bool is_block = false;
    
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Then") == 0) {
        advance();
    }
    
    // Skip comments to correctly detect block If (If ... Then ' comment \n)
    while (check(VisualGasicTokenizer::TOKEN_COMMENT)) {
        advance();
    }
    
    if (match(VisualGasicTokenizer::TOKEN_NEWLINE)) {
        is_block = true;
    }
    
    if (is_block) {
        IfStatement* current_if_node = stmt;
        Vector<Statement*>* current_branch = &stmt->then_branch;

        while (!is_at_end()) {
            // Check for End If / Else / Elif
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                 String val = peek().value;
                 if (val.nocasecmp_to("End") == 0) {
                      // Check next for If
                      if (peek(1).value.operator String().nocasecmp_to("If") == 0) {
                          advance(); advance(); // Eat End If
                          break;
                      }
                 }
                 if (val.nocasecmp_to("Else") == 0) {
                     advance(); // Eat Else
                     current_branch = &current_if_node->else_branch;
                     continue;
                 }
                 if (val.nocasecmp_to("Elif") == 0 || val.nocasecmp_to("ElseIf") == 0) {
                     advance(); // Eat Elif
                     
                     IfStatement* next_if = static_cast<IfStatement*>(register_node(new IfStatement()));
                     {
                         ExpressionNode* _tmp = parse_expression();
                         next_if->condition = _tmp;
                         unregister_node(_tmp);
                     }
                     
                     if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Then") == 0) {
                        advance();
                     }

                     // Link to previous Else
                     current_if_node->else_branch.push_back(next_if);
                     unregister_node(next_if);
                     
                     // Switch Context
                     current_if_node = next_if;
                     current_branch = &current_if_node->then_branch;
                     
                     continue;
                 }
            }
            
            Statement* s = parse_statement();
            if (s) { current_branch->push_back(s); unregister_node(s); }
            else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else if (check(VisualGasicTokenizer::TOKEN_EOF)) break;
            else advance(); // Skip garbage
        }
    } else {
        // Single line If - parse one or more colon-separated statements
        // VB6: If x Then stmt1 : stmt2 : stmt3 [Else stmt4 : stmt5]
        Statement* s = parse_statement();
        if (s) {
            stmt->then_branch.push_back(s);
            unregister_node(s);

            // Parse additional colon-separated statements for then_branch
            while (check(VisualGasicTokenizer::TOKEN_COLON)) {
                advance(); // Eat :
                if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Else") == 0) break;
                Statement* extra = parse_statement();
                if (extra) { stmt->then_branch.push_back(extra); unregister_node(extra); }
            }

            // Check for Else (Single Line)
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Else") == 0) {
                advance();
                Statement* el = parse_statement();
                if (el) {
                    stmt->else_branch.push_back(el);
                    unregister_node(el);
                    // Parse additional colon-separated statements for else_branch
                    while (check(VisualGasicTokenizer::TOKEN_COLON)) {
                        advance(); // Eat :
                        if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF)) break;
                        Statement* extra_el = parse_statement();
                        if (extra_el) { stmt->else_branch.push_back(extra_el); unregister_node(extra_el); }
                    }
                }
            }
        }
    }
    
    return stmt;
}

Statement* VisualGasicParser::parse_for() {
    advance(); // Eat For

    // Check for "Each"
    bool is_for_each = false;
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Each") == 0) {
        is_for_each = true;
        advance();
    }
    
    // Keywords such as Line are valid loop variables, matching Dim.
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) return nullptr;
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        String loop_kw = String(peek().value);
        if (loop_kw.nocasecmp_to("In") == 0 || loop_kw.nocasecmp_to("To") == 0 ||
                loop_kw.nocasecmp_to("Each") == 0 || loop_kw.nocasecmp_to("Next") == 0) {
            return nullptr;
        }
    }
    String var_name = peek().value;
    
    // Check for "For i In list" (Python style)
    if (!is_for_each && peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD && String(peek(1).value).nocasecmp_to("In") == 0) {
        is_for_each = true;
    }

    advance(); // Eat var name

    if (is_for_each) {
        // Check for "With Index varname" before "In"
        String index_var;
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("With") == 0) {
            advance(); // Eat With
            if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && String(peek().value).nocasecmp_to("Index") == 0) {
                advance(); // Eat Index
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    index_var = peek().value;
                    advance();
                }
            }
        }
        if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) || String(peek().value).nocasecmp_to("In") != 0) {
            error("Expected 'In' after For Each variable");
            return nullptr;
        }
        advance(); // Eat In
        
        ForEachStatement* stmt = static_cast<ForEachStatement*>(register_node(new ForEachStatement()));
        stmt->variable_name = var_name;
        stmt->index_variable_name = index_var;
        {
            ExpressionNode* _tmp = parse_expression();
            if (!_tmp) {
                error("Failed to parse For Each collection expression");
                // Skip to newline to recover
                while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                    advance();
                }
                return stmt;
            }
            stmt->collection = _tmp;
            unregister_node(_tmp);
        }
        
        while (!match(VisualGasicTokenizer::TOKEN_EOF)) {
             // Handle Next
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Next") == 0) {
                advance();
                consume_optional_next_variable();
                break;
            }
            Statement* s = parse_statement();
            if (s) { stmt->body.push_back(s); unregister_node(s); }
            else {
                if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
                else if (!is_at_end()) advance(); // Skip garbage
            }
        }
        return stmt;
    }

    // Standard For Loop
    ForStatement* stmt = static_cast<ForStatement*>(register_node(new ForStatement()));
    stmt->variable_name = var_name;
    
    //Handle optional "As Type" declaration
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance(); // Eat "As"
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            advance(); // Eat type name (Integer, String, etc.)
        }
    }
    
    if (!match(VisualGasicTokenizer::TOKEN_OPERATOR)) { // Expect =
        error("Expected = in For");
        // Skip to newline to recover
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
            advance();
        }
        return stmt;
    }
    
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) {
            stmt->from_val = _tmp;
            unregister_node(_tmp);
        } else {
            error("Failed to parse For start value");
            // Skip to newline to recover
            while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                advance();
            }
            return stmt;
        }
    }
    
    bool found_to = false;
    VisualGasicTokenizer::Token t_to = peek();
    
    // UtilityFunctions::print("DEBUG FOR: Next token after from_val: ", t_to.value, " Type: ", t_to.type);
    
    if ((t_to.type == VisualGasicTokenizer::TOKEN_KEYWORD || t_to.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)
        && t_to.value.operator String().nocasecmp_to("To") == 0) {
        
        advance();
        found_to = true;
    }
    
    if (found_to) {
        {
            ExpressionNode* _tmp = parse_expression();
            if (_tmp) {
                stmt->to_val = _tmp;
                unregister_node(_tmp);
            } else {
                error("Failed to parse For end value");
                // Skip to newline to recover
                while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
                    advance();
                }
                return stmt;
            }
        }
    } else {
        error("Expected To in For statement");
        // Skip to newline to recover
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
            advance();
        }
        return stmt;
    }
    
    // Step ?
    VisualGasicTokenizer::Token t_step = peek();
    if ((t_step.type == VisualGasicTokenizer::TOKEN_KEYWORD || t_step.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)
        && t_step.value.operator String().nocasecmp_to("Step") == 0) {
        advance();
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->step_val = _tmp;
            unregister_node(_tmp);
        }
    }
    
    // Accept newline OR colon to start the body.
    // Colon enables inline single-line For: For i = 0 To N : stmt : Next
    // This is non-standard VB6 but follows C64 BASIC convention.
    // Prefer the multi-line form for readability; this is supported but not encouraged.
    bool inline_for = check(VisualGasicTokenizer::TOKEN_COLON);
    if (inline_for) advance(); // eat ':'
    else match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Body
    int body_depth = 0;
    while (!is_at_end() && error_count < MAX_ERRORS) {
        // Colon separates multiple statements on one line (inline For body)
        if (check(VisualGasicTokenizer::TOKEN_COLON)) { advance(); continue; }

        if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER))) {
            String kw = String(peek().value);
            
            // Check for Next
            if (kw.nocasecmp_to("Next") == 0) {
                advance();
                consume_optional_next_variable();
                break;
            }
            
            // Check for block-ending keywords that signal missing Next
            if (kw.nocasecmp_to("End") == 0 || 
                kw.nocasecmp_to("Wend") == 0 ||
                kw.nocasecmp_to("Loop") == 0 ||
                kw.nocasecmp_to("Else") == 0 ||
                kw.nocasecmp_to("ElseIf") == 0 ||
                kw.nocasecmp_to("Case") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'Next' statement for For loop (found '", kw, "')");
                break;
            }
        }
        
        // In inline mode, a newline ends the For body (Next must be on the same line)
        if (inline_for && check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
            UtilityFunctions::print("Parser Error: Missing 'Next' statement for inline For loop");
            break;
        }

        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else advance();
    }
    
    // Check if we hit EOF without finding Next
    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'Next' statement for For loop (reached end of file)");
    }
    
    return stmt;
}

SelectStatement* VisualGasicParser::parse_select() {
    advance(); // Eat Select
    
    // Check Case
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Case") == 0) {
        advance();
    } else {
        UtilityFunctions::print("Parser Error: Expected Case after Select");
    }
    
    SelectStatement* stmt = static_cast<SelectStatement*>(register_node(new SelectStatement()));
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->expression = _tmp;
        unregister_node(_tmp);
    }
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t = peek();
        
        // End Select
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(t.value).nocasecmp_to("End") == 0) {
            VisualGasicTokenizer::Token next = peek(1);
            if ((next.type == VisualGasicTokenizer::TOKEN_KEYWORD || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(next.value).nocasecmp_to("Select") == 0) {
                advance(); // End
                advance(); // Select
                break;
            }
        }
        
        // Case ...
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(t.value).nocasecmp_to("Case") == 0) {
            advance(); // Eat Case
            
            CaseBlock* block = static_cast<CaseBlock*>(register_node(new CaseBlock()));
            
            // Case Else
            if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && String(peek().value).nocasecmp_to("Else") == 0) {
                advance();
                block->is_else = true;
            } else {
                // Parse values: Case 1, 2, 3 or Case 1 To 10 or Case Is > 100
                do {
                    // Check for "Is" keyword (Case Is > 100)
                    String comp_op = "";
                    if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && 
                        String(peek().value).nocasecmp_to("Is") == 0) {
                        advance(); // consume "Is"
                        
                        // Next should be a comparison operator
                        VisualGasicTokenizer::Token op_tok = peek();
                        if (op_tok.type == VisualGasicTokenizer::TOKEN_OPERATOR) {
                            String op = String(op_tok.value);
                            if (op == ">" || op == "<" || op == ">=" || op == "<=" || op == "<>" || op == "=") {
                                comp_op = op;
                                advance(); // consume operator
                            }
                        }
                    }
                    
                    {
                        // Unary (e.g. Case -1) but not binary ops — parse_factor rejected '-'.
                        ExpressionNode* _tmp = parse_unary();
                        if (_tmp) { 
                            block->values.push_back(_tmp); 
                            unregister_node(_tmp);
                            block->comparison_ops.push_back(comp_op);
                            
                            // Check for "To" (range) - only valid if not using Is comparison
                            if (comp_op.is_empty() &&
                                (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && 
                                String(peek().value).nocasecmp_to("To") == 0) {
                                advance(); // consume "To"
                                ExpressionNode* range_end = parse_unary();
                                if (range_end) {
                                    block->range_ends.push_back(range_end);
                                    unregister_node(range_end);
                                } else {
                                    block->range_ends.push_back(nullptr);
                                }
                            } else {
                                block->range_ends.push_back(nullptr);
                            }
                        }
                    }
                    if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                    break;
                } while (!is_at_end());
            }
            
            // Accept either newline or colon after Case values
            // Colon enables inline syntax: Case "Scout": e = New Scout
            if (!match(VisualGasicTokenizer::TOKEN_NEWLINE)) {
                match(VisualGasicTokenizer::TOKEN_COLON);
            }
            
            // Parse Body until next Case or End Select
            while (!is_at_end()) {
                VisualGasicTokenizer::Token next = peek();
                if ((next.type == VisualGasicTokenizer::TOKEN_KEYWORD || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(next.value).nocasecmp_to("Case") == 0) break;
                if ((next.type == VisualGasicTokenizer::TOKEN_KEYWORD || next.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(next.value).nocasecmp_to("End") == 0) {
                     VisualGasicTokenizer::Token next2 = peek(1);
                     if (String(next2.value).nocasecmp_to("Select") == 0) break;
                }
                
                Statement* s = parse_statement();
                if (s) { block->body.push_back(s); unregister_node(s); }
                else {
                    if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) { advance(); continue; }
                    // Colon separates multiple statements on one line (inline Case)
                    if (check(VisualGasicTokenizer::TOKEN_COLON)) { advance(); continue; }
                    break; // Avoid infinite loop
                }
                // After parsing a statement, also consume colon separators for multi-statement inline Cases
                while (check(VisualGasicTokenizer::TOKEN_COLON)) advance();
            }
            stmt->cases.push_back(block);
            unregister_node(block);
            continue;
        }

        if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) { 
            advance(); 
        } else {
            // Garbage inside parsing Select block (outside Case)?
             current_pos++;
        }
    }
    
    return stmt;
}

WhileStatement* VisualGasicParser::parse_while() {
    advance(); // Eat While
    ExpressionNode* condition = parse_expression();
    
    if (!condition) {
        error("Failed to parse While condition");
        // Skip to newline to recover
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
            advance();
        }
        WhileStatement* stmt = static_cast<WhileStatement*>(register_node(new WhileStatement()));
        stmt->condition = nullptr;
        return stmt;
    }

    // Implicit line continuation for boolean operators in condition.
    while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
        int saved_pos = current_pos;
        advance();
        while (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_COMMENT)) {
            advance();
        }
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            String kw = String(peek().value);
            if (kw.nocasecmp_to("Or") == 0 || kw.nocasecmp_to("And") == 0 ||
                kw.nocasecmp_to("Xor") == 0 || kw.nocasecmp_to("OrElse") == 0 ||
                kw.nocasecmp_to("AndAlso") == 0 || kw.nocasecmp_to("Eqv") == 0 ||
                kw.nocasecmp_to("Imp") == 0) {
                String op = peek().value;
                advance();
                ExpressionNode* right = parse_expression();
                if (right) {
                    BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                    bin->left = condition;
                    bin->right = right;
                    unregister_node(right);
                    bin->op = op;
                    condition = bin;
                    continue;
                }
            }
        }
        current_pos = saved_pos;
        break;
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    WhileStatement* stmt = static_cast<WhileStatement*>(register_node(new WhileStatement()));
    stmt->condition = condition;
    
    while (!is_at_end() && error_count < MAX_ERRORS) {
        VisualGasicTokenizer::Token t = peek();
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String kw = String(t.value);
            
            // Check for Wend
            if (kw.nocasecmp_to("Wend") == 0) {
                advance();
                break;
            }
            
            // Check for block-ending keywords that signal missing Wend
            if (kw.nocasecmp_to("End") == 0 || 
                kw.nocasecmp_to("Next") == 0 ||
                kw.nocasecmp_to("Loop") == 0 ||
                kw.nocasecmp_to("Else") == 0 ||
                kw.nocasecmp_to("ElseIf") == 0 ||
                kw.nocasecmp_to("Case") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'Wend' statement for While loop (found '", kw, "')");
                break;
            }
        }
        
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else current_pos++;
    }
    
    // Check if we hit EOF without finding Wend
    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'Wend' statement for While loop (reached end of file)");
    }
    
    return stmt;
}

DoStatement* VisualGasicParser::parse_do() {
    advance(); // Eat Do
    
    DoStatement* stmt = static_cast<DoStatement*>(register_node(new DoStatement()));
    
    VisualGasicTokenizer::Token t = peek();
    String val = t.value;
    
    if (val.nocasecmp_to("While") == 0) {
        advance();
        stmt->condition_type = DoStatement::WHILE;
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->condition = _tmp;
            unregister_node(_tmp);
        }
        // Implicit line continuation for boolean operators in condition.
        while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
            int saved_pos = current_pos;
            advance();
            while (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_COMMENT)) {
                advance();
            }
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                String kw = String(peek().value);
                if (kw.nocasecmp_to("Or") == 0 || kw.nocasecmp_to("And") == 0 ||
                    kw.nocasecmp_to("Xor") == 0 || kw.nocasecmp_to("OrElse") == 0 ||
                    kw.nocasecmp_to("AndAlso") == 0 || kw.nocasecmp_to("Eqv") == 0 ||
                    kw.nocasecmp_to("Imp") == 0) {
                    String op = peek().value;
                    advance();
                    ExpressionNode* right = parse_expression();
                    if (right) {
                        BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                        bin->left = stmt->condition;
                        bin->right = right;
                        unregister_node(right);
                        bin->op = op;
                        stmt->condition = bin;
                        continue;
                    }
                }
            }
            current_pos = saved_pos;
            break;
        }
    } else if (val.nocasecmp_to("Until") == 0) {
        advance();
        stmt->condition_type = DoStatement::UNTIL;
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->condition = _tmp;
            unregister_node(_tmp);
        }
        // Implicit line continuation for boolean operators in condition.
        while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
            int saved_pos = current_pos;
            advance();
            while (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_COMMENT)) {
                advance();
            }
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                String kw = String(peek().value);
                if (kw.nocasecmp_to("Or") == 0 || kw.nocasecmp_to("And") == 0 ||
                    kw.nocasecmp_to("Xor") == 0 || kw.nocasecmp_to("OrElse") == 0 ||
                    kw.nocasecmp_to("AndAlso") == 0 || kw.nocasecmp_to("Eqv") == 0 ||
                    kw.nocasecmp_to("Imp") == 0) {
                    String op = peek().value;
                    advance();
                    ExpressionNode* right = parse_expression();
                    if (right) {
                        BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
                        bin->left = stmt->condition;
                        bin->right = right;
                        unregister_node(right);
                        bin->op = op;
                        stmt->condition = bin;
                        continue;
                    }
                }
            }
            current_pos = saved_pos;
            break;
        }
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t_loop = peek();
        if ((t_loop.type == VisualGasicTokenizer::TOKEN_KEYWORD || t_loop.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String kw = String(t_loop.value);
            
            // Check for Loop
            if (kw.nocasecmp_to("Loop") == 0) {
                advance();
                
                // Post-condition
                if (stmt->condition_type == DoStatement::NONE) {
                      VisualGasicTokenizer::Token t_post = peek();
                      if (String(t_post.value).nocasecmp_to("While") == 0) {
                          advance();
                          stmt->condition_type = DoStatement::WHILE;
                          stmt->is_post_condition = true;
                          {
                              ExpressionNode* _tmp = parse_expression();
                              stmt->condition = _tmp;
                              unregister_node(_tmp);
                          }
                      } else if (String(t_post.value).nocasecmp_to("Until") == 0) {
                          advance();
                          stmt->condition_type = DoStatement::UNTIL;
                          stmt->is_post_condition = true;
                          {
                              ExpressionNode* _tmp = parse_expression();
                              stmt->condition = _tmp;
                              unregister_node(_tmp);
                          }
                      }
                }
                break;
            }
            
            // Check for block-ending keywords that signal missing Loop
            if (kw.nocasecmp_to("End") == 0 || 
                kw.nocasecmp_to("Next") == 0 ||
                kw.nocasecmp_to("Wend") == 0 ||
                kw.nocasecmp_to("Else") == 0 ||
                kw.nocasecmp_to("ElseIf") == 0 ||
                kw.nocasecmp_to("Case") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'Loop' statement for Do block (found '", kw, "')");
                break;
            }
        }
        
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else current_pos++;
    }
    
    // Check if we hit EOF without finding Loop
    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'Loop' statement for Do block (reached end of file)");
    }
    
    return stmt;
}

// ── Oscillate i = start To end [Step s] [Cycles n] ... Loop ──
// A ping-pong loop: counts from start → end, then end → start, repeating.
// The variable oscillates between the two bounds, reversing direction each time
// it reaches either limit.  Optional Cycles limits the number of one-way sweeps.
OscillateStatement* VisualGasicParser::parse_oscillate() {
    advance(); // Eat Oscillate

    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected variable name after Oscillate");
        return nullptr;
    }
    OscillateStatement* stmt = static_cast<OscillateStatement*>(register_node(new OscillateStatement()));
    stmt->variable_name = peek().value;
    advance(); // Eat variable name

    // Optional "As Type" declaration
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) advance();
    }

    // Expect "="
    if (!match(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        error("Expected '=' in Oscillate");
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();
        return stmt;
    }

    // Parse start value
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->from_val = _tmp; unregister_node(_tmp); }
        else { error("Failed to parse Oscillate start value"); return stmt; }
    }

    // Expect "To"
    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) || String(peek().value).nocasecmp_to("To") != 0) {
        error("Expected 'To' in Oscillate");
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();
        return stmt;
    }
    advance(); // Eat To

    // Parse end value
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->to_val = _tmp; unregister_node(_tmp); }
        else { error("Failed to parse Oscillate end value"); return stmt; }
    }

    // Optional "Step" clause
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Step") == 0) {
        advance(); // Eat Step
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->step_val = _tmp; unregister_node(_tmp); }
    }

    // Optional "Cycles" clause
    if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) &&
        String(peek().value).nocasecmp_to("Cycles") == 0) {
        advance(); // Eat Cycles
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->cycles_val = _tmp; unregister_node(_tmp); }
    }

    match(VisualGasicTokenizer::TOKEN_NEWLINE);

    // Parse body until "Loop"
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t_loop = peek();
        if ((t_loop.type == VisualGasicTokenizer::TOKEN_KEYWORD || t_loop.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String kw = String(t_loop.value);
            if (kw.nocasecmp_to("Loop") == 0) {
                advance();
                break;
            }
            if (kw.nocasecmp_to("End") == 0 || kw.nocasecmp_to("Next") == 0 ||
                kw.nocasecmp_to("Wend") == 0 || kw.nocasecmp_to("Else") == 0 ||
                kw.nocasecmp_to("ElseIf") == 0 || kw.nocasecmp_to("Case") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'Loop' statement for Oscillate block (found '", kw, "')");
                break;
            }
        }
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else current_pos++;
    }

    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'Loop' statement for Oscillate block (reached end of file)");
    }

    return stmt;
}

// ── Repeat N Times [As counter] ... End Repeat ──
// A simple counted loop that executes the body exactly N times.
// Optional "As varname" exposes a 1-based counter to the body.
RepeatStatement* VisualGasicParser::parse_repeat() {
    advance(); // Eat Repeat

    RepeatStatement* stmt = static_cast<RepeatStatement*>(register_node(new RepeatStatement()));

    // Parse the count expression (e.g., 5, or a variable, or an expression)
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->count_val = _tmp; unregister_node(_tmp); }
        else { error("Expected count expression after Repeat"); return stmt; }
    }

    // Expect "Times"
    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) ||
        String(peek().value).nocasecmp_to("Times") != 0) {
        error("Expected 'Times' after Repeat count");
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();
        return stmt;
    }
    advance(); // Eat Times

    // Optional "As varname" for the counter variable
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) &&
        String(peek().value).nocasecmp_to("As") == 0) {
        advance(); // Eat As
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            stmt->counter_name = peek().value;
            advance();
        } else {
            error("Expected variable name after 'As' in Repeat");
        }
    }

    match(VisualGasicTokenizer::TOKEN_NEWLINE);

    // Parse body until "End Repeat"
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t_loop = peek();
        if ((t_loop.type == VisualGasicTokenizer::TOKEN_KEYWORD || t_loop.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String kw = String(t_loop.value);
            if (kw.nocasecmp_to("End") == 0) {
                // Check for "End Repeat"
                if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD || peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER) {
                    String next_kw = String(peek(1).value);
                    if (next_kw.nocasecmp_to("Repeat") == 0) {
                        advance(); // Eat End
                        advance(); // Eat Repeat
                        break;
                    }
                }
            }
            // Error recovery: bail on unexpected block terminators
            if (kw.nocasecmp_to("Loop") == 0 || kw.nocasecmp_to("Next") == 0 ||
                kw.nocasecmp_to("Wend") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'End Repeat' for Repeat block (found '", kw, "')");
                break;
            }
        }
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else current_pos++;
    }

    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'End Repeat' for Repeat block (reached end of file)");
    }

    return stmt;
}

// ── Cycle Through collection For N As element ... End Cycle ──
// Iterates through a collection in round-robin fashion for a total of N iterations.
// The element variable receives collection[i Mod Len(collection)] each iteration.
CycleStatement* VisualGasicParser::parse_cycle() {
    advance(); // Eat Cycle

    // Expect "Through"
    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) ||
        String(peek().value).nocasecmp_to("Through") != 0) {
        error("Expected 'Through' after Cycle");
        return nullptr;
    }
    advance(); // Eat Through

    CycleStatement* stmt = static_cast<CycleStatement*>(register_node(new CycleStatement()));

    // Parse collection expression
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->collection = _tmp; unregister_node(_tmp); }
        else { error("Expected collection expression after 'Cycle Through'"); return stmt; }
    }

    // Expect "For"
    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) ||
        String(peek().value).nocasecmp_to("For") != 0) {
        error("Expected 'For' after collection in Cycle Through");
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();
        return stmt;
    }
    advance(); // Eat For

    // Parse count expression
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->count_val = _tmp; unregister_node(_tmp); }
        else { error("Expected count expression after 'For' in Cycle Through"); return stmt; }
    }

    // Expect "As varname"
    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) ||
        String(peek().value).nocasecmp_to("As") != 0) {
        error("Expected 'As variable_name' in Cycle Through");
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();
        return stmt;
    }
    advance(); // Eat As

    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        stmt->element_name = peek().value;
        advance();
    } else {
        error("Expected variable name after 'As' in Cycle Through");
    }

    match(VisualGasicTokenizer::TOKEN_NEWLINE);

    // Parse body until "End Cycle"
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t_loop = peek();
        if ((t_loop.type == VisualGasicTokenizer::TOKEN_KEYWORD || t_loop.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String kw = String(t_loop.value);
            if (kw.nocasecmp_to("End") == 0) {
                if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD || peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER) {
                    String next_kw = String(peek(1).value);
                    if (next_kw.nocasecmp_to("Cycle") == 0) {
                        advance(); // Eat End
                        advance(); // Eat Cycle
                        break;
                    }
                }
            }
            if (kw.nocasecmp_to("Loop") == 0 || kw.nocasecmp_to("Next") == 0 ||
                kw.nocasecmp_to("Wend") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'End Cycle' for Cycle Through block (found '", kw, "')");
                break;
            }
        }
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else current_pos++;
    }

    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'End Cycle' for Cycle Through block (reached end of file)");
    }

    return stmt;
}

// ── Every N Frames/Seconds ... End Every ──
// A conditional guard that executes its body at a regular interval.
// Uses hidden persistent counters to track frame count or elapsed time.
static int every_unique_counter = 0;

EveryStatement* VisualGasicParser::parse_every() {
    advance(); // Eat Every

    EveryStatement* stmt = static_cast<EveryStatement*>(register_node(new EveryStatement()));
    stmt->unique_id = every_unique_counter++;

    // Parse the interval expression
    {
        ExpressionNode* _tmp = parse_expression();
        if (_tmp) { stmt->interval_val = _tmp; unregister_node(_tmp); }
        else { error("Expected interval value after Every"); return stmt; }
    }

    // Expect "Frames" or "Seconds"
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        String unit = String(peek().value);
        if (unit.nocasecmp_to("Frames") == 0 || unit.nocasecmp_to("Frame") == 0) {
            stmt->interval_type = EveryStatement::FRAMES;
            advance();
        } else if (unit.nocasecmp_to("Seconds") == 0 || unit.nocasecmp_to("Second") == 0) {
            stmt->interval_type = EveryStatement::SECONDS;
            advance();
        } else {
            error("Expected 'Frames' or 'Seconds' after interval in Every");
            while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();
            return stmt;
        }
    } else {
        error("Expected 'Frames' or 'Seconds' after interval in Every");
        return stmt;
    }

    match(VisualGasicTokenizer::TOKEN_NEWLINE);

    // Parse body until "End Every"
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t = peek();
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String kw = String(t.value);
            if (kw.nocasecmp_to("End") == 0) {
                if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD || peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER) {
                    String next_kw = String(peek(1).value);
                    if (next_kw.nocasecmp_to("Every") == 0) {
                        advance(); // Eat End
                        advance(); // Eat Every
                        break;
                    }
                }
            }
            if (kw.nocasecmp_to("Loop") == 0 || kw.nocasecmp_to("Next") == 0 ||
                kw.nocasecmp_to("Wend") == 0) {
                UtilityFunctions::print("Parser Error: Missing 'End Every' for Every block (found '", kw, "')");
                break;
            }
        }
        Statement* s = parse_statement();
        if (s) { stmt->body.push_back(s); unregister_node(s); }
        else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        else current_pos++;
    }

    if (is_at_end()) {
        UtilityFunctions::print("Parser Error: Missing 'End Every' for Every block (reached end of file)");
    }

    return stmt;
}

// ── Tween target.prop [From val] To val Over dur [Ease type] [Trans type] ──
TweenStatement* VisualGasicParser::parse_tween() {
    advance(); // Eat Tween

    TweenStatement* stmt = static_cast<TweenStatement*>(register_node(new TweenStatement()));

    // Parse the property path as a dot-chain expression.
    // E.g. Me.Position.X, sprite.Modulate.A, label.Left
    // This produces nested MemberAccessNodes.
    ExpressionNode* prop_expr = parse_expression();
    if (!prop_expr) {
        error("Expected property path after 'Tween'");
        return stmt;
    }

    // Decompose the MemberAccess chain into (target_node, property_path).
    // The leftmost base is the target node; remaining members joined with ":"
    // form the Godot property path.
    if (prop_expr->type != ExpressionNode::MEMBER_ACCESS) {
        error("Tween requires a property path (e.g. Me.Position or sprite.Left)");
        if (prop_expr) { unregister_node(prop_expr); delete prop_expr; }
        return stmt;
    }

    // Walk the MemberAccess chain to extract segments
    Vector<String> segments;
    ExpressionNode* base = prop_expr;
    while (base && base->type == ExpressionNode::MEMBER_ACCESS) {
        MemberAccessNode* ma = (MemberAccessNode*)base;
        segments.push_back(ma->member_name);
        base = ma->base_object;
    }
    // segments is in reverse order (innermost first), base is the root

    if (segments.size() < 1) {
        error("Tween requires at least one property (e.g. Me.Position)");
        if (prop_expr) { unregister_node(prop_expr); delete prop_expr; }
        return stmt;
    }

    // Detach the base from the chain so it won't be deleted with prop_expr
    // Walk down to the deepest MemberAccessNode and detach its base_object
    {
        ExpressionNode* walk = prop_expr;
        ExpressionNode* prev = nullptr;
        while (walk && walk->type == ExpressionNode::MEMBER_ACCESS) {
            MemberAccessNode* ma = (MemberAccessNode*)walk;
            prev = walk;
            walk = ma->base_object;
        }
        // 'prev' is the deepest MemberAccessNode; its base_object is the target node
        if (prev && prev->type == ExpressionNode::MEMBER_ACCESS) {
            MemberAccessNode* deepest = (MemberAccessNode*)prev;
            stmt->target_node = deepest->base_object;
            deepest->base_object = nullptr; // detach so prop_expr delete won't free it
        }
    }

    // Build property path from segments (reversed): "position:x"
    // VB6 property aliasing happens at compile time
    // segments[0] is innermost (e.g. "X"), segments[last] is outermost property (e.g. "Position")
    String prop_path;
    for (int i = segments.size() - 1; i >= 0; i--) {
        if (!prop_path.is_empty()) prop_path += ":";
        prop_path += segments[i];
    }
    stmt->property_path = prop_path;

    // Clean up the MemberAccess chain (target_node was detached)
    unregister_node(prop_expr);
    delete prop_expr;

    // Optional: From <expr>
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("From") == 0) {
        advance(); // Eat From
        ExpressionNode* from_expr = parse_expression();
        if (from_expr) { stmt->from_val = from_expr; unregister_node(from_expr); }
        else { error("Expected expression after 'From'"); return stmt; }
    }

    // Required: To <expr>
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("To") == 0) {
        advance(); // Eat To
        ExpressionNode* to_expr = parse_expression();
        if (to_expr) { stmt->to_val = to_expr; unregister_node(to_expr); }
        else { error("Expected expression after 'To'"); return stmt; }
    } else {
        error("Expected 'To' in Tween statement");
        return stmt;
    }

    // Required: Over <expr>
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Over") == 0) {
        advance(); // Eat Over
        ExpressionNode* dur_expr = parse_expression();
        if (dur_expr) { stmt->duration = dur_expr; unregister_node(dur_expr); }
        else { error("Expected duration expression after 'Over'"); return stmt; }
    } else {
        error("Expected 'Over' in Tween statement");
        return stmt;
    }

    // Optional: Ease <type>  (In, Out, InOut, OutIn)
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Ease") == 0) {
        advance(); // Eat Ease
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String ease = peek().value;
            if (ease.nocasecmp_to("In") == 0) stmt->ease_type = 0;
            else if (ease.nocasecmp_to("Out") == 0) stmt->ease_type = 1;
            else if (ease.nocasecmp_to("InOut") == 0) stmt->ease_type = 2;
            else if (ease.nocasecmp_to("OutIn") == 0) stmt->ease_type = 3;
            else { error("Unknown Ease type '" + ease + "' — expected In, Out, InOut, or OutIn"); return stmt; }
            advance();
        } else {
            error("Expected ease type after 'Ease'");
            return stmt;
        }
    }

    // Optional: Trans <type>  (Linear, Sine, Quint, Quart, Quad, Expo, Elastic, Cubic, Circ, Bounce, Back, Spring)
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("Trans") == 0) {
        advance(); // Eat Trans
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String tr = peek().value;
            if (tr.nocasecmp_to("Linear") == 0) stmt->trans_type = 0;
            else if (tr.nocasecmp_to("Sine") == 0) stmt->trans_type = 1;
            else if (tr.nocasecmp_to("Quint") == 0) stmt->trans_type = 2;
            else if (tr.nocasecmp_to("Quart") == 0) stmt->trans_type = 3;
            else if (tr.nocasecmp_to("Quad") == 0) stmt->trans_type = 4;
            else if (tr.nocasecmp_to("Expo") == 0) stmt->trans_type = 5;
            else if (tr.nocasecmp_to("Elastic") == 0) stmt->trans_type = 6;
            else if (tr.nocasecmp_to("Cubic") == 0) stmt->trans_type = 7;
            else if (tr.nocasecmp_to("Circ") == 0) stmt->trans_type = 8;
            else if (tr.nocasecmp_to("Bounce") == 0) stmt->trans_type = 9;
            else if (tr.nocasecmp_to("Back") == 0) stmt->trans_type = 10;
            else if (tr.nocasecmp_to("Spring") == 0) stmt->trans_type = 11;
            else { error("Unknown Trans type '" + tr + "'"); return stmt; }
            advance();
        } else {
            error("Expected transition type after 'Trans'");
            return stmt;
        }
    }

    return stmt;
}

// In parse_statement, handle Return and Continue.
// Since parse_statement is likely defined before, I need to check where it is.
// I'll search for parse_statement body first or assume I am inserting helper methods or adding to the switch/if chain in parse_statement.
// But first let's see where parse_statement is.
// I was reading parse_assignment_or_call which is CALLED by parse_statement.

// Let's implement parse_return and parse_continue and then hook them up.

Statement* VisualGasicParser::parse_return() {
    advance(); // Eat Return
    ReturnStatement* ret = static_cast<ReturnStatement*>(register_node(new ReturnStatement()));
    if (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF)) {
        {
            ExpressionNode* _tmp = parse_expression();
            ret->return_value = _tmp;
            unregister_node(_tmp);
        }
    }
    return ret;
}

Statement* VisualGasicParser::parse_continue() {
    advance(); // Eat Continue
    ContinueStatement* c = static_cast<ContinueStatement*>(register_node(new ContinueStatement()));
    
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        String val = peek().value;
        if (val.nocasecmp_to("For") == 0) {
            c->loop_type = ContinueStatement::FOR;
            advance();
        } else if (val.nocasecmp_to("Do") == 0) {
            c->loop_type = ContinueStatement::DO;
            advance();
        } else if (val.nocasecmp_to("While") == 0) {
            c->loop_type = ContinueStatement::WHILE;
            advance();
        } else if (val.nocasecmp_to("Oscillate") == 0) {
            c->loop_type = ContinueStatement::OSCILLATE;
            advance();
        } else if (val.nocasecmp_to("Repeat") == 0) {
            c->loop_type = ContinueStatement::REPEAT;
            advance();
        } else if (val.nocasecmp_to("Cycle") == 0) {
            c->loop_type = ContinueStatement::CYCLE;
            advance();
        }
    }
    return c;
}

Statement* VisualGasicParser::parse_assignment_or_call() {
    ExpressionNode* head = nullptr;

    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") {
        advance(); // Eat .
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
             MemberAccessNode* ma = static_cast<MemberAccessNode*>(register_node(new MemberAccessNode()));
             ExpressionNode* ctx = static_cast<ExpressionNode*>(register_node(new ExpressionNode()));
             ctx->type = ExpressionNode::WITH_CONTEXT;
             ma->base_object = ctx;
             ma->member_name = peek().value;
             head = ma;
             advance();
        } else {
             UtilityFunctions::print("Parser Error: Expected Identifier after .");
             return nullptr;
        }
    } else {
        String name = peek().value;
        advance();
           if (name.nocasecmp_to("Me") == 0) {
               head = static_cast<ExpressionNode*>(register_node(new ExpressionNode()));
               head->type = ExpressionNode::ME;
           } else {
               VariableNode* var = static_cast<VariableNode*>(register_node(new VariableNode()));
               var->name = name;
               head = var;
           }
    }
    
    // Parse chain of dots and parens to build the L-Value expression
    while(true) {
        if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ".") {
            advance();
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                 MemberAccessNode* ma = static_cast<MemberAccessNode*>(register_node(new MemberAccessNode()));
                 ma->base_object = head;
                 ma->member_name = peek().value;
                 head = ma;
                 advance();
            } else {
                 UtilityFunctions::print("Parser Error: Expected Identifier after .");
                 break;
            }
        }
        else if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
             advance(); // Eat (
             ArrayAccessNode* aa = static_cast<ArrayAccessNode*>(register_node(new ArrayAccessNode()));
             aa->base = head;
             
             if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                 while(true) {
                     {
                         ExpressionNode* _tmp = parse_expression();
                         if (_tmp) { aa->indices.push_back(_tmp); unregister_node(_tmp); }
                     }
                     if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                     break;
                 }
             }
             if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                  UtilityFunctions::print("Parser Error: Expected )");
             }
             head = aa;
        }
        else if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "[") {
             advance(); // Eat [
             ArrayAccessNode* aa = static_cast<ArrayAccessNode*>(register_node(new ArrayAccessNode()));
             aa->base = head;

             if (!check(VisualGasicTokenizer::TOKEN_OPERATOR) || peek().value != "]") {
                 while(true) {
                     {
                         ExpressionNode* _tmp = parse_expression();
                         if (_tmp) { aa->indices.push_back(_tmp); unregister_node(_tmp); }
                     }
                     if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                     break;
                 }
             }
             if (!(check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "]")) {
                  UtilityFunctions::print("Parser Error: Expected ]");
             } else {
                  advance(); // Eat ]
             }
             head = aa;
        } else {
             break;
        }
    }

    if (check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        String op = peek().value;
        if (op == "=") {
            advance(); // Eat =
            // Defensive: sometimes tokenizer/positions can leave stray '=' tokens; skip any additional '=' to reach RHS
            while (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "=") {
                advance();
            }
             
            if (current_module && current_module->option_explicit && head->type == ExpressionNode::VARIABLE) {
                String var_name = ((VariableNode*)head)->name;
                bool declared = false;
                
                for(int i=0; i<current_module->variables.size(); i++) {
                    if (current_module->variables[i]->name.nocasecmp_to(var_name) == 0) {
                        declared = true; break;
                    }
                }
                if (!declared) {
                     for(int i=0; i<current_module->constants.size(); i++) {
                         if (current_module->constants[i]->name.nocasecmp_to(var_name) == 0) {
                             declared = true; break;
                         }
                     }
                }
            }
            
            AssignmentStatement* assign = static_cast<AssignmentStatement*>(register_node(new AssignmentStatement()));
            assign->target = head;
            {
                ExpressionNode* _tmp = parse_expression();
                assign->value = _tmp;
                unregister_node(_tmp);
            }
            return assign;

        } else if (op == "+=" || op == "-=" || op == "*=" || op == "/=" || op == "&=" || op == "\\=" || op == "^=" || op == "<<=" || op == ">>=") {
            advance(); // Eat Op
            
            AssignmentStatement* assign = static_cast<AssignmentStatement*>(register_node(new AssignmentStatement()));
            assign->target = head; 
            ExpressionNode* lhs_read = head->duplicate();
            
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            bin->left = lhs_read;
            {
                ExpressionNode* _tmp = parse_expression();
                bin->right = _tmp;
                unregister_node(_tmp);
            }
            
            if (op == "+=") bin->op = "+";
            else if (op == "-=") bin->op = "-";
            else if (op == "*=") bin->op = "*";
            else if (op == "/=") bin->op = "/";
            else if (op == "&=") bin->op = "&";
            else if (op == "\\=") bin->op = "\\";
            else if (op == "^=") bin->op = "^";
            else if (op == "<<=") bin->op = "<<";
            else if (op == ">>=") bin->op = ">>";
            
            assign->value = bin;
            return assign;

        } else if (op == "++" || op == "--") {
            advance(); // Eat Op

            AssignmentStatement* assign = static_cast<AssignmentStatement*>(register_node(new AssignmentStatement()));
            assign->target = head;
            ExpressionNode* lhs_read = head->duplicate();
            
            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            bin->left = lhs_read;
            
            LiteralNode* one = static_cast<LiteralNode*>(register_node(new LiteralNode()));
            one->value = 1;
            bin->right = one;
            
            if (op == "++") bin->op = "+";
            else bin->op = "-";
            
            assign->value = bin;
            return assign;
        }
    }

    // Keyword-based compound assignment: And= Or= Xor= Mod=
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        String kw = String(peek().value).to_lower();
        if ((kw == "and" || kw == "or" || kw == "xor" || kw == "mod") &&
            current_pos + 1 < (int)tokens.size() &&
            tokens[current_pos + 1].type == VisualGasicTokenizer::TOKEN_OPERATOR &&
            String(tokens[current_pos + 1].value) == "=") {

            String bin_op = peek().value; // Preserve keyword casing
            advance(); // Eat keyword (And/Or/Xor/Mod)
            advance(); // Eat =

            AssignmentStatement* assign = static_cast<AssignmentStatement*>(register_node(new AssignmentStatement()));
            assign->target = head;
            ExpressionNode* lhs_read = head->duplicate();

            BinaryOpNode* bin = static_cast<BinaryOpNode*>(register_node(new BinaryOpNode()));
            bin->left = lhs_read;
            {
                ExpressionNode* _tmp = parse_expression();
                bin->right = _tmp;
                unregister_node(_tmp);
            }
            bin->op = bin_op;

            assign->value = bin;
            return assign;
        }
    }
    
    // Call Statement conversion
            CallStatement* call = static_cast<CallStatement*>(register_node(new CallStatement()));
    
    if (head->type == ExpressionNode::ARRAY_ACCESS) {
        ArrayAccessNode* aa = (ArrayAccessNode*)head;
        ExpressionNode* callee = aa->base;
        aa->base = nullptr; 
        
           // Transfer indices to call arguments and unregister them from the parser tracker
           for (int i = 0; i < aa->indices.size(); i++) {
              ExpressionNode* idx = aa->indices[i];
              if (idx) {
                 call->arguments.push_back(idx);
                 unregister_node(idx);
              }
           }
           aa->indices.clear(); 

           if (callee->type == ExpressionNode::VARIABLE) {
              call->method_name = ((VariableNode*)callee)->name;
              unregister_node(callee); delete callee; 
           } else if (callee->type == ExpressionNode::MEMBER_ACCESS) {
               MemberAccessNode* ma = (MemberAccessNode*)callee;
               call->method_name = ma->member_name;
               call->base_object = ma->base_object;
               ma->base_object = nullptr; 
               unregister_node(ma); delete ma;
           }
           unregister_node(aa); delete aa;
    } else if (head->type == ExpressionNode::VARIABLE) {
         call->method_name = ((VariableNode*)head)->name;
            unregister_node(head); delete head;
    } else if (head->type == ExpressionNode::MEMBER_ACCESS) {
         MemberAccessNode* ma = (MemberAccessNode*)head;
         call->method_name = ma->member_name;
         call->base_object = ma->base_object;
         ma->base_object = nullptr;
            unregister_node(head); delete head;
    } else {
            unregister_node(head); delete head; 
    }
    
    if (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF) &&
        !check(VisualGasicTokenizer::TOKEN_COLON) &&
        !(check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == ":")) {
        
        if (!call->arguments.is_empty()) {
             if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
        }
        
        while (true) {
            ExpressionNode* expr = parse_expression();
            if (expr) { call->arguments.push_back(expr); unregister_node(expr); }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                continue;
            }
            break;
        }
    }

    return call;
}

StructDefinition* VisualGasicParser::parse_struct() {
    advance(); // Eat Type
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        UtilityFunctions::print("Parser Error: Expected struct name after Type");
        return nullptr;
    }
    
    StructDefinition* def = static_cast<StructDefinition*>(register_node(new StructDefinition()));
    def->name = peek().value;
    advance();
    
    // Check for newline
    if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
        advance();
    }
    
    while (!is_at_end()) {
        VisualGasicTokenizer::Token t = peek();
        // UtilityFunctions::print("ParseStruct Loop: ", t.value, " Type: ", t.type);

        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("End") == 0) {
            advance();
            if (match(VisualGasicTokenizer::TOKEN_KEYWORD) && String(previous().value).nocasecmp_to("Type") == 0) {
                 break;
            }
            // Ignore stray 'End' inside struct or treat as member if identifier check passes?
            // Actually if we consumed End we must handle it. 
            // If it wasn't End Type, it might be End Sub (Error) or End something else.
            // But for now let's assume if it wasn't End Type, we just continue (missing member name loop will handle)
        }
        
        // Handle Member Definition: Name As Type
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            StructMember member;
            member.name = peek().value;
            advance();
            
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
                advance(); // Eat As
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    member.type = peek().value;
                    advance();
                    
                    // Fixed-length string: As String * 30
                    if (member.type.nocasecmp_to("String") == 0 && check(VisualGasicTokenizer::TOKEN_OPERATOR) && String(peek().value) == "*") {
                        advance(); // Eat *
                        if (check(VisualGasicTokenizer::TOKEN_LITERAL_INTEGER)) {
                            member.fixed_length = String(peek().value).to_int();
                            advance();
                        }
                    }
                }
            } else {
                member.type = "Variant";
            }
            
            def->members.push_back(member);
            // UtilityFunctions::print("Parser: Added member ", member.name, " As ", member.type, " to ", def->name);
            
            // Expect newline
             if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
                advance();
            }
        } else if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) {
             advance();
        } else {
             // Unexpected
             advance(); 
        }
    }
    
    return def;
}

static bool _sub_implements_method(SubDefinition* sub, const String& iface_name, const String& method_name) {
    if (!sub) return false;
    if (sub->name.nocasecmp_to(method_name) == 0) return true;
    if (sub->name.nocasecmp_to(iface_name + String("_") + method_name) == 0) return true;
    if (!sub->implements_interface.is_empty()
        && sub->implements_interface.nocasecmp_to(iface_name) == 0
        && sub->implements_member.nocasecmp_to(method_name) == 0) {
        return true;
    }
    return false;
}

static InterfaceDefinition* _find_interface(ModuleNode* module, const String& name) {
    if (!module) return nullptr;
    for (int i = 0; i < module->interfaces.size(); i++) {
        InterfaceDefinition* iface = module->interfaces[i];
        if (iface && iface->name.nocasecmp_to(name) == 0) return iface;
    }
    return nullptr;
}

static void _warn_missing_interface_methods(const String& owner, InterfaceDefinition* iface, const Vector<SubDefinition*>& subs) {
    if (!iface) return;
    for (int m = 0; m < iface->methods.size(); m++) {
        const String& method_name = iface->methods[m].name;
        bool found = false;
        for (int s = 0; s < subs.size(); s++) {
            if (_sub_implements_method(subs[s], iface->name, method_name)) {
                found = true;
                break;
            }
        }
        if (!found) {
            UtilityFunctions::push_warning(
                "[VG] Warning: " + owner + " Implements " + iface->name
                + " but has no " + method_name + " or " + iface->name + String("_") + method_name + ".",
                __FUNCTION__, __FILE__, __LINE__);
        }
    }
}

static void _check_interface_implementations(ModuleNode* module) {
    if (!module) return;
    for (int i = 0; i < module->implements_list.size(); i++) {
        InterfaceDefinition* iface = _find_interface(module, module->implements_list[i]);
        if (!iface) continue;
        _warn_missing_interface_methods("Module", iface, module->subs);
    }
    for (int c = 0; c < module->class_defs.size(); c++) {
        ClassDefinition* cls = module->class_defs[c];
        if (!cls) continue;
        for (int i = 0; i < cls->implements_list.size(); i++) {
            InterfaceDefinition* iface = _find_interface(module, cls->implements_list[i]);
            if (!iface) continue;
            _warn_missing_interface_methods("Class '" + cls->name + "'", iface, cls->methods);
        }
    }
}

// ── Interface ... End Interface (signatures only) ──
InterfaceDefinition* VisualGasicParser::parse_interface() {
    advance(); // Eat Interface
    while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();

    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        error("Expected interface name after 'Interface'");
        return nullptr;
    }

    InterfaceDefinition* iface = static_cast<InterfaceDefinition*>(register_node(new InterfaceDefinition()));
    iface->name = peek().value;
    advance();

    while (!is_at_end() && error_count < MAX_ERRORS) {
        while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        if (is_at_end()) break;

        VisualGasicTokenizer::Token t = peek();
        String val = String(t.value).to_lower();

        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)
            && val == "end") {
            VisualGasicTokenizer::Token next = peek(1);
            if (String(next.value).nocasecmp_to("interface") == 0) {
                current_pos += 2;
                break;
            }
        }

        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && (val == "public" || val == "private")) {
            advance();
            continue;
        }

        bool is_function = (val == "function");
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER)
            && (val == "sub" || val == "function")) {
            advance();
            if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                error("Expected method name in Interface '" + iface->name + "'");
                break;
            }
            InterfaceMethodSig method;
            method.is_function = is_function;
            method.name = peek().value;
            advance();

            if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                advance();
                if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    while (!is_at_end()) {
                        Parameter param;
                        if (_token_is_word(peek(), "byval")) {
                            param.is_by_ref = false;
                            advance();
                        } else if (_token_is_word(peek(), "byref")) {
                            param.is_by_ref = true;
                            advance();
                        } else if (_token_is_word(peek(), "optional")) {
                            param.is_optional = true;
                            advance();
                        }
                        if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                            error("Expected parameter name in Interface '" + iface->name + "." + method.name + "'");
                            break;
                        }
                        param.name = peek().value;
                        advance();
                        consume_array_parameter_parens(param.is_array);
                        if (_token_is_word(peek(), "as")) {
                            advance();
                            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                                param.type_hint = peek().value;
                                advance();
                            }
                            consume_array_parameter_parens(param.is_array);
                        }
                        method.parameters.push_back(param);
                        if (match(VisualGasicTokenizer::TOKEN_COMMA)) continue;
                        break;
                    }
                }
                if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    error("Expected ) after Interface method parameters");
                }
            }

            if (_token_is_word(peek(), "as")) {
                advance();
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    method.return_type = peek().value;
                    advance();
                    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                        advance();
                        if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            advance();
                            method.return_type += "()";
                        }
                    }
                }
            }
            iface->methods.push_back(method);
            continue;
        }

        error("Expected Sub, Function, or End Interface in '" + iface->name + "'");
        advance();
    }

    return iface;
}

// ── Class ... End Class ──
ClassDefinition* VisualGasicParser::parse_class() {
    advance(); // Eat 'Class'

    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected class name after 'Class'");
        return nullptr;
    }

    ClassDefinition* cls = static_cast<ClassDefinition*>(register_node(new ClassDefinition()));
    cls->name = peek().value;
    advance();

    // Skip newlines before checking for Inherits
    while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();

    // Optional: Inherits BaseClass
    if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && String(peek().value).nocasecmp_to("inherits") == 0) {
        advance(); // Eat Inherits
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            cls->base_class = peek().value;
            advance();
        }
    }

    while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();

    // Optional: Implements IFace[, IFace2]
    if ((check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) && String(peek().value).nocasecmp_to("implements") == 0) {
        advance();
        while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) {
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                cls->implements_list.push_back(peek().value);
                advance();
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
                continue;
            }
            break;
        }
    }

    // Skip newlines
    while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();

    // Parse class body
    while (!is_at_end() && error_count < MAX_ERRORS) {
        VisualGasicTokenizer::Token t = peek();

        // Skip newlines
        if (t.type == VisualGasicTokenizer::TOKEN_NEWLINE) { advance(); continue; }

        // End Class
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) &&
            String(t.value).nocasecmp_to("end") == 0) {
            VisualGasicTokenizer::Token next = peek(1);
            if (String(next.value).nocasecmp_to("class") == 0) {
                current_pos += 2; // Eat End Class
                break;
            }
        }

        String val = String(t.value).to_lower();

        // Visibility modifier — peek ahead to see what it applies to
        bool is_public_member = true;
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && (val == "public" || val == "private")) {
            is_public_member = (val == "public");
            advance(); // Eat Public/Private
            t = peek();
            val = String(t.value).to_lower();
        }

        // Sub / Function → method
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) &&
            (val == "sub" || val == "function")) {
            SubDefinition* method = parse_sub();
            if (method) {
                // Check for Class_Initialize / Class_Terminate
                if (method->name.nocasecmp_to("Class_Initialize") == 0) {
                    cls->class_initialize = method;
                } else if (method->name.nocasecmp_to("Class_Terminate") == 0) {
                    cls->class_terminate = method;
                }
                cls->methods.push_back(method);
                unregister_node(method);
            }
            continue;
        }

        // Property Get/Let/Set
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && val == "property") {
            PropertyDefinition* prop = parse_property();
            if (prop) {
                cls->properties.push_back(prop);
                unregister_node(prop);
            }
            continue;
        }

        // Dim / member variable
        if (t.type == VisualGasicTokenizer::TOKEN_KEYWORD && val == "dim") {
            DimStatement* dim = parse_dim();
            if (dim) {
                VariableDefinition* v = static_cast<VariableDefinition*>(register_node(new VariableDefinition()));
                v->name = dim->variable_name;
                v->type = dim->type_name;
                v->visibility = is_public_member ? VIS_PUBLIC : VIS_PRIVATE;
                for (int i = 0; i < dim->array_sizes.size(); i++) {
                    ExpressionNode* expr = dim->array_sizes[i];
                    if (expr && expr->type == ExpressionNode::LITERAL) {
                        v->array_sizes.push_back((int)((LiteralNode*)expr)->value);
                    } else {
                        v->array_sizes.push_back(0);
                    }
                }
                cls->members.push_back(v);
                unregister_node(v);
                unregister_node(dim);
                delete dim;
            }
            continue;
        }

        // Bare identifier with As → member field (no Dim prefix, VB6 style)
        if (t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) {
            String member_name = t.value;
            advance();

            // Optional fixed-size array declaration: Public arr(N[, M...]) As Type
            Vector<int> member_array_sizes;
            if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                advance(); // Eat (
                while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
                    ExpressionNode* size_expr = parse_expression();
                    if (size_expr && size_expr->type == ExpressionNode::LITERAL) {
                        member_array_sizes.push_back((int)((LiteralNode*)size_expr)->value);
                    } else {
                        member_array_sizes.push_back(0);
                    }
                    if (size_expr) { delete size_expr; }
                    if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                        advance();
                    } else {
                        break;
                    }
                }
                if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) advance(); // Eat )
            }

            String member_type = "Variant";
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("as") == 0) {
                advance(); // Eat As
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    member_type = peek().value;
                    advance();
                }
            }
            VariableDefinition* v = static_cast<VariableDefinition*>(register_node(new VariableDefinition()));
            v->name = member_name;
            v->type = member_type;
            v->visibility = is_public_member ? VIS_PUBLIC : VIS_PRIVATE;
            v->array_sizes = member_array_sizes;
            cls->members.push_back(v);
            unregister_node(v);
            continue;
        }

        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) && val == "implements") {
            advance();
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                cls->implements_list.push_back(peek().value);
                advance();
            }
            continue;
        }

        // Event declaration
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD && val == "event")
                || (val == "signal" && peek(1).type == VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            EventDefinition* evt = parse_event();
            if (evt) {
                cls->events.push_back(evt);
                unregister_node(evt);
            }
            continue;
        }

        // Unknown token — skip
        advance();
    }

    return cls;
}

// ── Property Get/Let/Set ... End Property ──
PropertyDefinition* VisualGasicParser::parse_property() {
    advance(); // Eat 'Property'

    PropertyDefinition* prop = static_cast<PropertyDefinition*>(register_node(new PropertyDefinition()));

    // Get / Let / Set
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        String accessor = String(peek().value).to_lower();
        advance();
        if (accessor == "get") {
            prop->property_type = PropertyDefinition::PROP_GET;
        } else if (accessor == "let") {
            prop->property_type = PropertyDefinition::PROP_LET;
        } else if (accessor == "set") {
            prop->property_type = PropertyDefinition::PROP_SET;
        } else {
            error("Expected Get, Let, or Set after Property");
            return prop;
        }
    }

    // Property name
    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        prop->name = peek().value;
        advance();
    }

    // Parameters (for Property Let/Set: includes the value parameter)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // Eat (
        while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
            Parameter param;
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                param.name = peek().value;
                advance();
                consume_array_parameter_parens(param.is_array);
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("as") == 0) {
                    advance();
                    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                        param.type_hint = peek().value;
                        advance();
                    }
                    consume_array_parameter_parens(param.is_array);
                }
                prop->parameters.push_back(param);
            }
            if (!match(VisualGasicTokenizer::TOKEN_COMMA)) break;
        }
        if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) advance(); // Eat )
    }

    // Return type for Property Get
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("as") == 0) {
        advance(); // Eat As
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            prop->return_type = peek().value;
            advance();
        }
    }

    // Skip to newline
    while (!is_at_end() && peek().type != VisualGasicTokenizer::TOKEN_NEWLINE) advance();

    // Parse body until End Property
    while (!is_at_end() && error_count < MAX_ERRORS) {
        VisualGasicTokenizer::Token t = peek();

        if (t.type == VisualGasicTokenizer::TOKEN_NEWLINE) { advance(); continue; }

        // End Property
        if ((t.type == VisualGasicTokenizer::TOKEN_KEYWORD || t.type == VisualGasicTokenizer::TOKEN_IDENTIFIER) &&
            String(t.value).nocasecmp_to("end") == 0) {
            VisualGasicTokenizer::Token next = peek(1);
            if (String(next.value).nocasecmp_to("property") == 0) {
                prop->end_line = t.line;
                current_pos += 2; // Eat End Property
                break;
            }
        }

        Statement* stmt = parse_statement();
        if (stmt) {
            prop->body.push_back(stmt);
            unregister_node(stmt);
        } else if (!is_at_end()) {
            advance(); // Skip colon separator or unknown token to avoid infinite loop
        }
    }

    return prop;
}

PrintStatement* VisualGasicParser::parse_print() {
    advance(); // Eat Print
    PrintStatement* stmt = static_cast<PrintStatement*>(register_node(new PrintStatement()));
    
    // Check for #1
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "#") {
        advance(); // Eat #
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->file_number = _tmp;
            unregister_node(_tmp);
        }
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
        }
    }
    
    // Parse first expression
    if (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF) && !check(VisualGasicTokenizer::TOKEN_COLON)) {
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->expression = _tmp;
            unregister_node(_tmp);
        }
        // Parse additional expressions separated by ; or ,
        while (check(VisualGasicTokenizer::TOKEN_SEMICOLON) || check(VisualGasicTokenizer::TOKEN_COMMA)) {
            bool was_semicolon = check(VisualGasicTokenizer::TOKEN_SEMICOLON);
            advance(); // Eat ; or ,
            // If semicolon at end of line = suppress newline
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF) || check(VisualGasicTokenizer::TOKEN_COLON)) {
                if (was_semicolon) stmt->suppress_newline = true;
                break;
            }
            ExpressionNode* _tmp = parse_expression();
            if (_tmp) {
                stmt->extra_expressions.push_back(_tmp);
                unregister_node(_tmp);
            }
        }
    }
    
    return stmt;
}

WriteStatement* VisualGasicParser::parse_write() {
    advance(); // Eat Write
    WriteStatement* stmt = static_cast<WriteStatement*>(register_node(new WriteStatement()));

    // Expect #N
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "#") {
        advance(); // Eat #
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->file_number = _tmp;
            unregister_node(_tmp);
        }
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
        }
    }

    // Parse comma-separated expressions
    while (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF) && !check(VisualGasicTokenizer::TOKEN_COLON)) {
        {
            ExpressionNode* _tmp = parse_expression();
            if (_tmp) { stmt->expressions.push_back(_tmp); unregister_node(_tmp); }
        }
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            continue;
        }
        break;
    }

    return stmt;
}

OpenStatement* VisualGasicParser::parse_open() {
    advance(); // Eat Open
    
    // Open path For Mode As #Num
    OpenStatement* stmt = static_cast<OpenStatement*>(register_node(new OpenStatement()));
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->path = _tmp;
        unregister_node(_tmp);
    }
    
    if (!stmt->path) {
        error("Open requires a file path");
        return stmt;
    }
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("For") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String m = peek().value;
            if (m.nocasecmp_to("Input") == 0) stmt->mode = OpenStatement::MODE_INPUT;
            else if (m.nocasecmp_to("Output") == 0) stmt->mode = OpenStatement::MODE_OUTPUT;
            else if (m.nocasecmp_to("Append") == 0) stmt->mode = OpenStatement::MODE_APPEND;
            else if (m.nocasecmp_to("Binary") == 0) stmt->mode = OpenStatement::MODE_BINARY;
            else if (m.nocasecmp_to("Random") == 0) stmt->mode = OpenStatement::MODE_RANDOM;
            else error("Unknown Open mode: " + m);
            advance();
        } else {
            error("Open requires Input, Output, Append, Binary, or Random after For");
        }
    } else {
        error("Open requires For followed by a file mode");
        return stmt;
    }
    
    // Len=N for Random mode
    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(peek().value).nocasecmp_to("Len") == 0) {
        advance(); // Eat Len
        if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "=") {
            advance(); // Eat =
            Variant len_val = peek().value;
            stmt->record_length = (int)len_val;
            advance();
        }
    }
    
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "#") {
            advance();
        } 
        {
            ExpressionNode* _tmp = parse_expression();
            stmt->file_number = _tmp;
            unregister_node(_tmp);
        }
    } else {
        error("Open requires As followed by a file number");
    }
    if (!stmt->file_number) error("Open requires a file number");
    
    return stmt;
}

CloseStatement* VisualGasicParser::parse_close() {
    advance(); // Eat Close
    
    CloseStatement* stmt = static_cast<CloseStatement*>(register_node(new CloseStatement()));
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "#") {
        advance();
    }
    
    if (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF)) {
         {
             ExpressionNode* _tmp = parse_expression();
             stmt->file_number = _tmp;
             unregister_node(_tmp);
         }
    }
    
    return stmt;
}

SeekStatement* VisualGasicParser::parse_seek() {
    advance(); // Eat Seek
    // Seek #FileNum, Position
    
    SeekStatement* stmt = static_cast<SeekStatement*>(register_node(new SeekStatement()));
    
    // Check #
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "#") {
        advance();
    }
    
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->file_number = _tmp;
        unregister_node(_tmp);
    }
        if (!stmt->file_number) {
        error("Expected file number in Seek statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    
    if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
        advance();
        } else {
        error("Expected comma after file number in Seek statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->position = _tmp;
        unregister_node(_tmp);
    }
    if (!stmt->position) {
        error("Expected position expression in Seek statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    
    return stmt;
}

KillStatement* VisualGasicParser::parse_kill() {
    advance(); // Eat Kill
    KillStatement* stmt = static_cast<KillStatement*>(register_node(new KillStatement()));
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->path = _tmp;
        unregister_node(_tmp);
    }
    if (!stmt->path) {
        error("Expected path expression in Kill statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    return stmt;
}

NameStatement* VisualGasicParser::parse_name() {
    advance(); // Eat Name
    NameStatement* stmt = static_cast<NameStatement*>(register_node(new NameStatement()));
    
    // Name Old As New
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->old_path = _tmp;
        unregister_node(_tmp);
    }
    if (!stmt->old_path) {
        error("Expected old file path in Name statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance();
    } else {
        error("Expected 'As' in Name statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->new_path = _tmp;
        unregister_node(_tmp);
    }
    if (!stmt->new_path) {
        error("Expected new file path in Name statement");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    
    return stmt;
}

DataStatement* VisualGasicParser::parse_data() {
    advance(); // Eat Data
    DataStatement* stmt = static_cast<DataStatement*>(register_node(new DataStatement()));
    bool trailing_slot = false;

    while (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF) &&
            !check(VisualGasicTokenizer::TOKEN_COMMENT) && !check(VisualGasicTokenizer::TOKEN_COLON)) {
        // Check for empty slot (consecutive commas: Data 1,,3)
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            LiteralNode* null_lit = static_cast<LiteralNode*>(register_node(new LiteralNode()));
            null_lit->value = Variant(); // Nothing
            stmt->values.push_back(null_lit);
            unregister_node(null_lit);
            advance(); // eat comma
            trailing_slot = true;
            continue;
        }
        trailing_slot = false;
        {
            ExpressionNode* _tmp = parse_expression();
            if (_tmp) { stmt->values.push_back(_tmp); unregister_node(_tmp); }
        }
        
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            trailing_slot = true;
        } else {
            break;
        }
    }
    if (trailing_slot) {
        LiteralNode* null_lit = static_cast<LiteralNode*>(register_node(new LiteralNode()));
        null_lit->value = Variant();
        stmt->values.push_back(null_lit);
        unregister_node(null_lit);
    }
    return stmt;
}

ReadStatement* VisualGasicParser::parse_read() {
    advance(); // Eat Read
    ReadStatement* stmt = static_cast<ReadStatement*>(register_node(new ReadStatement()));
    
    while (!check(VisualGasicTokenizer::TOKEN_NEWLINE) && !check(VisualGasicTokenizer::TOKEN_EOF)) {
        // Parse L-Values (Variables, Array elements, Properties)
        {
            ExpressionNode* _tmp = parse_expression();
            if (_tmp) { stmt->targets.push_back(_tmp); unregister_node(_tmp); }
        }
        
        // Optional: As TypeName (typed Read coercion)
        String type_name;
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
            advance(); // Eat As
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                type_name = peek().value;
                advance();
            }
        }
        stmt->type_names.push_back(type_name);
        
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
        } else {
            break;
        }
    }
    return stmt;
}

RestoreStatement* VisualGasicParser::parse_restore() {
    advance(); // Eat Restore
    RestoreStatement* stmt = static_cast<RestoreStatement*>(register_node(new RestoreStatement()));

    // Restore                        → reset tape to start
    // Restore R12Map                 → VB6 Data label (bare identifier; not a variable lookup)
    // Restore "R" + CStr(id) + "Map" → evaluated string (missing label is a runtime error)
    // If both label1: and Dim label1 exist, Restore label1 uses the label only.
    if (check(VisualGasicTokenizer::TOKEN_NEWLINE) ||
        check(VisualGasicTokenizer::TOKEN_EOF) ||
        check(VisualGasicTokenizer::TOKEN_COLON) ||
        check(VisualGasicTokenizer::TOKEN_COMMENT)) {
        return stmt;
    }

    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        VisualGasicTokenizer::TokenType next_type = peek(1).type;
        if (next_type != VisualGasicTokenizer::TOKEN_OPERATOR &&
            next_type != VisualGasicTokenizer::TOKEN_PAREN_OPEN) {
            stmt->label_name = peek().value;
            advance();
            return stmt;
        }
    }

    ExpressionNode* expr = parse_expression();
    if (expr) {
        stmt->label_expr = expr;
        unregister_node(expr);
    }
    return stmt;
}

ClearDataStatement* VisualGasicParser::parse_clear_data() {
    advance(); // Eat ClearData
    return static_cast<ClearDataStatement*>(register_node(new ClearDataStatement()));
}

bool VisualGasicParser::parse_data_values_from_text(const String& text, Vector<ExpressionNode*>& values, String& parse_error) {
    VisualGasicTokenizer tokenizer;
    Vector<VisualGasicTokenizer::Token> source_tokens = tokenizer.tokenize(text);
    VisualGasicParser sub_parser;
    sub_parser.current_module = nullptr;
    parse_error = String();
    bool row_start = true;
    for (int i = 0; i < source_tokens.size(); i++) {
        const VisualGasicTokenizer::Token& token = source_tokens[i];
        if (token.type == VisualGasicTokenizer::TOKEN_ERROR) {
            parse_error = "line " + itos(token.line) + ": " + String(token.value);
            return false;
        }
        if (token.type == VisualGasicTokenizer::TOKEN_NEWLINE) {
            row_start = true;
        } else if (token.type != VisualGasicTokenizer::TOKEN_COMMENT && token.type != VisualGasicTokenizer::TOKEN_EOF && row_start) {
            VisualGasicTokenizer::Token header;
            header.type = VisualGasicTokenizer::TOKEN_KEYWORD;
            header.value = "Data";
            header.line = token.line;
            header.column = token.column;
            sub_parser.tokens.push_back(header);
            row_start = false;
        }
        sub_parser.tokens.push_back(token);
    }

    Vector<DataStatement*> rows;
    while (!sub_parser.is_at_end() && parse_error.is_empty()) {
        if (sub_parser.check(VisualGasicTokenizer::TOKEN_NEWLINE) || sub_parser.check(VisualGasicTokenizer::TOKEN_COMMENT)) {
            sub_parser.advance();
            continue;
        }
        DataStatement* row = sub_parser.parse_data();
        sub_parser.unregister_node(row);
        rows.push_back(row);
        if (!sub_parser.errors.is_empty()) {
            const ParsingError& err = sub_parser.errors[0];
            parse_error = "line " + itos(err.line) + ": " + err.message;
        } else if (!sub_parser.check(VisualGasicTokenizer::TOKEN_NEWLINE) && !sub_parser.check(VisualGasicTokenizer::TOKEN_COMMENT) &&
                !sub_parser.is_at_end()) {
            parse_error = "line " + itos(sub_parser.peek().line) + ": Expected comma or end of DATA row";
        }
    }
    // Transfer only after every row is valid.
    for (int i = 0; i < rows.size(); i++) {
        DataStatement* row = rows[i];
        if (parse_error.is_empty()) {
            for (int k = 0; k < row->values.size(); k++) {
                values.push_back(row->values[k]);
                row->values.write[k] = nullptr;
            }
        }
        delete row;
    }
    // Value trees own their children; drop the parser's tracking so its destructor doesn't free them again.
    sub_parser.clear_tracked_nodes();
    return parse_error.is_empty();
}

DataStatement* VisualGasicParser::parse_data_file() {
    advance(); // Eat DataFile (or identifier if parsed as such)
    
    String path;
    if (check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
        path = peek().value;
        advance();
    } else {
        error("Expected file path string after DataFile");
        return nullptr;
    }
    
    Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ);
    if (file.is_null()) {
        error("Could not open DataFile: " + path);
        return nullptr;
    }
    
    int64_t flen = file->get_length();
    if (flen < 0) {
        error("Could not read DataFile length: " + path);
        return nullptr;
    }
    PackedByteArray raw = file->get_buffer(flen);
    file->close();
    if (raw.size() != flen) {
        error("Could not read DataFile: " + path);
        return nullptr;
    }
    
    DataStatement* stmt = static_cast<DataStatement*>(register_node(new DataStatement()));
    stmt->source_path = path;
    
    if (VisualGasicVgd::is_vgd_magic(raw)) {
        Ref<VGMemoryBuffer> mbuf;
        VgdHeader hdr;
        String vgd_err;
        if (!VisualGasicVgd::parse_bytes(raw, mbuf, hdr, vgd_err)) {
            error("DataFile VGD parse failed: " + vgd_err);
            unregister_node(stmt);
            delete stmt;
            return nullptr;
        }
        stmt->memory_buffer = mbuf;
        stmt->vgd_kind = hdr.kind;
        stmt->vgd_width = (int)hdr.width;
        stmt->vgd_height = (int)hdr.height;
        stmt->vgd_elem_size = (int)hdr.elem_size;
        stmt->vgd_palette_id = (int)hdr.palette_id;
        return stmt;
    }
    
    String content = raw.get_string_from_utf8();
    String parse_error;
    if (!parse_data_values_from_text(content, stmt->values, parse_error)) {
        error("DataFile '" + path + "': " + parse_error);
        unregister_node(stmt);
        delete stmt;
        return nullptr;
    }
    return stmt;
}

LoadDataStatement* VisualGasicParser::parse_load_data() {
    advance(); // Eat LoadData
    
    LoadDataStatement* stmt = static_cast<LoadDataStatement*>(register_node(new LoadDataStatement()));
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->path_expression = _tmp;
        unregister_node(_tmp);
    }
    if (!stmt->path_expression) {
        error("Expected string expression for file path after LoadData");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    return stmt;
}

LoadDataStatement* VisualGasicParser::parse_data_from_string() {
    advance(); // Eat DataFromString
    
    LoadDataStatement* stmt = static_cast<LoadDataStatement*>(register_node(new LoadDataStatement()));
    stmt->is_from_string = true;
    {
        ExpressionNode* _tmp = parse_expression();
        stmt->path_expression = _tmp;
        unregister_node(_tmp);
    }
    if (!stmt->path_expression) {
        error("Expected string expression after DataFromString");
        unregister_node(stmt); delete stmt;
        return nullptr;
    }
    return stmt;
}

InputStatement* VisualGasicParser::parse_input(bool is_line) {
    if (is_line) advance(); // Input token
    else advance(); // Eat Input
    
    InputStatement* stmt = static_cast<InputStatement*>(register_node(new InputStatement()));
    stmt->is_line_input = is_line;
    
    // Check #
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "#") {
        advance();
        stmt->file_number = parse_expression();
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) advance();
    } else {
        // Console Input
        // Not supporting prompt string for now: Input "Prompt", var
        if (check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
             // Consume prompt? Or error?
             // BASIC: Input ["Prompt",] var
             advance();
             if (check(VisualGasicTokenizer::TOKEN_COMMA) || check(VisualGasicTokenizer::TOKEN_COLON)) advance(); // semicolon also allowed?
        }
    }
    
    // Variables
    while(true) {
        // Need to parse L-Value expression. 
        // We can reuse parse_expression but we need to verify it's an L-Value later?
        // Or duplicate the logic?
        // parse_expression will parse Variable, Member, Array.
        {
            ExpressionNode* _tmp = parse_expression();
            if (_tmp) { stmt->variables.push_back(_tmp); unregister_node(_tmp); }
        }
        
        if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
            advance();
            continue;
        }
        break;
    }
    
    return stmt;
}

ExitStatement* VisualGasicParser::parse_exit() {
    advance(); // consume Exit
    
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) || check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        String type = String(peek().value).to_lower();
        
        ExitStatement* s = static_cast<ExitStatement*>(register_node(new ExitStatement()));
        bool valid = false;
        
        if (type == "sub") {
            s->exit_type = ExitStatement::EXIT_SUB;
            valid = true;
        } else if (type == "function") {
            s->exit_type = ExitStatement::EXIT_FUNCTION;
            valid = true;
        } else if (type == "for") {
            s->exit_type = ExitStatement::EXIT_FOR;
            valid = true;
        } else if (type == "do") {
            s->exit_type = ExitStatement::EXIT_DO;
            valid = true;
        } else if (type == "while") {
            // Exit While (v4.4.0) -- VB6's While/Wend never had Exit While
            // (only VB.NET added it); VG adds it for convenience. Codegen
            // treats it identically to Exit Do/Exit For: it targets the
            // nearest enclosing loop of any kind via loop_exit_jumps.
            s->exit_type = ExitStatement::EXIT_WHILE;
            valid = true;
        } else if (type == "oscillate") {
            s->exit_type = ExitStatement::EXIT_OSCILLATE;
            valid = true;
        } else if (type == "repeat") {
            s->exit_type = ExitStatement::EXIT_REPEAT;
            valid = true;
        } else if (type == "cycle") {
            s->exit_type = ExitStatement::EXIT_CYCLE;
            valid = true;
        }
        
        if (valid) {
            advance();
            return s;
        } else {
            unregister_node(s); delete s;
            return nullptr;
        }
    }
    return nullptr; 
}

ConstStatement* VisualGasicParser::parse_const() {
    advance(); // Eat Const
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        UtilityFunctions::print("Parser Error: Expected constant name");
        return nullptr;
    }
    
    ConstStatement* s = static_cast<ConstStatement*>(register_node(new ConstStatement()));
    s->name = peek().value;
    advance();
    
    // Optional As Type (Ignore)
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance();
        advance(); // Eat type name
    }
    
    // = Value
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "=") {
        advance();
        {
            ExpressionNode* _tmp = parse_expression();
            s->value = _tmp;
            unregister_node(_tmp);
        }
    } else {
        UtilityFunctions::print("Parser Error: Expected = in Const definition");
    }
    
    return s;
}

ReDimStatement* VisualGasicParser::parse_redim() {
    advance(); // Eat ReDim
    
    ReDimStatement* s = static_cast<ReDimStatement*>(register_node(new ReDimStatement()));
    
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("preserve") == 0) {
        s->preserve = true;
        advance();
    }
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        UtilityFunctions::print("Parser Error: Expected variable name after ReDim");
        unregister_node(s); delete s;
        return nullptr;
    }
    
    s->variable_name = peek().value;
    advance();
    
    // Must be array: (Size)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance();
        if (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
            while (true) {
                {
                    ExpressionNode* _tmp = parse_expression();
                    if (_tmp) { s->array_sizes.push_back(_tmp); unregister_node(_tmp); }
                }
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                } else {
                    break;
                }
            }
        }
        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
             UtilityFunctions::print("Parser Error: Expected ')' in ReDim");
        }
    } else {
         UtilityFunctions::print("Parser Error: ReDim expects array bounds like ReDim A(1)");
    }
    
    // Ignore optional 'As Type'
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) advance(); // Eat Type
    }
    
    return s;
}

EraseStatement* VisualGasicParser::parse_erase() {
    advance(); // Eat Erase
    
    EraseStatement* s = static_cast<EraseStatement*>(register_node(new EraseStatement()));
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        UtilityFunctions::print("Parser Error: Expected variable name after Erase");
        unregister_node(s); delete s;
        return nullptr;
    }
    
    s->variable_name = peek().value;
    advance();
    
    return s;
}

TryStatement* VisualGasicParser::parse_try() {
    advance(); // Eat Try
    
    TryStatement* s = static_cast<TryStatement*>(register_node(new TryStatement()));
    
    // Parse Try Block
    while (!is_at_end()) {
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
             String kwa = String(peek().value).to_lower();
             if (kwa == "catch" || kwa == "finally" || kwa == "end") {
                 if (kwa == "end") {
                     // Check End Try
                     if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD && String(peek(1).value).to_lower() == "try") {
                         break; 
                     }
                 } else {
                     break; // Catch or Finally
                 }
             }
        }
        
        Statement* stmt = parse_statement();
        if (stmt) { s->try_block.push_back(stmt); unregister_node(stmt); }
        else advance(); 
    }
    
    // Catch Block
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "catch") {
        s->has_catch = true;
        advance(); // Eat Catch
        
        VisualGasicTokenizer::Token vars = peek();
        // Optional Variable? Catch ex As Exception?
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            // Store exception variable name
            s->catch_var_name = peek().value;
            advance(); // Eat ident
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
                 advance(); // Eat As
                 advance(); // Eat Type (Ignore type for now, treating as generic Exception/Variant)
            }
        }
        
        while (!is_at_end()) {
             if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                 String kwa = String(peek().value).to_lower();
                 if (kwa == "finally") {
                     break;
                 }
                 if (kwa == "end") {
                      if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD && String(peek(1).value).to_lower() == "try") {
                          break;
                      }
                 }
             }
             Statement* stmt = parse_statement();
             if (stmt) { s->catch_block.push_back(stmt); unregister_node(stmt); }
             else advance();
        }
    }

    // Finally Block
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "finally") {
        advance(); // Eat Finally
        
        while (!is_at_end()) {
             if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                 String kwa = String(peek().value).to_lower();
                 if (kwa == "end") {
                      if (peek(1).type == VisualGasicTokenizer::TOKEN_KEYWORD && String(peek(1).value).to_lower() == "try") {
                          break;
                      }
                 }
             }
             Statement* stmt = parse_statement();
             if (stmt) { s->finally_block.push_back(stmt); unregister_node(stmt); }
             else advance();
        }
    }

    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end") {
        advance(); // Eat End
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "try") {
            advance(); // Eat Try
        }
    }
    
    return s;
}

RaiseStatement* VisualGasicParser::parse_raise() {
    bool is_throw = String(peek().value).nocasecmp_to("throw") == 0;
    advance(); // Eat Raise
    RaiseStatement* s = static_cast<RaiseStatement*>(register_node(new RaiseStatement()));

    // Bare `Throw` re-raises the error held in Err (the one being handled in a Catch).
    if (is_throw && (check(VisualGasicTokenizer::TOKEN_NEWLINE) || check(VisualGasicTokenizer::TOKEN_EOF) ||
            check(VisualGasicTokenizer::TOKEN_COLON))) {
        VariableNode* err_number_base = new VariableNode();
        err_number_base->name = "Err";
        MemberAccessNode* err_number = new MemberAccessNode();
        err_number->base_object = err_number_base;
        err_number->member_name = "Number";
        VariableNode* err_desc_base = new VariableNode();
        err_desc_base->name = "Err";
        MemberAccessNode* err_desc = new MemberAccessNode();
        err_desc->base_object = err_desc_base;
        err_desc->member_name = "Description";
        VariableNode* err_source_base = new VariableNode();
        err_source_base->name = "Err";
        MemberAccessNode* err_source = new MemberAccessNode();
        err_source->base_object = err_source_base;
        err_source->member_name = "Source";
        s->error_code = err_number;
        s->source = err_source;
        s->message = err_desc;
        return s;
    }
    
    {
        ExpressionNode* _tmp = parse_expression();
        s->error_code = _tmp;
        unregister_node(_tmp);
    }
    if (!s->error_code) {
        error("Expected error code in Raise statement");
    }
    
    if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
        advance();
        {
            ExpressionNode* _tmp = parse_expression();
            s->message = _tmp;
            unregister_node(_tmp);
        }
    }
    
    return s;
}

WheneverSectionStatement* VisualGasicParser::parse_whenever() {
    int whenever_line = peek().line;
    advance(); // Eat "Whenever"
    
    if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) || String(peek().value).nocasecmp_to("section") != 0) {
        error("Expected 'Section' after 'Whenever'");
        return nullptr;
    }
    advance(); // Eat "Section"
    
    WheneverSectionStatement* stmt = static_cast<WheneverSectionStatement*>(register_node(new WheneverSectionStatement()));
    stmt->line = whenever_line;
    
    // Check for optional "Local" scope modifier
    bool is_local = false;
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("local") == 0) {
        is_local = true;
        advance(); // consume "Local"
    }
    
    // Parse section name
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected section name after 'Whenever Section'");
        return nullptr;
    }
    stmt->section_name = peek().value;
    advance();
    
    // Check if this is a complex expression (starts with parentheses)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        // Complex condition expression: Whenever Section Name (expression) CallbackProc
        stmt->variable_name = ""; // No single variable for complex expressions
        
        ExpressionNode* _tmp = parse_expression(); // This will handle the entire parenthetical expression
        stmt->condition_expression = _tmp;
        unregister_node(_tmp);
        
        stmt->comparison_operator = "expression"; // Special marker for complex expressions
    } else {
        // Traditional simple variable monitoring
        // Parse variable name
        if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            error("Expected variable name in Whenever Section");
            return nullptr;
        }
        stmt->variable_name = peek().value;
        advance();
        
        // Parse comparison operator
        if (!check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            error("Expected comparison operator (Changes, Becomes, Exceeds) in Whenever Section");
            return nullptr;
        }
        String op = String(peek().value).to_lower();
        if (op != "changes" && op != "becomes" && op != "exceeds" && op != "below" && op != "between" && op != "contains") {
            error("Expected 'Changes', 'Becomes', 'Exceeds', 'Below', 'Between', or 'Contains' in Whenever Section");
            return nullptr;
        }
        stmt->comparison_operator = peek().value;
        advance();
        
        // Parse comparison value (optional for "Changes")
        if (op != "changes") {
            // Between's And is the range separator, so the bounds stop above And/Or.
            ExpressionNode* _tmp = (op == "between") ? parse_not() : parse_expression();
            stmt->comparison_value = _tmp;
            unregister_node(_tmp);
            
            // Handle "Between X And Y" syntax
            if (op == "between") {
                if (!check(VisualGasicTokenizer::TOKEN_KEYWORD) || String(peek().value).nocasecmp_to("and") != 0) {
                    error("Expected 'And' after first value in 'Between' condition");
                    return nullptr;
                }
                advance(); // consume "And"
                
                ExpressionNode* _tmp2 = parse_not();
                stmt->comparison_value2 = _tmp2;
                unregister_node(_tmp2);
            }
        }
    }
    
    // Parse callback procedure names (support comma-separated list)
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected procedure name in Whenever Section");
        return nullptr;
    }
    
    // Parse first procedure name
    stmt->callback_procedures.push_back(peek().value);
    advance();
    
    // Parse additional procedures if comma-separated
    while (check(VisualGasicTokenizer::TOKEN_COMMA)) {
        advance(); // consume comma
        if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            error("Expected procedure name after comma in Whenever Section");
            return nullptr;
        }
        stmt->callback_procedures.push_back(peek().value);
        advance();
    }

    // Optional `Debounce <ms>` / `Throttle <ms>`. Debounce is stored for the
    // existing skip rule. Throttle is accepted and ignored.
    auto consume_timing = [&](const char *p_word, uint64_t *r_ms) {
        if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || String(peek().value).nocasecmp_to(p_word) != 0) {
            return;
        }
        advance();
        uint64_t ms = 0;
        bool have_ms = false;
        if (check(VisualGasicTokenizer::TOKEN_LITERAL_INTEGER)) {
            ms = (uint64_t)(int64_t)peek().value;
            have_ms = true;
            advance();
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && String(peek().value).nocasecmp_to("ms") == 0) {
                advance();
            }
        } else if (check(VisualGasicTokenizer::TOKEN_LITERAL_FLOAT)) {
            ms = (uint64_t)(double)peek().value;
            have_ms = true;
            advance();
        } else if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
            String token = String(peek().value).to_lower();
            if (token.ends_with("ms")) {
                String digits = token.substr(0, token.length() - 2);
                if (digits.is_valid_int()) {
                    ms = (uint64_t)digits.to_int();
                    have_ms = true;
                    advance();
                }
            }
        }
        if (have_ms && r_ms != nullptr) {
            *r_ms = ms;
        }
    };
    consume_timing("debounce", &stmt->debounce_ms);
    consume_timing("throttle", nullptr);
    
    // Set scope information
    stmt->is_local_scope = is_local;
    
    return stmt;
}

SuspendWheneverStatement* VisualGasicParser::parse_suspend_whenever() {
    SuspendWheneverStatement* stmt = static_cast<SuspendWheneverStatement*>(register_node(new SuspendWheneverStatement()));
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected section name after 'Suspend Whenever'");
        return nullptr;
    }
    stmt->section_name = peek().value;
    advance();
    
    return stmt;
}

ResumeWheneverStatement* VisualGasicParser::parse_resume_whenever() {
    ResumeWheneverStatement* stmt = static_cast<ResumeWheneverStatement*>(register_node(new ResumeWheneverStatement()));
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected section name after 'Resume Whenever'");
        return nullptr;
    }
    stmt->section_name = peek().value;
    advance();
    
    return stmt;
}

void VisualGasicParser::parse_enum(bool p_is_flags) {
    // Enum Name
    // Member = Val
    // End Enum
    advance(); // Eat Enum
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
         error("Expected Enum Name");
         return;
    }
    String enum_name = peek().value;
    advance();
    
    EnumDefinition* def = static_cast<EnumDefinition*>(register_node(new EnumDefinition()));
    def->name = enum_name;
    def->is_flags = p_is_flags;
    
    int next_val = 0;
    
    while (!is_at_end()) {
         if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) { advance(); continue; }
         
         if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
             String k = String(peek().value).to_lower();
             if (k == "end") {
                 advance();
                 if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "enum") {
                     advance();
                     break;
                 }
             }
         }
         
         if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
             String mem_name = peek().value;
             advance();
             
             int val = next_val;
             if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && peek().value == "=") {
                 advance();
                 // Expect integer literal or expression (constant)
                 // For now, strict literal/constant
                ExpressionNode* expr = parse_expression();
                if (expr && expr->type == ExpressionNode::LITERAL) {
                    val = (int)((LiteralNode*)expr)->value;
                }
                if (expr) { unregister_node(expr); delete expr; }
             }
             
             EnumValue ev;
             ev.name = mem_name;
             ev.value = val;
             def->values.push_back(ev);
             
             next_val = val + 1;
         } else {
             advance(); // Skip garbage?
         }
    }
    
    if (current_module) {
        current_module->enums.push_back(def);
    } else {
        delete def;
    }
}

// === MULTITASKING PARSING FUNCTIONS ===

AsyncFunctionStatement* VisualGasicParser::parse_async_function() {
    AsyncFunctionStatement* async_func = static_cast<AsyncFunctionStatement*>(register_node(new AsyncFunctionStatement()));
    
    // Should be "Sub" or "Function" 
    bool is_function = false;
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        String kw = String(peek().value).to_lower();
        if (kw == "function") {
            is_function = true;
            advance();
        } else if (kw == "sub") {
            advance();
        } else {
            error("Expected 'Sub' or 'Function' in async declaration");
            return nullptr;
        }
    }
    
    // Function name
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected function name");
        return nullptr;
    }
    async_func->function_name = peek().value;
    advance();
    
    // Parameters
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // (
        while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
            Parameter* param = new Parameter();
            param->name = peek().value;
            advance();
            
            // Type annotation
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "as") {
                advance(); // as
                param->type_hint = peek().value;
                advance();
            }
            
            async_func->parameters.push_back(param);
            
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
            }
        }
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
    }
    
    // Return type for functions
    if (is_function && check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "as") {
        advance(); // as
        async_func->return_type = peek().value;
        advance();
        if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
            advance();
            if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                advance();
                async_func->return_type += "()";
            }
        }
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Parse body
    while (!is_at_end() && !(check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end")) {
        Statement* stmt = parse_statement();
        if (stmt) {
            async_func->body.push_back(stmt);
        } else {
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else advance();
        }
    }
    
    // End Sub/Function
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            String end_kw = String(peek().value).to_lower();
            if ((is_function && end_kw == "function") || (!is_function && end_kw == "sub")) {
                advance();
            }
        }
    }
    
    return async_func;
}

Statement* VisualGasicParser::parse_await() {
    advance(); // consume "await"
    
    // Parse the signal/coroutine expression to await
    ExpressionNode* expr = parse_expression();
    if (!expr) {
        error("Expected expression after 'Await'");
        return nullptr;
    }
    
    // Create proper AwaitStatement (v4.2.0) — compiler will emit OP_AWAIT
    AwaitStatement* await_stmt = static_cast<AwaitStatement*>(register_node(new AwaitStatement()));
    await_stmt->expression = expr;
    return await_stmt;
}

TaskRunStatement* VisualGasicParser::parse_task_run() {
    TaskRunStatement* task = static_cast<TaskRunStatement*>(register_node(new TaskRunStatement()));
    
    // Optional task name
    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        task->task_name = peek().value;
        advance();
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Parse task body until "End Task"
    while (!is_at_end() && !(check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end")) {
        Statement* stmt = parse_statement();
        if (stmt) {
            task->task_body.push_back(stmt);
        } else {
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else advance();
        }
    }
    
    // End Task / End Thread
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            String et = String(peek().value).to_lower();
            if (et == "task" || et == "thread") {
                advance();
            }
        }
    }
    
    return task;
}

TaskWaitStatement* VisualGasicParser::parse_task_wait() {
    TaskWaitStatement* wait_stmt = static_cast<TaskWaitStatement*>(register_node(new TaskWaitStatement()));
    
    String wait_type = String(peek().value).to_lower();
    advance();
    
    if (wait_type == "waitall") {
        wait_stmt->wait_all = true;
    } else if (wait_type == "waitany") {
        wait_stmt->wait_all = false;
    } else {
        wait_stmt->wait_all = true; // default
    }
    
    // Parse task names
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // (
        while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
                wait_stmt->task_names.push_back(peek().value);
                advance();
            }
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
            }
        }
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
    } else if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        // Support bare identifier: Task Wait SumTask
        wait_stmt->task_names.push_back(peek().value);
        advance();
    }
    
    return wait_stmt;
}

ParallelForStatement* VisualGasicParser::parse_parallel_for() {
    ParallelForStatement* par_for = static_cast<ParallelForStatement*>(register_node(new ParallelForStatement()));
    
    // Variable name
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER) && !check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
        error("Expected loop variable name");
        return nullptr;
    }
    par_for->variable_name = peek().value;
    advance();
    
    // Handle optional "As Type" declaration (e.g., Parallel For i As Integer = 0 To N)
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance(); // Eat "As"
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            advance(); // Eat type name (Integer, String, etc.)
        }
    }
    
    // = (comes as TOKEN_OPERATOR)
    if (!match(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        error("Expected = in Parallel For");
    }
    
    // Start expression
    par_for->start_expr = parse_expression();
    
    // To
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "to") {
        advance();
        par_for->end_expr = parse_expression();
    }
    
    // Optional Step
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "step") {
        advance();
        par_for->step_expr = parse_expression();
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Parse body
    while (!is_at_end() && !(check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "next")) {
        Statement* stmt = parse_statement();
        if (stmt) {
            par_for->body.push_back(stmt);
        } else {
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else advance();
        }
    }
    
    // Next
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "next") {
        advance();
    }
    
    return par_for;
}

ParallelSectionStatement* VisualGasicParser::parse_parallel_section() {
    ParallelSectionStatement* par_section = static_cast<ParallelSectionStatement*>(register_node(new ParallelSectionStatement()));
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Parse section body until "End Section"
    while (!is_at_end() && !(check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end")) {
        Statement* stmt = parse_statement();
        if (stmt) {
            par_section->section_body.push_back(stmt);
        } else {
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else advance();
        }
    }
    
    // End Section
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "section") {
            advance();
        }
    }
    
    return par_section;
}

// === ADVANCED TYPE SYSTEM PARSING ===

PatternMatchStatement* VisualGasicParser::parse_pattern_match() {
    PatternMatchStatement* match_stmt = static_cast<PatternMatchStatement*>(register_node(new PatternMatchStatement()));
    
    // Parse the expression to match
    match_stmt->expression = parse_expression();
    if (!match_stmt->expression) {
        error("Expected expression in Select Match");
        return nullptr;
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Parse cases
    while (!is_at_end() && !(check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end")) {
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "case") {
            MatchCase* match_case = parse_match_case();
            if (match_case) {
                match_stmt->cases.push_back(match_case);
            }
        } else {
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else advance();
        }
    }
    
    // End Select
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "end") {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "select") {
            advance();
        }
    }
    
    return match_stmt;
}

MatchCase* VisualGasicParser::parse_match_case() {
    MatchCase* match_case = new MatchCase();
    
    advance(); // consume "case"
    
    // Check for Case Else
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "else") {
        advance();
        Pattern* else_pattern = new Pattern();
        else_pattern->type = Pattern::VARIABLE_PATTERN;
        else_pattern->variable_name = "_"; // Wildcard
        match_case->pattern = else_pattern;
    } else {
        match_case->pattern = parse_pattern();
    }
    
    match(VisualGasicTokenizer::TOKEN_NEWLINE);
    
    // Parse statements until next Case or End Select
    while (!is_at_end() && !(check(VisualGasicTokenizer::TOKEN_KEYWORD) && 
           (String(peek().value).to_lower() == "case" || String(peek().value).to_lower() == "end"))) {
        Statement* stmt = parse_statement();
        if (stmt) {
            match_case->statements.push_back(stmt);
        } else {
            if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
            else advance();
        }
    }
    
    return match_case;
}

Pattern* VisualGasicParser::parse_pattern() {
    Pattern* pattern = new Pattern();
    
    // Type pattern: Success(value)
    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        String type_name = peek().value;
        advance();
        
        if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
            // Type pattern with destructuring
            pattern->type = Pattern::TYPE_PATTERN;
            pattern->type_name = type_name;
            advance(); // (
            
            while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
                Pattern* sub_pattern = new Pattern();
                sub_pattern->type = Pattern::VARIABLE_PATTERN;
                sub_pattern->variable_name = peek().value;
                pattern->sub_patterns.push_back(sub_pattern);
                advance();
                
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                }
            }
            
            match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
        } else {
            // Simple type or variable pattern
            pattern->type = Pattern::VARIABLE_PATTERN;
            pattern->variable_name = type_name;
        }
    } else if (check(VisualGasicTokenizer::TOKEN_LITERAL_INTEGER) || 
               check(VisualGasicTokenizer::TOKEN_LITERAL_FLOAT) ||
               check(VisualGasicTokenizer::TOKEN_LITERAL_STRING)) {
        // Literal pattern - parse the literal directly
        pattern->type = Pattern::LITERAL_PATTERN;
        if (check(VisualGasicTokenizer::TOKEN_LITERAL_INTEGER)) {
            pattern->literal_value = String(peek().value).to_int();
        } else if (check(VisualGasicTokenizer::TOKEN_LITERAL_FLOAT)) {
            pattern->literal_value = String(peek().value).to_float();
        } else {
            pattern->literal_value = peek().value;
        }
        advance();
    } else {
        // Default to literal pattern with expression
        pattern->type = Pattern::LITERAL_PATTERN;
        ExpressionNode* expr = parse_expression();
        if (expr && expr->type == ExpressionNode::LITERAL) {
            LiteralNode* lit = static_cast<LiteralNode*>(expr);
            pattern->literal_value = lit->value;
        }
    }
    
    // Guard clause with When
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "when") {
        advance(); // consume "when"
        pattern->guard_expression = parse_expression();
    }
    
    return pattern;
}

AdvancedType* VisualGasicParser::parse_advanced_type() {
    AdvancedType* type = new AdvancedType();
    
    if (!check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        error("Expected type name");
        return nullptr;
    }
    
    type->base_type = peek().value;
    advance();
    
    // Generic type: List(Of T)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // (
        
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "of") {
            advance(); // of
            type->kind = AdvancedType::GENERIC;
            
            // Parse type parameters
            while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
                AdvancedType* param_type = parse_advanced_type();
                if (param_type) {
                    type->type_parameters.push_back(param_type);
                }
                
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                }
            }
        }
        
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
    }
    
    // Optional type: Player? - check for operator "?"
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR) && String(peek().value) == "?") {
        advance();
        type->is_optional = true;
        type->kind = AdvancedType::OPTIONAL;
    }
    
    return type;
}

SubDefinition* VisualGasicParser::parse_generic_function() {
    SubDefinition* sub = new SubDefinition();
    
    // Function name
    if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER)) {
        sub->name = peek().value;
        advance();
    }
    
    // Generic parameters: Function Sort(Of T)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // (
        
        if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "of") {
            advance(); // of
            
            while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
                GenericTypeParameter* param = new GenericTypeParameter();
                param->name = peek().value;
                advance();
                
                // Type constraints: Where T : IComparable
                if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).to_lower() == "where") {
                    advance(); // where
                    advance(); // T (skip for now)
                    if (check(VisualGasicTokenizer::TOKEN_COLON)) {
                        advance(); // :
                        while (!check(VisualGasicTokenizer::TOKEN_COMMA) && !check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                            param->constraints.push_back(peek().value);
                            advance();
                        }
                    }
                }
                
                if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                    advance();
                }
            }
        }
        
        match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE);
    }
    
    return sub;
}

// === Lambda Expression Parser ===
// Supports two forms:
//   1. Arrow syntax:  Lambda(x, y) => x + y
//   2. Block syntax:  Function(x, y) ... End Function
ExpressionNode* VisualGasicParser::parse_lambda() {
    String kw = peek().value;
    bool is_sub_lambda = kw.nocasecmp_to("Sub") == 0;
    advance(); // Eat Lambda/Fn/Function/Sub
    
    LambdaNode* lam = static_cast<LambdaNode*>(register_node(new LambdaNode()));
    
    // Parse parameter list: (param1, param2, ...)
    if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
        advance(); // Eat (
        while (!check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE) && !is_at_end()) {
            Parameter p;
            p.is_by_ref = false; // Lambdas default to ByVal
            p.is_optional = false;
            p.is_param_array = false;
            
            // Optional ByVal/ByRef
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                String pk = peek().value;
                if (pk.nocasecmp_to("ByVal") == 0) { p.is_by_ref = false; advance(); }
                else if (pk.nocasecmp_to("ByRef") == 0) { p.is_by_ref = true; advance(); }
            }
            
            if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                p.name = peek().value;
                advance();
            } else {
                break;
            }
            consume_array_parameter_parens(p.is_array);

            // Optional type hint: As Integer
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
                advance(); // Eat As
                if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
                    p.type_hint = peek().value;
                    advance();
                }
                consume_array_parameter_parens(p.is_array);
            }
            
            lam->parameters.push_back(p);
            
            if (check(VisualGasicTokenizer::TOKEN_COMMA)) {
                advance();
            } else {
                break;
            }
        }
        if (!match(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
            error("Expected ')' after lambda parameters");
        }
    }
    
    // Optional return type: As Integer
    if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("As") == 0) {
        advance();
        if (check(VisualGasicTokenizer::TOKEN_IDENTIFIER) || check(VisualGasicTokenizer::TOKEN_KEYWORD)) {
            lam->return_type = peek().value;
            advance();
            if (check(VisualGasicTokenizer::TOKEN_PAREN_OPEN)) {
                advance();
                if (check(VisualGasicTokenizer::TOKEN_PAREN_CLOSE)) {
                    advance();
                    lam->return_type += "()";
                }
            }
        }
    }
    
    // Determine style: arrow (inline expression) vs block (multi-statement)
    // Arrow if: => present (one token or '=' '>'), OR no newline follows
    // Block if: newline follows with no => (expects End Lambda / End Function / End Sub)
    bool has_arrow = false;
    if (check(VisualGasicTokenizer::TOKEN_OPERATOR)) {
        String op = peek().value;
        if (op == "=>") {
            has_arrow = true;
        } else if (op == "=" && current_pos + 1 < tokens.size() && tokens[current_pos + 1].value == ">") {
            has_arrow = true;
        }
    }
    bool has_newline = check(VisualGasicTokenizer::TOKEN_NEWLINE);
    bool is_arrow_style = has_arrow || !has_newline;
    lam->is_arrow = is_arrow_style;

    if (is_arrow_style) {
        if (has_arrow) {
            if (peek().value == "=>") {
                advance();
            } else {
                advance(); // Eat =
                advance(); // Eat >
            }
        }

        lam->body_expression = parse_expression();
        if (lam->body_expression) unregister_node(lam->body_expression);
    } else {
        // Block: Lambda/Fn ... End Lambda|End Fn|End Function
        //        Sub(...) ... End Sub (also accepts End Lambda)
        while (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
        while (!is_at_end()) {
            if (check(VisualGasicTokenizer::TOKEN_KEYWORD) && String(peek().value).nocasecmp_to("End") == 0) {
                if (current_pos + 1 < tokens.size()) {
                    String next_val = tokens[current_pos + 1].value;
                    bool end_ok = next_val.nocasecmp_to("Lambda") == 0
                        || next_val.nocasecmp_to("Fn") == 0
                        || next_val.nocasecmp_to("Function") == 0
                        || (is_sub_lambda && next_val.nocasecmp_to("Sub") == 0);
                    if (end_ok) {
                        advance();
                        advance();
                        break;
                    }
                }
            }
            Statement* s = parse_statement();
            if (s) { lam->body_statements.push_back(s); unregister_node(s); }
            else {
                if (check(VisualGasicTokenizer::TOKEN_NEWLINE)) advance();
                else if (!is_at_end()) advance();
            }
        }
        lam->is_arrow = false;
    }
    
    return lam;
}