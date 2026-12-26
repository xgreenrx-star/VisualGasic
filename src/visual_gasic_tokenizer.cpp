#include "visual_gasic_tokenizer.h"
#include <godot_cpp/variant/utility_functions.hpp>

VisualGasicTokenizer::VisualGasicTokenizer() {
    has_error = false;
    error_line = 0;
    error_column = 0;
}

VisualGasicTokenizer::~VisualGasicTokenizer() {
}

bool VisualGasicTokenizer::is_digit(char32_t c) {
    return c >= '0' && c <= '9';
}

bool VisualGasicTokenizer::is_alpha(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool VisualGasicTokenizer::is_alphanumeric(char32_t c) {
    return is_alpha(c) || is_digit(c);
}

bool VisualGasicTokenizer::is_whitespace(char32_t c) {
    return c == ' ' || c == '\t' || c == '\r';
}

String VisualGasicTokenizer::token_type_to_string(TokenType p_type) {
    switch (p_type) {
        case TOKEN_EOF: return "EOF";
        case TOKEN_NEWLINE: return "NEWLINE";
        case TOKEN_IDENTIFIER: return "IDENTIFIER";
        case TOKEN_KEYWORD: return "KEYWORD";
        case TOKEN_LITERAL_INTEGER: return "INTEGER";
        case TOKEN_LITERAL_FLOAT: return "FLOAT";
        case TOKEN_LITERAL_STRING: return "STRING";
        case TOKEN_OPERATOR: return "OPERATOR";
        case TOKEN_PAREN_OPEN: return "PAREN_OPEN";
        case TOKEN_PAREN_CLOSE: return "PAREN_CLOSE";
        case TOKEN_COMMA: return "COMMA";
        case TOKEN_COLON: return "COLON";
        case TOKEN_SEMICOLON: return "SEMICOLON";
        case TOKEN_COMMENT: return "COMMENT";
        case TOKEN_ERROR: return "ERROR";
        default: return "UNKNOWN";
    }
}

Vector<VisualGasicTokenizer::Token> VisualGasicTokenizer::tokenize(const String &p_source_code) {
    Vector<Token> tokens;
    int length = p_source_code.length();
    int current = 0;
    int line = 1;
    int column = 1;

    // VB6 Keywords
    Vector<String> keywords;
    keywords.push_back("Dim");
    keywords.push_back("Sub");
    keywords.push_back("End");
    keywords.push_back("Function");
    keywords.push_back("If");
    keywords.push_back("Then");
    keywords.push_back("Else");
    keywords.push_back("For");
    keywords.push_back("To");
    keywords.push_back("Next");
    keywords.push_back("Step");
    keywords.push_back("While");
    keywords.push_back("Wend");
    keywords.push_back("Do");
    keywords.push_back("Loop");
    keywords.push_back("Print");
    keywords.push_back("Call");
    keywords.push_back("And");
    keywords.push_back("Or");
    keywords.push_back("Not");
    keywords.push_back("Xor");
    keywords.push_back("Mod");  // Modulo operator
    keywords.push_back("On");
    keywords.push_back("Error");
    keywords.push_back("Resume");
    keywords.push_back("Goto");
    keywords.push_back("Until");
    keywords.push_back("Select");
    keywords.push_back("Case");
    keywords.push_back("Type");
    keywords.push_back("As");
    keywords.push_back("Open");
    keywords.push_back("Close");
    keywords.push_back("Input");
    keywords.push_back("Output");
    keywords.push_back("Append");
    keywords.push_back("Line");
    keywords.push_back("Include");
    keywords.push_back("Exit");
    keywords.push_back("Public");
    keywords.push_back("Private");
    keywords.push_back("Redim");
    keywords.push_back("Preserve");
    keywords.push_back("Set");
    keywords.push_back("Nothing");
    keywords.push_back("Inherits");
    keywords.push_back("Extends");
    keywords.push_back("Me");
    keywords.push_back("Event");
    keywords.push_back("RaiseEvent");
    keywords.push_back("Raise");
    keywords.push_back("Throw");
    keywords.push_back("New");
    keywords.push_back("Dictionary");
    keywords.push_back("each");
    keywords.push_back("in");
    keywords.push_back("With");
    keywords.push_back("Return");
    keywords.push_back("Continue");
    keywords.push_back("AndAlso");
    keywords.push_back("OrElse");
    keywords.push_back("IIf");
    keywords.push_back("True");
    keywords.push_back("False");
    keywords.push_back("Const");
    keywords.push_back("DoEvents");
    keywords.push_back("Data");
    keywords.push_back("Read");
    keywords.push_back("Restore");
    keywords.push_back("ClearData");
    keywords.push_back("DataFromString");
    keywords.push_back("Option");
    keywords.push_back("Explicit");
    keywords.push_back("Try");
    keywords.push_back("Catch");
    keywords.push_back("Finally");
    keywords.push_back("Pass");
    keywords.push_back("Elif");
    keywords.push_back("ElseIf");
    keywords.push_back("Optional");
    keywords.push_back("ByVal");
    keywords.push_back("ByRef");
    keywords.push_back("ParamArray");
    keywords.push_back("Static");
    keywords.push_back("Swap");
    keywords.push_back("Assert");
    keywords.push_back("Module");
    keywords.push_back("GoTo");
    keywords.push_back("GoSub");
    keywords.push_back("Whenever");
    keywords.push_back("Section");
    keywords.push_back("Changes");
    keywords.push_back("Becomes");
    keywords.push_back("Exceeds");
    keywords.push_back("Below");
    keywords.push_back("Between");
    keywords.push_back("Contains");
    keywords.push_back("Local");
    keywords.push_back("Suspend");
    keywords.push_back("Resume");
    keywords.push_back("Async");
    keywords.push_back("Await");
    keywords.push_back("Task");
    keywords.push_back("Thread");   // alias for Task (Thread.Run / End Thread)
    keywords.push_back("Parallel");
    keywords.push_back("Lock");
    keywords.push_back("Unlock");
    keywords.push_back("Of");
    keywords.push_back("Where");
    keywords.push_back("Match");
    keywords.push_back("When");
    keywords.push_back("Is");
    keywords.push_back("IsNot");
    keywords.push_back("Like");
    keywords.push_back("TypeOf");
    keywords.push_back("HasValue");
    keywords.push_back("Write");
    keywords.push_back("Erase");
    keywords.push_back("Lambda");
    keywords.push_back("Fn");
    keywords.push_back("Class");
    keywords.push_back("Interface");
    keywords.push_back("Enum");
    keywords.push_back("Property");
    keywords.push_back("Get");
    keywords.push_back("Put");
    keywords.push_back("Let");
    keywords.push_back("Implements");
    keywords.push_back("WithEvents");
    keywords.push_back("Export");
    keywords.push_back("Import");
    keywords.push_back("ClassName");
    keywords.push_back("Global");
    keywords.push_back("Eqv");
    keywords.push_back("Imp");
    keywords.push_back("Reset");
    keywords.push_back("Oscillate");
    keywords.push_back("Cycles");
    keywords.push_back("Repeat");
    keywords.push_back("Times");
    keywords.push_back("Cycle");
    keywords.push_back("Through");
    keywords.push_back("Every");
    keywords.push_back("Frames");
    keywords.push_back("Seconds");
    keywords.push_back("Tween");
    keywords.push_back("Over");
    keywords.push_back("Ease");
    keywords.push_back("Trans");
    keywords.push_back("From");
    keywords.push_back("AddressOf");
    keywords.push_back("Declare");
    keywords.push_back("DllImport");

    while (current < length) {
        char32_t c = p_source_code[current];

        // Whitespace (ignore spaces and tabs, but keep track of column)
        if (c == ' ' || c == '\t' || c == '\r') {
            current++;
            column++;
            continue;
        }

        // Newline
        if (c == '\n') {
            Token t;
            t.type = TOKEN_NEWLINE;
            t.line = line;
            t.column = column;
            tokens.push_back(t);
            
            current++;
            line++;
            column = 1;
            continue;
        }

        // Comments
        if (c == '\'') {
            // Consume until end of line
            int start = current;
            while (current < length && p_source_code[current] != '\n') {
                current++;
            }
            // We treat comments as tokens or ignore them? Let's ignore them for execution but maybe keep for parsing if needed. 
            // For now, let's just skip them or emit a comment token.
            // Let's emit a Token for debugging.
            Token t;
            t.type = TOKEN_COMMENT;
            t.value = p_source_code.substr(start, current - start);
            t.line = line;
            t.column = column;
            tokens.push_back(t);
            
            // Don't consume the newline here, let the next loop handle it
            column += (current - start);
            continue;
        }

        // Block comments /* ... */
        if (c == '/' && current + 1 < length && p_source_code[current+1] == '*') {
            int start = current;
            int start_line = line;
            int start_column = column;
            current += 2; // Skip /*
            column += 2;
            
            // Find closing */
            while (current + 1 < length) {
                if (p_source_code[current] == '*' && p_source_code[current+1] == '/') {
                    current += 2; // Skip */
                    column += 2;
                    break;
                }
                if (p_source_code[current] == '\n') {
                    line++;
                    column = 1;
                } else {
                    column++;
                }
                current++;
            }
            
            // Emit block comment token
            Token t;
            t.type = TOKEN_COMMENT;
            t.value = p_source_code.substr(start, current - start);
            t.line = start_line;
            t.column = start_column;
            tokens.push_back(t);
            continue;
        }

        // Date/time literals: #1/15/2026# or #4:45:23 PM# (VB6)
        if (c == '#') {
            int start = current;
            int scan = current + 1;
            while (scan < length && p_source_code[scan] != '#' &&
                   p_source_code[scan] != '\n' && p_source_code[scan] != '\r') {
                scan++;
            }
            if (scan < length && p_source_code[scan] == '#') {
                String body = p_source_code.substr(current + 1, scan - current - 1);
                if (body.contains("/") || body.contains(":")) {
                    current = scan + 1;
                    Token t;
                    t.type = TOKEN_LITERAL_STRING;
                    t.value = body.strip_edges();
                    t.line = line;
                    t.column = column;
                    tokens.push_back(t);
                    column += (current - start);
                    continue;
                }
            }
        }

        // Hex literals: &H prefix (VB6 style) or 0x prefix (C style)
        if (c == '&' && current + 1 < length &&
            (p_source_code[current + 1] == 'H' || p_source_code[current + 1] == 'h')) {
            int start = current;
            current += 2; // skip &H
            int64_t hex_val = 0;
            bool has_digits = false;
            while (current < length) {
                char32_t hc = p_source_code[current];
                if (hc >= '0' && hc <= '9')      { hex_val = (hex_val << 4) | (hc - '0'); has_digits = true; }
                else if (hc >= 'A' && hc <= 'F') { hex_val = (hex_val << 4) | (hc - 'A' + 10); has_digits = true; }
                else if (hc >= 'a' && hc <= 'f') { hex_val = (hex_val << 4) | (hc - 'a' + 10); has_digits = true; }
                else break;
                current++;
            }
            // Skip optional VB6 type suffix (& for Long, % for Integer)
            if (current < length && (p_source_code[current] == '&' || p_source_code[current] == '%')) {
                current++;
            }
            Token t;
            t.type = TOKEN_LITERAL_INTEGER;
            t.value = has_digits ? Variant(hex_val) : Variant((int64_t)0);
            t.line = line;
            t.column = column;
            tokens.push_back(t);
            column += (current - start);
            continue;
        }

        // Octal literals: &O prefix (VB6 style)
        if (c == '&' && current + 1 < length &&
            (p_source_code[current + 1] == 'O' || p_source_code[current + 1] == 'o')) {
            int start = current;
            current += 2; // skip &O
            int64_t oct_val = 0;
            bool has_digits = false;
            while (current < length && p_source_code[current] >= '0' && p_source_code[current] <= '7') {
                oct_val = (oct_val << 3) | (p_source_code[current] - '0');
                has_digits = true;
                current++;
            }
            Token t;
            t.type = TOKEN_LITERAL_INTEGER;
            t.value = has_digits ? Variant(oct_val) : Variant((int64_t)0);
            t.line = line;
            t.column = column;
            tokens.push_back(t);
            column += (current - start);
            continue;
        }

        // Binary literals: &B prefix (VG extension — not classic VB6)
        if (c == '&' && current + 1 < length &&
            (p_source_code[current + 1] == 'B' || p_source_code[current + 1] == 'b')) {
            int start = current;
            current += 2; // skip &B
            int64_t bin_val = 0;
            bool has_digits = false;
            while (current < length &&
                   (p_source_code[current] == '0' || p_source_code[current] == '1')) {
                bin_val = (bin_val << 1) | (p_source_code[current] - '0');
                has_digits = true;
                current++;
            }
            Token t;
            t.type = TOKEN_LITERAL_INTEGER;
            t.value = has_digits ? Variant(bin_val) : Variant((int64_t)0);
            t.line = line;
            t.column = column;
            tokens.push_back(t);
            column += (current - start);
            continue;
        }

        // Numbers (decimal and 0x hex)
        if (is_digit(c)) {
            int start = current;
            // Check for 0x hex prefix
            if (c == '0' && current + 1 < length &&
                (p_source_code[current + 1] == 'x' || p_source_code[current + 1] == 'X')) {
                current += 2; // skip 0x
                int64_t hex_val = 0;
                bool has_digits = false;
                while (current < length) {
                    char32_t hc = p_source_code[current];
                    if (hc >= '0' && hc <= '9')      { hex_val = (hex_val << 4) | (hc - '0'); has_digits = true; }
                    else if (hc >= 'A' && hc <= 'F') { hex_val = (hex_val << 4) | (hc - 'A' + 10); has_digits = true; }
                    else if (hc >= 'a' && hc <= 'f') { hex_val = (hex_val << 4) | (hc - 'a' + 10); has_digits = true; }
                    else break;
                    current++;
                }
                Token t;
                t.type = TOKEN_LITERAL_INTEGER;
                t.value = has_digits ? Variant(hex_val) : Variant((int64_t)0);
                t.line = line;
                t.column = column;
                tokens.push_back(t);
                column += (current - start);
                continue;
            }
            bool is_float = false;
            while (current < length && (is_digit(p_source_code[current]) || p_source_code[current] == '.')) {
                if (p_source_code[current] == '.') {
                    if (is_float) break; // Second dot
                    is_float = true;
                }
                current++;
            }
            // VB6 / Godot scientific form: 1e10, 1.5E-3, 2E+3.
            // An 'e' with no exponent digits stays an identifier (1e is 1, then e).
            if (current < length && (p_source_code[current] == 'e' || p_source_code[current] == 'E')) {
                int look = current + 1;
                if (look < length && (p_source_code[look] == '+' || p_source_code[look] == '-')) {
                    look++;
                }
                if (look < length && is_digit(p_source_code[look])) {
                    is_float = true;
                    current = look;
                    while (current < length && is_digit(p_source_code[current])) {
                        current++;
                    }
                }
            }
            String num_str = p_source_code.substr(start, current - start);
            // VB6 type suffixes: % Integer, & Long, ! Single, # Double, @ Currency
            if (current < length) {
                char32_t suf = p_source_code[current];
                if (suf == '%' || suf == '&') {
                    current++;
                } else if (suf == '!' || suf == '@') {
                    current++;
                    is_float = true;
                } else if (suf == '#') {
                    current++;
                    is_float = true;
                }
            }
            Token t;
            t.type = is_float ? TOKEN_LITERAL_FLOAT : TOKEN_LITERAL_INTEGER;
            if (is_float) t.value = num_str.to_float();
            else t.value = num_str.to_int();
            t.line = line;
            t.column = column;
            tokens.push_back(t);
            column += (current - start);
            continue;
        }

        // Line continuation: standalone _ before newline joins the next line.
        // Must check before identifier parsing since _ is in is_alpha().
        if (c == '_') {
            // Peek ahead: if _ is followed only by whitespace then newline/EOF,
            // it's a continuation character, not an identifier.
            int probe = current + 1;
            while (probe < length && (p_source_code[probe] == ' ' || p_source_code[probe] == '\t' || p_source_code[probe] == '\r')) {
                probe++;
            }
            if (probe >= length || p_source_code[probe] == '\n') {
                // Swallow the _ and trailing whitespace + newline — no NEWLINE token emitted.
                current = probe;
                if (current < length && p_source_code[current] == '\n') {
                    current++;
                    line++;
                    column = 1;
                } else {
                    column += (probe - (int)(current));
                }
                continue;
            }
            // Otherwise fall through to identifier parsing (e.g., _myVar)
        }

        // Identifiers and Keywords
        if (is_alpha(c)) {
            int start = current;
            while (current < length && is_alphanumeric(p_source_code[current])) {
                current++;
            }
            String text = p_source_code.substr(start, current - start);
            // BASIC string-type suffix: INKEY$ is one name. A $ that starts
            // $NodeName (next char is a letter) stays a node path.
            if (current < length && p_source_code[current] == '$') {
                char32_t after = (current + 1 < length) ? p_source_code[current + 1] : 0;
                bool name_cont = (after >= 'A' && after <= 'Z') || (after >= 'a' && after <= 'z') || after == '_' || after == '%';
                if (!name_cont) {
                    text += "$";
                    current++;
                }
            }
            Token t;
            t.value = text;
            t.line = line;
            t.column = column;

            // Check if keyword (Case insensitive). Keep the source spelling in
            // t.value so Dim input / Dim error stay visible to GDScript as
            // "input" / "error". Keyword matching uses TOKEN_KEYWORD plus
            // case-insensitive compares.
            bool is_keyword = false;
            for (int i = 0; i < keywords.size(); i++) {
                if (keywords[i].nocasecmp_to(text) == 0) {
                    is_keyword = true;
                    break;
                }
            }
            t.type = is_keyword ? TOKEN_KEYWORD : TOKEN_IDENTIFIER;
            tokens.push_back(t);
        // UtilityFunctions::print("Tokenizer Pushed: ", t.value, " Type: ", t.type);
            column += (current - start);
            continue;
        }

        // $NodeName shorthand — desugar to TOKEN_NODE_PATH (v4.2)
        if (c == '$' && current + 1 < length && p_source_code[current+1] != '"') {
            char32_t nc = p_source_code[current+1];
            if ((nc >= 'A' && nc <= 'Z') || (nc >= 'a' && nc <= 'z') || nc == '_' || nc == '%') {
                current++; // skip $
                bool is_unique = false;
                if (p_source_code[current] == '%') {
                    is_unique = true;
                    current++; // skip %
                }
                int name_start = current;
                while (current < length) {
                    char32_t ch = p_source_code[current];
                    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                        (ch >= '0' && ch <= '9') || ch == '_' || ch == '/') {
                        current++;
                    } else {
                        break;
                    }
                }
                String node_name = p_source_code.substr(name_start, current - name_start);
                if (is_unique) node_name = "%" + node_name;
                Token t;
                t.type = TOKEN_NODE_PATH;
                t.value = node_name;
                t.line = line;
                t.column = column;
                tokens.push_back(t);
                column += (current - name_start + 1 + (is_unique ? 1 : 0));
                continue;
            }
        }

        // Strings
        bool is_interpolated = false;
        if (c == '$' && current + 1 < length && p_source_code[current+1] == '"') {
             is_interpolated = true;
             current++; // Eat $
             c = '"'; // Proceed to quote handling
        }

        if (c == '"') {
            current++; // Skip opening quote
            int token_start_col = column;
            column++;
            String str_val;
            bool terminated = false;
            while (current < length) {
                char32_t ch = p_source_code[current];
                if (ch == '\n') {
                    break;
                }
                if (ch == '"') {
                    if (current + 1 < length && p_source_code[current + 1] == '"') {
                        str_val += '"';
                        current += 2;
                        column += 2;
                        continue;
                    }
                    current++;
                    column++;
                    terminated = true;
                    break;
                }
                str_val += ch;
                current++;
                column++;
            }
            if (!terminated) {
                Token t;
                t.type = TOKEN_ERROR;
                t.value = "Unterminated string";
                t.line = line;
                t.column = token_start_col;
                tokens.push_back(t);
                continue;
            }
            Token t;
            t.type = is_interpolated ? TOKEN_STRING_INTERP : TOKEN_LITERAL_STRING;
            t.value = str_val;
            t.line = line;
            t.column = token_start_col;
            tokens.push_back(t);
            continue;
        }

        // Single Character Tokens
        Token t;
        t.line = line;
        t.column = column;
        bool handled = true;

        switch (c) {
            case '(': t.type = TOKEN_PAREN_OPEN; t.value = "("; break;
            case ')': t.type = TOKEN_PAREN_CLOSE; t.value = ")"; break;
            case ',': t.type = TOKEN_COMMA; t.value = ","; break;
            case '+': 
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "+="; current++;
                } else if (current + 1 < length && p_source_code[current+1] == '+') {
                    t.type = TOKEN_OPERATOR; t.value = "++"; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "+"; 
                }
                break;
            case '-': 
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "-="; current++;
                } else if (current + 1 < length && p_source_code[current+1] == '-') {
                    t.type = TOKEN_OPERATOR; t.value = "--"; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "-"; 
                }
                break;
            case '*': 
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "*="; current++;
                } else if (current + 1 < length && p_source_code[current+1] == '*') {
                    t.type = TOKEN_OPERATOR; t.value = "**"; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "*"; 
                }
                break;
            case '/': 
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "/="; current++;
                } else if (current + 1 < length && p_source_code[current+1] == '/') {
                    // Check if it's a comment or integer division
                    // VB style comments are ' or REM. 
                    // Visual Gasic uses ' for comments.
                    // So // can be Integer Division (Pythonic).
                    t.type = TOKEN_OPERATOR; t.value = "//"; current++;
                } else if (current + 1 < length && p_source_code[current+1] == '*') {
                    // This is handled above in block comment section
                    // Skip this token and continue
                    handled = false;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "/"; 
                }
                break;
            case '&':
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "&="; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "&";
                }
                break;
            case '%': t.type = TOKEN_OPERATOR; t.value = "%"; break; // GDScript-style format / modulo
            case ':': t.type = TOKEN_COLON;    t.value = ":"; break;
            case ';': t.type = TOKEN_SEMICOLON; t.value = ";"; break;
            case '.': t.type = TOKEN_OPERATOR; t.value = "."; break;
            case '=': t.type = TOKEN_OPERATOR; t.value = "="; break;
            case '#': t.type = TOKEN_OPERATOR; t.value = "#"; break;
            case '\\':
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "\\="; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "\\";
                }
                break; // Integer division
            case '^':
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "^="; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "^";
                }
                break;   // Exponentiation
            case '>': {
                // Check for >> or >>= (no whitespace skip for shift operators)
                if (current + 1 < length && p_source_code[current+1] == '>') {
                    if (current + 2 < length && p_source_code[current+2] == '=') {
                        t.type = TOKEN_OPERATOR; t.value = ">>="; current += 2;
                    } else {
                        t.type = TOKEN_OPERATOR; t.value = ">>"; current++;
                    }
                } else {
                    // VB6 allows spaces in compound operators: > = means >=
                    int look = current + 1;
                    while (look < length && p_source_code[look] == ' ') look++;
                    if (look < length && p_source_code[look] == '=') {
                        t.type = TOKEN_OPERATOR; t.value = ">="; current = look;
                    } else {
                        t.type = TOKEN_OPERATOR; t.value = ">";
                    }
                }
                break;
            }
            case '<': {
                // Check for << or <<= (no whitespace skip for shift operators)
                if (current + 1 < length && p_source_code[current+1] == '<') {
                    if (current + 2 < length && p_source_code[current+2] == '=') {
                        t.type = TOKEN_OPERATOR; t.value = "<<="; current += 2;
                    } else {
                        t.type = TOKEN_OPERATOR; t.value = "<<"; current++;
                    }
                } else {
                    // VB6 allows spaces in compound operators: < = means <=, < > means <>
                    int look = current + 1;
                    while (look < length && p_source_code[look] == ' ') look++;
                    if (look < length && p_source_code[look] == '=') {
                        t.type = TOKEN_OPERATOR; t.value = "<="; current = look;
                    } else if (look < length && p_source_code[look] == '>') {
                        t.type = TOKEN_OPERATOR; t.value = "<>"; current = look;
                    } else {
                        t.type = TOKEN_OPERATOR; t.value = "<";
                    }
                }
                break;
            }
            case '!':
                if (current + 1 < length && p_source_code[current+1] == '=') {
                    t.type = TOKEN_OPERATOR; t.value = "!="; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "!";
                }
                break;
            case '?':
                if (current + 1 < length && p_source_code[current+1] == '?') {
                    t.type = TOKEN_OPERATOR; t.value = "??"; current++;
                } else if (current + 1 < length && p_source_code[current+1] == '.') {
                    t.type = TOKEN_OPERATOR; t.value = "?."; current++;
                } else {
                    t.type = TOKEN_OPERATOR; t.value = "?";
                }
                break;
            case '[': t.type = TOKEN_OPERATOR; t.value = "["; break;
            case ']': t.type = TOKEN_OPERATOR; t.value = "]"; break;
            case '{': t.type = TOKEN_OPERATOR; t.value = "{"; break;
            case '}': t.type = TOKEN_OPERATOR; t.value = "}"; break;
            default:
                t.type = TOKEN_ERROR;
                t.value = String("Unexpected character: ") + String::chr(c);
                if (!has_error) {
                    has_error = true;
                    error_line = line;
                    error_column = column;
                    error_message = t.value;
                }
                handled = true; // Still "handled" as an error
                break;
        }

        if (handled) {
            current++;
            column += t.value.operator String().length();
            tokens.push_back(t);
            continue;
        }
    }

    Token eof;
    eof.type = TOKEN_EOF;
    eof.line = line;
    eof.column = column;
    tokens.push_back(eof);

    return tokens;
}
