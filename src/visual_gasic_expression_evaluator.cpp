#include "visual_gasic_expression_evaluator.h"
#include "visual_gasic_instance.h"
#include "visual_gasic_builtins.h"
#include "visual_gasic_godot_ctors.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/classes/tree.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>


Variant VisualGasicExpressionEvaluator::evaluate(ExpressionNode* expr, Context& ctx) {
    if (!expr) return Variant();

    if (expr->type == ExpressionNode::EXPRESSION_IIF) {
        IIfNode* iif = (IIfNode*)expr;
        Variant cond = evaluate(iif->condition, ctx);
        if (cond.booleanize()) {
            return evaluate(iif->true_part, ctx);
        } else {
            return evaluate(iif->false_part, ctx);
        }
    }

    if (expr->type == ExpressionNode::WITH_CONTEXT) {
        if (ctx.with_stack.is_empty()) {
            // No error reporter in context, fallback to print
            UtilityFunctions::print("Invalid use of .Member outside With block");
            return Variant();
        }
        return ctx.with_stack[ctx.with_stack.size() - 1];
    }
    if (expr->type == ExpressionNode::LITERAL) {
        ArrayLiteralNode *arr_lit = dynamic_cast<ArrayLiteralNode *>(expr);
        if (arr_lit) {
            Array result;
            for (int i = 0; i < arr_lit->elements.size(); i++) {
                result.push_back(evaluate(arr_lit->elements[i], ctx));
            }
            return result;
        }
        DictLiteralNode *dict_lit = dynamic_cast<DictLiteralNode *>(expr);
        if (dict_lit) {
            Dictionary result;
            for (int i = 0; i < dict_lit->keys.size(); i++) {
                result[evaluate(dict_lit->keys[i], ctx)] = evaluate(dict_lit->values[i], ctx);
            }
            return result;
        }
        return ((LiteralNode*)expr)->value;
    }
    if (expr->type == ExpressionNode::ME) {
        if (!ctx.owner) return Variant();
        return ctx.owner;
    }
    if (expr->type == ExpressionNode::NEW) {
        NewNode* n = (NewNode*)expr;
        if (n->class_name.nocasecmp_to("MemoryBlock") == 0) {
            int size = 0;
            if (n->args.size() > 0) {
                Variant v = evaluate(n->args[0], ctx);
                size = (int)v;
            }
            PackedByteArray pba;
            pba.resize(size);
            return pba;
        }
        if (n->class_name.nocasecmp_to("Dictionary") == 0) {
            return Dictionary();
        }
        // Godot value types: New Vector2i() / New Color() — not ClassDB classes.
        if (is_godot_type_constructor(n->class_name)) {
            Array ctor_args;
            for (int i = 0; i < n->args.size(); i++) {
                ctor_args.push_back(evaluate(n->args[i], ctx));
            }
            return construct_godot_type(n->class_name, ctor_args);
        }
        // Custom Structs or Types?
        // Check struct definitions
        // Not available in context, fallback to Variant()
        // Resolve VB aliases (Timer -> VGTimer) before Godot ClassDB, matching bytecode/AST walker.
        String resolved = vg_resolve_classdb_alias(n->class_name);
        if (resolved.is_empty()) {
            resolved = n->class_name;
        }
        if (ClassDB::class_exists(resolved)) {
            if (Engine::get_singleton()->has_singleton(resolved)) {
                Object *s = Engine::get_singleton()->get_singleton(resolved);
                if (s) return Variant(s);
                return Variant();
            }
            if (!ClassDB::can_instantiate(resolved)) {
                return Variant();
            }
            // Keep as Variant so RefCounted subclasses retain their refcount.
            Variant inst = ClassDB::instantiate(resolved);
            if (inst.get_type() == Variant::OBJECT) return inst;
        }
        return Variant();
    }
    if (expr->type == ExpressionNode::VARIABLE) {
        String name = ((VariableNode*)expr)->name;
        // ── Fast path for common VB6 system variables ──
        // These are checked before any dictionary/property lookup to avoid
        // expensive has_key() + node_path() + snake_case conversions.
        if (name.nocasecmp_to("FreeFile") == 0) {
            for(int i=1; i<=255; i++) {
                if (!ctx.open_files.has(i)) return i;
            }
            UtilityFunctions::print("Too many files open");
            return 0;
        }
        if (name.nocasecmp_to("Godot") == 0) {
            return Engine::get_singleton();
        }
        // ── Fast constant path ──
        if (name.nocasecmp_to("True") == 0) return true;
        if (name.nocasecmp_to("False") == 0) return false;
        if (name.nocasecmp_to("Nothing") == 0) return Variant();
        if (name.nocasecmp_to("Null") == 0) return Variant();
        if (name.nocasecmp_to("vbCrLf") == 0) return String("\r\n");
        if (name.nocasecmp_to("vbCr") == 0) return String("\r");
        if (name.nocasecmp_to("vbLf") == 0) return String("\n");
        if (name.nocasecmp_to("vbTab") == 0) return String("\t");
        if (name.nocasecmp_to("vbNullString") == 0) return String();
        if (name.nocasecmp_to("pi") == 0) return Math_TAU / 2.0;
        if (name.nocasecmp_to("math_tau") == 0) return (double)Math_TAU;
        // ── End fast constant path ──
        if (ctx.variables.has(name)) return ctx.variables[name];
        {
            Variant folded;
            if (vg_try_global_enum_value(name, folded)) return folded;
            String native_cls = "Node";
            if (ctx.instance) {
                if (ctx.instance->get_owner()) {
                    native_cls = ctx.instance->get_owner()->get_class();
                }
            }
            if (vg_try_classdb_integer_constant(native_cls, name, folded)) return folded;
        }
        // Fallback to built-in VB6/Godot constants (matches the main
        // tree-walk evaluator's behavior in visual_gasic_instance_evaluate.inc).
        if (ctx.instance && ctx.instance->is_builtin_constant(name)) {
            return ctx.instance->get_builtin_constants()[name];
        }
        // Fallback to project-wide "Global Const"/"Global Dim" registry
        // (v4.4.0). Without this, a Global Const declared in an Imported
        // module and referenced as a bare function-call argument (this
        // evaluator is used for centralized/expression-level builtin calls
        // like CStr(), Hex(), etc.) would silently resolve to Null instead
        // of its real value.
        if (VisualGasicInstance::get_global_scope().has(name)) {
            return VisualGasicInstance::get_global_scope()[name];
        }
        if (ctx.owner) {
            Variant ret = ctx.owner->get(name);
            if (ret.get_type() != Variant::NIL) return ret;
            String snake = name.to_snake_case();
            ret = ctx.owner->get(snake);
            if (ret.get_type() != Variant::NIL) return ret;
        }
        if (ctx.owner) {
            Node* owner_node = Object::cast_to<Node>(ctx.owner);
            if (owner_node && owner_node->is_inside_tree()) {
                SceneTree *tree = owner_node->get_tree();
                if (tree) {
                    Node* root = tree->get_root();
                    if (root && root->has_node(name)) {
                        return root->get_node<Node>(name);
                    }
                }
            }
        }
        return Variant();
    }
    if (expr->type == ExpressionNode::MEMBER_ACCESS) {
        MemberAccessNode* ma = (MemberAccessNode*)expr;
        
        // Color.White, Color.Red, etc. — named color constants
        if (ma->base_object->type == ExpressionNode::VARIABLE) {
            String base_name = ((VariableNode*)ma->base_object)->name;
            if (base_name.nocasecmp_to("Color") == 0 && Color::find_named_color(ma->member_name) >= 0) {
                return Color::named(ma->member_name);
            }
            if (!ctx.variables.has(base_name)) {
                Variant folded;
                if (vg_try_variant_type_constant(base_name, ma->member_name, folded) ||
                        vg_try_global_enum_constant(base_name, ma->member_name, folded)) {
                    return folded;
                }
            }
        }
        
        Variant base = evaluate(ma->base_object, ctx);
        
        // VG class instance (object ID is an integer)
        if (base.get_type() == Variant::INT && ctx.instance) {
            int obj_id = (int)base;
            Variant ret;
            if (ctx.instance->get_object_member(obj_id, ma->member_name, ret)) {
                return ret;
            }
        }
        
        if (base.get_type() == Variant::DICTIONARY) {
            Dictionary d = base;
            if (d.has(ma->member_name)) return d[ma->member_name];
        }
        bool valid = false;
        Variant ret = base.get_named(ma->member_name, valid);
        if (valid && (ret.get_type() != Variant::NIL || base.has_method(ma->member_name))) return ret;
        if (!valid) {
            ret = base.get_named(ma->member_name.to_lower(), valid);
            if (valid) return ret;
        }
        if (!valid && base.get_type() == Variant::COLOR) {
            const String _lm = ma->member_name.to_lower();
            const char *_ch = _lm == "red" ? "r" : _lm == "green" ? "g" : _lm == "blue" ? "b" : _lm == "alpha" ? "a" : nullptr;
            if (_ch) { ret = base.get_named(_ch, valid); if (valid) return ret; }
        }
        if (base.get_type() == Variant::OBJECT) {
            Object* obj = base;
            String prop_name = ma->member_name;
            if (obj) {
                if (obj->is_class("Node")) {
                    if (prop_name == "Caption") prop_name = "text";
                    if (obj->is_class("Timer")) {
                        if (prop_name == "Interval") {
                            return (double)obj->get("wait_time") * 1000.0;
                        }
                        if (prop_name == "Enabled") {
                            return !Object::cast_to<Timer>(obj)->is_stopped();
                        }
                    }
                    bool is_control = obj->is_class("Control");
                    bool is_2d = obj->is_class("Node2D");
                    bool is_range = obj->is_class("Range");
                    if (is_range) {
                        if (prop_name == "Min") return obj->get("min_value");
                        if (prop_name == "Max") return obj->get("max_value");
                        if (prop_name == "Value") return obj->get("value");
                    }
                    if (is_control || is_2d) {
                        if (prop_name == "Left") {
                            if (is_control) return Object::cast_to<Control>(obj)->get_position().x;
                            if (is_2d) return Object::cast_to<Node2D>(obj)->get_position().x;
                        }
                        if (prop_name == "Top") {
                            if (is_control) return Object::cast_to<Control>(obj)->get_position().y;
                            if (is_2d) return Object::cast_to<Node2D>(obj)->get_position().y;
                        }
                    }
                    if (is_control) {
                        if (prop_name == "Width") return Object::cast_to<Control>(obj)->get_size().x;
                        if (prop_name == "Height") return Object::cast_to<Control>(obj)->get_size().y;
                        if (prop_name == "Visible") return Object::cast_to<Control>(obj)->is_visible();
                        if (obj->is_class("Tree")) {
                            if (prop_name == "Rows") {
                                Tree *t = Object::cast_to<Tree>(obj);
                                return t->get_root() ? t->get_root()->get_child_count() : 0;
                            }
                            if (prop_name == "Cols") {
                                return Object::cast_to<Tree>(obj)->get_columns();
                            }
                        }
                    }
                }
            }
            if (obj) {
                if (ctx.instance) {
                    Variant native_val;
                    if (ctx.instance->try_native_node_property_get(obj, prop_name, native_val)) {
                        return native_val;
                    }
                }
                Variant val = obj->get(prop_name);
                if (val.get_type() != Variant::NIL) return val;
                String snake = prop_name.to_snake_case();
                val = obj->get(snake);
                if (val.get_type() != Variant::NIL) return val;
            }
        }
        return Variant();
    }
    // Optional chaining  ?.  —  returns Nil if base is null instead of error
    if (expr->type == ExpressionNode::OPTIONAL_ACCESS) {
        OptionalAccessExpression* oa = (OptionalAccessExpression*)expr;
        Variant base = evaluate(oa->object_expression, ctx);
        if (base.get_type() == Variant::NIL) return Variant();  // Short-circuit: null?.anything == null
        if (oa->is_call) {
            if (base.get_type() == Variant::OBJECT) {
                Object *obj = base;
                if (obj && obj->has_method(oa->member_name)) {
                    Array call_args;
                    for (int i = 0; i < oa->arguments.size(); i++) {
                        call_args.push_back(evaluate(oa->arguments[i], ctx));
                    }
                    Variant virt_ret;
                    if (VisualGasicInstance::call_vg_engine_virtual(obj, oa->member_name, call_args, virt_ret)) {
                        return virt_ret;
                    }
                    return obj->callv(oa->member_name, call_args);
                }
            }
            return Variant();
        }
        // Otherwise behave like normal member access
        if (base.get_type() == Variant::DICTIONARY) {
            Dictionary d = base;
            if (d.has(oa->member_name)) return d[oa->member_name];
            return Variant();
        }
        bool valid = false;
        Variant ret = base.get_named(oa->member_name, valid);
        if (valid) return ret;
        ret = base.get_named(oa->member_name.to_lower(), valid);
        if (valid) return ret;
        if (!valid && base.get_type() == Variant::COLOR) {
            const String _lm = oa->member_name.to_lower();
            const char *_ch = _lm == "red" ? "r" : _lm == "green" ? "g" : _lm == "blue" ? "b" : _lm == "alpha" ? "a" : nullptr;
            if (_ch) { ret = base.get_named(_ch, valid); if (valid) return ret; }
        }
        if (base.get_type() == Variant::OBJECT) {
            Object* obj = base;
            if (obj) {
                Variant val = obj->get(oa->member_name);
                if (val.get_type() != Variant::NIL) return val;
                val = obj->get(oa->member_name.to_snake_case());
                if (val.get_type() != Variant::NIL) return val;
            }
        }
        return Variant();
    }
    // Lambda expression —  package as a callable Dictionary
    if (expr->type == ExpressionNode::LAMBDA) {
        // Return a Dictionary that wraps the lambda definition for the runtime to invoke
        LambdaNode* lam = (LambdaNode*)expr;
        Dictionary lambda_obj;
        lambda_obj["__vg_lambda"] = true;
        lambda_obj["__vg_is_arrow"] = lam->is_arrow;
        // Store parameter names
        Array param_names;
        for (int i = 0; i < lam->parameters.size(); i++) {
            param_names.push_back(lam->parameters[i].name);
        }
        lambda_obj["__vg_params"] = param_names;
        // Store pointer to the AST node for later execution (as integer)
        lambda_obj["__vg_ast_ptr"] = (uint64_t)lam;
        return lambda_obj;
    }
    if (expr->type == ExpressionNode::ARRAY_ACCESS) {
        ArrayAccessNode* aa = (ArrayAccessNode*)expr;
        if (aa->base && aa->base->type == ExpressionNode::VARIABLE && ctx.instance &&
                ctx.instance->procedure_call_preferred(((VariableNode*)aa->base)->name)) {
            return ctx.instance->evaluate_expression_full(expr);
        }
        Variant base = evaluate(aa->base, ctx);
        if (base.get_type() == Variant::DICTIONARY) {
            Dictionary d = base;
            if (aa->indices.size() > 0) {
                Variant key = evaluate(aa->indices[0], ctx);
                if (d.has(key)) return d[key];
                return Variant();
            }
        }
        if (base.get_type() == Variant::ARRAY) {
            Variant container = base;
            for(int i=0; i<aa->indices.size(); i++) {
                if (container.get_type() != Variant::ARRAY) return Variant();
                Array arr = container;
                int idx = evaluate(aa->indices[i], ctx);
                if (idx >= 0 && idx < arr.size()) {
                    container = arr[idx];
                } else {
                    UtilityFunctions::print("Subscript out of range");
                    return Variant();
                }
            }
            return container;
        }
        // Check if base is a type constructor (Vector2i, Rect2i, etc.) being called as a function
        // aa->base is parsed as a VariableNode even though it's a type name
        if (aa->base->type == ExpressionNode::VARIABLE) {
            String func_name = ((VariableNode*)aa->base)->name;
            if (func_name.nocasecmp_to("Vector2i") == 0 || func_name.nocasecmp_to("Vector3i") == 0 ||
                func_name.nocasecmp_to("Vector4i") == 0 || func_name.nocasecmp_to("Rect2i") == 0) {
                Array call_args;
                for(int i=0; i<aa->indices.size(); i++) {
                    call_args.push_back(evaluate(aa->indices[i], ctx));
                }
                if (ctx.instance) {
                    return ctx.instance->evaluate_expression_full(expr);
                }
                return Variant();
            }
        }
        // Function call fallback omitted for brevity
        return Variant();
    }
    if (expr->type == ExpressionNode::EXPRESSION_CALL) {
        CallExpression* call = (CallExpression*)expr;
        
        // Check if it is an array access (variable with parentheses)
        if (!call->base_object && ctx.variables.has(call->method_name)) {
            Variant v = ctx.variables[call->method_name];
            
            if (v.get_type() == Variant::ARRAY) {
                // Multidimensional array read
                Variant current = v;
                for (int i = 0; i < call->arguments.size(); i++) {
                    if (current.get_type() != Variant::ARRAY) {
                        return Variant();
                    }
                    Array arr = current;
                    Variant idx_var = evaluate(call->arguments[i], ctx);
                    int idx = (int)idx_var;
                    if (idx >= 0 && idx < arr.size()) {
                        current = arr[idx];
                    } else {
                        UtilityFunctions::print("Array subscript out of range");
                        return Variant();
                    }
                }
                return current;
            }
            
            if (v.get_type() == Variant::DICTIONARY) {
                Dictionary d = v;
                if (call->arguments.size() == 1) {
                    Variant key = vg_dictionary_key(evaluate(call->arguments[0], ctx));
                    if (d.has(key)) return d[key];
                }
                return Variant();
            }
        }
        
        // For other EXPRESSION_CALL nodes with base_object, evaluate the base and dispatch
        if (call->base_object) {
            if (call->base_object->type == ExpressionNode::VARIABLE) {
                const String type_name = ((VariableNode *)call->base_object)->name;
                Array static_args;
                for (int i = 0; i < call->arguments.size(); i++) {
                    static_args.push_back(evaluate(call->arguments[i], ctx));
                }
                Variant static_ret;
                if (vg_try_classdb_static_only(type_name, call->method_name, static_args, static_ret)) {
                    return static_ret;
                }
                if (!ctx.variables.has(type_name)) {
                    if (vg_try_classdb_static_method(type_name, call->method_name, static_args, static_ret)) {
                        return static_ret;
                    }
                }
            }
            Variant base = evaluate(call->base_object, ctx);
            // Evaluate arguments
            Array args;
            for (int i = 0; i < call->arguments.size(); i++) {
                args.push_back(evaluate(call->arguments[i], ctx));
            }
            // Dispatch to builtin handler (handles Dictionary.Item, .Count, .Keys, etc.)
            Variant ret;
            if (ctx.instance && VisualGasicBuiltins::call_builtin_for_base_variant(ctx.instance, base, call->method_name, args, ret)) {
                return ret;
            }
            // Fallback: try Godot method call on object (with snake_case conversion)
            if (base.get_type() == Variant::OBJECT) {
                Object* obj = base;
                if (obj) {
                    Variant virt_ret;
                    if (VisualGasicInstance::call_vg_engine_virtual(obj, call->method_name, args, virt_ret)) {
                        return virt_ret;
                    }
                    {
                        Variant vg_static_ret;
                        if (Object::cast_to<VisualGasicScript>(obj) &&
                                VisualGasicInstance::try_call_vg_owner_method(obj, call->method_name, args, vg_static_ret)) {
                            return vg_static_ret;
                        }
                    }
                    if (obj->has_method(call->method_name)) {
                        return obj->callv(call->method_name, args);
                    }
                    String snake = call->method_name.to_snake_case();
                    if (obj->has_method(snake)) {
                        return obj->callv(snake, args);
                    }
                }
            }
            // base_object was set but method could not be dispatched —
            // delegate to the full evaluator which has detailed error reporting
            if (ctx.instance) {
                return ctx.instance->evaluate_expression_full(expr);
            }
            return Variant();
        }

        // For other EXPRESSION_CALL nodes, delegate to the full evaluator
        // which handles builtins (Int, Str, Mid, etc.) and user-defined functions.
        if (ctx.instance) {
            return ctx.instance->evaluate_expression_full(expr);
        }
        return Variant();
    }
    if (expr->type == ExpressionNode::UNARY_OP) {
        UnaryOpNode* u = (UnaryOpNode*)expr;
        if (u->op.nocasecmp_to("AddressOf") == 0) {
            if (ctx.instance) {
                return ctx.instance->evaluate_expression_full(expr);
            }
            return Variant();
        }
        Variant val = evaluate(u->operand, ctx);
        if (u->op.nocasecmp_to("Not") == 0) {
            return !val.booleanize();
        }
        if (u->op == "-") {
            bool valid;
            Variant res;
            Variant::evaluate(Variant::OP_NEGATE, val, Variant(), res, valid);
            return res;
        }
        return Variant();
    }
    if (expr->type == ExpressionNode::BINARY_OP) {
        BinaryOpNode* bin = (BinaryOpNode*)expr;
        if (bin->op.nocasecmp_to("AndAlso") == 0) {
            Variant l = evaluate(bin->left, ctx);
            if (!l.booleanize()) return false;
            return evaluate(bin->right, ctx).booleanize();
        }
        if (bin->op.nocasecmp_to("OrElse") == 0) {
            Variant l = evaluate(bin->left, ctx);
            if (l.booleanize()) return true;
            return evaluate(bin->right, ctx).booleanize();
        }
        // Null coalescing operator ??  —  short-circuit: skip right if left is non-null
        if (bin->op == "??") {
            Variant l = evaluate(bin->left, ctx);
            if (l.get_type() != Variant::NIL) return l;
            return evaluate(bin->right, ctx);
        }
        Variant l = evaluate(bin->left, ctx);
        Variant r = evaluate(bin->right, ctx);
        String op = bin->op;
        Variant result;
        bool valid;
        if (op == "&") {
            return VisualGasicInstance::vb_display_string(l) + VisualGasicInstance::vb_display_string(r);
        }
        if (op == "**") {
            return UtilityFunctions::pow(l, r);
        }
        if (op == "^") {
            return UtilityFunctions::pow(l, r);
        }
        if (op == "//") {
            double val = (double)l / (double)r;
            return floor(val);
        }
        if (op == "\\") {
            // Integer division
            int64_t li = (int64_t)l;
            int64_t ri = (int64_t)r;
            if (ri == 0) return 0; // Avoid division by zero
            return li / ri;
        }
        if (op.nocasecmp_to("Mod") == 0) {
            // Modulo operator
            int64_t li = (int64_t)l;
            int64_t ri = (int64_t)r;
            if (ri == 0) return 0; // Avoid division by zero
            return li % ri;
        }
        if (op.nocasecmp_to("And") == 0) return l.booleanize() && r.booleanize();
        if (op.nocasecmp_to("Or") == 0) return l.booleanize() || r.booleanize();
        if (op.nocasecmp_to("Xor") == 0) return l.booleanize() != r.booleanize();
        if (op.nocasecmp_to("Is") == 0) {
            bool valid;
            Variant res;
            Variant::evaluate(Variant::OP_EQUAL, l, r, res, valid);
            return res;
        }
        if (op.nocasecmp_to("IsNot") == 0) {
            bool valid;
            Variant res;
            Variant::evaluate(Variant::OP_NOT_EQUAL, l, r, res, valid);
            return res;
        }

        Variant::Operator v_op = Variant::OP_ADD;
        if (op == "+") v_op = Variant::OP_ADD;
        else if (op == "-") v_op = Variant::OP_SUBTRACT;
        else if (op == "*") v_op = Variant::OP_MULTIPLY;
        else if (op == "/") v_op = Variant::OP_DIVIDE;
        else if (op == "=") v_op = Variant::OP_EQUAL;
        else if (op == "<") v_op = Variant::OP_LESS;
        else if (op == ">") v_op = Variant::OP_GREATER;
        else if (op == "<=") v_op = Variant::OP_LESS_EQUAL;
        else if (op == ">=") v_op = Variant::OP_GREATER_EQUAL;
        else if (op == "<>") v_op = Variant::OP_NOT_EQUAL;
        else if (op == "!=") v_op = Variant::OP_NOT_EQUAL;
        Variant::evaluate(v_op, l, r, result, valid);
        if (!valid) {
            Variant coerced;
            if (vg_evaluate_vb_numeric(v_op, l, r, coerced)) {
                return coerced;
            }
        }
        return result;
    }
    return Variant();
}

static void vg_expr_note(bool ok, const char *label) {
	UtilityFunctions::print(ok ? String("PASS: ") + label : String("FAIL: ") + label);
}

void vg_expression_evaluator_selftest() {
	Dictionary variables;
	Dictionary open_files;
	Ref<DirAccess> current_dir;
	String dir_pattern;
	bool option_compare_text = false;
	Vector<Variant> with_stack;
	VisualGasicExpressionEvaluator::Context ctx{
		variables, nullptr, open_files, current_dir, dir_pattern,
		option_compare_text, with_stack, nullptr
	};

	VariableNode *halign = new VariableNode();
	halign->name = "HORIZONTAL_ALIGNMENT_CENTER";
	vg_expr_note((int64_t)VisualGasicExpressionEvaluator::evaluate(halign, ctx) == 1, "expr_bare_halign");
	delete halign;

	MemberAccessNode *key = new MemberAccessNode();
	VariableNode *key_base = new VariableNode();
	key_base->name = "Key";
	key->base_object = key_base;
	key->member_name = "KEY_ESCAPE";
	vg_expr_note((int64_t)VisualGasicExpressionEvaluator::evaluate(key, ctx) == 4194305, "expr_key_escape");
	delete key;

	MemberAccessNode *up = new MemberAccessNode();
	VariableNode *up_base = new VariableNode();
	up_base->name = "Vector2";
	up->base_object = up_base;
	up->member_name = "UP";
	Variant up_val = VisualGasicExpressionEvaluator::evaluate(up, ctx);
	vg_expr_note(up_val.get_type() == Variant::VECTOR2 && ((Vector2)up_val).y == -1.0, "expr_vector2_up");
	delete up;

	CallExpression *html = new CallExpression();
	VariableNode *color_base = new VariableNode();
	color_base->name = "Color";
	html->base_object = color_base;
	html->method_name = "html";
	LiteralNode *hex = new LiteralNode();
	hex->value = String("#ff0000");
	html->arguments.push_back(hex);
	Variant red = VisualGasicExpressionEvaluator::evaluate(html, ctx);
	vg_expr_note(red.get_type() == Variant::COLOR && ((Color)red).r > 0.9, "expr_color_html");
	delete html;

	CallExpression *num = new CallExpression();
	VariableNode *str_base = new VariableNode();
	str_base->name = "String";
	num->base_object = str_base;
	num->method_name = "num_int64";
	LiteralNode *forty_two = new LiteralNode();
	forty_two->value = (int64_t)42;
	num->arguments.push_back(forty_two);
	vg_expr_note(String(VisualGasicExpressionEvaluator::evaluate(num, ctx)) == "42", "expr_string_num");
	delete num;

	variables["HORIZONTAL_ALIGNMENT_CENTER"] = (int64_t)7;
	variables["Vector2"] = (int64_t)4;
	VariableNode *shadow_name = new VariableNode();
	shadow_name->name = "HORIZONTAL_ALIGNMENT_CENTER";
	vg_expr_note((int64_t)VisualGasicExpressionEvaluator::evaluate(shadow_name, ctx) == 7, "expr_shadow_bare");
	delete shadow_name;
	MemberAccessNode *shadow_up = new MemberAccessNode();
	VariableNode *shadow_base = new VariableNode();
	shadow_base->name = "Vector2";
	shadow_up->base_object = shadow_base;
	shadow_up->member_name = "UP";
	vg_expr_note(VisualGasicExpressionEvaluator::evaluate(shadow_up, ctx).get_type() != Variant::VECTOR2, "expr_shadow_type");
	delete shadow_up;
}
