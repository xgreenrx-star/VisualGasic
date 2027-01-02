#include "visual_gasic_instance.h"
#include "visual_gasic_godot_ctors.h"
#include "visual_gasic_language.h"
#ifndef VG_WEB_BUILD
#include "visual_gasic_com_interop.h"
#endif
#include "visual_gasic_memory_buffer.h"
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h> // For dynamic library loading on Linux/macOS
#endif

using namespace VisualGasic;

// Class instantiation and management

// --- Inheritance helpers ---

ClassDefinition* VisualGasicInstance::get_class_def(const String& class_name) {
    if (class_registry.has(class_name)) {
        Variant v = class_registry[class_name];
        ERR_FAIL_COND_V_MSG(v.get_type() != Variant::INT, nullptr,
            "VisualGasic: corrupted class registry entry for '" + class_name + "'");
        return (ClassDefinition*)((int64_t)v);
    }
    return nullptr;
}

// Build the inheritance chain: [Derived, Parent, Grandparent, ...]
void VisualGasicInstance::collect_class_hierarchy(ClassDefinition* cls, Vector<ClassDefinition*>& chain) {
    ClassDefinition* cur = cls;
    int guard = 0;
    while (cur && guard < 20) { // Limit depth to avoid infinite loops
        chain.push_back(cur);
        if (!cur->base_class.is_empty()) {
            cur = get_class_def(cur->base_class);
        } else {
            cur = nullptr;
        }
        guard++;
    }
}

// Walk inheritance chain (derived first) to find a method
SubDefinition* VisualGasicInstance::find_method_in_hierarchy(ClassDefinition* cls, const String& method_name, int p_arg_count) {
    Vector<ClassDefinition*> chain;
    collect_class_hierarchy(cls, chain);

    // If p_arg_count >= 0, do arity-aware overload resolution (same algorithm as call_internal)
    if (p_arg_count >= 0) {
        SubDefinition* best = nullptr;
        for (int c = 0; c < chain.size(); c++) {
            for (int i = 0; i < chain[c]->methods.size(); i++) {
                SubDefinition* m = chain[c]->methods[i];
                if (m->name.nocasecmp_to(method_name) != 0) continue;

                // Count required / total / has_paramarray
                int required = 0, total = m->parameters.size();
                bool has_pa = false;
                for (int p = 0; p < total; p++) {
                    if (m->parameters[p].is_param_array) { has_pa = true; break; }
                    if (!m->parameters[p].is_optional) required++;
                }
                if (has_pa) {
                    if (p_arg_count >= required) return m; // ParamArray accepts any extra
                }
                if (p_arg_count >= required && p_arg_count <= total) {
                    if (p_arg_count == total) return m; // exact match — best possible
                    if (!best) best = m;
                }
            }
        }
        if (best) return best;
    }

    // Fallback: first name match (backward compat / -1 sentinel)
    for (int c = 0; c < chain.size(); c++) {
        for (int i = 0; i < chain[c]->methods.size(); i++) {
            if (chain[c]->methods[i]->name.nocasecmp_to(method_name) == 0) {
                return chain[c]->methods[i];
            }
        }
    }
    return nullptr;
}

// Walk inheritance chain to find a property accessor
PropertyDefinition* VisualGasicInstance::find_property_in_hierarchy(ClassDefinition* cls, const String& prop_name, PropertyDefinition::PropertyType ptype) {
    Vector<ClassDefinition*> chain;
    collect_class_hierarchy(cls, chain);
    for (int c = 0; c < chain.size(); c++) {
        for (int i = 0; i < chain[c]->properties.size(); i++) {
            PropertyDefinition* p = chain[c]->properties[i];
            if (p && p->name.nocasecmp_to(prop_name) == 0 && p->property_type == ptype) {
                return p;
            }
        }
    }
    return nullptr;
}

// Build a (possibly multi-dimensional) fixed-size array with typed default values,
// matching the ArrayBuilder used for local "Dim arr(N) As Type" statements
// (see visual_gasic_instance_execute.inc, STMT_DIM) — kept in sync with that logic.
static Array build_fixed_size_array(const Vector<int>& dims, int depth, const String& type_name, const Dictionary& prototypes) {
    Array a;
    int size = dims[depth];
    a.resize(size);
    if (depth < dims.size() - 1) {
        for (int i = 0; i < size; i++) {
            a[i] = build_fixed_size_array(dims, depth + 1, type_name, prototypes);
        }
    } else {
        if (!type_name.is_empty() && prototypes.has(type_name)) {
            for (int i = 0; i < size; i++) {
                a[i] = ((Dictionary)prototypes[type_name]).duplicate(true);
            }
        } else if (!type_name.is_empty()) {
            String tn = type_name.to_lower();
            Variant def_val;
            if (tn == "integer" || tn == "long" || tn == "longlong" || tn == "int") def_val = (int64_t)0;
            else if (tn == "single" || tn == "double" || tn == "float") def_val = 0.0;
            else if (tn == "string") def_val = String("");
            else if (tn == "boolean" || tn == "bool") def_val = false;
            if (def_val.get_type() != Variant::NIL) {
                for (int i = 0; i < size; i++) {
                    a[i] = def_val;
                }
            }
        }
    }
    return a;
}

// Initialize members from entire hierarchy (base first, then derived overrides)
void VisualGasicInstance::init_members_from_hierarchy(ClassDefinition* cls, Dictionary& obj_data) {
    Vector<ClassDefinition*> chain;
    collect_class_hierarchy(cls, chain);
    // Walk bottom-up (base class first) so all members get created
    for (int c = chain.size() - 1; c >= 0; c--) {
        ClassDefinition* cur = chain[c];
        for (int i = 0; i < cur->members.size(); i++) {
            VariableDefinition* member = cur->members[i];
            if (member->array_sizes.size() > 0) {
                // Fixed-size array member (e.g. "Public KeyCol(7) As Integer") — build a
                // properly-sized Array instead of falling through to the scalar defaults
                // below, otherwise indexed access on it fails with "Expected Array for
                // index access" at runtime.
                Vector<int> dims;
                for (int d = 0; d < member->array_sizes.size(); d++) {
                    dims.push_back(member->array_sizes[d] + 1); // 0..N inclusive
                }
                obj_data[member->name] = build_fixed_size_array(dims, 0, member->type, struct_prototypes);
            } else if (member->default_value) {
                obj_data[member->name] = evaluate_expression(member->default_value);
            } else {
                if (member->type.nocasecmp_to("Integer") == 0 || member->type.nocasecmp_to("Long") == 0) {
                    obj_data[member->name] = 0;
                } else if (member->type.nocasecmp_to("String") == 0) {
                    obj_data[member->name] = "";
                } else if (member->type.nocasecmp_to("Boolean") == 0) {
                    obj_data[member->name] = false;
                } else {
                    obj_data[member->name] = Variant();
                }
            }
        }
    }
}

Variant VisualGasicInstance::instantiate_class(const String& class_name, const Array& args) {
    if (!class_registry.has(class_name)) {
        UtilityFunctions::print("Error: Class '", class_name, "' not defined");
        return Variant();
    }
    
    ClassDefinition* cls = get_class_def(class_name);
    ERR_FAIL_NULL_V_MSG(cls, Variant(), "VisualGasic: failed to retrieve class definition for '" + class_name + "'");
    
    // Create new object instance
    int obj_id = next_object_id++;
    Dictionary obj_data;
    obj_data["__class__"] = class_name;
    obj_data["__id__"] = obj_id;
    
    // Initialize member variables from entire hierarchy (base → derived)
    init_members_from_hierarchy(cls, obj_data);
    
    object_instances[obj_id] = obj_data;
    
    // Call Class_Initialize chain: base first, derived last
    Vector<ClassDefinition*> chain;
    collect_class_hierarchy(cls, chain);
    for (int c = chain.size() - 1; c >= 0; c--) {
        if (chain[c]->class_initialize) {
            // Only pass args to the most-derived Class_Initialize
            Array init_args = (c == 0) ? args : Array();
            Variant ret;
            execute_class_method(chain[c], chain[c]->class_initialize, obj_id, init_args, ret);
        }
    }
    
    // Return object ID wrapped in Variant
    return obj_id;
}

bool VisualGasicInstance::try_variant_subscript_get(const Variant &base, const Variant &key, Variant &r_out) const {
    if (base.get_type() == Variant::ARRAY) {
        Array arr = base;
        int idx = (int)(int64_t)key;
        if (idx < 0 || idx >= arr.size()) {
            return false;
        }
        r_out = arr[idx];
        return true;
    }
    if (base.get_type() >= Variant::PACKED_BYTE_ARRAY && base.get_type() <= Variant::PACKED_VECTOR4_ARRAY) {
        // Every packed array type (the bytecode VM indexes them the same way).
        bool valid = false;
        bool oob = false;
        Variant got = base.get_indexed((int64_t)key, valid, oob);
        if (!valid || oob) {
            return false;
        }
        r_out = got;
        return true;
    }
    if (base.get_type() == Variant::DICTIONARY) {
        r_out = ((Dictionary)base).get(vg_dictionary_key(key), Variant());
        return true;
    }
    if (base.get_type() == Variant::INT) {
        int obj_id = (int)base;
        if (object_instances.has(obj_id)) {
            Dictionary obj_data = object_instances[obj_id];
            r_out = obj_data.get(key, Variant());
            return true;
        }
        return false;
    }
    if (base.get_type() == Variant::OBJECT) {
        Object *obj = base;
        if (!obj) {
            r_out = Variant();
            return true;
        }
        if (VGMemoryBuffer *mb = Object::cast_to<VGMemoryBuffer>(obj)) {
            r_out = Variant((int64_t)mb->peek_byte((int64_t)(int64_t)key));
            return true;
        }
#ifndef VG_WEB_BUILD
        if (VGScriptingDict *sd = Object::cast_to<VGScriptingDict>(obj)) {
            r_out = sd->get_item(String(key));
            return true;
        }
#endif
        String key_str = String(key);
        Variant got = obj->get(key_str);
        if (got.get_type() != Variant::NIL) {
            r_out = got;
            return true;
        }
        String snake = key_str.to_snake_case();
        if (snake != key_str) {
            got = obj->get(snake);
            if (got.get_type() != Variant::NIL) {
                r_out = got;
                return true;
            }
        }
        if (obj->has_method("get_item")) {
            r_out = obj->call("get_item", key);
            return true;
        }
        if (obj->has_method("Item")) {
            r_out = obj->call("Item", key);
            return true;
        }
        return false;
    }
    return false;
}

bool VisualGasicInstance::try_property_index_get(const Variant &base, const String &prop, const Variant &key, Variant &r_out) {
    Variant container;
    bool got = false;
    if (base.get_type() == Variant::OBJECT) {
        Object *obj = base;
        if (!obj) {
            return false;
        }
        container = obj->get(prop);
        if (container.get_type() == Variant::NIL) {
            String snake = prop.to_snake_case();
            if (snake != prop) {
                container = obj->get(snake);
            }
        }
        got = container.get_type() != Variant::NIL;
    } else if (base.get_type() == Variant::INT) {
        got = get_object_member((int)base, prop, container);
        if (!got) {
            String snake = prop.to_snake_case();
            if (snake != prop) {
                got = get_object_member((int)base, snake, container);
            }
        }
    }
    if (!got) {
        return false;
    }
    return try_variant_subscript_get(container, key, r_out);
}

bool VisualGasicInstance::try_variant_subscript_set(Variant &base, const Variant &key, const Variant &value, Variant &r_updated) {
    if (base.get_type() == Variant::DICTIONARY) {
        Dictionary dict = base;
        dict[vg_dictionary_key(key)] = value;
        r_updated = dict;
        return true;
    }
    if (base.get_type() == Variant::INT) {
        int obj_id = (int)base;
        if (object_instances.has(obj_id)) {
            Dictionary obj_data = object_instances[obj_id];
            obj_data[key] = value;
            object_instances[obj_id] = obj_data;
            r_updated = (int64_t)obj_id;
            return true;
        }
        return false;
    }
    if (base.get_type() == Variant::OBJECT) {
        Object *obj = base;
        if (!obj) {
            return false;
        }
        if (VGMemoryBuffer *mb = Object::cast_to<VGMemoryBuffer>(obj)) {
            mb->poke_byte((int64_t)(int64_t)key, (int)(int64_t)value);
            r_updated = base;
            return true;
        }
#ifndef VG_WEB_BUILD
        if (VGScriptingDict *sd = Object::cast_to<VGScriptingDict>(obj)) {
            sd->set_item(String(key), value);
            r_updated = base;
            return true;
        }
#endif
        String key_str = String(key);
        if (obj->has_method("set_item")) {
            obj->call("set_item", key, value);
            r_updated = base;
            return true;
        }
        obj->set(key_str, value);
        r_updated = base;
        return true;
    }
    return false;
}

bool VisualGasicInstance::get_object_member(int obj_id, const String& member_name, Variant &r_ret) {
    if (!object_instances.has(obj_id)) {
        return false;
    }
    
    Dictionary obj_data = object_instances[obj_id];
    
    // Direct member lookup (covers own + inherited members since init_members_from_hierarchy merges them)
    if (obj_data.has(member_name)) {
        r_ret = obj_data[member_name];
        return true;
    }
    
    // Check for class-scoped Property Get (with inheritance)
    String class_name = obj_data.get("__class__", "");
    ClassDefinition* cls = get_class_def(class_name);
    if (cls) {
        PropertyDefinition* prop = find_property_in_hierarchy(cls, member_name, PropertyDefinition::PROP_GET);
        if (prop) {
            // Execute property getter in object context
            Dictionary saved_vars = variables.duplicate();
            
            // Load object members into scope
            Array keys = obj_data.keys();
            for (int i = 0; i < keys.size(); i++) {
                String key = keys[i];
                if (!key.begins_with("__")) {
                    variables[key] = obj_data[key];
                }
            }
            
            variables[member_name] = Variant();

            // Execute property body
            for (int i = 0; i < prop->body.size(); i++) {
                execute_statement(prop->body[i]);
                if (error_state.mode == ErrorState::EXIT_SUB) {
                    error_state.mode = ErrorState::NONE;
                    break;
                }
            }
            debug_hit_procedure_end(prop->end_line);
            
            // Get return value
            if (variables.has(member_name)) {
                r_ret = variables[member_name];
            }
            
            // Write back modified members
            if (cls) {
                Vector<ClassDefinition*> chain;
                collect_class_hierarchy(cls, chain);
                for (int c = 0; c < chain.size(); c++) {
                    for (int m = 0; m < chain[c]->members.size(); m++) {
                        String mname = chain[c]->members[m]->name;
                        if (variables.has(mname)) {
                            obj_data[mname] = variables[mname];
                        }
                    }
                }
                object_instances[obj_id] = obj_data;
            }

            Vector<String> shadowed;
            shadowed.push_back(member_name);
            if (cls) {
                Vector<ClassDefinition*> scope_chain;
                collect_class_hierarchy(cls, scope_chain);
                for (int c = 0; c < scope_chain.size(); c++) {
                    for (VariableDefinition *member : scope_chain[c]->members) shadowed.push_back(member->name);
                }
            }
            restore_caller_scope(saved_vars, shadowed, prop->body);
            return true;
        }
    }
    
    // Fallback: module-level property
    PropertyDefinition::PropertyType prop_type;
    if (is_property_accessor(member_name, prop_type)) {
        if (prop_type == PropertyDefinition::PROP_GET) {
            r_ret = call_property_get(member_name, Array());
            return true;
        }
    }
    
    return false;
}

void VisualGasicInstance::set_object_member(int obj_id, const String& member_name, const Variant& value) {
    if (!object_instances.has(obj_id)) {
        UtilityFunctions::print("Error: Invalid object ID ", obj_id);
        return;
    }
    
    Dictionary obj_data = object_instances[obj_id];
    
    // Check for class-scoped Property Let/Set (with inheritance)
    String class_name = obj_data.get("__class__", "");
    ClassDefinition* cls = get_class_def(class_name);
    if (cls) {
        PropertyDefinition* prop = find_property_in_hierarchy(cls, member_name, PropertyDefinition::PROP_LET);
        if (!prop) {
            prop = find_property_in_hierarchy(cls, member_name, PropertyDefinition::PROP_SET);
        }
        if (prop) {
            // Execute property setter in object context
            Dictionary saved_vars = variables.duplicate();
            
            // Load object members into scope
            Array keys = obj_data.keys();
            for (int i = 0; i < keys.size(); i++) {
                String key = keys[i];
                if (!key.begins_with("__")) {
                    variables[key] = obj_data[key];
                }
            }
            
            // Set the value parameter (last parameter in Property Let/Set)
            if (prop->parameters.size() > 0) {
                variables[prop->parameters[prop->parameters.size() - 1].name] = value;
            }
            
            // Execute property body
            for (int i = 0; i < prop->body.size(); i++) {
                execute_statement(prop->body[i]);
                if (error_state.mode == ErrorState::EXIT_SUB) {
                    error_state.mode = ErrorState::NONE;
                    break;
                }
            }
            debug_hit_procedure_end(prop->end_line);
            
            // Write back modified members from hierarchy
            Vector<ClassDefinition*> chain;
            collect_class_hierarchy(cls, chain);
            for (int c = 0; c < chain.size(); c++) {
                for (int m = 0; m < chain[c]->members.size(); m++) {
                    String mname = chain[c]->members[m]->name;
                    if (variables.has(mname)) {
                        obj_data[mname] = variables[mname];
                    }
                }
            }
            object_instances[obj_id] = obj_data;

            Vector<String> shadowed;
            for (const Parameter &parameter : prop->parameters) shadowed.push_back(parameter.name);
            for (int c = 0; c < chain.size(); c++) {
                for (VariableDefinition *member : chain[c]->members) shadowed.push_back(member->name);
            }
            restore_caller_scope(saved_vars, shadowed, prop->body);
            return;
        }
    }
    
    // Fallback: module-level property
    PropertyDefinition::PropertyType prop_type;
    if (is_property_accessor(member_name, prop_type)) {
        if (prop_type == PropertyDefinition::PROP_LET || prop_type == PropertyDefinition::PROP_SET) {
            call_property_let(member_name, Array(), value);
            return;
        }
    }
    
    // Direct member assignment
    obj_data[member_name] = value;
    object_instances[obj_id] = obj_data;
}

Variant VisualGasicInstance::call_object_method(int obj_id, const String& method_name, const Array& args) {
    if (!object_instances.has(obj_id)) {
        UtilityFunctions::print("Error: Invalid object ID ", obj_id);
        return Variant();
    }
    
    Dictionary obj_data = object_instances[obj_id];
    String class_name = obj_data["__class__"];
    
    if (!class_registry.has(class_name)) {
        return Variant();
    }
    
    ClassDefinition* cls = get_class_def(class_name);
    ERR_FAIL_NULL_V_MSG(cls, Variant(), "VisualGasic: class '" + class_name + "' not found in registry");
    
    // Find method in class hierarchy (derived-first for polymorphism, arity-aware)
    SubDefinition* method = find_method_in_hierarchy(cls, method_name, args.size());
    if (method) {
        Variant ret;
        execute_class_method(cls, method, obj_id, args, ret);
        return ret;
    }
    
    UtilityFunctions::print("Error: Method '", method_name, "' not found in class '", class_name, "' hierarchy");
    return Variant();
}

// End of a Using block: Dispose if defined, else Close; scene nodes are freed.
void VisualGasicInstance::dispose_resource(const Variant &p_resource) {
    if (p_resource.get_type() == Variant::INT) {
        const int obj_id = (int)p_resource;
        if (!object_instances.has(obj_id)) return;
        Dictionary obj_data = object_instances[obj_id];
        ClassDefinition *cls = get_class_def(obj_data["__class__"]);
        if (!cls) return;
        for (const char *name : { "Dispose", "Close" }) {
            if (find_method_in_hierarchy(cls, name, 0)) {
                call_object_method(obj_id, name, Array());
                return;
            }
        }
        return;
    }
    if (p_resource.get_type() != Variant::OBJECT) return;
    Object *obj = p_resource.get_validated_object();
    if (!obj) return;
    for (const char *name : { "Dispose", "dispose", "close" }) {
        if (obj->has_method(name)) {
            obj->call(name);
            return;
        }
    }
    if (Node *node = Object::cast_to<Node>(obj)) {
        node->queue_free();
    }
}

static bool vg_verbose_init_logs_class() {
	static int cached = -1;
	if (cached < 0) {
		cached = OS::get_singleton()->has_environment("VG_VERBOSE_INIT") ? 1 : 0;
	}
	return cached == 1;
}

void VisualGasicInstance::register_class(ClassDefinition* cls) {
    if (cls && !cls->name.is_empty()) {
        class_registry[cls->name] = (int64_t)cls; // Store pointer as int64
        if (vg_verbose_init_logs_class()) {
            UtilityFunctions::print("Registered class: ", cls->name);
        }
    }
}

void VisualGasicInstance::execute_class_method(ClassDefinition* cls, SubDefinition* method, int obj_id, const Array& args, Variant& r_ret) {
    // Save current object context
    Dictionary saved_vars = variables.duplicate();

    // Detect a NESTED call to another method on the SAME object instance
    // (e.g. Step() calling ExecuteARM() on itself), computed here (before
    // current_object_id is overwritten below) so it can also gate the
    // object-member load immediately below.
    bool nested_same_object = (current_object_id == obj_id);

    // Load object members into variable scope. Skipped for a nested call
    // on the SAME object: 'variables' is a flat dictionary shared for both
    // local variables and the object's Public fields, and the caller's
    // live 'variables' already reflects the most up-to-date field values
    // (including writes the caller made that haven't been persisted to
    // object_instances yet, since the caller hasn't returned). Reloading
    // from object_instances here would clobber those not-yet-persisted
    // writes with stale data -- e.g. Step() writes PipeFlush = False, then
    // calls ExecuteARM() on itself; without this guard, ExecuteARM()'s
    // entry would overwrite PipeFlush back to whatever stale value was
    // last persisted (from a previous call), silently undoing Step()'s
    // reset before ExecuteARM() even runs.
    if (!nested_same_object && object_instances.has(obj_id)) {
        Dictionary obj_data = object_instances[obj_id];
        Array keys = obj_data.keys();
        for (int i = 0; i < keys.size(); i++) {
            String key = keys[i];
            if (!key.begins_with("__")) { // Skip internal fields
                variables[key] = obj_data[key];
            }
        }
    }
    
    // Set up method parameters
    for (int i = 0; i < method->parameters.size() && i < args.size(); i++) {
        variables[method->parameters[i].name] = args[i];
    }
    if (method->type == SubDefinition::TYPE_FUNCTION) {
        variables[method->name] = Variant();
    }

    ClassDefinition *saved_method_class = current_method_class;
    current_method_class = cls;
    Vector<ClassDefinition*> owner_chain;
    collect_class_hierarchy(cls, owner_chain);
    for (int c = 0; c < owner_chain.size(); c++) {
        if (owner_chain[c]->methods.has(method)) {
            current_method_class = owner_chain[c];
            break;
        }
    }
    
    // Execute method body
    SubDefinition* saved_sub = current_sub;
    current_sub = method;
    int saved_object_id = current_object_id;
    // (nested_same_object was already computed above, before current_object_id
    // was overwritten, so it could also gate the entry-side field load.)
    current_object_id = obj_id;
    
    // Push call stack frame for debugger
    String file_path = script.is_valid() ? script->get_path() : "";
    String full_method_name = cls->name + "." + method->name;
    int start_line = method->statements.size() > 0 ? method->statements[0]->line : 0;
    VisualGasicLanguage::push_stack_frame(file_path, full_method_name, start_line, this);
    
    // Save/restore jump_target around this method's own execute loop — it's
    // a shared VisualGasicInstance member, so a nested call (e.g. this method
    // calling a sibling/cross-object method) must not clobber the caller's
    // in-progress GoTo/GoSub state.
    int prev_jump = jump_target;
    int prev_stmt_index = ast_stmt_index;
    int prev_resume_land = resume_land;
    struct VgGotoCallGuard {
        VisualGasicInstance *self;
        bool active;
        int serial;
        int suppress;
        Statement *label;
        Vector<TryStatement *> frames;
        Vector<int> phases;
        VgGotoCallGuard(VisualGasicInstance *s) : self(s) {
            active = s->goto_active;
            serial = s->goto_serial;
            suppress = s->goto_suppress_serial;
            label = s->goto_label_stmt;
            frames = s->ast_try_frames;
            phases = s->ast_try_phases;
            s->goto_active = false;
            s->goto_serial = 0;
            s->goto_suppress_serial = -1;
            s->goto_label_stmt = nullptr;
            s->ast_try_frames.clear();
            s->ast_try_phases.clear();
        }
        ~VgGotoCallGuard() {
            self->goto_active = active;
            self->goto_serial = serial;
            self->goto_suppress_serial = suppress;
            self->goto_label_stmt = label;
            self->ast_try_frames = frames;
            self->ast_try_phases = phases;
        }
    } _vg_goto_guard(this);

    for (int i = 0; i < method->statements.size(); i++) {
        jump_target = -1;
        if (!vg_goto_adjust(method->statements, i)) break;
        ast_stmt_index = i;
        execute_statement(method->statements[i]);
        if (vg_goto_pending()) {
            if (!vg_goto_adjust(method->statements, i)) break;
            i--;
        }
        
        // Check for early exit
        if (error_state.mode == ErrorState::EXIT_SUB) {
            error_state.has_error = false;
            error_state.mode = ErrorState::NONE;
            break;
        }
        // On Error Resume Next: clear the error and move on to the next
        // statement — mirrors call_internal()'s loop. Without this,
        // has_error stayed stuck at true after a handled error (RESUME_NEXT
        // never clears it elsewhere), so a later `On Error GoTo 0` (which
        // only resets mode, not has_error) made the stale flag look like a
        // fresh unhandled error and silently aborted the rest of the method.
        if (error_state.has_error && error_state.mode == ErrorState::RESUME_NEXT) {
            error_state.has_error = false;
            if (jump_target != -1) {
                i = jump_target;
            }
            continue;
        }
        // Stop executing further statements on a genuine unhandled error
        // (mode == NONE means no On Error handler caught it) — mirrors
        // call_internal()'s loop. Without this, a real runtime error partway
        // through a class method would silently continue running the rest
        // of the method's statements.
        if (error_state.has_error && error_state.mode == ErrorState::GOTO_LABEL) {
            error_state.has_error = false;
            if (method->label_map.has(error_state.label)) {
                error_state.resume_stmt = i;
                int idx = (int)method->label_map[error_state.label];
                i = idx - 1;
                continue;
            }
        }
        if (error_state.has_error && error_state.mode == ErrorState::NONE) {
            break;
        }

        // GoTo/GoSub support — WAS COMPLETELY MISSING for class methods.
        // STMT_GOTO/STMT_GOSUB/STMT_ON_GOTO/etc. set jump_target (an index
        // into this method's statement list) but nothing ever applied it
        // here, so GoTo silently did nothing inside a Class method (fell
        // through to the next statement in sequence instead of jumping).
        // Mirrors the same pattern already used for module-level Subs in
        // call_internal() (visual_gasic_instance_call.inc).
        if (resume_land >= 0) {
            i = resume_land - 1;
            resume_land = -1;
        } else if (jump_target != -1) {
            i = jump_target;
        }
    }

    jump_target = prev_jump;
    ast_stmt_index = prev_stmt_index;
    resume_land = prev_resume_land;
    
    // Get return value for functions
    if (method->type == SubDefinition::TYPE_FUNCTION) {
        if (variables.has(method->name)) {
            r_ret = variables[method->name];
        }
    }
    
    // Pop call stack frame for debugger
    VisualGasicLanguage::pop_stack_frame();
    
    current_sub = saved_sub;
    current_object_id = saved_object_id;
    current_method_class = saved_method_class;
    
    // Save modified members back to object (entire inheritance hierarchy)
    if (object_instances.has(obj_id)) {
        Dictionary obj_data = object_instances[obj_id];
        String class_name = obj_data["__class__"];
        
        if (class_registry.has(class_name)) {
            ClassDefinition* cls_def = get_class_def(class_name);
            ERR_FAIL_NULL(cls_def);
            
            Vector<ClassDefinition*> chain;
            collect_class_hierarchy(cls_def, chain);
            for (int c = 0; c < chain.size(); c++) {
                for (int i = 0; i < chain[c]->members.size(); i++) {
                    String member_name = chain[c]->members[i]->name;
                    if (variables.has(member_name)) {
                        obj_data[member_name] = variables[member_name];
                    }
                }
            }
            
            object_instances[obj_id] = obj_data;
        }
    }
    
    // Restore variable scope
    Vector<String> shadowed;
    for (const Parameter &parameter : method->parameters) shadowed.push_back(parameter.name);
    shadowed.push_back(method->name);
    Vector<ClassDefinition*> scope_chain;
    collect_class_hierarchy(cls, scope_chain);
    for (int c = 0; c < scope_chain.size(); c++) {
        for (VariableDefinition *member : scope_chain[c]->members) shadowed.push_back(member->name);
    }
    restore_caller_scope(saved_vars, shadowed, method->statements);

    // Re-sync the object's just-persisted field values into the restored
    // scope if this was a nested same-object call (see comment above).
    // Without this, the outer method's subsequent bare-identifier reads of
    // a Public field the nested call just wrote (e.g. checking a flag set
    // by a helper method right before it returns) would see the stale
    // pre-call value instead.
    if (nested_same_object && object_instances.has(obj_id)) {
        Dictionary obj_data_after = object_instances[obj_id];
        Array keys_after = obj_data_after.keys();
        for (int i = 0; i < keys_after.size(); i++) {
            String key = keys_after[i];
            if (!key.begins_with("__")) {
                variables[key] = obj_data_after[key];
            }
        }
    }
}

const PropertyDefinition *VisualGasicInstance::find_module_property(const String &name, PropertyDefinition::PropertyType type) const {
    if (!script.is_valid() || !script->ast_root) return nullptr;
    for (const PropertyDefinition *prop : script->ast_root->properties) {
        if (prop && prop->property_type == type && prop->name.nocasecmp_to(name) == 0) {
            return prop;
        }
    }
    return nullptr;
}

// Procedures run against one flat scope that also holds module variables, so
// their module-level writes must survive the caller's scope being restored.
void VisualGasicInstance::restore_caller_scope(Dictionary &saved, Vector<String> shadowed, const Vector<Statement *> &body) {
    vg_collect_declared_names(body, shadowed);
    if (script.is_valid() && script->ast_root) {
        for (const VariableDefinition *variable : script->ast_root->variables) {
            if (!variable) continue;
            bool hidden = false;
            for (const String &name : shadowed) {
                if (name.nocasecmp_to(variable->name) == 0) {
                    hidden = true;
                    break;
                }
            }
            if (!hidden && variables.has(variable->name)) {
                saved[variable->name] = variables[variable->name];
            }
        }
    }
    variables = saved;
}

void VisualGasicInstance::wire_with_events(const String &name, const Variant &old_value, const Variant &new_value) {
    if (!owner || !script.is_valid() || !script->ast_root) return;
    Object *old_object = old_value.get_type() == Variant::OBJECT ? old_value.get_validated_object() : nullptr;
    Object *new_object = new_value.get_type() == Variant::OBJECT ? new_value.get_validated_object() : nullptr;
    const String prefix = name + String("_");
    for (const SubDefinition *handler : script->ast_root->subs) {
        if (!handler->name.to_lower().begins_with(prefix.to_lower())) continue;
        const String signal_name = handler->name.substr(prefix.length());
        const Callable callable(owner, handler->name);
        if (old_object && old_object != new_object && old_object->has_signal(signal_name) && old_object->is_connected(signal_name, callable)) {
            old_object->disconnect(signal_name, callable);
        }
        if (new_object && new_object->has_signal(signal_name) && !new_object->is_connected(signal_name, callable)) {
            new_object->connect(signal_name, callable);
        }
    }
}

// RaiseEvent inside a class method calls <var>_<Event> for every WithEvents
// variable holding that instance.
bool VisualGasicInstance::raise_class_event(const String &event_name, const Array &args) {
    if (current_object_id < 0 || !current_method_class || !object_instances.has(current_object_id)) return false;
    Dictionary obj_data = object_instances[current_object_id];
    Vector<ClassDefinition*> chain;
    collect_class_hierarchy(get_class_def(obj_data.get("__class__", String())), chain);
    bool declared = false;
    for (int c = 0; c < chain.size() && !declared; c++) {
        for (const EventDefinition *event : chain[c]->events) {
            if (event->name.nocasecmp_to(event_name) == 0) {
                declared = true;
                break;
            }
        }
    }
    if (!declared) return false;

    const int source_id = current_object_id;
    const Array names = with_events_vars.keys();
    for (int i = 0; i < names.size(); i++) {
        const String variable = names[i];
        if (!variables.has(variable)) continue;
        const Variant held = variables[variable];
        if (held.get_type() != Variant::INT || (int)held != source_id) continue;
        const String handler_name = variable + String("_") + event_name;
        for (const SubDefinition *handler : script->ast_root->subs) {
            if (handler->name.nocasecmp_to(handler_name) != 0) continue;
            const int saved_id = current_object_id;
            ClassDefinition *saved_class = current_method_class;
            current_object_id = -1;
            current_method_class = nullptr;
            bool found = false;
            call_internal(handler->name, args, found);
            current_object_id = saved_id;
            current_method_class = saved_class;
            break;
        }
    }
    return true;
}

bool VisualGasicInstance::try_call_base_method(const ExpressionNode *base, const String &method_name, const Array &args, Variant &r_ret) {
    if (!base || current_object_id < 0 || !current_method_class) return false;
    if (base->type != ExpressionNode::SUPER) {
        if (base->type != ExpressionNode::VARIABLE) return false;
        const String name = static_cast<const VariableNode *>(base)->name;
        if (name.nocasecmp_to("MyBase") != 0 && name.nocasecmp_to("Super") != 0) return false;
    }
    ClassDefinition *parent = current_method_class->base_class.is_empty() ? nullptr : get_class_def(current_method_class->base_class);
    SubDefinition *method = parent ? find_method_in_hierarchy(parent, method_name, args.size()) : nullptr;
    r_ret = Variant();
    if (!method) {
        raise_error("MyBase: base class has no method '" + method_name + "'");
        return true;
    }
    execute_class_method(parent, method, current_object_id, args, r_ret);
    return true;
}

// Property accessors
bool VisualGasicInstance::is_property_accessor(const String& prop_name, PropertyDefinition::PropertyType& type) {
    ModuleNode* root = script->ast_root;
    if (!root) return false;
    
    // Check module-level properties
    for (int i = 0; i < root->properties.size(); i++) {
        PropertyDefinition* prop = root->properties[i];
        if (prop && prop->name.nocasecmp_to(prop_name) == 0) {
            type = prop->property_type;
            return true;
        }
    }
    
    // Also check class definitions if we're in a class context
    // (For now, module-level only)
    
    return false;
}

Variant VisualGasicInstance::call_property_get(const String& prop_name, const Array& args) {
    ModuleNode* root = script->ast_root;
    if (!root) return Variant();
    
    // Find the Property Get definition
    PropertyDefinition* prop_def = nullptr;
    for (int i = 0; i < root->properties.size(); i++) {
        PropertyDefinition* prop = root->properties[i];
        if (prop && prop->name.nocasecmp_to(prop_name) == 0 && 
            prop->property_type == PropertyDefinition::PROP_GET) {
            prop_def = prop;
            break;
        }
    }
    
    if (!prop_def) {
        UtilityFunctions::print("Property Get '", prop_name, "' not found");
        return Variant();
    }
    
    // Save current variable state
    Dictionary saved_vars = variables.duplicate();
    
    // Set up property parameters (for indexed properties)
    for (int i = 0; i < prop_def->parameters.size() && i < args.size(); i++) {
        variables[prop_def->parameters[i].name] = args[i];
    }
    
    variables[prop_def->name] = Variant();

    // Execute property body
    for (int i = 0; i < prop_def->body.size(); i++) {
        execute_statement(prop_def->body[i]);
        
        if (error_state.mode == ErrorState::EXIT_SUB) {
            error_state.mode = ErrorState::NONE;
            break;
        }
    }
    
    // Get return value (property name is the return variable in VB)
    Variant result;
    if (variables.has(prop_def->name)) {
        result = variables[prop_def->name];
    }
    
    Vector<String> shadowed;
    for (const Parameter &parameter : prop_def->parameters) shadowed.push_back(parameter.name);
    shadowed.push_back(prop_def->name);
    restore_caller_scope(saved_vars, shadowed, prop_def->body);
    
    return result;
}

void VisualGasicInstance::call_property_let(const String& prop_name, const Array& args, const Variant& value) {
    ModuleNode* root = script->ast_root;
    if (!root) return;
    
    // Find the Property Let definition
    PropertyDefinition* prop_def = nullptr;
    for (int i = 0; i < root->properties.size(); i++) {
        PropertyDefinition* prop = root->properties[i];
        if (prop && prop->name.nocasecmp_to(prop_name) == 0 && 
            prop->property_type == PropertyDefinition::PROP_LET) {
            prop_def = prop;
            break;
        }
    }
    
    if (!prop_def) {
        UtilityFunctions::print("Property Let '", prop_name, "' not found");
        return;
    }
    
    // Save current variable state
    Dictionary saved_vars = variables.duplicate();
    
    // Set up property parameters
    // First parameters are index parameters, last parameter is the value
    for (int i = 0; i < prop_def->parameters.size() - 1 && i < args.size(); i++) {
        variables[prop_def->parameters[i].name] = args[i];
    }
    
    // Set the value parameter (last parameter in Property Let)
    if (prop_def->parameters.size() > 0) {
        variables[prop_def->parameters[prop_def->parameters.size() - 1].name] = value;
    }
    
    // Execute property body
    for (int i = 0; i < prop_def->body.size(); i++) {
        execute_statement(prop_def->body[i]);
        
        if (error_state.mode == ErrorState::EXIT_SUB) {
            error_state.mode = ErrorState::NONE;
            break;
        }
    }
    
    Vector<String> shadowed;
    for (const Parameter &parameter : prop_def->parameters) shadowed.push_back(parameter.name);
    restore_caller_scope(saved_vars, shadowed, prop_def->body);
}

void VisualGasicInstance::call_property_set(const String& prop_name, const Array& args, const Variant& value) {
    ModuleNode* root = script->ast_root;
    if (!root) return;
    
    // Find the Property Set definition (for object assignment)
    PropertyDefinition* prop_def = nullptr;
    for (int i = 0; i < root->properties.size(); i++) {
        PropertyDefinition* prop = root->properties[i];
        if (prop && prop->name.nocasecmp_to(prop_name) == 0 && 
            prop->property_type == PropertyDefinition::PROP_SET) {
            prop_def = prop;
            break;
        }
    }
    
    if (!prop_def) {
        UtilityFunctions::print("Property Set '", prop_name, "' not found");
        return;
    }
    
    // Save current variable state
    Dictionary saved_vars = variables.duplicate();
    
    // Set up property parameters (same as Let, last param is the object value)
    for (int i = 0; i < prop_def->parameters.size() - 1 && i < args.size(); i++) {
        variables[prop_def->parameters[i].name] = args[i];
    }
    
    // Set the object value parameter
    if (prop_def->parameters.size() > 0) {
        variables[prop_def->parameters[prop_def->parameters.size() - 1].name] = value;
    }
    
    // Execute property body
    for (int i = 0; i < prop_def->body.size(); i++) {
        execute_statement(prop_def->body[i]);
        
        if (error_state.mode == ErrorState::EXIT_SUB) {
            error_state.mode = ErrorState::NONE;
            break;
        }
    }
    
    Vector<String> shadowed;
    for (const Parameter &parameter : prop_def->parameters) shadowed.push_back(parameter.name);
    restore_caller_scope(saved_vars, shadowed, prop_def->body);
}

// FFI / DLL Support
void* VisualGasicInstance::load_library(const String& lib_name) {
    // Check if already loaded
    if (loaded_libraries.has(lib_name)) {
        return (void*)((int64_t)loaded_libraries[lib_name]);
    }
    
    // Try to load the library
    String lib_path = lib_name;
    
    // On Linux, add lib*.so only when the name has no .so soname suffix (e.g. libc.so.6 stays as-is).
    #ifdef __linux__
        if (!lib_path.contains(".so")) {
            if (!lib_path.begins_with("lib")) {
                lib_path = "lib" + lib_path;
            }
            lib_path += ".so";
        }
    #elif defined(_WIN32)
        if (!lib_path.ends_with(".dll")) {
            lib_path += ".dll";
        }
    #endif
    
#ifdef _WIN32
    HMODULE handle = LoadLibraryA(lib_path.utf8().get_data());
    if (!handle && lib_path != lib_name) {
        handle = LoadLibraryA(lib_name.utf8().get_data());
    }
    if (!handle) {
        UtilityFunctions::print("Error loading library '", lib_name, "': Windows error ", (int64_t)GetLastError());
        return nullptr;
    }
#else
    void* handle = dlopen(lib_path.utf8().get_data(), RTLD_LAZY);
    if (!handle) {
        UtilityFunctions::print("Error loading library '", lib_name, "': ", dlerror());
        return nullptr;
    }
#endif
    
    loaded_libraries[lib_name] = (int64_t)handle;
    UtilityFunctions::print("Loaded library: ", lib_name);
    return (void*)handle;
}

void* VisualGasicInstance::get_function_address(void* lib_handle, const String& func_name) {
    if (!lib_handle) return nullptr;
    
#ifdef _WIN32
    void* func_ptr = (void*)GetProcAddress((HMODULE)lib_handle, func_name.utf8().get_data());
    if (!func_ptr) {
        UtilityFunctions::print("Error finding function '", func_name, "': Windows error ", (int64_t)GetLastError());
        return nullptr;
    }
#else
    dlerror(); // Clear any existing error
    void* func_ptr = dlsym(lib_handle, func_name.utf8().get_data());
    
    const char* error = dlerror();
    if (error) {
        UtilityFunctions::print("Error finding function '", func_name, "': ", error);
        return nullptr;
    }
#endif
    
    return func_ptr;
}

Variant VisualGasicInstance::call_ffi_function(DeclareStatement* decl, const Array& args) {
    // Load library if not already loaded
    void* lib_handle = load_library(decl->lib_name);
    if (!lib_handle) {
        UtilityFunctions::print("Error: Could not load library '", decl->lib_name, "'");
        return Variant();
    }
    
    // Get function name (use alias if specified)
    String func_name = decl->alias_name.is_empty() ? decl->name : decl->alias_name;
    
    // Get function pointer
    void* func_ptr = get_function_address(lib_handle, func_name);
    if (!func_ptr) {
        UtilityFunctions::print("Error: Function '", func_name, "' not found in library '", decl->lib_name, "'");
        return Variant();
    }
    
    // Validate argument count
    if (args.size() != decl->param_names.size()) {
        UtilityFunctions::print("Error: FFI function '", func_name, "' expects ", decl->param_names.size(), 
                               " arguments, got ", args.size());
        return Variant();
    }
    if (args.size() > 8) {
        UtilityFunctions::print("FFI: Functions with more than 8 parameters are not supported");
        return Variant();
    }
    
    // Convert arguments to C types and call the function
    // We support common VB6 types: Integer (int), Long (int64), Single (float), Double, String, Boolean
    
    // For simplicity, we'll use a union-based approach for up to 8 parameters
    // This works for most VB6 API calls
    
    union FFIArg {
        int32_t i32;
        int64_t i64;
        float f32;
        double f64;
        const char* str;
        void* ptr;
    };
    
    FFIArg ffi_args[8];
    Vector<CharString> string_storage; // Keep strings alive during call
    
    for (int i = 0; i < args.size() && i < 8; i++) {
        String param_type = decl->param_types[i];
        Variant arg = args[i];
        
        if (param_type.nocasecmp_to("Integer") == 0 || param_type.nocasecmp_to("Short") == 0) {
            ffi_args[i].i32 = (int32_t)arg;
        } else if (param_type.nocasecmp_to("Long") == 0) {
            ffi_args[i].i64 = (int64_t)arg;
        } else if (param_type.nocasecmp_to("Single") == 0) {
            ffi_args[i].f32 = (float)arg;
        } else if (param_type.nocasecmp_to("Double") == 0) {
            ffi_args[i].f64 = (double)arg;
        } else if (param_type.nocasecmp_to("String") == 0) {
            String s = arg;
            string_storage.push_back(s.utf8());
            ffi_args[i].str = string_storage[string_storage.size() - 1].get_data();
        } else if (param_type.nocasecmp_to("Boolean") == 0) {
            ffi_args[i].i32 = (bool)arg ? -1 : 0; // VB6 True = -1
        } else if (param_type.nocasecmp_to("Any") == 0 || param_type.nocasecmp_to("Ptr") == 0) {
            ffi_args[i].i64 = (int64_t)arg;
        } else {
            // Default to pointer/long
            ffi_args[i].i64 = (int64_t)arg;
        }
    }
    
    // Call function based on number of parameters and return type
    // Using function pointer casting for common signatures
    
    Variant result;
    String ret_type = decl->return_type;
    
    // Determine return type handling
    bool returns_void = ret_type.is_empty() || ret_type.nocasecmp_to("Sub") == 0;
    bool returns_int = ret_type.nocasecmp_to("Integer") == 0 || ret_type.nocasecmp_to("Long") == 0;
    bool returns_float = ret_type.nocasecmp_to("Single") == 0;
    bool returns_double = ret_type.nocasecmp_to("Double") == 0;
    bool returns_string = ret_type.nocasecmp_to("String") == 0;

#if defined(_WIN32)
    const bool vg_ffi_use_cdecl = decl->use_cdecl;
#define VG_FFI_CAST(R, ARGS) \
    (vg_ffi_use_cdecl ? reinterpret_cast<R(__cdecl*) ARGS>(func_ptr) \
                      : reinterpret_cast<R(__stdcall*) ARGS>(func_ptr))
#else
#define VG_FFI_CAST(R, ARGS) reinterpret_cast<R(*) ARGS>(func_ptr)
#endif
    
    // Call with appropriate signature based on parameter count
    switch (args.size()) {
        case 0: {
            if (returns_void) {
                (VG_FFI_CAST(void, (void)))();
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (void)))();
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (void)))();
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (void)))();
            }
            break;
        }
        case 1: {
            const bool p0_str = (decl->param_types.size() > 0 &&
                decl->param_types[0].nocasecmp_to("String") == 0);
            if (returns_void) {
                if (p0_str) {
                    (VG_FFI_CAST(void, (const char*)))(ffi_args[0].str);
                } else {
                    (VG_FFI_CAST(void, (int64_t)))(ffi_args[0].i64);
                }
            } else if (returns_int) {
                if (p0_str) {
                    result = (int64_t)(VG_FFI_CAST(int64_t, (const char*)))(ffi_args[0].str);
                } else {
                    result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t)))(ffi_args[0].i64);
                }
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t)))(ffi_args[0].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t)))(ffi_args[0].i64);
            }
            break;
        }
        case 2: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
        case 3: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
        case 4: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
        case 5: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
        case 6: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
        case 7: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
        case 8: {
            if (returns_void) {
                (VG_FFI_CAST(void, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64, ffi_args[7].i64);
            } else if (returns_int) {
                result = (int64_t)(VG_FFI_CAST(int64_t, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64, ffi_args[7].i64);
            } else if (returns_float) {
                result = (VG_FFI_CAST(float, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64, ffi_args[7].i64);
            } else if (returns_double) {
                result = (VG_FFI_CAST(double, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64, ffi_args[7].i64);
            } else if (returns_string) {
                const char* ret = (VG_FFI_CAST(const char*, (int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t)))(ffi_args[0].i64, ffi_args[1].i64, ffi_args[2].i64, ffi_args[3].i64, ffi_args[4].i64, ffi_args[5].i64, ffi_args[6].i64, ffi_args[7].i64);
                result = ret ? String(ret) : String();
            }
            break;
        }
    }

#undef VG_FFI_CAST
    
    return result;
}

void VisualGasicInstance::register_declare(DeclareStatement* decl) {
    if (decl && !decl->name.is_empty()) {
        declared_functions[decl->name.to_lower()] = (int64_t)decl;
    }
}
