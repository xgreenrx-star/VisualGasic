#include "vg_variant_fast.h"
void VisualGasicInstance::debug_hit_procedure_end(int line) {
    if (line <= 0 || !VisualGasicLanguage::is_debug_hook_active()) {
        return;
    }
    Statement end_marker(STMT_PASS);
    end_marker.line = line;
    execute_statement(&end_marker);
}

// Thin Array-based wrapper (kept for the ~15 cold callers: GUI event dispatch,
// evaluate.inc, execute.inc, statement.cpp, the _Change handler).  It copies the
// godot Array into a flat Variant buffer and forwards to the Variant* core.
// These sites are all cold (GUI events / AST fallback), never the tight call
// loops, so the copy is immaterial — the hot bytecode OP_CALL path calls the
// Variant* core directly with a C++-stack SBO and never builds an Array at all.
Variant VisualGasicInstance::call_internal(const String& p_method, const Array& p_args, bool &r_found, const CallResolutionCacheEntry* p_pre_resolved, VMState* p_vm) {
    const int _n = p_args.size();
    constexpr int _WRAP_INLINE = 8;
    Variant _wrap_inline[_WRAP_INLINE];
    Vector<Variant> _wrap_heap;
    Variant* _wp = _wrap_inline;
    if (_n > _WRAP_INLINE) { _wrap_heap.resize(_n); _wp = _wrap_heap.ptrw(); }
    for (int _i = 0; _i < _n; _i++) _wp[_i] = p_args[_i];
    return call_internal(p_method, _wp, _n, r_found, p_pre_resolved, p_vm);
}

Variant VisualGasicInstance::call_internal(const String& p_method, const Variant* p_args, int p_arg_count, bool &r_found, const CallResolutionCacheEntry* p_pre_resolved, VMState* p_vm) {
    r_found = false;
    {
        Variant replay_ret;
        bool replay_found = false;
        if (try_replay_ast_call(replay_ret, replay_found)) {
            r_found = replay_found;
            return replay_ret;
        }
    }
    if (!script.is_valid() || !script->ast_root) return Variant();
	if (refresh_script_caches()) {
		p_pre_resolved = nullptr;
	}

    // `Declare Function` FFI dispatch.  Most scripts declare nothing, so skip
    // the to_lower() temporary (one per call) when the table is empty.
    if (!declared_functions.is_empty()) {
        const String _ffi_key = p_method.to_lower();
        if (declared_functions.has(_ffi_key)) {
            DeclareStatement* decl = (DeclareStatement*)(int64_t)declared_functions[_ffi_key];
            if (decl) {
                Array ffi_args;
                ffi_args.resize(p_arg_count);
                for (int _fi = 0; _fi < p_arg_count; _fi++) {
                    ffi_args[_fi] = p_args[_fi];
                }
                r_found = true;
                return call_ffi_function(decl, ffi_args);
            }
        }
    }

    // Block runtime methods in editor mode.  is_editor_hint() is fixed for
    // the lifetime of the process, so resolve the engine ptrcall once.
    static const bool _vg_editor_hint = Engine::get_singleton()->is_editor_hint();
    if (_vg_editor_hint) {
        String method_lower = p_method.to_lower();
        if (method_lower == "_ready" || method_lower == "_process" || 
            method_lower == "_physics_process" || method_lower == "_input" ||
            method_lower == "_unhandled_input" || method_lower == "_enter_tree" ||
            method_lower == "_exit_tree") {
            r_found = true; // Pretend we handled it to prevent errors
            return Variant();
        }
    }

    SubDefinition *func = nullptr;
    ImportedModule* owning_module = nullptr;
    BytecodeChunk *chunk_for_locals = nullptr;
    int call_arg_count = p_arg_count;

    // ── Call-site resolution cache (v6.0 perf, Jul 2026) ──
    // Resolving the callee used to be a full linear rescan of every module-level
    // Sub (twice — once for arity matching, once for overload-mangling) plus a
    // bytecode-chunk lookup, ALL repeated on every single call regardless of how
    // many times the exact same (name, arg count) pair had already been resolved.
    // The result is 100% deterministic for a given (name, arg count) for the
    // lifetime of this instance's AST, so cache it. This does NOT change the
    // saved_locals/argument-binding work below (still done per-call) — only the
    // "which function/bytecode-chunk is this?" resolution step.
    // ── VM-threaded pre-resolution fast path (Part I, v6.0 perf) ──
    // The bytecode OP_CALL handler memoizes the resolution for each immutable
    // call site and threads it here, letting a hot loop's repeated calls skip
    // the p_method.to_lower() + "name#argc" concat + the _call_resolution_cache
    // string-key probe below entirely (String::to_lower was ~12.7% of call-heavy
    // runtime, per perf, once fast_params engaged).  Mirrors the cache-hit branch
    // exactly; only ever set for module-level resolutions (never class siblings),
    // preserving the module-takes-precedence order below.
    // Source file for the callee's debug frame / debug_bc_source_file.
    // Derived once per resolution (cached in CallResolutionCacheEntry); the
    // scan over every imported module's subs used to run on every call.
    // Held by pointer: the hot pre-resolved path points into the cache entry
    // (only read before the callee runs, so no nested call can move it), and
    // a plain `String` here cost a construct + copy + destroy engine call
    // per call for a value that is empty for every same-script callee.
    static const String _vg_empty_import_src;
    const String *import_src_for_debug_p = &_vg_empty_import_src;
    vgfast::OptString import_src_local;   // only the cache-miss branch fills it
    auto derive_debug_source = [&](SubDefinition *f, ImportedModule *om) -> String {
        if (om && !om->full_path.is_empty()) {
            return om->full_path;
        }
        if (!f) {
            return String();
        }
        for (int mi = 0; mi < imported_modules.size(); mi++) {
            ModuleNode *mast = imported_modules[mi].ast;
            if (!mast) {
                continue;
            }
            for (int si = 0; si < mast->subs.size(); si++) {
                if (mast->subs[si] == f) {
                    return imported_modules[mi].full_path;
                }
            }
        }
        return f->source_file;
    };
    if (p_pre_resolved && p_pre_resolved->resolved) {
        func = p_pre_resolved->func;
        owning_module = (p_pre_resolved->owning_module_index >= 0)
                        ? &imported_modules.write[p_pre_resolved->owning_module_index] : nullptr;
        chunk_for_locals = p_pre_resolved->chunk_for_locals;
        import_src_for_debug_p = &p_pre_resolved->debug_source;
    } else {
    String _res_key = p_method.to_lower() + "#" + String::num_int64(call_arg_count);
    if (_call_resolution_cache.has(_res_key)) {
        const CallResolutionCacheEntry &_cached = _call_resolution_cache[_res_key];
        if (_cached.resolved) {
            func = _cached.func;
            owning_module = (_cached.owning_module_index >= 0) ? &imported_modules.write[_cached.owning_module_index] : nullptr;
            chunk_for_locals = _cached.chunk_for_locals;
            import_src_local.set_copy(_cached.debug_source);
            import_src_for_debug_p = &import_src_local.get();
        }
        // _cached.resolved == false means "no module/import-level function with
        // this name/arity" — func stays nullptr, falls through to the same-class
        // sibling method check below exactly as an uncached miss would.
    } else {
        SubDefinition *first_match = nullptr;
        for(int i=0; i<script->ast_root->subs.size(); i++) {
            if (script->ast_root->subs[i]->name.nocasecmp_to(p_method) == 0) {
                if (!first_match) first_match = script->ast_root->subs[i];
                int param_count = script->ast_root->subs[i]->parameters.size();
                // Exact param count match
                if (param_count == call_arg_count) {
                    func = script->ast_root->subs[i];
                    break;
                }
                // Optional parameters: check if arg_count falls within [required, total] range
                int required = 0;
                for (int j = 0; j < param_count; j++) {
                    if (!script->ast_root->subs[i]->parameters[j].is_optional &&
                        !script->ast_root->subs[i]->parameters[j].is_param_array)
                        required++;
                }
                bool has_param_array = param_count > 0 && script->ast_root->subs[i]->parameters[param_count - 1].is_param_array;
                if (has_param_array ? (call_arg_count >= required) : (call_arg_count >= required && call_arg_count <= param_count)) {
                    func = script->ast_root->subs[i];
                    break;
                }
            }
        }
        if (!func) func = first_match; // Backward compat: single-overload always matches

        // ── Cross-module function resolution (v4.3.0) ──
        // If the function wasn't found in the current script, search imported modules.
        // v4.4.0: also remember which module the function actually came from, so its
        // bytecode can be compiled/cached against that module's own AST below instead
        // of the calling script's (which would never find it).
        int owning_module_index = -1;
        if (!func && imported_modules.size() > 0) {
            String found_module_name;
            func = find_imported_sub(p_method, call_arg_count, &found_module_name);
            if (func) {
                for (int m = 0; m < imported_modules.size(); m++) {
                    if (imported_modules[m].module_name.nocasecmp_to(found_module_name) == 0) {
                        owning_module = &imported_modules.write[m];
                        owning_module_index = m;
                        break;
                    }
                }
            }
        }

        CallResolutionCacheEntry _new_entry;
        _new_entry.resolved = (func != nullptr);
        if (func) {
            _new_entry.func = func;
            _new_entry.owning_module_index = owning_module_index;
            // v3.7: Use mangled bytecode key for overloaded functions (name$arity)
            // v4.4.0: mangle against the OWNING module's own subs list (main script
            // or an imported module), not always the calling script's ast_root.
            // Part AE (v6.0 perf): bytecode_key lives ONLY here — it is read solely
            // to compute chunk_for_locals below and to populate the cache entry.
            // The pre-resolved and cache-hit fast paths thread chunk_for_locals
            // directly and never read it back, so keeping the String at function
            // scope cost a construct + String::operator= + destruct on EVERY hot
            // call for a value those paths discard.  Sunk here, the hot paths pay
            // nothing; only the once-per-call-site cache-miss branch builds it.
            String bytecode_key;
            const Vector<SubDefinition*>& owner_subs = owning_module ? owning_module->ast->subs : script->ast_root->subs;
            for (int _oi = 0; _oi < owner_subs.size(); _oi++) {
                if (owner_subs[_oi] != func &&
                    owner_subs[_oi]->name.nocasecmp_to(func->name) == 0) {
                    bytecode_key = func->name + "$" + String::num_int64(func->parameters.size());
                    break;
                }
            }
            if (bytecode_key.is_empty()) bytecode_key = func->name;
            _new_entry.bytecode_key = bytecode_key;
            chunk_for_locals = owning_module ? get_bytecode_for_import(*owning_module, bytecode_key)
                                              : get_bytecode_for_sub(bytecode_key);
            _new_entry.chunk_for_locals = chunk_for_locals;
            import_src_local.set_move(derive_debug_source(func, owning_module));
            import_src_for_debug_p = &import_src_local.get();
            _new_entry.debug_source = import_src_local.get();
        }
        _call_resolution_cache[_res_key] = _new_entry;
    }
    }  // end pre-resolution else (Part I)

    // ── Same-class sibling method resolution ──
    // Bare (unqualified) calls made from inside a Class ... End Class method
    // to a SIBLING method of that same class (e.g. Write16 calling Write8
    // without "Me." or a dot-qualified receiver) are NOT module-level Subs,
    // so they'd never be found above — that list only ever holds the
    // top-level script's own Subs/Functions. Route through the class's own
    // method table instead when we're currently executing inside a class
    // instance's method (current_object_id set by execute_class_method()).
    if (!func && current_object_id != -1 && object_instances.has(current_object_id)) {
        Dictionary obj_data = object_instances[current_object_id];
        String class_name = obj_data.get("__class__", String());
        ClassDefinition* cls = get_class_def(class_name);
        if (cls) {
            SubDefinition* sibling = find_method_in_hierarchy(cls, p_method, call_arg_count);
            if (sibling) {
                r_found = true;
                Array _oa;
                _oa.resize(p_arg_count);
                for (int _i = 0; _i < p_arg_count; _i++) _oa[_i] = p_args[_i];
                return call_object_method(current_object_id, p_method, _oa);
            }
        }
    }
    
    if (!func) return Variant();
    if (current_sub && current_sub->is_static_method && !func->is_static_method) {
        raise_error("Static method cannot call instance method '" + func->name + "'");
        r_found = true;
        return Variant();
    }
    r_found = true;

    // Save Context
    SubDefinition* prev_sub = current_sub;
    int prev_jump = jump_target;
    int prev_stmt_index = ast_stmt_index;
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
    ErrorStateSnapshot prev_error;
    prev_error.capture(error_state);
    // The resolved callee's source file (see import_src_for_debug_p above).
    const String &import_src_for_debug = *import_src_for_debug_p;
    // VB6: the caller's On Error Resume Next / GoTo also covers errors raised
    // inside this callee (they propagate back on return).  Count it as an
    // enclosing handler so raise_error() logs such errors as handled.
    struct HandlerDepthGuard {
        int &ref; int prev;
        HandlerDepthGuard(int &r) : ref(r), prev(r) {}
        ~HandlerDepthGuard() { ref = prev; }
    } _handler_depth_guard(active_try_depth);
    if (prev_error.mode == ErrorState::RESUME_NEXT || prev_error.mode == ErrorState::GOTO_LABEL) {
        active_try_depth++;
    }
    
    // Save local variables for recursion support.
    // Only save variables the function will define: params, return var, and Dim'd locals.
    // v6.0 perf: use a small Vector<Pair> instead of a heap Dictionary.  The common
    // case saves 0-2 entries, and an empty Vector allocates nothing, so this removes
    // one heap Dictionary construction (+ per-name hash inserts + a keys() Array on
    // restore) from every single call.  The Dictionary's exact-key .has() maps to a
    // case-sensitive linear scan (saved_locals_has); N is tiny (params+locals).
    Vector<Pair<String, Variant>> saved_locals;
    // AST-only bodies (no compiled chunk): every Dim / loop variable name, so
    // callee-introduced locals are erased at exit instead of leaking into
    // module scope (and shadowing owner properties via instance get()).
    Vector<String> ast_only_local_names;
    auto saved_locals_has = [&saved_locals](const String &n) -> bool {
        for (int _i = 0; _i < saved_locals.size(); _i++)
            if (saved_locals[_i].first == n) return true;
        return false;
    };
    // Fast-call convention (v6.0): when the compiled chunk flagged fast_params,
    // the parameters and Function return variable live in dedicated local slots
    // and are NEVER written into the variables[] Dictionary (execute_bytecode's
    // is_fast_slot() skips them even under an active Whenever).  The bytecode
    // VM's per-call `locals` vector already gives them recursion isolation, so
    // there is nothing to save, restore, or erase here — skipping this dict
    // traffic is the bulk of the fast-call win.  Their slots are the leading
    // param_count entries plus return_slot in local_names[], so those indices
    // are skipped in the local_names loops below (save and erase, kept in
    // balance so a same-named module global a param shadows stays untouched).
    const bool use_fast_params = (chunk_for_locals && chunk_for_locals->fast_params);
	// VM exit publishes named locals even when per-opcode synchronization is off.
	// Only compiler scratch slots can skip scope restoration in that mode.
    const bool _sync_locals_to_dict = needs_var_sync;
	auto is_unpublished_scratch = [&](const String &name) {
		return !_sync_locals_to_dict && name.begins_with("__");
	};
    // Save parameters (slot-bound params only reach variables[] when the body
    // publishes its locals for Parallel For / Task.Run workers).
    const bool params_may_hit_dict = !use_fast_params || chunk_for_locals->publishes_locals;
    if (params_may_hit_dict) {
        for(int i=0; i<func->parameters.size(); i++) {
            const String &pname = func->parameters[i].name;
            if (variables.has(pname)) saved_locals.push_back({pname, variables[pname]});
        }
        // Save function return variable
        if (func->type == SubDefinition::TYPE_FUNCTION) {
            if (variables.has(func->name)) saved_locals.push_back({func->name, variables[func->name]});
        }
    }

    // v2.5: Use pre-computed local_names from bytecode instead of walking
    // the AST at runtime.  The compiler already collects every Dim/For/
    // ForEach variable name into BytecodeChunk::local_names, so we can
    // just iterate that flat vector — O(locals) instead of O(AST nodes).
    // (bytecode_key / chunk_for_locals were already resolved — from cache or
    // freshly computed — in the call-site resolution block above.)
    // Declared locals (Dim'd / params / return slot — local_declared[i]) are
    // pure bytecode slots: execute_bytecode neither seeds them from nor
    // flushes them to variables[] (see its Part R / exit-flush rules), so
    // there is nothing to save or erase for them — UNLESS a Whenever is
    // active (needs_var_sync: locals are mirrored into variables[] as they
    // change) or the bytecode bails and the AST walker re-runs the body
    // through variables[].  Both cases set declared_locals_in_dict and take
    // the full save (lazily, before the AST fallback) + erase path.
    bool declared_locals_in_dict = _sync_locals_to_dict ||
            (chunk_for_locals && chunk_for_locals->publishes_locals);
    auto is_declared_slot = [&](int i) -> bool {
        return chunk_for_locals && i < chunk_for_locals->local_declared.size() &&
               chunk_for_locals->local_declared[i] != 0;
    };
    auto save_chunk_locals = [&](bool include_declared) {
        for (int i = 0; i < chunk_for_locals->local_names.size(); i++) {
            // Fast-call slots (params + return) never touch variables[]
            // while bytecode runs; the AST fallback binds them separately
            // (and saves them there).
            if (use_fast_params && (i < chunk_for_locals->param_count || i == chunk_for_locals->return_slot)) {
                continue;
            }
            if (!include_declared && is_declared_slot(i)) {
                continue;
            }
            const String &lname = chunk_for_locals->local_names[i];
            if (!lname.is_empty() && !is_unpublished_scratch(lname) && !saved_locals_has(lname) && variables.has(lname)) {
                saved_locals.push_back({lname, variables[lname]});
            }
        }
    };
    // Implicit (undeclared) locals never reach variables[] from a bytecode run
    // either: execute_bytecode's exit flush is skipped for Sub bodies that do
    // not publish their locals (flush_implicit), so with no Whenever mirroring
    // there is nothing to snapshot — skip the per-call walk over local_names
    // (a begins_with + Dictionary::has per slot).  The AST fallback below
    // flips declared_locals_in_dict and takes the full save lazily.
    const bool skip_local_scope = chunk_for_locals && !declared_locals_in_dict &&
            !chunk_for_locals->publishes_locals;
    if (skip_local_scope) {
        // nothing to save
    } else if (chunk_for_locals) {
        save_chunk_locals(declared_locals_in_dict);
    } else {
        // Fallback: AST-only path (no bytecode compiled for this function).
        // Recursively scan for Dim'd variables in all nested blocks.
        // Loop variables (For / For Each / Oscillate) are only procedure
        // locals when they are NOT module-level Dims: `For Each gItem In …`
        // over a module variable must leave the last element in gItem after
        // the call returns (the bytecode tiers write it via OP_SET_GLOBAL).
        struct DimScanner {
            static bool is_module_var(const ModuleNode *mod, const String &name) {
                if (!mod) return false;
                for (int i = 0; i < mod->variables.size(); i++) {
                    if (mod->variables[i] && mod->variables[i]->name.nocasecmp_to(name) == 0) return true;
                }
                return false;
            }
            static void save_loop_var(const String &name, Vector<Pair<String, Variant>>& vars, const Dictionary& all_vars, const ModuleNode *mod, Vector<String> &names) {
                if (is_module_var(mod, name)) return;
                names.push_back(name);
                if (all_vars.has(name))
                    vars.push_back({name, all_vars[name]});
            }
            static void scan(const Vector<Statement*>& stmts, Vector<Pair<String, Variant>>& vars, const Dictionary& all_vars, const ModuleNode *mod, Vector<String> &names) {
                for(int i=0; i<stmts.size(); i++) {
                    if (!stmts[i]) continue;
                    if (stmts[i]->type == STMT_DIM) {
                        DimStatement* ds = (DimStatement*)stmts[i];
                        names.push_back(ds->variable_name);
                        if (all_vars.has(ds->variable_name))
                            vars.push_back({ds->variable_name, all_vars[ds->variable_name]});
                    } else if (stmts[i]->type == STMT_IF) {
                        IfStatement* ifs = (IfStatement*)stmts[i];
                        scan(ifs->then_branch, vars, all_vars, mod, names);
                        scan(ifs->else_branch, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_FOR) {
                        ForStatement* fs = (ForStatement*)stmts[i];
                        save_loop_var(fs->variable_name, vars, all_vars, mod, names);
                        scan(fs->body, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_WHILE) {
                        scan(((WhileStatement*)stmts[i])->body, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_DO) {
                        scan(((DoStatement*)stmts[i])->body, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_FOR_EACH) {
                        ForEachStatement* fes = (ForEachStatement*)stmts[i];
                        save_loop_var(fes->variable_name, vars, all_vars, mod, names);
                        scan(fes->body, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_OSCILLATE) {
                        OscillateStatement* oss = (OscillateStatement*)stmts[i];
                        save_loop_var(oss->variable_name, vars, all_vars, mod, names);
                        scan(oss->body, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_WITH) {
                        scan(((WithStatement*)stmts[i])->body, vars, all_vars, mod, names);
                    } else if (stmts[i]->type == STMT_SELECT) {
                        SelectStatement *ss = (SelectStatement*)stmts[i];
                        for (int c = 0; c < ss->cases.size(); c++) {
                            if (ss->cases[c]) scan(ss->cases[c]->body, vars, all_vars, mod, names);
                        }
                    } else if (stmts[i]->type == STMT_TRY) {
                        TryStatement *ts = (TryStatement*)stmts[i];
                        scan(ts->try_block, vars, all_vars, mod, names);
                        scan(ts->catch_block, vars, all_vars, mod, names);
                        scan(ts->finally_block, vars, all_vars, mod, names);
                    }
                }
            }
        };
        const ModuleNode *scan_module = (owning_module && owning_module->ast) ? owning_module->ast : cached_ast_root;
        DimScanner::scan(func->statements, saved_locals, variables, scan_module, ast_only_local_names);
    }
    
    // Fast-call convention (v6.0): when the compiled chunk flagged fast_params,
    // the parameters and return variable get dedicated local slots (seeded by
    // execute_bytecode from p_fast_args) instead of being written into the
    // variables[] Dictionary — eliminating the per-call insert/lookup/erase that
    // dominates call overhead.  Build the coerced argument values once and reuse
    // them for both the bytecode seed and the (rare) AST fallback binding.
    // (use_fast_params was computed above, before the save loop.)
    // Part T: fast-call argument buffer.  The coerced ByVal arg values (plus the
    // typed return-init) are copied into the callee's leading local slots by
    // execute_bytecode's fast-call seeding BEFORE any nested call runs, so a
    // per-frame buffer suffices.  A small stack array covers the common case
    // (<= FAST_ARGS_INLINE args) and avoids the per-call heap allocation of a
    // godot Vector<Variant> (CowData::resize + Memory::alloc_static were each
    // ~3% of call-heavy runtime); many-arg calls fall back to the heap Vector.
    constexpr int FAST_ARGS_INLINE = 6;
    // Constructed on demand (see vgfast::VariantBuf): a plain Variant[6] paid
    // six engine new_nil + six destroy calls on every call regardless of arity.
    int fast_arg_count = 0;
    const bool use_fast_params_sizing = (chunk_for_locals && chunk_for_locals->fast_params);
    if (use_fast_params_sizing) {
        fast_arg_count = func->parameters.size() + (func->type == SubDefinition::TYPE_FUNCTION ? 1 : 0);
    }
    vgfast::VariantBuf<FAST_ARGS_INLINE> _fast_args(fast_arg_count);
    Variant* fast_arg_values = _fast_args.ptr;
    // Every slot [0, fast_arg_count) is written exactly once below via
    // _fast_args.construct_*; nothing reads a slot before it is constructed.

    // Arguments
    int max_params = func->parameters.size();
    if (use_fast_params) {
        // Every parameter (ByVal/ByRef/Optional/ParamArray, any type) → pure
        // coercion into a flat buffer, no variables[] writes.  The trailing
        // slot (Functions only) carries the typed return init.
        // Precomputed coercion codes (compiler) replace the per-call
        // type_hint.to_lower() + string compares.  Guarded by a size check so a
        // chunk somehow lacking them falls back to the original string path.
        const bool _have_pc = (chunk_for_locals->fast_param_coerce.size() == max_params);
        const Parameter *params_r = func->parameters.ptr();
        for (int i = 0; i < max_params; i++) {
            // ParamArray: collect the remaining arguments into one Array slot.
            // It is always the last parameter.
            if (params_r[i].is_param_array) {
                Array rest;
                for (int k = i; k < p_arg_count; k++) {
                    rest.push_back(p_args[k]);
                }
                _fast_args.construct_copy(i, Variant(rest));
                // Slots after a ParamArray are never written by this loop:
                // construct them NIL so the buffer's destructor stays balanced.
                for (int k = i + 1; k < max_params; k++) {
                    _fast_args.construct_copy(k, Variant());
                }
                break;
            }
            // slots() As Integer: pass the Array through. The element type is
            // not a scalar coercion (fast_param_coerce is 5; this also covers
            // a chunk that still has the element-type code).
            if (params_r[i].is_array) {
                if (i < p_arg_count) {
                    _fast_args.construct_copy(i, p_args[i]);
                } else if (params_r[i].is_optional) {
                    _fast_args.construct_copy(i, copy_optional_default(params_r[i].default_value));
                } else {
                    UtilityFunctions::print("Runtime Error: Argument '", params_r[i].name, "' missing for ", func->name);
                    _fast_args.construct_copy(i, Variant());
                }
                continue;
            }
            // Part AG (v6.0 perf): precomputed-coercion fast path — write the
            // coerced arg STRAIGHT into fast_arg_values[i] instead of routing it
            // through an intermediate `val` Variant.  The old shape
            // (`val = p_args[i]; val = (T)val; fast_arg_values[i] = val;`) cost
            // two extra Variant copy-assigns per arg (copy in + copy out); the
            // direct `fast_arg_values[i] = (T)p_args[i];` is one extract + one
            // typed assign.  Rare paths (no precomputed codes, optional default,
            // missing arg) keep the original val-based path below unchanged.
            if (_have_pc && i < p_arg_count) {
                const Variant& src = p_args[i];
                const Variant::Type st = vgfast::vtype(src);
                switch (chunk_for_locals->fast_param_coerce[i]) {
                    case 1:
                        if (st == Variant::INT) _fast_args.construct_copy(i, src);
                        else _fast_args.construct_copy(i, vb_to_integer(src));
                        break;
                    case 2:
                        if (st == Variant::FLOAT) _fast_args.construct_copy(i, src);
                        else _fast_args.construct_copy(i, Variant(vb_to_double(src)));
                        break;
                    case 3:
                        if (st == Variant::STRING) _fast_args.construct_copy(i, src);
                        else _fast_args.construct_copy(i, Variant(vb_display_string(src)));
                        break;
                    case 4:
                        if (st == Variant::BOOL) _fast_args.construct_copy(i, src);
                        else _fast_args.construct_copy(i, Variant(vb_to_bool(src)));
                        break;
                    default:   // 0/6 = no coercion
                        if (st == Variant::DICTIONARY && !params_r[i].is_by_ref) _fast_args.construct_copy(i, copy_if_record(src));
                        else _fast_args.construct_copy(i, src);
                        break;
                }
                continue;
            }
            const Parameter& param = params_r[i];
            if (i < p_arg_count) {
                Variant val = p_args[i];
                if (!param.type_hint.is_empty()) {
                    String t = param.type_hint.to_lower();
                    if (t == "integer" || t == "long") val = vb_to_integer(val);
                    else if (t == "single" || t == "double") val = vb_to_double(val);
                    else if (t == "string") val = vb_display_string(val);
                    else if (t == "boolean") val = vb_to_bool(val);
                }
                if (!param.is_by_ref) val = copy_if_record(val);
                _fast_args.construct_move(i, std::move(val));
            } else if (param.is_optional) {
                _fast_args.construct_copy(i, copy_optional_default(param.default_value));
            } else {
                UtilityFunctions::print("Runtime Error: Argument '", param.name, "' missing for ", func->name);
                _fast_args.construct_copy(i, Variant());
            }
        }
        if (func->type == SubDefinition::TYPE_FUNCTION) {
            Variant init_val = Variant();
            const int8_t _rc = chunk_for_locals->fast_return_coerce;
            if (_rc >= 0) {
                switch (_rc) {
                    case 1: init_val = (int64_t)0; break;
                    case 2: init_val = 0.0;        break;
                    case 3: init_val = String();   break;
                    case 4: init_val = false;      break;
                    default: break;   // 0 = none
                }
            } else if (!func->return_type.is_empty()) {
                String t = func->return_type.to_lower();
                if (t == "integer" || t == "long") init_val = (int64_t)0;
                else if (t == "single" || t == "double") init_val = 0.0;
                else if (t == "string") init_val = "";
                else if (t == "boolean") init_val = false;
            }
            _fast_args.construct_move(max_params, std::move(init_val));
        }
    } else {
        // Use larger size if params exist, or args exist.
        // Actually we iterate params to define them.
        // Compiler-precomputed coercion codes (same enum as the fast path);
        // the string path below only runs for AST-only Subs with no chunk.
        const bool _have_pc_slow = chunk_for_locals && chunk_for_locals->fast_param_coerce.size() == max_params;
        for(int i=0; i<max_params; i++) {
            Parameter& param = func->parameters.write[i];

            if (param.is_param_array) {
                // ParamArray collects all remaining arguments into an array
                Array rest;
                for(int k=i; k<p_arg_count; k++) {
                    rest.push_back(p_args[k]);
                }
                variables[param.name] = rest;
                break; // ParamArray is always the last argument
            }

            if (i < p_arg_count) {
                Variant val = p_args[i];
                 // Enforce Parameter Type. An array parameter keeps the Array;
                 // `As Integer` on `slots()` is the element type.
                if (param.is_array) {
                    // no scalar coercion
                } else if (_have_pc_slow) {
                    switch (chunk_for_locals->fast_param_coerce[i]) {
                        case 1: val = vb_to_integer(val); break;
                        case 2: val = vb_to_double(val);  break;
                        case 3: val = vb_display_string(val);  break;
                        case 4: val = vb_to_bool(val);  break;
                        default: break;
                    }
                } else if (!param.type_hint.is_empty()) {
                    String t = param.type_hint.to_lower();
                    if (t == "integer" || t == "long") val = vb_to_integer(val);
                    else if (t == "single" || t == "double") val = vb_to_double(val);
                    else if (t == "string") val = vb_display_string(val);
                    else if (t == "boolean") val = vb_to_bool(val);
                }
                if (!param.is_by_ref) val = copy_if_record(val);
                variables[param.name] = val;
            } else {
                if (param.is_optional) {
                    variables[param.name] = copy_optional_default(param.default_value);
                } else {
                     UtilityFunctions::print("Runtime Error: Argument '", param.name, "' missing for ", func->name);
                     variables[param.name] = Variant(); // Default to Nil
                }
            }
        }
        // Init Return
        if (func->type == SubDefinition::TYPE_FUNCTION) {
            Variant init_val = Variant();
            const int8_t _rc_slow = chunk_for_locals ? chunk_for_locals->fast_return_coerce : (int8_t)-1;
            if (_rc_slow >= 0) {
                switch (_rc_slow) {
                    case 1: init_val = (int64_t)0; break;
                    case 2: init_val = 0.0;        break;
                    case 3: init_val = String();   break;
                    case 4: init_val = false;      break;
                    default: break;
                }
            } else if (!func->return_type.is_empty()) {
                 String t = func->return_type.to_lower();
                 if (t == "integer" || t == "long") init_val = (int64_t)0;
                 else if (t == "single" || t == "double") init_val = 0.0;
                 else if (t == "string") init_val = "";
                 else if (t == "boolean") init_val = false;
            }
            variables[func->name] = init_val;
        }
    }

    current_sub = func;
    error_state.mode = ErrorState::NONE;
    error_state.has_error = false;
    // NOTE: error_state.label is deliberately NOT reset here.  It is read ONLY
    // under `if (error_state.mode == ErrorState::GOTO_LABEL)` (below), and the
    // only two sites that set mode = GOTO_LABEL set label in the same breath
    // (the On-Error-Goto handlers in the bytecode VM and the AST executor).
    // Since mode is cleared to NONE just above, any later read of label is
    // always preceded by a fresh assignment — a stale value can never be
    // observed.  Dropping `error_state.label = ""` removes a godot String
    // construct-from-C-literal ptrcall on EVERY call (~1.6% of call-heavy work).

    // Push call stack frame for debugger.
    // Part M: reuse the pointer-guarded script-path cache (added in Part J for
    // execute_bytecode) instead of calling script->get_path() on EVERY call —
    // get_path was ~5.4% of call-heavy runtime (a fresh String alloc per call).
    // Part O: the debug frame is only ever read through is_active()-gated debugger
    // paths (see execute_bytecode), so skip the push (and matching pop) entirely
    // when no debugger is attached — that removes two String ref-copies + a
    // std::vector push_back per call on the hot path. pop_stack_frame guards an
    // empty stack, and runtime errors report via debug_state.current_line, so
    // gating is safe. push/pop share the SAME cached flag to stay balanced.
    // (import_src_for_debug was resolved with the callee above.)

    // Process-lifetime constant (see execute_bytecode): skip the two engine
    // ptrcalls per call.
    static const bool _vg_call_debugger_attached = []() {
        EngineDebugger *d = EngineDebugger::get_singleton();
        return d && d->is_active();
    }();
    const bool debug_frames_active = _vg_call_debugger_attached;
    if (debug_frames_active) {
        String file_path;
        if (!import_src_for_debug.is_empty()) {
            file_path = VisualGasicLanguage::normalize_breakpoint_script_path(import_src_for_debug);
        } else if (script.is_valid()) {
            if (_debug_script_path_owner != script.ptr()) {
                _debug_script_path = script->get_path();
                _debug_script_path_owner = script.ptr();
            }
            file_path = _debug_script_path;
        }
        int start_line = func->statements.size() > 0 ? func->statements[0]->line : 0;
        VisualGasicLanguage::push_stack_frame(file_path, func->name, start_line, this);
    }

    bool used_bytecode = false;
    // The bytecode result lands straight in `ret` (returned below); a separate
    // `bytecode_ret` was a new_nil + copy + destroy per call.
    Variant ret;
    // Only swap the callee's source file in when either side is non-empty;
    // the common host-script → host-script call keeps the two String copies
    // and the normalize call off the hot path.  str_empty() answers "empty"
    // from the raw pointer without an engine call.
    const bool swap_debug_src = !vgfast::str_empty(import_src_for_debug) || !vgfast::str_empty(debug_bc_source_file);
    vgfast::OptString prev_debug_bc_source_file;
    if (swap_debug_src) {
        prev_debug_bc_source_file.set_copy(debug_bc_source_file);
        if (!import_src_for_debug.is_empty()) {
            debug_bc_source_file = VisualGasicLanguage::normalize_breakpoint_script_path(import_src_for_debug);
        } else {
            debug_bc_source_file = String();
        }
    }
    if (chunk_for_locals) {
        // v2.5: No more variables.duplicate(true) deep copy!
        // execute_bytecode() now only flushes locals→variables on
        // success, so on failure the dictionary stays clean and the
        // AST fallback can re-execute without a rollback copy.
        bytecode_coroutine_suspended = false;
        used_bytecode = execute_bytecode(chunk_for_locals, func, ret, 0, -1, nullptr,
                                         use_fast_params ? fast_arg_values : nullptr, fast_arg_count,
                                         p_vm);
        if (!used_bytecode) {
            if (error_state.has_error) {
                // Bytecode VM hit a runtime error (e.g. "Sub or Function not
                // defined").  Don't fall back to the AST interpreter — that
                // would re-execute partially-completed statements and double-
                // mutate state.  Mark as "used" to skip the AST loop; the
                // error will propagate to the caller at cleanup below.
                used_bytecode = true;
            } else {
                // Part AF (v6.0 perf): reconstruct the pre-execution error_state
                // snapshot from prev_error (saved at fn entry) instead of a per-call
                // SECOND full ErrorState copy (the old `bytecode_error_backup`).
                // Between that entry snapshot and this point the ONLY error_state
                // mutations are the mode=NONE + has_error=false reset above (label/
                // message/code/error_line are untouched), so restoring prev_error and
                // re-applying those two scalars is BYTE-IDENTICAL to the old backup.
                // The two String member copies now fall ONLY on this cold AST-fallback
                // branch, never the hot bytecode-success path every fast_params call
                // takes.  (ErrorState::ErrorState 1.61% + ErrorState::operator= 1.31%
                // surfaced as the top cluster once Part AE removed the String cost.)
                prev_error.restore(error_state);
                error_state.mode = ErrorState::NONE;
                error_state.has_error = false;
            }
        }
    }

    if (!used_bytecode) {
        // Opt-in only: do not build/normalize module identity when disabled.
        if (vgsem::path_enabled()) {
            String sem_mod = import_src_for_debug;
            if (sem_mod.is_empty() && script.is_valid()) {
                if (_debug_script_path_owner != script.ptr()) {
                    _debug_script_path = script->get_path();
                    _debug_script_path_owner = script.ptr();
                }
                sem_mod = _debug_script_path;
            }
            if (sem_mod.is_empty() && func && !func->source_file.is_empty()) {
                sem_mod = func->source_file;
            }
            if (!sem_mod.is_empty()) {
                sem_mod = VisualGasicLanguage::normalize_breakpoint_script_path(sem_mod);
            }
            vgsem::note("ast", func ? func->name : String("<main>"), sem_mod);
        }
        // The AST walker binds params, the return variable and every Dim'd
        // local through variables[].  Snapshot whatever the caller already
        // had under those names first (the bytecode attempt touched none of
        // them — it only flushes on success), so the restore/erase step below
        // leaves the caller's scope exactly as it found it.
        if (chunk_for_locals && !declared_locals_in_dict) {
            declared_locals_in_dict = true;
            save_chunk_locals(true);
        }
        if (use_fast_params) {
            for (int i = 0; i < func->parameters.size(); i++) {
                const String &pname = func->parameters[i].name;
                if (!saved_locals_has(pname) && variables.has(pname)) saved_locals.push_back({pname, variables[pname]});
            }
            if (func->type == SubDefinition::TYPE_FUNCTION &&
                !saved_locals_has(func->name) && variables.has(func->name)) {
                saved_locals.push_back({func->name, variables[func->name]});
            }
        }
        // Fast-call params were seeded straight into local slots for the
        // bytecode VM and never written to variables[]; the AST interpreter
        // reads params/return from variables[], so bind them now (rare
        // fallback path — only reached when the bytecode VM bailed without a
        // hard error).
        if (use_fast_params) {
            for (int i = 0; i < func->parameters.size() && i < fast_arg_count; i++) {
                variables[func->parameters[i].name] = fast_arg_values[i];
            }
            if (func->type == SubDefinition::TYPE_FUNCTION &&
                fast_arg_count > func->parameters.size()) {
                variables[func->name] = fast_arg_values[func->parameters.size()];
            }
        }
		const AstAwaitInfo &await_info = get_ast_await_info(func);
		if (await_info.has_await) {
			AstCoroutine coroutine;
			coroutine.id = next_ast_coroutine_id++;
			coroutine.function = func;
			coroutine.local_names = await_info.locals;
			coroutine.source_file = debug_bc_source_file;
			AstAwaitFrame frame;
			frame.statements = func->statements;
			coroutine.frames.push_back(frame);
			Vector<Variant> previous_contexts = with_stack;
			run_ast_coroutine(coroutine);
			with_stack = previous_contexts;
			if (ast_coroutine_still_suspended(coroutine.id)) {
				bytecode_coroutine_suspended = true;
				last_suspended_coroutine_id = coroutine.id;
			} else {
				complete_await_coroutine(coroutine.id, ast_function_result(func));
			}
		} else {
        // Execute Loop
        for (int i = 0; i < func->statements.size(); i++) {
            jump_target = -1;
            if (!vg_goto_adjust(func->statements, i)) break;
            ast_stmt_index = i;
            execute_statement(func->statements[i]);
            if (vg_goto_pending()) {
                if (!vg_goto_adjust(func->statements, i)) break;
                i--;
            }

            if (error_state.has_error) {
                if (error_state.mode == ErrorState::RESUME_NEXT) {
                    error_state.has_error = false;
                    continue;
                }
                if (error_state.mode == ErrorState::GOTO_LABEL) {
                    error_state.has_error = false;
                    if (func->label_map.has(error_state.label)) {
                        error_state.resume_stmt = i;
                        int idx = (int)func->label_map[error_state.label];
                        i = idx - 1;
                        continue;
                    }
                    UtilityFunctions::print("Runtime Error: Error Handler Label '", error_state.label, "' not found.");
                }
                if (error_state.mode == ErrorState::EXIT_SUB) {
                    error_state.has_error = false;
                    break;
                }
                // Unhandled
                break;
            }

            if (resume_land >= 0) {
                i = resume_land - 1;
                resume_land = -1;
            } else if (jump_target != -1) {
                i = jump_target;
            }
        }
		}
        debug_hit_procedure_end(func->end_line);
    }

    if (swap_debug_src) {
        prev_debug_bc_source_file.move_into(debug_bc_source_file);
    }

    const bool callee_suspended = bytecode_coroutine_suspended;
    if (callee_suspended) {
        pending_await_join_id = last_suspended_coroutine_id;
        bytecode_coroutine_suspended = false;
        ret = Variant();
    } else if (func->type == SubDefinition::TYPE_FUNCTION) {
    // `ret` already holds the bytecode result (or NIL when the VM bailed /
    // there was no chunk); the AST walker leaves a Function result in
    // variables[func->name].
        if (!used_bytecode && variables.has(func->name)) {
            ret = variables[func->name];
        }
        // `Function F(...) As Array` must hand back a plain Array whatever
        // was assigned to it.  `AsArray = v` with a PackedVector2Array in v
        // used to leak the packed type out through the Array-typed return,
        // and the AST walker's For Each then rejected it.  Nothing stays
        // Nothing (callers test `Is Nothing`); only convertible values change.
        // Shared by every tier: bytecode, JIT and the tree-walker all return
        // through here.
        const Variant::Type ret_type = vgfast::vtype(ret);
        if (ret_type != Variant::ARRAY && ret_type != Variant::NIL) {
            const bool returns_array = chunk_for_locals
                    ? (chunk_for_locals->fast_return_coerce == 5)
                    : (func->return_type.nocasecmp_to("Array") == 0);
            if (returns_array && Variant::can_convert(ret_type, Variant::ARRAY)) {
                ret = Array(ret);
            }
        }
        String typed_elem;
        if (vg_typed_array_return_elem(func->return_type, typed_elem)) {
            ret = vg_coerce_typed_array_return(ret, typed_elem);
        }
    }
    
    // Pop call stack frame for debugger (Part O: only if we pushed one — i.e. a
    // debugger was attached at call entry; the flag is cached so push/pop match).
    if (debug_frames_active) {
        VisualGasicLanguage::pop_stack_frame();
    }
    
    // Capture ByRef parameter values BEFORE restoring locals.
    // The local-restore step below overwrites variables[param.name]
    // with the pre-call snapshot, which would clobber the post-execution
    // value that the caller's STMT_CALL handler needs for ByRef write-back.
    // Example: HandleKeyboardInput calls PlayNote(i) where i=12.
    //   call_internal saves noteIndex=<old>, sets noteIndex=12, executes,
    //   then restores noteIndex=<old>.  Without this capture, the caller's
    //   ByRef write-back reads the stale <old> value and clobbers i.
    // Bytecode runs capture from the callee's live slots inside
    // execute_bytecode() (debug_bc_locals already points at the CALLER's
    // frame here); only the AST walker, which binds params through
    // variables[], is captured at this point.
    Vector<Pair<String, Variant>> byref_captures;
    if (func && !used_bytecode) {
        for (int i = 0; i < func->parameters.size(); i++) {
            if (!func->parameters[i].is_by_ref) continue;
            Variant captured;
            if (variables.has(func->parameters[i].name)) {
                captured = variables[func->parameters[i].name];
            }
            byref_captures.push_back({func->parameters[i].name, captured});
        }
    }

    // Restore
    current_sub = prev_sub;
    jump_target = prev_jump;
    ast_stmt_index = prev_stmt_index;
    // VB6-style error propagation: if there's an unhandled runtime error
    // (mode == NONE means no On Error handler caught it), propagate it to
    // the caller so its own On Error handler gets a chance.  If no handler
    // exists anywhere up the call stack, the top-level event dispatcher
    // will report the error and halt execution.
    bool had_unhandled_error = error_state.has_error && error_state.mode == ErrorState::NONE;
    // Perf: the full `ErrorState propagated_error = error_state;` copy used to run
    // on EVERY call (two godot String copy ptrcalls for label+message), but its
    // fields are read ONLY on the rare unhandled-error path below.  Capture just
    // the propagated scalars/message inside that branch instead — the common
    // (no-error) path now does a single `error_state = prev_error` restore.
    if (had_unhandled_error) {
        const String prop_message = error_state.message;
        const int prop_code = error_state.code;
        const int prop_error_line = error_state.error_line;
        prev_error.restore(error_state);
        error_state.has_error = true;
        error_state.message = prop_message;
        error_state.code = prop_code;
        error_state.error_line = prop_error_line;
    } else {
        prev_error.restore(error_state);
    }
    
    // Save any static variables before restoring locals
    // Check func body for Static Dim statements and persist their values.
    // Perf: skip the O(statements) scan entirely for Subs with no top-level
    // Static locals (nearly all of them) via a one-time cached flag.
    if (func->has_static_locals_cache < 0) {
        int hs = 0;
        for (int si = 0; si < func->statements.size(); si++) {
            if (func->statements[si] && func->statements[si]->type == STMT_DIM &&
                ((DimStatement*)func->statements[si])->is_static) { hs = 1; break; }
        }
        func->has_static_locals_cache = hs;
    }
    if (func->has_static_locals_cache == 1) {
        for (int si = 0; si < func->statements.size(); si++) {
            if (func->statements[si] && func->statements[si]->type == STMT_DIM) {
                DimStatement* ds = (DimStatement*)func->statements[si];
                if (ds->is_static && variables.has(ds->variable_name)) {
                    String static_key = func->name + "." + ds->variable_name;
                    static_variables[static_key] = variables[ds->variable_name];
                }
            }
        }
    }
    
    // Restore saved local variables for recursion support.
    // Perf: the common case saved nothing (no callee param/local name collided
    // with an existing caller variable, e.g. non-recursive calls with fresh
    // locals), so this loop is a no-op over an empty (unallocated) Vector.
    for (int i = 0; i < saved_locals.size(); i++) {
        variables[saved_locals[i].first] = saved_locals[i].second;
    }

    // Erase callee-introduced variables that did NOT exist in the caller's
    // scope before the call.  Without this, the function return variable
    // (e.g. "Scale") leaks into `variables` and the tree-walk evaluator's
    // ARRAY_ACCESS handler sees it as an Array/Dictionary instead of
    // dispatching a function call on subsequent invocations.
    // Slot-bound params/return only reach variables[] through the AST
    // fallback (bound above after a lazy save).
    const bool fast_slots_in_dict = use_fast_params &&
            (!used_bytecode || chunk_for_locals->publishes_locals);
    // -- Function return variable
    if (func->type == SubDefinition::TYPE_FUNCTION && (!use_fast_params || fast_slots_in_dict) && !saved_locals_has(func->name)) {
        variables.erase(func->name);
    }
    // -- Parameters
    if (!use_fast_params || fast_slots_in_dict) {
        for (int i = 0; i < func->parameters.size(); i++) {
            const String &pname = func->parameters[i].name;
            if (!saved_locals_has(pname)) {
                variables.erase(pname);
            }
        }
    }
    // -- Dim'd locals.  Declared slots were never mirrored into variables[]
    // unless a Whenever was active at some point during the call or the AST
    // fallback ran (see declared_locals_in_dict); a Whenever registered mid-
    // call flips needs_var_sync, so re-check it here rather than trusting the
    // entry snapshot.
    if (chunk_for_locals) {
        const bool erase_declared = declared_locals_in_dict || needs_var_sync;
        // Mirror of skip_local_scope: no flush happened, nothing to erase
        // (declared_locals_in_dict flips when the AST fallback ran).
        const bool nothing_in_dict = !erase_declared && !chunk_for_locals->publishes_locals;
        for (int i = 0; nothing_in_dict ? false : i < chunk_for_locals->local_names.size(); i++) {
            // Fast-call slots (params + return) are never written to variables[],
            // so there is nothing to erase; skip them (kept in balance with the
            // save loop so a shadowed same-named module global is left intact).
            if (use_fast_params && (i < chunk_for_locals->param_count || i == chunk_for_locals->return_slot)) {
                continue;
            }
            if (!erase_declared && is_declared_slot(i)) {
                continue;
            }
            const String &lname = chunk_for_locals->local_names[i];
            if (!lname.is_empty() && !is_unpublished_scratch(lname) && !saved_locals_has(lname)) {
                variables.erase(lname);
            }
        }
    }

    for (int i = 0; i < ast_only_local_names.size(); i++) {
        if (!saved_locals_has(ast_only_local_names[i])) {
            variables.erase(ast_only_local_names[i]);
        }
    }

    // Store captured ByRef parameter values for the caller's write-back
    // (AST STMT_CALL and bytecode OP_BYREF_LOAD).  Bytecode subs already
    // stashed captures from callee locals in execute_bytecode() before
    // debug_bc_locals was restored; overwriting here would clobber them.
    if (!used_bytecode) {
        _last_byref_captures = byref_captures;
    }

    if (callee_suspended) {
        if (await_call_must_join) {
            if (active_ast_coroutine) {
                suspend_ast_for_join(*active_ast_coroutine, pending_await_join_id);
                ast_join_pending = true;
            } else {
                await_call_suspended = true;
            }
        } else {
            // Fire-and-forget statement calls still have to be replay-safe:
            // a later Await in the caller must not start the callee again.
            record_ast_call(Variant(), r_found);
        }
        return Variant();
    }

    record_ast_call(ret, r_found);
    return ret;
}

void VisualGasicInstance::call(const StringName &p_method, const Variant *const *p_args, GDExtensionInt p_argcount, Variant *r_return, GDExtensionCallError *r_error) {
    // Block all script execution in editor mode.  Fixed for the process.
    static const bool _vg_call_editor_hint = Engine::get_singleton()->is_editor_hint();
    if (_vg_call_editor_hint) {
        if (r_return) *r_return = Variant();
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }

    // A zero-argument `Return <constant>` has nothing to run. The bits were
    // stored the first time this name resolved. A debugger or a profiler
    // still enters the function.
    static const bool _vg_ext_leaf_off = []() {
        const char *e = std::getenv("VG_INLINE_CALLS");
        return e && e[0] == '0' && e[1] == '\0';
    }();
    const bool _ext_leaf_ok = !_vg_ext_leaf_off &&
            !VisualGasicLanguage::is_debug_hook_active() && !vg_opcode_profile_enabled() &&
            !vg_evidence_recording();
    if (_ext_leaf_ok && _ext_hot_leaf >= 2 && script.is_valid() &&
            _ext_hot_gen == script->bytecode_generation &&
            _ext_hot_argc == (int)p_argcount && _ext_hot_method == p_method) {
        if (r_return) {
            if (_ext_hot_leaf == 2) *r_return = _ext_hot_i64;
            else if (_ext_hot_leaf == 3) *r_return = _ext_hot_f64;
            else if (_ext_hot_leaf == 4) *r_return = (_ext_hot_i64 != 0);
            else *r_return = Variant();
        }
        error_state.has_error = false;
        error_state.mode = ErrorState::NONE;
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    auto classify_ext_leaf = [&](ExternalCallEntry *e) {
        if (!e || e->leaf_kind != 0) {
            return;
        }
        if (e->argc != 0 || !e->has_pre || !e->pre.resolved || e->pre.owning_module_index >= 0 ||
                !e->pre.chunk_for_locals || !e->pre.func) {
            e->leaf_kind = 1;
            return;
        }
        int8_t kind = 1;
        int64_t i64 = 0;
        double f64 = 0.0;
        if (!ext_chunk_leaf(e->pre.chunk_for_locals, e->pre.func, kind, i64, f64) || kind < 2) {
            e->leaf_kind = 1;
            return;
        }
        e->leaf_kind = kind;
        e->leaf_i64 = i64;
        e->leaf_f64 = f64;
        // A name containing "input" queues a redraw after the call. Keep
        // that on the normal path. empty_fn does not.
        if (e->redraw_on_input) {
            return;
        }
        _ext_hot_method = p_method;
        _ext_hot_argc = 0;
        _ext_hot_leaf = kind;
        _ext_hot_i64 = i64;
        _ext_hot_f64 = f64;
        _ext_hot_gen = script.is_valid() ? script->bytecode_generation : 0;
    };
    auto return_ext_leaf = [&](const ExternalCallEntry &e) {
        if (r_return) {
            if (e.leaf_kind == 2) *r_return = e.leaf_i64;
            else if (e.leaf_kind == 3) *r_return = e.leaf_f64;
            else if (e.leaf_kind == 4) *r_return = (e.leaf_i64 != 0);
            else *r_return = Variant();
        }
        error_state.has_error = false;
        error_state.mode = ErrorState::NONE;
        r_error->error = GDEXTENSION_CALL_OK;
    };

    // Engine → VG fast path (signals, Callable.call, GDScript n.call(...)).
    // The slow path below compares the name against a dozen StringName
    // literals (each built under the global StringName mutex), lowercases it
    // twice, copies the args into an Array and re-resolves the Sub by a
    // lowercased "name#argc" key: ~20-40x GDScript's cost for an empty call.
    refresh_script_caches();
    ExternalCallEntry *_ext = _external_call_cache.getptr(p_method);
    if (!_ext) {
        ExternalCallEntry entry;
        const String m = p_method;
        static const char *const _vg_slow_names[] = {
            "_vg_resume_ast", "_vg_resume_coroutine", "_vg_dispatch_await", "_vg_get_all_variables",
            "_vg_get_variable", "_vg_set_variable", "_vg_get_whenever_sections",
            "_vg_set_whenever_active", "_vg_profiler_enable", "_vg_profiler_get_report",
            "_vg_profiler_clear", "_OnSignal", "_OnArraySignal", "_OnGuiInput",
        };
        bool slow = false;
        for (const char *sn : _vg_slow_names) {
            if (m == sn) { slow = true; break; }
        }
        if (!slow) {
            const String ml = m.to_lower();
            // Godot 4 calls `_process` / `_physics_process` through
            // ScriptInstance::call, then sends the matching notification.
            // Guarding those calls made engine frames work only because
            // notification() ran the VG Subs, and it also swallowed explicit
            // GDScript calls such as `guard._process(0.0)`.
            if (ml == "_ready" || ml == "_draw") {
                entry.kind = ExternalCallEntry::GUARD;
            } else {
                entry.kind = ExternalCallEntry::NORMAL;
                entry.unhandled_input = (ml == "_unhandled_input");
                entry.note_input = entry.unhandled_input || ml == "_input";
                entry.redraw_on_input = ml.find("input") >= 0;
            }
        }
        _ext = &_external_call_cache.insert(p_method, entry)->value;
    }
    if (_ext->kind == ExternalCallEntry::GUARD) {
        if (r_return) *r_return = Variant();
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    if (_ext->kind == ExternalCallEntry::NORMAL && _ext->miss_argc == (int)p_argcount) {
        // Known miss: untyped GDScript `obj.call(...)`, `obj.set(...)`, etc.
        // ask the script instance first for every native method, so a miss
        // must be as cheap as possible before Godot falls back to ClassDB.
        if (_ext->note_input && p_argcount > 0) {
            VGQbScreen::note_input(this, *p_args[0], _ext->unhandled_input);
        }
        r_error->error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
        return;
    }
    if (_ext->kind == ExternalCallEntry::NORMAL && _ext->argc == (int)p_argcount) {
        if (_ext->leaf_kind == 0) {
            classify_ext_leaf(_ext);
        }
        if (_ext_leaf_ok && _ext->leaf_kind >= 2 && !_ext->redraw_on_input) {
            _ext_hot_method = p_method;
            _ext_hot_argc = 0;
            _ext_hot_leaf = _ext->leaf_kind;
            _ext_hot_i64 = _ext->leaf_i64;
            _ext_hot_f64 = _ext->leaf_f64;
            _ext_hot_gen = script.is_valid() ? script->bytecode_generation : 0;
            return_ext_leaf(*_ext);
            return;
        }
        // Copy what is needed after the callee runs: a nested call can insert
        // into (rehash) or clear the map.  `pre` is only read by call_internal
        // before the callee executes (same contract as OP_CALL's memo).
        // HashMap values are node-allocated, so a rehash does not move them;
        // only clear()/erase() (script reload inside the callee) would.  With
        // `pre` set, call_internal reads the name only before the callee runs,
        // so the entry's String can be borrowed; otherwise take a copy.
        const bool redraw_on_input = _ext->redraw_on_input;
        const CallResolutionCacheEntry *pre = _ext->has_pre ? &_ext->pre : nullptr;
        vgfast::OptString resolved_copy;
        const String *resolved_p = &_ext->resolved_name;
        if (!pre) {
            resolved_copy.set_copy(_ext->resolved_name);
            resolved_p = &resolved_copy.get();
        }
        if (_ext->note_input && p_argcount > 0) {
            VGQbScreen::note_input(this, *p_args[0], _ext->unhandled_input);
        }
        constexpr int _EXT_INLINE = 8;
        Variant ext_inline[_EXT_INLINE];
        Vector<Variant> ext_heap;
        Variant *ext_args = ext_inline;
        if (p_argcount > _EXT_INLINE) { ext_heap.resize(p_argcount); ext_args = ext_heap.ptrw(); }
        for (int i = 0; i < (int)p_argcount; i++) ext_args[i] = *p_args[i];
        bool ext_found = false;
        Variant ret = call_internal(*resolved_p, ext_args, (int)p_argcount, ext_found, pre);
        await_call_suspended = false;
        if (ext_found) {
            ret = wrap_external_async_result(ret);
            if (r_return) *r_return = ret;
            r_error->error = GDEXTENSION_CALL_OK;
            if (error_state.has_error) {
                report_unhandled_error(String(p_method));
            }
            if (redraw_on_input && owner && script.is_valid()) {
                if (script->_has_method("_Draw") || script->_has_method("OnDraw")) {
                    if (CanvasItem *ci = get_draw_canvas_item()) {
                        ci->queue_redraw();
                    }
                }
            }
            return;
        }
        // Not found (nothing ran): forget the memo and take the full path.
        _external_call_cache.erase(p_method);
        _ext = nullptr;
    }
    const bool _ext_resolvable = _ext && _ext->kind == ExternalCallEntry::NORMAL;

    // Coroutine resume callback (v4.2.0) — invoked by signal/timer one-shot
	if (p_method == StringName("_vg_resume_ast")) {
		if (p_argcount > 0) resume_ast_coroutine((int64_t)*p_args[p_argcount - 1]);
		if (r_return) *r_return = Variant();
		r_error->error = GDEXTENSION_CALL_OK;
		return;
	}
    if (p_method == StringName("_vg_resume_coroutine")) {
		_resume_coroutine(p_argcount > 0 ? (int64_t)*p_args[p_argcount - 1] : 0);
        if (r_return) *r_return = Variant();
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
	if (p_method == StringName("_vg_dispatch_await")) {
		Array packed;
		Variant completed_value;
		if (p_argcount > 0 && p_args[p_argcount - 1]->get_type() == Variant::ARRAY) {
			packed = *p_args[p_argcount - 1];
			if (p_argcount > 1) {
				completed_value = *p_args[0];
			}
		} else if (p_argcount > 0 && p_args[0]->get_type() == Variant::ARRAY) {
			packed = *p_args[0];
		}
		if (packed.size() >= 2) {
			dispatch_await_signal((int64_t)packed[0], StringName(String(packed[1])), completed_value);
		}
		if (r_return) *r_return = Variant();
		r_error->error = GDEXTENSION_CALL_OK;
		return;
	}
    
    // Special debug introspection methods (allowed even in editor for debugging)
    if (p_method == StringName("_vg_get_all_variables")) {
        // Return user-defined variables only (built-in constants live in
        // builtin_constants and are excluded from the debugger Vars panel).
        Dictionary result;
        Array keys = variables.keys();
        for (int i = 0; i < keys.size(); i++) {
            String key = keys[i];
            // Skip internal/mutable objects that aren't user variables
            if (key != "Err" && key != "__vg_Printer" && !builtin_constants.has(key)) {
                result[key] = variables[key];
            }
        }
        // Include bytecode locals from the current execution frame.
        if (debug_bc_locals && debug_bc_chunk) {
            for (int i = 0; i < debug_bc_chunk->local_names.size() && i < debug_bc_locals->size(); i++) {
                const String &name = debug_bc_chunk->local_names[i];
                if (!name.is_empty() && !name.begins_with("__") && !builtin_constants.has(name) && !result.has(name)) {
                    result[name] = (*debug_bc_locals)[i];
                }
            }
        }
        if (r_return) *r_return = result;
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    if (p_method == StringName("_vg_get_variable")) {
        if (p_argcount >= 1) {
            String var_name = *p_args[0];
            if (variables.has(var_name)) {
                if (r_return) *r_return = variables[var_name];
            } else if (builtin_constants.has(var_name)) {
                if (r_return) *r_return = builtin_constants[var_name];
            } else if (debug_bc_locals && debug_bc_chunk) {
                // Check bytecode locals for the current frame
                bool found = false;
                for (int i = 0; i < debug_bc_chunk->local_names.size() && i < debug_bc_locals->size(); i++) {
                    if (debug_bc_chunk->local_names[i] == var_name) {
                        if (r_return) *r_return = (*debug_bc_locals)[i];
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    if (r_return) *r_return = Variant();
                }
            } else {
                if (r_return) *r_return = Variant();
            }
        } else {
            if (r_return) *r_return = Variant();
        }
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    if (p_method == StringName("_vg_set_variable")) {
        if (p_argcount >= 2) {
            String var_name = *p_args[0];
            Variant value = *p_args[1];
            variables[var_name] = value;
            if (r_return) *r_return = true;
        } else {
            if (r_return) *r_return = false;
        }
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    if (p_method == StringName("_vg_get_whenever_sections")) {
        // Return all Whenever sections for debugging
        Array result;
        for (int i = 0; i < whenever_sections.size(); i++) {
            const WheneverSection& section = whenever_sections[i];
            Dictionary info;
            info["name"] = section.section_name;
            info["variable"] = section.variable_name;
            info["operator"] = section.comparison_operator;
            info["value"] = section.comparison_value;
            info["value2"] = section.comparison_value2;
            info["is_active"] = section.is_active;
            info["last_value"] = section.last_value;
            info["last_trigger_time"] = (int64_t)section.last_trigger_time;
            info["scope_type"] = section.scope_type;
            info["scope_context"] = section.scope_context;
            info["callbacks"] = section.callback_procedures.size();
            
            // Build callback names string
            String callbacks_str;
            for (int j = 0; j < section.callback_procedures.size(); j++) {
                if (j > 0) callbacks_str += ", ";
                callbacks_str += section.callback_procedures[j];
            }
            info["callback_names"] = callbacks_str;
            
            result.push_back(info);
        }
        if (r_return) *r_return = result;
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    if (p_method == StringName("_vg_set_whenever_active")) {
        // Pause/Resume a Whenever section by name
        if (p_argcount >= 2) {
            String section_name = *p_args[0];
            bool active = *p_args[1];
            for (int i = 0; i < whenever_sections.size(); i++) {
                if (whenever_sections[i].section_name == section_name) {
                    whenever_sections.write[i].is_active = active;
                    if (r_return) *r_return = true;
                    r_error->error = GDEXTENSION_CALL_OK;
                    return;
                }
            }
            if (r_return) *r_return = false;
        } else {
            if (r_return) *r_return = false;
        }
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    // Profiler methods — delegate to the global VisualGasicProfiler singleton
    if (p_method == StringName("_vg_profiler_enable")) {
        bool enable = (p_argcount >= 1) ? (bool)(*p_args[0]) : true;
        VisualGasicProfiler::getInstance().enable_profiling(enable);
        if (r_return) *r_return = true;
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    if (p_method == StringName("_vg_profiler_get_report")) {
        if (r_return) *r_return = VisualGasicProfiler::getInstance().get_performance_report();
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    if (p_method == StringName("_vg_profiler_clear")) {
        // Reset accumulated profiler data
        VisualGasicProfiler::getInstance().enable_profiling(false);
        VisualGasicProfiler::getInstance().reset_memory_pool();
        VisualGasicProfiler::getInstance().enable_profiling(true);
        if (r_return) *r_return = true;
        r_error->error = GDEXTENSION_CALL_OK;
        return;
    }
    
    // Adapter
    Array args;
    for(int i=0; i<p_argcount; i++) args.push_back(*p_args[i]);

    {
        String ml = String(p_method).to_lower();
        if (args.size() > 0 && (ml == "_input" || ml == "_unhandled_input")) {
            VGQbScreen::note_input(this, args[0], ml == "_unhandled_input");
        }
    }
    
    // Intercept _OnSignal
    if (p_method == StringName("_OnSignal")) {
         // Args: [SignalArg1, ..., SignalArgN, Bound1, Bound2]
         // Bound args are at the END.
         // Standard Pattern: ObjectName, EventName
         
         if (args.size() >= 2) {
             String name = args[args.size()-2];
             String event = args[args.size()-1];
             String sub_name;

             // Construct args for Sub
             // Everything BEFORE the last 2 args are the signal parameters
             Array sub_args;
             for(int i=0; i < args.size() - 2; i++) {
                 sub_args.push_back(args[i]);
             }

             if (event == "__vglambda") {
                 Dictionary d = VisualGasicConnect::lookup_lambda(name.to_int());
                 if (d.has("__vg_lambda") && (bool)d["__vg_lambda"]) {
                     Variant lam_ret = invoke_lambda(d, sub_args);
                     if (r_return) {
                         *r_return = lam_ret;
                     }
                     r_error->error = GDEXTENSION_CALL_OK;
                     return;
                 }
             }

             if (event.is_empty()) {
                 sub_name = name; // Direct callback name
             } else {
                 sub_name = name + "_" + event; // e.g. "Timer1_Timer"
             }
             
             // Special handling for MenuClick to support custom callbacks
             if (event == "MenuClick" && sub_args.size() > 0) {
                 int id = sub_args[0];
                 // Find menu node by name
                 // We assume owner is Node
                 Node *n = Object::cast_to<Node>(owner);
                 if (n) {
                     // Note: find_child is slow, but Menus are not high freq
                     Node *menu = n->find_child(name, true, false);
                     // Fallback: search parent (VGASIC helper node pattern)
                     if (!menu && n->get_parent()) {
                         menu = n->get_parent()->find_child(name, true, false);
                     } 
                     if (menu) {
                         PopupMenu *pm = Object::cast_to<PopupMenu>(menu);
                         if (pm && pm->has_meta("callbacks")) {
                             Dictionary callback_map = pm->get_meta("callbacks");
                             if (callback_map.has(id)) {
                                 String callback = callback_map[id];
                                 if (!callback.is_empty()) {
                                     // Override target sub
                                     sub_name = callback;
                                     // Clear args? Helper usually doesn't take ID if it's specific.
                                     // "Sub OnExit()" vs "Sub OnExit(ID)"
                                     // Let's pass ID just in case.
                                 }
                             }
                         }
                     }
                 }
             }
             
             bool found = false;

             // Re-entrancy guard (Bug #3): if this sub is already executing
             // (e.g. blocked inside Proc.RunAndCapture), skip the phantom
             // repeat triggered by queued OS events.
             if (_active_signal_subs.has(sub_name)) {
                 if (r_return) *r_return = Variant();
                 r_error->error = GDEXTENSION_CALL_OK;
                 return;
             }
             _active_signal_subs.insert(sub_name);
             call_internal(sub_name, sub_args, found);

             // Unhandled runtime error → log, fire _OnError, or show dialog.
             report_unhandled_error(sub_name);
             _active_signal_subs.erase(sub_name);
             
             if (r_return) *r_return = Variant();
             r_error->error = GDEXTENSION_CALL_OK;
             return;
         }
    }

    // Intercept _OnArraySignal — VB6 control-array dispatcher.
    // Args: [SignalArg1, ..., SignalArgN, BaseName, EventName, ArrayIndex]
    // The handler is named <BaseName>_<EventName> and receives Index as its
    // first parameter, followed by the original signal args. All members of a
    // control array share the same handler.
    if (p_method == StringName("_OnArraySignal")) {
         if (args.size() >= 3) {
             String name = args[args.size()-3];
             String event = args[args.size()-2];
             int arr_idx = int(args[args.size()-1]);
             String sub_name = name + "_" + event;

             Array sub_args;
             sub_args.push_back(arr_idx);
             for(int i=0; i < args.size() - 3; i++) {
                 sub_args.push_back(args[i]);
             }

             bool found = false;

             // Re-entrancy guard (Bug #3): same as _OnSignal above.
             if (_active_signal_subs.has(sub_name)) {
                 if (r_return) *r_return = Variant();
                 r_error->error = GDEXTENSION_CALL_OK;
                 return;
             }
             _active_signal_subs.insert(sub_name);
             call_internal(sub_name, sub_args, found);

             // Unhandled runtime error → log, fire _OnError, or show dialog.
             report_unhandled_error(sub_name + " (Index " + String::num_int64(arr_idx) + ")");
             _active_signal_subs.erase(sub_name);

             if (r_return) *r_return = Variant();
             r_error->error = GDEXTENSION_CALL_OK;
             return;
         }
    }

    // Intercept _OnGuiInput — demuxes gui_input InputEvents into VB6 events
    // ArrayIndex == -1 means the control is NOT part of a VB6 control array;
    // otherwise it is prepended to every demuxed handler call as `Index`.
    if (p_method == StringName("_OnGuiInput")) {
         if (args.size() >= 3) {
             Ref<InputEvent> event = args[0];
             String ctrl_name = args[args.size() - 2];
             int gui_arr_idx = int(args[args.size() - 1]);
             bool is_array = (gui_arr_idx >= 0);

             // Check if the source control is a LineEdit (TextBox).
             // LineEdit already has text_submitted wired to _KeyPress, so we
             // must NOT fire _KeyPress from gui_input (every keystroke) — that
             // would cause each typed character to be treated as a submission.
             bool is_line_edit = false;
             Node *owner_node = Object::cast_to<Node>(owner);
             if (owner_node) {
                 Node *ctrl_node = owner_node->find_child(ctrl_name, true, false);
                 // Fallback: search parent (VGASIC helper node pattern)
                 if (!ctrl_node && owner_node->get_parent()) {
                     ctrl_node = owner_node->get_parent()->find_child(ctrl_name, true, false);
                 }
                 if (ctrl_node && ctrl_node->is_class("LineEdit")) {
                     is_line_edit = true;
                 }
             }

             if (event.is_valid()) {
                 Ref<InputEventMouseButton> mb = event;
                 Ref<InputEventMouseMotion> mm = event;
                 Ref<InputEventKey> key = event;

                 bool found = false;

                 // --- Mouse Button events ---
                 if (mb.is_valid()) {
                     int button = (int)mb->get_button_index();
                     int shift_state = 0;
                     if (mb->is_shift_pressed()) shift_state |= 1;
                     if (mb->is_ctrl_pressed())  shift_state |= 2;
                     if (mb->is_alt_pressed())   shift_state |= 4;
                     float x = mb->get_position().x;
                     float y = mb->get_position().y;

                     if (mb->is_pressed()) {
                         if (mb->is_double_click()) {
                             // DblClick
                             Array dbl_args;
                             if (is_array) dbl_args.push_back(gui_arr_idx);
                             call_internal(ctrl_name + "_DblClick", dbl_args, found);
                         } else {
                             // MouseDown(Button, Shift, X, Y)
                             Array md_args;
                             if (is_array) md_args.push_back(gui_arr_idx);
                             md_args.push_back(button);
                             md_args.push_back(shift_state);
                             md_args.push_back(x);
                             md_args.push_back(y);
                             call_internal(ctrl_name + "_MouseDown", md_args, found);

                             // Also fire Click for left button single-click
                             if (button == 1) {
                                 String click_sub = ctrl_name + "_Click";
                                 // Re-entrancy guard (Bug #3): skip if already
                                 // executing (blocked in a sync call).
                                 if (!_active_signal_subs.has(click_sub)) {
                                     _active_signal_subs.insert(click_sub);
                                     Array click_args;
                                     if (is_array) click_args.push_back(gui_arr_idx);
                                     call_internal(click_sub, click_args, found);
                                     _active_signal_subs.erase(click_sub);
                                 }
                             }
                         }
                     } else {
                         // MouseUp(Button, Shift, X, Y)
                         Array mu_args;
                         if (is_array) mu_args.push_back(gui_arr_idx);
                         mu_args.push_back(button);
                         mu_args.push_back(shift_state);
                         mu_args.push_back(x);
                         mu_args.push_back(y);
                         call_internal(ctrl_name + "_MouseUp", mu_args, found);
                     }
                 }

                 // --- Mouse Motion → MouseMove(Button, Shift, X, Y) ---
                 if (mm.is_valid()) {
                     int button_mask = (int)mm->get_button_mask();
                     int shift_state = 0;
                     if (mm->is_shift_pressed()) shift_state |= 1;
                     if (mm->is_ctrl_pressed())  shift_state |= 2;
                     if (mm->is_alt_pressed())   shift_state |= 4;
                     float x = mm->get_position().x;
                     float y = mm->get_position().y;

                     Array move_args;
                     if (is_array) move_args.push_back(gui_arr_idx);
                     move_args.push_back(button_mask);
                     move_args.push_back(shift_state);
                     move_args.push_back(x);
                     move_args.push_back(y);
                     call_internal(ctrl_name + "_MouseMove", move_args, found);
                 }

                 // --- Key events → KeyDown / KeyUp / KeyPress ---
                 if (key.is_valid()) {
                     int keycode = (int)key->get_keycode();
                     int shift_state = 0;
                     if (key->is_shift_pressed()) shift_state |= 1;
                     if (key->is_ctrl_pressed())  shift_state |= 2;
                     if (key->is_alt_pressed())   shift_state |= 4;

                     if (key->is_pressed() && !key->is_echo()) {
                         // KeyDown(KeyCode, Shift)
                         Array kd_args;
                         if (is_array) kd_args.push_back(gui_arr_idx);
                         kd_args.push_back(keycode);
                         kd_args.push_back(shift_state);
                         call_internal(ctrl_name + "_KeyDown", kd_args, found);

                         // KeyPress(KeyAscii) — only for printable characters
                         // Skip for LineEdit: text_submitted already wires _KeyPress on Enter
                         int unicode = (int)key->get_unicode();
                         if (unicode > 0 && !is_line_edit) {
                             Array kp_args;
                             if (is_array) kp_args.push_back(gui_arr_idx);
                             kp_args.push_back(unicode);
                             call_internal(ctrl_name + "_KeyPress", kp_args, found);
                         }
                     } else if (!key->is_pressed()) {
                         // KeyUp(KeyCode, Shift)
                         Array ku_args;
                         if (is_array) ku_args.push_back(gui_arr_idx);
                         ku_args.push_back(keycode);
                         ku_args.push_back(shift_state);
                         call_internal(ctrl_name + "_KeyUp", ku_args, found);
                     }
                 }
             }

             // Unhandled runtime error → log, fire _OnError, or show dialog.
             report_unhandled_error(ctrl_name);

             if (r_return) *r_return = Variant();
             r_error->error = GDEXTENSION_CALL_OK;
             return;
         }
    }

    bool found = false;

    // Guard: _Ready is handled exclusively by notification(NOTIFICATION_READY)
    // which also runs Form_Load and auto-wire signals.  Block the duplicate
    // ScriptInstance::call("_ready") from Godot engine to prevent double init.
    // _draw is likewise dispatched from NOTIFICATION_DRAW.
    // _process and _physics_process are NOT guarded: Godot invokes them
    // through call(), and GDScript/tests call them explicitly.
    // VG code that writes obj._Process(delta) does not come through here: the
    // AST walker and bytecode OP_METHOD_CALL use call_vg_engine_virtual(),
    // which runs the sub via call_internal.
    // NOTE: _input and _unhandled_input are NOT dispatched via notification —
    // they arrive exclusively through call(), so they must NOT be guarded here.
    {
        String guard_method = String(p_method).to_lower();
        if (guard_method == "_ready" || guard_method == "_draw") {
            if (r_return) *r_return = Variant();
            r_error->error = GDEXTENSION_CALL_OK;
            return;
        }
    }

    // Convert Godot snake_case to VG PascalCase for multi-word virtuals
    // e.g. "_unhandled_input" → "_UnhandledInput"
    String vg_method = godot_snake_to_vg_pascal(String(p_method));
    String resolved_name = vg_method;
    Variant ret = call_internal(vg_method, args, found);

    // If PascalCase lookup failed, try the original method name.
    // Signal handler callbacks (e.g. "_on_body_entered") are written in
    // snake_case WITH underscores in the VG source.  The PascalCase
    // conversion strips internal underscores ("_OnBodyEntered") which
    // won't match the actual sub name.
    if (!found && vg_method != String(p_method)) {
        resolved_name = String(p_method);
        ret = call_internal(resolved_name, args, found);
    }

    // GDScript callers (e.g. Shop.gd on a VG autoload) use snake_case for
    // user subs/functions: roll_shop_weapons → RollShopWeapons.
    if (!found) {
        String user_pascal = vg_snake_to_pascal_method(String(p_method));
        if (user_pascal != String(p_method)) {
            resolved_name = user_pascal;
            ret = call_internal(user_pascal, args, found);
        }
    }
    await_call_suspended = false;
    if (found) {
        ret = wrap_external_async_result(ret);
    }

    if (found && _ext_resolvable) {
        // Look the entry up again: the callee may have rehashed the map.
        if (ExternalCallEntry *e = _external_call_cache.getptr(p_method)) {
            e->argc = (int)p_argcount;
            e->resolved_name = resolved_name;
            e->has_pre = false;
            const String res_key = resolved_name.to_lower() + "#" + String::num_int64(p_argcount);
            if (const CallResolutionCacheEntry *cr = _call_resolution_cache.getptr(res_key)) {
                if (cr->resolved) {
                    e->pre = *cr;
                    e->has_pre = true;
                }
            }
            classify_ext_leaf(e);
        }
    }

    if (!found && _ext_resolvable) {
        if (ExternalCallEntry *e = _external_call_cache.getptr(p_method)) {
            e->miss_argc = (int)p_argcount;
        }
    }

    if (found) {
        if (r_return) *r_return = ret;
        r_error->error = GDEXTENSION_CALL_OK;
        
        // Unhandled runtime error → log, fire _OnError, or show dialog.
        report_unhandled_error(String(p_method));
        
        // After handling input events, trigger a redraw so visual changes
        // (e.g. updated display text) are painted on the next frame.
        // Without this, scripts that use _Draw() but not _Process() would
        // never repaint after user interaction.
        if (owner && script.is_valid()) {
            String ml = String(p_method).to_lower();
            if (ml.find("input") >= 0) {
                if (script->_has_method("_Draw") || script->_has_method("OnDraw")) {
                    if (CanvasItem *ci = get_draw_canvas_item()) {
                        ci->queue_redraw();
                    }
                }
            }
        }
    } else {
        r_error->error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
    }
}

void VisualGasicInstance::resolve_debug_location(int merged_line) {
    debug_state.merged_line = merged_line;
    String src_file;
    int src_line = merged_line;
    if (script.is_valid()) {
        script->resolve_source_location(merged_line, src_file, src_line);
    }
    if (src_file.is_empty() && script.is_valid()) {
        src_file = script->get_path();
    }
    debug_state.current_line = src_line;
    debug_state.current_file = src_file;
    debug_state.current_file_id = -2;
}

int VisualGasicInstance::resolve_merged_line_for_source(const String &source_file, int source_line) const {
    if (script.is_valid() && !source_file.is_empty() && source_line > 0) {
        const int merged = script->resolve_merged_line(source_file, source_line);
        if (merged > 0) {
            return merged;
        }
    }
    return source_line;
}

static bool _stmt_declares_scalar(Statement *stmt, const String &name);

static bool _stmts_declare_scalar(const Vector<Statement *> &body, const String &name) {
    for (int i = 0; i < body.size(); i++) {
        if (_stmt_declares_scalar(body[i], name)) {
            return true;
        }
    }
    return false;
}

static bool _stmt_declares_scalar(Statement *stmt, const String &name) {
    if (!stmt) {
        return false;
    }
    switch (stmt->type) {
        case STMT_DIM: {
            DimStatement *s = (DimStatement *)stmt;
            if (s->is_block_scoped || s->array_sizes.size() > 0) {
                return false;
            }
            String t = s->type_name.to_lower();
            if (t == "dictionary" || t == "array" || t == "memorybuffer" || t == "buffer") {
                return false;
            }
            return s->variable_name.nocasecmp_to(name) == 0;
        }
        case STMT_IF: {
            IfStatement *s = (IfStatement *)stmt;
            return _stmts_declare_scalar(s->then_branch, name) || _stmts_declare_scalar(s->else_branch, name);
        }
        case STMT_FOR: {
            ForStatement *s = (ForStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_WHILE: {
            WhileStatement *s = (WhileStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_DO: {
            DoStatement *s = (DoStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_FOR_EACH: {
            ForEachStatement *s = (ForEachStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_REPEAT: {
            RepeatStatement *s = (RepeatStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_CYCLE: {
            CycleStatement *s = (CycleStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_EVERY: {
            EveryStatement *s = (EveryStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        case STMT_OSCILLATE: {
            OscillateStatement *s = (OscillateStatement *)stmt;
            return _stmts_declare_scalar(s->body, name);
        }
        default:
            return false;
    }
}

static bool _stmt_declares_name(Statement *stmt, const String &name) {
    if (!stmt) {
        return false;
    }
    switch (stmt->type) {
        case STMT_DIM: {
            DimStatement *s = (DimStatement *)stmt;
            return s->variable_name.nocasecmp_to(name) == 0;
        }
        case STMT_IF: {
            IfStatement *s = (IfStatement *)stmt;
            for (int i = 0; i < s->then_branch.size(); i++) {
                if (_stmt_declares_name(s->then_branch[i], name)) return true;
            }
            for (int i = 0; i < s->else_branch.size(); i++) {
                if (_stmt_declares_name(s->else_branch[i], name)) return true;
            }
            return false;
        }
        case STMT_FOR: {
            ForStatement *s = (ForStatement *)stmt;
            for (int i = 0; i < s->body.size(); i++) {
                if (_stmt_declares_name(s->body[i], name)) return true;
            }
            return false;
        }
        case STMT_WHILE: {
            WhileStatement *s = (WhileStatement *)stmt;
            for (int i = 0; i < s->body.size(); i++) {
                if (_stmt_declares_name(s->body[i], name)) return true;
            }
            return false;
        }
        case STMT_DO: {
            DoStatement *s = (DoStatement *)stmt;
            for (int i = 0; i < s->body.size(); i++) {
                if (_stmt_declares_name(s->body[i], name)) return true;
            }
            return false;
        }
        case STMT_FOR_EACH: {
            ForEachStatement *s = (ForEachStatement *)stmt;
            for (int i = 0; i < s->body.size(); i++) {
                if (_stmt_declares_name(s->body[i], name)) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

bool VisualGasicInstance::has_procedure(const String &name) const {
    if (script.is_valid() && script->ast_root) {
        for (int i = 0; i < script->ast_root->subs.size(); i++) {
            SubDefinition *cand = script->ast_root->subs[i];
            if (cand && cand->name.nocasecmp_to(name) == 0) {
                return true;
            }
        }
    }
    return const_cast<VisualGasicInstance *>(this)->find_imported_sub(name, -1) != nullptr;
}

bool VisualGasicInstance::current_procedure_declares(const String &name) const {
    if (!current_sub) {
        return false;
    }
    for (int i = 0; i < current_sub->parameters.size(); i++) {
        if (current_sub->parameters[i].name.nocasecmp_to(name) == 0) {
            return true;
        }
    }
    for (int i = 0; i < current_sub->statements.size(); i++) {
        if (_stmt_declares_name(current_sub->statements[i], name)) {
            return true;
        }
    }
    return false;
}

bool VisualGasicInstance::procedure_call_preferred(const String &name) const {
    if (!has_procedure(name)) {
        return false;
    }
    if (current_sub && name.nocasecmp_to(current_sub->name) == 0) {
        return true;
    }
    return !current_procedure_declares(name);
}

bool VisualGasicInstance::scalar_decl_hides_procedure(const String &name) {
    if (!current_sub || name.nocasecmp_to(current_sub->name) == 0) {
        return false;
    }
    bool declared = false;
    for (int i = 0; i < current_sub->parameters.size(); i++) {
        const Parameter &p = current_sub->parameters[i];
        if (!p.is_param_array && p.name.nocasecmp_to(name) == 0) {
            declared = true;
            break;
        }
    }
    if (!declared && !_stmts_declare_scalar(current_sub->statements, name)) {
        return false;
    }
    if (script.is_valid() && script->ast_root) {
        for (int i = 0; i < script->ast_root->subs.size(); i++) {
            SubDefinition *cand = script->ast_root->subs[i];
            if (cand && cand->name.nocasecmp_to(name) == 0) {
                return true;
            }
        }
    }
    return find_imported_sub(name, -1) != nullptr;
}

void VisualGasicInstance::apply_stripped_bytecode_line() {
    if (!debug_bc_chunk || debug_bc_chunk->has_debug_lines) {
        return;
    }
    // The dispatch loop already stored the merged line in current_line.
    // A Whenever chain limit overwrites that with the assignment's line first;
    // map whichever value is there. Same rules as OP_DEBUG_LINE with no hook.
    const int line_number = debug_state.current_line;
    if (line_number <= 0) {
        return;
    }
    debug_state.merged_line = line_number;
    if (script.is_valid() && _debug_script_path_owner != script.ptr()) {
        _debug_script_path = script->get_path();
        _debug_script_path_owner = script.ptr();
    }
    debug_state.current_line = line_number;
    if (!vgfast::str_empty(debug_bc_source_file)) {
        if (debug_state.current_file_id != -2) {
            debug_state.current_file = debug_bc_source_file;
            debug_state.current_file_script = nullptr;
            debug_state.current_file_id = -2;
        }
    } else if (script.is_valid()) {
        int src_line = line_number;
        const int fid = script->source_file_id_for_line(line_number, src_line);
        if (debug_state.current_file_id != fid || debug_state.current_file_script != script.ptr()) {
            debug_state.current_file = (fid < 0) ? _debug_script_path : script->source_file_by_id(fid);
            debug_state.current_file_script = script.ptr();
            debug_state.current_file_id = fid;
        }
        debug_state.current_line = src_line;
    }
}

void VisualGasicInstance::raise_error(String msg, int code, const String &source) {
    // Update Err Object — create if it doesn't exist yet (v3.2 fix)
    Dictionary err;
    if (variables.has("Err")) {
        Variant v = variables["Err"];
        if (v.get_type() == Variant::DICTIONARY) {
            err = v;
        }
    }
    err["Number"] = code;
    err["Description"] = msg;
    err["Source"] = source.is_empty() ? String("VisualGasic Runtime") : source;

    if (error_state.has_error) return;
    // Markers stripped: current_line is the merged line (the dispatch loop, or
    // a Whenever chain limit that stored the assignment's line). Map it the
    // way OP_DEBUG_LINE would have. With markers, that already happened.
    apply_stripped_bytecode_line();
    // OP_DEBUG_LINE already mapped host Include lines into current_file/current_line.
    // Import-module bytecode stores the module path in debug_bc_source_file and the
    // module's own source line in current_line. Re-resolving that number through the
    // HOST script's line map reports the wrong file (Main.vg:47 when Breakout.vg:47
    // faulted). Only resolve when the location has not been set yet.
    if (!debug_bc_source_file.is_empty()) {
        debug_state.current_file = debug_bc_source_file;
        debug_state.current_file_id = -2;
    } else if (debug_state.current_file.is_empty()) {
        const int merged = debug_state.merged_line > 0 ? debug_state.merged_line : debug_state.current_line;
        resolve_debug_location(merged);
    }
    error_state.has_error = true;
    error_state.message = msg;
    error_state.code = code;
    error_state.error_line = debug_state.current_line;
    error_state.error_file = debug_state.current_file;
    err["Line"] = error_state.error_line;
    if (!error_state.error_file.is_empty()) {
        err["File"] = error_state.error_file;
    }
    variables["Err"] = err;

    // Always log runtime errors — even when an On Error handler is active.
    // On Error Resume Next / Goto suppresses the DIALOG but should never
    // hide errors from the developer's Output panel.
    String sub_name = current_sub ? String(current_sub->name) : String("(unknown)");
    String script_path = script.is_valid() ? script->get_path() : String("(unknown)");
    String loc_file = error_state.error_file.is_empty() ? script_path : error_state.error_file;
    if (error_state.mode == ErrorState::NONE && active_try_depth == 0) {
        UtilityFunctions::printerr("[VG Runtime Error ", code, "] ", msg,
            " — Sub: ", sub_name,
            " Line: ", error_state.error_line,
            " (", loc_file.get_file(), ")");
    } else if (error_state.mode == ErrorState::NONE) {
        // An enclosing Try block or a caller's On Error will catch this; the
        // test runner and the Output panel must not see it as an unhandled abort.
        UtilityFunctions::print("[VG Handled Error ", code, "] ", msg,
            " — Sub: ", sub_name,
            " Line: ", error_state.error_line,
            " (", loc_file.get_file(), ", caught by enclosing handler)");
    } else {
        // Handled by On Error — log at lower severity so it's visible but not alarming
        UtilityFunctions::print("[VG Handled Error ", code, "] ", msg,
            " — Sub: ", sub_name,
            " Line: ", error_state.error_line,
            " (", loc_file.get_file(), ", handled by On Error)");
    }
}

// ---------------------------------------------------------------------------
// report_unhandled_error: central handler for an unhandled runtime error that
// surfaced from an event Sub.  Every top-level dispatcher in call() invokes
// this after the user Sub returns.  It:
//   1. Logs the error to the Output panel (developer visibility).
//   2. Fires a synthetic _OnError(subName, errMessage, errNumber, errLine)
//      callback — if the form defines one — so user code can reset app-level
//      state (e.g. WorkerBusy = False, button captions) that the aborted Sub
//      never reached.  This is the fix for the "stuck WorkerBusy" class of bug:
//      when an event handler errors mid-way, its own cleanup code never runs,
//      so _OnError gives the form a single place to recover.
//   3. If no _OnError handler exists, falls back to the VB6-style native error
//      dialog so the failure is never silent.
// Re-entrancy: while _OnError runs, in_error_handler is set so a fresh error
// raised inside _OnError is reported directly instead of recursing.
// ---------------------------------------------------------------------------
void VisualGasicInstance::report_unhandled_error(const String &p_sub_name) {
    if (!error_state.has_error || error_state.mode != ErrorState::NONE) {
        return; // No unhandled error to report.
    }

    // Snapshot the error details before any dispatch mutates error_state.
    int err_code = error_state.code;
    String err_message = error_state.message;
    int err_line = error_state.error_line;
    String err_file = error_state.error_file;

    UtilityFunctions::printerr(
        "Unhandled runtime error in '", p_sub_name, "': Error ",
        err_code, ": ", err_message,
        err_file.is_empty() ? String(" (Line ") + String::num_int64(err_line) + ")"
                            : String(" (") + err_file.get_file() + ", line " + String::num_int64(err_line) + ")");

    // Clear now so the _OnError handler starts with a clean slate and so a
    // re-entrant error inside _OnError is reported directly (not recursed).
    error_state.has_error = false;
    error_state.mode = ErrorState::NONE;

    bool handled_by_user = false;
    if (!in_error_handler && script.is_valid() &&
        script->_has_method(StringName("_OnError"))) {
        in_error_handler = true;

        Array err_args;
        err_args.push_back(p_sub_name);
        err_args.push_back(err_message);
        err_args.push_back(err_code);
        err_args.push_back(err_line);

        bool found = false;
        call_internal("_OnError", err_args, found);
        handled_by_user = found;

        // If _OnError itself raised an unhandled error, report it directly —
        // never recurse back into this function.
        if (error_state.has_error && error_state.mode == ErrorState::NONE) {
            UtilityFunctions::printerr(
                "Unhandled runtime error inside _OnError: Error ",
                error_state.code, ": ", error_state.message,
                error_state.error_file.is_empty()
                        ? String(" (Line ") + String::num_int64(error_state.error_line) + ")"
                        : String(" (") + error_state.error_file.get_file() + ", line "
                                  + String::num_int64(error_state.error_line) + ")");
            error_state.has_error = false;
            error_state.mode = ErrorState::NONE;
        }

        in_error_handler = false;
    }

    // Headless runs already report to stderr; an external dialog can block CI
    // even with --headless when the process inherits a desktop display.
    // Graphical runs retain the VB6-style native dialog.
    if (!handled_by_user && DisplayServer::get_singleton() &&
			DisplayServer::get_singleton()->get_name() != "headless") {
        String dlg = "Run-time error '" + String::num_int64(err_code) + "':\n\n" + err_message;
        if (err_line > 0) {
            if (!err_file.is_empty()) {
                dlg += "\n\n" + err_file.get_file() + ", line " + String::num_int64(err_line);
            } else {
                dlg += "\n\nLine: " + String::num_int64(err_line);
            }
        }
        VisualGasicBuiltins::native_msgbox(dlg, "VisualGasic", 0);
    }
}



// Static Helper for Auto-Connection
// ---------------------------------------------------------------------------
// _try_wire: Attempts to connect a Godot signal to a VB6-style event handler
// (e.g. "Button1_Click").  Returns true if the connection was made.
// ---------------------------------------------------------------------------
static bool _try_wire(Node* node, const String& name, const String& evt_name,
                      const String& signal_name, VisualGasicScript* vs,
                      Node* instance_owner, uint32_t flags = 0) {
    // VB6 control-array support: when this node was emitted with a disambiguated
    // sibling name, its logical VB6 base name lives in metadata/vb6_base_name.
    // All array members share the same <BaseName>_<Event> handler and receive
    // the array Index as the first argument.
    String vb_name = name;
    bool is_array_member = false;
    int arr_idx = -1;
    if (node->has_meta("vb6_base_name")) {
        vb_name = String(node->get_meta("vb6_base_name"));
    }
    if (node->has_meta("vb6_control_array_index")) {
        arr_idx = int(node->get_meta("vb6_control_array_index"));
        if (arr_idx >= 0) is_array_member = true;
    }

    String sub_name = vb_name + String("_") + evt_name;
    if (!vs->_has_method(sub_name)) return false;

    if (is_array_member) {
        Callable target(instance_owner, "_OnArraySignal");
        Array binds;
        binds.push_back(vb_name);
        binds.push_back(evt_name);
        binds.push_back(arr_idx);
        Callable bound = target.bindv(binds);
        if (!node->is_connected(signal_name, target)) {
            node->connect(signal_name, bound, flags);
        }
    } else {
        Callable target(instance_owner, "_OnSignal");
        Array binds;
        binds.push_back(vb_name);
        binds.push_back(evt_name);
        Callable bound = target.bindv(binds);

        if (!node->is_connected(signal_name, target)) {
            node->connect(signal_name, bound, flags);
        }
    }
    return true;
}

static void _connect_vb_signals_recursive(Node* node, VisualGasicInstance* instance, Node* instance_owner) {
    if (!node) return;

    String name = node->get_name();
    // Control-array members store their VB6 logical base name as metadata
    // (multiple siblings share it). Use that for handler lookup so all members
    // route to the same <BaseName>_<Event> sub.
    if (node->has_meta("vb6_base_name")) {
        name = String(node->get_meta("vb6_base_name"));
    }

    // Get VG script for _has_method checks
    Ref<Script> s = instance->get_script();
    VisualGasicScript *vs = Object::cast_to<VisualGasicScript>(s.ptr());
    if (!vs) {
        // Still recurse children even without a script
        int cc = node->get_child_count();
        for (int i = 0; i < cc; i++) {
            _connect_vb_signals_recursive(node->get_child(i), instance, instance_owner);
        }
        return;
    }

    // =====================================================================
    //  VB6 Event Wiring — comprehensive signal → Sub mapping
    //  Mirrors GasicForm::wire_events() so .vg scripts on any node work.
    // =====================================================================

    // --- BaseButton: Button, CheckBox, CheckButton, TextureButton, etc. ---
    if (Object::cast_to<BaseButton>(node)) {
        _try_wire(node, name, "Click",     "pressed",    vs, instance_owner);
        _try_wire(node, name, "MouseDown", "button_down", vs, instance_owner);
        _try_wire(node, name, "MouseUp",   "button_up",  vs, instance_owner);

        // CheckBox / CheckButton → Change (toggled)
        if (node->is_class("CheckBox") || node->is_class("CheckButton")) {
            _try_wire(node, name, "Change", "toggled", vs, instance_owner);
        }
        // OptionButton (ComboBox) → Change (item_selected)
        if (node->is_class("OptionButton")) {
            _try_wire(node, name, "Change", "item_selected", vs, instance_owner);
        }
    }

    // --- LineEdit (TextBox) ---
    else if (node->is_class("LineEdit")) {
        _try_wire(node, name, "Change",   "text_changed",   vs, instance_owner);
        // CONNECT_DEFERRED (1): run the VB6 KeyPress handler on the next
        // idle frame so that Godot's gui_input has fully returned first.
        // This prevents the LineEdit from losing focus after submission.
        _try_wire(node, name, "KeyPress", "text_submitted",  vs, instance_owner, 1);
        _try_wire(node, name, "GotFocus", "focus_entered",   vs, instance_owner);
        _try_wire(node, name, "LostFocus","focus_exited",    vs, instance_owner);
    }

    // --- TextEdit (TextArea / RichTextBox) ---
    else if (node->is_class("TextEdit")) {
        _try_wire(node, name, "Change",   "text_changed",  vs, instance_owner);
        _try_wire(node, name, "GotFocus", "focus_entered",  vs, instance_owner);
        _try_wire(node, name, "LostFocus","focus_exited",   vs, instance_owner);
    }

    // --- Range controls: Slider, ScrollBar, SpinBox, ProgressBar ---
    else if (node->is_class("HSlider") || node->is_class("VSlider") ||
             node->is_class("HScrollBar") || node->is_class("VScrollBar") ||
             node->is_class("SpinBox") || node->is_class("ProgressBar")) {
        _try_wire(node, name, "Change", "value_changed", vs, instance_owner);
        // Scroll alias for scrollbars
        if (node->is_class("HScrollBar") || node->is_class("VScrollBar")) {
            _try_wire(node, name, "Scroll", "value_changed", vs, instance_owner);
        }
    }

    // --- Timer ---
    else if (node->is_class("Timer")) {
        _try_wire(node, name, "Timer", "timeout", vs, instance_owner);
    }

    // --- Pass 3: AnimationPlayer ---
    else if (node->is_class("AnimationPlayer")) {
        _try_wire(node, name, "AnimationFinished", "animation_finished", vs, instance_owner);
        _try_wire(node, name, "AnimationStarted",  "animation_started",  vs, instance_owner);
        _try_wire(node, name, "AnimationChanged",  "animation_changed",  vs, instance_owner);
    }

    // --- Pass 3: Area2D / Area3D ---
    else if (node->is_class("Area2D") || node->is_class("Area3D")) {
        _try_wire(node, name, "BodyEntered", "body_entered", vs, instance_owner);
        _try_wire(node, name, "BodyExited",  "body_exited",  vs, instance_owner);
        _try_wire(node, name, "AreaEntered", "area_entered", vs, instance_owner);
        _try_wire(node, name, "AreaExited",  "area_exited",  vs, instance_owner);
    }

    // --- Pass 3: RigidBody2D / RigidBody3D ---
    else if (node->is_class("RigidBody2D") || node->is_class("RigidBody3D")) {
        _try_wire(node, name, "BodyEntered", "body_entered", vs, instance_owner);
        _try_wire(node, name, "BodyExited",  "body_exited",  vs, instance_owner);
        _try_wire(node, name, "Sleep",       "sleeping_state_changed", vs, instance_owner);
    }

    // --- Pass 3: NavigationAgent2D / 3D ---
    else if (node->is_class("NavigationAgent2D") || node->is_class("NavigationAgent3D")) {
        _try_wire(node, name, "TargetReached",      "target_reached",      vs, instance_owner);
        _try_wire(node, name, "NavigationFinished", "navigation_finished", vs, instance_owner);
        _try_wire(node, name, "WaypointReached",    "waypoint_reached",    vs, instance_owner);
    }

    // --- ItemList (ListBox) ---
    else if (node->is_class("ItemList")) {
        _try_wire(node, name, "Click",    "item_selected",  vs, instance_owner);
        _try_wire(node, name, "DblClick", "item_activated",  vs, instance_owner);
    }

    // --- Tree (TreeView) ---
    else if (node->is_class("Tree")) {
        _try_wire(node, name, "Click",        "item_selected",  vs, instance_owner);
        _try_wire(node, name, "DblClick",      "item_activated",  vs, instance_owner);
        _try_wire(node, name, "NodeSelected",  "item_selected",  vs, instance_owner);
        _try_wire(node, name, "Expand",        "item_collapsed",  vs, instance_owner);
    }

    // --- TabContainer (TabStrip) ---
    else if (node->is_class("TabContainer")) {
        _try_wire(node, name, "Click",  "tab_changed", vs, instance_owner);
        _try_wire(node, name, "Change", "tab_changed", vs, instance_owner);
    }

    // --- RichTextLabel ---
    else if (node->is_class("RichTextLabel")) {
        _try_wire(node, name, "Click", "meta_clicked", vs, instance_owner);
    }

    // --- Label — uses gui_input for Click/DblClick (no built-in pressed) ---
    else if (node->is_class("Label")) {
        // Labels need gui_input wiring — handled below in universal section
        // Ensure mouse events pass through
        if (vs->_has_method(name + "_Click") || vs->_has_method(name + "_DblClick") ||
            vs->_has_method(name + "_MouseDown") || vs->_has_method(name + "_MouseUp")) {
            node->set("mouse_filter", 0); // MOUSE_FILTER_STOP
        }
    }

    // --- Panel / ColorRect — also uses gui_input ---
    else if ((node->is_class("Panel") || node->is_class("ColorRect")) &&
             !Object::cast_to<BaseButton>(node)) {
        if (vs->_has_method(name + "_Click") || vs->_has_method(name + "_DblClick") ||
            vs->_has_method(name + "_MouseDown") || vs->_has_method(name + "_MouseUp")) {
            node->set("mouse_filter", 0); // MOUSE_FILTER_STOP
        }
    }

    // --- TextureRect (PictureBox) ---
    else if (node->is_class("TextureRect")) {
        if (vs->_has_method(name + "_Click") || vs->_has_method(name + "_DblClick") ||
            vs->_has_method(name + "_MouseDown") || vs->_has_method(name + "_MouseUp")) {
            node->set("mouse_filter", 0); // MOUSE_FILTER_STOP
        }
    }

    // --- MenuBar: wire each child PopupMenu's id_pressed ---
    else if (node->is_class("MenuBar")) {
        int mc = node->get_child_count();
        for (int m = 0; m < mc; m++) {
            Node* menu_child = node->get_child(m);
            if (menu_child && menu_child->is_class("PopupMenu")) {
                String menu_name = menu_child->get_name();
                _try_wire(menu_child, menu_name, "Click", "id_pressed", vs, instance_owner);
                _try_wire(menu_child, menu_name, "MenuClick", "id_pressed", vs, instance_owner);
            }
        }
    }

    // =====================================================================
    //  Universal events — any Control gets focus + mouse wiring
    // =====================================================================
    if (node->is_class("Control")) {
        // GotFocus / LostFocus (skip if already wired above for LineEdit/TextEdit)
        if (!node->is_class("LineEdit") && !node->is_class("TextEdit")) {
            _try_wire(node, name, "GotFocus",  "focus_entered", vs, instance_owner);
            _try_wire(node, name, "LostFocus", "focus_exited",  vs, instance_owner);
        }
        // MouseEnter / MouseExit
        _try_wire(node, name, "MouseMove", "mouse_entered", vs, instance_owner);
        _try_wire(node, name, "MouseExit", "mouse_exited",  vs, instance_owner);

        // Resize
        _try_wire(node, name, "Resize", "resized", vs, instance_owner);

        // gui_input for KeyDown, KeyUp, MouseDown, MouseUp, DblClick, MouseMove
        // We connect gui_input → _OnGuiInput which demuxes InputEvent types
        // Note: For LineEdit, _KeyPress is already handled by text_submitted signal,
        // so don't count it as a reason to wire gui_input.
        bool needs_gui_input = (
            vs->_has_method(name + "_KeyDown") ||
            vs->_has_method(name + "_KeyUp") ||
            (!node->is_class("LineEdit") && vs->_has_method(name + "_KeyPress")) ||
            vs->_has_method(name + "_MouseDown") ||
            vs->_has_method(name + "_MouseUp") ||
            vs->_has_method(name + "_DblClick") ||
            vs->_has_method(name + "_MouseMove")
        );
        if (needs_gui_input) {
            // Read array index from metadata so we can prepend it to handler args.
            int gui_arr_idx = -1;
            if (node->has_meta("vb6_control_array_index")) {
                gui_arr_idx = int(node->get_meta("vb6_control_array_index"));
            }
            Callable target(instance_owner, "_OnGuiInput");
            Array binds;
            binds.push_back(name);
            binds.push_back(gui_arr_idx);  // -1 = not an array member
            Callable bound = target.bindv(binds);
            if (!node->is_connected("gui_input", target)) {
                node->connect("gui_input", bound);
            }
            // Ensure mouse events are captured
            node->set("mouse_filter", 0); // MOUSE_FILTER_STOP
        }
    }

    // Recurse children
    int cc = node->get_child_count();
    for (int i = 0; i < cc; i++) {
        _connect_vb_signals_recursive(node->get_child(i), instance, instance_owner);
    }
}

void VisualGasicInstance::notification(int32_t p_what) {
    if (p_what == Node::NOTIFICATION_READY) {
         // Skip all script execution in editor mode
         if (Engine::get_singleton()->is_editor_hint()) {
             return;
         }
         if (owner) {
             Node *ready_node = Object::cast_to<Node>(owner);
             if (ready_node) {
                 vg_evidence_arm_scene_quit(ready_node);
             }
         }

         // Guard against double _Ready calls from GDExtension lifecycle
         if (ready_executed) {
             return;
         }
         ready_executed = true;
         
         // === Parse-error diagnostics (VB6-style: warn but continue) ===
         // VB6 allows forms with parse errors to load — only the affected
         // Sub/Function fails at call time.  Log warnings but do NOT block
         // signal wiring or Form_Load execution.
         if (script.is_valid() && script->has_reload_errors()) {
             String script_path = script->get_path();
             UtilityFunctions::print_rich("[color=yellow][b]VisualGasic Warning:[/b] Script '" + script_path + "' has parse warnings. Affected Subs may fail at runtime.[/color]");
             const Vector<VisualGasicParser::ParsingError>& errors = script->get_parser_errors();
             for (int i = 0; i < errors.size(); i++) {
                 UtilityFunctions::print_rich(vformat("[color=yellow]  Line %d: %s[/color]", errors[i].line, errors[i].message));
             }
             // Do NOT return — continue with signal wiring and Form_Load
         }
         
         // NOTE: Instance registration is handled in C++ at construction time
         // (see VisualGasicDebug::register_instance call in constructor)
         // We do NOT call the GDScript debug_handler->register_instance() here
         // because it causes the Godot debugger to break into GDScript during
         // step debugging of VG scripts.
         
         // Lazy Init Processing if needed (e.g. if ast was null in constructor)
         if (owner && script.is_valid()) {
             Node* node = Object::cast_to<Node>(owner);
             if (node) {
                 if (!node->is_processing() && script->_has_method("_Process")) node->set_process(true);
                 if (!node->is_physics_processing() && script->_has_method("_PhysicsProcess")) node->set_physics_process(true);
                 if (!node->is_processing_input() && script->_has_method("_Input")) {
                     node->set_process_input(true);
                 }
                 if (!node->is_processing_unhandled_input() && script->_has_method("_UnhandledInput")) node->set_process_unhandled_input(true);
                 
                 // Run Auto-Wire for Signals
                 // If this node is not the scene root (e.g. "VGASIC" helper node),
                 // wire from the parent so sibling controls are found.
                 Node *wire_root = node;
                 if (node->get_parent() && node->get_name() == StringName("VGASIC")) {
                     wire_root = node->get_parent();
                 } else if (node->get_parent() && node->get_parent()->get_owner() == nullptr && !node->get_parent()->is_class("Window")) {
                     // Parent is the scene root (owner==null means it IS the root)
                     wire_root = node->get_parent();
                 }
                 _connect_vb_signals_recursive(wire_root, this, node);

                 // Pass-4 Android plugin: wire VGAndroidPlugin's permission /
                 // GPS / steps signals to global VG subs of matching names
                 // (Permission_Granted, Permission_Denied, GPS_Updated,
                 // Steps_Detected). Safe no-op on non-Android since the
                 // singleton isn't registered there.
                 Engine *e_and = Engine::get_singleton();
                 if (e_and && e_and->has_singleton("VGAndroidPlugin")) {
                     Object *plug = e_and->get_singleton("VGAndroidPlugin");
                     if (plug && script.is_valid()) {
                         struct { const char *signal; const char *vg_sub; } wires[] = {
                             { "permission_granted", "Permission_Granted" },
                             { "permission_denied",  "Permission_Denied"  },
                             { "gps_updated",        "GPS_Updated"        },
                             { "steps_detected",     "Steps_Detected"     },
                         };
                         Callable target(node, "_OnSignal");
                         for (int i = 0; i < 4; i++) {
                             if (!script->_has_method(wires[i].vg_sub)) continue;
                             Array binds;
                             binds.push_back(String(wires[i].vg_sub));
                             binds.push_back(String("")); // empty event → direct sub name
                             Callable bound = target.bindv(binds);
                             if (!plug->is_connected(wires[i].signal, target)) {
                                 plug->connect(wires[i].signal, bound);
                             }
                         }
                     }
                 }
             }
         }
         
         // Call Form_Load (VB6 form load event) if present
         if (script.is_valid()) {
             bool has_form_load = script->_has_method("Form_Load");
             if (has_form_load && !Engine::get_singleton()->is_editor_hint()) {
                 bool found;
                 call_internal("Form_Load", Array(), found);
                 report_unhandled_error("Form_Load");
             }
         }

         // Call _Ready but NOT in editor mode (prevents game logic from running in editor)
         if (script.is_valid() && script->_has_method("_Ready") && !Engine::get_singleton()->is_editor_hint()) {
             bool found;
             call_internal("_Ready", Array(), found);
             await_call_suspended = false;
             report_unhandled_error("_Ready");
         }
         
         // Run Auto-Wire again for nodes created in _Ready/Form_Load (Dynamic Controls)
         if (owner && !Engine::get_singleton()->is_editor_hint()) {
             Node* node = Object::cast_to<Node>(owner);
             if (node) _connect_vb_signals_recursive(node, this, node);
         }

         ensure_canvas_draw_delegate_for_helper_script();
    }
    else if (p_what == Node::NOTIFICATION_EXIT_TREE) {
         // Skip in editor mode
         if (Engine::get_singleton()->is_editor_hint()) {
             return;
         }
         
         // Call Form_Unload (VB6 form unload event) if present
         if (script.is_valid() && script->_has_method("Form_Unload")) {
             bool found;
             call_internal("Form_Unload", Array(), found);
             report_unhandled_error("Form_Unload");
         }

         release_canvas_draw_delegate_for_helper_script();
    }
    else if (p_what == Node::NOTIFICATION_PROCESS) {
         // _Process itself runs from ScriptInstance::call("_process"), which
         // Godot issues before this notification. Running it here as well
         // would double every frame. Keep redraw and QB present on the
         // notification so one frame of PSet/LINE/_Display is a single upload.
         bool frame_failed = error_state.has_error && error_state.mode == ErrorState::NONE;
         static const bool _vg_proc_editor_hint = Engine::get_singleton()->is_editor_hint();
         if (!_vg_proc_editor_hint) {
         if (script.is_valid() && prepare_frame_hook(_hook_process, "_Process").exists) {
             // Trigger redraw if script has a draw method
             if (!frame_failed && owner && script.is_valid() && (prepare_frame_hook(_hook_draw, "_Draw").exists || prepare_frame_hook(_hook_ondraw, "OnDraw").exists)) {
                 if (CanvasItem *ci = get_draw_canvas_item()) {
                     ci->queue_redraw();
                 }
             }
         }
         }
         if (!frame_failed) VGQbScreen::present(this);
    }
    else if (p_what == Node::NOTIFICATION_PHYSICS_PROCESS) {
         // _PhysicsProcess runs from ScriptInstance::call, same as _Process.
         static const bool _vg_phys_editor_hint = Engine::get_singleton()->is_editor_hint();
         if (_vg_phys_editor_hint) {
             return;
         }
    }
    // Handle Drawing
    else if (p_what == CanvasItem::NOTIFICATION_DRAW) {
         // Match _Process/_Ready: skip game draw handlers in the editor.
         // Without this, _Draw can run during scene edit / script reload while
         // _Ready is suppressed, so init like playerRaw = DataToArray(...) never
         // ran and Variant param subs fail on raw(0) ("Unsupported array base type").
         if (Engine::get_singleton()->is_editor_hint()) {
             return;
         }
         if (script.is_valid()) {
             run_canvas_draw_handlers();
         }
    }

    // GDScript `_notification(what)` receives every engine notification,
    // including WM_CLOSE_REQUEST. VG previously dispatched only Ready/Process/
    // Draw/ExitTree, so `_Notification` never ran and close requests were lost.
    if (!Engine::get_singleton()->is_editor_hint() && script.is_valid() &&
            (script->_has_method("_Notification") || script->_has_method("_notification"))) {
        Array notify_args;
        notify_args.push_back(p_what);
        bool notify_found = false;
        call_internal("_Notification", notify_args, notify_found);
        if (!notify_found) {
            call_internal("_notification", notify_args, notify_found);
        }
        if (notify_found) {
            report_unhandled_error("_Notification");
        }
    }
}

void VisualGasicInstance::to_string(GDExtensionBool *r_is_valid, GDExtensionStringPtr r_out) {
    if (r_is_valid) *r_is_valid = true;
    // To properly write to r_out, we would need to call the constructor via interface.
    // For now, let's leave it to default.
}

// Static Wrappers

static GDExtensionBool instance_set(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionConstVariantPtr p_value) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return instance->set(*(const StringName *)p_name, *(const Variant *)p_value);
}

static GDExtensionBool instance_get(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return instance->get(*(const StringName *)p_name, *(Variant *)r_ret);
}

static const GDExtensionPropertyInfo *instance_get_property_list(GDExtensionScriptInstanceDataPtr p_instance, uint32_t *r_count) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return instance->get_property_list(r_count);
}

static void instance_free_property_list(GDExtensionScriptInstanceDataPtr p_instance, const GDExtensionPropertyInfo *p_list, uint32_t p_count) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    instance->free_property_list(p_list, p_count);
}

static GDExtensionBool instance_property_can_revert(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return instance->property_can_revert(*(const StringName *)p_name);
}

static GDExtensionBool instance_property_get_revert(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return instance->property_get_revert(*(const StringName *)p_name, *(Variant *)r_ret);
}

static GDExtensionObjectPtr instance_get_owner(GDExtensionScriptInstanceDataPtr p_instance) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return AccessObject::get_internal_ptr(instance->get_owner());
}

static void instance_get_property_state(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionScriptInstancePropertyStateAdd p_add_func, void *p_userdata) {
}

static GDExtensionObjectPtr instance_get_language(GDExtensionScriptInstanceDataPtr p_instance) {
    VisualGasicLanguage *lang = VisualGasicLanguage::get_singleton();
    return AccessObject::get_internal_ptr(lang);
}

static GDExtensionScriptInstancePtr instance_get_script(GDExtensionScriptInstanceDataPtr p_instance) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    Ref<Script> script = instance->get_script();
    return script.is_valid() ? AccessObject::get_internal_ptr(script.ptr()) : nullptr;
}

static GDExtensionBool instance_is_placeholder(GDExtensionScriptInstanceDataPtr p_instance) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    return instance->is_placeholder();
}

static GDExtensionBool instance_has_method(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    const StringName &name = *(const StringName *)p_name;
    
    Ref<Script> s = instance->get_script();
    VisualGasicScript *script = Object::cast_to<VisualGasicScript>(s.ptr());
    if (script) {
        return script->instance_has_method(name);
    }
    return name == StringName("_vg_get_all_variables") ||
        name == StringName("_vg_get_variable") ||
        name == StringName("_vg_set_variable") ||
        name == StringName("_vg_get_whenever_sections") ||
        name == StringName("_vg_set_whenever_active") ||
        name == StringName("_vg_profiler_enable") ||
        name == StringName("_vg_profiler_get_report") ||
        name == StringName("_vg_profiler_clear");
}

static void instance_call(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_method, const GDExtensionConstVariantPtr *p_args, GDExtensionInt p_argcount, GDExtensionVariantPtr r_return, GDExtensionCallError *r_error) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    instance->call(*(const StringName *)p_method, (const Variant **)p_args, p_argcount, (Variant *)r_return, r_error);
}

static void instance_notification(GDExtensionScriptInstanceDataPtr p_instance, int32_t p_what, GDExtensionBool p_reversed) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    instance->notification(p_what);
}

static void instance_to_string(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionBool *r_is_valid, GDExtensionStringPtr r_out) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    instance->to_string(r_is_valid, r_out);
}

static void instance_ref_count_incremented(GDExtensionScriptInstanceDataPtr p_instance) {}
static GDExtensionBool instance_ref_count_decremented(GDExtensionScriptInstanceDataPtr p_instance) { return true; } 

static void instance_free(GDExtensionScriptInstanceDataPtr p_instance) {
    VisualGasicInstance *instance = (VisualGasicInstance *)p_instance;
    memdelete(instance);
}

const GDExtensionScriptInstanceInfo3 *VisualGasicInstance::get_script_instance_info() {
    static GDExtensionScriptInstanceInfo3 info;
    static bool initialized = false;
    
    if (!initialized) {
        info.set_func = instance_set;
        info.get_func = instance_get;
        info.get_property_list_func = instance_get_property_list;
        info.free_property_list_func = instance_free_property_list;
        info.property_can_revert_func = instance_property_can_revert;
        info.property_get_revert_func = instance_property_get_revert;
        
        info.get_owner_func = instance_get_owner;
        info.get_property_state_func = instance_get_property_state;
        info.get_method_list_func = nullptr; 
        info.free_method_list_func = nullptr;
        info.get_property_type_func = nullptr;
        info.validate_property_func = nullptr;

        info.get_script_func = instance_get_script;
        info.is_placeholder_func = instance_is_placeholder;
        info.has_method_func = instance_has_method;
        info.call_func = instance_call;
        info.notification_func = instance_notification;
        info.to_string_func = instance_to_string;
        
        info.refcount_incremented_func = instance_ref_count_incremented;
        info.refcount_decremented_func = instance_ref_count_decremented;
        info.get_language_func = instance_get_language;
        info.free_func = instance_free;
        
        info.get_method_argument_count_func = nullptr;
        info.set_fallback_func = nullptr;
        info.get_fallback_func = nullptr;

        initialized = true;
    }
    
    return &info;
}

bool VisualGasicInstance::ast_decl_is_class(const String &p_name) {
    if (current_sub) {
        for (int i = 0; i < current_sub->parameters.size(); i++) {
            const Parameter &param = current_sub->parameters[i];
            if (param.name.nocasecmp_to(p_name) == 0) return get_class_def(param.type_hint) != nullptr;
        }
    }
    if (const String *type = ast_class_decls.getptr(ast_decl_key(current_sub, p_name))) {
        return get_class_def(*type) != nullptr;
    }
    for (ClassDefinition *cls = current_method_class; cls;
            cls = cls->base_class.is_empty() ? nullptr : get_class_def(cls->base_class)) {
        for (int i = 0; i < cls->members.size(); i++) {
            if (cls->members[i]->name.nocasecmp_to(p_name) == 0) return get_class_def(cls->members[i]->type) != nullptr;
        }
    }
    const String *type = ast_class_decls.getptr(ast_decl_key(nullptr, p_name));
    return type && get_class_def(*type) != nullptr;
}

bool VisualGasicInstance::ast_decl_is_numeric(const String &p_name) const {
    String type;
    bool found = false;
    if (current_sub) {
        for (int i = 0; i < current_sub->parameters.size(); i++) {
            const Parameter &param = current_sub->parameters[i];
            if (param.name.nocasecmp_to(p_name) == 0) {
                type = param.type_hint;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        const String *decl = ast_class_decls.getptr(ast_decl_key(current_sub, p_name));
        if (!decl && current_sub) decl = ast_class_decls.getptr(ast_decl_key(nullptr, p_name));
        if (decl) type = *decl;
    }
    const String t = type.to_lower();
    return t == "integer" || t == "long" || t == "longlong" || t == "byte" || t == "single" || t == "double";
}

void VisualGasicInstance::assign_variable(const String& name, Variant val) {
    if (static_method_blocks_instance_member(name)) {
        raise_error("Static method cannot access instance variable '" + name + "'");
        return;
    }
    if (!variables.has(name)) {
        if (find_module_property(name, PropertyDefinition::PROP_LET)) {
            call_property_let(name, Array(), val);
            return;
        }
        if (find_module_property(name, PropertyDefinition::PROP_SET)) {
            call_property_set(name, Array(), val);
            return;
        }
        if (find_module_property(name, PropertyDefinition::PROP_GET)) {
            raise_error("Property '" + name + "' is read-only (no Property Let or Set)");
            return;
        }
    }
    const Variant with_events_old = with_events_vars.has(name) && variables.has(name) ? Variant(variables[name]) : Variant();
    const bool evidence_on = vg_evidence_recording();
    Variant evidence_old;
    if (evidence_on) {
        evidence_from_bytecode = false;
        if (variables.has(name)) {
            evidence_old = variables[name];
        }
    }
    if (script.is_valid() && script->ast_root && script->ast_root->option_explicit) {
         if (!variables.has(name)) {
             bool is_prop = false;
             if (owner) {
                 Variant current = owner->get(name);
                 if (current.get_type() != Variant::NIL) {
                     is_prop = true;
                 } else {
                     String snake = name.to_snake_case();
                     if (snake != name) {
                         current = owner->get(snake);
                         if (current.get_type() != Variant::NIL) is_prop = true;
                     }
                 }
             }
             
             if (!is_prop) {
                 raise_error("Variable not defined: " + name + " (Option Explicit is On)");
                 return;
             }
         }
    }

    if (variables.has(name)) {
         if (name.nocasecmp_to("wheneverTriggered") == 0) {
         }
         Variant::Type target_type = variables[name].get_type();
         Variant::Type source_type = val.get_type();
         
         // Only coerce when the source and target are in compatible
         // numeric/bool/string families.  Assigning a String to a
         // numeric Variant (e.g. Dim v As Variant / v = 100 / v = "hi")
         // must NOT force the string through (double) — that silently
         // produces 0.0 and clobbers the value.  VB6 Variants are
         // truly polymorphic and accept any type.
         bool coerce = false;
         // Nothing (NIL) assigned to a typed Integer/Double/Single must coerce
         // like 0 — same as Dim initializer and bytecode OP_SET. Without this,
         // AST `Dim x As Integer: x = Nothing` leaves a NIL slot (TypeName Nothing).
         if (target_type == Variant::INT && (source_type == Variant::INT || source_type == Variant::FLOAT || source_type == Variant::BOOL || source_type == Variant::NIL)) {
             coerce = true;
         } else if (target_type == Variant::FLOAT && (source_type == Variant::INT || source_type == Variant::FLOAT || source_type == Variant::BOOL || source_type == Variant::NIL)) {
             coerce = true;
         } else if ((target_type == Variant::INT || target_type == Variant::FLOAT) && source_type == Variant::STRING && ast_decl_is_numeric(name)) {
             coerce = true;
         } else if (target_type == Variant::STRING && source_type == Variant::STRING) {
             coerce = true;
         } else if (target_type == Variant::STRING && (source_type == Variant::INT || source_type == Variant::FLOAT || source_type == Variant::BOOL) && ast_decl_is_string(name)) {
             coerce = true;
         } else if (target_type == Variant::BOOL &&
                 (source_type == Variant::BOOL || source_type == Variant::INT || source_type == Variant::FLOAT ||
                  source_type == Variant::STRING || source_type == Variant::NIL)) {
             coerce = true;
         }
         if (coerce && source_type != target_type && ast_decl_is_untyped(name)) {
             coerce = false;
         }
         // Class instances are integer ids; Nothing must clear them, not become 0.
         if (coerce && source_type == Variant::NIL && target_type == Variant::INT && ast_decl_is_class(name)) {
             coerce = false;
         }
         
         if (coerce) {
             if (target_type == Variant::INT) {
                 variables[name] = vb_to_integer(val);
             } else if (target_type == Variant::FLOAT) {
                 variables[name] = (source_type == Variant::NIL) ? Variant(0.0) : Variant(vb_to_double(val));
             } else if (target_type == Variant::STRING) {
                 variables[name] = vb_display_string(val);
             } else if (target_type == Variant::BOOL) {
                 variables[name] = (source_type == Variant::NIL) ? Variant(false) : Variant(vb_to_bool(val));
             }
         } else {
             variables[name] = val;
         }
         if (name.nocasecmp_to("wheneverTriggered") == 0) {
         }
    } else if (owner) {
         Variant current = owner->get(name);
         if (current.get_type() != Variant::NIL) {
             owner->set(name, val);
             return;
         }
         // Snake_case fallback: Position → position, Rotation → rotation, etc.
         String snake = name.to_snake_case();
         if (snake != name) {
             current = owner->get(snake);
             if (current.get_type() != Variant::NIL) {
                 owner->set(snake, val);
                 return;
             }
         }
         variables[name] = val;
    } else {
         variables[name] = val;
    }
    
    if (with_events_vars.has(name)) {
        wire_with_events(name, with_events_old, val);
    }

    // Check for data breakpoint (watchpoint) - after assignment
    if (VisualGasicLanguage::check_watchpoint(name, val)) {
        // Watchpoint hit - variable value changed
        String path = script.is_valid() ? script->get_path() : "unknown";
        int line = debug_state.current_line > 0 ? debug_state.current_line : 0;
        VisualGasicLanguage::set_current_break_location(path, line);
        EngineDebugger* debugger = EngineDebugger::get_singleton();
        debugger->send_message("visualgasic:watchpoint_hit", 
            Array::make(name, variables.get(name, Variant()), val, path, line));
        VisualGasicLanguage::vg_debug_wait();
    }
    
    if (evidence_on) {
        vg_evidence_note_module_write(script.ptr(), current_sub, debug_state.current_line, "ast", name, evidence_old, variables.get(name, val));
    }

    // Check Whenever sections for this variable.
    // No sections: one branch, then both checks return.
    check_whenever_conditions(name, val);
    
    // Check complex expression conditions
    check_expression_conditions();
}

void VisualGasicInstance::enqueue_whenever(const WheneverSection &section, int section_index) {
    PendingWhenever pending;
    pending.section_index = section_index;
    pending.callbacks = section.callback_procedures;
    pending.assignment_line = debug_state.current_line;
    pending.section_name = section.section_name;
    whenever_queue.push_back(pending);
}

bool VisualGasicInstance::whenever_callback_failed() const {
    // Stop the drain on any error, including one On Error Resume Next will handle.
    // Leaving the flag set or the queue full would leak into the next assignment.
    return error_state.has_error;
}

void VisualGasicInstance::note_whenever_chain_limit(const String &section_name, int assignment_line) {
    const int saved_line = debug_state.current_line;
    if (assignment_line > 0) {
        debug_state.current_line = assignment_line;
    }
    if (vg_evidence_recording()) {
        const char *engine = evidence_from_bytecode ? "bytecode" : "ast";
        vg_evidence_note_suppressed(script.ptr(), current_sub, debug_state.current_line, engine, section_name, "", "chain_limit");
    }
    raise_error("Whenever chain limit reached in section " + section_name, 5);
    debug_state.current_line = saved_line;
}

void VisualGasicInstance::dispatch_whenever_callbacks(const Vector<String> &callbacks, const String &section_name, int assignment_line) {
    if (whenever_dispatched >= WHENEVER_CHAIN_LIMIT) {
        note_whenever_chain_limit(section_name, assignment_line);
        whenever_queue.clear();
        return;
    }
    Array empty_args;
    const int missing_line = assignment_line > 0 ? assignment_line : debug_state.current_line;
    for (int j = 0; j < callbacks.size(); j++) {
        if (whenever_dispatched >= WHENEVER_CHAIN_LIMIT) {
            note_whenever_chain_limit(section_name, assignment_line);
            whenever_queue.clear();
            return;
        }
        whenever_dispatched++;
        bool found = false;
        call_internal(callbacks[j], empty_args, found);
        if (!found) {
            UtilityFunctions::print("Warning: Whenever callback procedure '", callbacks[j], "' not found");
            if (vg_evidence_recording()) {
                const char *engine = evidence_from_bytecode ? "bytecode" : "ast";
                vg_evidence_note_missing(script.ptr(), current_sub, missing_line, engine, section_name, callbacks[j]);
            }
        }
        if (whenever_callback_failed()) {
            whenever_queue.clear();
            return;
        }
    }
}

void VisualGasicInstance::begin_whenever_outermost(const Vector<String> &callbacks, const String &section_name, int assignment_line) {
    whenever_evaluating = true;
    whenever_dispatched = 0;
    dispatch_whenever_callbacks(callbacks, section_name, assignment_line);
    while (!whenever_queue.is_empty() && !whenever_callback_failed()) {
        PendingWhenever item = whenever_queue[0];
        whenever_queue.remove_at(0);
        if (whenever_dispatched >= WHENEVER_CHAIN_LIMIT) {
            note_whenever_chain_limit(item.section_name, item.assignment_line);
            whenever_queue.clear();
            break;
        }
        dispatch_whenever_callbacks(item.callbacks, item.section_name, item.assignment_line);
    }
    whenever_evaluating = false;
    whenever_queue.clear();
    whenever_dispatched = 0;
}

void VisualGasicInstance::check_whenever_conditions(const String& variable_name, const Variant& new_value) {
    // Suppress during module-level initialization to prevent false triggers.
    // No sections: this one branch is the whole check.
    if (whenever_init_suppress || whenever_sections.is_empty()) return;

    for (int i = 0; i < whenever_sections.size(); i++) {
        WheneverSection& section = whenever_sections.write[i];
        
        // Case-insensitive comparison for VB6 compatibility
        if (!section.is_active || section.variable_name.nocasecmp_to(variable_name) != 0) {
            continue;
        }
        
        bool condition_met = false;
        
        if (section.comparison_operator.to_lower() == "changes") {
            // Always trigger if value changed
            condition_met = (section.last_value != new_value);
        }
        else if (section.comparison_operator.to_lower() == "becomes") {
            // Trigger only on TRANSITION to the target value
            // (value was NOT the target before, and now IS the target)
            condition_met = (new_value == section.comparison_value && section.last_value != section.comparison_value);
        }
        else if (section.comparison_operator.to_lower() == "exceeds") {
            // Trigger only on TRANSITION: value was NOT above threshold, now IS above
            double new_num = (double)new_value;
            double old_num = (double)section.last_value;
            double threshold = (double)section.comparison_value;
            bool now_exceeds = (new_num > threshold);
            bool was_exceeding = (section.last_value.get_type() != Variant::NIL && old_num > threshold);
            condition_met = (now_exceeds && !was_exceeding);
        }
        else if (section.comparison_operator.to_lower() == "below") {
            // Trigger only on TRANSITION: value was NOT below threshold, now IS below
            double new_num = (double)new_value;
            double old_num = (double)section.last_value;
            double threshold = (double)section.comparison_value;
            bool now_below = (new_num < threshold);
            bool was_below = (section.last_value.get_type() != Variant::NIL && old_num < threshold);
            condition_met = (now_below && !was_below);
        }
        else if (section.comparison_operator.to_lower() == "between") {
            // Trigger only on TRANSITION into the range
            double new_num = (double)new_value;
            double min_val = (double)section.comparison_value;
            double max_val = (double)section.comparison_value2;
            bool now_between = (new_num >= min_val && new_num <= max_val);
            bool was_between = false;
            if (section.last_value.get_type() != Variant::NIL) {
                double old_num = (double)section.last_value;
                was_between = (old_num >= min_val && old_num <= max_val);
            }
            condition_met = (now_between && !was_between);
        }
        else if (section.comparison_operator.to_lower() == "contains") {
            // Trigger only on TRANSITION to containing the value
            String haystack = String(new_value);
            String needle = String(section.comparison_value);
            bool now_contains = haystack.contains(needle);
            bool was_containing = false;
            if (section.last_value.get_type() != Variant::NIL) {
                was_containing = String(section.last_value).contains(needle);
            }
            condition_met = (now_contains && !was_containing);
        }
        
        if (condition_met) {
            // Check debounce timing. A section that has never fired is not inside a window.
            uint64_t current_time = Time::get_singleton()->get_ticks_msec();
            if (section.has_fired && section.debounce_ms > 0 && (current_time - section.last_trigger_time) < section.debounce_ms) {
                if (vg_evidence_recording()) {
                    const char *engine = evidence_from_bytecode ? "bytecode" : "ast";
                    vg_evidence_note_suppressed(script.ptr(), current_sub, debug_state.current_line, engine, section.section_name, section.variable_name, "debounce");
                }
                section.last_value = new_value;  // Still update last value
                continue;
            }
            
            // Update last trigger time
            section.last_trigger_time = current_time;
            section.has_fired = true;

            const bool deferred = whenever_evaluating;
            Vector<String> callbacks = section.callback_procedures;
            const String section_name = section.section_name;
            const int assignment_line = debug_state.current_line;
            if (vg_evidence_recording()) {
                const char *engine = evidence_from_bytecode ? "bytecode" : "ast";
                Variant target;
                String op_key = section.comparison_operator.to_lower();
                if (op_key == "between") {
                    Array bounds;
                    bounds.push_back(section.comparison_value);
                    bounds.push_back(section.comparison_value2);
                    target = bounds;
                } else if (op_key != "changes") {
                    target = section.comparison_value;
                }
                vg_evidence_note_fired(script.ptr(), current_sub, assignment_line, engine, section_name, section.variable_name, section.comparison_operator, target, section.last_value, new_value, section.declared_line, callbacks, deferred);
            }
            
            // Update last value for future comparisons before any callback runs.
            section.last_value = new_value;
            if (deferred) {
                enqueue_whenever(section, i);
            } else {
                begin_whenever_outermost(callbacks, section_name, assignment_line);
            }
        } else {
            // Update last value even if condition wasn't met (for "changes" tracking)
            section.last_value = new_value;
        }
    }
}

void VisualGasicInstance::check_expression_conditions() {
    // Suppress during module-level initialization.
    // A condition that assigns must not re-enter this scan.
    if (whenever_init_suppress || whenever_sections.is_empty() || whenever_expression_scanning) return;
    whenever_expression_scanning = true;
    Vector<PendingWhenever> outer_fires;

    for (int i = 0; i < whenever_sections.size(); i++) {
        WheneverSection& section = whenever_sections.write[i];
        
        if (!section.is_active || !section.condition_expression) {
            continue;
        }
        
        // Check debounce timing. A section that has never fired is not inside a window.
        uint64_t current_time = Time::get_singleton()->get_ticks_msec();
        if (section.has_fired && section.debounce_ms > 0 && (current_time - section.last_trigger_time) < section.debounce_ms) {
            if (vg_evidence_recording()) {
                const char *engine = evidence_from_bytecode ? "bytecode" : "ast";
                vg_evidence_note_suppressed(script.ptr(), current_sub, debug_state.current_line, engine, section.section_name, "", "debounce");
            }
            continue;
        }
        
        // Evaluate the complex expression
        Variant result = evaluate_expression(section.condition_expression);
        bool condition_now = (bool)result;
        
        // Edge detection: only fire on false -> true transition
        bool was_true = section.last_condition_result;
        section.last_condition_result = condition_now;
        
        if (condition_now && !was_true) {
            // Update last trigger time
            section.last_trigger_time = current_time;
            section.has_fired = true;

            const bool deferred = whenever_evaluating;
            Vector<String> callbacks = section.callback_procedures;
            const String section_name = section.section_name;
            const int assignment_line = debug_state.current_line;
            if (vg_evidence_recording()) {
                const char *engine = evidence_from_bytecode ? "bytecode" : "ast";
                vg_evidence_note_fired(script.ptr(), current_sub, assignment_line, engine, section_name, "", section.comparison_operator, Variant(), Variant(false), Variant(true), section.declared_line, callbacks, deferred);
            }
            if (deferred) {
                enqueue_whenever(section, i);
            } else {
                // Dispatch after the scan ends, so assignments made by these
                // callbacks are scanned for expression sections too.
                PendingWhenever pending;
                pending.section_index = i;
                pending.callbacks = callbacks;
                pending.assignment_line = assignment_line;
                pending.section_name = section_name;
                outer_fires.push_back(pending);
            }
        }
    }
    whenever_expression_scanning = false;
    if (!outer_fires.is_empty()) {
        for (int k = 1; k < outer_fires.size(); k++) {
            whenever_queue.push_back(outer_fires[k]);
        }
        begin_whenever_outermost(outer_fires[0].callbacks, outer_fires[0].section_name, outer_fires[0].assignment_line);
    }
}

String VisualGasicInstance::get_whenever_status() const {
    String status = "Whenever System Status:\n";
    status += "Total Sections: " + String::num(whenever_sections.size()) + "\n";
    
    int active_count = 0;
    for (int i = 0; i < whenever_sections.size(); i++) {
        const WheneverSection& section = whenever_sections[i];
        if (section.is_active) active_count++;
        
        String state = section.is_active ? "Active" : "Suspended";
        String callbacks = "";
        for (int j = 0; j < section.callback_procedures.size(); j++) {
            if (j > 0) callbacks += ", ";
            callbacks += section.callback_procedures[j];
        }
        status += "- " + section.section_name + " (" + section.variable_name + " " + 
                 section.comparison_operator + ") -> " + callbacks + " [" + state + "]\n";
    }
    
    status += "Active Sections: " + String::num(active_count) + "\n";
    return status;
}

void VisualGasicInstance::clear_whenever_sections() {
    whenever_sections.clear();
}

int VisualGasicInstance::get_active_whenever_count() const {
    int count = 0;
    for (int i = 0; i < whenever_sections.size(); i++) {
        if (whenever_sections[i].is_active) count++;
    }
    return count;
}

void VisualGasicInstance::cleanup_scoped_whenever(const String& scope_type, const String& scope_context) {
    for (int i = whenever_sections.size() - 1; i >= 0; i--) {
        const WheneverSection& section = whenever_sections[i];
        if (section.scope_type == scope_type && section.scope_context == scope_context) {
            whenever_sections.remove_at(i);
        }
    }
}

void VisualGasicInstance::enter_scope(const String& scope_name) {
    scope_stack.push_back(scope_name);
}

void VisualGasicInstance::exit_scope(const String& scope_name) {
    if (!scope_stack.is_empty() && scope_stack[scope_stack.size() - 1] == scope_name) {
        scope_stack.remove_at(scope_stack.size() - 1);
        
        // Cleanup local Whenever sections for this scope
        cleanup_scoped_whenever("local", scope_name);
    }
}

Dictionary VisualGasicInstance::get_debug_globals() const {
    Dictionary out;
    Array keys = variables.keys();
    for (int i = 0; i < keys.size(); i++) {
        String key = keys[i];
        if (key == "Err" || key == "__vg_Printer" || builtin_constants.has(key) || key.begins_with("__")) {
            continue;
        }
        out[key] = VisualGasicLanguage::debug_preview_value(variables[key]);
    }
    return out;
}

Dictionary VisualGasicInstance::get_debug_locals() const {
    // Return current local variables for debugger.
    // Prefers the live bytecode locals vector (debug_bc_locals) since
    // bytecode locals may not be synced to the variables dictionary.
    Dictionary locals;

    // If we're inside a bytecode frame, read directly from the locals vector.
    if (debug_bc_locals && debug_bc_chunk) {
        for (int i = 0; i < debug_bc_chunk->local_names.size() && i < debug_bc_locals->size(); i++) {
            const String &name = debug_bc_chunk->local_names[i];
            if (!name.is_empty() && !name.begins_with("__") && !builtin_constants.has(name)) {
                locals[name] = VisualGasicLanguage::debug_preview_value((*debug_bc_locals)[i]);
            }
        }
        return locals;
    }

    // Fallback: AST interpreter path — read from variables dictionary.
    if (current_sub) {
        // Include parameters defined in current function
        for (int i = 0; i < current_sub->parameters.size(); i++) {
            String param_name = current_sub->parameters[i].name;
            if (variables.has(param_name)) {
                locals[param_name] = VisualGasicLanguage::debug_preview_value(variables[param_name]);
            }
        }
        // Include local variables declared with Dim in the function body
        for (int i = 0; i < current_sub->statements.size(); i++) {
            Statement* s = current_sub->statements[i];
            if (s && s->type == STMT_DIM) {
                DimStatement* dim = static_cast<DimStatement*>(s);
                if (variables.has(dim->variable_name)) {
                    locals[dim->variable_name] = VisualGasicLanguage::debug_preview_value(variables[dim->variable_name]);
                }
            }
        }
    }
    return locals;
}

Array VisualGasicInstance::get_debug_whenever_sections() const {
    // Return all Whenever sections for debugging
    Array result;
    for (int i = 0; i < whenever_sections.size(); i++) {
        const WheneverSection& section = whenever_sections[i];
        Dictionary info;
        info["name"] = section.section_name;
        info["variable"] = section.variable_name;
        info["operator"] = section.comparison_operator;
        info["value"] = section.comparison_value;
        info["value2"] = section.comparison_value2;
        info["is_active"] = section.is_active;
        info["last_value"] = section.last_value;
        info["last_trigger_time"] = (int64_t)section.last_trigger_time;
        info["scope_type"] = section.scope_type;
        info["scope_context"] = section.scope_context;
        info["callbacks"] = section.callback_procedures.size();
        
        // Build callback names string
        String callbacks_str;
        for (int j = 0; j < section.callback_procedures.size(); j++) {
            if (j > 0) callbacks_str += ", ";
            callbacks_str += section.callback_procedures[j];
        }
        info["callback_names"] = callbacks_str;
        
        result.push_back(info);
    }
    return result;
}

void VisualGasicInstance::set_whenever_section_active(const String& section_name, bool active) {
    for (int i = 0; i < whenever_sections.size(); i++) {
        if (whenever_sections[i].section_name == section_name) {
            whenever_sections.write[i].is_active = active;
            return;
        }
    }
}

Variant VisualGasicInstance::invoke_lambda(const Dictionary& lambda_dict, const Array& call_args) {
    if (!lambda_dict.has("__vg_lambda") || !(bool)lambda_dict["__vg_lambda"]) {
        return Variant();
    }
    LambdaNode* lam = (LambdaNode*)(uint64_t)lambda_dict["__vg_ast_ptr"];
    if (!lam) return Variant();

    // Save and bind captured locals, then parameters
    HashMap<String, Variant> saved_vars;
    Array capture_names;
    if (lambda_dict.has("__vg_captures")) {
        Dictionary captures = lambda_dict["__vg_captures"];
        capture_names = captures.keys();
        for (int i = 0; i < capture_names.size(); i++) {
            String cname = capture_names[i];
            if (variables.has(cname)) saved_vars[cname] = variables[cname];
            variables[cname] = captures[capture_names[i]];
        }
    }
    Array param_names = lambda_dict["__vg_params"];
    for (int i = 0; i < param_names.size(); i++) {
        String pname = param_names[i];
        if (variables.has(pname)) saved_vars[pname] = variables[pname];
        if (i < call_args.size()) {
            variables[pname] = call_args[i];
        } else {
            variables[pname] = Variant();
        }
    }

    Variant lambda_result;
    if (lam->is_arrow && lam->body_expression) {
        lambda_result = evaluate_expression(lam->body_expression);
    } else {
        // Block lambda: save current_sub, set synthetic context for Return statement
        SubDefinition* prev_sub = current_sub;
        ErrorState prev_error = error_state;
        // Create a temporary sub definition for block lambda context
        SubDefinition lambda_sub;
        lambda_sub.name = "__lambda";
        lambda_sub.type = SubDefinition::TYPE_FUNCTION;
        current_sub = &lambda_sub;
        variables["__lambda"] = Variant(); // Initialize return variable

        for (int i = 0; i < lam->body_statements.size(); i++) {
            execute_statement(lam->body_statements[i]);
            // Check for Return statement (sets EXIT_SUB)
            if (error_state.has_error && error_state.mode == ErrorState::EXIT_SUB) {
                break;
            }
            if (variables.has("__vg_return_value")) {
                lambda_result = variables["__vg_return_value"];
                variables.erase("__vg_return_value");
                break;
            }
        }
        // Get return value: Return X sets variables["__lambda"]
        if (variables.has("__lambda") && variables["__lambda"].get_type() != Variant::NIL) {
            lambda_result = variables["__lambda"];
        }
        variables.erase("__lambda");
        // Clear EXIT_SUB state (not a real error for lambdas)
        if (error_state.has_error && error_state.mode == ErrorState::EXIT_SUB) {
            error_state = prev_error;
        }
        current_sub = prev_sub;
    }

    // Restore saved variables
    for (int i = 0; i < param_names.size(); i++) {
        String pname = param_names[i];
        if (saved_vars.has(pname)) {
            variables[pname] = saved_vars[pname];
        } else {
            variables.erase(pname);
        }
    }
    for (int i = 0; i < capture_names.size(); i++) {
        String cname = capture_names[i];
        if (saved_vars.has(cname)) {
            variables[cname] = saved_vars[cname];
        } else {
            variables.erase(cname);
        }
    }
    return lambda_result;
}

void VisualGasicInstance::_send_variables_to_debugger(EngineDebugger* debugger) {
    if (!debugger) return;
    Array data;
    data.push_back(get_debug_globals());
    debugger->send_message("visualgasic:variables_list", data);
}

void VisualGasicInstance::_send_call_stack_to_debugger(EngineDebugger* debugger) {
    // Send current call stack to the editor
    if (!debugger) return;
    
    Array call_stack = VisualGasicLanguage::get_call_stack_array();
    
    Array data;
    data.push_back(call_stack);
    debugger->send_message("visualgasic:call_stack", data);
}

bool VisualGasicInstance::is_byref_writeback_target(ExpressionNode* target) {
    if (!target) {
        return false;
    }
    if (target->type == ExpressionNode::VARIABLE || target->type == ExpressionNode::MEMBER_ACCESS) {
        return true;
    }
    if (target->type == ExpressionNode::ARRAY_ACCESS) {
        ArrayAccessNode* aa = (ArrayAccessNode*)target;
        return aa->base && aa->base->type == ExpressionNode::VARIABLE && !aa->indices.is_empty();
    }
    if (target->type == ExpressionNode::EXPRESSION_CALL) {
        // parse_expression represents arr(i) as CallExpression("arr", [i]).
        // Nested calls like AddTwo(1, 2) must not be treated as array L-values.
        CallExpression* call = (CallExpression*)target;
        if (call->base_object || call->arguments.is_empty()) {
            return false;
        }
        String name = call->method_name;
        Variant container;
        if (get_variable(name, container)) {
            if (container.get_type() == Variant::ARRAY) {
                return true;
            }
            if (call->arguments.size() != 1) return false;
            if (container.get_type() == Variant::DICTIONARY) return true;
            if (container.get_type() >= Variant::PACKED_BYTE_ARRAY && container.get_type() <= Variant::PACKED_COLOR_ARRAY) {
                return true;
            }
            if (container.get_type() == Variant::OBJECT) {
                Object* obj = container;
                if (obj && obj->has_method("PeekByte")) {
                    return true;
                }
            }
        }
        return false;
    }
    return false;
}

static Vector<ExpressionNode *> *vg_byref_index_list(ExpressionNode *node) {
    ExpressionNode *root = node;
    while (root && root->type == ExpressionNode::MEMBER_ACCESS) {
        root = ((MemberAccessNode *)root)->base_object;
    }
    if (root && root->type == ExpressionNode::ARRAY_ACCESS) {
        return &((ArrayAccessNode *)root)->indices;
    }
    if (root && root->type == ExpressionNode::EXPRESSION_CALL) {
        CallExpression *call = (CallExpression *)root;
        if (call->base_object) {
            return nullptr;
        }
        return &call->arguments;
    }
    return nullptr;
}

ExpressionNode *VisualGasicInstance::freeze_byref_lvalue(ExpressionNode *target) {
    if (!target || !is_byref_writeback_target(target)) {
        return nullptr;
    }
    Vector<ExpressionNode *> *indices = vg_byref_index_list(target);
    if (!indices || indices->is_empty()) {
        return nullptr;
    }
    ExpressionNode *root = target;
    while (root && root->type == ExpressionNode::MEMBER_ACCESS) {
        root = ((MemberAccessNode *)root)->base_object;
    }
    // pts(i).X is a member whose base must itself be an indexing lvalue.
    // A nested call under a member is not an array slot.
    if (root != target && !is_byref_writeback_target(root)) {
        return nullptr;
    }
    bool dynamic = false;
    for (int i = 0; i < indices->size(); i++) {
        ExpressionNode *idx = (*indices)[i];
        if (!idx || idx->type != ExpressionNode::LITERAL) {
            dynamic = true;
            break;
        }
    }
    if (!dynamic) {
        return nullptr;
    }

    ExpressionNode *frozen = target->duplicate();
    Vector<ExpressionNode *> *frozen_indices = vg_byref_index_list(frozen);
    if (!frozen_indices || frozen_indices->size() != indices->size()) {
        delete frozen;
        return nullptr;
    }
    Vector<ExpressionNode *> &dst = *frozen_indices;
    for (int i = 0; i < indices->size(); i++) {
        ExpressionNode *idx = (*indices)[i];
        if (idx && idx->type == ExpressionNode::LITERAL) {
            continue;
        }
        Variant value;
        if (idx) {
            // Keep the value even when the index raises. Dropping the duplicate
            // here made the caller evaluate the original index again, and a
            // pre-existing has_error is not a new failure of this index.
            value = evaluate_expression(idx);
        }
        LiteralNode *lit = new LiteralNode();
        lit->value = value;
        delete dst[i];
        dst.write[i] = lit;
    }
    return frozen;
}

void VisualGasicInstance::assign_to_target(ExpressionNode* target, Variant val) {
    if (target->type == ExpressionNode::VARIABLE) {
         String name = ((VariableNode*)target)->name;
         assign_variable(name, val);
    } 
    else if (target->type == ExpressionNode::MEMBER_ACCESS) {
         MemberAccessNode* ma = (MemberAccessNode*)target;
         ExpressionNode *root = ma->base_object;
         while (root && root->type == ExpressionNode::MEMBER_ACCESS) {
             root = ((MemberAccessNode*)root)->base_object;
         }
         Vector<ExpressionNode*> *indices = nullptr;
         if (root && root->type == ExpressionNode::ARRAY_ACCESS) {
             indices = &((ArrayAccessNode*)root)->indices;
         } else if (root && root->type == ExpressionNode::EXPRESSION_CALL &&
                 is_byref_writeback_target(root)) {
             indices = &((CallExpression*)root)->arguments;
         }
         bool freeze_indices = false;
         if (indices) {
             for (int i = 0; i < indices->size(); i++) {
                 if ((*indices)[i]->type != ExpressionNode::LITERAL) freeze_indices = true;
             }
         }
         if (freeze_indices) {
             // Read and recursive writeback must use the same evaluated indices.
             ExpressionNode *frozen = target->duplicate();
             ExpressionNode *frozen_root = frozen;
             while (frozen_root->type == ExpressionNode::MEMBER_ACCESS) {
                 frozen_root = ((MemberAccessNode*)frozen_root)->base_object;
             }
             Vector<ExpressionNode*> &frozen_indices = frozen_root->type == ExpressionNode::ARRAY_ACCESS
                     ? ((ArrayAccessNode*)frozen_root)->indices : ((CallExpression*)frozen_root)->arguments;
             for (int i = 0; i < indices->size(); i++) {
                 LiteralNode *literal = new LiteralNode();
                 literal->value = evaluate_expression((*indices)[i]);
                 delete frozen_indices[i];
                 frozen_indices.write[i] = literal;
             }
             assign_to_target(frozen, val);
             delete frozen;
             return;
         }
         Variant base = evaluate_expression(ma->base_object);

         // Error on Nothing/Null base — user likely has a typo or control doesn't exist
         if (base.get_type() == Variant::NIL) {
             String base_name = "?";
             if (ma->base_object && ma->base_object->type == ExpressionNode::VARIABLE) {
                 base_name = ((VariableNode*)ma->base_object)->name;
             }
             raise_error("Object variable not set: '" + base_name + "' is Nothing (cannot access ." + ma->member_name + ")");
             return;
         }

         // VG class instance member assignment (object ID is an integer)
         if (base.get_type() == Variant::INT) {
             int obj_id = (int)base;
             if (object_instances.has(obj_id)) {
                 set_object_member(obj_id, ma->member_name, val);
                 return;
             }
         }

         if (base.get_type() == Variant::DICTIONARY) {
             Dictionary dict = base;
             // Strict struct member type checking
             if (dict.has(STRUCT_TYPE_KEY_CSTR)) {
                 String struct_type = dict[STRUCT_TYPE_KEY_CSTR];
                 String member_name = ma->member_name;
                 val = coerce_struct_member(struct_type, member_name, val, &member_name);
                 dict[member_name] = val;
             } else {
                 dict[ma->member_name] = val;
             }
             // Dictionaries are RefCounted handles, so modification sticks.
         } 
         else if (base.get_type() == Variant::OBJECT) {
             Object* obj = base;
             String prop_name = ma->member_name;
             
             // VB6 Property Aliasing — shared helper handles all 55+ aliases
             if (obj) {
                 if (_vb6_write_property(obj, prop_name, val)) {
                     // Fire _Change event for data-changing properties (VB6 compat)
                     if (prop_name == "Text" || prop_name == "Caption" || prop_name == "Value") {
                         Node* _ce_node = Object::cast_to<Node>(obj);
                         if (_ce_node) {
                             String _ce_sub = String(_ce_node->get_name()) + "_Change";
                             bool _ce_found = false;
                             call_internal(_ce_sub, Array(), _ce_found);
                         }
                     }
                     return;
                 }
                 
                 // Tree: Rows, Cols (not in shared helper — AST-specific)
                 if (obj->is_class("Tree")) {
                     if (prop_name == "Rows") {
                         Tree *t = Object::cast_to<Tree>(obj);
                         TreeItem *root = t->get_root();
                         if (root) {
                             int current = root->get_child_count();
                             int target_count = (int)val;
                             if (target_count > current) {
                                 for(int k=0; k < (target_count - current); k++) t->create_item(root);
                             } else if (target_count < current) {
                                  while(root->get_child_count() > target_count) {
                                      memdelete(root->get_child(root->get_child_count() - 1));
                                  }
                             }
                         }
                         return;
                     }
                     if (prop_name == "Cols") {
                         Object::cast_to<Tree>(obj)->set_columns((int)val);
                         return;
                     }
                 }
                 
                 // Range: Min, Max (not in shared helper — AST-specific)
                 if (obj->is_class("Range")) {
                      if (prop_name == "Min") { obj->set("min_value", val); return; }
                      if (prop_name == "Max") { obj->set("max_value", val); return; }
                 }
                 
                 // Timer.Enabled (start/stop)
                 if (obj->is_class("Timer") && prop_name == "Enabled") {
                      if ((bool)val) obj->call("start"); else obj->call("stop");
                      return;
                 }
             }

             if (obj) {
                 obj->set(prop_name, val);
                 // Fallback to snake_case (e.g. Text -> text)
                 if (obj->get(prop_name).get_type() == Variant::NIL && obj->get(prop_name.to_snake_case()).get_type() != Variant::NIL) {
                      obj->set(prop_name.to_snake_case(), val);
                 }
             }
         }
         else {
             // Handling Value Types (Vector2, etc.) for L-Value assignment
             // E.g. V.x = 10. `base` is V (copy). `base.set_named("x", 10)` modifes copy.
             // We modify the base value, then write it back to the base object (recursively).
             
             bool valid = false;
             base.set_named(ma->member_name, val, valid);
             
             if (!valid) {
                 // Try snake_case fallback
                 base.set_named(ma->member_name.to_snake_case(), val, valid);
             }
             if (!valid && base.get_type() == Variant::COLOR) {
                 // Same Red/Green/Blue/Alpha aliases the bytecode VM accepts.
                 const String lm = ma->member_name.to_lower();
                 const char *ch = lm == "red" ? "r" : lm == "green" ? "g" : lm == "blue" ? "b" : lm == "alpha" ? "a" : nullptr;
                 if (ch) base.set_named(ch, val, valid);
             }

             if (valid) {
                 assign_to_target(ma->base_object, base);
                 return;
             }
             
             raise_error("Member assignment failed or not supported for this type: " + ma->member_name);
         }
    } 
    else if (target->type == ExpressionNode::ARRAY_ACCESS) {
         ArrayAccessNode* aa = (ArrayAccessNode*)target;
         
         // Get the variable name from the base
         String var_name;
         if (aa->base->type == ExpressionNode::VARIABLE) {
             var_name = ((VariableNode*)aa->base)->name;
         }
         
         Variant base = evaluate_expression(aa->base);

         // VB6 Dictionary.Item("key") = value pattern
         // Parser sees this as ArrayAccess(MemberAccess(dict, "Item"), [key])
         // We need to detect this and treat it as dict[key] = value
         if (base.get_type() == Variant::NIL && aa->base->type == ExpressionNode::MEMBER_ACCESS) {
             MemberAccessNode* ma = (MemberAccessNode*)aa->base;
             if (ma->member_name.nocasecmp_to("Item") == 0 && aa->indices.size() > 0) {
                 Variant dict_base = evaluate_expression(ma->base_object);
                 if (dict_base.get_type() == Variant::DICTIONARY) {
                     Dictionary d = dict_base;
                     Variant key = vg_dictionary_key(evaluate_expression(aa->indices[0]));
                     d[key] = val;
                     // Write back the dictionary to the source variable
                     if (ma->base_object->type == ExpressionNode::VARIABLE) {
                         String vn = ((VariableNode*)ma->base_object)->name;
                         assign_variable(vn, d);
                     }
                     return;
                 }
             }
         }

         if (base.get_type() == Variant::DICTIONARY) {
             if (aa->indices.size() > 0) {
                 Dictionary d = base;
                 Variant key = vg_dictionary_key(evaluate_expression(aa->indices[0]));
                 d[key] = val;
                 // Write back the dictionary to the variable
                 if (!var_name.is_empty()) {
                     assign_variable(var_name, d);
                 }
                 return;
             }
         }

         if (base.get_type() == Variant::OBJECT) {
             // MemoryBuffer byte-indexing: buf(i) = value -> buf.PokeByte(i, value)
             Object* obj = base;
             if (obj && aa->indices.size() == 1 && obj->has_method("PokeByte")) {
                 Variant idx = evaluate_expression(aa->indices[0]);
                 obj->call("PokeByte", idx, val);
                 return;
             }
         }

         if (vgidx::is_sequence(base.get_type()) && aa->indices.size() == 1) {
             int64_t idx = vgidx::vb_int(evaluate_expression(aa->indices[0]));
             const vgidx::StoreResult sr = vgidx::store(base, idx, val);
             if (sr == vgidx::STORE_OUT_OF_RANGE) {
                 raise_error("Array subscript out of range", 9);
                 return;
             }
             if (sr == vgidx::STORE_TYPE_MISMATCH) {
                 raise_error("Type mismatch", 13);
                 return;
             }
             if (sr == vgidx::STORE_OK) {
                 if (!var_name.is_empty()) {
                     assign_variable(var_name, base);
                 }
                 return;
             }
         }

         if (base.get_type() != Variant::ARRAY) {
             raise_error("Expected Array for index access");
             return;
         }

         // Evaluate all indices upfront
         Vector<int64_t> indices;
         indices.resize(aa->indices.size());
         for (int i = 0; i < aa->indices.size(); i++) {
             indices.write[i] = (int64_t)evaluate_expression(aa->indices[i]);
         }

         // Simple 1D case
         if (indices.size() == 1) {
             Array arr = base;
             int idx = (int)indices[0];
             if (idx < 0 || idx >= arr.size()) {
                 raise_error("Array subscript out of range", 9);
                 return;
             }
             arr[idx] = val;
             if (!var_name.is_empty()) {
                 assign_variable(var_name, arr);
             }
             return;
         }

         // Multi-dimensional case: need to properly propagate changes back
         Vector<Array> arr_stack;
         Vector<int> idx_stack;
         Array root_arr = base;
         arr_stack.push_back(root_arr);

         // Navigate to the target, building a stack of arrays
         for (int i = 0; i < indices.size() - 1; i++) {
             int idx = (int)indices[i];
             Array current = arr_stack[arr_stack.size() - 1];
             if (idx < 0 || idx >= current.size()) {
                 raise_error("Array subscript out of range", 9);
                 return;
             }
             if (current[idx].get_type() != Variant::ARRAY) {
                 raise_error("Array assignment base must be an array");
                 return;
             }
             idx_stack.push_back(idx);
             arr_stack.push_back(current[idx]);
         }

         // Set the value in the innermost array
         Array innermost = arr_stack[arr_stack.size() - 1];
         int last_idx = (int)indices[indices.size() - 1];
         if (last_idx < 0 || last_idx >= innermost.size()) {
             raise_error("Array subscript out of range", 9);
             return;
         }
         innermost[last_idx] = val;
         // CRITICAL: Store the modified innermost back into arr_stack
         arr_stack.write[arr_stack.size() - 1] = innermost;

         // Propagate changes back up the stack
         for (int i = arr_stack.size() - 2; i >= 0; i--) {
             Array parent = arr_stack[i];
             int parent_idx = idx_stack[i];
             parent[parent_idx] = arr_stack[i + 1];
             arr_stack.write[i] = parent;
         }

         if (!var_name.is_empty()) {
             assign_variable(var_name, arr_stack[0]);
         }
    }
    else if (target->type == ExpressionNode::EXPRESSION_CALL) {
         CallExpression *call = (CallExpression *)target;
         if (call->base_object) {
             raise_error("Assignment to method calls is not supported");
             return;
         }
         String name = call->method_name;
         VariableNode base_var;
         base_var.name = name;
         Variant container = evaluate_expression(&base_var);
         if (container.get_type() == Variant::DICTIONARY) {
             if (call->arguments.size() != 1) {
                 raise_error("Dictionary assignment requires a single key");
                 return;
             }
             Dictionary dict = container;
             Variant key = vg_dictionary_key(evaluate_expression(call->arguments[0]));
             dict[key] = val;
             assign_variable(name, dict);
             return;
         }
         if (vgidx::is_sequence(container.get_type()) && container.get_type() != Variant::ARRAY
                 && call->arguments.size() == 1) {
             int64_t idx = vgidx::vb_int(evaluate_expression(call->arguments[0]));
             const vgidx::StoreResult sr = vgidx::store(container, idx, val);
             if (sr == vgidx::STORE_OUT_OF_RANGE) {
                 raise_error("Array subscript out of range", 9);
                 return;
             }
             if (sr == vgidx::STORE_TYPE_MISMATCH) {
                 raise_error("Type mismatch", 13);
                 return;
             }
             if (sr == vgidx::STORE_OK) {
                 assign_variable(name, container);
                 return;
             }
         }
         if (container.get_type() == Variant::ARRAY) {
             if (call->arguments.is_empty()) {
                 raise_error("Array assignment missing indices");
                 return;
             }
             Vector<int64_t> indices;
             indices.resize(call->arguments.size());
             for (int i = 0; i < call->arguments.size(); i++) {
                 indices.write[i] = (int64_t)evaluate_expression(call->arguments[i]);
             }

             // For multi-dimensional arrays, we need to track the path of arrays
             // so we can rebuild and reassign the entire structure
             if (indices.size() == 1) {
                 // Simple 1D case
                 Array arr = container;
                 int idx = (int)indices[0];
                 if (idx < 0 || idx >= arr.size()) {
                     raise_error("Array subscript out of range", 9);
                     return;
                 }
                 arr[idx] = val;
                 assign_variable(name, arr);
                 return;
             }

             // Multi-dimensional case: need to properly propagate changes back
             Vector<Array> arr_stack;
             Vector<int> idx_stack;
             Array root_arr = container;
             arr_stack.push_back(root_arr);

             // Navigate to the target, building a stack of arrays
             for (int i = 0; i < indices.size() - 1; i++) {
                 int idx = (int)indices[i];
                 Array current = arr_stack[arr_stack.size() - 1];
                 if (idx < 0 || idx >= current.size()) {
                     raise_error("Array subscript out of range", 9);
                     return;
                 }
                 if (current[idx].get_type() != Variant::ARRAY) {
                     raise_error("Array assignment base must be an array");
                     return;
                 }
                 idx_stack.push_back(idx);
                 arr_stack.push_back(current[idx]);
             }

             // Set the value in the innermost array
             Array innermost = arr_stack[arr_stack.size() - 1];
             int last_idx = (int)indices[indices.size() - 1];
             if (last_idx < 0 || last_idx >= innermost.size()) {
                 raise_error("Array subscript out of range", 9);
                 return;
             }
             innermost[last_idx] = val;

             arr_stack.write[arr_stack.size() - 1] = innermost;
             // Propagate changes back up the stack
             for (int i = arr_stack.size() - 2; i >= 0; i--) {
                 Array parent = arr_stack[i];
                 int parent_idx = idx_stack[i];
                 parent[parent_idx] = arr_stack[i + 1];
                 arr_stack.write[i] = parent;
             }

             assign_variable(name, arr_stack[0]);
             return;
         }
         String err = "Unsupported array assignment base";
         if (!name.is_empty()) {
             err += ": " + name;
         }
         err += " (type " + Variant::get_type_name(container.get_type()) + ")";
         raise_error(err);
    }
}

// CallByName support — call a VG sub/function by string name
Variant VisualGasicInstance::call_method_by_name(const String &p_name, const Array &p_args) {
    if (!script.is_valid()) {
        raise_error("CallByName: no script loaded", 35);
        return Variant();
    }
    VisualGasicScript *vs = Object::cast_to<VisualGasicScript>(script.ptr());
    if (!vs || !vs->ast_root) {
        raise_error("CallByName: no AST available", 35);
        return Variant();
    }
    // Search for the sub/function in the AST
    for (int i = 0; i < vs->ast_root->subs.size(); i++) {
        if (vs->ast_root->subs[i]->name.nocasecmp_to(p_name) == 0) {
            // Found it — invoke via call_internal
            bool found = false;
            Variant result = call_internal(p_name, p_args, found);
            if (found) return result;
            return Variant();
        }
    }
    if (p_name.nocasecmp_to("Vector2i") == 0 || p_name.nocasecmp_to("Vector3i") == 0 ||
        p_name.nocasecmp_to("Vector4i") == 0 || p_name.nocasecmp_to("Rect2i") == 0) {
        UtilityFunctions::print("[CALL_INC_ERROR_POINT] About to raise error for: " + p_name);
    }
    raise_error("[FROM CALL_INC_2870] Sub or Function not defined: " + p_name, 35);
    return Variant();
}
