#ifndef VISUAL_GASIC_PARSER_H
#define VISUAL_GASIC_PARSER_H

#include "visual_gasic_tokenizer.h"
#include "visual_gasic_ast.h"
#include "visual_gasic_profiler.h"

using namespace VisualGasic;

class VisualGasicParser {
    Vector<VisualGasicTokenizer::Token> tokens;
    int current_pos;

    VisualGasicTokenizer::Token peek(int offset = 0);
    VisualGasicTokenizer::Token advance();
    VisualGasicTokenizer::Token previous();
    bool match(VisualGasicTokenizer::TokenType type);
    bool check(VisualGasicTokenizer::TokenType type);
    bool is_at_end();

public:
    struct ParsingError {
        int line;
        int column;
        String message;
    };
    Vector<ParsingError> errors;
    int error_count;
    static const int MAX_ERRORS = 100;  // Stop parsing after this many errors
    
    // Pending statements from multi-declaration parsing (e.g., Dim a, b, c As Integer)

    VisualGasicParser();
    ~VisualGasicParser();

    ModuleNode* current_module; // Store reference to module being parsed
    
    ModuleNode* parse(const Vector<VisualGasicTokenizer::Token>& p_tokens);
    static bool parse_data_values_from_text(const String& text, Vector<ExpressionNode*>& values, String& parse_error);

private:
    void error(const String& message, int p_line = -1);
    void synchronize(); // Error recovery: skip to next statement boundary
    void check_duplicate_module_names(ModuleNode* module);
    // VB6 array parameter: Name() or Name(bounds). The parentheses are not a
    // call and must not end the parameter list.
    void consume_array_parameter_parens(bool &is_array);
    void consume_optional_next_variable();

    DeclareStatement* parse_declare(bool dllimport_prefix = false);
    SubDefinition* parse_sub();
    StructDefinition* parse_struct();
    EventDefinition* parse_event();
    ClassDefinition* parse_class();
    InterfaceDefinition* parse_interface();
    PropertyDefinition* parse_property();
    Statement* parse_statement();
    Statement* try_parse_qb_graphics();
    
    // Detailed statement parsers
    DimStatement* parse_dim(bool block_scoped = false, bool keyword_already_eaten = false);
    ConstStatement* parse_const();
    RaiseEventStatement* parse_raise_event(); // Helper
    bool declares_procedure(const String &p_name) const;
    DimStatement* parse_declarator(bool block_scoped);
    void split_multi_declaration(int p_name_pos);
    Statement* parse_using();
    IfStatement* parse_if();
    Statement* parse_for();
    WhileStatement* parse_while();
    DoStatement* parse_do();
    OscillateStatement* parse_oscillate();
    RepeatStatement* parse_repeat();
    CycleStatement* parse_cycle();
    EveryStatement* parse_every();
    TweenStatement* parse_tween();
    SelectStatement* parse_select();
    Statement* parse_return();
    Statement* parse_continue();
    Statement* parse_assignment_or_call();
    
    PrintStatement* parse_print();
    WriteStatement* parse_write();
    DataStatement* parse_data();
    DataStatement* parse_data_file();
    LoadDataStatement* parse_load_data();
    ReadStatement* parse_read();
    RestoreStatement* parse_restore();
    ClearDataStatement* parse_clear_data();
    LoadDataStatement* parse_data_from_string();
    OpenStatement* parse_open();
    CloseStatement* parse_close();
    SeekStatement* parse_seek();
    KillStatement* parse_kill();
    NameStatement* parse_name();
    TryStatement* parse_try();
    InputStatement* parse_input(bool is_line);
    ExitStatement* parse_exit();
    ReDimStatement* parse_redim();
    EraseStatement* parse_erase();
    WithStatement* parse_with();
    RaiseStatement* parse_raise();
    WheneverSectionStatement* parse_whenever();
    SuspendWheneverStatement* parse_suspend_whenever();
    ResumeWheneverStatement* parse_resume_whenever();
    
    // Multitasking parsing functions
    AsyncFunctionStatement* parse_async_function();
    Statement* parse_await();
    TaskRunStatement* parse_task_run();
    TaskWaitStatement* parse_task_wait();
    ParallelForStatement* parse_parallel_for();
    ParallelSectionStatement* parse_parallel_section();
    
    // Advanced type system parsing
    PatternMatchStatement* parse_pattern_match();
    Pattern* parse_pattern();
    MatchCase* parse_match_case();
    AdvancedType* parse_advanced_type();
    SubDefinition* parse_generic_function();
    ExpressionNode* parse_optional_access();
    ExpressionNode* parse_type_check();
    
    void parse_enum(bool p_is_flags = false); // Parses Enum block

    // Expression parsing
    ExpressionNode* parse_expression(); // Pythonic If-Else
    ExpressionNode* parse_null_coalesce(); // ?? operator
    ExpressionNode* parse_logical_or(); // OR
    ExpressionNode* parse_and();        // AND
    ExpressionNode* parse_not();        // NOT
    ExpressionNode* parse_comparison(); // = < >
    ExpressionNode* parse_shift();      // << >>
    ExpressionNode* parse_addition();   // + - &
    ExpressionNode* parse_term();       // * /
    ExpressionNode* parse_exponentiation(); // ** (Power)
    ExpressionNode* parse_unary();
    ExpressionNode* parse_factor();     // ( ) Lit Var Call unary-
    ExpressionNode* parse_postfix_chain(ExpressionNode* left); // .member, (args), [index] after any primary
    ExpressionNode* parse_call_argument(String &out_name); // expr, or name:=expr
    ExpressionNode* parse_lambda();     // Lambda(x) => expr or Function(x) ... End Function

    // Parser-owned allocations tracking: register nodes created during
    // parsing so the parser can free them on failure. On successful
    // parse ownership is typically transferred to the returned
    // `ModuleNode`, in which case the parser will clear the tracker
    // without deleting the nodes.
    ASTNode* register_node(ASTNode* p_node);
    void unregister_node(ASTNode* p_node);
    ExpressionNode* register_node(ExpressionNode* p_node);
    void unregister_node(ExpressionNode* p_node);

    // Internal list of parser-owned allocations
    Vector<ASTNode*> allocated_nodes;
    Vector<ExpressionNode*> allocated_expr_nodes;
public:
    // Clear tracked allocations without deleting them (used when ownership
    // has been transferred to the AST to avoid double-free in parser dtor).
    void clear_tracked_nodes();

    static String format_iif_to_inline(const String& p_source);
};

#endif // VISUAL_GASIC_PARSER_H
