#ifndef VISUAL_GASIC_AST_H
#define VISUAL_GASIC_AST_H

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <stdio.h>

#include "visual_gasic_memory_buffer.h"

using namespace godot;
namespace VisualGasic {
// Forward declarations
struct ExpressionNode;
struct PropertyDefinition;
struct ClassDefinition;

enum StatementType {
    STMT_PRINT,
    STMT_DIM,
    STMT_ASSIGNMENT,
    STMT_IF,
    STMT_FOR,
    STMT_WHILE,
    STMT_DO,
    STMT_CALL,
    STMT_LABEL,
    STMT_GOTO,
    STMT_ON_ERROR,
    STMT_SELECT,
    STMT_OPEN,
    STMT_CLOSE,
    STMT_INPUT, // Input # or Input
    STMT_EXIT,
    STMT_RETURN,
    STMT_CONTINUE,
    STMT_RAISE_EVENT,
    STMT_REDIM,
    STMT_FOR_EACH,
    STMT_WITH,
    STMT_CONST,
    STMT_DO_EVENTS,
    STMT_DATA,
    STMT_READ,
    STMT_RESTORE,
    STMT_LOAD_DATA,
    STMT_CLEAR_DATA,
    STMT_SEEK,
    STMT_KILL,
    STMT_NAME,
    STMT_TRY,
    STMT_PASS,
    STMT_RAISE,
    STMT_WHENEVER_SECTION,
    STMT_SUSPEND_WHENEVER,
    STMT_RESUME_WHENEVER,
    STMT_ASYNC_FUNCTION,
    STMT_AWAIT,
    STMT_TASK_RUN,
    STMT_TASK_WAIT,
    STMT_PARALLEL_FOR,
    STMT_PARALLEL_SECTION,
    STMT_LOCK,             // Lock (acquire instance mutex)
    STMT_UNLOCK,           // Unlock (release instance mutex)
    STMT_PATTERN_MATCH,
    STMT_DECLARE,  // FFI/DLL declarations
    STMT_WRITE,    // Write # statement
    STMT_ERASE,    // Erase array statement
    STMT_STOP,     // VB6 Stop statement (debugger break)
    STMT_GOSUB,    // GoSub label (v2.10.0)
    STMT_RETURN_GOSUB, // Return from GoSub (v2.10.0)
    STMT_IMPLEMENTS,   // Implements InterfaceName (v2.10.0)
    STMT_RESUME,       // Resume / Resume Next / Resume label (v3.3.0)
    STMT_ON_GOTO,      // On expr GoTo label1, label2, ... (v3.3.0)
    STMT_ON_GOSUB,     // On expr GoSub label1, label2, ... (v3.3.0)
    STMT_GET_FILE,     // Get #n, [recno], var (v3.3.0)
    STMT_PUT_FILE,     // Put #n, [recno], var (v3.3.0)
    STMT_SWAP,         // Swap a, b (v3.3.0)
    STMT_MODULE,       // Module ModuleName ... End Module (v3.3.0)
    STMT_OSCILLATE,    // Oscillate i = 0 To 10 [Step 1] [Cycles 3] ... Loop (v4.5.0)
    STMT_REPEAT,       // Repeat N Times [As counter] ... End Repeat (v4.6.0)
    STMT_CYCLE,        // Cycle Through collection For N As var ... End Cycle (v4.6.0)
    STMT_EVERY,        // Every N Frames/Seconds ... End Every (v4.6.0)
    STMT_TWEEN,        // Tween target.prop [From val] To val Over dur [Ease type] [Trans type] (v4.6.0)
    STMT_UNKNOWN
};

struct ASTNode {
    virtual ~ASTNode() {}
};

// Expression Nodes
struct ExpressionNode {
    enum Type { LITERAL, VARIABLE, BINARY_OP, UNARY_OP, EXPRESSION_CALL, MEMBER_ACCESS, ARRAY_ACCESS, ME, SUPER, NEW, WITH_CONTEXT, EXPRESSION_IIF, MATCH_EXPRESSION, OPTIONAL_ACCESS, TYPE_CHECK, LAMBDA } type;
    virtual ~ExpressionNode() {}
    
    virtual ExpressionNode* duplicate() {
        return nullptr; // Base impl returns null or handle unknown types gracefully
    }
    // ArrayLiteralNode / DictLiteralNode reuse LITERAL. These distinguish them
    // from LiteralNode so bytecode compilation does not read a missing `value`.
    virtual bool is_array_literal() const { return false; }
    virtual bool is_dict_literal() const { return false; }
};

struct NewNode : public ExpressionNode {
    String class_name;
    Vector<ExpressionNode*> args;
    NewNode() { type = NEW; }
    virtual ~NewNode() {
        for(int i=0; i<args.size(); i++) if(args[i]) delete args[i];
    }
    virtual ExpressionNode* duplicate() override {
        NewNode* n = new NewNode();
        n->class_name = class_name;
        for(int i=0; i<args.size(); i++) n->args.push_back(args[i]->duplicate());
        return n;
    }
};

struct MeNode : public ExpressionNode {
    MeNode() { type = ME; }
    virtual ExpressionNode* duplicate() override { return new MeNode(); }
};

struct SuperNode : public ExpressionNode {
    SuperNode() { type = SUPER; }
    virtual ExpressionNode* duplicate() override { return new SuperNode(); }
};


struct LiteralNode : public ExpressionNode {
    Variant value;
    LiteralNode() { type = LITERAL; }
    virtual ExpressionNode* duplicate() override {
        LiteralNode* l = new LiteralNode();
        l->value = value;
        return l;
    }
};

struct VariableNode : public ExpressionNode {
    String name;
    VariableNode() { type = VARIABLE; }
    virtual ExpressionNode* duplicate() override {
        VariableNode* v = new VariableNode();
        v->name = name;
        return v;
    }
};

struct BinaryOpNode : public ExpressionNode {
    // Legacy String 'op' was causing issues with re-declaration if I added Enum.
    // I will revert to String 'op' for compatibility with Parser/Compiler existing logic
    // but I will add constants for clarity if needed, or just use string literals.
    
    // To support the new parser logic, I will use String op.
    String op; 
    
    ExpressionNode* left;
    ExpressionNode* right;
    
    BinaryOpNode() { type = BINARY_OP; left=nullptr; right=nullptr; op="+"; }
    virtual ~BinaryOpNode() { 
        if(left) delete left;
        if(right) delete right; 
    }
    
    virtual ExpressionNode* duplicate() override {
        BinaryOpNode* b = new BinaryOpNode();
        b->op = op;
        if(left) b->left = left->duplicate();
        if(right) b->right = right->duplicate();
        return b;
    }
};

struct UnaryOpNode : public ExpressionNode {
    String op;
    ExpressionNode* operand;
    UnaryOpNode() { type = UNARY_OP; operand=nullptr; }
    virtual ~UnaryOpNode() {
        if(operand) delete operand;
    }
    virtual ExpressionNode* duplicate() override {
        UnaryOpNode* u = new UnaryOpNode();
        u->op = op;
        if(operand) u->operand = operand->duplicate();
        return u;
    }
};

struct CallExpression : public ExpressionNode {
    ExpressionNode* base_object; // Optional base
    String method_name;
    Vector<ExpressionNode*> arguments;
    Vector<String> argument_names; // empty entry = positional; "x" = x:=expr
    CallExpression() { type = EXPRESSION_CALL; base_object=nullptr; }
    virtual ~CallExpression() {
        if (base_object) delete base_object;
        for(int i=0; i<arguments.size(); i++) {
            if (arguments[i]) delete arguments[i];
        }
    }
    virtual ExpressionNode* duplicate() override {
        CallExpression* c = new CallExpression();
        c->method_name = method_name;
        c->argument_names = argument_names;
        if(base_object) c->base_object = base_object->duplicate();
        for(int i=0; i<arguments.size(); i++) c->arguments.push_back(arguments[i]->duplicate());
        return c;
    }
};

struct IIfNode : public ExpressionNode {
    ExpressionNode* condition;
    ExpressionNode* true_part;
    ExpressionNode* false_part;
    
    IIfNode() { type = EXPRESSION_IIF; condition=nullptr; true_part=nullptr; false_part=nullptr; }
    virtual ~IIfNode() {
        if(condition) delete condition;
        if(true_part) delete true_part;
        if(false_part) delete false_part;
    }
    virtual ExpressionNode* duplicate() override {
         IIfNode* n = new IIfNode();
         if(condition) n->condition = condition->duplicate();
         if(true_part) n->true_part = true_part->duplicate();
         if(false_part) n->false_part = false_part->duplicate();
         return n;
    }
};

struct ArrayAccessNode : public ExpressionNode {
    ExpressionNode* base;
    Vector<ExpressionNode*> indices;
    ArrayAccessNode() { type = ARRAY_ACCESS; base=nullptr; }
    virtual ~ArrayAccessNode() {
        if(base) delete base;
        for(int i=0; i<indices.size(); i++) if(indices[i]) delete indices[i];
    }
    virtual ExpressionNode* duplicate() override {
        ArrayAccessNode* a = new ArrayAccessNode();
        if(base) a->base = base->duplicate();
        for(int i=0; i<indices.size(); i++) a->indices.push_back(indices[i]->duplicate());
        return a;
    }
};

struct MemberAccessNode : public ExpressionNode {
    ExpressionNode* base_object; 
    String member_name;
    
    MemberAccessNode() { type = MEMBER_ACCESS; base_object=nullptr; }
    virtual ~MemberAccessNode() {
        if (base_object) delete base_object;
    }
    virtual ExpressionNode* duplicate() override {
        MemberAccessNode* m = new MemberAccessNode();
        m->member_name = member_name;
        if(base_object) m->base_object = base_object->duplicate();
        return m;
    }
};

struct Statement : public ASTNode {
    StatementType type;
    int line = 0;
    Statement(StatementType t) : type(t) {}
};

struct PrintStatement : public Statement {
    ExpressionNode* expression;
    ExpressionNode* file_number; // Optional, formatted as #N
    bool is_debug;  // True for Debug.Print — routes to Immediate Window
    Vector<ExpressionNode*> extra_expressions; // Additional expressions after ;
    bool suppress_newline; // True if trailing ; (no newline)
    PrintStatement() : Statement(STMT_PRINT), expression(nullptr), file_number(nullptr), is_debug(false), suppress_newline(false) {}
    virtual ~PrintStatement() { 
        if(expression) delete expression; 
        if(file_number) delete file_number;
        for(int i=0; i<extra_expressions.size(); i++) if(extra_expressions[i]) delete extra_expressions[i];
    }
};

struct WriteStatement : public Statement {
    ExpressionNode* file_number;
    Vector<ExpressionNode*> expressions; // Comma-separated values
    WriteStatement() : Statement(STMT_WRITE), file_number(nullptr) {}
    virtual ~WriteStatement() {
        if(file_number) delete file_number;
        for(int i=0; i<expressions.size(); i++) if(expressions[i]) delete expressions[i];
    }
};

struct OpenStatement : public Statement {
    enum Mode { MODE_INPUT, MODE_OUTPUT, MODE_APPEND, MODE_BINARY, MODE_RANDOM };
    Mode mode;
    ExpressionNode* path;
    ExpressionNode* file_number;
    int record_length; // For Random mode Len=n
    
    OpenStatement() : Statement(STMT_OPEN), path(nullptr), file_number(nullptr), record_length(0) {}
    ~OpenStatement() {
        if(path) delete path;
        if(file_number) delete file_number;
    }
};

struct CloseStatement : public Statement {
    ExpressionNode* file_number;
    CloseStatement() : Statement(STMT_CLOSE), file_number(nullptr) {}
    ~CloseStatement() {
        if(file_number) delete file_number;
    }
};

struct InputStatement : public Statement {
    ExpressionNode* file_number; // Optional
    Vector<ExpressionNode*> variables; // Targets
    bool is_line_input;
    
    InputStatement() : Statement(STMT_INPUT), file_number(nullptr), is_line_input(false) {}
    ~InputStatement() {
        if(file_number) delete file_number;
        for(int i=0; i<variables.size(); i++) if(variables[i]) delete variables[i];
    }
};

struct ExitStatement : public Statement {
    enum ExitType { EXIT_SUB, EXIT_FUNCTION, EXIT_FOR, EXIT_DO, EXIT_WHILE, EXIT_OSCILLATE, EXIT_REPEAT, EXIT_CYCLE };
    ExitType exit_type;
    ExitStatement() : Statement(STMT_EXIT) {}
};

struct ReturnStatement : public Statement {
    ExpressionNode* return_value;
    ReturnStatement() : Statement(STMT_RETURN) { return_value = nullptr; }
    virtual ~ReturnStatement() { if(return_value) delete return_value; }
};

struct ContinueStatement : public Statement {
    enum LoopType { FOR, DO, WHILE, OSCILLATE, REPEAT, CYCLE, UNKNOWN } loop_type;
    ContinueStatement() : Statement(STMT_CONTINUE) { loop_type = UNKNOWN; }
};

struct ReDimStatement : public Statement {
    String variable_name;
    Vector<ExpressionNode*> array_sizes;
    bool preserve;
    // Type usually inferred or kept, VB6 doesn't allow changing type on ReDim unless it was Variant. 
    // We can ignore 'As Type' for ReDim for now as parsed.
    
    ReDimStatement() : Statement(STMT_REDIM), preserve(false) {}
    ~ReDimStatement() {
        for(int i=0; i<array_sizes.size(); i++) if(array_sizes[i]) delete array_sizes[i];
    }
};

struct EraseStatement : public Statement {
    String variable_name;
    EraseStatement() : Statement(STMT_ERASE) {}
};

struct DimStatement : public Statement {
    String variable_name;
    Vector<ExpressionNode*> array_sizes; // Empty if scalar
    String type_name; // "" for Variant/Object, or name of UDT
    String generic_type_param; // For Collection(Of T) — stores "T" (e.g. "Sprite", "Integer")
    ExpressionNode* initializer;
    bool is_static;
    bool is_dynamic_array; // True for Dim arr() As Integer (empty parentheses)
    bool is_with_events;   // True for Dim WithEvents obj As ClassName (v3.5.0)
    bool is_export;          // True for Export Dim x (v4.2.0)
    bool is_block_scoped;    // True for Let x As Type (block-scoped, v6.0)
    
    DimStatement() : Statement(STMT_DIM) { initializer = nullptr; is_static = false; is_dynamic_array = false; is_with_events = false; is_export = false; is_block_scoped = false; }
    virtual ~DimStatement() { 
        for(int i=0; i<array_sizes.size(); i++) {
             if (array_sizes[i]) delete array_sizes[i];
        }
        if (initializer) delete initializer;
    }
};

struct ConstStatement : public Statement {
    String name;
    ExpressionNode* value; 
    bool is_global; // True for "Global Const X = Y" (v4.4.0) — shared project-wide
    
    ConstStatement() : Statement(STMT_CONST), value(nullptr), is_global(false) {}
    virtual ~ConstStatement() { if(value) delete value; }
};

struct DoEventsStatement : public Statement {
    DoEventsStatement() : Statement(STMT_DO_EVENTS) {}
};

struct DataStatement : public Statement {
    Vector<ExpressionNode*> values;
    String source_path; // Set when loaded via DataFile (text or binary)
    Ref<VGMemoryBuffer> memory_buffer; // Binary .vgd — not expanded onto data tape
    int vgd_kind = 0;
    int vgd_width = 0;
    int vgd_height = 0;
    int vgd_elem_size = 1;
    int vgd_palette_id = 255;
    DataStatement() : Statement(STMT_DATA) {}
    ~DataStatement() {
        for(int i=0; i<values.size(); i++) if(values[i]) delete values[i];
    }
};

struct ReadStatement : public Statement {
    Vector<ExpressionNode*> targets;
    Vector<String> type_names; // Parallel to targets; empty = no coercion (for Read x As Integer)
    ReadStatement() : Statement(STMT_READ) {}
    ~ReadStatement() {
        for(int i=0; i<targets.size(); i++) if(targets[i]) delete targets[i];
    }
};

struct ClearDataStatement : public Statement {
    ClearDataStatement() : Statement(STMT_CLEAR_DATA) {}
};

struct RestoreStatement : public Statement {
    String label_name; // Bare identifier: Restore R12Map (VB6). Empty if start or expression.
    ExpressionNode* label_expr; // Restore "R" + CStr(id) + "Map"
    RestoreStatement() : Statement(STMT_RESTORE), label_expr(nullptr) {}
    virtual ~RestoreStatement() {
        if (label_expr) delete label_expr;
    }
};

struct AssignmentStatement : public Statement {
    ExpressionNode* target;
    ExpressionNode* value;
    AssignmentStatement() : Statement(STMT_ASSIGNMENT), target(nullptr), value(nullptr) {}
    virtual ~AssignmentStatement() { 
        if(target) delete target;
        if(value) delete value;
    }
};

struct IfStatement : public Statement {
    ExpressionNode* condition;
    Vector<Statement*> then_branch;
    Vector<Statement*> else_branch;
    
    IfStatement() : Statement(STMT_IF), condition(nullptr) {}
    virtual ~IfStatement() { 
        if(condition) delete condition;
        for(int i=0; i<then_branch.size(); i++) delete then_branch[i]; 
        for(int i=0; i<else_branch.size(); i++) delete else_branch[i];
    }
};

struct LoadDataStatement : public Statement {
    ExpressionNode* path_expression;
    bool is_from_string = false;   // true = DataFromString (parse string directly as values)
    LoadDataStatement() : Statement(STMT_LOAD_DATA), path_expression(nullptr) {}
    virtual ~LoadDataStatement() {
        if(path_expression) delete path_expression;
    }
};

struct SeekStatement : public Statement {
    ExpressionNode* file_number;
    ExpressionNode* position;
    
    SeekStatement() : Statement(STMT_SEEK), file_number(nullptr), position(nullptr) {}
    virtual ~SeekStatement() {
        if(file_number) delete file_number;
        if(position) delete position;
    }
};

struct ForStatement : public Statement {
    String variable_name;
    ExpressionNode* from_val;
    ExpressionNode* to_val;
    ExpressionNode* step_val;
    Vector<Statement*> body;
    
    ForStatement() : Statement(STMT_FOR), from_val(nullptr), to_val(nullptr), step_val(nullptr) {}
    virtual ~ForStatement() {
        if(from_val) delete from_val;
        if(to_val) delete to_val;
        if(step_val) delete step_val;
        for(int i=0; i<body.size(); i++) delete body[i];
    }
};

struct WhileStatement : public Statement {
    ExpressionNode* condition;
    Vector<Statement*> body;
    
    WhileStatement() : Statement(STMT_WHILE), condition(nullptr) {}
    virtual ~WhileStatement() {
        if(condition) delete condition;
        for(int i=0; i<body.size(); i++) delete body[i];
    }
};

struct DoStatement : public Statement {
    enum ConditionType { NONE, WHILE, UNTIL };
    ConditionType condition_type;
    bool is_post_condition; // Checked at Loop
    ExpressionNode* condition;
    Vector<Statement*> body;
    
    DoStatement() : Statement(STMT_DO), condition_type(NONE), is_post_condition(false), condition(nullptr) {}
    virtual ~DoStatement() {
        if(condition) delete condition;
        for(int i=0; i<body.size(); i++) delete body[i];
    }
};

struct OscillateStatement : public Statement {
    String variable_name;
    ExpressionNode* from_val;    // start value
    ExpressionNode* to_val;      // upper bound
    ExpressionNode* step_val;    // optional Step (default 1)
    ExpressionNode* cycles_val;  // optional Cycles count (default infinite)
    Vector<Statement*> body;

    OscillateStatement() : Statement(STMT_OSCILLATE), from_val(nullptr), to_val(nullptr), step_val(nullptr), cycles_val(nullptr) {}
    virtual ~OscillateStatement() {
        if (from_val) delete from_val;
        if (to_val) delete to_val;
        if (step_val) delete step_val;
        if (cycles_val) delete cycles_val;
        for (int i = 0; i < body.size(); i++) delete body[i];
    }
};

struct RepeatStatement : public Statement {
    ExpressionNode* count_val;       // number of times to repeat
    String counter_name;             // optional counter variable name (from "As i")
    Vector<Statement*> body;

    RepeatStatement() : Statement(STMT_REPEAT), count_val(nullptr) {}
    virtual ~RepeatStatement() {
        if (count_val) delete count_val;
        for (int i = 0; i < body.size(); i++) delete body[i];
    }
};

struct CycleStatement : public Statement {
    ExpressionNode* collection;      // the array/collection to cycle through
    ExpressionNode* count_val;       // total number of iterations (For N)
    String element_name;             // variable name for current element (As var)
    Vector<Statement*> body;

    CycleStatement() : Statement(STMT_CYCLE), collection(nullptr), count_val(nullptr) {}
    virtual ~CycleStatement() {
        if (collection) delete collection;
        if (count_val) delete count_val;
        for (int i = 0; i < body.size(); i++) delete body[i];
    }
};

struct EveryStatement : public Statement {
    ExpressionNode* interval_val;    // N (frames or seconds)
    enum IntervalType { FRAMES, SECONDS } interval_type;
    Vector<Statement*> body;
    int unique_id;                   // compiler-assigned unique ID for hidden globals

    EveryStatement() : Statement(STMT_EVERY), interval_val(nullptr), interval_type(FRAMES), unique_id(0) {}
    virtual ~EveryStatement() {
        if (interval_val) delete interval_val;
        for (int i = 0; i < body.size(); i++) delete body[i];
    }
};

// Tween target.property [From startval] To endval Over duration [Ease type] [Trans type]
// Compiles to: CreateTween() → tween_property(node, path, to_val, dur) [.set_ease()] [.set_trans()]
struct TweenStatement : public Statement {
    ExpressionNode* target_node;     // The node being tweened (base of dot chain)
    String property_path;            // Godot property path, e.g. "position:x"
    ExpressionNode* from_val;        // Optional starting value (null = current value)
    ExpressionNode* to_val;          // Target value
    ExpressionNode* duration;        // Duration in seconds
    int ease_type;                   // -1 = not specified, 0=IN, 1=OUT, 2=IN_OUT, 3=OUT_IN
    int trans_type;                  // -1 = not specified, 0..11 = Godot Tween::TransitionType

    TweenStatement() : Statement(STMT_TWEEN), target_node(nullptr),
        from_val(nullptr), to_val(nullptr), duration(nullptr),
        ease_type(-1), trans_type(-1) {}
    virtual ~TweenStatement() {
        if (target_node) delete target_node;
        if (from_val) delete from_val;
        if (to_val) delete to_val;
        if (duration) delete duration;
    }
};

struct ForEachStatement : public Statement {
    String variable_name;
    String index_variable_name; // Optional: For Each item With Index i In collection
    ExpressionNode* collection;
    Vector<Statement*> body;
    
    ForEachStatement() : Statement(STMT_FOR_EACH), collection(nullptr) {}
    virtual ~ForEachStatement() {
        if(collection) delete collection;
        for(int i=0; i<body.size(); i++) delete body[i];
    }
};

struct WithStatement : public Statement {
    ExpressionNode* expression;
    Vector<Statement*> body;
    
    WithStatement() : Statement(STMT_WITH), expression(nullptr) {}
    virtual ~WithStatement() {
        if(expression) delete expression;
        for(int i=0; i<body.size(); i++) delete body[i];
    }
};



struct CallStatement : public Statement {
    ExpressionNode* base_object;
    String method_name;
    Vector<ExpressionNode*> arguments;
    Vector<String> argument_names; // empty entry = positional; "x" = x:=expr
    
    CallStatement() : Statement(STMT_CALL), base_object(nullptr) {}
    virtual ~CallStatement() {
        if(base_object) delete base_object;
        for(int i=0; i<arguments.size(); i++) {
            if (arguments[i]) delete arguments[i];
        }
    }
};

struct TryStatement;

struct LabelStatement : public Statement {
    String name;
    LabelStatement() : Statement(STMT_LABEL) {}
};

struct GotoStatement : public Statement {
    String label_name;
    GotoStatement() : Statement(STMT_GOTO) {}
};

struct GoSubStatement : public Statement {
    String label_name;
    GoSubStatement() : Statement(STMT_GOSUB) {}
};

struct ReturnGoSubStatement : public Statement {
    ReturnGoSubStatement() : Statement(STMT_RETURN_GOSUB) {}
};

struct ImplementsStatement : public Statement {
    String interface_name;
    ImplementsStatement() : Statement(STMT_IMPLEMENTS) {}
};

struct OnErrorStatement : public Statement {
    enum Mode { RESUME_NEXT, GOTO_LABEL };
    Mode mode;
    String label_name;
    OnErrorStatement() : Statement(STMT_ON_ERROR) {}
};

struct CaseBlock : public ASTNode {
    Vector<ExpressionNode*> values; // Empty for Case Else? Or specific flag?
    Vector<ExpressionNode*> range_ends; // If non-null at index i, values[i] To range_ends[i] is a range
    Vector<String> comparison_ops; // If non-empty at index i, "Case Is > value" style (e.g., ">", "<", ">=", "<=", "<>")
    bool is_else;
    Vector<Statement*> body;
    
    CaseBlock() : is_else(false) {}
    ~CaseBlock() {
        for(int i=0; i<values.size(); i++) if(values[i]) delete values[i];
        for(int i=0; i<range_ends.size(); i++) if(range_ends[i]) delete range_ends[i];
        for(int i=0; i<body.size(); i++) if(body[i]) delete body[i];
    }
};

struct SelectStatement : public Statement {
    ExpressionNode* expression;
    Vector<CaseBlock*> cases;
    
    SelectStatement() : Statement(STMT_SELECT), expression(nullptr) {}
    ~SelectStatement() {
        if(expression) delete expression;
        for(int i=0; i<cases.size(); i++) delete cases[i];
    }
};

struct Parameter {
    String name;
    String type_hint; 
    bool is_optional;
    Variant default_value;
    bool is_by_ref;
    bool is_param_array;
    // Name() or Name(bounds): the parameter is an array. The As clause is the
    // element type (Integer), not a scalar coercion of the array value.
    bool is_array;

    Parameter() : is_optional(false), is_by_ref(true), is_param_array(false), is_array(false) {}
};

// GoTo target recorded for Try/Catch/Finally region checks. frames[i] is the
// enclosing Try and phases[i] is 0 try body, 1 catch, 2 finally.
struct VgGotoSite {
    Statement *label = nullptr;
    Vector<TryStatement *> frames;
    Vector<int> phases;
};

struct SubDefinition : public ASTNode {
    enum Type { TYPE_SUB, TYPE_FUNCTION };
    Type type;
    String name;
    Vector<Parameter> parameters;
    String return_type;
    String implements_interface; // Sub Foo() Implements IFace.Foo
    String implements_member;
    Vector<Statement*> statements;
    Dictionary label_map; // Name -> Index in statements
    HashMap<String, VgGotoSite> goto_sites;
    bool goto_sites_ready = false;
    String source_file; // Set for Import modules so runtime errors name this file
    int line = 0; // 1-based source line of Sub/Function, matching the tokenizer
    int end_line = 0; // Source line of End Sub / End Function (not a body statement)
    
    // Per-call perf (v6.0): tri-state cache for "does this Sub declare any
    // top-level Static Dim locals?" (-1 unknown, 0 no, 1 yes). Computed once on
    // first call so call_internal() can skip its O(statements) Static-persist
    // scan for the overwhelming majority of Subs that have no Static locals.
    int has_static_locals_cache = -1;
    // True for `Static Function` / `Static Sub` (not Static locals).
    bool is_static_method = false;
    
    SubDefinition() : type(TYPE_SUB) {}
    
    ~SubDefinition() {
        for(int i=0; i<statements.size(); i++) if(statements[i]) delete statements[i];
    }
};

struct StructMember {
    String name;
    String type; // "Integer", "String", or UDT name.
    int fixed_length = 0; // For fixed-length strings: Name As String * 30 → fixed_length=30
};

struct StructDefinition : public ASTNode {
    String name;
    Vector<StructMember> members;
};

struct EnumValue {
    String name;
    int value;
};

struct EnumDefinition : public ASTNode {
    String name;
    bool is_flags = false;
    Vector<EnumValue> values;
};

enum Visibility { VIS_PUBLIC, VIS_PRIVATE, VIS_DIM };

struct VariableDefinition : public ASTNode {
    String name;
    String type;
    Visibility visibility;
    ExpressionNode* default_value;  // Optional initialization value
    bool is_with_events;            // WithEvents variable (v3.5.0)
    bool is_export;                   // Export to Godot Inspector (v4.2.0)
    bool is_global;                   // True for "Global Dim/Public/Private x" (v4.4.0) — shared project-wide
    // Arrays?
    Vector<int> array_sizes; // if array
    
    VariableDefinition() : default_value(nullptr), visibility(VIS_PRIVATE), is_with_events(false), is_export(false), is_global(false) {}
    ~VariableDefinition() { if(default_value) delete default_value; }
};

struct EventDefinition : public ASTNode {
    String name;
    Vector<String> arguments;
    Vector<String> argument_types; // Types for each argument (e.g., "Integer", "String")
};

struct RaiseEventStatement : public Statement {
    String expression_name;
    Vector<ExpressionNode*> arguments;
    RaiseEventStatement() : Statement(STMT_RAISE_EVENT) {}
    ~RaiseEventStatement() {
         for(int i=0; i<arguments.size(); i++) if(arguments[i]) delete arguments[i];
    }
};

struct KillStatement : public Statement {
    ExpressionNode* path;
    KillStatement() : Statement(STMT_KILL) { path = nullptr; }
    virtual ~KillStatement() {
        if (path) delete path;
    }
};

struct NameStatement : public Statement {
    ExpressionNode* old_path;
    ExpressionNode* new_path;
    NameStatement() : Statement(STMT_NAME) { old_path=nullptr; new_path=nullptr; }
    virtual ~NameStatement() {
        if(old_path) delete old_path;
        if(new_path) delete new_path;
    }
};

struct TryStatement : public Statement {
    Vector<Statement*> try_block;
    Vector<Statement*> catch_block;
    Vector<Statement*> finally_block;
    String catch_var_name;
    bool has_catch;
    // Set by the bytecode compiler's region scan. 0 means not scanned.
    int goto_region_id = 0;
    
    TryStatement() : Statement(STMT_TRY), has_catch(false) {}
    ~TryStatement() {
        for(int i=0; i<try_block.size(); i++) if(try_block[i]) delete try_block[i];
        for(int i=0; i<catch_block.size(); i++) if(catch_block[i]) delete catch_block[i];
        for(int i=0; i<finally_block.size(); i++) if(finally_block[i]) delete finally_block[i];
    }
};

struct RaiseStatement : public Statement {
    ExpressionNode* code;
    ExpressionNode* source;
    ExpressionNode* msg;
    // Backwards-compatible aliases used in other code: `error_code` and `message`.
    ExpressionNode*& error_code;
    ExpressionNode*& message;
    RaiseStatement() : Statement(STMT_RAISE), error_code(code), message(msg) { code=nullptr; source=nullptr; msg=nullptr; }
    virtual ~RaiseStatement() {
        if(code) delete code;
        if(source) delete source;
        if(msg) delete msg;
    }
};

struct PassStatement : public Statement { 
    PassStatement() : Statement(STMT_PASS) {} 
};

struct StopStatement : public Statement {
    StopStatement() : Statement(STMT_STOP) {}
};

struct WheneverSectionStatement : public Statement {
    String section_name;
    String variable_name;
    String comparison_operator;  // "Changes", "Becomes", "Exceeds", "Below", "Between", "Contains"
    ExpressionNode* comparison_value;
    ExpressionNode* comparison_value2;  // For "Between" operator
    ExpressionNode* condition_expression;  // For complex conditions like (health < 10 And stamina < 5)
    Vector<String> callback_procedures;  // Support multiple callbacks
    bool is_local_scope;  // True if declared with "Local" keyword
    uint64_t debounce_ms; // Optional Debounce clause; 0 when omitted
    
    WheneverSectionStatement() : Statement(STMT_WHENEVER_SECTION), is_local_scope(false), debounce_ms(0) {
        comparison_value = nullptr;
        comparison_value2 = nullptr;
        condition_expression = nullptr;
    }
    
    virtual ~WheneverSectionStatement() {
        if(comparison_value) delete comparison_value;
        if(comparison_value2) delete comparison_value2;
        if(condition_expression) delete condition_expression;
    }
};

struct SuspendWheneverStatement : public Statement {
    String section_name;
    
    SuspendWheneverStatement() : Statement(STMT_SUSPEND_WHENEVER) {}
};

struct ResumeWheneverStatement : public Statement {
    String section_name;
    
    ResumeWheneverStatement() : Statement(STMT_RESUME_WHENEVER) {}
};

struct InterfaceMethodSig {
    String name;
    bool is_function;
    String return_type;
    Vector<Parameter> parameters;
    InterfaceMethodSig() : is_function(false) {}
};

struct InterfaceDefinition : public ASTNode {
    String name;
    Vector<InterfaceMethodSig> methods;
};

// FFI/DLL Support (Declare / DllImport) — before ModuleNode for complete type in dtor
struct DeclareStatement : public Statement {
    String name;
    String lib_name;
    String alias_name;
    String return_type;
    Vector<String> param_names;
    Vector<String> param_types;
    Vector<bool> param_byval;
    bool use_cdecl;

    DeclareStatement() : Statement(STMT_DECLARE) {
        use_cdecl = false;
    }
};

struct ModuleNode {
    bool option_explicit;
    bool option_compare_text;
    String inherits_path; // For inheritance
    Vector<EventDefinition*> events;
    Vector<SubDefinition*> subs;
    Vector<StructDefinition*> structs;
    Vector<EnumDefinition*> enums;
    Vector<VariableDefinition*> variables; // Module level variables
    Vector<ConstStatement*> constants; // Module level constants
    Vector<Statement*> global_statements; // For Data and Labels at module level
    Vector<PropertyDefinition*> properties; // Module level properties (owned by ClassDefinitions)
    Vector<ClassDefinition*> class_defs; // Class definitions
    Vector<InterfaceDefinition*> interfaces; // Interface ... End Interface
    Vector<DeclareStatement*> ffi_declares; // Declare/DllImport (M8)
    Vector<String> implements_list;      // Implements interfaces (v3.5.0)
    Vector<String> imports;              // Import "path/module.vg" (v4.2.0)
    String class_name_vg;               // ClassName MyName — global registration (v4.2.0)
    
    ModuleNode() { option_explicit = false; option_compare_text = false; }

    ~ModuleNode() {
        for(int i=0; i<events.size(); i++) if(events[i]) delete events[i];
        for(int i=0; i<subs.size(); i++) if(subs[i]) delete subs[i];
        for(int i=0; i<structs.size(); i++) if(structs[i]) delete structs[i];
        for(int i=0; i<enums.size(); i++) if(enums[i]) delete enums[i];
        for(int i=0; i<variables.size(); i++) if(variables[i]) delete variables[i];
        for(int i=0; i<constants.size(); i++) if(constants[i]) delete constants[i];
        for(int i=0; i<global_statements.size(); i++) if(global_statements[i]) delete global_statements[i];
        for(int i=0; i<class_defs.size(); i++) if(class_defs[i]) delete class_defs[i];
        for(int i=0; i<interfaces.size(); i++) if(interfaces[i]) delete interfaces[i];
        for(int i=0; i<ffi_declares.size(); i++) if(ffi_declares[i]) delete ffi_declares[i];
        delete_properties();
    }
    void delete_properties();
};

// === MULTITASKING AST STRUCTURES ===

// Async Function Statement
struct AsyncFunctionStatement : Statement {
    String function_name;
    String return_type;
    Vector<Parameter*> parameters;
    Vector<Statement*> body;
    
    AsyncFunctionStatement() : Statement(STMT_ASYNC_FUNCTION) {}
    ~AsyncFunctionStatement() {
        for(int i=0; i<parameters.size(); i++) if(parameters[i]) delete parameters[i];
        for(int i=0; i<body.size(); i++) if(body[i]) delete body[i];
    }
};

// Await Expression
struct AwaitExpression : ExpressionNode {
    ExpressionNode* expression;
    
    AwaitExpression() : ExpressionNode() { 
        type = LITERAL; // We'll extend this enum 
        expression = nullptr;
    }
    ~AwaitExpression() { if(expression) delete expression; }
};

// Await Statement (v4.2.0) — wraps AwaitExpression for coroutine dispatch
struct AwaitStatement : public Statement {
    ExpressionNode* expression;    // The signal or coroutine to await
    String result_variable;        // Optional: store result into this variable
    
    AwaitStatement() : Statement(STMT_AWAIT), expression(nullptr) {}
    ~AwaitStatement() { if(expression) delete expression; }
};

// Task.Run Statement  
struct TaskRunStatement : Statement {
    Vector<Statement*> task_body;
    bool is_background;
    String task_name;
    
    TaskRunStatement() : Statement(STMT_TASK_RUN), is_background(true) {}
    ~TaskRunStatement() {
        for(int i=0; i<task_body.size(); i++) if(task_body[i]) delete task_body[i];
    }
};

// Task.Wait Statement
struct TaskWaitStatement : Statement {
    Vector<String> task_names; // For waiting multiple tasks
    bool wait_all; // true = WaitAll, false = WaitAny
    
    TaskWaitStatement() : Statement(STMT_TASK_WAIT), wait_all(true) {}
};

// Parallel For Statement
struct ParallelForStatement : Statement {
    String variable_name;
    ExpressionNode* start_expr;
    ExpressionNode* end_expr;
    ExpressionNode* step_expr;
    Vector<Statement*> body;
    
    ParallelForStatement() : Statement(STMT_PARALLEL_FOR) {
        start_expr = nullptr;
        end_expr = nullptr; 
        step_expr = nullptr;
    }
    ~ParallelForStatement() {
        if(start_expr) delete start_expr;
        if(end_expr) delete end_expr;
        if(step_expr) delete step_expr;
        for(int i=0; i<body.size(); i++) if(body[i]) delete body[i];
    }
};

// Parallel Section Statement
struct ParallelSectionStatement : Statement {
    Vector<Statement*> section_body;
    int max_threads; // -1 for auto
    bool high_priority;
    
    ParallelSectionStatement() : Statement(STMT_PARALLEL_SECTION), max_threads(-1), high_priority(false) {}
    ~ParallelSectionStatement() {
        for(int i=0; i<section_body.size(); i++) if(section_body[i]) delete section_body[i];
    }
};

// Lock / Unlock Statement — acquires/releases the per-instance mutex.
// Used inside Parallel For / Parallel Section / Task Run bodies to protect
// shared variable access.
struct LockStatement : Statement {
    LockStatement() : Statement(STMT_LOCK) {}
};

struct UnlockStatement : Statement {
    UnlockStatement() : Statement(STMT_UNLOCK) {}
};

// Task Definition (for runtime tracking)
struct TaskDefinition {
    String task_name;
    int task_id; // Godot WorkerThreadPool task ID
    bool is_completed;
    bool is_background;
    Variant result;
    
    TaskDefinition() : task_id(-1), is_completed(false), is_background(true) {}
};

// === ADVANCED TYPE SYSTEM ===

// Generic Type Parameter
struct GenericTypeParameter {
    String name;
    Vector<String> constraints; // Where T : IComparable, ICloneable
    
    GenericTypeParameter() {}
};

// Advanced Type Information
struct AdvancedType {
    enum TypeKind { BASIC, GENERIC, OPTIONAL, UNION, ARRAY };
    
    TypeKind kind;
    String base_type;
    Vector<AdvancedType*> type_parameters; // For generics like List(Of T)
    Vector<AdvancedType*> union_types; // For String | Integer | Boolean
    bool is_optional; // For Player?
    
    AdvancedType() : kind(BASIC), is_optional(false) {}
    ~AdvancedType() {
        for(int i=0; i<type_parameters.size(); i++) if(type_parameters[i]) delete type_parameters[i];
        for(int i=0; i<union_types.size(); i++) if(union_types[i]) delete union_types[i];
    }
};

// Pattern Matching Structures
struct Pattern {
    enum PatternType { LITERAL_PATTERN, VARIABLE_PATTERN, TYPE_PATTERN, TUPLE_PATTERN, GUARD_PATTERN };
    
    PatternType type;
    String variable_name; // For variable capture
    String type_name; // For type patterns
    Vector<Pattern*> sub_patterns; // For tuple patterns
    ExpressionNode* guard_expression; // For When clauses
    Variant literal_value; // For literal patterns
    
    Pattern() { type = LITERAL_PATTERN; guard_expression = nullptr; }
    ~Pattern() {
        if (guard_expression) delete guard_expression;
        for(int i=0; i<sub_patterns.size(); i++) if(sub_patterns[i]) delete sub_patterns[i];
    }
};

struct MatchCase {
    Pattern* pattern;
    Vector<Statement*> statements;
    
    MatchCase() { pattern = nullptr; }
    ~MatchCase() {
        if (pattern) delete pattern;
        for(int i=0; i<statements.size(); i++) if(statements[i]) delete statements[i];
    }
};

struct PatternMatchStatement : Statement {
    ExpressionNode* expression;
    Vector<MatchCase*> cases;
    
    PatternMatchStatement() : Statement(STMT_PATTERN_MATCH) { expression = nullptr; }
    ~PatternMatchStatement() {
        if (expression) delete expression;
        for(int i=0; i<cases.size(); i++) if(cases[i]) delete cases[i];
    }
};

// Optional Type Expression
struct OptionalAccessExpression : ExpressionNode {
    ExpressionNode* object_expression;
    String member_name;
    bool is_call;
    Vector<ExpressionNode*> arguments;
    
    OptionalAccessExpression() : ExpressionNode() { 
        type = OPTIONAL_ACCESS; 
        object_expression = nullptr;
        is_call = false;
    }
    ~OptionalAccessExpression() {
        if(object_expression) delete object_expression;
        for (int i = 0; i < arguments.size(); i++) if (arguments[i]) delete arguments[i];
    }
};

// Lambda Expression Node
struct LambdaNode : public ExpressionNode {
    Vector<Parameter> parameters;
    ExpressionNode* body_expression;  // For arrow syntax: Lambda(x) => x * 2
    Vector<Statement*> body_statements;  // For block syntax: Function(x) ... End Function
    String return_type;
    bool is_arrow;  // True for => syntax, false for block
    
    LambdaNode() { type = LAMBDA; body_expression = nullptr; is_arrow = true; }
    virtual ~LambdaNode() {
        if (body_expression) delete body_expression;
        for (int i = 0; i < body_statements.size(); i++) if (body_statements[i]) delete body_statements[i];
    }
    virtual ExpressionNode* duplicate() override {
        // Lambdas are not duplicated (complex ownership) - return null
        return nullptr;
    }
};

// Type Check Expression
struct TypeCheckExpression : ExpressionNode {
    ExpressionNode* expression;
    AdvancedType* check_type;
    
    TypeCheckExpression() : ExpressionNode() {
        type = TYPE_CHECK;
        expression = nullptr;
        check_type = nullptr;
    }
    ~TypeCheckExpression() {
        if(expression) delete expression;
        if(check_type) delete check_type;
    }
};

// Class System Support
struct PropertyDefinition : public ASTNode {
    enum PropertyType { PROP_GET, PROP_LET, PROP_SET };
    
    String name;
    PropertyType property_type;
    String return_type;
    Vector<Parameter> parameters;
    Vector<Statement*> body;
    int end_line = 0; // Source line of End Property
    
    PropertyDefinition() : property_type(PROP_GET) {}
    ~PropertyDefinition() {
        for (Statement* s : body) { if(s) delete s; }
    }
};

inline void ModuleNode::delete_properties() {
    for (int i = 0; i < properties.size(); i++) if (properties[i]) delete properties[i];
}

struct ClassDefinition : public ASTNode {
    String name;
    String base_class;  // For inheritance
    Vector<VariableDefinition*> members;
    Vector<SubDefinition*> methods;
    Vector<PropertyDefinition*> properties;
    Vector<EventDefinition*> events;
    Vector<String> implements_list; // Class Foo Implements IBar
    SubDefinition* class_initialize;  // Class_Initialize sub
    SubDefinition* class_terminate;   // Class_Terminate sub
    bool is_public;
    
    ClassDefinition() : class_initialize(nullptr), class_terminate(nullptr), is_public(true) {}
    ~ClassDefinition() {
        for (VariableDefinition* v : members) { if(v) delete v; }
        for (SubDefinition* s : methods) { if(s) delete s; }
        for (PropertyDefinition* p : properties) { if(p) delete p; }
        for (EventDefinition* e : events) { if(e) delete e; }
        // class_initialize and class_terminate are also in methods, so don't double-delete
    }
};

// ── v3.3.0 New Statement Types ──

// Resume / Resume Next / Resume <label>
struct ResumeStatement : public Statement {
    enum ResumeType { RESUME_PLAIN, RESUME_NEXT, RESUME_LABEL };
    ResumeType resume_type;
    String label_name; // Only for RESUME_LABEL
    ResumeStatement() : Statement(STMT_RESUME), resume_type(RESUME_PLAIN) {}
};

// On expr GoTo label1, label2, ...
struct OnGotoStatement : public Statement {
    ExpressionNode* index_expression;
    Vector<String> labels;
    OnGotoStatement() : Statement(STMT_ON_GOTO), index_expression(nullptr) {}
    virtual ~OnGotoStatement() { if(index_expression) delete index_expression; }
};

// On expr GoSub label1, label2, ...
struct OnGosubStatement : public Statement {
    ExpressionNode* index_expression;
    Vector<String> labels;
    OnGosubStatement() : Statement(STMT_ON_GOSUB), index_expression(nullptr) {}
    virtual ~OnGosubStatement() { if(index_expression) delete index_expression; }
};

// Get #filenum, [recno], varname
struct GetFileStatement : public Statement {
    ExpressionNode* file_number;
    ExpressionNode* record_number; // Optional
    ExpressionNode* variable;      // Target variable (VariableNode)
    GetFileStatement() : Statement(STMT_GET_FILE), file_number(nullptr), record_number(nullptr), variable(nullptr) {}
    virtual ~GetFileStatement() {
        if(file_number) delete file_number;
        if(record_number) delete record_number;
        if(variable) delete variable;
    }
};

// Put #filenum, [recno], expression
struct PutFileStatement : public Statement {
    ExpressionNode* file_number;
    ExpressionNode* record_number; // Optional
    ExpressionNode* expression;    // Value to write
    PutFileStatement() : Statement(STMT_PUT_FILE), file_number(nullptr), record_number(nullptr), expression(nullptr) {}
    virtual ~PutFileStatement() {
        if(file_number) delete file_number;
        if(record_number) delete record_number;
        if(expression) delete expression;
    }
};

// Swap a, b
struct SwapStatement : public Statement {
    ExpressionNode* left;   // Variable/array element
    ExpressionNode* right;  // Variable/array element
    SwapStatement() : Statement(STMT_SWAP), left(nullptr), right(nullptr) {}
    virtual ~SwapStatement() {
        if(left) delete left;
        if(right) delete right;
    }
};

// Module ModuleName ... End Module (contains Subs, Variables, Constants)
struct ModuleStatement : public Statement {
    String module_name;
    Vector<SubDefinition*> subs;
    Vector<VariableDefinition*> variables;
    Vector<ConstStatement*> constants;
    ModuleStatement() : Statement(STMT_MODULE) {}
    virtual ~ModuleStatement() {
        // subs/vars/consts lifetime managed by parser (registered into module)
    }
};

// Array literal expression node: [1, 2, 3]
struct ArrayLiteralNode : public ExpressionNode {
    Vector<ExpressionNode*> elements;
    ArrayLiteralNode() { type = LITERAL; }  // Reuse LITERAL type
    virtual ~ArrayLiteralNode() {
        for(int i=0; i<elements.size(); i++) if(elements[i]) delete elements[i];
    }
    virtual ExpressionNode* duplicate() override {
        ArrayLiteralNode* n = new ArrayLiteralNode();
        for(int i=0; i<elements.size(); i++) n->elements.push_back(elements[i]->duplicate());
        return n;
    }
    bool is_array_literal() const override { return true; }
};

// Dictionary literal expression node: {"key": val, ...}
struct DictLiteralNode : public ExpressionNode {
    Vector<ExpressionNode*> keys;
    Vector<ExpressionNode*> values;
    DictLiteralNode() { type = LITERAL; }
    virtual ~DictLiteralNode() {
        for(int i=0; i<keys.size(); i++) { if(keys[i]) delete keys[i]; if(values[i]) delete values[i]; }
    }
    virtual ExpressionNode* duplicate() override {
        DictLiteralNode* n = new DictLiteralNode();
        for(int i=0; i<keys.size(); i++) { n->keys.push_back(keys[i]->duplicate()); n->values.push_back(values[i]->duplicate()); }
        return n;
    }
    bool is_dict_literal() const override { return true; }
};

} // namespace VisualGasic

#endif // VISUAL_GASIC_AST_H
