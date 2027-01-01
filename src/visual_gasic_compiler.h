#ifndef VISUAL_GASIC_COMPILER_H
#define VISUAL_GASIC_COMPILER_H

#include "visual_gasic_bytecode.h"
#include "visual_gasic_ast.h"
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/templates/vector.hpp>

using namespace VisualGasic;
using namespace godot;

class VisualGasicCompiler {
public:
    enum ValueType {
        VT_UNKNOWN = 0,
        VT_INT,
        VT_FLOAT
    };

    VisualGasicCompiler();
    ~VisualGasicCompiler();

    // extra_buffer_vars: optional set of lowercased variable names (gathered by the
    // caller across ALL modules of the running instance, e.g. via collect_buffer_var_names())
    // that are known to hold MemoryBuffer objects. Needed because a module-level global can be
    // assigned its MemoryBuffer identity in one module (e.g. a shared "memory" module's Init sub)
    // while being indexed from Subs compiled out of a completely different imported module — a
    // purely intra-module AST scan can never see across that boundary.
    bool compile(ModuleNode* module, const String& entry_point, BytecodeChunk* chunk, const HashSet<String>* extra_buffer_vars = nullptr);

    // Static utility: recursively scans a single module's Subs for "X = New MemoryBuffer(...)"
    // / "Set X = New MemoryBuffer(...)" assignments, inserting lowercased names into `out`.
    // Exposed so callers (e.g. VisualGasicInstance) can pre-compute a cross-module buffer-var
    // name set to pass into compile() via extra_buffer_vars.
    static void scan_module_for_buffer_vars(ModuleNode* module, HashSet<String>& out);
    static void scan_stmt_for_buffer_vars(Statement* stmt, HashSet<String>& out);

    // Imported module ASTs (same compilation unit) — used to emit ByRef write-back
    // for calls like Main → Pane.OpenSelected(ByRef path).
    Vector<ModuleNode*> import_modules;

    SubDefinition* resolve_call_target(const String &method_name, int arg_count) const;

private:
    BytecodeChunk* current_chunk;
    int current_line;
    int last_emitted_debug_line;  // skip back-to-back OP_DEBUG_LINE for the same source line
    // Exit Sub / Exit Function jump here so stepping lands on End Sub / End Function.
    Vector<int> procedure_exit_jumps;
    bool compile_ok;
    String ast_fallback_reason;
    void bail_to_ast(const char *reason);
    // Reorder name:=value arguments onto the callee's parameter list.
    bool reorder_named_arguments(const String &method_name, Vector<ExpressionNode*> &args, Vector<String> &names);

    HashMap<String, int> local_slots;
    HashMap<String, ValueType> local_types;
    HashMap<String, Variant> local_const_map;  // Procedure-scoped Const name → inlined value
    HashSet<String> array_vars;
    HashSet<String> string_key_arrays;
    HashSet<String> param_vars;  // Parameter names — needed for array-access disambiguation
    HashSet<String> dictionary_vars;
    HashSet<String> trusted_dictionary_vars;
    HashSet<String> sole_owner_dict_vars;  // Dicts proven to have sole ownership → use VGFastStringDict
    HashSet<String> buffer_vars;        // (M5) Variables declared As New MemoryBuffer → use Buffer opcodes
    HashMap<String, ValueType> array_types;
    // Declared Integer/Long element type is not proof of the values. An array
    // in this set has been passed to a call, stored a non-integer, or received
    // an element from an array already in this set. A read is not an integer
    // for the whole procedure, including statements that appear before the
    // store that made the contents unproven.
    mutable HashSet<String> unproven_int_arrays;
    // Untyped locals that receive an unproven element. Inferred VT_INT must
    // not stick for a later i64 add: the non-integer store may be textually
    // later, or in a loop body after an integer update.
    mutable HashSet<String> demoted_inferred_ints;
    HashMap<String, String> array_bound_vars;
    HashSet<String> typed_locals;
    HashSet<String> declared_string_vars;  // String locals, params and block locals: assignment stores the VB display string
    HashSet<String> declared_float_vars;  // Single/Double locals, params and block locals: assignment stores a Double
    HashSet<String> declared_bool_vars;  // Boolean locals, params and block locals: assignment stores a Boolean
    HashSet<String> declared_int_vars;  // Integer/Long locals, params and block locals: assignment rounds (VB6 CLng)
    HashSet<String> non_local_names;
    HashSet<String> used_vars;
    HashMap<String, int> expr_cache;
    // Statement-scoped CSE bookkeeping: every `SET_LOCAL __cse_N; GET_LOCAL
    // __cse_N` pair the BINARY_OP compiler emits (code offset of the SET and
    // the slot), and the slots a later expr_cache hit actually read.  A pair
    // whose slot was never read again by the end of its statement is NOP'd
    // out (the optimizer compacts the NOPs), so single-use expressions do
    // not pay a store + reload + Variant copy for a cache nobody consults.
    Vector<int> cse_pair_pos;
    Vector<int> cse_pair_slot;
    HashSet<int> cse_reused_slots;
    Vector<String> loop_vars;
    Vector<String> loop_bound_vars;
    // Stack of pending exit-jump addresses for Exit For / Exit Do.
    // Each entry is a list of jump offsets that must be patched to
    // point past the enclosing loop once it finishes compiling.
    Vector<Vector<int>> loop_exit_jumps;
    // Stack of bytecode offsets where Continue should jump to (the
    // increment/re-test point of each enclosing loop).
    Vector<int> loop_continue_targets;
    // Stack of forward-jump addresses emitted by Continue when the
    // target is not yet known (body compiled before increment).
    Vector<Vector<int>> loop_continue_forward_jumps;
    // Try/Finally: Exit/Return/Continue/GoTo that leaves a protected region runs
    // Finally (innermost first) before the real exit. exit_code_slot holds
    // 0 fallthrough, 1 Exit Sub/Function, 2 Return <expr>, 3 bare Return,
    // 1000+loop Exit loop, 2000+loop Continue, 4000+label GoTo.
    struct TryExitFrame {
        int loop_depth_at_entry = 0;
        int exit_code_slot = -1;
        int region_id = -1;
        bool handler_still_pushed = false;
        Vector<int> jumps_to_finally;
    };
    Vector<TryExitFrame> try_exit_frames;
    bool begin_try_exit_frame(int region_id);
    void note_try_handler_popped();
    TryExitFrame close_try_exit_frame_at_finally();
    void emit_leave_via_finally(int code);
    void emit_try_exit_dispatch(const TryExitFrame &fr);
    bool try_frame_encloses_loop(int loop_index) const;
    // Lexical Try regions while compiling. phases: 0 try, 1 catch, 2 finally.
    struct GotoLabelRegion {
        Vector<int> ids;
        Vector<int> phases;
    };
    HashMap<String, GotoLabelRegion> goto_label_regions;
    Vector<String> goto_exit_labels;
    Vector<int> compile_goto_ids;
    Vector<int> compile_goto_phases;
    int next_goto_region_id = 1;
    void scan_goto_regions(const Vector<Statement *> &stmts);
    void emit_plain_goto(const String &key);
    void emit_protected_goto_error();
    void emit_goto_label(const String &key);
    bool goto_label_contains_region(const String &key, int region_id) const;
    // GoTo label support: label_name → bytecode offset (filled in first pass)
    HashMap<String, int> label_positions;
    // Forward GoTo jumps that need patching: label_name → list of jump offsets
    HashMap<String, Vector<int>> goto_forward_jumps;
    int temp_local_id = 0;
    int pending_vector_draw_skip = 0;
    int _draw_invariant_color_slot = -1;
    SubDefinition* current_sub = nullptr;
    ModuleNode* current_module = nullptr;

    struct BlockScopeCompile {
        HashMap<String, int> slots;
        int count = 0;
    };
    Vector<BlockScopeCompile> block_scope_stack;

    int count_block_scoped_lets_in_stmts(const Vector<Statement*> &stmts) const;
    int count_block_scoped_lets_stmt(Statement *stmt) const;
    bool lookup_block_local(const String &name, int &r_frame, int &r_offset) const;
    int allocate_block_local(const String &name, ValueType vt);
    void compile_statement_block(const Vector<Statement*> &stmts);
	void emit_collection_element_type(const DimStatement *p_dim, int p_slot);

    void emit_byte(uint8_t byte);
    void emit_f32(float p_value);
    void emit_i32(int32_t p_value);
    void emit_bytes(uint8_t byte1, uint8_t byte2);
    void emit_const_index(int idx);  // 2-byte LE constant pool index
    void emit_constant(const Variant& value);
    void emit_return();
    void emit_debug_line(int line);
    void emit_procedure_epilogue(int end_line);
    int emit_jump(uint8_t op);
    void patch_jump(int offset_pos);
    void emit_loop(int loop_start);

    int get_or_add_local(const String &name, ValueType type);
    void mark_local_declared(int slot);
    ValueType get_local_type(const String &name) const;
    bool is_declared_integer_var(const String &name) const;
    bool emit_vb_integer_coercion(const String &name, ExpressionNode *value);
    bool is_declared_float_var(const String &name) const;
    bool emit_vb_float_coercion(const String &name, ExpressionNode *value);
    bool is_declared_string_var(const String &name) const;
    bool emit_vb_string_coercion(const String &name, ExpressionNode *value);
    bool is_declared_bool_var(const String &name) const;
    bool emit_vb_boolean_coercion(const String &name, ExpressionNode *value);
    void emit_cbool_call();
    void compile_assign_value(ExpressionNode *value);
    uint8_t to_local_type(ValueType type) const;

    void collect_locals(Statement* stmt);
    void collect_used_vars_stmt(Statement* stmt);
    void collect_used_vars_expr(ExpressionNode* expr);
    void collect_used_vars_assignment_target(ExpressionNode* target);
    void collect_vars_in_expr(ExpressionNode* expr, HashSet<String> &out) const;
    void collect_assigned_vars_stmt(Statement* stmt, HashSet<String> &out) const;

    bool is_pure_expr(ExpressionNode* expr) const;
    bool is_fast_array_var(const String &name) const;
    // True only when this local was declared with integer elements, every
    // element store is an integer, and the array object is never aliased.
    // A PackedInt64Array has no runtime mark that would separate this
    // optimization from an explicit PackedInt64Array, so the optimization is
    // not used once either condition fails.
    bool int_array_ops_ok(const String &name) const;
    bool is_declared_int_array(const String &name) const;
    void note_unproven_int_array(const String &name) const;
    void note_unproven_int_array_store(const String &name, ExpressionNode *value) const;
    void note_int_array_copied(ExpressionNode *expr) const;
    // An expression or statement shape the walker does not understand can
    // still publish the array. Packed element ops are then unsafe.
    void note_every_int_array_unproven() const;
    bool expr_reads_unproven_int(ExpressionNode *expr) const;
    void note_demoted_inferred_int(const String &name) const;
    // Size is on the stack. Variant Array of Integer zeros, matching the AST
    // container for Dim As Integer. PackedInt64Array cannot store 1.5.
    void emit_variant_int_array(const String &name);
    bool is_dictionary_var(const String &name) const;
    // The element expressions of a VB6 `Array(e1, …, en)` literal, or nullptr
    // when `expr` is anything else (including a user variable named Array).
    const Vector<ExpressionNode*> *array_literal_elements(ExpressionNode* expr) const;
    bool is_trusted_dictionary_var(const String &name) const;
    bool is_sole_owner_dict_var(const String &name) const;
    bool is_buffer_var(const String &name) const;
    void _check_dict_escapes(Statement* stmt, HashSet<String> &escaped) const;
    void _check_expr_escapes(ExpressionNode* expr, HashSet<String> &escaped) const;
    String extract_bound_var(ExpressionNode* expr) const;
    bool is_loop_string_concat(ForStatement* f, String &target_name, String &literal_value) const;
    bool is_loop_array_fill(ForStatement* f, String &arr_var) const;
    bool is_allocations_loop(ForStatement* f, String &sum_var, String &arr_var, String &tmp_var, String &literal_value, String &iter_var, String &size_var) const;
    bool is_interop_loop(ForStatement* outer, String &sum_var, String &literal_value, ForStatement* &inner_out) const;
    bool is_nested_array_dict_sum(ForStatement* outer, String &sum_var, String &arr_var, String &dict_var, String &iter_var) const;
    bool is_nested_array_sum(ForStatement* outer, String &sum_var, String &arr_var, String &iter_var) const;
    bool is_nested_foreach_array_sum(ForStatement* outer, String &sum_var, String &arr_var, String &iter_var) const;
    bool is_nested_foreach_dict_sum(ForStatement* outer, String &sum_var, String &dict_var, String &keys_var, String &iter_var) const;
    bool is_nested_arith_loop(ForStatement* outer, String &sum_var, int64_t &k, int64_t &c) const;
    bool is_nested_inc_loop(ForStatement *outer, String &r_var, int64_t &r_delta) const;
    bool is_simple_arith_loop(ForStatement* f, String &sum_var, int64_t &k, int64_t &c) const;
    bool is_simple_f64_accum_loop(ForStatement* f, String &acc_var, double &delta) const;
    bool try_emit_get_array_i64_local(const String &arr_name, ExpressionNode *index);
    bool try_emit_set_array_i64_local(const String &arr_name, ExpressionNode *index, ExpressionNode *value);
    bool try_local_axis(const String &name, const String &member, int &slot, int &axis);
    bool try_emit_get_index(const String &arr_name, ExpressionNode *index);
    bool try_emit_set_index(const String &arr_name, ExpressionNode *index, ExpressionNode *value);
    bool try_emit_append(CallStatement *s);
    bool try_compile_packed_hp_state_for(ForStatement *f);
    bool try_compile_packed_nearest_for(ForStatement *f);
    bool try_compile_packed_ribbon_for(ForStatement *f);
    bool is_nested_branch_loop(ForStatement* outer, String &sum_var, String &flag_var) const;
    bool is_nested_string_concat(ForStatement* outer, String &target_name, String &literal_value, ForStatement* &inner_out) const;
    bool is_nested_dict_keys_sum(ForStatement* outer, String &sum_var, String &dict_var, String &keys_var, String &iter_var) const;
    bool is_nested_dict_keys_set_sum(ForStatement* outer, String &sum_var, String &dict_var, String &keys_var, String &iter_var) const;
    bool is_constant_expr(ExpressionNode* expr) const;
    Variant eval_constant_expr(ExpressionNode* expr) const;
    bool local_shadows_const(const String &name) const;
    bool is_engine_constructor_name(const String &name) const;
    bool emit_constructor_call(ExpressionNode *p_base, const Vector<ExpressionNode *> &p_args);
    bool try_fold_engine_constant(const String &name, Variant &r_value) const;
    // Module Const/Dim arrays must not steal `friendly(msg)` when Function friendly exists.
    bool unshadowed_procedure_call(const String &name, int arg_count) const;
    bool try_constant_f64(ExpressionNode* expr, double &r_out) const;
    bool try_constant_bool(ExpressionNode* expr, bool &r_out) const;
    bool try_constant_color(ExpressionNode* expr, Color &r_out) const;
    bool try_find_invariant_draw_color(const Vector<Statement*> &body, Variant &r_color) const;
    bool try_emit_draw_rect_f64(const Vector<ExpressionNode*> &args);
    bool try_emit_draw_line_f64(const Vector<ExpressionNode*> &args);
    bool try_emit_draw_circle_f64(const Vector<ExpressionNode*> &args);
    bool try_emit_draw_texture_rect_f64(const Vector<ExpressionNode*> &args);
    bool try_emit_draw_call(CallStatement *s, SubDefinition *target_func, bool discard_result);
    bool try_emit_packed_append_literal(CallStatement *s);
    // FileAccess.open(path, mode) and other ClassDB static methods. Returns
    // false when the name is a real variable, a singleton, or not a static method.
    bool try_emit_classdb_static_call(ExpressionNode *base, const String &method, const Vector<ExpressionNode *> &args, bool discard);
    SubDefinition *find_sub_by_name(const String &p_name) const;
    // Scalar local/param whose name is also a Sub or Function. The function's
    // own return variable is not a hide: Ink() inside Function Ink stays a call.
    bool scalar_local_hides_procedure(const String &name) const;
    void emit_ambiguous_name(const String &name, bool as_expression);
    bool try_get_module_grid_constants(int64_t &r_cols, int64_t &r_cell) const;
    bool try_parse_grid_axis_sub(const String &p_name, bool p_want_x, int64_t &r_cols, int64_t &r_cell) const;
    bool try_emit_grid_axis_inline(const String &p_func_name, const Vector<ExpressionNode*> &args, bool p_want_x);
    bool is_scalar_fast_param_sub(SubDefinition *sub) const;
    bool try_parse_trivial_i64_call_delta(SubDefinition *sub, int64_t &r_delta) const;
    bool try_emit_inline_trivial_user_call(CallExpression *call, SubDefinition *target);
    bool try_compile_grid_draw_fusion(const Vector<Statement*> &stmts, int &io_i, const String &p_loop_var);
    bool try_const_i64_from_expr(ExpressionNode *p_expr, int64_t &r_out) const;
    bool is_grid_axis_assign(Statement *p_stmt, const String &p_axis_name, const String &p_loop_var,
            String &r_x_var, String &r_y_var, bool p_want_x) const;
    bool try_compile_grid_draw_for_fusion(ForStatement *p_for);
    bool try_compile_grid_polyline_for_fusion(ForStatement *p_for);
    bool try_compile_offset_rect_for_fusion(ForStatement *p_for);
    bool try_compile_vector_uniform_rect_for_fusion(ForStatement *p_for, const Vector<Statement*> &p_stmts, int p_index, int &r_skip_after);
    bool parse_checksum_tail(ExpressionNode *p_expr, int64_t &r_add) const;
    bool parse_grid_checksum_stmt(Statement *p_stmt, String &r_cs_var, const String &p_x_var,
            const String &p_y_var, int64_t &r_add) const;
    ValueType infer_type(ExpressionNode* expr) const;

    void compile_statement(Statement* stmt);
    void compile_statement_body(Statement* stmt);
    void compile_expression(ExpressionNode* expr);

    // ByRef write-back (v6.2): after an OP_CALL to target_func, emit
    // OP_BYREF_LOAD + OP_SET_LOCAL/OP_SET_GLOBAL for every ByRef parameter that
    // is bound to a simple variable argument, so the caller's variable receives
    // the callee's post-call value. This lets Subs that make ByRef calls compile
    // to bytecode instead of falling back to the AST interpreter. Net-zero stack
    // effect per param (push captured value, then store pops it), so it is safe
    // to emit in both statement and expression call contexts.
    void emit_byref_writebacks(SubDefinition* target_func, const Vector<ExpressionNode*>& arguments);

    // M6: Try to compile a Select Case as a dense O(1) jump table.
    // Returns true if successful (and emits bytecode), false if fallback needed.
    bool try_compile_jump_table(SelectStatement* s);

    // Pass 2: namespace dispatch. If base_obj is the bare identifier
    // "Camera"/"Sound"/"Bus" (not shadowed by a local/param/array/dict),
    // returns the lowercase namespace name; otherwise returns "".
    String detect_namespace_call(ExpressionNode* base_obj) const;
    // Imported module qualified call: ModuleName.SubName — returns module name
    // when base_obj is a bare identifier matching an Import basename (not shadowed).
    String detect_imported_module_call(ExpressionNode* base_obj) const;
};

#endif
