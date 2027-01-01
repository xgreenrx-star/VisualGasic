Variant VisualGasicInstance::evaluate_expression(ExpressionNode* expr) {
    if (!expr) {
        return Variant();
    }
    if (ast_join_pending) {
        return Variant();
    }

    if (expr->type == ExpressionNode::EXPRESSION_IIF) {
        IIfNode* iif = (IIfNode*)expr;
        if (!iif->condition || !iif->true_part || !iif->false_part) {
            raise_error("Invalid IIf expression - missing parts");
            return Variant();
        }
        Variant cond = evaluate_expression(iif->condition);
        if (cond.booleanize()) {
            return evaluate_expression(iif->true_part);
        } else {
            return evaluate_expression(iif->false_part);
        }
    }

    if (expr->type == ExpressionNode::WITH_CONTEXT) {
        if (with_stack.is_empty()) {
            raise_error("Invalid use of .Member outside With block");
            return Variant();
        }
        return with_stack[with_stack.size() - 1]; // Top of stack
    }
    
    if (expr->type == ExpressionNode::LITERAL) {
        // Check if this is an ArrayLiteralNode or DictLiteralNode (both use LITERAL type)
        ArrayLiteralNode* arr_lit = dynamic_cast<ArrayLiteralNode*>(expr);
        if (arr_lit) {
            Array result;
            for (int i = 0; i < arr_lit->elements.size(); i++) {
                result.push_back(evaluate_expression(arr_lit->elements[i]));
            }
            return result;
        }
        DictLiteralNode* dict_lit = dynamic_cast<DictLiteralNode*>(expr);
        if (dict_lit) {
            Dictionary result;
            for (int i = 0; i < dict_lit->keys.size(); i++) {
                Variant key = evaluate_expression(dict_lit->keys[i]);
                Variant val = evaluate_expression(dict_lit->values[i]);
                result[key] = val;
            }
            return result;
        }
        return ((LiteralNode*)expr)->value;
    }
    if (expr->type == ExpressionNode::ME) {
        if (!owner) return Variant(); // Or error?
        // Note: owner is Object*. Returning it as Variant usually works but requires safety?
        // Godot-cpp Variant constructor from Object* should handle it.
        return owner;
    }
    if (expr->type == ExpressionNode::NEW) {
        NewNode* n = (NewNode*)expr;
        
        // MemoryBlock -> PackedByteArray
        if (n->class_name.nocasecmp_to("MemoryBlock") == 0) {
            int size = 0;
            if (n->args.size() > 0) {
                 Variant v = evaluate_expression(n->args[0]);
                 size = (int)v;
            }
            PackedByteArray pba;
            pba.resize(size);
            return pba;
        }

        if (n->class_name.nocasecmp_to("Dictionary") == 0) {
            return Dictionary();
        }

        // Godot built-in value types: New Vector2i(), New Color(), etc.
        // These are not ClassDB classes — ClassDB::class_exists("Vector2i") is false.
        // Bytecode emits OP_NEW_OBJECT → construct_godot_type; AST must match.
        if (is_godot_type_constructor(n->class_name)) {
            Array ctor_args;
            for (int i = 0; i < n->args.size(); i++) {
                ctor_args.push_back(evaluate_expression(n->args[i]));
            }
            return construct_godot_type(n->class_name, ctor_args);
        }
        
        // Custom Structs or Types?
        // Use struct_prototypes for proper typed defaults + fixed-length strings
        if (struct_prototypes.has(n->class_name)) {
            return ((Dictionary)struct_prototypes[n->class_name]).duplicate(true);
        }
        // Case-insensitive fallback
        if (script.is_valid() && script->ast_root) {
            for(int i=0; i<script->ast_root->structs.size(); i++) {
                if (script->ast_root->structs[i]->name.nocasecmp_to(n->class_name) == 0) {
                     String actual_name = script->ast_root->structs[i]->name;
                     if (struct_prototypes.has(actual_name)) {
                         return ((Dictionary)struct_prototypes[actual_name]).duplicate(true);
                     }
                     // Fallback: create with basic defaults
                     Dictionary d;
                     d[STRUCT_TYPE_KEY_CSTR] = actual_name;
                     StructDefinition* def = script->ast_root->structs[i];
                     for(int m=0; m<def->members.size(); m++) {
                         d[def->members[m].name] = Variant();
                     }
                     return d;
                }
            }
        }
        
        // Check VG class definitions
        if (class_registry.has(n->class_name)) {
            Array args_arr;
            for (int i = 0; i < n->args.size(); i++) {
                args_arr.push_back(evaluate_expression(n->args[i]));
            }
            return instantiate_class(n->class_name, args_arr);
        }
        if (n->class_name.nocasecmp_to("Exception") == 0) {
            String ex_msg = n->args.size() > 0 ? String(evaluate_expression(n->args[0])) : String("Application error");
            return vg_make_exception(ex_msg, 5);
        }

        // VB6-friendly aliases for system classes (v2.9.0)
        {
            String alias = n->class_name;
            String resolved;
            if (alias.nocasecmp_to("Process") == 0) resolved = "VGProcess";
            else if (alias.nocasecmp_to("Database") == 0) resolved = "VGDatabase";
            else if (alias.nocasecmp_to("FileSystemWatcher") == 0) resolved = "VGFileWatcher";
            else if (alias.nocasecmp_to("CommonDialog") == 0) resolved = "VGCommonDialog";
            else if (alias.nocasecmp_to("WinSock") == 0 || alias.nocasecmp_to("Socket") == 0) resolved = "VGSocket";
            else if (alias.nocasecmp_to("SysTray") == 0) resolved = "VGSysTray";
            else if (alias.nocasecmp_to("Settings") == 0) resolved = "VGSettings";
            else if (alias.nocasecmp_to("FileSystemObject") == 0) resolved = "VGFileSystemObject";
            else if (alias.nocasecmp_to("ScriptingDictionary") == 0) resolved = "VGScriptingDict";
            else if (alias.nocasecmp_to("WScriptShell") == 0) resolved = "VGWScriptShell";
            else if (alias.nocasecmp_to("ComObject") == 0) resolved = "VGComObject";
                    // v2.10.0 aliases
                    else if (alias.nocasecmp_to("HttpRequest") == 0 || alias.nocasecmp_to("XMLHTTP") == 0) resolved = "VGHttpRequest";
                    else if (alias.nocasecmp_to("Collection") == 0) resolved = "VGCollection";
                    else if (alias.nocasecmp_to("RegExp") == 0) resolved = "VGRegEx";
                    else if (alias.nocasecmp_to("Timer") == 0 || alias.nocasecmp_to("VBTimer") == 0) resolved = "VGTimer";
                    // v3.0 aliases
                    else if (alias.nocasecmp_to("NativeLibrary") == 0) resolved = "VGNativeLibrary";
                    else if (alias.nocasecmp_to("NativeStruct") == 0) resolved = "VGNativeStruct";
                    else if (alias.nocasecmp_to("Odbc") == 0) resolved = "VGOdbc";
                    else if (alias.nocasecmp_to("Crypto") == 0) resolved = "VGCrypto";
                    else if (alias.nocasecmp_to("Xml") == 0) resolved = "VGXml";
                    else if (alias.nocasecmp_to("Zip") == 0) resolved = "VGZip";
                    else if (alias.nocasecmp_to("Task") == 0) resolved = "VGTask";
                    else if (alias.nocasecmp_to("TaskRunner") == 0) resolved = "VGTaskRunner";
                    // v3.1 aliases
                    else if (alias.nocasecmp_to("System") == 0) resolved = "VGSystem";
                    else if (alias.nocasecmp_to("SignalHandler") == 0) resolved = "VGSignalHandler";
                    else if (alias.nocasecmp_to("FilePermissions") == 0) resolved = "VGFilePermissions";
                    else if (alias.nocasecmp_to("MemoryBuffer") == 0) resolved = "VGMemoryBuffer";
                    else if (alias.nocasecmp_to("IPC") == 0) resolved = "VGIPC";
                    else if (alias.nocasecmp_to("AndroidBridge") == 0) resolved = "VGAndroidBridge";
                    // v3.2 aliases – GPU & ECS
                    else if (alias.nocasecmp_to("Gpu") == 0 || alias.nocasecmp_to("VGGpu") == 0) resolved = "VisualGasicGPU";
                    else if (alias.nocasecmp_to("ECS") == 0 || alias.nocasecmp_to("VGEcs") == 0) resolved = "VisualGasicECS";
                    // v4.3 aliases – Database controls
                    else if (alias.nocasecmp_to("Recordset") == 0 || alias.nocasecmp_to("ADODB.Recordset") == 0) resolved = "VGRecordset";
                    // Also resolve full VG* names for v3.0+ (bypass can_instantiate issue)
                    else if (alias.begins_with("VG") && ClassDB::class_exists(alias)) resolved = alias;

            if (!resolved.is_empty() && ClassDB::class_exists(resolved)) {
                Variant inst = ClassDB::instantiate(resolved);
                if (inst.get_type() == Variant::OBJECT) {
                    Object* obj = inst;
                    // MemoryBuffer(size) -- constructor arg is the byte
                    // capacity to allocate. ClassDB::instantiate() takes no
                    // constructor args, so apply it explicitly here.
                    if (resolved == "VGMemoryBuffer" && obj && n->args.size() > 0 && obj->has_method("Allocate")) {
                        int64_t size = (int64_t)evaluate_expression(n->args[0]);
                        obj->call("Allocate", size);
                    }
                    return inst;
                }
            }
        }

        // Try Godot ClassDB
        if (ClassDB::class_exists(n->class_name)) {
             // Guard: singletons like ProjectSettings crash if you
             // call ClassDB::instantiate() on them.  Return the
             // existing singleton instead.
             if (Engine::get_singleton()->has_singleton(n->class_name)) {
                 Object *s = Engine::get_singleton()->get_singleton(n->class_name);
                 if (s) return Variant(s);
                 return Variant();
             }
             if (!ClassDB::can_instantiate(n->class_name)) {
                 return Variant();
             }
             // Keep as Variant so RefCounted subclasses retain their refcount.
             Variant inst = ClassDB::instantiate(n->class_name);
             if (inst.get_type() == Variant::OBJECT) return inst;
        }

        return Variant(); 
    }

    if (expr->type == ExpressionNode::VARIABLE) {
        String name = ((VariableNode*)expr)->name;
        
        // VB6 "Me" keyword - returns the owner object (self reference), or
        // the current class instance's object ID when executing inside a
        // Class ... End Class method (New Foo / obj.Method() both represent
        // instances as plain int object IDs, not Godot Objects).
        if (name.nocasecmp_to("Me") == 0) {
            if (current_sub && current_sub->is_static_method) {
                raise_error("Static method cannot use Me");
                return Variant();
            }
            if (current_object_id != -1) return (int64_t)current_object_id;
            if (owner) return owner;
            raise_error("'Me' keyword used but no owner object available");
            return Variant();
        }

        if (static_method_blocks_instance_member(name)) {
            raise_error("Static method cannot access instance variable '" + name + "'");
            return Variant();
        }
        
        // ── VB6 Intrinsic Constants ──
        if (name.nocasecmp_to("vbCrLf") == 0) return String("\r\n");
        if (name.nocasecmp_to("vbCr") == 0) return String("\r");
        if (name.nocasecmp_to("vbLf") == 0) return String("\n");
        if (name.nocasecmp_to("vbTab") == 0) return String("\t");
        if (name.nocasecmp_to("vbNullString") == 0) return String("");
        if (name.nocasecmp_to("vbNullChar") == 0) return VGStringBytes::chr_qb(0);
        if (name.nocasecmp_to("vbNewLine") == 0) return String("\n");
        if (name.nocasecmp_to("vbBack") == 0) return String(String::chr(8));
        if (name.nocasecmp_to("vbFormFeed") == 0) return String(String::chr(12));
        if (name.nocasecmp_to("vbVerticalTab") == 0) return String(String::chr(11));
        if (name.nocasecmp_to("vbQuote") == 0) return String("\"");
        if (name.nocasecmp_to("vbSpace") == 0) return String(" ");
        if (name.nocasecmp_to("vbComma") == 0) return String(",");
        if (name.nocasecmp_to("vbPipe") == 0) return String("|");
        // VB6 Boolean constants
        if (name.nocasecmp_to("vbTrue") == 0) return true;
        if (name.nocasecmp_to("vbFalse") == 0) return false;
        // Nothing / Null / Empty — Empty is shadowable by `Dim empty` (VB keyword
        // otherwise). Locals must win so `empty = "…"` / CRC32 reads work on AST.
        if (name.nocasecmp_to("Nothing") == 0) return Variant();
        if (name.nocasecmp_to("Null") == 0) return Variant();
        if (name.nocasecmp_to("Empty") == 0) {
            if (variables.has(name)) {
                return variables[name];
            }
            Array _ek = variables.keys();
            for (int _ei = 0; _ei < _ek.size(); _ei++) {
                String _ekn = _ek[_ei];
                if (_ekn.nocasecmp_to("Empty") == 0) {
                    return variables[_ekn];
                }
            }
            return Variant();
        }
        // PI and E as standalone constants
        if (name.nocasecmp_to("PI") == 0) return Math_PI;
        if (name.nocasecmp_to("TAU") == 0 && !variables.has(name)) return Math_TAU;
        if (name.nocasecmp_to("E") == 0 && !variables.has("E") && !variables.has("e")) return Math_E;
        
        if (name.nocasecmp_to("FreeFile") == 0) {
             for(int i=1; i<=255; i++) {
                 if (!open_files.has(i)) return i;
             }
             raise_error("Too many files open");
             return 0;
        }

        if (name.nocasecmp_to("Godot") == 0) {
            String declared;
            if (declared_variable_key(name, declared)) {
                return variables[declared];
            }
            // Return a special marker? Or can we return Engine?
            // Engine is an Object.
            return Engine::get_singleton();
        }
        
        // Input singleton for Input.IsActionPressed(), etc.
        // A declared Dim input / Dim Input wins so ROD controls named input
        // are not replaced by the Godot Input singleton.
        if (name.nocasecmp_to("Input") == 0) {
            String declared;
            if (declared_variable_key(name, declared)) {
                return variables[declared];
            }
            return Input::get_singleton();
        }
        
        // General Godot singleton resolution (Engine, OS, Time, etc.)
        // A declared variable/parameter of the same name wins, including one
        // that is currently Nothing (an omitted `Optional Time As Variant`):
        // the bytecode VM reads variables[] first, and the tiers must agree.
        {
            if (static_method_blocks_instance_member(name)) {
                raise_error("Static method cannot access instance variable '" + name + "'");
                return Variant();
            }
            String declared;
            if (declared_variable_key(name, declared)) {
                return variables[declared];
            }
        }
        {
            Variant folded;
            if (vg_try_global_enum_value(name, folded)) {
                return folded;
            }
            String native_cls = "Node";
            if (owner) {
                native_cls = owner->get_class();
            } else if (script.is_valid()) {
                native_cls = String(script->_get_instance_base_type());
            }
            if (vg_try_classdb_integer_constant(native_cls, name, folded)) {
                return folded;
            }
        }
        if (Engine::get_singleton()->has_singleton(name)) {
            Object *singleton = Engine::get_singleton()->get_singleton(name);
            if (singleton) return Variant(singleton);
        }

        // VB6 virtual objects: App, Screen, Err (v2.10.0)
        if (name.nocasecmp_to("App") == 0) {
            Dictionary app;
            app["Path"] = OS::get_singleton()->get_executable_path().get_base_dir();
            String exe_full = OS::get_singleton()->get_executable_path().get_file();
            app["EXEName"] = exe_full.get_basename();
            app["Title"] = ProjectSettings::get_singleton()->get_setting("application/config/name", String("VisualGasic App"));
            app["Major"] = 1;
            app["Minor"] = 0;
            app["Revision"] = 0;
            app["PrevInstance"] = false;
            app["ProductName"] = app["Title"];
            app["CompanyName"] = String("");
            return app;
        }
        if (name.nocasecmp_to("Screen") == 0) {
            Dictionary screen;
            Vector2i screen_size = DisplayServer::get_singleton()->screen_get_size();
            screen["Width"] = screen_size.x;
            screen["Height"] = screen_size.y;
            screen["TwipsPerPixelX"] = 1;
            screen["TwipsPerPixelY"] = 1;
            screen["MousePointer"] = 0;
            return screen;
        }
        if (name.nocasecmp_to("Err") == 0) {
            String declared;
            if (declared_variable_key(name, declared)) {
                return variables[declared];
            }
            if (variables.has("Err")) {
                return variables["Err"];
            }
            Dictionary err;
            err["Number"] = 0;
            err["Description"] = String("");
            err["Source"] = String("");
            variables["Err"] = err;
            return err;
        }
        // VB6 Printer global object (v3.5.0) — persistent dictionary like Err
        if (name.nocasecmp_to("Printer") == 0) {
            if (variables.has("__vg_Printer")) {
                return variables["__vg_Printer"];
            }
            Dictionary printer;
            printer["Font"] = String("Arial");
            printer["FontSize"] = 12;
            printer["FontBold"] = false;
            printer["FontItalic"] = false;
            printer["Orientation"] = 1;
            printer["Copies"] = 1;
            printer["Page"] = 1;
            printer["CurrentX"] = 0;
            printer["CurrentY"] = 0;
            printer["ScaleWidth"] = 8500;
            printer["ScaleHeight"] = 11000;
            printer["hDC"] = 0;
            printer["ColorMode"] = 1;
            printer["PaperSize"] = 1;
            variables["__vg_Printer"] = printer;
            return printer;
        }
        
        if (variables.has(name)) {
            if (name.nocasecmp_to("wheneverTriggered") == 0) {
            }
            return variables[name];
        }
        // Fallback to built-in constants (separated so debugger only shows user vars)
        if (builtin_constants.has(name)) {
            return builtin_constants[name];
        }
        // Fallback to project-wide "Global Const"/"Global Dim" registry (v4.4.0)
        if (get_global_scope().has(name)) {
            return get_global_scope()[name];
        }
        {
            Node *al = VGAutoloads::get_node(name);
            if (al) {
                return al;
            }
        }
        
        // Debug
        // UtilityFunctions::print("Variable not found in map: ", name);
        // UtilityFunctions::print("Map Keys: ", variables.keys());
        
        // Property Access on Owner
        if (owner) {
             Variant ret = owner->get(name);
             if (ret.get_type() != Variant::NIL) return ret;

             // Fallback: snake_case
             String snake = name.to_snake_case();
             ret = owner->get(snake);
             if (ret.get_type() != Variant::NIL) return ret;

             // VB6 form/control aliases: bare Width, Height, Caption, … on the owner node
             Variant vb6_owner_prop;
             if (VisualGasicInstance::try_read_vb6_property(owner, name, vb6_owner_prop)) {
                 return vb6_owner_prop;
             }
             
             // Search for child controls by name (VB6 style - controls are accessible by name)
             Node* owner_node = Object::cast_to<Node>(owner);
             if (owner_node) {
                 Node *found = owner_node->find_child(name, true, false);
                 // Fallback: search parent (VGASIC helper node pattern)
                 if (!found && owner_node->get_parent()) {
                     found = owner_node->get_parent()->find_child(name, true, false);
                 }
                 if (found) {
                     return found;
                 }
             }
        }

        // Check Autoloads (Globals)
        if (owner) {
             Node* owner_node = Object::cast_to<Node>(owner);
             if (owner_node && owner_node->is_inside_tree()) {
                 SceneTree *tree = owner_node->get_tree();
                 if (tree) {
                     Node* root = tree->get_root();
                     if (root && root->has_node(name)) {
                         return root->get_node<Node>(name);
                     }
                 }
                 // Try PascalCase -> snake_case? Autoloads are usually PascalCase though.
             }
        }

        // Builtin namespace sentinels — Shader, Camera, Sound, … (mirrors bytecode VM known_ns).
        {
            static const char *known_ns[] = {
                "SoundGen", "Clipboard", "Debug", "RegExp", "Array",
                "Music", "Tracker",
                "Camera", "Sound", "Speaker", "Animation", "Physics",
                "Ray", "Cell", "Nav", "Screen", "Joypad", "Touch",
                "Sensor", "Permission", "Gps", "Steps",
                "Crypto", "Theme", "JS", "Shader", "Material",
                "Skeleton", "Bone", "Video",
                nullptr
            };
            for (int ni = 0; known_ns[ni]; ni++) {
                if (name.nocasecmp_to(known_ns[ni]) == 0) {
                    Dictionary ns_dict;
                    ns_dict["__vg_namespace"] = name;
                    return ns_dict;
                }
            }
        }

        {
            Variant class_sentinel = vg_classdb_type_sentinel(name);
            if (class_sentinel.get_type() != Variant::NIL) {
                return class_sentinel;
            }
        }
        
        return Variant();
    }
    if (expr->type == ExpressionNode::MEMBER_ACCESS) {
         MemberAccessNode* ma = (MemberAccessNode*)expr;
         
         // Check for null base from parser errors
         if (!ma->base_object) {
             raise_error("Incomplete member access: missing base object");
             return Variant();
         }
         
         // Color.White, Color.Red, etc. — named color constants
         if (ma->base_object->type == ExpressionNode::VARIABLE) {
             String base_name = ((VariableNode*)ma->base_object)->name;
             if (base_name.nocasecmp_to("Color") == 0 && Color::find_named_color(ma->member_name) >= 0) {
                 return Color::named(ma->member_name);
             }
             // Math.PI, Math.E constants
             if (base_name.nocasecmp_to("Math") == 0) {
                 if (ma->member_name.nocasecmp_to("PI") == 0) return Math_PI;
                 if (ma->member_name.nocasecmp_to("E") == 0) return Math_E;
                 if (ma->member_name.nocasecmp_to("Tau") == 0) return Math_TAU;
                 if (ma->member_name.nocasecmp_to("Infinity") == 0) return INFINITY;
                 if (ma->member_name.nocasecmp_to("NaN") == 0) return NAN;
             }
             // Debug.Assert — assert expression is truthy
             if (base_name.nocasecmp_to("Debug") == 0) {
                 if (ma->member_name.nocasecmp_to("Assert") == 0) {
                     // Debug.Assert evaluated as a member access returns a marker;
                     // actual assertion is handled by Call dispatch
                     return String("__vg_debug_assert");
                 }
             }
             // ── Enum value access: EnumName.MemberName ──
             {
                 ModuleNode* root = cached_ast_root;
                 if (!root && script.is_valid() && script->ast_root) {
                     root = script->ast_root;
                 }
                 if (root) {
                     for (int ei = 0; ei < root->enums.size(); ei++) {
                         EnumDefinition* ed = root->enums[ei];
                         if (ed->name.nocasecmp_to(base_name) == 0) {
                             for (int vi = 0; vi < ed->values.size(); vi++) {
                                 if (ed->values[vi].name.nocasecmp_to(ma->member_name) == 0) {
                                     return ed->values[vi].value;
                                 }
                             }
                             raise_error("Enum '" + ed->name + "' has no member '" + ma->member_name + "'");
                             return Variant();
                         }
                     }
                 }
             }
             // Godot class enum constants: Input.MOUSE_MODE_CAPTURED, Sky.PROCESS_MODE_QUALITY, etc.
             // Try as-is first, then UPPER_CASE (tokenizer normalises keywords
             // like READ → "Read" but Godot constants are ALL_CAPS).
             if (ClassDB::class_exists(base_name)) {
                 String mname = ma->member_name;
                 if (!ClassDB::class_has_integer_constant(base_name, mname)) {
                     mname = mname.to_upper();
                 }
                 if (ClassDB::class_has_integer_constant(base_name, mname)) {
                     return (int)ClassDB::class_get_integer_constant(base_name, mname);
                 }
             }
             if (!variables.has(base_name)) {
                 Variant folded;
                 if (vg_try_variant_type_constant(base_name, ma->member_name, folded) ||
                         vg_try_global_enum_constant(base_name, ma->member_name, folded)) {
                     return folded;
                 }
             }
             
             // ── Imported module member access: ModuleName.Variable / .Constant (v4.3.0) ──
             if (module_registry.has(base_name)) {
                 Dictionary mod_dict = module_registry[base_name];
                 if (mod_dict.has(ma->member_name)) {
                     return mod_dict[ma->member_name];
                 }
                 // Check enums in imported module
                 for (int m = 0; m < imported_modules.size(); m++) {
                     if (imported_modules[m].module_name.nocasecmp_to(base_name) == 0 && imported_modules[m].ast) {
                         ModuleNode* imod = imported_modules[m].ast;
                         for (int ei = 0; ei < imod->enums.size(); ei++) {
                             for (int vi = 0; vi < imod->enums[ei]->values.size(); vi++) {
                                 if (imod->enums[ei]->values[vi].name.nocasecmp_to(ma->member_name) == 0) {
                                     return imod->enums[ei]->values[vi].value;
                                 }
                             }
                         }
                         break;
                     }
                 }
             }
         }
         
         Variant base = evaluate_expression(ma->base_object);

		if (base.get_type() == Variant::ARRAY ||
				(base.get_type() >= Variant::PACKED_BYTE_ARRAY && base.get_type() <= Variant::PACKED_COLOR_ARRAY)) {
			if (ma->member_name.nocasecmp_to("Count") == 0 || ma->member_name.nocasecmp_to("Length") == 0) {
				return base.call("size");
			}
		}
         
         // VG class instance (object ID is an integer)
         if (base.get_type() == Variant::INT) {
             int obj_id = (int)base;
             if (object_instances.has(obj_id)) {
                 Variant ret;
                 if (get_object_member(obj_id, ma->member_name, ret)) {
                     return ret;
                 }
             }
         }

         if (base.get_type() == Variant::DICTIONARY) {
             Dictionary d = base;
             // StringBuilder property access
             if (d.has("__vg_stringbuilder")) {
                 if (ma->member_name.nocasecmp_to("Length") == 0) {
                     Array buf = d["__buffer"];
                     int len = 0;
                     for (int i = 0; i < buf.size(); i++) len += String(buf[i]).length();
                     return len;
                 }
             }
             // VB6 Scripting.Dictionary property-style access
             if (ma->member_name.nocasecmp_to("Count") == 0) return d.size();
             if (ma->member_name.nocasecmp_to("Keys") == 0) return d.keys();
             if (ma->member_name.nocasecmp_to("Items") == 0) return d.values();
             if (d.has(ma->member_name)) return d[ma->member_name];
             if (d.has(STRUCT_TYPE_KEY_CSTR)) return record_member_ci(d, ma->member_name);
         }
         
         // Generic Variant Member Access (Object, Vector2, etc.)
		 if (base.get_type() == Variant::OBJECT) {
			 Object *obj = base;
			 Variant native_result;
			 if (obj && try_native_node_property_get(obj, ma->member_name, native_result)) {
				 return native_result;
			 }
		 }
         bool valid = false;
         Variant ret = base.get_named(ma->member_name, valid);
         if (valid && (ret.get_type() != Variant::NIL || base.has_method(ma->member_name))) return ret;

		if (base.get_type() == Variant::OBJECT) {
			Object *obj = base;
			Variant alias_result;
			if (obj && try_read_vb6_property(obj, ma->member_name, alias_result)) {
				return alias_result;
			}
		}
         
         // Try lowercase (for Vector2.X -> x)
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
                  // Range: Min, Max (not in shared helper — AST-specific)
                  if (obj->is_class("Range")) {
                       if (prop_name == "Min") return obj->get("min_value");
                       if (prop_name == "Max") return obj->get("max_value");
                  }
                  
                  // Timer.Enabled (start/stop, not shared)
                  if (obj->is_class("Timer") && prop_name == "Enabled") {
                      return !Object::cast_to<Timer>(obj)->is_stopped();
                  }
                  
                  // Tree: Rows, Cols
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
             if (obj) {
                 Variant native_val;
                 if (try_native_node_property_get(obj, prop_name, native_val)) {
                     return native_val;
                 }
                 Variant val = obj->get(prop_name);
                 if (val.get_type() != Variant::NIL) return val;
                 
                 String snake = prop_name.to_snake_case();
                 val = obj->get(snake);
                 if (val.get_type() != Variant::NIL) return val;
                 
                 // Fallback: class integer constants (e.g. Input.MOUSE_MODE_CAPTURED)
                 // Try as-is first, then UPPER_CASE (tokenizer normalises keywords).
                 StringName cn = obj->get_class();
                 String mname2 = ma->member_name;
                 if (!ClassDB::class_has_integer_constant(cn, mname2)) {
                     mname2 = mname2.to_upper();
                 }
                 if (ClassDB::class_has_integer_constant(cn, StringName(mname2))) {
                     return (int)ClassDB::class_get_integer_constant(cn, StringName(mname2));
                 }
             }
         }
         
         return Variant();
    }

    if (expr->type == ExpressionNode::ARRAY_ACCESS) {
         ArrayAccessNode* aa = (ArrayAccessNode*)expr;
         
         // Check for null base from parser errors
         if (!aa->base) {
             raise_error("Incomplete array access: missing base");
             return Variant();
         }

         // parse_assignment_or_call chains `obj.method(args)` as:
         //   ArrayAccess { base: MemberAccess{obj, method}, indices: [args] }
         // Bytecode rewrites this to OP_METHOD_CALL; AST must match or chained
         // statement bases (GetTree().current_scene.GetNode(...).add_child) are null.
         if (aa->base->type == ExpressionNode::MEMBER_ACCESS) {
             MemberAccessNode* ma = (MemberAccessNode*)aa->base;
             CallExpression call_tmp;
             call_tmp.base_object = ma->base_object;
             call_tmp.method_name = ma->member_name;
             call_tmp.arguments = aa->indices;
             Variant call_ret = evaluate_expression(&call_tmp);
             call_tmp.base_object = nullptr;
             call_tmp.arguments.clear();
             return call_ret;
         }

         // Const FRIENDLY and Function friendly are the same VB name. Evaluating
         // the Const first made friendly(message) index the array. Prefer the
         // procedure unless this Sub declares a local/parameter of that name.
         const bool prefer_procedure_call = aa->base->type == ExpressionNode::VARIABLE &&
                 procedure_call_preferred(((VariableNode*)aa->base)->name);
         
         Variant base = prefer_procedure_call ? Variant() : evaluate_expression(aa->base);
         
         if (base.get_type() == Variant::DICTIONARY) {
             Dictionary d = base;
             // Check if this is a lambda invocation
             if (d.has("__vg_lambda") && (bool)d["__vg_lambda"]) {
                 Array call_args;
                 for (int i = 0; i < aa->indices.size(); i++) {
                     call_args.push_back(evaluate_expression(aa->indices[i]));
                 }
                 return invoke_lambda(d, call_args);
             }
             if (aa->indices.size() > 0) {
                 // Check for null index expression
                 if (!aa->indices[0]) {
                     raise_error("Incomplete array access: missing index");
                     return Variant();
                 }
                 Variant key = vg_dictionary_key(evaluate_expression(aa->indices[0]));
                 if (d.has(key)) return d[key];
                 return Variant(); // Or error?
             }
         }

         if (base.get_type() == Variant::ARRAY) {
             Variant container = base;
             for(int i=0; i<aa->indices.size(); i++) {
                 if (container.get_type() != Variant::ARRAY) return Variant();
                 
                 // Check for null index expression
                 if (!aa->indices[i]) {
                     raise_error("Incomplete array access: missing index");
                     return Variant();
                 }
                 
                 Array arr = container;
                 int idx = evaluate_expression(aa->indices[i]);
                 if (idx >= 0 && idx < arr.size()) {
                     container = arr[idx];
                 } else {
                     raise_error("Subscript out of range", 9);
                     return Variant();
                 }
             }
             return container;
         }

         if (base.get_type() == Variant::DICTIONARY) {
             Variant container = base;
             for (int i = 0; i < aa->indices.size(); i++) {
                 if (container.get_type() != Variant::DICTIONARY) {
                     raise_error("Dictionary subscript invalid");
                     return Variant();
                 }
                 Dictionary dict = container;
                 Variant key = vg_dictionary_key(evaluate_expression(aa->indices[i]));
                 container = dict.get(key, Variant());
             }
             return container;
         }

         if (base.get_type() == Variant::INT || base.get_type() == Variant::OBJECT) {
             Variant container = base;
             for (int i = 0; i < aa->indices.size(); i++) {
                 Variant key = evaluate_expression(aa->indices[i]);
                 Variant next;
                 if (!try_variant_subscript_get(container, key, next)) {
                     raise_error("Unsupported array base type");
                     return Variant();
                 }
                 container = next;
             }
             return container;
         }

         // Packed array produced by any expression (a call result such as
         // Build()(2), a member, a literal): same indexing and the same
         // "Subscript out of range" as the bytecode VM's OP_CALL fallback.
         if (base.get_type() >= Variant::PACKED_BYTE_ARRAY && base.get_type() <= Variant::PACKED_VECTOR4_ARRAY) {
             Variant container = base;
             for (int i = 0; i < aa->indices.size(); i++) {
                 if (!aa->indices[i]) {
                     raise_error("Incomplete array access: missing index");
                     return Variant();
                 }
                 const Variant::Type ct = container.get_type();
                 if (ct < Variant::PACKED_BYTE_ARRAY || ct > Variant::PACKED_VECTOR4_ARRAY) {
                     raise_error("Unsupported array base type");
                     return Variant();
                 }
                 const int64_t idx = (int64_t)evaluate_expression(aa->indices[i]);
                 bool valid = false;
                 bool oob = false;
                 Variant next = container.get_indexed(idx, valid, oob);
                 if (oob) {
                     raise_error("Subscript out of range", 9);
                     return Variant();
                 }
                 if (!valid) {
                     raise_error("Unsupported array base type");
                     return Variant();
                 }
                 container = next;
             }
             return container;
         }
         
         if (aa->base->type == ExpressionNode::VARIABLE) {
             String func_name = ((VariableNode*)aa->base)->name;
             if (scalar_decl_hides_procedure(func_name)) {
                 raise_error("Ambiguous name detected: " + func_name + ". A local variable or parameter hides this Sub or Function.", 328);
                 return Variant();
             }
             Array call_args; 
             for(int i=0; i<aa->indices.size(); i++) call_args.push_back(evaluate_expression(aa->indices[i]));
             
             // ── Godot type constructors (Vector2i, Rect2i, Vector3i, etc.) ──
             // Check these BEFORE call_internal so we don't route them to "Sub or Function not defined"
             if (is_godot_type_constructor(func_name)) {
                 return construct_godot_type(func_name, call_args);
             }
             
             bool found = false;
             Variant v_ret = call_internal(func_name, call_args, found);
             if (found) return v_ret;

             if (owner) {
                 Variant virt_ret;
                 if (call_vg_engine_virtual(owner, func_name, call_args, virt_ret)) return virt_ret;
                 if (owner->has_method(func_name)) return owner->callv(func_name, call_args);
                 String snake = func_name.to_snake_case();
                 if (owner->has_method(snake)) {
                     return owner->callv(snake, call_args);
                 }
             }
             
             if (func_name == "Len" && call_args.size() == 1) {
                 return vg_len_value(call_args[0]);
             }
             if (func_name == "Left" && call_args.size() == 2) return String(call_args[0]).left(call_args[1]);
             if (func_name == "Right" && call_args.size() == 2) return String(call_args[0]).right(call_args[1]);
             if (func_name == "Mid" && call_args.size() >= 2) {
                  String s = call_args[0]; int st = (int)call_args[1]-1; if(st<0)st=0; 
                  return (call_args.size()==3)?s.substr(st,call_args[2]):s.substr(st);
             }
             if (func_name == "InStr" && call_args.size() == 2) {
                 String s1 = call_args[0]; String s2 = call_args[1]; int pos = s1.find(s2);
                 return (pos == -1) ? 0 : pos + 1;
             }
             if (func_name == "Replace" && call_args.size() == 3) return String(call_args[0]).replace(call_args[1], call_args[2]);
             if (func_name == "UCase" && call_args.size() == 1) return String(call_args[0]).to_upper();
             if (func_name == "LCase" && call_args.size() == 1) return String(call_args[0]).to_lower();
             if (func_name == "Trim" && call_args.size() == 1) return String(call_args[0]).strip_edges();
             if (func_name == "StrReverse" && call_args.size() == 1) {
                  String s = call_args[0]; String res=""; for(int i=s.length()-1; i>=0; i--) res+=s[i]; return res;
             }
             
             if (func_name == "CType" && call_args.size() == 2) {
                 Variant val = call_args[0];
                 String type_name = String(call_args[1]).to_lower();
                 
                 if (type_name == "integer" || type_name == "int") return (int)val;
                 if (type_name == "long" || type_name == "longlong") return (int64_t)val;
                 if (type_name == "float" || type_name == "double" || type_name == "single") return (double)val;
                 if (type_name == "string") return String(val);
                 if (type_name == "boolean" || type_name == "bool") return vb_to_bool(val);
                 return val; 
             }
            if (func_name == "CInt" && call_args.size() == 1) return VisualGasicBuiltins::builtin_cint(call_args[0], this);
            if (func_name == "CLng" && call_args.size() == 1) return VisualGasicBuiltins::builtin_clng(call_args[0], this);
            if (func_name == "CLngLng" && call_args.size() == 1) return VisualGasicBuiltins::builtin_clng(call_args[0], this);
            if (func_name == "CDbl" && call_args.size() == 1) return VisualGasicBuiltins::builtin_cdbl(call_args[0], this);
            if (func_name == "CSng" && call_args.size() == 1) return VisualGasicBuiltins::builtin_csng(call_args[0], this);
            if (func_name == "CBool" && call_args.size() == 1) return VisualGasicBuiltins::builtin_cbool(call_args[0]);
            if (func_name.nocasecmp_to("Deg2Rad") == 0 && call_args.size() == 1) return Math::deg_to_rad((float)(double)call_args[0]);
            if (func_name.nocasecmp_to("Rad2Deg") == 0 && call_args.size() == 1) return Math::rad_to_deg((float)(double)call_args[0]);
            if (func_name == "CStr" && call_args.size() == 1) return String(call_args[0]);

             if (func_name.nocasecmp_to("Array") == 0) {
                 return call_args; 
             }
             // TwinBasic / Extended String Functions
             if (func_name == "Split" && call_args.size() >= 2) {
                 String s = call_args[0];
                 String delim = call_args[1];
                 PackedStringArray psa = s.split(delim);
                 Array ret;
                 for(int i=0; i<psa.size(); i++) ret.push_back(psa[i]);
                 return ret;
             }
             if (func_name == "Join" && call_args.size() >= 1) {
                 Variant source = call_args[0];
                 String delim = (call_args.size() >= 2) ? (String)call_args[1] : " ";
                 if (source.get_type() == Variant::ARRAY) {
                     Array arr = source;
                     String res = "";
                     for(int i=0; i<arr.size(); i++) {
                         if(i>0) res += delim;
                         res += String(arr[i]);
                     }
                     return res;
                 }
                 else if (source.get_type() == Variant::PACKED_STRING_ARRAY) {
                     PackedStringArray psa = source;
                     String res = "";
                     for(int i=0; i<psa.size(); i++) {
                         if(i>0) res += delim;
                         res += psa[i];
                     }
                     return res;
                 }
                 return "";
             }
             if (func_name == "Asc" && call_args.size() == 1) {
                 return VGStringBytes::to_byte(String(call_args[0]));
             }
             if (func_name == "Chr" && call_args.size() == 1) {
                 return VGStringBytes::chr_qb((int)call_args[0]);
             }
             if (func_name == "Space" && call_args.size() == 1) {
                 int count = (int)call_args[0];
                 String s = "";
                 for(int i=0; i<count; i++) s += " ";
                 return s;
             }
             
             if (func_name == "WeakRef" && call_args.size() == 1) {
                 return UtilityFunctions::weakref(call_args[0]);
             }
             
             // Array Helpers
             if (func_name == "UBound" && call_args.size() >= 1) {
                 Variant v = call_args[0];
                 if (v.get_type() == Variant::ARRAY) return ((Array)v).size() - 1;
                 if (v.get_type() == Variant::PACKED_STRING_ARRAY) return ((PackedStringArray)v).size() - 1;
                 return -1; 
             }
             if (func_name == "LBound" && call_args.size() >= 1) {
                 return 0; // Always 0 base
             }

             // Math Helpers
             if (func_name == "Int" && call_args.size() == 1) return floor((double)call_args[0]);
             if (func_name == "Abs" && call_args.size() == 1) return abs((double)call_args[0]);
             if (func_name == "Rnd" && (call_args.size() == 0 || call_args.size() == 1)) return UtilityFunctions::randf();
             if (func_name.nocasecmp_to("Min") == 0 && call_args.size() == 2) { double a = (double)call_args[0]; double b = (double)call_args[1]; return a < b ? a : b; }
             if (func_name.nocasecmp_to("Max") == 0 && call_args.size() == 2) { double a = (double)call_args[0]; double b = (double)call_args[1]; return a > b ? a : b; }
             
             // Formatting
             if (func_name == "Format" && call_args.size() == 2) {
                 Variant val = call_args[0];
                 String fmt = call_args[1];
                 // Simple mapping: if fmt contains %, assume sprintf style.
                 if (fmt.contains("%")) {
                     Array a; a.push_back(val);
                     return fmt % a;
                 } 
                 // Else if "General Number" or standard VB formats, we simplify to String(val) for now or basic rounding
                 if (fmt == "Percent") return String::num(val, 2) + "%";
                 if (fmt == "Currency") return "$" + String::num(val, 2);
                 return String(val); // Fallback
             }

             // Dynamic Control Access
             if (func_name == "GetControl" && call_args.size() == 1) {
                 String name = call_args[0];
                 if (owner) {
                     Node *n = Object::cast_to<Node>(owner);
                     if (n) {
                         Node *found = n->find_child(name, true, false);
                         if (!found && n->get_parent()) {
                             found = n->get_parent()->find_child(name, true, false);
                         }
                         if (found) return found;
                     }
                 }
                 return Variant();
             }

             // Multimedia
             if (func_name == "LoadPicture" && call_args.size() == 1) {
                 String path = call_args[0];
                 if (!path.begins_with("res://") && !path.begins_with("user://")) path = "res://" + path;
                 return ResourceLoader::get_singleton()->load(path);
             }
             
             // Persistence Functions
             if (func_name == "GetSetting" && call_args.size() >= 3) {
                 String app = call_args[0];
                 String section = call_args[1];
                 String key = call_args[2];
                 Variant def_val = (call_args.size() >= 4) ? call_args[3] : Variant();
                 
                 Ref<ConfigFile> cfg;
                 cfg.instantiate();
                 String path = "user://vb_settings.cfg";
                 if (cfg->load(path) == OK) {
                     String real_section = app + "/" + section;
                     return cfg->get_value(real_section, key, def_val);
                 }
                 return def_val;
             }
             
             // Database Functions
             if (func_name == "OpenDatabase" && call_args.size() == 1) {
                 String path = call_args[0];
                 if (!path.begins_with("res://") && !path.begins_with("user://")) path = "user://" + path;
                 
                 Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
                 if (f.is_valid()) {
                     Ref<JSON> json;
                     json.instantiate();
                     if (json->parse(f->get_as_text()) == OK) return json->get_data();
                     else raise_error("JSON Parse Error in database: " + path);
                 } else {
                     raise_error("Database file not found: " + path);
                 }
                 return Dictionary(); 
             }
             
             // InputBox — uses native OS dialog (zenity/kdialog)
             if (func_name == "InputBox") {
                 String prompt = (call_args.size() > 0) ? String(call_args[0]) : String("");
                 String title  = (call_args.size() > 1) ? String(call_args[1]) : String("VisualGasic");
                 String def    = (call_args.size() > 2) ? String(call_args[2]) : String("");
                 return VisualGasicBuiltins::native_input_box(prompt, title, def);
             }
         }
         return Variant();
    }

    // Lambda expression: return a callable Dictionary wrapping the AST node
    if (expr->type == ExpressionNode::LAMBDA) {
        LambdaNode* lam = (LambdaNode*)expr;
        Dictionary lambda_obj;
        lambda_obj["__vg_lambda"] = true;
        lambda_obj["__vg_is_arrow"] = lam->is_arrow;
        Array param_names;
        for (int i = 0; i < lam->parameters.size(); i++) {
            param_names.push_back(lam->parameters[i].name);
        }
        lambda_obj["__vg_params"] = param_names;
        lambda_obj["__vg_ast_ptr"] = (uint64_t)lam;
        // Snapshot the enclosing procedure's locals so the lambda still sees
        // them after that procedure returns (matches the bytecode compiler).
        if (current_sub && current_sub->name != "__lambda") {
            const Vector<String> &sub_locals = get_ast_await_info(current_sub).locals;
            Dictionary captures;
            for (const String &lname : sub_locals) {
                if (lname == current_sub->name || param_names.has(lname) || captures.has(lname)) continue;
                if (variables.has(lname)) captures[lname] = variables[lname];
            }
            if (!captures.is_empty()) lambda_obj["__vg_captures"] = captures;
        }
        return lambda_obj;
    }

    // Optional chaining ?. — returns Nil if base is null
    if (expr->type == ExpressionNode::OPTIONAL_ACCESS) {
        OptionalAccessExpression* oa = (OptionalAccessExpression*)expr;
        Variant base = evaluate_expression(oa->object_expression);
        if (base.get_type() == Variant::NIL) return Variant();
        // Behave like normal member access
        if (base.get_type() == Variant::DICTIONARY) {
            Dictionary d = base;
            if (d.has(oa->member_name)) return d[oa->member_name];
            return record_member_ci(d, oa->member_name);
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

    if (expr->type == ExpressionNode::EXPRESSION_CALL) {
        CallExpression* call = (CallExpression*)expr;

        if (!call->base_object && scalar_decl_hides_procedure(call->method_name)) {
            raise_error("Ambiguous name detected: " + call->method_name + ". A local variable or parameter hides this Sub or Function.", 328);
            return Variant();
        }

		// Resolve local indexing before builtins such as Keys() and Values().
		Variant _expr_var;
		bool _expr_has_var = false;
		if (!call->base_object && !procedure_call_preferred(call->method_name)) {
			if (variables.has(call->method_name)) {
				_expr_var = variables[call->method_name];
				_expr_has_var = true;
			} else {
				Array names = variables.keys();
				for (int i = 0; i < names.size(); i++) {
					String name = names[i];
					if (name.nocasecmp_to(call->method_name) == 0) {
						_expr_var = variables[names[i]];
						_expr_has_var = true;
						break;
					}
				}
			}
		}
		const bool local_indexing = _expr_has_var &&
				(_expr_var.get_type() == Variant::ARRAY || _expr_var.get_type() == Variant::DICTIONARY ||
				(_expr_var.get_type() >= Variant::PACKED_BYTE_ARRAY && _expr_var.get_type() <= Variant::PACKED_COLOR_ARRAY));

        // Evaluate each argument once, in source order. Builtins see that order
        // and win when they handle the call — names are not rejected first, and
        // a same-named user Sub must not reorder values before the builtin probe.
        // (The old probe evaluated here and then again after a miss.)
        Vector<ExpressionNode *> eval_args = call->arguments;
        Vector<String> eval_names = call->argument_names;
        bool any_named = false;
        for (int ni = 0; ni < eval_names.size(); ni++) {
            if (!eval_names[ni].is_empty()) {
                any_named = true;
                break;
            }
        }

        Array call_args;
        // Parallel lvalues. Named bind permutes this with call_args so ByRef
        // write-back does not use source order after the values were rebound.
        // Indexed lvalues are frozen here, once, keyed by the original node so
        // the permutation still finds them.
        Vector<ExpressionNode *> wb_args = eval_args;
        VGByRefFrozenArgs byref_frozen;
        for(int i=0; i<eval_args.size(); i++) {
            // Check for null argument from parser errors
            if (!eval_args[i]) {
                raise_error("Incomplete function call: missing argument");
                return Variant();
            }
            ExpressionNode *frozen = freeze_byref_lvalue(eval_args[i]);
            byref_frozen.keep(eval_args[i], frozen);
            call_args.push_back(evaluate_expression(frozen ? frozen : eval_args[i]));
        }

        // Bare expression builtins only (Map/Filter/… and owner GetParent/GetTree).
        // With an explicit receiver, owner builtins must not steal the call —
        // `child.GetParent()` must dispatch on `child`, not the script owner.
        // call_builtin_expr must not re-evaluate call->arguments.
        if (!call->base_object && !local_indexing) {
            bool _bg_handled = false;
            Variant _bg_res = VisualGasicBuiltins::call_builtin_expr(this, call, call_args, _bg_handled);
            if (_bg_handled) {
                return _bg_res;
            }
        }

        // Builtin declined. Bind already-evaluated values onto the user/import
        // Sub. Do not evaluate the expressions again.
        if (!call->base_object && any_named) {
            SubDefinition *named_target = nullptr;
            if (script.is_valid() && script->ast_root) {
                SubDefinition *first = nullptr;
                for (int si = 0; si < script->ast_root->subs.size(); si++) {
                    SubDefinition *cand = script->ast_root->subs[si];
                    if (!cand || cand->name.nocasecmp_to(call->method_name) != 0) {
                        continue;
                    }
                    if (!first) {
                        first = cand;
                    }
                    if (cand->parameters.size() == call_args.size()) {
                        named_target = cand;
                        break;
                    }
                }
                if (!named_target) {
                    named_target = first;
                }
            }
            if (!named_target) {
                named_target = find_imported_sub(call->method_name, call_args.size());
            }
            String named_err;
            if (!reorder_named_values_onto(named_target, call_args, eval_names, &named_err, &wb_args)) {
                raise_error(named_err.is_empty() ? String("Named argument error in " + call->method_name) : named_err);
                return Variant();
            }
            // Old AST retried the builtin cascade after reorder. Values only.
            if (!local_indexing) {
                bool _bg2 = false;
                Variant _bg2_res = VisualGasicBuiltins::call_builtin_expr(this, call, call_args, _bg2);
                if (_bg2) {
                    return _bg2_res;
                }
            }
        }

        if (call->method_name.nocasecmp_to("CreateNode") == 0) {
             // Debug 
             // UtilityFunctions::print("DEBUG: Handling Call: ", call->method_name);
        }
        
        // GetNode("path") - Godot node path lookup
        if (call->method_name.nocasecmp_to("GetNode") == 0 && call_args.size() == 1) {
            Variant base;
            if (call->base_object) {
                base = evaluate_expression(call->base_object);
            }
            Variant gn_ret;
            if (VGGodotOwnerBuiltins::try_resolve_node_on_base(this, base, call->method_name, call_args, gn_ret)) {
                return gn_ret;
            }
            if (!call->base_object && owner) {
                Node *resolve_from = Object::cast_to<Node>(owner);
                if (resolve_from && resolve_from->is_inside_tree()) {
                    return resolve_from->get_node_or_null(NodePath(String(call_args[0])));
                }
            }
            return Variant();
        }

        if (call->method_name.nocasecmp_to("Vector2") == 0 && call_args.size() == 2) {
             return Vector2(call_args[0], call_args[1]);
        }
        // Handle all Godot type constructors (Vector2i, Rect2i, Vector3i, Color, etc.)
        if (is_godot_type_constructor(call->method_name)) {
            if (call->method_name.nocasecmp_to("Vector2i") == 0 || call->method_name.nocasecmp_to("Vector2") == 0) {
                UtilityFunctions::print("[EXPR_CALL_HANDLER] Constructing: " + call->method_name + " with " + String::num_int64(call_args.size()) + " args");
            }
            Variant result = construct_godot_type(call->method_name, call_args);
            if (call->method_name.nocasecmp_to("Vector2i") == 0 || call->method_name.nocasecmp_to("Vector2") == 0) {
                UtilityFunctions::print("[EXPR_CALL_HANDLER] Result: " + UtilityFunctions::var_to_str(result));
            }
            return result;
        }
        if (call->method_name.nocasecmp_to("TweenProperty") == 0 && call_args.size() == 4) {
             Object *obj = call_args[0];
             String prop = call_args[1];
             Variant final_val = call_args[2];
             double duration = call_args[3];
             if (obj && owner) {
                  Node *n = Object::cast_to<Node>(owner);
                  if (n) {
                       Ref<Tween> t = n->create_tween();
                       t->tween_property(obj, NodePath(prop), final_val, duration);
                       return t;
                  }
             }
             return Variant();
        }

        if (call->base_object) {
            // If base is a simple variable (eg. Clipboard) let builtins handle it first
            if (call->base_object->type == ExpressionNode::VARIABLE) {
                String var_name = ((VariableNode*)call->base_object)->name;
                Variant br;
                if (VisualGasicBuiltins::call_builtin_for_base_variable(this, var_name, call->method_name, call_args, br)) {
                    return br;
                }
                // Cross-module qualified call: ModuleName.SubName(args) (v4.3.0)
                if (module_registry.has(var_name)) {
                    SubDefinition* mod_sub = find_sub_in_module(var_name, call->method_name, call_args.size());
                    if (mod_sub) {
                        bool found = false;
                        Variant ret = call_internal(mod_sub->name, call_args, found);
                        if (found) {
                            return ret;
                        }
                    }
                }
                // ClassName.new() — GDScript-style static constructor
                // e.g. Label.new(), MeshInstance3D.new(), StandardMaterial3D.new()
                // Resolve VB aliases first so Timer.new() matches bytecode VGTimer.
                String declared_base;
                if (call->method_name.nocasecmp_to("new") == 0 &&
                        (!declared_variable_key(var_name, declared_base) ||
                                (ClassDB::class_exists(var_name) &&
                                        !VisualGasicBuiltins::can_construct(variables[declared_base])))) {
                    const String resolved_new = vg_resolve_classdb_alias(var_name);
                    const String new_class = resolved_new.is_empty() ? var_name : resolved_new;
                    if (ClassDB::class_exists(new_class)) {
                        if (ClassDB::can_instantiate(new_class)) {
                            Variant inst = ClassDB::instantiate(new_class);
                            if (inst.get_type() == Variant::OBJECT) {
                                return inst;
                            }
                        }
                        return Variant();
                    }
                }
                // Only treat `var_name` as a bare class-facade reference (e.g.
                // calling System.Foo() without ever Dim'ing a System variable)
                // when it is NOT already bound to a real instantiated object.
                // Without this guard, any variable whose NAME happens to
                // case-insensitively match one of these aliases (e.g.
                // `Dim ecs As New VGEcs`, `Dim gpu As New VGGpu`) had its
                // instance method calls hijacked into a static ClassDB call
                // before ever reaching the real object below — breaking every
                // non-static instance method (e.g. VGEcs.CreateEntity) with
                // "Method is not static".
                Variant class_static_ret;
                if (vg_try_classdb_static_only(var_name, call->method_name, call_args, class_static_ret)) {
                    return class_static_ret;
                }
                bool var_is_real_object = variables.has(var_name) &&
                    ((Variant)variables[var_name]).get_type() == Variant::OBJECT;
                if (!var_is_real_object && !variables.has(var_name)) {
                    const String resolved_class = vg_resolve_classdb_alias(var_name);
                    const String static_name = resolved_class.is_empty() ? var_name : resolved_class;
                    Variant static_ret;
                    if (vg_try_classdb_static_method(static_name, call->method_name, call_args, static_ret)) {
                        return static_ret;
                    }
                }
				Variant enum_ret;
				if (try_call_enum_method(var_name, call->method_name, call_args, enum_ret)) {
					return enum_ret;
				}
            }

            Variant base = evaluate_expression(call->base_object);

            Variant br;
            if (VisualGasicBuiltins::call_builtin_for_base_variant(this, base, call->method_name, call_args, br)) {
                return br;
            }

            // VG class instance method call (object ID is an integer)
            if (base.get_type() == Variant::INT) {
                int obj_id = (int)base;
                if (object_instances.has(obj_id)) {
                    // Disambiguate `obj.FieldName(args)` — VB6-style array/
                    // buffer-indexed FIELD access on another object (e.g.
                    // `Mem.ColorRAM(index)`) — from a genuine method call.
                    // Mirrors the bare (self) `FieldName(args)` disambiguation
                    // above (`variables.has(call->method_name)` + is_array/
                    // is_packed/DICTIONARY/OBJECT-with-PeekByte checks), which
                    // only covers the CURRENT object's own fields via
                    // `variables`. A cross-object qualified access has no
                    // equivalent in `variables`, so without this check it
                    // always fell through straight to call_object_method(),
                    // which then failed with "Method '<FieldName>' not found"
                    // for any indexed field access on another object.
                    Dictionary obj_data = object_instances[obj_id];
                    String field_key;
                    if (obj_data.has(call->method_name)) {
                        field_key = call->method_name;
                    } else {
                        Array _ok = obj_data.keys();
                        for (int _oi = 0; _oi < _ok.size(); _oi++) {
                            String _okn = _ok[_oi];
                            if (!_okn.begins_with("__") && _okn.nocasecmp_to(call->method_name) == 0) {
                                field_key = _okn;
                                break;
                            }
                        }
                    }
                    if (!field_key.is_empty()) {
                        String class_name = obj_data.get("__class__", String());
                        ClassDefinition* cls_for_check = get_class_def(class_name);
                        SubDefinition* method_check = cls_for_check ? find_method_in_hierarchy(cls_for_check, call->method_name, call_args.size()) : nullptr;
                        if (!method_check) {
                            Variant fv = obj_data[field_key];
                            bool f_is_array = (fv.get_type() == Variant::ARRAY);
                            bool f_is_packed = (fv.get_type() >= Variant::PACKED_BYTE_ARRAY && fv.get_type() <= Variant::PACKED_COLOR_ARRAY);
                            if (f_is_array && call_args.size() >= 1) {
                                Variant current = fv;
                                bool fail = false;
                                for (int i = 0; i < call_args.size(); i++) {
                                    if (current.get_type() != Variant::ARRAY) { fail = true; break; }
                                    Array arr = current;
                                    int idx = call_args[i];
                                    if (idx >= 0 && idx < arr.size()) {
                                        current = arr[idx];
                                    } else {
                                        raise_error("Array subscript out of range", 9);
                                        return Variant();
                                    }
                                }
                                if (!fail) return current;
                            } else if (f_is_packed && call_args.size() == 1) {
                                int idx = call_args[0];
                                bool valid = false, oob = false;
                                Variant res = fv.get_indexed(idx, valid, oob);
                                if (oob) {
                                    raise_error("Array subscript out of range", 9);
                                    return Variant();
                                }
                                if (valid) return res;
                            } else if (fv.get_type() == Variant::DICTIONARY && call_args.size() == 1) {
                                Dictionary d = fv;
                                Variant key = vg_dictionary_key(call_args[0]);
                                if (d.has(key)) return d[key];
                                return Variant();
                            } else if (fv.get_type() == Variant::OBJECT) {
                                Object* fobj = fv;
                                if (fobj && call_args.size() == 1 && fobj->has_method("PeekByte")) {
                                    return fobj->call("PeekByte", call_args[0]);
                                }
                            }
                        }
                    }
                    return call_object_method(obj_id, call->method_name, call_args);
                }
            }

            // Fallback: object method call (try queued canvas, direct, snake_case, VG script)
            if (base.get_type() == Variant::OBJECT) {
                Object* obj = base;
                if (obj) {
                    Variant canvas_ret;
                    if (try_vg_vector_canvas_call(obj, call->method_name, call_args, canvas_ret)) {
                        return canvas_ret;
                    }
                    {
                        Variant virt_ret;
                        if (call_vg_engine_virtual(obj, call->method_name, call_args, virt_ret)) {
                            return virt_ret;
                        }
                    }
                    {
                        Variant vg_static_ret;
                        if (Object::cast_to<VisualGasicScript>(obj) &&
                                try_call_vg_owner_method(obj, call->method_name, call_args, vg_static_ret)) {
                            return vg_static_ret;
                        }
                    }
                    if (obj->has_method(call->method_name)) {
                        return obj->callv(call->method_name, call_args);
                    }
                    String snake = call->method_name.to_snake_case();
                    if (obj->has_method(snake)) {
                        return obj->callv(snake, call_args);
                    }
                    Variant vg_ret;
                    if (try_call_vg_owner_method(obj, call->method_name, call_args, vg_ret)) {
                        return vg_ret;
                    }
                }
            }

             // Fallback for Variant types (Structs like Rect2, Vector2, etc.)
             if (base.get_type() != Variant::OBJECT && base.get_type() != Variant::NIL) {
                 // VB/C# ToString() — Godot Variant structs expose stringify(), not a
                 // bound to_string method (Vector2.has_method("to_string") is false).
                 if (call_args.is_empty() && call->method_name.nocasecmp_to("ToString") == 0) {
                     return base.stringify();
                 }
                 String method_to_call = VisualGasicBuiltins::resolve_variant_method_name(base, call->method_name);
                 
                 if (!method_to_call.is_empty()) {
                     GDExtensionCallError err;
                     Variant res;
                     
                     // Helper to manage arguments pointers
                     // We need to copy arguments to a stable container to take their addresses
                     Vector<Variant> args_store;
                     args_store.resize(call_args.size());
                     Variant *args_w = args_store.ptrw();

                     Vector<const Variant*> arg_ptrs;
                     arg_ptrs.resize(call_args.size());
                     const Variant **ptrs_w = arg_ptrs.ptrw();
                     
                     for(int i=0; i<call_args.size(); i++) {
                         args_w[i] = call_args[i];
                         ptrs_w[i] = &args_w[i];
                     }
                     
                     base.callp(method_to_call, ptrs_w, call_args.size(), res, err);
                     return res;
                 }
             }

            if (call_args.size() == 1) {
                Variant indexed;
                if (try_property_index_get(base, call->method_name, call_args[0], indexed)) {
                    return indexed;
                }
            }

            // If we got here, the base_object was evaluated but the method
            // could not be dispatched — either base was Nil (null object
            // reference) or the object didn't have the requested method.
            if (base.get_type() == Variant::NIL) {
                String base_name = (call->base_object->type == ExpressionNode::VARIABLE)
                    ? ((VariableNode*)call->base_object)->name : String("<expression>");
                raise_error("Object variable '" + base_name + "' is Nothing (null) — cannot call ." + call->method_name);
            } else {
                raise_error("Object does not support method '" + call->method_name + "'");
            }
            return Variant();
        }

        // Check if it is an array access
        if (_expr_has_var) {
            Variant v = _expr_var;
            bool is_array = (v.get_type() == Variant::ARRAY);
            bool is_packed = (v.get_type() >= Variant::PACKED_BYTE_ARRAY && v.get_type() <= Variant::PACKED_COLOR_ARRAY); // Range check for packed arrays?
            
            if (is_array) {
                // Multidimensional Read (Recursive for generic Array)
                Variant current = v;
                bool fail = false;
                for(int i=0; i<call_args.size(); i++) {
                    if (current.get_type() != Variant::ARRAY) {
                         fail = true; break;
                    }
                    Array arr = current;
                    int idx = call_args[i];
                    if (idx >= 0 && idx < arr.size()) {
                        current = arr[idx];
                    } else {
                        raise_error("Array subscript out of range", 9);
                        return Variant();
                    }
                }
                if (!fail) {
                    return current;
                }
            } else if (is_packed) {
                 // Single dimension access for Packed Arrays usually
                 if (call_args.size() == 1) {
                      int idx = call_args[0];
                      // Use Variant indexing
                      bool valid = false;
                      bool oob = false;
                      Variant res = v.get_indexed(idx, valid, oob);
                      if (oob) {
                          raise_error("Array subscript out of range", 9);
                          return Variant();
                      }
                      if (valid) return res;
                 }
            } else if (v.get_type() == Variant::DICTIONARY) {
                Dictionary d = v;
                // Lambda invocation: myLambda(args...)
                if (d.has("__vg_lambda") && (bool)d["__vg_lambda"]) {
                    return invoke_lambda(d, call_args);
                }
                if (call_args.size() == 1) {
                    Variant key = vg_dictionary_key(call_args[0]);
                    if (d.has(key)) return d[key];
                    return Variant();
                }
            } else if (v.get_type() == Variant::OBJECT) {
                // MemoryBuffer byte-indexing: buf(i) -> buf.PeekByte(i)
                Object* obj = v;
                if (obj && call_args.size() == 1 && obj->has_method("PeekByte")) {
                    return obj->call("PeekByte", call_args[0]);
                }
            }
        }

        // Built-in Connect function
        if (call->method_name == "Connect") {
             if (owner) {
                 if (call_args.size() == 2) {
                     String signal = call_args[0];
                     String method = call_args[1];
                     Callable callable = Callable(owner, method);
                     Error err = owner->connect(signal, callable);
                     return (int)err;
                 } else if (call_args.size() == 3) {
                     Object *source = call_args[0];
                     String signal = call_args[1];
                     String method = call_args[2];
                     if (source) {
                         Callable callable = Callable(owner, method);
                         Error err = source->connect(signal, callable);
                         return (int)err;
                     }
                 }
             }
        }
        if (call->method_name == "Disconnect") {
             if (owner && call_args.size() == 3) {
                 Object *source = call_args[0];
                 String signal = call_args[1];
                 String method = call_args[2];
                 if (source) {
                     Callable callable = Callable(owner, method);
                     if (source->is_connected(signal, callable)) {
                         source->disconnect(signal, callable);
                     }
                     return (int)0;
                 }
             }
        }
        
        // Expression-level builtins (strings, array helpers, file/dir, math, etc.)
        // are delegated to VisualGasicBuiltins::call_builtin_expr /
        // call_builtin_expr_evaluated earlier. This avoids duplicate
        // implementations here and keeps logic centralized.
        if (call->method_name.nocasecmp_to("Shell") == 0 && call_args.size() >= 1) {
             String cmd_line = call_args[0];
             // Parse command line (EXE + Args) VB6 Style
             String exe = "";
             Array args;
             
             int i = 0;
             while(i < cmd_line.length() && cmd_line[i] == ' ') i++;
             
             // Extract Exe
             if (i < cmd_line.length()) {
                 if (cmd_line[i] == '"') {
                     i++; // skip quote
                     while(i < cmd_line.length() && cmd_line[i] != '"') {
                         exe += cmd_line[i]; i++;
                     }
                     i++; // skip closing quote
                 } else {
                     while(i < cmd_line.length() && cmd_line[i] != ' ') {
                         exe += cmd_line[i]; i++;
                     }
                 }
             }
             
             // Extract Args
             while(i < cmd_line.length()) {
                  while(i < cmd_line.length() && cmd_line[i] == ' ') i++; 
                  if (i >= cmd_line.length()) break;
                  
                  String arg = "";
                  if (cmd_line[i] == '"') {
                       i++;
                       while(i < cmd_line.length() && cmd_line[i] != '"') {
                            arg += cmd_line[i]; i++;
                       }
                       i++;
                  } else {
                       while(i < cmd_line.length() && cmd_line[i] != ' ') {
                            arg += cmd_line[i]; i++;
                       }
                  }
                  args.push_back(arg);
             }
             
             return OS::get_singleton()->execute(exe, args);
        }

        // --- New Helpers ---
        if (call->method_name.nocasecmp_to("Sleep") == 0 && call_args.size() == 1) {
             int ms = (int)call_args[0];
             OS::get_singleton()->delay_msec(ms);
             return Variant();
        }
        if (call->method_name.nocasecmp_to("TypeName") == 0 && call_args.size() == 1) {
             Variant v = call_args[0];
             switch(v.get_type()) {
                 case Variant::NIL: return "Nothing";
                 case Variant::BOOL: return "Boolean";
                 case Variant::INT: return "Integer";
                 case Variant::FLOAT: return "Double";
                 case Variant::STRING: return "String";
                 case Variant::VECTOR2: return "Vector2";
                 case Variant::VECTOR3: return "Vector3";
                 case Variant::COLOR: return "Color";
                 case Variant::OBJECT: {
                     Object *obj = v;
                     if (obj) return obj->get_class();
                     return "Nothing";
                 } 
                 case Variant::DICTIONARY: return "Dictionary";
                 case Variant::ARRAY: return "Array";
                 default: return "Object"; // Simplified
             }
        }
        if (call->method_name.nocasecmp_to("IsNumeric") == 0 && call_args.size() == 1) {
             Variant v = call_args[0];
             if (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT) return true;
             if (v.get_type() == Variant::STRING) {
                 int64_t radix = 0;
                 return String(v).is_valid_float() || vb_parse_radix_string(v, radix);
             }
             return false;
        }
        if (call->method_name.nocasecmp_to("IsObject") == 0 && call_args.size() == 1) {
             return call_args[0].get_type() == Variant::OBJECT || call_args[0].get_type() == Variant::NIL; 
        }
        if (call->method_name.nocasecmp_to("IsInstanceValid") == 0 && call_args.size() == 1) {
             Variant v = call_args[0];
             if (v.get_type() != Variant::OBJECT) {
                 return false;
             }
             return v.get_validated_object() != nullptr;
        }
        if ((call->method_name.nocasecmp_to("PushError") == 0 || call->method_name.nocasecmp_to("push_error") == 0) && call_args.size() >= 1) {
             String message;
             for (int i = 0; i < call_args.size(); i++) {
                 if (i > 0) {
                     message += " ";
                 }
                 message += String(call_args[i]);
             }
             UtilityFunctions::push_error(message);
             return Variant();
        }
        if (call->method_name.nocasecmp_to("IsArray") == 0 && call_args.size() == 1) {
             Variant::Type t = call_args[0].get_type();
             return t == Variant::ARRAY || (t >= Variant::PACKED_BYTE_ARRAY && t <= Variant::PACKED_COLOR_ARRAY);
        }
        if (call->method_name.nocasecmp_to("Round") == 0 && call_args.size() >= 1) {
             double val = (double)call_args[0];
             if (call_args.size() > 1) {
                 int digits = (int)call_args[1];
                 double step = pow(10.0, -digits);
                 return Math::snapped(val, step);
             }
             return round(val);
        }
        if (call->method_name.nocasecmp_to("RandRange") == 0 && call_args.size() == 2) {
             float min = (float)call_args[0];
             float max = (float)call_args[1];
             return min + UtilityFunctions::randf() * (max - min);
        }
        if (call->method_name.nocasecmp_to("CInt") == 0 && call_args.size() == 1) return VisualGasicBuiltins::builtin_cint(call_args[0], this);
        if (call->method_name.nocasecmp_to("CDbl") == 0 && call_args.size() == 1) return vb_to_double(call_args[0]);
        if (call->method_name.nocasecmp_to("CBool") == 0 && call_args.size() == 1) return vb_to_bool(call_args[0]);

        // --- GAP FILLERS ---
        if (call->method_name.nocasecmp_to("Lerp") == 0 && call_args.size() == 3) {
             double a = call_args[0];
             double b = call_args[1];
             double t = call_args[2];
             return Math::lerp(a, b, t);
        }
        if (call->method_name.nocasecmp_to("Clamp") == 0 && call_args.size() == 3) {
             double val = call_args[0];
             double min = call_args[1];
             double max = call_args[2];
             return Math::clamp(val, min, max);
        }
        if ((call->method_name.nocasecmp_to("FMod") == 0 || call->method_name.nocasecmp_to("fmod") == 0) && call_args.size() == 2) {
             return ::fmod((double)call_args[0], (double)call_args[1]);
        }
        if (call->method_name.nocasecmp_to("FileLen") == 0 && call_args.size() == 1) {
             String path = call_args[0];
             Ref<FileAccess> fa = FileAccess::open(path, FileAccess::READ);
             if (fa.is_valid()) return fa->get_length();
             return 0;
        }
        if (call->method_name.nocasecmp_to("Dir") == 0) {
             if (call_args.size() >= 1) {
                  // Dir(path, [attr]) - Start Iteration
                  String path = call_args[0];
                  
                  String folder = path.get_base_dir();
                  // If path is just "*.txt", base_dir might be empty, defaulting to valid res:// or user:// root? 
                  // In Godot, empty base dir of relative path depends on context. 
                  // Let's assume absolute paths or relative to res:// if not specified? 
                  // But standard DirAccess::open works with "res://".
                  if (folder.is_empty()) folder = "res://";
                  
                  dir_pattern = path.get_file();
                  if (dir_pattern.is_empty()) dir_pattern = "*"; // Default to all if folder only?
                  
                  current_dir = DirAccess::open(folder);
                  if (current_dir.is_valid()) {
                       current_dir->list_dir_begin(); 
                       String f = current_dir->get_next();
                       while (!f.is_empty()) {
                            if (f != "." && f != ".." && f.matchn(dir_pattern)) {
                                 return f;
                            }
                            f = current_dir->get_next();
                       }
                  }
                  return "";
             } else {
                  // Dir() - Next
                  if (current_dir.is_valid()) {
                       String f = current_dir->get_next();
                       while (!f.is_empty()) {
                            if (f != "." && f != ".." && f.matchn(dir_pattern)) {
                                 return f;
                            }
                            f = current_dir->get_next();
                       }
                  }
                  return "";
             }
        }
        if (call->method_name.nocasecmp_to("MsgBox") == 0 && call_args.size() >= 1) {
             String msg = call_args[0];
             int buttons = 0;
             if (call_args.size() >= 2) buttons = (int)call_args[1];
             String title = "VisualGasic";
             if (call_args.size() >= 3) title = call_args[2];

             // Use native OS dialog — always works, doesn't hang the Godot loop
             int btn_type = buttons & 0x0F;
             return VisualGasicBuiltins::native_msgbox(msg, title, btn_type);
        }

        // Godot Types
        if (call->method_name == "Vector2" && call_args.size() == 2) {
            return Vector2(call_args[0], call_args[1]);
        }
        if (call->method_name == "Vector3" && call_args.size() == 3) {
            return Vector3(call_args[0], call_args[1], call_args[2]);
        }
        if (call->method_name == "Rect2" && call_args.size() == 4) {
            return Rect2(call_args[0], call_args[1], call_args[2], call_args[3]);
        }
        if (call->method_name == "Color") {
            return construct_godot_type("Color", call_args);
        }

        // Math Library
        if (call->method_name == "Sin" && call_args.size() == 1) return UtilityFunctions::sin(call_args[0]);
        if (call->method_name == "Cos" && call_args.size() == 1) return UtilityFunctions::cos(call_args[0]);
        if (call->method_name == "Tan" && call_args.size() == 1) return UtilityFunctions::tan(call_args[0]);
        if (call->method_name == "Log" && call_args.size() == 1) return UtilityFunctions::log(call_args[0]);
        if (call->method_name == "Exp" && call_args.size() == 1) return UtilityFunctions::exp(call_args[0]);
        if (call->method_name == "Atn" && call_args.size() == 1) return UtilityFunctions::atan(call_args[0]); // Atn is ArcTan
        if (call->method_name == "Sqr" && call_args.size() == 1) return UtilityFunctions::sqrt(call_args[0]);
        if (call->method_name == "Abs" && call_args.size() == 1) return UtilityFunctions::abs(call_args[0]);
        if (call->method_name == "Sgn" && call_args.size() == 1) {
             double d = (double)call_args[0];
             if (d > 0) return 1;
             if (d < 0) return -1;
             return 0;
        }
        if (call->method_name == "Int" && call_args.size() == 1) return UtilityFunctions::floor(call_args[0]); // Int usually floors
        if (call->method_name == "Rnd") return UtilityFunctions::randf(); // 0..1
        if (call->method_name.nocasecmp_to("Min") == 0 && call_args.size() == 2) { double a = (double)call_args[0]; double b = (double)call_args[1]; return a < b ? a : b; }
        if (call->method_name.nocasecmp_to("Max") == 0 && call_args.size() == 2) { double a = (double)call_args[0]; double b = (double)call_args[1]; return a > b ? a : b; }
        
        if (call->method_name.nocasecmp_to("EOF") == 0 && call_args.size() == 1) {
            int file_num = (int)call_args[0];
            if (open_files.has(file_num)) {
                 Ref<FileAccess> fa = open_files[file_num];
                 return fa->get_position() >= fa->get_length();
            }
            return true; 
        }

        if (call->method_name.nocasecmp_to("FreeFile") == 0) {
             int start = 1;
             if (call_args.size() > 0) {
                 int range = (int)call_args[0];
                 if (range == 1) start = 256;
             }
             for(int i=start; i < start + 255; i++) {
                 if (!open_files.has(i)) return i;
             }
             raise_error("Too many files open");
             return 0;
        }
        if (call->method_name == "Randomize") {
            UtilityFunctions::randomize();
            return Variant();
        }

        // Date and Time Library
        if (call->method_name == "Now") {
             return Time::get_singleton()->get_datetime_dict_from_system();
        }
        if (call->method_name == "Date") {
             return Time::get_singleton()->get_date_dict_from_system();
        }
        if (call->method_name == "Time") {
             return Time::get_singleton()->get_time_dict_from_system();
        }
        if (call->method_name == "Timer") {
             return VGTimer::timer_function();
        }
        if (call->method_name == "Year" && call_args.size() == 1) {
             Dictionary d = call_args[0];
             if (d.has("year")) return d["year"];
             return 0;
        }
        if (call->method_name == "Month" && call_args.size() == 1) {
             Dictionary d = call_args[0];
             if (d.has("month")) return d["month"];
             return 0;
        }
        if (call->method_name == "Day" && call_args.size() == 1) {
             Dictionary d = call_args[0];
             if (d.has("day")) return d["day"];
             return 0;
        }
        if (call->method_name == "Hour" && call_args.size() == 1) {
             Dictionary d = call_args[0];
             if (d.has("hour")) return d["hour"];
             return 0;
        }
        if (call->method_name == "Minute" && call_args.size() == 1) {
             Dictionary d = call_args[0];
             if (d.has("minute")) return d["minute"];
             return 0;
        }
        if (call->method_name == "Second" && call_args.size() == 1) {
             Dictionary d = call_args[0];
             if (d.has("second")) return d["second"];
             return 0;
        }

		// Godot Integration — shared with bytecode VM via dispatch_expr_compat_call()
		{
			bool _compat_handled = false;
			Variant _compat_res = dispatch_expr_compat_call(call->method_name, call_args, _compat_handled);
			if (_compat_handled) return _compat_res;
		}

        if (call->method_name.nocasecmp_to("Array") == 0) {
            return call_args;
        }

        // Try Internal Call
        bool found = false;
        Variant v_ret = call_internal(call->method_name, call_args, found);
        if (found) {
            // ByRef parameter write-back for expression-level function calls.
            // When a function with ByRef params is called as an expression
            // (e.g. result = DoubleAndReturn(val)), we need to write back
            // modified parameter values to the caller's variables.
            //
            // IMPORTANT: call_internal() already erased the callee's
            // parameter slots from variables[] (see visual_gasic_instance_call.inc)
            // unless the parameter name collided with a pre-existing caller
            // variable — so `variables.has(param.name)` is unreliable here.
            // The correct post-call value is stashed in _last_byref_captures
            // (the same mechanism the STMT_CALL path in
            // visual_gasic_instance_execute.inc uses). Read from there.
            {
                SubDefinition *called_func = nullptr;
                if (script.is_valid() && script->ast_root) {
                    for (int i = 0; i < script->ast_root->subs.size(); i++) {
                        if (script->ast_root->subs[i]->name.nocasecmp_to(call->method_name) == 0) {
                            called_func = script->ast_root->subs[i];
                            break;
                        }
                    }
                }
                if (!called_func) {
                    called_func = find_imported_sub(call->method_name, wb_args.size(), nullptr);
                }
                if (called_func) {
                    int max_params = called_func->parameters.size();
                    int arg_count = wb_args.size();
                    // Copy first. A write-back that still evaluates a call would
                    // replace _last_byref_captures before the next argument.
                    const Vector<Pair<String, Variant>> byref_saved = _last_byref_captures;
                    for (int i = 0; i < max_params && i < arg_count; i++) {
                        const Parameter& param = called_func->parameters[i];
                        if (param.is_by_ref && wb_args[i] && is_byref_writeback_target(wb_args[i])) {
                            for (int j = 0; j < byref_saved.size(); j++) {
                                if (byref_saved[j].first == param.name) {
                                    assign_to_target(byref_frozen.dest(wb_args[i]), byref_saved[j].second);
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            return v_ret;
        }

        if (owner) {
             Variant virt_ret;
             if (call_vg_engine_virtual(owner, call->method_name, call_args, virt_ret)) {
                 return virt_ret;
             }
             if (owner->has_method(call->method_name)) {
                 return owner->callv(call->method_name, call_args);
             }
             String snake = call->method_name.to_snake_case();
             if (owner->has_method(snake)) {
                 return owner->callv(snake, call_args);
             }
        }
        raise_error("Failed to call function " + call->method_name);
        return Variant();
    }
    if (expr->type == ExpressionNode::UNARY_OP) {
        UnaryOpNode* u = (UnaryOpNode*)expr;
        if (u->op.nocasecmp_to("AddressOf") == 0) {
            // Bytecode OP_ADDRESS_OF builds Callable(owner, method). The AST
            // walker used to evaluate the method name as a variable and return
            // Nothing, so SortCustom(AddressOf ...) silently kept the old order.
            if (!u->operand || u->operand->type != ExpressionNode::VARIABLE) {
                raise_error("AddressOf requires a method name");
                return Variant();
            }
            if (!owner) {
                raise_error("AddressOf requires an owner object");
                return Variant();
            }
            return Callable(owner, ((VariableNode*)u->operand)->name);
        }
        Variant val = evaluate_expression(u->operand);
        if (u->op.nocasecmp_to("Not") == 0) {
            return !val.booleanize();
        }
        if (u->op == "-") {
            // Unary Negation
            if (val.get_type() == Variant::INT) {
                return -static_cast<int64_t>(val);
            }
            if (val.get_type() == Variant::FLOAT) {
                return -static_cast<double>(val);
            }
            bool valid;
            Variant res;
            Variant::evaluate(Variant::OP_NEGATE, val, Variant(), res, valid);
            return res;
        }
        return Variant();
    }
    if (expr->type == ExpressionNode::BINARY_OP) {
        BinaryOpNode* bin = (BinaryOpNode*)expr;

        // Check for null operands from parser errors
        if (!bin->left || !bin->right) {
            raise_error("Incomplete binary operation: missing operand for op '" + bin->op + "' (left=" + (bin->left ? "ok" : "NULL") + ", right=" + (bin->right ? "ok" : "NULL") + ")");
            return Variant();
        }

        // Short-circuit operators
        if (bin->op.nocasecmp_to("AndAlso") == 0) {
             Variant l = evaluate_expression(bin->left);
             if (!l.booleanize()) return false;
             return evaluate_expression(bin->right).booleanize();
        }
        if (bin->op.nocasecmp_to("OrElse") == 0) {
             Variant l = evaluate_expression(bin->left);
             if (l.booleanize()) return true;
             return evaluate_expression(bin->right).booleanize();
        }
        // Null coalescing operator ??
        if (bin->op == "??") {
             Variant l = evaluate_expression(bin->left);
             if (l.get_type() != Variant::NIL) return l;
             return evaluate_expression(bin->right);
        }

        // "Is" operator — handle BEFORE evaluating right side to avoid
        // noisy variable lookups when the right side is a Godot class name
        // (e.g. TypeOf input_event Is InputEventMouseMotion).
        if (bin->op.nocasecmp_to("Is") == 0) {
             Variant l = evaluate_expression(bin->left);
             
             // Check if right side is a known Godot class name or Variant/VB type
             // — skip variable evaluation (e.g. TypeOf input_event Is InputEventMouseMotion,
             // TypeOf data Is Dictionary).
             if (bin->right && bin->right->type == ExpressionNode::VARIABLE) {
                 String class_name = ((VariableNode*)bin->right)->name;
                 if (vg_is_type_check_name(class_name)) {
                     return vg_value_matches_type(l, class_name);
                 }
             }
             
             // Normal evaluation for non-class-name right side
             Variant r = evaluate_expression(bin->right);
             
             // Null check: obj Is Nothing
             if (r.get_type() == Variant::NIL) {
                 return (l.get_type() == Variant::NIL || (l.get_type() == Variant::OBJECT && (Object *)l == nullptr));
             }
             
             // String class name (from variable that resolved to a string)
             if (r.get_type() == Variant::STRING) {
                 String class_name = String(r);
                 if (vg_is_type_check_name(class_name)) {
                     return vg_value_matches_type(l, class_name);
                 }
             }
             
             // Reference equality fallback
             bool valid;
             Variant res;
             Variant::evaluate(Variant::OP_EQUAL, l, r, res, valid);
             return res;
        }

        // "IsNot" operator — negated reference equality
        if (bin->op.nocasecmp_to("IsNot") == 0) {
             Variant l = evaluate_expression(bin->left);

             // Check if right side is a known Godot class name or Variant/VB type
             if (bin->right && bin->right->type == ExpressionNode::VARIABLE) {
                 String class_name = ((VariableNode*)bin->right)->name;
                 if (vg_is_type_check_name(class_name)) {
                     return !vg_value_matches_type(l, class_name);
                 }
                 if (ClassDB::class_exists(class_name)) {
                     if (l.get_type() == Variant::OBJECT) {
                         Object* obj = Object::cast_to<Object>(l);
                         if (obj) return !obj->is_class(class_name);
                     }
                     return true;
                 }
                 // "Nothing" keyword — null check
                 if (class_name.nocasecmp_to("Nothing") == 0) {
                     return !(l.get_type() == Variant::NIL || (l.get_type() == Variant::OBJECT && (Object *)l == nullptr));
                 }
             }

             // Normal evaluation for non-class-name right side
             Variant r = evaluate_expression(bin->right);

             // Null check: obj IsNot Nothing
             if (r.get_type() == Variant::NIL) {
                 return !(l.get_type() == Variant::NIL || (l.get_type() == Variant::OBJECT && (Object *)l == nullptr));
             }

             // String class name (from variable that resolved to a string)
             if (l.get_type() == Variant::OBJECT && r.get_type() == Variant::STRING) {
                 String class_name = String(r);
                 if (ClassDB::class_exists(class_name)) {
                     Object* obj = Object::cast_to<Object>(l);
                     if (obj) return !obj->is_class(class_name);
                     return true;
                 }
             }

             // Reference inequality fallback
             bool valid;
             Variant res;
             Variant::evaluate(Variant::OP_NOT_EQUAL, l, r, res, valid);
             return res;
        }

        Variant l = evaluate_expression(bin->left);
        Variant r = evaluate_expression(bin->right);
        
        String op = bin->op;
        Variant result;
        bool valid;
        
        if (op == "&") {
             return vb_display_string(l) + vb_display_string(r);
        }

        if (op == "**" || op == "^") {
             // Power/Exponent
             return UtilityFunctions::pow(l, r);
        }
        if (op == "//") {
             // Floor Division
             double val = (double)l / (double)r;
             return floor(val);
        }
        if (op == "\\") {
             // Integer Division (VB style)
             int64_t li = (int64_t)l;
             int64_t ri = (int64_t)r;
             if (ri == 0) {
                 raise_error("Division by zero", 11);
                 return 0;
             }
             return li / ri;
        }
        if (op.nocasecmp_to("Mod") == 0 || op == "%") {
             // GDScript-style string format: "fmt" % value
             if (l.get_type() == Variant::STRING) {
                 String fmt = l;
                 if (r.get_type() == Variant::ARRAY) {
                     return fmt % r;
                 } else {
                     Array arr;
                     arr.push_back(r);
                     return fmt % arr;
                 }
             }
             // Modulo
             int64_t li = (int64_t)l;
             int64_t ri = (int64_t)r;
             if (ri == 0) {
                 raise_error("Division by zero", 11);
                 return 0;
             }
             return li % ri;
        }

        // Bit-shift operators
        if (op == "<<") {
             return Variant((int64_t)l << (int64_t)r);
        }
        if (op == ">>") {
             return Variant((int64_t)l >> (int64_t)r);
        }
        
        if (op.nocasecmp_to("And") == 0) {
            // VB6: bitwise when both operands are numeric, logical otherwise
            if ((l.get_type() == Variant::INT || l.get_type() == Variant::FLOAT) &&
                (r.get_type() == Variant::INT || r.get_type() == Variant::FLOAT)) {
                return Variant((int64_t)l & (int64_t)r);
            }
            return l.booleanize() && r.booleanize();
        }
        if (op.nocasecmp_to("Or") == 0) {
            if ((l.get_type() == Variant::INT || l.get_type() == Variant::FLOAT) &&
                (r.get_type() == Variant::INT || r.get_type() == Variant::FLOAT)) {
                return Variant((int64_t)l | (int64_t)r);
            }
            return l.booleanize() || r.booleanize();
        }
        if (op.nocasecmp_to("Xor") == 0) {
            if ((l.get_type() == Variant::INT || l.get_type() == Variant::FLOAT) &&
                (r.get_type() == Variant::INT || r.get_type() == Variant::FLOAT)) {
                return Variant((int64_t)l ^ (int64_t)r);
            }
            return l.booleanize() != r.booleanize();
        }
        // VB6 Eqv: logical equivalence (XNOR). Bitwise when numeric, logical otherwise.
        if (op.nocasecmp_to("Eqv") == 0) {
            if ((l.get_type() == Variant::INT || l.get_type() == Variant::FLOAT) &&
                (r.get_type() == Variant::INT || r.get_type() == Variant::FLOAT)) {
                return Variant(~((int64_t)l ^ (int64_t)r)); // bitwise XNOR
            }
            return l.booleanize() == r.booleanize();
        }
        // VB6 Imp: logical implication. Bitwise: (Not A) Or B. Logical: (Not A) Or B.
        if (op.nocasecmp_to("Imp") == 0) {
            if ((l.get_type() == Variant::INT || l.get_type() == Variant::FLOAT) &&
                (r.get_type() == Variant::INT || r.get_type() == Variant::FLOAT)) {
                return Variant(~(int64_t)l | (int64_t)r); // bitwise implication
            }
            return !l.booleanize() || r.booleanize();
        }
        if (op.nocasecmp_to("Like") == 0) {
            // VB6-style Like pattern matching
            // Pattern characters:
            //   ? - matches any single character
            //   * - matches zero or more characters
            //   # - matches any single digit (0-9)
            //   [charlist] - matches any single character in charlist
            //   [!charlist] - matches any single character NOT in charlist
            String value = String(l);
            String pattern = String(r);
            return vb_like_match(value, pattern);
        }
        
        Variant::Operator v_op = Variant::OP_ADD;
        if (op == "+") v_op = Variant::OP_ADD;
        else if (op == "-") v_op = Variant::OP_SUBTRACT;
        else if (op == "*") v_op = Variant::OP_MULTIPLY;
        else if (op == "/") {
            // Vector / Color operands: Godot's component-wise division (same
            // helper as the bytecode VM's OP_DIVIDE).
            if (!vg_is_vb_scalar(l.get_type()) || !vg_is_vb_scalar(r.get_type())) {
                Variant divided;
                if (vg_divide_non_scalar(l, r, divided)) {
                    return divided;
                }
            }
            // Check for division by zero
            double divisor = (double)r;
            if (divisor == 0.0) {
                raise_error("Division by zero", 11);
                return 0.0;
            }
            return (double)l / divisor;
        }
        else if (op == "=") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) == 0;
             }
             v_op = Variant::OP_EQUAL;
        }
        else if (op == "<") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) < 0;
             }
             v_op = Variant::OP_LESS;
        }
        else if (op == ">") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) > 0;
             }
             
             // Explicit numeric comparison to ensure correctness
             if ((l.get_type() == Variant::FLOAT || l.get_type() == Variant::INT) && 
                 (r.get_type() == Variant::FLOAT || r.get_type() == Variant::INT)) {
                  return (double)l > (double)r;
             }
             
             v_op = Variant::OP_GREATER;
             Variant::evaluate(v_op, l, r, result, valid);
             if (!valid && vg_evaluate_vb_numeric(v_op, l, r, result)) {
                 return result;
             }
             return result;
        }
        else if (op == "<=") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) <= 0;
             }
             v_op = Variant::OP_LESS_EQUAL;
        }
        else if (op == ">=") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) >= 0;
             }
             v_op = Variant::OP_GREATER_EQUAL;
        }
        else if (op == "<>") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) != 0;
             }
             v_op = Variant::OP_NOT_EQUAL;
        }
        else if (op == "!=") {
             if (option_compare_text && l.get_type() == Variant::STRING && r.get_type() == Variant::STRING) {
                 return String(l).nocasecmp_to(String(r)) != 0;
             }
             v_op = Variant::OP_NOT_EQUAL;
        }
        
        // Fast numeric path
        if ((l.get_type() == Variant::INT || l.get_type() == Variant::FLOAT) &&
            (r.get_type() == Variant::INT || r.get_type() == Variant::FLOAT)) {
            const bool l_int = l.get_type() == Variant::INT;
            const bool r_int = r.get_type() == Variant::INT;
            if (l_int && r_int) {
                int64_t li = static_cast<int64_t>(l);
                int64_t ri = static_cast<int64_t>(r);
                if (op == "+") return li + ri;
                if (op == "-") return li - ri;
                if (op == "*") return li * ri;
                if (op == "/") return (double)li / (double)ri;
                if (op == "=") return li == ri;
                if (op == "<") return li < ri;
                if (op == ">") return li > ri;
                if (op == "<=") return li <= ri;
                if (op == ">=") return li >= ri;
                if (op == "<>") return li != ri;
                if (op == "!=") return li != ri;
            } else {
                double ld = (double)l;
                double rd = (double)r;
                if (op == "+") return ld + rd;
                if (op == "-") return ld - rd;
                if (op == "*") return ld * rd;
                if (op == "/") return ld / rd;
                if (op == "=") return ld == rd;
                if (op == "<") return ld < rd;
                if (op == ">") return ld > rd;
                if (op == "<=") return ld <= rd;
                if (op == ">=") return ld >= rd;
                if (op == "<>") return ld != rd;
                if (op == "!=") return ld != rd;
            }
        }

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
