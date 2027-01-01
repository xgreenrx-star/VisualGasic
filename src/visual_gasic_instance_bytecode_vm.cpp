// ============================================================================
// Bytecode VM execution — extracted from visual_gasic_instance.cpp
// ============================================================================
#include "visual_gasic_instance.h"
#include "vg_engine_builtins.h"
#include "visual_gasic_collection.h"
#include "visual_gasic_godot_ctors.h"
#include "visual_gasic_instance_internal.h"
#include "vg_variant_fast.h"
#include "vg_indexed_store.h"
#include "visual_gasic_language.h"
#include "visual_gasic_evidence.h"
#include "visual_gasic_sem_path.h"
#include "visual_gasic_parser.h"
#include "visual_gasic_builtins.h"
#include "vg_godot_owner_builtins.h"
#include "vg_connect.h"
#include "vg_autoloads.h"
#include "visual_gasic_debugger.h"
#include "visual_gasic_profiler.h"
#include "visual_gasic_optimizer.h"   // instruction_size(): inline-frame eligibility scan
#include "visual_gasic_vm_fastloop.h" // lean loop for the simple opcodes
#ifndef VG_WEB_BUILD
#include "visual_gasic_jit_tier2.h"
#include "visual_gasic_jit_tier3.h"
#include "visual_gasic_task.h"
#include "python_bridge/visual_gasic_py_facade.h"
#endif
#include "gasic_ai_controller.h"
#include "visual_gasic_comm.h"
#include "visual_gasic_memory_buffer.h"
#include "visual_gasic_qb_screen.h"
#include <cmath>  // ::sin, ::cos, ::sqrt, ::tan, ::atan2, ::floor, ::ceil, ::exp, ::log

#if defined(__GNUC__) || defined(__clang__)
#define VG_COLD_LAMBDA __attribute__((noinline, cold))
#define VG_LIKELY(x) __builtin_expect(!!(x), 1)
#define VG_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define VG_COLD_LAMBDA
#define VG_LIKELY(x) (x)
#define VG_UNLIKELY(x) (x)
#endif

namespace {

struct VgAwaitTaskState {
    bool recognized = false;
    bool is_complete = false;
    bool is_failed = false;
    String error;
};

static VgAwaitTaskState vg_inspect_await_task(const Variant &awaited) {
    VgAwaitTaskState st;
    if (vgfast::vtype(awaited) != Variant::OBJECT) {
        return st;
    }
    Object *obj = Object::cast_to<Object>(awaited);
    if (!obj) {
        return st;
    }
#ifndef VG_WEB_BUILD
    Ref<PyAsyncTask> py_task = awaited;
    if (py_task.is_valid()) {
        st.recognized = true;
        st.is_complete = py_task->get_is_complete();
        st.is_failed = py_task->get_is_failed();
        st.error = py_task->get_error();
        return st;
    }
    Ref<VGTask> vg_task = awaited;
    if (vg_task.is_valid()) {
        st.recognized = true;
        st.is_complete = vg_task->get_is_complete();
        st.is_failed = vg_task->get_is_failed();
		if (vg_task->get_is_cancelled()) { st.is_failed = true; st.error = "Await task was cancelled"; return st; }
        st.error = vg_task->get_error();
        return st;
    }
#endif
    if (obj->get_class() == "GDScriptFunctionState" ||
            (obj->has_signal("completed") && obj->has_method("is_valid") &&
             String(obj->get_class()).contains("FunctionState"))) {
        st.recognized = true;
        st.is_complete = false;
        return st;
    }
    if (obj->has_method("get_is_complete") || obj->has_method("get_is_running")) {
        st.recognized = true;
        if (obj->has_method("get_is_complete")) {
            st.is_complete = obj->call("get_is_complete");
        }
        if (obj->has_method("get_is_failed")) {
            st.is_failed = obj->call("get_is_failed");
        }
		if (obj->has_method("get_is_cancelled") && (bool)obj->call("get_is_cancelled")) {
			st.is_failed = true; st.error = "Await task was cancelled"; return st;
		}
        if (obj->has_method("get_error")) {
            Variant v_err = obj->call("get_error");
            if (vgfast::vtype(v_err) == Variant::STRING) {
                st.error = v_err;
            }
        }
        return st;
    }
    Variant v_complete = obj->get("IsComplete");
    Variant v_failed = obj->get("IsFailed");
    if (vgfast::vtype(v_complete) == Variant::BOOL || vgfast::vtype(v_failed) == Variant::BOOL) {
        st.recognized = true;
        st.is_complete = vgfast::vtype(v_complete) == Variant::BOOL && (bool)v_complete;
        st.is_failed = vgfast::vtype(v_failed) == Variant::BOOL && (bool)v_failed;
        if (st.is_failed) {
            Variant v_err = obj->get("Error");
            if (vgfast::vtype(v_err) == Variant::STRING) {
                st.error = v_err;
            }
        }
    }
    return st;
}

} // namespace

// POSIX unlink / Win32 DeleteFile for Kill symlink fallback
#if defined(__linux__) || defined(__APPLE__) || defined(__unix__)
#include <unistd.h>
#endif
#if defined(_WIN32)
#include <windows.h>
#endif

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/text_edit.hpp>
#include <godot_cpp/classes/accept_dialog.hpp>
#include <godot_cpp/classes/confirmation_dialog.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/rigid_body2d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/classes/circle_shape2d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/sphere_mesh.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/system_font.hpp>
#include <godot_cpp/classes/font_variation.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/style_box_empty.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/texture_rect.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/check_box.hpp>
#include <godot_cpp/classes/check_button.hpp>
#include <godot_cpp/classes/spin_box.hpp>
#include <godot_cpp/classes/tab_container.hpp>
#include <godot_cpp/classes/rich_text_label.hpp>
#include <godot_cpp/classes/gpu_particles2d.hpp>
#include <godot_cpp/classes/gpu_particles3d.hpp>
#include <godot_cpp/classes/particle_process_material.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/progress_bar.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/v_slider.hpp>
#include <godot_cpp/classes/item_list.hpp>
#include <godot_cpp/classes/tree.hpp>
#include <godot_cpp/classes/tree_item.hpp>
#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/kinematic_collision2d.hpp>
#include <godot_cpp/classes/kinematic_collision3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/variant_internal.hpp>
// Pass 1 — value-type field access (May 11 2026)
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/plane.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/basis.hpp>
#include <godot_cpp/variant/vector4.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/godot.hpp>

#include <cstdlib>
#include <limits>
#include <atomic>
#include <mutex>
#include <godot_cpp/classes/worker_thread_pool.hpp>

// Data block for bytecode Parallel For group task.
struct PForBytecodeData {
    VisualGasicInstance* instance;
    BytecodeChunk* chunk;
    SubDefinition* func;
    int body_start_ip;
    int body_end_ip;
    int var_slot;
    bool needs_lock;  // true only when body contains OP_LOCK
    std::vector<int64_t> indices;
    std::atomic<bool> any_error{false};
    Vector<Variant> parent_locals;  // snapshot of parent scope locals for lock-free workers
};

// Out-of-line VG_STACK_TRACE reporter.  push_value (in execute_bytecode) is a
// generic lambda inlined at hundreds of opcode sites; inlining this print's
// variadic Variant argument array at each site gave every copy its own unshared
// stack slot under -fno-exceptions, bloating execute_bytecode's frame from
// ~4.6 KB to ~23 KB and overflowing the 8 MB stack at ~350 levels of VG
// recursion.  Keep it out of line.
static _NO_INLINE_ void vg_stack_trace_report(uint64_t depth, int op, int offset) {
	UtilityFunctions::print("[VG_STACK_TRACE] depth=", (int64_t)depth,
		" op=", op,
		" offset=", offset);
}

// Thread-local flag: set to true inside WorkerThreadPool callbacks so that
// execute_bytecode() can skip non-thread-safe debug/profiling code.
static thread_local bool tl_on_worker_thread = false;

bool vg_evidence_on_worker_thread() {
    return tl_on_worker_thread;
}

// RAII guard that sets tl_on_worker_thread for the scope of a worker callback.
struct WorkerThreadGuard {
    bool prev;
    WorkerThreadGuard() : prev(tl_on_worker_thread) { tl_on_worker_thread = true; }
    ~WorkerThreadGuard() { tl_on_worker_thread = prev; }
};

// Static group-worker callback for bytecode Parallel For.
// Lock-free path: each worker gets its own locals snapshot + thread-local
// VM state inside execute_bytecode, achieving true parallel execution.
// Locked path (body contains Lock/Unlock): GIL-style serialisation so
// shared accumulator patterns work correctly through variables[].
void VisualGasicInstance::_pfor_bytecode_worker(void* user_data, uint32_t index) {
    WorkerThreadGuard _wg;  // Mark this thread as a worker for execute_bytecode
    PForBytecodeData* d = static_cast<PForBytecodeData*>(user_data);
    if (d->any_error.load(std::memory_order_relaxed)) return;

    VisualGasicInstance* inst = d->instance;

    if (d->needs_lock) {
        // Locked path: body uses Lock/Unlock — serialise through variables[].
        std::lock_guard<std::recursive_mutex> lock(inst->instance_mutex_);

        bool saved_vs = inst->needs_var_sync;
        inst->needs_var_sync = true;

        if (d->var_slot >= 0 && d->var_slot < d->chunk->local_names.size()) {
            String var_name = d->chunk->local_names[d->var_slot];
            if (!var_name.is_empty()) {
                inst->variables[var_name] = Variant(d->indices[index]);
            }
        }

        Variant ret;
        bool ok = inst->execute_bytecode(d->chunk, d->func, ret,
                                          d->body_start_ip, d->body_end_ip,
                                          nullptr);
        if (!ok) {
            d->any_error.store(true, std::memory_order_relaxed);
        }

        inst->needs_var_sync = saved_vs;
    } else {
        // Lock-free path: each worker gets isolated locals + thread-local VM.
        // No mutex, no shared Dictionary access — true parallel execution.
        // Godot Vector is COW so this copy is cheap until the worker writes.
        Vector<Variant> worker_locals = d->parent_locals;
        if (d->var_slot >= 0 && d->var_slot < worker_locals.size()) {
            worker_locals.write[d->var_slot] = Variant(d->indices[index]);
        }

        Variant ret;
        bool ok = inst->execute_bytecode(d->chunk, d->func, ret,
                                          d->body_start_ip, d->body_end_ip,
                                          &worker_locals);
        if (!ok) d->any_error.store(true, std::memory_order_relaxed);
    }
}

// Data block for bytecode Task.Run submitted to WorkerThreadPool.
struct TaskRunBCData {
    VisualGasicInstance* instance;
    BytecodeChunk* chunk;
    SubDefinition* func;
    int body_start_ip;
    int body_end_ip;
    String task_name;
    int task_idx;
    std::atomic<bool> error{false};
};

// Static worker callback for bytecode Task.Run.
void VisualGasicInstance::_task_run_bc_worker(void* user_data) {
    WorkerThreadGuard _wg;  // Mark this thread as a worker for execute_bytecode
    TaskRunBCData* d = static_cast<TaskRunBCData*>(user_data);
    VisualGasicInstance* inst = d->instance;
    std::lock_guard<std::recursive_mutex> lock(inst->instance_mutex_);

    bool saved_var_sync = inst->needs_var_sync;
    inst->needs_var_sync = true;

    Variant ret;
    bool ok = inst->execute_bytecode(d->chunk, d->func, ret,
                                      d->body_start_ip, d->body_end_ip,
                                      nullptr);
    if (!ok) {
        d->error.store(true, std::memory_order_relaxed);
    }

    inst->needs_var_sync = saved_var_sync;

    if (d->task_idx < (int)inst->active_tasks.size()) {
        inst->active_tasks.write[d->task_idx].is_completed = true;
        inst->active_tasks.write[d->task_idx].result = ok ? Variant("Task completed") : Variant("Task failed");
    }
    inst->task_results[d->task_name] = ok ? Variant("Task completed") : Variant("Task failed");
}

#if defined(_MSC_VER)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
// Packed*Array constructor names → Variant type (NIL when not a packed ctor).
// Shared by OP_NEW_OBJECT and OP_NEW_PACKED_LITERAL; both memoise the result
// per call site in MemberNameCacheEntry::new_object_kind (10 + type).
static Variant::Type vg_packed_type_from_name(const String &class_name) {
    static const struct { const char *name; Variant::Type type; } _packed_ctors[] = {
        { "PackedByteArray", Variant::PACKED_BYTE_ARRAY },
        { "PackedInt32Array", Variant::PACKED_INT32_ARRAY },
        { "PackedInt64Array", Variant::PACKED_INT64_ARRAY },
        { "PackedFloat32Array", Variant::PACKED_FLOAT32_ARRAY },
        { "PackedFloat64Array", Variant::PACKED_FLOAT64_ARRAY },
        { "PackedStringArray", Variant::PACKED_STRING_ARRAY },
        { "PackedVector2Array", Variant::PACKED_VECTOR2_ARRAY },
        { "PackedVector3Array", Variant::PACKED_VECTOR3_ARRAY },
        { "PackedColorArray", Variant::PACKED_COLOR_ARRAY },
        { "PackedVector4Array", Variant::PACKED_VECTOR4_ARRAY },
    };
    if (class_name.length() > 6 && (class_name[0] | 0x20) == 'p' && (class_name[1] | 0x20) == 'a') {
        for (const auto &pc : _packed_ctors) {
            if (class_name.nocasecmp_to(pc.name) == 0) {
                return pc.type;
            }
        }
    }
    return Variant::NIL;
}

// ── In-VM call frames ────────────────────────────────────────────────────────
// A call to a module-level fast_params Sub used to recurse through
// call_internal() → execute_bytecode(): resolving, binding, a fresh C++ frame
// of the (very large) interpreter function with all its guards and lambdas,
// the JIT probe, and the mirror-image teardown — about 3,000 instructions per
// call even for an empty body, which is where the Backlight City build spent
// a third of its time.  Bodies that pass this check instead switch frames
// INSIDE the running execute_bytecode: OP_CALL saves the caller's per-frame
// state in a VMInlineCallFrame, seeds the callee's locals and continues the
// same dispatch loop in the callee's code; reaching the end of that code (or
// OP_RETURN / OP_RETURN_VALUE) restores the caller and pushes the result.
//
// The body is eligible when everything call_internal would do for it is
// reproducible from the frame alone: slot-bound parameters (fast_params, no
// ByRef/ParamArray, precomputed coercions), no publishing of locals to
// workers, no Static locals, and none of the opcodes whose state lives in
// the C++ frame rather than the VM frame (Try/Catch, On Error, GoSub,
// With, Await, Parallel/Task bodies, fast VGDICT pools, Whenever
// registration).  Everything else — error propagation, the On Error Resume
// Next of the caller, globals rollback, locals recycling, the debugger view,
// the Function return coercion — is mirrored on the push/pop paths.
static bool vg_chunk_inline_eligible(BytecodeChunk *chunk, VisualGasic::SubDefinition *func) {
    if (chunk->inline_state != 0) {
        return chunk->inline_state > 0;
    }
    // globals_written is needed for the rollback snapshot; it is filled by
    // the first ordinary (recursive) run of the body, so decide after that.
    if (!chunk->globals_scan_done || !func) {
        return false;
    }
    bool ok = chunk->fast_params && !chunk->publishes_locals &&
            chunk->param_count == func->parameters.size() &&
            chunk->fast_param_coerce.size() == func->parameters.size();
    for (int i = 0; ok && i < func->parameters.size(); i++) {
        if (func->parameters[i].is_param_array) {
            ok = false;
        }
    }
    if (ok && func->type == VisualGasic::SubDefinition::TYPE_FUNCTION) {
        if (chunk->return_slot < 0 || chunk->return_slot >= chunk->local_count) {
            ok = false;
        } else if (chunk->fast_return_coerce < 0 && !func->return_type.is_empty()) {
            ok = false;   // call_internal would derive the init from the type string
        }
    }
    if (ok) {
        // Same rule as call_internal's static-locals persistence.
        if (func->has_static_locals_cache < 0) {
            int hs = 0;
            for (int si = 0; si < func->statements.size(); si++) {
                if (func->statements[si] && func->statements[si]->type == VisualGasic::STMT_DIM &&
                        ((VisualGasic::DimStatement *)func->statements[si])->is_static) { hs = 1; break; }
            }
            func->has_static_locals_cache = hs;
        }
        if (func->has_static_locals_cache != 0) {
            ok = false;
        }
    }
    if (ok) {
        const Vector<uint8_t> &code = chunk->code;
        int ip = 0;
        while (ip < code.size()) {
            switch (code[ip]) {
                case OP_SETUP_TRY: case OP_POP_TRY: case OP_THROW: case OP_RETHROW:
                case OP_ON_ERROR_RESUME_NEXT: case OP_ON_ERROR_GOTO: case OP_ON_ERROR_GOTO_0:
                case OP_RESUME: case OP_RESUME_NEXT: case OP_RESUME_CLEAR:
                case OP_GOSUB: case OP_RETURN_GOSUB:
                case OP_PUSH_WITH: case OP_POP_WITH: case OP_GET_WITH:
                case OP_AWAIT:
                case OP_PARALLEL_FOR_BEGIN: case OP_PARALLEL_FOR_END:
                case OP_TASK_RUN_BEGIN: case OP_TASK_RUN_END: case OP_TASK_WAIT:
                case OP_NEW_VGDICT: case OP_GET_VGDICT_LOCAL: case OP_SET_VGDICT_LOCAL:
                case OP_SUM_VGDICT_ALL_I64:
                case OP_REGISTER_WHENEVER: case OP_SUSPEND_WHENEVER: case OP_RESUME_WHENEVER:
                case OP_STOP:
                    ok = false;
                    break;
                default:
                    break;
            }
            if (!ok) break;
            const int len = VisualGasicOptimizer::instruction_size(code, ip);
            ip += len > 0 ? len : 1;
        }
    }
    chunk->inline_state = ok ? 1 : -1;
    return ok;
}

// A zero-argument function whose body is `Return <pod constant>`. The
// constant is what OP_RETURN_VALUE would push. A function that writes a
// global, takes a parameter, or does anything else is not this shape.
static bool vg_chunk_leaf_const(BytecodeChunk *chunk, VisualGasic::SubDefinition *func, Variant &out) {
    if (!chunk || !func || chunk->publishes_locals) {
        return false;
    }
    if (chunk->param_count != 0 || func->parameters.size() != 0) {
        return false;
    }
    if (!chunk->globals_written.is_empty()) {
        return false;
    }
    const uint8_t *code = chunk->code.ptr();
    const int n = chunk->code.size();
    int ip = 0;
    int cidx = -1;
    bool saw_const = false;
    bool saw_ret = false;
    while (ip < n) {
        const uint8_t op = code[ip];
        if (op == OP_DEBUG_LINE) {
            ip += 3;
            continue;
        }
        if (!saw_const && op == OP_CONSTANT && ip + 2 < n) {
            cidx = (int)code[ip + 1] | ((int)code[ip + 2] << 8);
            saw_const = true;
            ip += 3;
            continue;
        }
        if (saw_const && !saw_ret && op == OP_RETURN_VALUE) {
            saw_ret = true;
            ip += 1;
            continue;
        }
        return false;
    }
    if (!saw_const || !saw_ret || cidx < 0 || cidx >= chunk->constants.size()) {
        return false;
    }
    const Variant &c = chunk->constants[cidx];
    const Variant::Type t = vgfast::vtype(c);
    if (t != Variant::INT && t != Variant::FLOAT && t != Variant::BOOL && t != Variant::NIL) {
        return false;
    }
    out = c;
    return true;
}

// A one-argument ByVal Sub whose body adds that argument to one module
// number and returns. The constant index is the global's name. kind 2 is
// OP_ADD_F64, kind 3 is OP_ADD_I64. Anything else, including a Function,
// a ByRef parameter, or a second write, is not this shape.
struct VgGlobalAddShape {
    int8_t kind = 0;
    int8_t arg_left = 0;
    int8_t to_f64 = 0;
    int const_idx = -1;
};

static int vg_skip_noise(const Vector<uint8_t> &code, int ip) {
    const int n = code.size();
    while (ip < n) {
        const uint8_t op = code[ip];
        if (op == 0xFF) {
            ip += 1;
            continue;
        }
        if (op == OP_DEBUG_LINE) {
            ip += VisualGasicOptimizer::instruction_size(code, ip);
            continue;
        }
        break;
    }
    return ip;
}

static VgGlobalAddShape vg_chunk_global_add(BytecodeChunk *chunk, VisualGasic::SubDefinition *func) {
    VgGlobalAddShape shape;
    if (!chunk || !func || !chunk->fast_params || chunk->publishes_locals) {
        return shape;
    }
    if (chunk->param_count != 1 || func->parameters.size() != 1 || chunk->fast_param_coerce.size() != 1) {
        return shape;
    }
    if (func->type != VisualGasic::SubDefinition::TYPE_SUB) {
        return shape;
    }
    if (func->parameters[0].is_by_ref || func->parameters[0].is_param_array) {
        return shape;
    }
    const Vector<uint8_t> &code = chunk->code;
    const int n = code.size();
    int ip = vg_skip_noise(code, 0);
    bool arg_left = false;
    int gidx = -1;
    auto read_idx = [&](int at, int &out) -> bool {
        if (at < 0 || at + 2 >= n) {
            return false;
        }
        out = (int)code[at + 1] | ((int)code[at + 2] << 8);
        return out >= 0 && out < chunk->constants.size();
    };
    if (ip < n && code[ip] == OP_GET_GLOBAL) {
        if (!read_idx(ip, gidx)) {
            return shape;
        }
        ip = vg_skip_noise(code, ip + 3);
        if (ip + 1 >= n || code[ip] != OP_GET_LOCAL || code[ip + 1] != 0) {
            return shape;
        }
        ip = vg_skip_noise(code, ip + 2);
    } else if (ip + 1 < n && code[ip] == OP_GET_LOCAL && code[ip + 1] == 0) {
        arg_left = true;
        ip = vg_skip_noise(code, ip + 2);
        if (ip >= n || code[ip] != OP_GET_GLOBAL || !read_idx(ip, gidx)) {
            return shape;
        }
        ip = vg_skip_noise(code, ip + 3);
    } else {
        return shape;
    }
    if (ip >= n) {
        return shape;
    }
    int8_t kind = 0;
    if (code[ip] == OP_ADD_F64) {
        kind = 2;
    } else if (code[ip] == OP_ADD_I64) {
        kind = 3;
    } else {
        return shape;
    }
    ip = vg_skip_noise(code, ip + 1);
    // The compiler stores a binary of two variables in a temporary and
    // loads it back. The value is unchanged.
    if (ip + 1 < n && code[ip] == OP_SET_LOCAL) {
        const uint8_t slot = code[ip + 1];
        ip = vg_skip_noise(code, ip + 2);
        if (ip + 1 >= n || code[ip] != OP_GET_LOCAL || code[ip + 1] != slot) {
            return shape;
        }
        ip = vg_skip_noise(code, ip + 2);
    }
    // A Single target emits OP_TO_F64 when the sum was not inferred as a
    // float. ADD_F64 already pushed a float, so the conversion leaves it.
    // ADD_I64's integer becomes a float before the store.
    int8_t to_f64 = 0;
    if (ip < n && code[ip] == OP_TO_F64) {
        to_f64 = 1;
        ip = vg_skip_noise(code, ip + 1);
    }
    int stored = -1;
    if (ip >= n || code[ip] != OP_SET_GLOBAL || !read_idx(ip, stored) || stored != gidx) {
        return shape;
    }
    ip = vg_skip_noise(code, ip + 3);
    if (ip >= n || code[ip] != OP_RETURN) {
        return shape;
    }
    ip = vg_skip_noise(code, ip + 1);
    if (ip != n) {
        return shape;
    }
    shape.kind = kind;
    shape.arg_left = arg_left ? 1 : 0;
    shape.to_f64 = to_f64;
    shape.const_idx = gidx;
    return shape;
}

// A straight-line numeric Sub with at least one ByRef scalar. The lean loop
// runs the body without a frame. A jump, a call, a global, a string, or a
// divide stays on the ordinary call. The walk stops at OP_RETURN: the VM
// does too, so bytes after it are not part of the call.
static bool vg_chunk_byref_scalar(BytecodeChunk *chunk, VisualGasic::SubDefinition *func) {
    if (!chunk || !func || !chunk->fast_params || chunk->publishes_locals) {
        return false;
    }
    if (func->type != VisualGasic::SubDefinition::TYPE_SUB) {
        return false;
    }
    const int nparam = func->parameters.size();
    if (nparam < 1 || nparam > 8 || chunk->param_count != nparam ||
            chunk->fast_param_coerce.size() != nparam) {
        return false;
    }
    if (chunk->local_count < nparam || chunk->local_count > 32) {
        return false;
    }
    if (chunk->code.size() <= 0 || chunk->code.size() > 256) {
        return false;
    }
    bool any_ref = false;
    for (int i = 0; i < nparam; i++) {
        if (func->parameters[i].is_param_array || func->parameters[i].is_optional) {
            return false;
        }
        const int8_t c = chunk->fast_param_coerce[i];
        if (c != 1 && c != 2) {
            return false;
        }
        if (func->parameters[i].is_by_ref) {
            any_ref = true;
        }
    }
    if (!any_ref) {
        return false;
    }
    if (func->has_static_locals_cache < 0) {
        int hs = 0;
        for (int si = 0; si < func->statements.size(); si++) {
            if (func->statements[si] && func->statements[si]->type == VisualGasic::STMT_DIM &&
                    ((VisualGasic::DimStatement *)func->statements[si])->is_static) {
                hs = 1;
                break;
            }
        }
        func->has_static_locals_cache = hs;
    }
    if (func->has_static_locals_cache != 0) {
        return false;
    }
    const uint8_t *code = chunk->code.ptr();
    const int n = chunk->code.size();
    const int nconst = chunk->constants.size();
    int ip = 0;
    int depth = 0;
    while (ip < n) {
        const uint8_t op = code[ip];
        if (op == 0xFF) {
            ip += 1;
            continue;
        }
        if (op == OP_DEBUG_LINE) {
            if (ip + 2 >= n) {
                return false;
            }
            ip += 3;
            continue;
        }
        switch (op) {
            case OP_GET_LOCAL:
                if (ip + 1 >= n || code[ip + 1] >= chunk->local_count || depth >= 16) {
                    return false;
                }
                depth++;
                ip += 2;
                break;
            case OP_SET_LOCAL:
                if (ip + 1 >= n || code[ip + 1] >= chunk->local_count || depth < 1) {
                    return false;
                }
                depth--;
                ip += 2;
                break;
            case OP_CONSTANT:
            case OP_CONSTANT_LONG: {
                if (ip + 2 >= n || depth >= 16) {
                    return false;
                }
                const int idx = (int)code[ip + 1] | ((int)code[ip + 2] << 8);
                if (idx < 0 || idx >= nconst) {
                    return false;
                }
                const Variant::Type ct = vgfast::vtype(chunk->constants[idx]);
                if (ct != Variant::INT && ct != Variant::FLOAT) {
                    return false;
                }
                depth++;
                ip += 3;
                break;
            }
            case OP_ADD_F64:
            case OP_SUB_F64:
            case OP_MUL_F64:
            case OP_ADD_I64:
            case OP_SUB_I64:
            case OP_MUL_I64:
                if (depth < 2) {
                    return false;
                }
                depth--;
                ip += 1;
                break;
            case OP_ADD_I64_CONST:
            case OP_SUB_I64_CONST:
            case OP_MUL_I64_CONST: {
                if (ip + 2 >= n || depth < 2) {
                    return false;
                }
                const int idx = (int)code[ip + 1] | ((int)code[ip + 2] << 8);
                if (idx < 0 || idx >= nconst || vgfast::vtype(chunk->constants[idx]) != Variant::INT) {
                    return false;
                }
                depth--;
                ip += 3;
                break;
            }
            case OP_TO_F64:
            case OP_NEGATE:
                if (depth < 1) {
                    return false;
                }
                ip += 1;
                break;
            case OP_POP:
                if (depth < 1) {
                    return false;
                }
                depth--;
                ip += 1;
                break;
            case OP_RETURN:
                return true;
            default:
                return false;
        }
    }
    return false;
}

// A straight-line numeric Function, every parameter ByVal, whose Return
// leaves one number. The lean loop runs the body and that number replaces
// the arguments. Len(module value) is allowed and recorded in gconst. A
// ByRef parameter, a jump, a call, a SET_GLOBAL, a bare GET_GLOBAL, or a
// divide stays on the ordinary call. OP_ADD / OP_SUBTRACT / OP_MULTIPLY are
// the same Variant numeric ops the VM uses when the operands are untyped.
struct VgNretShape {
    bool ok = false;
    int ng = 0;
    int32_t gconst[4] = { -1, -1, -1, -1 };
};

static VgNretShape vg_chunk_nret(BytecodeChunk *chunk, VisualGasic::SubDefinition *func) {
    VgNretShape shape;
    if (!chunk || !func || !chunk->fast_params || chunk->publishes_locals) {
        return shape;
    }
    if (func->type != VisualGasic::SubDefinition::TYPE_FUNCTION) {
        return shape;
    }
    const int nparam = func->parameters.size();
    if (nparam < 1 || nparam > 8 || chunk->param_count != nparam ||
            chunk->fast_param_coerce.size() != nparam) {
        return shape;
    }
    if (chunk->fast_return_coerce != 1 && chunk->fast_return_coerce != 2) {
        return shape;
    }
    if (chunk->return_slot < 0 || chunk->return_slot >= chunk->local_count) {
        return shape;
    }
    if (chunk->local_count < nparam || chunk->local_count > 32) {
        return shape;
    }
    if (chunk->code.size() <= 0 || chunk->code.size() > 256) {
        return shape;
    }
    for (int i = 0; i < nparam; i++) {
        if (func->parameters[i].is_by_ref || func->parameters[i].is_param_array ||
                func->parameters[i].is_optional) {
            return shape;
        }
        const int8_t c = chunk->fast_param_coerce[i];
        if (c != 1 && c != 2) {
            return shape;
        }
    }
    if (func->has_static_locals_cache < 0) {
        int hs = 0;
        for (int si = 0; si < func->statements.size(); si++) {
            if (func->statements[si] && func->statements[si]->type == VisualGasic::STMT_DIM &&
                    ((VisualGasic::DimStatement *)func->statements[si])->is_static) {
                hs = 1;
                break;
            }
        }
        func->has_static_locals_cache = hs;
    }
    if (func->has_static_locals_cache != 0) {
        return shape;
    }
    const uint8_t *code = chunk->code.ptr();
    const int n = chunk->code.size();
    const int nconst = chunk->constants.size();
    int ip = 0;
    int depth = 0;
    while (ip < n) {
        const uint8_t op = code[ip];
        if (op == 0xFF) {
            ip += 1;
            continue;
        }
        if (op == OP_DEBUG_LINE) {
            if (ip + 2 >= n) {
                return shape;
            }
            ip += 3;
            continue;
        }
        switch (op) {
            case OP_GET_LOCAL:
                if (ip + 1 >= n || code[ip + 1] >= chunk->local_count || depth >= 16) {
                    return shape;
                }
                depth++;
                ip += 2;
                break;
            case OP_SET_LOCAL:
                if (ip + 1 >= n || code[ip + 1] >= chunk->local_count || depth < 1) {
                    return shape;
                }
                depth--;
                ip += 2;
                break;
            case OP_GET_GLOBAL: {
                // Only Len(global): a bare GET_GLOBAL would need a String or
                // Dictionary on the numeric stack.
                if (ip + 3 >= n || code[ip + 3] != OP_LEN || depth >= 16) {
                    return shape;
                }
                const int idx = (int)code[ip + 1] | ((int)code[ip + 2] << 8);
                if (idx < 0 || idx >= nconst) {
                    return shape;
                }
                int found = -1;
                for (int g = 0; g < shape.ng; g++) {
                    if (shape.gconst[g] == idx) {
                        found = g;
                        break;
                    }
                }
                if (found < 0) {
                    if (shape.ng >= 4) {
                        return shape;
                    }
                    shape.gconst[shape.ng++] = idx;
                }
                depth++;
                ip += 4;
                break;
            }
            case OP_CONSTANT:
            case OP_CONSTANT_LONG: {
                if (ip + 2 >= n || depth >= 16) {
                    return shape;
                }
                const int idx = (int)code[ip + 1] | ((int)code[ip + 2] << 8);
                if (idx < 0 || idx >= nconst) {
                    return shape;
                }
                const Variant::Type ct = vgfast::vtype(chunk->constants[idx]);
                if (ct != Variant::INT && ct != Variant::FLOAT) {
                    return shape;
                }
                depth++;
                ip += 3;
                break;
            }
            case OP_ADD:
            case OP_SUBTRACT:
            case OP_MULTIPLY:
            case OP_ADD_F64:
            case OP_SUB_F64:
            case OP_MUL_F64:
            case OP_ADD_I64:
            case OP_SUB_I64:
            case OP_MUL_I64:
                if (depth < 2) {
                    return shape;
                }
                depth--;
                ip += 1;
                break;
            case OP_ADD_I64_CONST:
            case OP_SUB_I64_CONST:
            case OP_MUL_I64_CONST: {
                if (ip + 2 >= n || depth < 2) {
                    return shape;
                }
                const int idx = (int)code[ip + 1] | ((int)code[ip + 2] << 8);
                if (idx < 0 || idx >= nconst || vgfast::vtype(chunk->constants[idx]) != Variant::INT) {
                    return shape;
                }
                depth--;
                ip += 3;
                break;
            }
            case OP_TO_F64:
            case OP_NEGATE:
                if (depth < 1) {
                    return shape;
                }
                ip += 1;
                break;
            case OP_POP:
                if (depth < 1) {
                    return shape;
                }
                depth--;
                ip += 1;
                break;
            case OP_RETURN_VALUE:
                if (depth >= 1) {
                    shape.ok = true;
                }
                return shape;
            default:
                return shape;
        }
    }
    return shape;
}

bool VisualGasicInstance::ext_chunk_leaf(BytecodeChunk *chunk, SubDefinition *func, int8_t &kind, int64_t &i64, double &f64) {
    Variant out;
    kind = 1;
    if (!vg_chunk_leaf_const(chunk, func, out)) {
        return false;
    }
    const Variant::Type t = vgfast::vtype(out);
    if (t == Variant::INT) {
        kind = 2;
        i64 = vgfast::vint(out);
    } else if (t == Variant::FLOAT) {
        kind = 3;
        f64 = vgfast::vfloat(out);
    } else if (t == Variant::BOOL) {
        kind = 4;
        i64 = (bool)out ? 1 : 0;
    } else if (t == Variant::NIL) {
        kind = 5;
    } else {
        return false;
    }
    return true;
}

// Direct ptrcalls for the hottest packed-array methods.  Variant::callp
// resolves the method by StringName and validates/converts every argument
// on each call; the GDExtension ptr-method + internal-pointer interface does
// neither, so it is only taken when the receiver and arguments already have
// the exact types the method expects (otherwise the ordinary callp path
// runs and converts).  The method hashes are the ones godot-cpp's generated
// bindings use for the same signatures.
enum VgPackedFastKind : int8_t {
    VG_PACKED_FAST_NONE = -1,
    VG_PACKED_FAST_UNSET = 0,
    VG_PACKED_FAST_APPEND_ARRAY = 1,   // append_array(same packed type) → nil
    VG_PACKED_FAST_PUSH_BACK = 2,      // append / push_back(element) → bool
    VG_PACKED_FAST_SIZE = 3,           // size() → int
};
struct VgPackedFastMethods {
    GDExtensionVariantGetInternalPtrFunc internal_ptr = nullptr;
    GDExtensionPtrBuiltInMethod append_array = nullptr;
    GDExtensionPtrBuiltInMethod push_back = nullptr;
    GDExtensionPtrBuiltInMethod size = nullptr;
    Variant::Type element_type = Variant::NIL;   // exact element Variant type
};
static const VgPackedFastMethods *vg_packed_fast_methods(Variant::Type t) {
    // Function-local static: initialised exactly once, thread-safely
    // (Parallel For workers reach OP_METHOD_CALL too).
    static const VgPackedFastMethods *table = []() -> const VgPackedFastMethods * {
        static VgPackedFastMethods built[Variant::VARIANT_MAX];
        struct Row { Variant::Type type; Variant::Type elem; int64_t h_append_array; int64_t h_push_back; };
        static const Row rows[] = {
            { Variant::PACKED_BYTE_ARRAY,    Variant::INT,     791097111,  694024632 },
            { Variant::PACKED_INT32_ARRAY,   Variant::INT,     1087733270, 694024632 },
            { Variant::PACKED_INT64_ARRAY,   Variant::INT,     2090311302, 694024632 },
            { Variant::PACKED_FLOAT32_ARRAY, Variant::FLOAT,   2981316639, 4094791666 },
            { Variant::PACKED_FLOAT64_ARRAY, Variant::FLOAT,   792078629,  4094791666 },
            { Variant::PACKED_STRING_ARRAY,  Variant::STRING,  1120103966, 816187996 },
            { Variant::PACKED_VECTOR2_ARRAY, Variant::VECTOR2, 3887534835, 4188891560 },
            { Variant::PACKED_VECTOR3_ARRAY, Variant::VECTOR3, 203538016,  3295363524 },
            { Variant::PACKED_COLOR_ARRAY,   Variant::COLOR,   798822497,  1007858200 },
            { Variant::PACKED_VECTOR4_ARRAY, Variant::VECTOR4, 537428395,  3289167688 },
        };
        const StringName sn_append_array("append_array");
        const StringName sn_push_back("push_back");
        const StringName sn_size("size");
        for (const Row &r : rows) {
            VgPackedFastMethods &m = built[r.type];
            const GDExtensionVariantType gt = (GDExtensionVariantType)r.type;
            m.internal_ptr = internal::gdextension_interface_variant_get_ptr_internal_getter(gt);
            m.append_array = internal::gdextension_interface_variant_get_ptr_builtin_method(gt, sn_append_array._native_ptr(), r.h_append_array);
            m.push_back = internal::gdextension_interface_variant_get_ptr_builtin_method(gt, sn_push_back._native_ptr(), r.h_push_back);
            m.size = internal::gdextension_interface_variant_get_ptr_builtin_method(gt, sn_size._native_ptr(), 3173160232);
            m.element_type = r.elem;
        }
        return built;
    }();
    if ((unsigned)t >= (unsigned)Variant::VARIANT_MAX) return nullptr;
    const VgPackedFastMethods &m = table[t];
    return m.internal_ptr ? &m : nullptr;
}

// Build a packed array straight from `count` stack Variants (the elements of
// a PackedXArray(Array(e1, …, en)) literal).  Element conversion is the same
// Variant → element operator the engine's Array → PackedXArray constructor
// applies; inline payloads of the exact element type are copied raw.
template <typename PackedT, typename ElemT, Variant::Type ELEM_VTYPE, size_t RAW_BYTES>
static Variant vg_build_packed_literal(const Variant *elems, int count) {
    PackedT out;
    if (count > 0) {
        out.resize(count);
        ElemT *w = out.ptrw();
        for (int i = 0; i < count; i++) {
            const Variant &e = elems[i];
            if (RAW_BYTES != 0 && vgfast::g_layout_ok && vgfast::vtype(e) == ELEM_VTYPE) {
                memcpy(&w[i], reinterpret_cast<const uint8_t *>(&e) + vgfast::PAYLOAD_OFFSET, RAW_BYTES);
            } else {
                w[i] = (ElemT)e;
            }
        }
    }
    return Variant(out);
}

// A native body that hits a non-numeric dictionary value returns 2. The
// slots it already computed are applied after the interpreter seeds this
// frame, and vm.ip starts at the dictionary read instead of the prologue.
struct VgJitDeoptResume {
    bool active = false;
    int ip = -1;
    std::vector<Variant> locals;
};
static thread_local VgJitDeoptResume vg_jit_deopt_resume;

bool VisualGasicInstance::try_jit_bytecode(BytecodeChunk *chunk, SubDefinition *func, Variant &r_ret,
                                           int p_ip_start, int p_ip_end,
                                           const Vector<Variant> *p_initial_locals,
                                           const Variant *p_fast_args, int p_fast_count,
                                           VMState *vm, size_t stack_base, int previous_ip) {
    // ── JIT Tier 2/3: attempt native execution for hot functions ──────────
#if VG_JIT_NATIVE
    // Fast-call chunks pass params in p_fast_args, not variables[]. The JIT
    // seeds those slots directly below. A fast chunk with no arg vector
    // (parallel worker / sub-range) stays on the interpreter.
    if (p_ip_start == 0 && p_ip_end <= 0 && func && !p_initial_locals
        && !(chunk->fast_params && p_fast_args == nullptr)
        && !get_ast_await_info(func).has_await) {
        if (!chunk->jit_name_cached) {
            if (func->name.length() > 0) {
                chunk->jit_name_cache = std::string(func->name.utf8().get_data());
            }
            chunk->jit_name_cached = true;
        }
        const std::string &jit_name = chunk->jit_name_cache;
        if (!jit_name.empty()) {
            // ── Tier 3: record bytecode size for call-graph profiling ───
            if (!vm->jit3) vm->jit3 = &vgjit3::thread_jit3();
            if (!vm->jit2) vm->jit2 = &vgjit2::thread_jit();
            vgjit3::Tier3& t3 = *static_cast<vgjit3::Tier3 *>(vm->jit3);
            if (t3.enabled()) {
                t3.record_bytecode_size(jit_name, chunk->code.size());
            }

            // ── Tier 3: try fused call-graph compilation first ──────────
            if (t3.enabled()) {
                // Provide a chunk resolver that looks up compiled chunks
                // from this script instance's function table.
                struct ResolverCtx {
                    VisualGasicInstance* self;
                };
                ResolverCtx rctx { this };
                auto chunk_resolver = [](const std::string& name, void* ctx) -> BytecodeChunk* {
                    auto* rc = static_cast<ResolverCtx*>(ctx);
                    String gname = String(name.c_str());
                    if (rc->self->script.is_valid()) {
                        return rc->self->get_bytecode_for_sub(gname);
                    }
                    return nullptr;
                };
                vgjit2::CompiledFunc* fused = t3.get_or_compile(jit_name, chunk_resolver, &rctx);
                if (fused && fused->fn) {
                    int slot_count = fused->total_slots > 0 ? fused->total_slots : chunk->local_count;
                    if (slot_count < 1) slot_count = 1;
                    std::vector<int64_t> jit_locals(slot_count, 0);
                    for (int i = 0; i < chunk->local_count && i < chunk->local_names.size(); i++) {
                        const String &lname = chunk->local_names[i];
                        if (!lname.is_empty()) {
                            Variant v;
                            if (variables.has(lname)) v = variables[lname];
                            else if (builtin_constants.has(lname)) v = builtin_constants[lname];
                            if (vgfast::vtype(v) == Variant::INT) jit_locals[i] = (int64_t)v;
                            else if (vgfast::vtype(v) == Variant::FLOAT) {
                                double d = (double)v; memcpy(&jit_locals[i], &d, 8);
                            }
                        }
                    }
                    int64_t has_retval = fused->fn(jit_locals.data(), (int64_t)slot_count);
                    if (vgsem::path_enabled()) {
                        String sem_mod = debug_bc_source_file;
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
                        vgsem::note("native_t3", func ? func->name : String("<main>"), sem_mod);
                    }
                    for (int i = 0; i < chunk->local_count && i < chunk->local_names.size(); i++) {
                        // Declared locals never enter variables[] (interpreter rule).
                        if (i < chunk->local_declared.size() && chunk->local_declared[i] != 0) continue;
                        const String &lname = chunk->local_names[i];
                        if (!lname.is_empty() && !builtin_constants.has(lname)) variables[lname] = Variant((int64_t)jit_locals[i]);
                    }
                    if (has_retval) {
                        r_ret = Variant((int64_t)jit_locals[0]);
                    } else {
                        r_ret = Variant();
                    }
                    // Restore the shared thread-local VM state (ip/stack)
                    // that this frame clobbered before returning to the
                    // caller — otherwise the caller's vm.ip stays at
                    // p_ip_start (0) and its interpreter loop restarts.
                    vm->stack.resize(stack_base);
                vm->ip = previous_ip;
                    return true;
                }
            }

            // ── Tier 2: per-function native compilation ─────────────────
            vgjit2::CompiledFunc* native = static_cast<vgjit2::Tier2 *>(vm->jit2)->get_or_compile(jit_name, chunk, this);
            bool jit_numeric_args = true;
            if (chunk->fast_params && p_fast_args) {
                for (int i = 0; i < chunk->param_count && i < p_fast_count; i++) {
                    Variant::Type t = vgfast::vtype(p_fast_args[i]);
                    if (t != Variant::NIL && t != Variant::INT && t != Variant::FLOAT && t != Variant::BOOL) {
                        jit_numeric_args = false;
                        break;
                    }
                }
            }
            // Whenever sections and debugger watchpoints fire from the
            // interpreter's store to a module variable. Native code stores
            // to a slot and fires neither, so while this instance has a
            // section, or a watchpoint is set, a body with such a store
            // stays on the interpreter.
            const bool jit_stores_watched = native && native->writes_module_vars &&
                    (!whenever_sections.is_empty() || VisualGasicLanguage::has_watchpoints());
            // A compiled body that calls itself (or is already on this thread's
            // JIT stack) runs the interpreter for the inner frame. Nested
            // native frames share the variables[] return name and were
            // returning 0. The outer call stays native.
            if (native && native->fn && jit_numeric_args && !jit_stores_watched &&
                    !vgjit2::jit_func_active(native)) {
                // One-time per-CompiledFunc memo: interned global names, the
                // Boolean-return flag and the ByRef parameter list.  These
                // used to be recomputed on every native call (UTF-8 parse per
                // global, two nocasecmp_to per call, a parameter scan) and
                // made a JIT-compiled leaf slower than interpreting it.
                if (!native->dispatch_memo_ready) {
                    native->global_slot_names.clear();
                    native->global_slot_strings.clear();
                    for (const auto &gs : native->global_slots) {
                        String gname = String::utf8(gs.first.c_str());
                        native->global_slot_strings.push_back(gname);
                        native->global_slot_names.push_back(StringName(gname));
                    }
                    native->returns_boolean = (func->return_type.nocasecmp_to("boolean") == 0 ||
                            func->return_type.nocasecmp_to("bool") == 0) ? 1 : 0;
                    native->byref_params.clear();
                    for (int pi = 0; pi < func->parameters.size(); pi++) {
                        if (func->parameters[pi].is_by_ref) native->byref_params.push_back(pi);
                    }
                    native->dispatch_memo_ready = true;
                }
                // Marshal locals + virtual global slots into int64 array
                int slot_count = native->total_slots > 0 ? native->total_slots : chunk->local_count;
                if (slot_count < 1) slot_count = 1;
                constexpr int JIT_LOCALS_INLINE = 64;
                int64_t jit_locals_inline[JIT_LOCALS_INLINE];
                std::vector<int64_t> jit_locals_heap;
                int64_t *jit_locals = jit_locals_inline;
                if (slot_count <= JIT_LOCALS_INLINE) {
                    memset(jit_locals_inline, 0, sizeof(int64_t) * (size_t)slot_count);
                } else {
                    jit_locals_heap.assign((size_t)slot_count, 0);
                    jit_locals = jit_locals_heap.data();
                }
                auto slot_is_f64 = [&](int slot) -> bool {
                    return slot >= 0 && slot < (int)native->slot_is_f64.size() && native->slot_is_f64[slot];
                };
                // A local's starting value in its slot. The body was compiled
                // with one representation per slot (slot_is_f64). An Integer
                // goes into a Double slot as the same number; anything that
                // has no exact form in the slot (a Single for an Integer
                // slot, a String, an Object, Nothing) returns false, and
                // this call runs on the interpreter, where a local holds any
                // value. Nothing is not 0 there: Nothing + 1 is Nothing.
                auto pack_jit_slot = [&](int slot, const Variant &v) -> bool {
                    if (slot < 0 || slot >= slot_count) return true;
                    const bool f64 = slot_is_f64(slot);
                    switch (vgfast::vtype(v)) {
                        case Variant::NIL:
                            return false;
                        case Variant::INT: {
                            const int64_t i = vgfast::vint(v);
                            if (!f64) {
                                jit_locals[slot] = i;
                                return true;
                            }
                            if (i > 9007199254740992LL || i < -9007199254740992LL) return false;
                            const double d = (double)i;
                            memcpy(&jit_locals[slot], &d, 8);
                            return true;
                        }
                        case Variant::FLOAT: {
                            if (!f64) return false;
                            const double d = vgfast::vfloat(v);
                            memcpy(&jit_locals[slot], &d, 8);
                            return true;
                        }
                        case Variant::BOOL:
                            if (f64) return false;
                            jit_locals[slot] = vgfast::vbool(v) ? 1 : 0;
                            return true;
                        default:
                            return false;
                    }
                };
                // Only a slot the body can read before storing to it needs
                // its starting value (CompiledFunc::local_entry_read).
                auto jit_entry_read = [&](int slot) -> bool {
                    return slot >= 0 && slot < (int)native->local_entry_read.size() &&
                            native->local_entry_read[slot] != 0;
                };
                // An implicit (undeclared) local starts from the variable of
                // that name: variables[], builtin constants, the global
                // scope — the interpreter's seed — and as Nothing when there
                // is none. Dim'd locals and temporaries are never read first
                // (Tier2::get_or_compile refuses a body where one is).
                auto jit_is_declared = [&](int slot) -> bool {
                    return slot < chunk->local_declared.size() && chunk->local_declared[slot] != 0;
                };
                // Value slot of a module variable, or nullptr (no insert).
                auto var_ptr = [&](const StringName &key) -> Variant * {
                    if (!variables.has(key)) return nullptr;
                    return &variables[key];
                };
                bool jit_enter = true;
                for (int i = 0; jit_enter && i < chunk->local_count && i < chunk->local_names.size(); i++) {
                    if (jit_is_declared(i) || !jit_entry_read(i)) continue;
                    const String &lname = chunk->local_names[i];
                    if (lname.is_empty()) continue;
                    if (const Variant *vp = var_ptr(lname)) {
                        jit_enter = pack_jit_slot(i, *vp);
                    } else if (builtin_constants.has(lname)) {
                        jit_enter = pack_jit_slot(i, builtin_constants[lname]);
                    } else {
                        const Dictionary &gscope = get_global_scope();
                        jit_enter = gscope.has(lname) && pack_jit_slot(i, gscope[lname]);
                    }
                }
                // Fast-call args live in p_fast_args, never in variables[].
                // Every parameter is packed: a ByRef one is read back on the
                // way out even when the body never loads it. The trailing
                // entry is the Function's typed start value.
                if (jit_enter && chunk->fast_params && p_fast_args) {
                    for (int i = 0; jit_enter && i < chunk->param_count && i < p_fast_count; i++) {
                        jit_enter = pack_jit_slot(i, p_fast_args[i]);
                    }
                    if (jit_enter && chunk->return_slot >= 0 && p_fast_count > chunk->param_count &&
                            jit_entry_read(chunk->return_slot)) {
                        jit_enter = pack_jit_slot(chunk->return_slot, p_fast_args[chunk->param_count]);
                    }
                }
                // Module variables: each slot was compiled for the type its
                // variable held then (CompiledFunc::global_kinds), because
                // OP_SET_GLOBAL keeps a variable's type. The body runs
                // natively only while every variable is still there with
                // that type; a variable that was erased, re-typed by the AST
                // tier or set from outside sends the call to the interpreter.
                const size_t gs_count = native->global_slots.size();
                const bool have_kinds = native->global_kinds.size() == gs_count;
                // Value pointers, shared with jit_sync_globals (see
                // CompiledFunc::global_ptrs for when they are valid).
                auto global_ptr = [&](size_t gi) -> Variant * {
                    if (native->global_ptr_owner != _instance_serial ||
                            native->global_ptr_generation != variables.generation ||
                            native->global_ptrs.size() != gs_count) {
                        native->global_ptrs.assign(gs_count, nullptr);
                        native->global_ptr_owner = _instance_serial;
                        native->global_ptr_generation = variables.generation;
                    }
                    Variant *vp = native->global_ptrs[gi];
                    if (!vp) {
                        vp = var_ptr(native->global_slot_names[gi]);
                        native->global_ptrs[gi] = vp;
                    }
                    return vp;
                };
                for (size_t gi = 0; jit_enter && gi < gs_count; gi++) {
                    const int slot = native->global_slots[gi].second;
                    if (!have_kinds || slot < 0 || slot >= slot_count) {
                        jit_enter = false;
                        break;
                    }
                    const uint8_t kind = native->global_kinds[gi] & vgjit2::CompiledFunc::GLOBAL_KIND_MASK;
                    if (kind == vgjit2::CompiledFunc::GLOBAL_VREF) {
                        // The slot holds a Variant*. The helper reads the
                        // current value, so a String that became an Integer
                        // still enters; a Dictionary that is no longer one
                        // deopts on the read.
                        Variant *vp = nullptr;
                        if (native->global_kinds[gi] & vgjit2::CompiledFunc::GLOBAL_CONST) {
                            const StringName &gkey = native->global_slot_names[gi];
                            if (variables.has(gkey) || !builtin_constants.has(gkey)) {
                                jit_enter = false;
                                break;
                            }
                            vp = &builtin_constants[gkey];
                        } else {
                            vp = global_ptr(gi);
                        }
                        if (!vp) {
                            jit_enter = false;
                            break;
                        }
                        jit_locals[slot] = (int64_t)vp;
                        continue;
                    }
                    const Variant *vp = nullptr;
                    if (native->global_kinds[gi] & vgjit2::CompiledFunc::GLOBAL_CONST) {
                        const StringName &gkey = native->global_slot_names[gi];
                        // A module variable of that name now shadows the constant.
                        if (variables.has(gkey) || !builtin_constants.has(gkey)) {
                            jit_enter = false;
                            break;
                        }
                        vp = &builtin_constants[gkey];
                    } else {
                        vp = global_ptr(gi);
                    }
                    const Variant::Type want = kind == vgjit2::CompiledFunc::GLOBAL_F64 ? Variant::FLOAT
                            : kind == vgjit2::CompiledFunc::GLOBAL_BOOL ? Variant::BOOL : Variant::INT;
                    if (!vp || vgfast::vtype(*vp) != want) {
                        jit_enter = false;
                        break;
                    }
                    vgjit2::jit_variable_to_slot(*vp, jit_locals[slot], kind);
                }
                if (!jit_enter) {
                    return false;
                }
                vgjit2::JitFrame prev_frame = vgjit2::jit_swap_frame({ this, native, jit_locals });
                int64_t has_retval = native->fn(jit_locals, (int64_t)slot_count);
                if (vgsem::path_enabled()) {
                    String sem_mod = debug_bc_source_file;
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
                    vgsem::note("native_t2", func ? func->name : String("<main>"), sem_mod);
                }
                vgjit2::jit_swap_frame(prev_frame);
                auto slot_variant = [&](int slot) -> Variant {
                    if (slot < 0 || slot >= slot_count) return Variant();
                    if (slot_is_f64(slot)) {
                        double d = 0;
                        memcpy(&d, &jit_locals[slot], 8);
                        return Variant(d);
                    }
                    return Variant((int64_t)jit_locals[slot]);
                };
                // Same value written in place (no temporary Variant: that was a
                // from_type_constructor + move + destroy per native return).
                auto slot_into = [&](Variant &dst, int slot) {
                    if (slot < 0 || slot >= slot_count) {
                        if (vgfast::vtype(dst) != Variant::NIL) dst = Variant();
                        return;
                    }
                    if (slot_is_f64(slot)) {
                        double d = 0;
                        memcpy(&d, &jit_locals[slot], 8);
                        vgfast::set_float(dst, d);
                    } else {
                        vgfast::set_int(dst, (int64_t)jit_locals[slot]);
                    }
                };
                // Module variables the body stored to go back into
                // variables[], converted to the type the variable holds (what
                // OP_SET_GLOBAL does on every store). A variable a host
                // callee erased meanwhile is not created again. Locals stay
                // local, as in the interpreter: writing the undeclared ones
                // into variables[] left them there for every later procedure
                // that uses the same undeclared name.
                for (size_t gi = 0; gi < gs_count; gi++) {
                    if (native->global_kinds[gi] & vgjit2::CompiledFunc::GLOBAL_CONST) continue;
                    if ((native->global_kinds[gi] & vgjit2::CompiledFunc::GLOBAL_KIND_MASK) == vgjit2::CompiledFunc::GLOBAL_VREF) continue;
                    if (gi >= native->global_written.size() || !native->global_written[gi]) continue;
                    if (Variant *vp = global_ptr(gi)) {
                        vgjit2::jit_slot_to_variable(*vp, jit_locals[native->global_slots[gi].second],
                                native->global_kinds[gi] & vgjit2::CompiledFunc::GLOBAL_KIND_MASK);
                    }
                }
                if (has_retval == 2) {
                    const int dip = vgjit2::jit_consume_deopt_ip();
                    if (dip >= 0) {
                        vg_jit_deopt_resume.active = true;
                        vg_jit_deopt_resume.ip = dip;
                        const int n = chunk->local_count;
                        vg_jit_deopt_resume.locals.resize(n);
                        for (int s = 0; s < n && s < slot_count; s++) {
                            vg_jit_deopt_resume.locals[s] = slot_variant(s);
                        }
                    }
                    return false;
                }
                if (has_retval) {
                    slot_into(r_ret, native->ret_slot >= 0 ? native->ret_slot : 0);
                } else if (func->type == SubDefinition::TYPE_FUNCTION &&
                           chunk->return_slot >= 0 && chunk->return_slot < slot_count) {
                    slot_into(r_ret, chunk->return_slot);
                } else if (func->type == SubDefinition::TYPE_FUNCTION && variables.has(func->name)) {
                    r_ret = variables[func->name];
                } else if (vgfast::vtype(r_ret) != Variant::NIL) {
                    r_ret = Variant();
                }
                // Logical Not compiles to 0/1. A Boolean function must hand
                // back a Boolean, or `result = False` fails.
                if (native->returns_boolean == 1) {
                    const Variant::Type rt = vgfast::vtype(r_ret);
                    if (rt == Variant::INT) {
                        vgfast::set_bool(r_ret, vgfast::vint(r_ret) != 0);
                    } else if (rt == Variant::FLOAT) {
                        r_ret = r_ret.booleanize();
                    }
                }
                // ByRef write-back is emitted in the caller as OP_BYREF_LOAD, which
                // reads _last_byref_captures. The interpreter records those on the
                // way out; the JIT return must do the same or ByRef stops updating.
                if (!native->byref_params.empty()) {
                    Vector<Pair<String, Variant>> bc_byref_captures;
                    for (int pi : native->byref_params) {
                        const String &pname = func->parameters[pi].name;
                        Variant captured;
                        bool got = false;
                        for (int s = 0; s < chunk->local_names.size() && s < slot_count; s++) {
                            if (chunk->local_names[s].nocasecmp_to(pname) == 0) {
                                captured = slot_variant(s);
                                got = true;
                                break;
                            }
                        }
                        if (!got) {
                            for (size_t gi = 0; gi < gs_count; gi++) {
                                if (native->global_slot_strings[gi].nocasecmp_to(pname) == 0) {
                                    captured = slot_variant(native->global_slots[gi].second);
                                    got = true;
                                    break;
                                }
                            }
                        }
                        if (!got && variables.has(pname)) {
                            captured = variables[pname];
                        }
                        // A Boolean parameter's slot holds 0/1. The caller's
                        // variable must get a Boolean back, as a Boolean
                        // Function's result does above: an Integer 1 fails
                        // `If flag = True` after the call.
                        if (pi < chunk->fast_param_coerce.size() && chunk->fast_param_coerce[pi] == 4) {
                            const Variant::Type ct = vgfast::vtype(captured);
                            if (ct == Variant::INT) {
                                captured = Variant(vgfast::vint(captured) != 0);
                            } else if (ct == Variant::FLOAT) {
                                captured = Variant(vgfast::vfloat(captured) != 0.0);
                            }
                        }
                        bc_byref_captures.push_back({pname, captured});
                    }
                    _last_byref_captures = bc_byref_captures;
                }
                // Restore the shared thread-local VM state (ip/stack) this
                // frame clobbered before returning to the caller — otherwise
                // the caller's vm.ip stays at p_ip_start (0) and its
                // interpreter loop restarts, hanging the process.
                vm->stack.resize(stack_base);
                vm->ip = previous_ip;
                return true;
            }
        }
    }
#endif
    return false;
}

bool VisualGasicInstance::execute_bytecode(BytecodeChunk* chunk, SubDefinition* func, Variant &r_ret,
                                           int p_ip_start, int p_ip_end,
                                           const Vector<Variant>* p_initial_locals,
                                           const Variant* p_fast_args, int p_fast_count,
                                           VMState* p_vm, const CoroutineState *p_resume) {

    if (!chunk) {
        r_ret = Variant();
        return false;
    }
    bytecode_coroutine_suspended = false;
    // Detect when running on a WorkerThreadPool thread.  Worker callbacks
    // set the file-scope thread_local tl_on_worker_thread flag via
    // WorkerThreadGuard.  When true, skip all non-thread-safe debug/
    // profiling infrastructure (debug stack, EngineDebugger, debug_state,
    // opcode profiling, etc.) to avoid data races and crashes.
    const bool is_parallel_worker = tl_on_worker_thread;

    // Also skip debug stack for sub-range execution (serial fallback bodies)
    const bool is_sub_range = (p_ip_end > 0);

    // Push debug stack frame for Godot debugger integration
    // (skip for parallel workers AND sub-range bodies — these are internal
    // recursive calls that don't need their own stack frames)
    //
    // Part O: the debug stack frame is ONLY ever read back through the Godot
    // debugger interface (_debug_get_stack_level_* → get_debug_stack(), and the
    // error/break paths' _send_call_stack_to_debugger), and EVERY one of those
    // readers is already gated on EngineDebugger::is_active(). When no debugger
    // is attached (exported/shipped games, headless runs) the frame is never
    // read, so pushing one — two Godot String ref-copies + a std::vector
    // push_back + a memoized get_path() — is pure per-call overhead. Gate the
    // push (and the matching pop in the cleanup path) on is_active(); runtime
    // error messages use debug_state.current_line, not the frame stack, so
    // tracebacks are unaffected. push and pop read the SAME cached flag so they
    // stay balanced across an attach/detach mid-run (pop_stack_frame also guards
    // against an empty stack, so a stray pop is harmless regardless).
    // Part J: script->get_path() is memoized (constant per script) — it was
    // ~6.3% of call-heavy runtime when called fresh on every execute_bytecode.
    // EngineDebugger is created in Main::setup2 (before any script runs) and
    // torn down at exit, so "attached" is constant for the life of the
    // process: resolve the two engine ptrcalls once instead of per call.
    static const bool _vg_engine_debugger_attached = []() {
        EngineDebugger *d = EngineDebugger::get_singleton();
        return d && d->is_active();
    }();
    const bool debug_frames_active = !is_parallel_worker && !is_sub_range
                                     && _vg_engine_debugger_attached;
    if (debug_frames_active) {
        String debug_file;
        if (!debug_bc_source_file.is_empty()) {
            debug_file = debug_bc_source_file;
        } else if (script.is_valid()) {
            if (_debug_script_path_owner != script.ptr()) {
                _debug_script_path = script->get_path();
                _debug_script_path_owner = script.ptr();
            }
            debug_file = _debug_script_path;
        } else {
            debug_file = String("<unknown>");
        }
        String debug_func = func ? func->name : String("<main>");
        VisualGasicLanguage::push_stack_frame(debug_file, debug_func, 0, this);
    }

    const bool profiling_enabled = !is_parallel_worker && vg_opcode_profile_enabled();
    const bool is_outermost_profile = profiling_enabled && vg_opcode_profile_depth == 0;
    if (profiling_enabled) {
        if (is_outermost_profile) {
            opcode_profile_reset();
        }
        vg_opcode_profile_depth++;
    }
    // VG_OPCODE_PROFILE=2: all-opcode cycle profile (see opcode_full_profile_dump).
    const bool full_profile_enabled = profiling_enabled && vg_opcode_full_profile_enabled();
    int full_profile_prev_op = -1;
    uint64_t full_profile_prev_tsc = 0;
    uint64_t full_profile_nested_mark = 0;
    const uint64_t full_profile_entry_tsc = full_profile_enabled ? vg_profile_tsc() : 0;
    const uint64_t full_profile_entry_acc = full_profile_enabled ? vg_opcode_profile_nested_acc() : 0;
    auto full_profile_close_prev = [&](uint64_t now) {
        OpcodeFullProfileEntry &pe = vg_opcode_full_profiles()[full_profile_prev_op];
        pe.hits++;
        const uint64_t nested = vg_opcode_profile_nested_acc() - full_profile_nested_mark;
        const uint64_t span = now - full_profile_prev_tsc;
        pe.cycles += span > nested ? span - nested : 0;
    };

    const bool stack_profile_enabled = !is_parallel_worker && vg_stack_profile_enabled();
    // Cache the VG_STACK_TRACE env probe once (function-local static, thread-safe
    // per C++11) instead of calling getenv() — a linear environ scan — on EVERY
    // execute_bytecode invocation (~1.6% of call-heavy instructions, per perf).
    static const bool _vg_stack_trace_env = []() {
        const char *trace_env = std::getenv("VG_STACK_TRACE");
        return trace_env && trace_env[0] != '\0' && trace_env[0] != '0';
    }();
    const bool stack_trace_enabled = !is_parallel_worker && _vg_stack_trace_env;
    StackProfileSample stack_profile_sample;
    // Default-constructed (no engine ptrcall) on the hot path; the literal
    // fallback is applied only when the sample is actually dumped.
    vgfast::OptString stack_profile_label;   // engaged only when profiling
    if (stack_profile_enabled) {
        String func_label = func ? func->name : String();
        String script_label;
        if (script.is_valid()) {
            script_label = script->get_path();
        }
        if (!func_label.is_empty() && !script_label.is_empty()) {
            stack_profile_label.set_move(func_label + "@" + script_label);
        } else if (!func_label.is_empty()) {
            stack_profile_label.set_copy(func_label);
        } else if (!script_label.is_empty()) {
            stack_profile_label.set_copy(script_label);
        }
    }

    // Thread-local VM state: each OS thread gets its own execution stack
    // and instruction pointer.  Parallel-for workers running on different
    // pool threads execute bytecode concurrently without conflicting.
    // Recursive calls (OP_CALL → call_internal → execute_bytecode) nest
    // correctly via the stack_base / previous_ip save-restore pattern.
    // Part X: inherit the caller's already-resolved VMState pointer when threaded
    // through the OP_CALL -> call_internal -> execute_bytecode path.  tl_vm is a
    // `static thread_local` (global-dynamic TLS model in this dlopen'd .so), so
    // binding it costs an out-of-line __tls_get_addr on EVERY execute_bytecode
    // call (~2.5% of call-heavy instructions; a 1M-iteration leaf pays it 1M
    // times).  A nested call is on the SAME thread as its caller, so &tl_vm there
    // is identical to the caller's &vm — passing the pointer down skips the
    // redundant lookup.  Top-level entries (workers, the tree-walk interpreter,
    // signal dispatch) pass p_vm=nullptr and resolve tl_vm exactly once.
    static thread_local VMState tl_vm;
    VMState& vm = p_vm ? *p_vm : tl_vm;  // shadow instance member for thread-safety

    size_t stack_base = vm.stack.size();   // per frame (inline calls switch it)
	const int initial_with_depth = with_stack.size();
    int previous_ip = vm.ip;
    vm.stack.resize(stack_base);
	if (p_resume) {
		for (const Variant &operand : p_resume->operands) vm.stack.push_back(operand);
		if (p_resume->join_ready) {
			vm.stack.push_back(p_resume->join_result);
			if (p_ip_start >= 0 && p_ip_start < chunk->code.size() && chunk->code[p_ip_start] == OP_AWAIT) {
				pending_await_from_call = true;
			}
		}
	}
    vm.ip = p_ip_start;  // Start at custom IP for parallel workers

    auto restore_vm = [&]() {
        vm.stack.resize(stack_base);
        vm.ip = previous_ip;
    };

#if VG_JIT_NATIVE
    // The native JIT writes module variables without the interpreter hooks.
    // While a run is being recorded, or while a Whenever callback is running,
    // stay on the interpreter so each store is visible to evidence and Whenever.
    // A debugger or a step trace pauses on OP_DEBUG_LINE, which native code
    // does not have. is_debug_hook_active() covers both.
    if (!vg_evidence_recording() && !whenever_evaluating && !VisualGasicLanguage::is_debug_hook_active() &&
            try_jit_bytecode(chunk, func, r_ret, p_ip_start, p_ip_end, p_initial_locals,
                         p_fast_args, p_fast_count, &vm, stack_base, previous_ip)) {
        // Native entry already recorded inside try_jit_bytecode when VG_SEM_PATH=1.
        // Mirror finalize_profile(): this early return used to leak
        // vg_opcode_profile_depth, so once any JIT'd helper ran, every later
        // frame looked "nested" and the profiler never dumped again.
        if (profiling_enabled) {
            if (full_profile_enabled) {
                const uint64_t now = vg_profile_tsc();
                const uint64_t inclusive = now - full_profile_entry_tsc;
                vg_sub_profile_add(String("[jit] ") + (func ? func->name : String("<main>")), inclusive);
                vg_opcode_profile_nested_acc() = full_profile_entry_acc + inclusive;
            }
            vg_opcode_profile_depth--;
            if (vg_opcode_profile_depth < 0) vg_opcode_profile_depth = 0;
            if (is_outermost_profile) {
                opcode_profile_dump();
                if (full_profile_enabled) {
                    opcode_full_profile_dump();
                    sub_profile_dump();
                }
            }
        }
        if (debug_frames_active) {
            VisualGasicLanguage::pop_stack_frame();
        }
        return true;
    }
#endif
    // ── End JIT Tier 2 ────────────────────────────────────────────────
    // Interpreter (bytecode) entry: reached only when native did not take the call.
    if (vgsem::path_enabled()) {
        // Defining module: import debug_bc_source_file, else host script path.
        String sem_mod = debug_bc_source_file;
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
        vgsem::note("bytecode", func ? func->name : String("<main>"), sem_mod);
    }

	std::vector<VGFastStringDict> vgdict_pool;
	bool vgdict_slot_active[VGDICT_POOL_MAX] = {};
	if (p_resume && !p_resume->fast_dictionaries.is_empty()) {
		vgdict_pool.resize(VGDICT_POOL_MAX);
		for (const Pair<int, Dictionary> &saved : p_resume->fast_dictionaries) {
			int slot = saved.first;
			vgdict_slot_active[slot] = true;
			Array keys = saved.second.keys();
			for (int i = 0; i < keys.size(); i++) {
				vgdict_pool[slot].set(String(keys[i]), saved.second[keys[i]]);
			}
		}
	}

    // ── Part AB: borrow this frame's locals from the VMState pool ──────
    // Instead of heap-allocating a fresh Vector<Variant> every call (the last
    // per-call CowData<Variant> alloc on the hot path), reuse a per-nesting-
    // level Vector held in the (already-resolved, Part X) VMState.  The depth is
    // bumped here and dropped by an RAII guard on EVERY exit path — normal
    // returns, error returns, restore_vm() paths — so the counter always
    // unwinds even on recursion or early bail.  The std::deque never invalidates
    // references to shallower frames when a deeper call grows it, so `locals`
    // (and debug_bc_locals = &locals) stays valid across nested OP_CALLs.  The
    // seeding step below unconditionally overwrites every slot [0,local_count),
    // so a reused buffer's stale contents are always replaced before any read.
    const int _locals_frame = vm.locals_depth++;
	auto previous_blocks = std::move(vm.block_scope_frames);
	if (p_resume) {
		vm.block_scope_frames = p_resume->blocks;
	} else {
		vm.block_scope_frames.clear(); // moved-from: already empty, no free
	}
	struct BlockFrameGuard {
		VMState &state;
		std::vector<VMState::BlockScopeFrame> previous;
		~BlockFrameGuard() { state.block_scope_frames = std::move(previous); }
	} block_guard{vm, std::move(previous_blocks)};
    while ((int)vm.locals_pool.size() <= _locals_frame) {
        vm.locals_pool.emplace_back();
    }
    struct LocalsFrameGuard {
        VMState &v;
		int frame_index;
		~LocalsFrameGuard() {
			Vector<Variant> &frame = v.locals_pool[frame_index];
			// Keep reusable storage, but not resources or containers owning them.
			for (int i = 0; i < frame.size(); i++) {
				Variant::Type type = vgfast::vtype(frame[i]);
				if (type == Variant::OBJECT || type == Variant::ARRAY ||
						type == Variant::DICTIONARY || type == Variant::CALLABLE ||
						type == Variant::SIGNAL) {
					frame.write[i] = Variant();
				}
			}
			v.locals_depth--;
		}
    } _locals_guard{vm, _locals_frame};
    Vector<Variant> &locals = vm.locals_pool[_locals_frame];
    // ── Fast-call convention (v6.0) ────────────────────────────────────
    // When the compiler flagged this chunk fast_params, the caller
    // (call_internal) did NOT bind the parameters or return variable into the
    // variables[] Dictionary.  Instead the coerced argument values arrive via
    // p_fast_args and are dropped straight into the leading local slots below,
    // and the return value is read back out of return_slot on exit.
    // Slots [0, param_count) are parameters; return_slot (if >= 0) holds the
    // Function result.  These slots are ALWAYS overwritten by the seeding step
    // just below, so the per-slot variables[]/builtin_constants/global_scope
    // probe in the init loop is pure waste for them — skip it (that probe was
    // ~9% of call-heavy instructions: up to 3 Dictionary::has per slot per call,
    // e.g. 6 dict probes on every leaf-function call, all immediately clobbered).
    // A resumed coroutine (p_resume) restores its saved slots — including the
    // params/return seeded on the original entry — so it is a fast call too.
    // Per frame: inline calls switch these to the callee's and back.
    bool fast_call = chunk->fast_params && (p_fast_args != nullptr || p_resume != nullptr);
    int  fast_param_count = fast_call ? chunk->param_count : 0;
    int  fast_return_slot = fast_call ? chunk->return_slot : -1;
    auto is_fast_slot = [&](int slot) -> bool {
        return fast_call && (slot < fast_param_count || slot == fast_return_slot);
    };
    // Declared locals (Dim'd / params / return) are always written by their
    // Dim initialiser or the call seeding before any read, so they are neither
    // seeded from nor flushed to variables[] (call_internal skips their
    // save/erase for the same reason).  Implicit (undeclared) locals keep the
    // legacy seed/flush so `x = x + 1` on a leaked instance variable still
    // sees it.
    const uint8_t *local_declared = chunk->local_declared.ptr();
    int local_declared_n = chunk->local_declared.size();
    auto is_declared_slot = [&](int slot) -> bool {
        return slot < local_declared_n && local_declared[slot] != 0;
    };
	if (p_resume) {
		locals = p_resume->vm_locals;
	} else if (p_initial_locals) {
        // Parallel worker — use pre-initialized locals (with loop var set).
        locals = *p_initial_locals;
    } else {
        locals.resize(chunk->local_count);
        for (int i = 0; i < chunk->local_count; i++) {
            // Fast-call param/return slots are seeded from p_fast_args right
            // after this loop, and declared locals by their Dim initialiser,
            // so skip the (thrice-)Dictionary probe for them.  Their slot just
            // needs resetting to NIL: a raw reset when the pooled frame left an
            // inline payload behind, one engine assign otherwise (no `Variant
            // initial` temporary — that was new_nil + assign + destroy, three
            // engine calls per slot per call).
            if (is_fast_slot(i) || is_declared_slot(i) || i >= chunk->local_names.size()) {
                Variant &reset = locals.write[i];
                if (vgfast::g_layout_ok && vgfast::is_pod_type(vgfast::vtype(reset))) {
                    memset(&reset, 0, sizeof(Variant));
                } else {
                    reset = Variant();
                }
                continue;
            }
            Variant initial;
            {
                const String &name = chunk->local_names[i];
                // Part R: compiler-generated temporaries (__cse_*, __inv_to_*,
                // __const_step_*) are ALWAYS written before they are read (they
                // exist only to hold an intermediate the very next opcode
                // consumes) and, being "__"-prefixed, can never collide with a
                // user/global/builtin identifier — VB6 names start with a letter,
                // so "__" is the reserved compiler-internal prefix (cf. the
                // scope-dump skip in call_internal).  All three seed probes below
                // are therefore guaranteed misses AND the seeded value is dead:
                // skip them exactly like the fast-slot skip above.  This removed
                // the last per-call Dictionary::has on hot leaf calls (a leaf like
                // `f(x) = x + 1` compiles one __cse_ temp → 3 probes every call).
                const bool is_compiler_temp = (name.length() >= 2 && name[0] == '_' && name[1] == '_');
                if (!name.is_empty() && !is_compiler_temp) {
                    if (variables.has(name)) {
                        initial = variables[name];
                    } else if (builtin_constants.has(name)) {
                        initial = builtin_constants[name];
                    } else if (get_global_scope().has(name)) {
                        initial = get_global_scope()[name];
                    }
                }
            }
            locals.write[i] = std::move(initial);
        }
    }

    // ── Fast-call seeding ──────────────────────────────────────────────
    // Drop the coerced argument values straight into the leading local slots,
    // and initialise return_slot (if >= 0) from the last p_fast_args element
    // (the typed zero the caller computed from the return type).
    if (fast_call) {
        for (int i = 0; i < fast_param_count && i < p_fast_count && i < locals.size(); i++) {
            vgfast::assign(locals.write[i], p_fast_args[i]);
        }
        if (fast_return_slot >= 0 && fast_return_slot < locals.size()) {
            // The caller appends the typed return-init value after the params.
            if (p_fast_count > fast_param_count) {
                vgfast::assign(locals.write[fast_return_slot], p_fast_args[fast_param_count]);
            }
        }
    }
    if (vg_jit_deopt_resume.active) {
        vg_jit_deopt_resume.active = false;
        const int n = (int)vg_jit_deopt_resume.locals.size();
        if (locals.size() < n) {
            locals.resize(n);
        }
        for (int i = 0; i < n && i < locals.size(); i++) {
            locals.write[i] = vg_jit_deopt_resume.locals[i];
        }
        if (vg_jit_deopt_resume.ip >= 0 && vg_jit_deopt_resume.ip < (int)chunk->code.size()) {
            vm.ip = vg_jit_deopt_resume.ip;
        }
        vg_jit_deopt_resume.locals.clear();
    }

    // ── v4.8: Hybrid typed local storage ──────────────────────────────
    // Parallel typed arrays let us bypass the Variant constructor/destructor
    // overhead for variables with known compiler types (VT_INT=1, VT_FLOAT=2).
    // read_local() / sync_local() maintain both views in sync.
    // ────────────────────────────────────────────────────────────────────
    // v6.0 (Part S): raw C++ shadow arrays (were PackedInt64Array/
    // PackedFloat64Array).  These are PURELY INTERNAL to execute_bytecode — the
    // debugger observes the Variant `locals` view, never these — so a plain
    // std::vector (value-initialised to zero, direct pointer-indexed access)
    // replaces the GDExtension ptrcall that every typed local read/write used to
    // pay: PackedInt64Array::set/operator[] crossed the extension boundary once
    // per hot i64/f64 opcode (OP_INC_LOCAL_I64, OP_LESS_EQUAL_I64, ...).
    // Sized to locals.size() (not chunk->local_count) so that every access
    // site's existing `slot < locals.size()` guard also proves the raw
    // index is in bounds — pointer operator[] is unchecked, whereas the old
    // PackedInt64Array::set silently ignored OOB.
    // v6.0 (Part AA): stack SBO for the typed shadow arrays.  Part S made these
    // plain std::vector (killing the Packed*Array ptrcall) but each remained a
    // per-call heap alloc — TWO allocations on EVERY execute_bytecode entry,
    // sized to the (usually tiny) local count, and the f64 array is pure dead
    // weight for an all-integer function.  Keep both in C++-stack inline buffers
    // for the common small-frame case (zero heap); spill to std::vector only
    // when a frame has more locals than the inline capacity (bigger functions
    // whose per-call work amortises the alloc).  All [slot] sites below (and the
    // by-ref lambda captures) are pointer-indexed identically either way.
    constexpr int TYPED_LOCALS_INLINE = 8;
    const size_t _typed_n = (size_t)locals.size();
    int64_t _typed_i64_inline[TYPED_LOCALS_INLINE];
    double  _typed_f64_inline[TYPED_LOCALS_INLINE];
    std::vector<int64_t> _typed_i64_heap;
    std::vector<double>  _typed_f64_heap;
    int64_t* typed_i64_locals;
    double*  typed_f64_locals;
    if (_typed_n <= (size_t)TYPED_LOCALS_INLINE) {
        for (size_t _ti = 0; _ti < _typed_n; _ti++) {
            _typed_i64_inline[_ti] = 0;
            _typed_f64_inline[_ti] = 0.0;
        }
        typed_i64_locals = _typed_i64_inline;
        typed_f64_locals = _typed_f64_inline;
    } else {
        _typed_i64_heap.assign(_typed_n, 0);
        _typed_f64_heap.assign(_typed_n, 0.0);
        typed_i64_locals = _typed_i64_heap.data();
        typed_f64_locals = _typed_f64_heap.data();
    }
    // Seed typed locals from initial Variant locals using type info.
    for (int i = 0; i < chunk->local_count && i < chunk->local_types.size(); i++) {
        uint8_t lt = chunk->local_types[i];
        if (lt == 1 && i < locals.size()) {
            const Variant &lv = locals[i];
            const Variant::Type vt = vgfast::vtype(lv);
            typed_i64_locals[i] = (vt == Variant::INT) ? vgfast::vint(lv) : (vt == Variant::NIL ? 0 : (int64_t)lv);
        } else if (lt == 2 && i < locals.size()) {
            const Variant &lv = locals[i];
            const Variant::Type vt = vgfast::vtype(lv);
            typed_f64_locals[i] = (vt == Variant::FLOAT) ? vgfast::vfloat(lv) : (vt == Variant::NIL ? 0.0 : vb_to_double(lv));
        }
    }

    // Expose the current bytecode frame's locals to the debugger.
    // Saved/restored so nested execute_bytecode() calls (e.g. Function calls)
    // don't clobber the outer frame's pointer on return.
    Vector<Variant>* prev_debug_bc_locals = debug_bc_locals;
    BytecodeChunk*   prev_debug_bc_chunk  = debug_bc_chunk;
    const int prev_debug_bc_ip = debug_bc_ip;
    // Saved only when set: a plain String copy + restore + destroy was three
    // engine calls per frame for a value that is empty outside Include'd code.
    vgfast::OptString prev_debug_bc_source_file;
    prev_debug_bc_source_file.save_if_set(debug_bc_source_file);
    debug_bc_locals = &locals;
    debug_bc_chunk  = chunk;
    debug_bc_ip = p_ip_start;

    // When running as a parallel worker (p_initial_locals provided), keep
    // all local variable access thread-local — never touch the shared
    // variables[] Dictionary.  This enables lock-free parallel execution.
    const bool isolated_locals = (p_initial_locals != nullptr);

    auto get_local_name = [&](int slot) -> String {
        if (slot >= 0 && slot < chunk->local_names.size()) {
            return chunk->local_names[slot];
        }
        return String();
    };

    // Fused local opcodes (x = x + 1) write variables[] here and never reach
    // OP_SET_GLOBAL. Whenever detection has to happen at this write. Compiler
    // temps stay out of it. No sections: needs_var_sync is false, one branch.
    auto publish_synced_global = [&](const String &name) {
        if (name.length() >= 2 && name[0] == '_' && name[1] == '_') {
            return;
        }
        check_whenever_conditions(name, variables[name]);
        check_expression_conditions();
    };

    // Shadow-array + Whenever mirroring shared by the two store flavours below.
    auto sync_local_tail = [&](int slot) {
        const Variant &stored = locals[slot];
        // ── v4.8: Update typed shadow arrays ───────────────────
        if (slot < chunk->local_types.size()) {
            uint8_t lt = chunk->local_types[slot];
            if (lt == 1) {
                const Variant::Type st = vgfast::vtype(stored);
                typed_i64_locals[slot] = (st == Variant::INT) ? vgfast::vint(stored) : (int64_t)stored;
            } else if (lt == 2) {
                const Variant::Type st = vgfast::vtype(stored);
                typed_f64_locals[slot] = (st == Variant::FLOAT) ? vgfast::vfloat(stored) : vb_to_double(stored);
            }
        }
        // Fast path: skip the expensive variables[] Dictionary sync
        // when no Whenever callbacks need it (v2.4.1 optimisation).
        // Also skip when running as isolated parallel worker (v4.1).
        // Fast-call param/return slots are ALWAYS pure-local (never mirrored
        // into variables[]) so that even an active Whenever can't leak them.
        if (needs_var_sync && !isolated_locals && !is_fast_slot(slot)) {
            String name = get_local_name(slot);
            if (!name.is_empty() && !builtin_constants.has(name)) {
                variables[name] = stored;
                publish_synced_global(name);
            }
        }
    };
    auto sync_local = [&](int slot, const Variant &value) {
        if (slot < 0 || slot >= locals.size()) {
            return;
        }
        // Inline payloads (int/float/bool/Vector*/Color…) are stored with a
        // raw copy; everything else takes the refcounting engine assign.
        vgfast::assign(locals.write[slot], value);
        sync_local_tail(slot);
    };
    // Store a value the caller no longer needs (popped operand): moves
    // instead of copying, so a non-POD payload costs one swap rather than a
    // release + retain round-trip through the engine.
    auto sync_local_owned = [&](int slot, Variant &&value) {
        if (slot < 0 || slot >= locals.size()) {
            return;
        }
        Variant &dst = locals.write[slot];
        if (vgfast::g_layout_ok && vgfast::is_pod_type(vgfast::vtype(value)) && vgfast::is_pod_type(vgfast::vtype(dst))) {
            memcpy(&dst, &value, sizeof(Variant));
        } else {
            dst = std::move(value);
        }
        sync_local_tail(slot);
    };

    auto read_local = [&](int slot) -> Variant {
        if (slot >= 0 && slot < locals.size()) {
            if (!needs_var_sync || isolated_locals || is_fast_slot(slot)) {
                return locals[slot];
            }
            // Slow path: read from variables dictionary to pick up
            // changes made by Whenever callbacks or nested calls
            String name = get_local_name(slot);
            if (!name.is_empty()) {
                if (variables.has(name)) {
                    Variant current = variables[name];
                    locals.write[slot] = current;
                    if (slot < chunk->local_types.size()) {
                        uint8_t lt = chunk->local_types[slot];
                        if (lt == 1) typed_i64_locals[slot] = (int64_t)current;
                        else if (lt == 2) typed_f64_locals[slot] = vb_to_double(current);
                    }
                    return current;
                }
                if (builtin_constants.has(name)) {
                    Variant current = builtin_constants[name];
                    locals.write[slot] = current;
                    if (slot < chunk->local_types.size()) {
                        uint8_t lt = chunk->local_types[slot];
                        if (lt == 1) typed_i64_locals[slot] = (int64_t)current;
                        else if (lt == 2) typed_f64_locals[slot] = vb_to_double(current);
                    }
                    return current;
                }
                if (get_global_scope().has(name)) {
                    Variant current = get_global_scope()[name];
                    locals.write[slot] = current;
                    if (slot < chunk->local_types.size()) {
                        uint8_t lt = chunk->local_types[slot];
                        if (lt == 1) typed_i64_locals[slot] = (int64_t)current;
                        else if (lt == 2) typed_f64_locals[slot] = vb_to_double(current);
                    }
                    return current;
                }
            }
            return locals[slot];
        }
        return Variant();
    };

    auto resolve_scene_tree = [&]() -> SceneTree * {
        SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
        if (tree) {
            return tree;
        }
        if (owner) {
            if (Node *node = Object::cast_to<Node>(owner)) {
                return node->get_tree();
            }
        }
        return nullptr;
    };

    auto pop_value = [&]() -> Variant {
        if (vm.stack.size() <= stack_base) {
            if (stack_profile_enabled) {
                stack_profile_sample.underflow_count++;
            }
            return Variant();
        }
        int top_idx = vm.stack.size() - 1;
        Variant v = std::move(vm.stack[top_idx]);
        vm.stack.pop_back();
        if (stack_profile_enabled) {
            stack_profile_sample.pop_count++;
        }
        return v;
    };

    uint8_t current_opcode = 0;
    int last_opcode_offset = 0;

    auto push_value = [&](auto &&value) {
        // Scalars are built in place on the operand stack (no Variant
        // from_type_constructor engine call); Variants are copied raw when
        // their payload is inline and through the engine otherwise.
        using _PVT = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<_PVT, bool>) {
            vm.stack.push_bool(value);
        } else if constexpr (std::is_integral_v<_PVT>) {
            vm.stack.push_int((int64_t)value);
        } else if constexpr (std::is_floating_point_v<_PVT>) {
            vm.stack.push_float((double)value);
        } else {
            vm.stack.push_back(std::forward<decltype(value)>(value));
        }
        if (stack_profile_enabled) {
            stack_profile_sample.push_count++;
            uint64_t depth = (uint64_t)(vm.stack.size() - stack_base);
            if (depth > stack_profile_sample.max_depth) {
                stack_profile_sample.max_depth = depth;
                stack_profile_sample.growth_events++;
                if (stack_trace_enabled) {
                    vg_stack_trace_report(depth, (int)current_opcode, last_opcode_offset);
                }
            }
        }
    };

    auto to_int = [&](const Variant &value) -> int64_t {
        switch (vgfast::vtype(value)) {
            case Variant::INT:
                return vgfast::vint(value);
            case Variant::FLOAT:
                return (int64_t)vgfast::vfloat(value);
            case Variant::BOOL:
                return vgfast::vbool(value) ? 1 : 0;
            case Variant::STRING:
                return ((String)value).to_int();
            default:
                return (int64_t)value;
        }
    };

    auto to_double = [&](const Variant &value) -> double {
        switch (vgfast::vtype(value)) {
            case Variant::FLOAT:
                return vgfast::vfloat(value);
            case Variant::INT:
                return (double)vgfast::vint(value);
            case Variant::BOOL:
                return vgfast::vbool(value) ? 1.0 : 0.0;
            case Variant::STRING:
                return vb_to_double(value);
            default:
                return (double)value;
        }
    };

    // ── v4.8: Fast typed local readers/writers ─────────────────────
    // Bypass Variant entirely for known-typed locals. These are used
    // by the typed arithmetic opcodes (OP_INC_LOCAL_I64, etc.) to
    // avoid the read_local()→to_int() Variant round-trip.
    auto read_local_i64 = [&](int slot) -> int64_t {
        if (slot >= 0 && slot < locals.size()) {
            if ((!needs_var_sync || isolated_locals) && slot < chunk->local_types.size() && chunk->local_types[slot] == 1) {
                return typed_i64_locals[slot];
            }
            // Fallback: use Variant path
            return to_int(read_local(slot));
        }
        return 0;
    };
    auto read_local_f64 = [&](int slot) -> double {
        if (slot >= 0 && slot < locals.size()) {
            if ((!needs_var_sync || isolated_locals) && slot < chunk->local_types.size() && chunk->local_types[slot] == 2) {
                return typed_f64_locals[slot];
            }
            return to_double(read_local(slot));
        }
        return 0.0;
    };
    // Direct typed write that also updates the shadow array
    auto sync_local_i64 = [&](int slot, int64_t value) {
        if (slot < 0 || slot >= locals.size()) return;
        typed_i64_locals[slot] = value;
        // Always keep locals[] in sync for debugger and Variant read_local
        vgfast::set_int(locals.write[slot], value);
        if (slot < chunk->local_types.size() && chunk->local_types[slot] == 1) {
            if (needs_var_sync && !isolated_locals) {
                String name = get_local_name(slot);
                if (!name.is_empty() && !builtin_constants.has(name)) {
                    variables[name] = Variant(value);
                    publish_synced_global(name);
                }
            }
        } else {
            sync_local(slot, Variant(value));
        }
    };
    auto sync_local_f64 = [&](int slot, double value) {
        if (slot < 0 || slot >= locals.size()) return;
        typed_f64_locals[slot] = value;
        vgfast::set_float(locals.write[slot], value);
        if (slot < chunk->local_types.size() && chunk->local_types[slot] == 2) {
            if (needs_var_sync && !isolated_locals) {
                String name = get_local_name(slot);
                if (!name.is_empty() && !builtin_constants.has(name)) {
                    variables[name] = Variant(value);
                    publish_synced_global(name);
                }
            }
        } else {
            sync_local(slot, Variant(value));
        }
    };

    auto to_bool = [&](const Variant &value) -> bool {
        switch (vgfast::vtype(value)) {
            case Variant::BOOL:
                return vgfast::vbool(value);
            case Variant::INT:
                return vgfast::vint(value) != 0;
            case Variant::FLOAT:
                return !Math::is_zero_approx(vgfast::vfloat(value));
            case Variant::STRING:
                return !String(value).is_empty();
            case Variant::NIL:
                return false;
            default:
                return value != Variant();
        }
    };

    // The underflow report is a separate cold, never-inlined body so that the
    // check itself (one compare on nearly every opcode) stays inline: with the
    // diagnostics in the same lambda GCC emitted an out-of-line call for it.
    auto ensure_stack_fail = [&](int count) VG_COLD_LAMBDA -> bool {
        {
            if (stack_profile_enabled) {
                stack_profile_sample.underflow_count++;
            }
            UtilityFunctions::printerr("VisualGasic: bytecode stack underflow in ",
                func ? func->name : "<null>", " need=", count,
                " have=", (int64_t)(vm.stack.size() - stack_base),
                " ip=", vm.ip, " last_op=", (int)current_opcode,
                " code_size=", (int)chunk->code.size(),
                " stack_base=", (int64_t)stack_base,
                " stack_size=", (int64_t)vm.stack.size(),
                " p_ip_start=", p_ip_start,
                " p_ip_end=", p_ip_end,
                " isolated=", isolated_locals ? 1 : 0);
            // Dump full bytecode for diagnosis
            String dump = "  [DUMP] bytecode for " + (func ? func->name : String("<null>")) + ": ";
            for (int di = 0; di < chunk->code.size() && di < 80; di++) {
                dump += String::num_int64(chunk->code[di]) + " ";
            }
            UtilityFunctions::printerr(dump);
            // Dump constants
            String cdump = "  [DUMP] constants: ";
            for (int ci = 0; ci < chunk->constants.size() && ci < 16; ci++) {
                cdump += "[" + String::num_int64(ci) + "]=" + String(chunk->constants[ci]) + " ";
            }
            UtilityFunctions::printerr(cdump);
            return false;
        }
    };
    auto ensure_stack = [&](int count) -> bool {
        if (VG_UNLIKELY((int)(vm.stack.size() - stack_base) < count)) {
            return ensure_stack_fail(count);
        }
        return true;
    };

    auto finalize_profile = [&]() {
        if (!profiling_enabled) {
            return;
        }
        if (full_profile_enabled) {
            const uint64_t now = vg_profile_tsc();
            if (full_profile_prev_op >= 0) {
                full_profile_close_prev(now);
                full_profile_prev_op = -1;
            }
            // Publish this frame's inclusive time for the caller's exclusive math.
            const uint64_t inclusive = now - full_profile_entry_tsc;
            const uint64_t nested = vg_opcode_profile_nested_acc() - full_profile_entry_acc;
            vg_sub_profile_add(func ? func->name : String("<main>"),
                    inclusive > nested ? inclusive - nested : 0);
            vg_opcode_profile_nested_acc() = full_profile_entry_acc + inclusive;
        }
        vg_opcode_profile_depth--;
        if (vg_opcode_profile_depth < 0) {
            vg_opcode_profile_depth = 0;
        }
        if (is_outermost_profile) {
            opcode_profile_dump();
            if (full_profile_enabled) {
                opcode_full_profile_dump();
                sub_profile_dump();
            }
        }
    };

    auto finalize_stack_profile = [&]() {
        if (!stack_profile_enabled) {
            return;
        }
        vg_stack_profile_dump(stack_profile_sample,
                (!stack_profile_label.engaged() || stack_profile_label.get().is_empty())
                        ? String("<bytecode>") : stack_profile_label.get());
    };

    // VB6: False is 0 and True is -1. Godot refuses int/float compared with bool,
    // and the bytecode path treated that as fatal. A fatal compare aborts the
    // Sub and the caller re-runs it in the AST, so earlier Prints and assignments
    // happen twice and later results are lost. vg_evaluate_vb_numeric covers
    // the same cases for the AST interpreter.
    auto apply_variant_op = [&](Variant::Operator op) -> bool {
        if (!ensure_stack(2)) {
            return false;
        }
        // Numeric fast path: both operands are Integer/Double already on the
        // stack, so compare / add / subtract / multiply in place and push the
        // scalar result directly.  Mirrors Variant::evaluate exactly for these
        // type pairs (int op int → int with wraparound, any float → double,
        // comparisons → bool); everything else takes the engine path below.
        {
            const Variant &bv = vm.stack.back();
            const Variant &av = vm.stack[vm.stack.size() - 2];
            const Variant::Type ta = vgfast::vtype(av);
            const Variant::Type tb = vgfast::vtype(bv);
            // Option Compare Text: the tree-walk compares two strings with
            // nocasecmp. The flag used to be ignored here, so a JIT helper
            // that followed this path would disagree with the AST once the
            // directive actually parsed.
            if (option_compare_text && ta == Variant::STRING && tb == Variant::STRING) {
                bool rel = true;
                bool rb = false;
                const int cmp = String(av).nocasecmp_to(String(bv));
                switch (op) {
                    case Variant::OP_EQUAL: rb = cmp == 0; break;
                    case Variant::OP_NOT_EQUAL: rb = cmp != 0; break;
                    case Variant::OP_LESS: rb = cmp < 0; break;
                    case Variant::OP_LESS_EQUAL: rb = cmp <= 0; break;
                    case Variant::OP_GREATER: rb = cmp > 0; break;
                    case Variant::OP_GREATER_EQUAL: rb = cmp >= 0; break;
                    default: rel = false; break;
                }
                if (rel) {
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value(rb);
                    return true;
                }
            }
            const bool a_num = (ta == Variant::INT || ta == Variant::FLOAT);
            const bool b_num = (tb == Variant::INT || tb == Variant::FLOAT);
            if (a_num && b_num) {
                if (ta == Variant::INT && tb == Variant::INT) {
                    const int64_t a = vgfast::vint(av);
                    const int64_t b = vgfast::vint(bv);
                    bool handled = true;
                    bool rb = false;
                    int64_t ri = 0;
                    bool is_bool = true;
                    switch (op) {
                        case Variant::OP_EQUAL: rb = (a == b); break;
                        case Variant::OP_NOT_EQUAL: rb = (a != b); break;
                        case Variant::OP_LESS: rb = (a < b); break;
                        case Variant::OP_LESS_EQUAL: rb = (a <= b); break;
                        case Variant::OP_GREATER: rb = (a > b); break;
                        case Variant::OP_GREATER_EQUAL: rb = (a >= b); break;
                        case Variant::OP_ADD: is_bool = false; ri = (int64_t)((uint64_t)a + (uint64_t)b); break;
                        case Variant::OP_SUBTRACT: is_bool = false; ri = (int64_t)((uint64_t)a - (uint64_t)b); break;
                        case Variant::OP_MULTIPLY: is_bool = false; ri = (int64_t)((uint64_t)a * (uint64_t)b); break;
                        default: handled = false; break;
                    }
                    if (handled) {
                        vm.stack.pop_back();
                        vm.stack.pop_back();
                        if (is_bool) push_value(rb); else push_value(ri);
                        return true;
                    }
                } else {
                    const double a = (ta == Variant::INT) ? (double)vgfast::vint(av) : vgfast::vfloat(av);
                    const double b = (tb == Variant::INT) ? (double)vgfast::vint(bv) : vgfast::vfloat(bv);
                    bool handled = true;
                    bool rb = false;
                    double rf = 0.0;
                    bool is_bool = true;
                    switch (op) {
                        case Variant::OP_EQUAL: rb = (a == b); break;
                        case Variant::OP_NOT_EQUAL: rb = (a != b); break;
                        case Variant::OP_LESS: rb = (a < b); break;
                        case Variant::OP_LESS_EQUAL: rb = (a <= b); break;
                        case Variant::OP_GREATER: rb = (a > b); break;
                        case Variant::OP_GREATER_EQUAL: rb = (a >= b); break;
                        case Variant::OP_ADD: is_bool = false; rf = a + b; break;
                        case Variant::OP_SUBTRACT: is_bool = false; rf = a - b; break;
                        case Variant::OP_MULTIPLY: is_bool = false; rf = a * b; break;
                        default: handled = false; break;
                    }
                    if (handled) {
                        vm.stack.pop_back();
                        vm.stack.pop_back();
                        if (is_bool) push_value(rb); else push_value(rf);
                        return true;
                    }
                }
            }
            // Vector2 / Vector3 / Color arithmetic.  The same operator
            // evaluators Godot registers for these pairs (component-wise
            // + - * / between equal types, * and / by a scalar, scalar *
            // tuple, exact == and <>), computed on the inline payloads and
            // written over the left operand's slot.  Both operands are
            // inline payloads, so nothing is released; the engine path
            // below cost an evaluate call plus three Variant destructor
            // calls per Vector3 op.  Anything else (Vector3i, Basis *
            // Vector3, ordering compares, ...) still goes to the engine.
            if (vgfast::g_layout_ok) {
                const bool a_tuple = (ta == Variant::VECTOR3 || ta == Variant::VECTOR2 || ta == Variant::COLOR);
                const bool b_tuple = (tb == Variant::VECTOR3 || tb == Variant::VECTOR2 || tb == Variant::COLOR);
                if ((a_tuple && (tb == ta || b_num)) || (a_num && b_tuple && op == Variant::OP_MULTIPLY)) {
                    Variant *out = &vm.stack[vm.stack.size() - 2];
                    const Variant::Type tt = a_tuple ? ta : tb;
                    bool handled = true;
                    bool rb = false;
                    bool is_bool = false;
                    if (a_tuple && tb == ta) {
                        switch (op) {
                            case Variant::OP_EQUAL: case Variant::OP_NOT_EQUAL: {
                                is_bool = true;
                                bool eq;
                                if (tt == Variant::VECTOR3) eq = (vgfast::vvec3(av) == vgfast::vvec3(bv));
                                else if (tt == Variant::VECTOR2) eq = (vgfast::vvec2(av) == vgfast::vvec2(bv));
                                else eq = (vgfast::vcolor(av) == vgfast::vcolor(bv));
                                rb = (op == Variant::OP_EQUAL) ? eq : !eq;
                                break;
                            }
                            case Variant::OP_ADD: case Variant::OP_SUBTRACT:
                            case Variant::OP_MULTIPLY: case Variant::OP_DIVIDE: {
                                if (tt == Variant::VECTOR3) {
                                    const Vector3 a = vgfast::vvec3(av), b = vgfast::vvec3(bv);
                                    Vector3 r;
                                    if (op == Variant::OP_ADD) r = a + b;
                                    else if (op == Variant::OP_SUBTRACT) r = a - b;
                                    else if (op == Variant::OP_MULTIPLY) r = a * b;
                                    else r = a / b;
                                    vgfast::raw_init_vector3(out, r);
                                } else if (tt == Variant::VECTOR2) {
                                    const Vector2 a = vgfast::vvec2(av), b = vgfast::vvec2(bv);
                                    Vector2 r;
                                    if (op == Variant::OP_ADD) r = a + b;
                                    else if (op == Variant::OP_SUBTRACT) r = a - b;
                                    else if (op == Variant::OP_MULTIPLY) r = a * b;
                                    else r = a / b;
                                    vgfast::raw_init_vector2(out, r);
                                } else {
                                    const Color a = vgfast::vcolor(av), b = vgfast::vcolor(bv);
                                    Color r;
                                    if (op == Variant::OP_ADD) r = a + b;
                                    else if (op == Variant::OP_SUBTRACT) r = a - b;
                                    else if (op == Variant::OP_MULTIPLY) r = a * b;
                                    else r = a / b;
                                    vgfast::raw_init_color(out, r);
                                }
                                break;
                            }
                            default: handled = false; break;
                        }
                    } else if (a_tuple) {
                        // tuple * scalar, tuple / scalar (Godot converts the
                        // scalar to real_t; int division by zero is not an
                        // error for these pairs either).
                        const float s = (float)vgfast::vnum(bv);
                        if (op == Variant::OP_MULTIPLY || op == Variant::OP_DIVIDE) {
                            const bool mul = (op == Variant::OP_MULTIPLY);
                            if (tt == Variant::VECTOR3) {
                                const Vector3 a = vgfast::vvec3(av);
                                vgfast::raw_init_vector3(out, mul ? a * s : a / s);
                            } else if (tt == Variant::VECTOR2) {
                                const Vector2 a = vgfast::vvec2(av);
                                vgfast::raw_init_vector2(out, mul ? a * s : a / s);
                            } else {
                                const Color a = vgfast::vcolor(av);
                                vgfast::raw_init_color(out, mul ? a * s : a / s);
                            }
                        } else {
                            handled = false;
                        }
                    } else {
                        // scalar * tuple
                        const float s = (float)vgfast::vnum(av);
                        if (tt == Variant::VECTOR3) vgfast::raw_init_vector3(out, vgfast::vvec3(bv) * s);
                        else if (tt == Variant::VECTOR2) vgfast::raw_init_vector2(out, vgfast::vvec2(bv) * s);
                        else vgfast::raw_init_color(out, vgfast::vcolor(bv) * s);
                    }
                    if (handled) {
                        vm.stack.pop_back();
                        if (is_bool) {
                            vgfast::set_bool(*out, rb);
                        }
                        return true;
                    }
                }
            }
        }
        {
            // Godot's variant_evaluate often reports valid=true with a NIL
            // result for INT/FLOAT ± Nothing. That disagrees with VB's
            // asymmetric rule (left Nothing → Nothing; numeric left +
            // Nothing → coerce right to 0). Prefer vg_evaluate_vb_numeric
            // whenever either operand is NIL for ADD/SUB/MUL.
            const size_t top = vm.stack.size() - 1;
            const Variant::Type ta_nil = vgfast::vtype(vm.stack[top - 1]);
            const Variant::Type tb_nil = vgfast::vtype(vm.stack[top]);
            if ((op == Variant::OP_ADD || op == Variant::OP_SUBTRACT || op == Variant::OP_MULTIPLY) &&
                    (ta_nil == Variant::NIL || tb_nil == Variant::NIL)) {
                Variant vb_result;
                if (vg_evaluate_vb_numeric(op, vm.stack[top - 1], vm.stack[top], vb_result)) {
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value(vb_result);
                    return true;
                }
            }
            // In place: evaluate straight from the two stack slots into a raw
            // result buffer (the engine placement-constructs it), then drop
            // the right operand and overwrite the left.  Skips two moved-out
            // operand Variants, a NIL result and their destructor calls.
            alignas(Variant) unsigned char result_raw[sizeof(Variant)];
            GDExtensionBool valid = false;
            internal::gdextension_interface_variant_evaluate((GDExtensionVariantOperator)op,
                    vm.stack[top - 1]._native_ptr(), vm.stack[top]._native_ptr(), result_raw, &valid);
            if (valid) {
                vm.stack.pop_back();
                Variant &slot = vm.stack[top - 1];
                if (!vgfast::is_pod_type(vgfast::vtype(slot))) slot.~Variant();
                memcpy((void *)&slot, result_raw, sizeof(Variant));
                return true;
            }
            reinterpret_cast<Variant *>(result_raw)->~Variant();
        }
        Variant b = pop_value();
        Variant a = pop_value();
        Variant result;
        bool valid = false;
        Variant::evaluate(op, a, b, result, valid);
        if (!valid) {
			// Match AST Nothing propagation and VB True=-1 compares without
			// restarting a partially executed Sub.
			if (vg_evaluate_vb_numeric(op, a, b, result)) {
				push_value(result);
				return true;
			}
            // Rate-limit error output to avoid spam
            static int error_count = 0;
            static uint64_t last_error_time = 0;
            uint64_t now = Time::get_singleton()->get_ticks_msec();
            error_count++;
            
            // Only print error once per second max
            if (now - last_error_time > 1000) {
                String debug_msg = vformat("Op:%d TypeA:%d TypeB:%d ValA:%s ValB:%s line:%d (count: %d)", 
                    (int)op, (int)a.get_type(), (int)b.get_type(), a, b, debug_state.current_line, error_count);
                UtilityFunctions::printerr("VisualGasic: invalid operation in bytecode - ", debug_msg);
                last_error_time = now;
                error_count = 0;
            }
            return false;
        }
        push_value(result);
        return true;
    };

    // Part V: bind the bytecode as a raw pointer instead of a Vector<uint8_t>&.
    // The bytecode is immutable for the entire execute_bytecode run, so ptr() is
    // stable.  Every opcode fetch (VG_BREAK's `op = code[vm.ip++]`, once per
    // executed instruction) and every operand byte read previously went through
    // Vector<uint8_t>::operator[] → CowData<uint8_t>::get (a _ptr load + index
    // indirection) — ~1.4% of call-heavy instructions.  A raw pointer makes all
    // 95 `code[...]` reads a single direct load.  Guarded by code_size: an empty
    // chunk (ptr()==nullptr) is never indexed (the dispatch loop and
    // read_const_index both bound-check against code_size first).
    const uint8_t *code = chunk->code.ptr();
    int code_size = chunk->code.size();
    // For parallel workers p_ip_end constrains execution to the body range.
    int effective_code_end = (p_ip_end > 0 && p_ip_end <= code_size) ? p_ip_end : code_size;
    bool success = true;

    // Part W: lazily cache the Tier3 thread-local reference on first OP_CALL.
    // vgjit3::thread_jit3() returns a reference to a cross-TU `static thread_local`
    // (general-dynamic TLS model) -> every call is an out-of-line __tls_get_addr,
    // and OP_CALL invoked it on EVERY call (~3.8% of call-heavy instructions on a
    // 1M-iteration call loop).  The thread-local address is stable for the whole
    // execute_bytecode run (bytecode executes synchronously on one thread; parallel
    // workers each run their own invocation on their own thread), so resolve it
    // once on the first OP_CALL and reuse the pointer.  Left null for leaf chunks
    // (no OP_CALL) so they never pay the TLS lookup at all.
#ifndef VG_WEB_BUILD
    vgjit3::Tier3* _t3_cached = nullptr;
#endif
    // The frame's result is written straight into r_ret (an explicit Return
    // value at OP_RETURN_VALUE, otherwise the stack top at cleanup); the old
    // result_snapshot / explicit_return pair was two new_nil + two destroy +
    // two copy engine calls per frame.
    bool has_explicit_return = false;

    // ── v3.2: Try/Catch handler stack for nested exception handling ──
    struct TryHandler {
        int catch_ip;
        int stack_depth;  // vm.stack.size() at OP_SETUP_TRY (for unwinding)
    };
    Vector<TryHandler> try_handler_stack;
	if (p_resume) {
		for (const Pair<int, int> &handler : p_resume->handlers) {
			try_handler_stack.push_back({handler.first, handler.second + (int)stack_base});
		}
	}
    // Publish this run's live handler count on top of the caller's so
    // raise_error() can tell a Try-caught error from an unhandled one.
    // RAII-restored on every exit (cleanup, early return on Await suspend).
    struct TryDepthGuard {
        int &ref; int prev;
        TryDepthGuard(int &r) : ref(r), prev(r) {}
        ~TryDepthGuard() { ref = prev; }
    } _try_depth_guard(active_try_depth);
    // Per frame: an inline call bumps it when the caller's On Error mode
    // covers the callee (call_internal's HandlerDepthGuard) and restores it
    // on return; the guard above still resets the member on every exit.
    int _prev_try_depth = _try_depth_guard.prev;
    auto sync_try_depth = [&]() { active_try_depth = _prev_try_depth + try_handler_stack.size(); };
    sync_try_depth();
    // In-VM inline call frames (see the OP_CALL inline path below): frames
    // above inline_base_count were pushed by this run; try_handler_stack
    // entries below inline_try_base belong to an outer inline caller, so a
    // callee's error must not unwind into them before its frame is popped.
    const int inline_base_count = vm.inline_frame_count;
    int inline_try_base = 0;
    bool inline_call_error_pending = false;   // set when a callee's error was just propagated

    // Snapshot global variables that this function may write via OP_SET_GLOBAL.
    // If bytecode execution fails and the AST fallback re-runs the function,
    // we need to rollback globals to prevent double-mutation (e.g. wave += 1
    // executed in bytecode, then again in AST fallback → wave += 2).
    //
    // Skip this scan for parallel-body sub-range execution (p_ip_end > 0):
    //  1. The scan would run over the FULL chunk (not just the body range),
    //     and multi-byte opcodes like OP_PARALLEL_FOR_BEGIN can desync it.
    //  2. Parallel bodies have no AST fallback, so rollback is unnecessary.
    // v6.0 perf: Vector<Pair> instead of a heap Dictionary — usually holds 0-1
    // entries, and an empty Vector allocates nothing, so this removes a per-call
    // Dictionary construction (+ a keys() Array on the rare rollback path).
    Vector<Pair<String, Variant>> saved_globals;
    if (p_ip_end <= 0) {
      if (!chunk->globals_scan_done) {
        // One-time full-chunk walk: collect the deterministic set of global
        // names written via OP_SET_GLOBAL into chunk->globals_written, so the
        // per-call rollback snapshot below iterates that small list instead of
        // re-walking the ENTIRE bytecode on every single call (a large per-call
        // cost for big Subs like the C64 CPU-step function).
        int scan_ip = 0;
        while (scan_ip < code_size) {
            uint8_t scan_op = code[scan_ip++];
            if ((scan_op == OP_SET_GLOBAL || scan_op == OP_SET_INDEX_GLOBAL || scan_op == OP_APPEND_GLOBAL)
                    && scan_ip + 1 < code_size) {
                int idx = (code[scan_ip + 1] << 8) | code[scan_ip];
                if (idx >= 0 && idx < chunk->constants.size()) {
                    String gname = chunk->constants[idx];
                    if (chunk->globals_written.find(gname) == -1) {
                        chunk->globals_written.push_back(gname);
                    }
                }
                scan_ip += 2; // skip the 2-byte name index
            } else if ((scan_op == OP_APPEND_INDEX_GLOBAL || scan_op == OP_APPEND_SUB_INDEX_GLOBAL)
                    && scan_ip + 3 < code_size) {
                int idx = (code[scan_ip + 1] << 8) | code[scan_ip];
                if (idx >= 0 && idx < chunk->constants.size()) {
                    String gname = chunk->constants[idx];
                    if (chunk->globals_written.find(gname) == -1) {
                        chunk->globals_written.push_back(gname);
                    }
                }
                scan_ip += 4;
            } else {
                // Skip operands with the canonical opcode-length table so the
                // scan never reads data bytes as OP_SET_GLOBAL (a missed
                // global loses its rollback snapshot). Inline parallel/task
                // bodies are walked too; a global written there is kept.
                const int op_start = scan_ip - 1;
                if (scan_op == OP_PACKED_RIBBON_EXPAND_GLOBAL && scan_ip + 14 < code_size) {
                    for (int gi = 2; gi < 6; gi++) {
                        int idx = (code[scan_ip + gi * 2 + 1] << 8) | code[scan_ip + gi * 2];
                        if (idx >= 0 && idx < chunk->constants.size()) {
                            String gname = chunk->constants[idx];
                            if (chunk->globals_written.find(gname) == -1) {
                                chunk->globals_written.push_back(gname);
                            }
                        }
                    }
                }
                scan_ip = op_start + VisualGasicOptimizer::instruction_size(chunk->code, op_start);
            }
        }
        chunk->globals_scan_done = true;
      }
      // The snapshot itself is now LAZY: OP_SET_GLOBAL records a global's
      // pre-write value the first time it is written in this frame (see
      // snapshot_global_before_write).  The eager loop here used to pay
      // has()+get()+Variant copy for EVERY global the chunk could ever write,
      // on EVERY call — an `If __ready Then Exit Sub` guard Sub that
      // initialises ~80 module globals cost ~78k cycles per call for that
      // alone (Backlight City: 42k calls, 23% of the whole build).
    }
    bool snapshot_globals_active = (p_ip_end <= 0) && !p_initial_locals && !chunk->globals_written.is_empty();
    // One bit per globals_written[] entry: already snapshotted in this frame.
    uint64_t _gw_bits_inline[4] = { 0, 0, 0, 0 };
    std::vector<uint64_t> _gw_bits_heap;
    uint64_t *gw_bits = _gw_bits_inline;
    if (snapshot_globals_active && chunk->globals_written.size() > 256) {
        _gw_bits_heap.assign((chunk->globals_written.size() + 63) / 64, 0);
        gw_bits = _gw_bits_heap.data();
    }

    auto read_constant = [&](int idx) -> Variant {
        if (idx >= 0 && idx < chunk->constants.size()) {
            return chunk->constants[idx];
        }
        return Variant();
    };

    // Read a 16-bit little-endian constant pool index from the bytecode
    // stream, advancing vm.ip by 2.  All constant-pool operands use this
    // encoding as of v4.3 (lifted from the old 1-byte / 256-entry limit).
    auto read_const_index = [&]() -> int {
        if (vm.ip + 1 >= code_size) {
            return 0;
        }
        uint8_t lo = code[vm.ip++];
        uint8_t hi = code[vm.ip++];
        return (hi << 8) | lo;
    };

    // ── v3.2: Centralized error recovery (Runtime Error Recovery) ──
    // Called after raise_error(). Checks try handler stack and On Error mode.
    // Returns true if error was handled (caller should break/VG_BREAK).
    // When push_default=true, pushes default_val onto stack for expression contexts.
    auto try_recover_error = [&](const Variant& default_val = Variant(), bool push_default = true) -> bool {
        // Priority 1: Try/Catch handler stack (innermost handler wins).
        // Handlers below inline_try_base belong to an inline caller: the
        // callee frame is popped first (loop top / cleanup), then the caller
        // catches.
        if (try_handler_stack.size() > inline_try_base) {
            TryHandler handler = try_handler_stack[try_handler_stack.size() - 1];
            try_handler_stack.resize(try_handler_stack.size() - 1);
            sync_try_depth();
            // Build exception dictionary (matches OP_THROW behavior)
            Dictionary ex = vg_make_exception(error_state.message, error_state.code);
            // Unwind VM stack to handler's saved depth
            while ((int)vm.stack.size() > handler.stack_depth) {
                vm.stack.pop_back();
            }
            push_value(ex);
            error_state.has_error = false;
            vm.ip = handler.catch_ip;
            return true;
        }
        // Priority 2: On Error Resume Next
        if (error_state.mode == ErrorState::RESUME_NEXT) {
            error_state.has_error = false;
            if (push_default) push_value(default_val);
            return true;
        }
        // Priority 3: On Error GoTo Label. Jump to the handler and remember
        // the statement that raised so Resume / Resume Next can return.
        if (error_state.mode == ErrorState::GOTO_LABEL && chunk && chunk->label_ips.has(error_state.label.to_lower())) {
            const int handler_ip = chunk->label_ips[error_state.label.to_lower()];
            int stmt_start = 0;
            int resume_next = code_size;
            const Vector<int> &starts = chunk->stmt_starts;
            for (int si = 0; si < starts.size(); si++) {
                if (starts[si] <= last_opcode_offset) {
                    stmt_start = starts[si];
                } else {
                    resume_next = starts[si];
                    break;
                }
            }
            error_state.resume_ip = stmt_start;
            error_state.resume_next_ip = resume_next;
            error_state.has_error = false;
            if ((int)vm.stack.size() > stack_base) {
                vm.stack.resize(stack_base);
            }
            vm.ip = handler_ip;
            return true;
        }
        // NONE mode: return false → abort.
        
        // Exception Assistant: break into debugger on unhandled errors (VB6 style)
        if (error_state.mode == ErrorState::NONE && VisualGasicLanguage::get_break_on_error()) {
            EngineDebugger* err_debugger = EngineDebugger::get_singleton();
            String err_script_path = debug_state.current_file;
            if (err_debugger && err_debugger->is_active() && !err_script_path.is_empty()) {
                VisualGasicLanguage::set_current_break_location(err_script_path, debug_state.current_line);
                
                // Send error_break message with error details
                Array error_data;
                error_data.push_back(err_script_path);
                error_data.push_back(debug_state.current_line);
                error_data.push_back(error_state.message);
                error_data.push_back(error_state.code);
                err_debugger->send_message("visualgasic:error_break", error_data);
                
                // Also send current state for inspection
                _send_variables_to_debugger(err_debugger);
                _send_call_stack_to_debugger(err_debugger);
                err_debugger->line_poll();
                
                VisualGasicLanguage::vg_debug_wait();
                
                // VB6 behavior: when the user presses Continue (or Debug
                // then later Continue), the error is dismissed and execution
                // resumes past the errored statement.  Clear the error state
                // and return true so the opcode handler continues normally
                // instead of propagating to a native_msgbox.
                // (If the user chose End, the game process is terminated by
                // the editor, so we'll never reach this point.)
                error_state.has_error = false;
                if (push_default) push_value(default_val);
                return true;
            }
        }
        
        return false;
    };

    // MemberNameCacheEntry is declared in visual_gasic_instance.h.  Main-thread
    // runs share one vector per chunk (_member_cache_by_chunk) so the memo
    // survives across calls: the Backlight City build invokes _triangle()/
    // _quad()/_box() tens of thousands of times, and a per-run cache made each
    // of those calls re-intern every StringName, re-run classify_draw_kind and
    // re-walk the OP_NEW_OBJECT nocasecmp cascade for Vector3/Color/Basis.
    // Parallel-For workers run concurrently on other threads, so they keep a
    // per-run local vector exactly as before.  HashMap nodes are individually
    // allocated, so the reference taken here stays valid while nested calls
    // insert entries for other chunks.
    Vector<MemberNameCacheEntry> local_member_name_cache;
    Vector<MemberNameCacheEntry> *member_name_cache_ptr = &local_member_name_cache;
    if (!is_parallel_worker && script.is_valid()) {
		refresh_script_caches();
        if (_member_cache_last_chunk == chunk && _member_cache_last_ptr) {
            member_name_cache_ptr = _member_cache_last_ptr;
        } else if (chunk->member_memo.cache && chunk->member_memo.instance_serial == _instance_serial &&
                chunk->member_memo.generation == _member_cache_generation) {
            // Chunk-side memo: survives alternation between helpers (the
            // one-entry front cache above only covers a tight self-loop).
            member_name_cache_ptr = static_cast<Vector<MemberNameCacheEntry> *>(chunk->member_memo.cache);
            _member_cache_last_chunk = chunk;
            _member_cache_last_ptr = member_name_cache_ptr;
        } else {
            member_name_cache_ptr = &_member_cache_by_chunk[chunk];
            _member_cache_last_chunk = chunk;
            _member_cache_last_ptr = member_name_cache_ptr;
            chunk->member_memo.cache = member_name_cache_ptr;
            chunk->member_memo.instance_serial = _instance_serial;
            chunk->member_memo.generation = _member_cache_generation;
        }
    }
    // Accessed through member_name_cache_ptr below (inline calls repoint it).
    // The hot lookup holds the vector's data pointer so it does not call
    // ptrw() (an out-of-line copy-on-write check) on every member opcode.
    // Rebind after a resize and whenever the frame switches chunks.
    MemberNameCacheEntry *member_cache_raw = nullptr;
    int member_cache_raw_n = 0;
    auto rebind_member_cache = [&]() {
        Vector<MemberNameCacheEntry> &cache_vec = *member_name_cache_ptr;
        const int n = cache_vec.size();
        if (n > 0 && n == chunk->constants.size()) {
            member_cache_raw = cache_vec.ptrw();
            member_cache_raw_n = n;
        } else {
            member_cache_raw = nullptr;
            member_cache_raw_n = 0;
        }
    };

    // First-touch allocation and per-name classification live in a cold,
    // never-inlined body; the hot lookup below is a size compare, an index
    // and a flag test so it inlines into every member-cache opcode.
    auto ensure_member_cache_entry_slow = [&](int idx) VG_COLD_LAMBDA -> MemberNameCacheEntry& {
        // Lazy first-touch allocation (see declaration above): a chunk reaches
        // here only if it actually executes a member-cache opcode.
        if ((*member_name_cache_ptr).size() != chunk->constants.size()) {
            (*member_name_cache_ptr).resize(chunk->constants.size());
        }
        MemberNameCacheEntry &entry = (*member_name_cache_ptr).write[idx];
        if (!entry.initialized) {
            Variant member_variant = read_constant(idx);
            entry.primary_string = String(member_variant);
            entry.primary_name = entry.primary_string;
            entry.lower_string = entry.primary_string.to_lower();
            {
                const String &ls = entry.lower_string;
                if (ls.length() == 1) {
                    const char32_t c = ls[0];
                    entry.axis = c == 'x' ? 0 : c == 'y' ? 1 : c == 'z' ? 2 : c == 'w' ? 3 : -1;
                    entry.color_axis = c == 'r' ? 0 : c == 'g' ? 1 : c == 'b' ? 2 : c == 'a' ? 3 : -1;
                } else if (ls == "red") entry.color_axis = 0;
                else if (ls == "green") entry.color_axis = 1;
                else if (ls == "blue") entry.color_axis = 2;
                else if (ls == "alpha") entry.color_axis = 3;
            }
            entry.draw_kind = classify_draw_kind(entry.primary_string);
            entry.is_array_ctor = entry.primary_string.nocasecmp_to("Array") == 0;
            entry.is_vartype = entry.primary_string.nocasecmp_to("VarType") == 0;
            {
                const String &ps = entry.primary_string;
                const int plen = ps.length();
                if (plen == 3 || plen == 5) {
                    if (ps.nocasecmp_to("Min") == 0) entry.pure_builtin = MemberNameCacheEntry::PB_MIN;
                    else if (ps.nocasecmp_to("Max") == 0) entry.pure_builtin = MemberNameCacheEntry::PB_MAX;
                    else if (ps.nocasecmp_to("Int") == 0) entry.pure_builtin = MemberNameCacheEntry::PB_INT;
                    else if (ps.nocasecmp_to("Fix") == 0) entry.pure_builtin = MemberNameCacheEntry::PB_FIX;
                    else if (ps.nocasecmp_to("LerpF") == 0) entry.pure_builtin = MemberNameCacheEntry::PB_LERPF;
                } else if (plen == 4 || plen == 7) {
                    // Same entry as call_builtin_expr_evaluated: vb_to_integer,
                    // which does not raise on a bad string (that raise is
                    // builtin_clng, a different call path).
                    if (ps.nocasecmp_to("CLng") == 0 || ps.nocasecmp_to("CInt") == 0 ||
                            ps.nocasecmp_to("CLngLng") == 0) {
                        entry.pure_builtin = MemberNameCacheEntry::PB_TO_I64;
                    }
                }
            }
            entry.initialized = true;
        }
        rebind_member_cache();
        if (member_cache_raw && idx >= 0 && idx < member_cache_raw_n) {
            return member_cache_raw[idx];
        }
        return (*member_name_cache_ptr).write[idx];
    };
    auto ensure_member_cache_entry = [&](int idx) -> MemberNameCacheEntry& {
        if (VG_LIKELY(member_cache_raw && idx >= 0 && idx < member_cache_raw_n &&
                member_cache_raw[idx].initialized)) {
            return member_cache_raw[idx];
        }
        return ensure_member_cache_entry_slow(idx);
    };

    // Lazy global rollback snapshot (see saved_globals above).  `exists` /
    // `existing_value` come from the lookup OP_SET_GLOBAL already did for
    // type preservation, so no second Dictionary probe is needed.
    auto snapshot_global_before_write = [&](int const_idx, const String &name, bool exists, const Variant &existing_value) {
        if (!snapshot_globals_active || !exists) return;
        MemberNameCacheEntry &mc = ensure_member_cache_entry(const_idx);
        if (mc.gw_index == -2) {
            mc.gw_index = chunk->globals_written.find(name);
        }
        const int gi = mc.gw_index;
        if (gi < 0) return;
        const uint64_t mask = (uint64_t)1 << (gi & 63);
        if (gw_bits[gi >> 6] & mask) return;
        gw_bits[gi >> 6] |= mask;
        saved_globals.push_back({ name, existing_value });
    };

    // Pointer to the module variable `key` inside `variables`, or nullptr when
    // the name is not a key right now.  Hits are memoized per constant slot
    // and validated against VgVariables::generation (bumped by erase / clear /
    // whole-dictionary replacement — the only operations that can move or
    // free a value inside Godot's node-allocated HashMap).  Misses are never
    // memoized: a later plain store can create the key without a bump.
    // Lock-free parallel workers share the memo with the main thread, so they
    // read it but do not write it (same rule as the other per-site memos).
    auto global_value_ptr = [&](int const_idx, const StringName &key) -> Variant * {
        MemberNameCacheEntry &e = (*member_name_cache_ptr).write[const_idx];
        if (e.gptr && e.gptr_gen == variables.generation) {
            return e.gptr;
        }
        if (!variables.has(key)) {
            if (!is_parallel_worker) e.gptr = nullptr;
            return nullptr;
        }
        Variant *p = &variables[key];
        if (!is_parallel_worker) {
            e.gptr = p;
            e.gptr_gen = variables.generation;
        }
        return p;
    };

    auto ensure_snake_case = [&](MemberNameCacheEntry &entry) -> bool {
        if (entry.snake_computed) {
            return entry.has_snake;
        }
        entry.snake_computed = true;
        String snake = entry.primary_string.to_snake_case();
        if (snake != entry.primary_string) {
            entry.snake_name = StringName(snake);
            entry.has_snake = true;
        } else {
            entry.has_snake = false;
        }
        return entry.has_snake;
    };

    // Returns an index, not a pointer: the entry is shared across runs now, and
    // the obj->get()/set() calls made while a preference is being established
    // can re-enter VG (setter signals) and push_back() onto the same vector.
    auto resolve_class_preference = [&](MemberNameCacheEntry &entry, const StringName &class_name) -> int {
        for (int i = 0; i < entry.class_preferences.size(); i++) {
            if (entry.class_preferences[i].class_name == class_name) {
                return i;
            }
        }
        MemberNameCacheEntry::ClassPreference pref;
        pref.class_name = class_name;
        entry.class_preferences.push_back(pref);
        return entry.class_preferences.size() - 1;
    };

    // ── In-VM inline call frames ─────────────────────────────────────────
    // A resolved module-level fast_params Sub/Function whose body is
    // vg_chunk_inline_eligible() runs inside THIS execute_bytecode() run:
    // OP_CALL parks the caller's per-frame state in vm.inline_frames and
    // switches the frame variables (chunk, code, locals, stack_base, typed
    // shadows, member cache, error snapshot …) to the callee; the end of the
    // callee's code (or OP_RETURN_VALUE) switches them back and pushes the
    // result.  This replaces OP_CALL → call_internal() → execute_bytecode()
    // (two C++ frames, a dozen RAII guards, the JIT probe, TLS, locals-pool
    // bookkeeping …) — about 3.5k instructions per call on an empty Sub,
    // more than twice GDScript's call cost — with a few hundred.
    // Semantics are those of call_internal + the base-frame prologue/cleanup
    // (see inline_frame_push / inline_frame_return below); anything not
    // mirrored is excluded by the eligibility scan or the per-call gate.
    // VG_INLINE_CALLS=0 disables the path (every call takes call_internal).
    // (inline_base_count / inline_try_base are declared with the Try depth
    // bookkeeping above so try_recover_error can see them.)
    static const bool _vg_inline_calls_off = []() {
        const char *e = std::getenv("VG_INLINE_CALLS");
        return e && e[0] == '0' && e[1] == '\0';
    }();
    const bool inline_calls_ok = !_vg_inline_calls_off && !is_parallel_worker && !is_sub_range &&
            !p_initial_locals && !debug_frames_active && !profiling_enabled &&
            !stack_profile_enabled && !stack_trace_enabled && script.is_valid();

    // ── Lean loop (visual_gasic_vm_fastloop.h) ─────────────────────────────
    // It runs the simple opcodes of an ordinary run.  A run with a per-opcode
    // hook (opcode or stack profiling, an attached debugger), a Parallel For
    // body and a worker thread keep every opcode on its handler; so does
    // VG_FASTLOOP=0.  The typed shadow arrays must cover the base frame's
    // slots (they are sized by the locals this run started with).
    // VG_FASTLOOP_VERIFY=1 is for test runs: see vg_op_fastloop.
#if VG_FASTLOOP_AVAILABLE
    static const int _vg_fastloop_env = []() {   // 0 = off, 1 = on, 2 = on and verified
        const char *e = std::getenv("VG_FASTLOOP");
        if (e && e[0] == '0' && e[1] == '\0') {
            return 0;
        }
        const char *v = std::getenv("VG_FASTLOOP_VERIFY");
        return (v && v[0] == '1' && v[1] == '\0') ? 2 : 1;
    }();
    const bool fastloop_ok = _vg_fastloop_env != 0 && vgfast::g_layout_ok && !is_parallel_worker && !is_sub_range &&
            !p_initial_locals && !debug_frames_active && !profiling_enabled &&
            !stack_profile_enabled && !stack_trace_enabled && locals.size() >= chunk->local_count;
    const bool fastloop_verify = _vg_fastloop_env == 2;
    VMFastFrame fast_frame;
    fast_frame.stack = &vm.stack;
    fast_frame.locals = &locals;
#endif
    // The loop works from a description of the frame being executed.  This
    // brings it up to date; it is called wherever the frame variables it
    // copies are set: before the first dispatch, at the end of
    // inline_frame_push and at the end of inline_frame_pop.
    auto fast_frame_sync = [&]() {
        rebind_member_cache();
#if VG_FASTLOOP_AVAILABLE
        if (!fastloop_ok) {
            return;
        }
        fast_frame.code = code;
        // Not for the loop: a frame with no room for an instruction, and a
        // chunk whose type table is longer than its slot count (the shadow
        // arrays cover local_count slots).
        fast_frame.safe_end = (effective_code_end >= 3 && chunk->local_types.size() <= chunk->local_count)
                ? code + (effective_code_end - 2) : code;
        fast_frame.constants = chunk->constants.ptr();
        fast_frame.constant_count = (uint32_t)chunk->constants.size();
        fast_frame.local_types = chunk->local_types.ptr();
        fast_frame.local_type_count = (uint32_t)chunk->local_types.size();
        fast_frame.local_declared = chunk->local_declared.ptr();
        fast_frame.local_declared_count = (uint32_t)chunk->local_declared.size();
        fast_frame.typed_i64 = typed_i64_locals;
        fast_frame.typed_f64 = typed_f64_locals;
        fast_frame.member_cache = member_name_cache_ptr;
        fast_frame.stack_base = stack_base;
        fast_frame.snapshot_globals_active = snapshot_globals_active;
        fast_frame.compare_text = option_compare_text;
        fast_frame.gw_bits = gw_bits;
#endif
    };

    // Same resolution as the prologue above, for a callee chunk.
    auto inline_member_cache_for = [&](BytecodeChunk *c) -> Vector<MemberNameCacheEntry> * {
        if (_member_cache_last_chunk == c && _member_cache_last_ptr) {
            return _member_cache_last_ptr;
        }
        Vector<MemberNameCacheEntry> *p;
        if (c->member_memo.cache && c->member_memo.instance_serial == _instance_serial &&
                c->member_memo.generation == _member_cache_generation) {
            p = static_cast<Vector<MemberNameCacheEntry> *>(c->member_memo.cache);
        } else {
            p = &_member_cache_by_chunk[c];
            c->member_memo.cache = p;
            c->member_memo.instance_serial = _instance_serial;
            c->member_memo.generation = _member_cache_generation;
        }
        _member_cache_last_chunk = c;
        _member_cache_last_ptr = p;
        return p;
    };

    // Switch this run to `callee_chunk`/`callee_func` with `args` as the
    // (uncoerced) ByVal arguments.  Mirrors call_internal's fast-params
    // binding and the prologue above; returns false (nothing changed) only
    // when the frame limit is hit.
    auto inline_frame_push = [&](BytecodeChunk *callee_chunk, SubDefinition *callee_func,
                                 Variant *args, int argc) -> bool {
        constexpr int INLINE_FRAME_LIMIT = 1024;
        if (vm.inline_frame_count >= INLINE_FRAME_LIMIT) {
            return false;
        }
        while ((int)vm.inline_frames.size() <= vm.inline_frame_count) {
            vm.inline_frames.emplace_back();
        }
        VMInlineCallFrame &fr = vm.inline_frames[vm.inline_frame_count];
        // ── park the caller ──
        fr.chunk = chunk;
        fr.func = func;
        fr.return_ip = vm.ip;
        fr.code_size = code_size;
        fr.effective_code_end = effective_code_end;
        fr.stack_base = stack_base;
        fr.fast_call = fast_call;
        fr.fast_param_count = fast_param_count;
        fr.fast_return_slot = fast_return_slot;
        fr.local_declared = local_declared;
        fr.local_declared_n = local_declared_n;
        fr.typed_i64 = typed_i64_locals;
        fr.typed_f64 = typed_f64_locals;
        fr.member_cache = member_name_cache_ptr;
        fr.has_explicit_return = has_explicit_return;
        fr.snapshot_globals_active = snapshot_globals_active;
        fr.gw_bits = gw_bits;
        fr.saved_globals_start = saved_globals.size();
        fr.try_base = inline_try_base;
        fr.active_try_depth = _prev_try_depth;
        fr.jump_target = jump_target;
        fr.current_sub = current_sub;
        fr.block_scope_frames = std::move(vm.block_scope_frames);
        vm.block_scope_frames.clear();
        // error_state as call_internal's prev_error snapshot
        fr.error_mode = (int)error_state.mode;
        fr.error_has_error = error_state.has_error;
        fr.error_code = error_state.code;
        fr.error_line = error_state.error_line;
        fr.error_label.reset();
        fr.error_label.save_if_set(error_state.label);
        fr.error_message.reset();
        fr.error_message.save_if_set(error_state.message);
        fr.error_file.reset();
        fr.error_file.save_if_set(error_state.error_file);

        // ── callee locals: a fresh pool frame, swapped into `locals` so the
        // reference (and debug_bc_locals) keeps pointing at the live frame ──
        const int callee_idx = vm.locals_depth++;
        while ((int)vm.locals_pool.size() <= callee_idx) vm.locals_pool.emplace_back();
        while ((int)vm.typed_i64_pool.size() <= callee_idx) vm.typed_i64_pool.emplace_back();
        while ((int)vm.typed_f64_pool.size() <= callee_idx) vm.typed_f64_pool.emplace_back();
        while ((int)vm.gw_bits_pool.size() <= callee_idx) vm.gw_bits_pool.emplace_back();
        fr.callee_locals_frame = callee_idx;
        std::swap(locals, vm.locals_pool[callee_idx]);

        // ── become the callee ──
        chunk = callee_chunk;
        func = callee_func;
        code = chunk->code.ptr();
        code_size = chunk->code.size();
        effective_code_end = code_size;
        stack_base = vm.stack.size();
        fast_call = true;
        fast_param_count = chunk->param_count;
        fast_return_slot = chunk->return_slot;
        local_declared = chunk->local_declared.ptr();
        local_declared_n = chunk->local_declared.size();
        has_explicit_return = false;
        member_name_cache_ptr = inline_member_cache_for(chunk);

        // The pool frame keeps this callee's size between calls (a Vector
        // resize is a copy-on-write probe + possible realloc even when the
        // size is unchanged).
        if (locals.size() != chunk->local_count) {
            locals.resize(chunk->local_count);
        }
        for (int i = 0; i < chunk->local_count; i++) {
            // Same seeding rules as the prologue: fast/declared/temp slots
            // are reset, implicit locals pick up a same-named module value.
            if (is_fast_slot(i) || is_declared_slot(i) || i >= chunk->local_names.size()) {
                Variant &reset = locals.write[i];
                if (vgfast::g_layout_ok && vgfast::is_pod_type(vgfast::vtype(reset))) {
                    memset(&reset, 0, sizeof(Variant));
                } else {
                    reset = Variant();
                }
                continue;
            }
            Variant initial;
            const String &name = chunk->local_names[i];
            const bool is_compiler_temp = (name.length() >= 2 && name[0] == '_' && name[1] == '_');
            if (!name.is_empty() && !is_compiler_temp) {
                if (variables.has(name)) {
                    initial = variables[name];
                } else if (builtin_constants.has(name)) {
                    initial = builtin_constants[name];
                } else if (get_global_scope().has(name)) {
                    initial = get_global_scope()[name];
                }
            }
            locals.write[i] = std::move(initial);
        }
        // Arguments: call_internal's precomputed coercion, written straight
        // into the (NIL) parameter slots.
        const int8_t *coerce = chunk->fast_param_coerce.ptr();
        const Parameter *params_r = func->parameters.ptr();
        for (int i = 0; i < fast_param_count && i < locals.size(); i++) {
            Variant &dst = locals.write[i];
            if (i < argc) {
                // The argument buffer is dead after this: move non-POD
                // payloads (one pointer swap) instead of retain + release.
                Variant &src = args[i];
                const Variant::Type st = vgfast::vtype(src);
                switch (coerce[i]) {
                    case 1:
                        if (st == Variant::INT) vgfast::assign(dst, src);
                        else vgfast::set_int(dst, (int64_t)VisualGasicInstance::vb_to_integer(src));
                        break;
                    case 2:
                        if (st == Variant::FLOAT) vgfast::assign(dst, src);
                        else vgfast::set_float(dst, vb_to_double(src));
                        break;
                    case 3:
                        if (st == Variant::STRING) dst = std::move(src);
                        else dst = Variant(VisualGasicInstance::vb_display_string(src));
                        break;
                    case 4:
                        if (st == Variant::BOOL) vgfast::assign(dst, src);
                        else vgfast::set_bool(dst, vb_to_bool(src));
                        break;
                    default:
                        if (vgfast::g_layout_ok && vgfast::is_pod_type(st)) vgfast::assign(dst, src);
                        else if (st == Variant::DICTIONARY && !params_r[i].is_by_ref) dst = VisualGasicInstance::copy_if_record(src);
                        else dst = std::move(src);
                        break;
                }
            } else if (params_r[i].is_optional) {
                vgfast::assign(dst, VisualGasicInstance::copy_optional_default(params_r[i].default_value));
            } else {
                UtilityFunctions::print("Runtime Error: Argument '", params_r[i].name, "' missing for ", func->name);
            }
        }
        if (func->type == SubDefinition::TYPE_FUNCTION && fast_return_slot >= 0 && fast_return_slot < locals.size()) {
            Variant &rs = locals.write[fast_return_slot];
            switch (chunk->fast_return_coerce) {
                case 1: vgfast::set_int(rs, 0); break;
                case 2: vgfast::set_float(rs, 0.0); break;
                case 3: rs = Variant(String()); break;
                case 4: vgfast::set_bool(rs, false); break;
                default: break;   // NIL
            }
        }
        // Typed shadow arrays from the pools (the base frame's live in C++
        // stack buffers), seeded exactly like the prologue.
        {
            const size_t n = (size_t)locals.size();
            std::vector<int64_t> &ti = vm.typed_i64_pool[callee_idx];
            std::vector<double> &tf = vm.typed_f64_pool[callee_idx];
            if (ti.size() < n) ti.resize(n);
            if (tf.size() < n) tf.resize(n);
            typed_i64_locals = ti.data();
            typed_f64_locals = tf.data();
            if (n) {
                memset(typed_i64_locals, 0, n * sizeof(int64_t));
                memset(typed_f64_locals, 0, n * sizeof(double));
            }
            for (int i = 0; i < chunk->local_count && i < chunk->local_types.size(); i++) {
                const uint8_t lt = chunk->local_types[i];
                if (lt == 1 && i < locals.size()) {
                    const Variant &lv = locals[i];
                    const Variant::Type vt = vgfast::vtype(lv);
                    typed_i64_locals[i] = (vt == Variant::INT) ? vgfast::vint(lv) : (vt == Variant::NIL ? 0 : (int64_t)lv);
                } else if (lt == 2 && i < locals.size()) {
                    const Variant &lv = locals[i];
                    const Variant::Type vt = vgfast::vtype(lv);
                    typed_f64_locals[i] = (vt == Variant::FLOAT) ? vgfast::vfloat(lv) : (vt == Variant::NIL ? 0.0 : vb_to_double(lv));
                }
            }
        }
        // Globals rollback snapshot (lazy, per OP_SET_GLOBAL) for this frame.
        snapshot_globals_active = !chunk->globals_written.is_empty();
        if (snapshot_globals_active) {
            std::vector<uint64_t> &gb = vm.gw_bits_pool[callee_idx];
            const size_t words = (size_t)((chunk->globals_written.size() + 63) / 64);
            if (gb.size() < words) gb.resize(words);
            gw_bits = gb.data();
            memset(gw_bits, 0, words * sizeof(uint64_t));
        } else {
            gw_bits = nullptr;
        }
        // call_internal: fresh error state; the caller's On Error mode counts
        // as an enclosing handler for raise_error()'s logging.
        error_state.mode = ErrorState::NONE;
        error_state.has_error = false;
        if (fr.error_mode == (int)ErrorState::RESUME_NEXT || fr.error_mode == (int)ErrorState::GOTO_LABEL) {
            _prev_try_depth++;
        }
        inline_try_base = try_handler_stack.size();
        sync_try_depth();
        current_sub = func;
        debug_bc_chunk = chunk;
        vm.ip = 0;
        vm.inline_frame_count++;
        fast_frame_sync();
        return true;
    };

    // Pop the innermost inline frame.  With `result_on_top` the operand
    // stack's top element is the call's value: it slides down to the call
    // site's slot as the callee's operands are dropped.  `error_unwind`
    // mirrors call_internal's unhandled-error propagation: the caller's
    // error mode/label/file come back while has_error + message/code/line
    // stay set, and no value is produced — the caller's loop top then runs
    // its own recovery (Try handler, On Error Resume Next, or a further
    // unwind).
    auto inline_frame_pop = [&](bool result_on_top, bool error_unwind) {
        VMInlineCallFrame &fr = vm.inline_frames[vm.inline_frame_count - 1];
        // ByRef write-back: the caller's OP_BYREF_LOAD (or the AST
        // write-back) reads the callee's final parameter values from
        // _last_byref_captures.  Like execute_bytecode's epilogue (and the
        // AST walker) this includes a callee that stopped on a runtime
        // error: it writes back what it had assigned so far.
        bool any_byref = false;
        if (current_sub) {
            for (int pi = 0; pi < current_sub->parameters.size(); pi++) {
                if (current_sub->parameters[pi].is_by_ref) {
                    any_byref = true;
                    break;
                }
            }
        }
        if (any_byref && current_sub && (!error_unwind || error_state.has_error)) {
            Vector<Pair<String, Variant>> bc_byref_captures;
            for (int pi = 0; pi < current_sub->parameters.size(); pi++) {
                if (!current_sub->parameters[pi].is_by_ref) {
                    continue;
                }
                Variant captured;
                if (pi < chunk->param_count && pi < locals.size()) {
                    captured = locals[pi];
                }
                bc_byref_captures.push_back({current_sub->parameters[pi].name, captured});
            }
            if (!bc_byref_captures.is_empty()) {
                _last_byref_captures = bc_byref_captures;
            }
        }
        // Release resources held by the callee's slots (LocalsFrameGuard).
        // Integer and Double slots stay scalars, so they have nothing to free.
        for (int i = 0; i < locals.size(); i++) {
            if (chunk && i < chunk->local_types.size()) {
                const uint8_t lt = chunk->local_types[i];
                if (lt == 1 || lt == 2) {
                    continue;
                }
            }
            const Variant::Type t = vgfast::vtype(locals[i]);
            if (t == Variant::OBJECT || t == Variant::ARRAY || t == Variant::DICTIONARY ||
                    t == Variant::CALLABLE || t == Variant::SIGNAL) {
                locals.write[i] = Variant();
            }
        }
        // A Whenever registered during the call mirrored the callee's locals
        // into variables[]; call_internal erases them after the call.
        if (needs_var_sync) {
            for (int i = 0; i < chunk->local_names.size(); i++) {
                if (is_fast_slot(i)) continue;
                const String &lname = chunk->local_names[i];
                if (lname.is_empty() || (lname.length() >= 2 && lname[0] == '_' && lname[1] == '_')) continue;
                variables.erase(lname);
            }
        }
        std::swap(locals, vm.locals_pool[fr.callee_locals_frame]);
        vm.locals_depth--;
        // Drop the callee's operands; a result on top takes the call's slot.
        if (result_on_top && vm.stack.size() > stack_base) {
            if (vm.stack.size() - 1 != stack_base) {
                vm.stack.pop_into(vm.stack[stack_base]);
            }
            vm.stack.resize(stack_base + 1);
        } else {
            vm.stack.resize(stack_base);
        }
        // The callee's globals snapshots: a finished call (normal return or a
        // runtime error — its writes stand, see the cleanup rollback rule)
        // drops them; a non-error bail keeps them for the base frame's
        // rollback, since the AST fallback re-runs everything.
        const bool callee_finished = !error_unwind || error_state.has_error;
        if (callee_finished && saved_globals.size() > fr.saved_globals_start) {
            saved_globals.resize(fr.saved_globals_start);
        }
        if (error_unwind && error_state.has_error) {
            inline_call_error_pending = true;
        }
        // ── restore the caller ──
        chunk = fr.chunk;
        func = fr.func;
        code = chunk->code.ptr();
        code_size = fr.code_size;
        effective_code_end = fr.effective_code_end;
        stack_base = fr.stack_base;
        fast_call = fr.fast_call;
        fast_param_count = fr.fast_param_count;
        fast_return_slot = fr.fast_return_slot;
        local_declared = fr.local_declared;
        local_declared_n = fr.local_declared_n;
        typed_i64_locals = fr.typed_i64;
        typed_f64_locals = fr.typed_f64;
        member_name_cache_ptr = static_cast<Vector<MemberNameCacheEntry> *>(fr.member_cache);
        has_explicit_return = fr.has_explicit_return;
        snapshot_globals_active = fr.snapshot_globals_active;
        gw_bits = fr.gw_bits;
        inline_try_base = fr.try_base;
        _prev_try_depth = fr.active_try_depth;
        sync_try_depth();
        jump_target = fr.jump_target;
        current_sub = fr.current_sub;
        vm.block_scope_frames = std::move(fr.block_scope_frames);
        fr.block_scope_frames.clear();
        if (error_unwind) {
            // had_unhandled_error path of call_internal (has_error, message,
            // code and line stay as the callee left them; a non-error bail
            // unwinding through here leaves has_error false).
            error_state.mode = (ErrorState::Mode)fr.error_mode;
            fr.error_label.restore_into(error_state.label);
            fr.error_file.restore_into(error_state.error_file);
        } else {
            error_state.mode = (ErrorState::Mode)fr.error_mode;
            error_state.has_error = fr.error_has_error;
            error_state.code = fr.error_code;
            error_state.error_line = fr.error_line;
            fr.error_label.restore_into(error_state.label);
            fr.error_message.restore_into(error_state.message);
            fr.error_file.restore_into(error_state.error_file);
        }
        fr.error_label.reset();
        fr.error_message.reset();
        fr.error_file.reset();
        debug_bc_chunk = chunk;
        vm.ip = fr.return_ip;
        vm.inline_frame_count--;
        fast_frame_sync();
    };

    // Normal callee exit (end of body, Exit Sub/Function, or Return <expr>
    // with the value already on the stack top).  Same result rules as the
    // base frame's cleanup: explicit Return value, else a Function's return
    // slot, else a Sub's stack top, else NIL.
    auto inline_frame_return = [&](bool value_on_top) {
        if (!value_on_top) {
            if (func->type == SubDefinition::TYPE_FUNCTION) {
                if (fast_return_slot >= 0 && fast_return_slot < locals.size()) {
                    vm.stack.push_back(std::move(locals.write[fast_return_slot]));   // slot left NIL
                } else {
                    vm.stack.resize(vm.stack.size() + 1);   // NIL
                }
            } else if (vm.stack.size() <= stack_base) {
                vm.stack.resize(vm.stack.size() + 1);   // NIL
            }
        }
        // `Function F(...) As Array` hands back a plain Array (call_internal).
        if (func->type == SubDefinition::TYPE_FUNCTION && chunk->fast_return_coerce == 5) {
            Variant &top = vm.stack.back();
            const Variant::Type rt = vgfast::vtype(top);
            if (rt != Variant::ARRAY && rt != Variant::NIL && Variant::can_convert(rt, Variant::ARRAY)) {
                top = Array(top);
            }
        }
        if (func->type == SubDefinition::TYPE_FUNCTION) {
            String typed_elem;
            if (vg_typed_array_return_elem(func->return_type, typed_elem)) {
                vm.stack.back() = vg_coerce_typed_array_return(vm.stack.back(), typed_elem);
            }
        }
        inline_frame_pop(true, false);
    };

    // -------- Computed-goto threaded dispatch (GCC/Clang) --------
    // We prefix each `case` label with a goto-label, and on GCC/Clang
    // the end of each handler jumps directly to the next opcode's label
    // via an indirect goto through a static dispatch table.  This avoids
    // the branch-predictor overhead of the switch and the while-loop
    // back-edge, giving ~15-25% faster opcode throughput.
    // MSVC falls back to the classic while+switch.

#if defined(__GNUC__) && !defined(__clang__)
// GCC: use computed goto for ~15-25% faster opcode dispatch.
// Clang: disabled — Clang's strict indirect-goto analysis rejects
// jumps across scoped variable declarations (e.g. Variant, String).
#define VG_USE_COMPUTED_GOTO 1
#else
#define VG_USE_COMPUTED_GOTO 0
#endif
#if VG_USE_COMPUTED_GOTO != VG_FASTLOOP_AVAILABLE
#error "The lean loop (visual_gasic_vm_fastloop.h) is entered through the computed-goto dispatch table: keep the two conditions the same."
#endif

#if VG_USE_COMPUTED_GOTO
    // Dispatch table: maps each opcode byte to the address of its handler label.
    // The old `static` table was filled under a plain bool flag with no
    // memory barrier; a worker thread could dispatch through zero pointers.
    // Process-wide table: a thread_local array costs a __tls_get_addr call
    // per dispatch in this dlopen'd library (GCC rematerializes the address).
    // Filled once under a mutex, published with release/acquire.
    static const void* dispatch_table[256];
    // The same table with the lean loop's opcodes (visual_gasic_vm_fastloop.h)
    // entering through vg_op_fastloop.
    static const void* dispatch_table_fast[256];
    static std::atomic<bool> dispatch_table_ready{false};
    static std::mutex dispatch_table_mutex;
    if (!dispatch_table_ready.load(std::memory_order_acquire)) {
      std::lock_guard<std::mutex> dispatch_table_lock(dispatch_table_mutex);
      if (!dispatch_table_ready.load(std::memory_order_relaxed)) {
        for (int _i = 0; _i < 256; _i++) dispatch_table[_i] = &&vg_op_default;
        dispatch_table[OP_CONSTANT]       = &&vg_op_constant;
        dispatch_table[OP_CONSTANT_LONG]  = &&vg_op_constant_long;
        dispatch_table[OP_POP]            = &&vg_op_pop;
        dispatch_table[OP_GET_GLOBAL]     = &&vg_op_get_global;
        dispatch_table[OP_SET_GLOBAL]     = &&vg_op_set_global;
        dispatch_table[OP_GET_LOCAL]      = &&vg_op_get_local;
        dispatch_table[OP_SET_LOCAL]      = &&vg_op_set_local;
        dispatch_table[OP_ADD]            = &&vg_op_add;
        dispatch_table[OP_SUBTRACT]       = &&vg_op_subtract;
        dispatch_table[OP_MULTIPLY]       = &&vg_op_multiply;
        dispatch_table[OP_DIVIDE]         = &&vg_op_divide;
        dispatch_table[OP_NEGATE]         = &&vg_op_negate;
        dispatch_table[OP_CONCAT]         = &&vg_op_concat;
        dispatch_table[OP_MOD]            = &&vg_op_mod;
        dispatch_table[OP_INT_DIVIDE]     = &&vg_op_int_divide;
        dispatch_table[OP_POWER]          = &&vg_op_power;
        dispatch_table[OP_LIKE]           = &&vg_op_like;
        dispatch_table[OP_SHL]            = &&vg_op_shl;
        dispatch_table[OP_SHR]            = &&vg_op_shr;
        dispatch_table[OP_ADD_I64]        = &&vg_op_add_i64;
        dispatch_table[OP_ADD_I64_CONST]  = &&vg_op_add_i64_const;
        dispatch_table[OP_SUB_I64]        = &&vg_op_sub_i64;
        dispatch_table[OP_SUB_I64_CONST]  = &&vg_op_sub_i64_const;
        dispatch_table[OP_MUL_I64]        = &&vg_op_mul_i64;
        dispatch_table[OP_MUL_I64_CONST]  = &&vg_op_mul_i64_const;
        dispatch_table[OP_ADD_F64]        = &&vg_op_add_f64;
        dispatch_table[OP_SUB_F64]        = &&vg_op_sub_f64;
        dispatch_table[OP_MUL_F64]        = &&vg_op_mul_f64;
        dispatch_table[OP_DIV_F64]        = &&vg_op_div_f64;
        dispatch_table[OP_ADD_LOCAL_I64_STACK]  = &&vg_op_add_local_i64_stack;
        dispatch_table[OP_SUB_LOCAL_I64_STACK]  = &&vg_op_sub_local_i64_stack;
        dispatch_table[OP_ADD_LOCAL_I64_CONST]  = &&vg_op_add_local_i64_const;
        dispatch_table[OP_SUB_LOCAL_I64_CONST]  = &&vg_op_sub_local_i64_const;
        dispatch_table[OP_INC_LOCAL_I64]  = &&vg_op_inc_local_i64;
        dispatch_table[OP_ACCUM_I64_MULADD_CONST] = &&vg_op_accum_i64_muladd_const;
        dispatch_table[OP_ARITH_SUM]      = &&vg_op_arith_sum;
        dispatch_table[OP_BRANCH_SUM]     = &&vg_op_branch_sum;
        dispatch_table[OP_SUM_ARRAY_I64]  = &&vg_op_sum_array_i64;
        dispatch_table[OP_SUM_DICT_I64]   = &&vg_op_sum_dict_i64;
        dispatch_table[OP_SUM_VGDICT_ALL_I64] = &&vg_op_sum_vgdict_all_i64;
        dispatch_table[OP_ARRAY_FILL_I64_SEQ]  = &&vg_op_array_fill_i64_seq;
        dispatch_table[OP_ALLOC_FILL_I64]      = &&vg_op_alloc_fill_i64;
        dispatch_table[OP_ALLOC_FILL_REPEAT_I64] = &&vg_op_alloc_fill_repeat_i64;
        dispatch_table[OP_STRING_REPEAT]       = &&vg_op_string_repeat;
        dispatch_table[OP_STRING_REPEAT_OUTER] = &&vg_op_string_repeat_outer;
        dispatch_table[OP_ABS]            = &&vg_op_abs;
        dispatch_table[OP_SGN]            = &&vg_op_sgn;
        dispatch_table[OP_SIN]            = &&vg_op_sin;
        dispatch_table[OP_COS]            = &&vg_op_cos;
        dispatch_table[OP_SQRT]           = &&vg_op_sqrt;
        dispatch_table[OP_TAN]            = &&vg_op_tan;
        dispatch_table[OP_ATAN2]          = &&vg_op_atan2;
        dispatch_table[OP_FLOOR_F]        = &&vg_op_floor_f;
        dispatch_table[OP_CEIL_F]         = &&vg_op_ceil_f;
        dispatch_table[OP_EXP]            = &&vg_op_exp;
        dispatch_table[OP_LOG]            = &&vg_op_log;
        dispatch_table[OP_LEN]            = &&vg_op_len;
        dispatch_table[OP_EQUAL]          = &&vg_op_equal;
        dispatch_table[OP_EQ_STR_CONST]   = &&vg_op_eq_str_const;
        dispatch_table[OP_NOT_EQUAL]      = &&vg_op_not_equal;
        dispatch_table[OP_GREATER]        = &&vg_op_greater;
        dispatch_table[OP_LESS]           = &&vg_op_less;
        dispatch_table[OP_GREATER_EQUAL]  = &&vg_op_greater_equal;
        dispatch_table[OP_LESS_EQUAL]     = &&vg_op_less_equal;
        dispatch_table[OP_EQUAL_I64]      = &&vg_op_equal_i64;
        dispatch_table[OP_NOT_EQUAL_I64]  = &&vg_op_not_equal_i64;
        dispatch_table[OP_LESS_EQUAL_I64] = &&vg_op_less_equal_i64;
        dispatch_table[OP_NOT]            = &&vg_op_not;
        dispatch_table[OP_AND]            = &&vg_op_and;
        dispatch_table[OP_OR]             = &&vg_op_or;
        dispatch_table[OP_XOR]            = &&vg_op_xor;
        dispatch_table[OP_JUMP]           = &&vg_op_jump;
        dispatch_table[OP_JUMP_IF_FALSE]  = &&vg_op_jump_if_false;
        dispatch_table[OP_JUMP_IF_TRUE]   = &&vg_op_jump_if_true;
        dispatch_table[OP_LOOP]           = &&vg_op_loop;
        dispatch_table[OP_FOR_INC_LE_LOOP] = &&vg_op_for_inc_le_loop;
        dispatch_table[OP_CALL]           = &&vg_op_call;
        dispatch_table[OP_RETURN]         = &&vg_op_return;
        dispatch_table[OP_RETURN_VALUE]   = &&vg_op_return_value;
        dispatch_table[OP_PRINT]          = &&vg_op_print;
        dispatch_table[OP_DEBUG_PRINT]    = &&vg_op_debug_print;
        dispatch_table[OP_NEW_ARRAY]      = &&vg_op_new_array;
        dispatch_table[OP_NEW_ARRAY_I64]  = &&vg_op_new_array_i64;
        dispatch_table[OP_NEW_DICT]       = &&vg_op_new_dict;
        dispatch_table[OP_GET_ARRAY]      = &&vg_op_get_array;
        dispatch_table[OP_SET_ARRAY]      = &&vg_op_set_array;
        dispatch_table[OP_GET_ARRAY_UNCHECKED]  = &&vg_op_get_array_unchecked;
        dispatch_table[OP_SET_ARRAY_UNCHECKED]  = &&vg_op_set_array_unchecked;
        dispatch_table[OP_GET_ARRAY_FAST]       = &&vg_op_get_array_fast;
        dispatch_table[OP_SET_ARRAY_FAST]       = &&vg_op_set_array_fast;
        dispatch_table[OP_GET_ARRAY_FAST_UNCHECKED] = &&vg_op_get_array_fast_unchecked;
        dispatch_table[OP_SET_ARRAY_FAST_UNCHECKED] = &&vg_op_set_array_fast_unchecked;
        dispatch_table[OP_GET_DICT_FAST]        = &&vg_op_get_dict_fast;
        dispatch_table[OP_GET_DICT_CONST]       = &&vg_op_get_dict_const;
        dispatch_table[OP_SET_DICT_FAST]        = &&vg_op_set_dict_fast;
        dispatch_table[OP_GET_DICT_TRUSTED]     = &&vg_op_get_dict_trusted;
        dispatch_table[OP_SET_DICT_TRUSTED]     = &&vg_op_set_dict_trusted;
        dispatch_table[OP_SET_DICT_LOCAL]       = &&vg_op_set_dict_local;
        dispatch_table[OP_SET_DICT_GLOBAL]      = &&vg_op_set_dict_global;
        dispatch_table[OP_DICT_HAS_KEY]         = &&vg_op_dict_has_key;
        dispatch_table[OP_DICT_SIZE]            = &&vg_op_dict_size;
        dispatch_table[OP_DICT_CLEAR_INPLACE]   = &&vg_op_dict_clear_inplace;
        dispatch_table[OP_DICT_KEYS]            = &&vg_op_dict_keys;
        dispatch_table[OP_DICT_VALUES]          = &&vg_op_dict_values;
        dispatch_table[OP_DICT_ERASE]           = &&vg_op_dict_erase;
        dispatch_table[OP_NEW_VGDICT]           = &&vg_op_new_vgdict;
        dispatch_table[OP_GET_VGDICT_LOCAL]     = &&vg_op_get_vgdict_local;
        dispatch_table[OP_SET_VGDICT_LOCAL]     = &&vg_op_set_vgdict_local;
        dispatch_table[OP_GET_MEMBER]    = &&vg_op_get_member;
        dispatch_table[OP_SET_MEMBER]    = &&vg_op_set_member;
        dispatch_table[OP_INTEROP_SET_NAME_LEN] = &&vg_op_interop_set_name_len;
        dispatch_table[OP_REGISTER_WHENEVER]    = &&vg_op_register_whenever;
        dispatch_table[OP_SUSPEND_WHENEVER]     = &&vg_op_suspend_whenever;
        dispatch_table[OP_RESUME_WHENEVER]      = &&vg_op_resume_whenever;
        dispatch_table[OP_RESTORE_DATA]         = &&vg_op_restore_data;
        dispatch_table[OP_READ_DATA]            = &&vg_op_read_data;
        dispatch_table[OP_LOAD_DATA]            = &&vg_op_load_data;
        dispatch_table[OP_DATA_FROM_STRING]     = &&vg_op_data_from_string;
        dispatch_table[OP_CLEAR_DATA]           = &&vg_op_clear_data;
        dispatch_table[OP_COERCE_TYPE]          = &&vg_op_coerce_type;
        dispatch_table[OP_ON_ERROR_RESUME_NEXT] = &&vg_op_on_error_resume_next;
        dispatch_table[OP_ON_ERROR_GOTO]        = &&vg_op_on_error_goto;
        dispatch_table[OP_ON_ERROR_GOTO_0]      = &&vg_op_on_error_goto_0;
        dispatch_table[OP_RESUME]               = &&vg_op_resume;
        dispatch_table[OP_RESUME_NEXT]          = &&vg_op_resume_next;
        dispatch_table[OP_RESUME_CLEAR]         = &&vg_op_resume_clear;
        dispatch_table[OP_NIL]            = &&vg_op_nil;
        dispatch_table[OP_TRUE]           = &&vg_op_true;
        dispatch_table[OP_FALSE]          = &&vg_op_false;
        dispatch_table[OP_DEBUG_LINE]     = &&vg_op_debug_line;
        dispatch_table[OP_STOP]           = &&vg_op_stop;
        dispatch_table[OP_IS_CLASS]       = &&vg_op_is_class;
        dispatch_table[OP_METHOD_CALL]    = &&vg_op_method_call;
        dispatch_table[OP_ITER_ARRAY]     = &&vg_op_iter_array;
        dispatch_table[OP_DICT_KEYS_CALL] = &&vg_op_dict_keys_call;
        dispatch_table[OP_PUSH_WITH]      = &&vg_op_push_with;
        dispatch_table[OP_POP_WITH]       = &&vg_op_pop_with;
        dispatch_table[OP_GET_WITH]       = &&vg_op_get_with;
        dispatch_table[OP_SETUP_TRY]      = &&vg_op_setup_try;
        dispatch_table[OP_POP_TRY]        = &&vg_op_pop_try;
        dispatch_table[OP_THROW]          = &&vg_op_throw;
        dispatch_table[OP_RETHROW]        = &&vg_op_rethrow;
        dispatch_table[OP_DUP]            = &&vg_op_dup;
        dispatch_table[OP_COPY_RECORD]    = &&vg_op_copy_record;
        dispatch_table[OP_TO_F64]         = &&vg_op_to_f64;
        dispatch_table[OP_TO_STR]         = &&vg_op_to_str;
        dispatch_table[OP_GET_LOCAL_AXIS] = &&vg_op_get_local_axis;
        dispatch_table[OP_SET_LOCAL_AXIS] = &&vg_op_set_local_axis;
        dispatch_table[OP_ADD_LOCAL_VEC2_CONST] = &&vg_op_add_local_vec2_const;
        dispatch_table[OP_ARRAY_RESIZE]   = &&vg_op_array_resize;
        dispatch_table[OP_NEW_OBJECT]     = &&vg_op_new_object;
        // v2.10.0 File I/O + GoSub
        dispatch_table[OP_OPEN_FILE]      = &&vg_op_open_file;
        dispatch_table[OP_CLOSE_FILE]     = &&vg_op_close_file;
        dispatch_table[OP_PRINT_FILE]     = &&vg_op_print_file;
        dispatch_table[OP_WRITE_FILE]     = &&vg_op_write_file;
        dispatch_table[OP_INPUT_FILE]     = &&vg_op_input_file;
        dispatch_table[OP_LINE_INPUT]     = &&vg_op_line_input;
        dispatch_table[OP_GOSUB]          = &&vg_op_gosub;
        dispatch_table[OP_RETURN_GOSUB]   = &&vg_op_return_gosub;
        // Threading (v2.11.0)
        dispatch_table[OP_LOCK]           = &&vg_op_lock;
        dispatch_table[OP_UNLOCK]         = &&vg_op_unlock;
        dispatch_table[OP_PARALLEL_FOR_BEGIN] = &&vg_op_parallel_for_begin;
        dispatch_table[OP_PARALLEL_FOR_END]   = &&vg_op_parallel_for_end;
        dispatch_table[OP_TASK_RUN_BEGIN]     = &&vg_op_task_run_begin;
        dispatch_table[OP_TASK_RUN_END]       = &&vg_op_task_run_end;
        dispatch_table[OP_TASK_WAIT]          = &&vg_op_task_wait;
        dispatch_table[OP_AWAIT]              = &&vg_op_await;
        // Event system (v3.5.0)
        dispatch_table[OP_RAISE_EVENT]        = &&vg_op_raise_event;
        dispatch_table[OP_ADDRESS_OF]         = &&vg_op_address_of;
        // M5: MemoryBuffer (v5.0)
        dispatch_table[OP_BUF_ALLOC]      = &&vg_op_buf_alloc;
        dispatch_table[OP_BUF_FREE]       = &&vg_op_buf_free;
        dispatch_table[OP_BUF_READ8]      = &&vg_op_buf_read8;
        dispatch_table[OP_BUF_WRITE8]     = &&vg_op_buf_write8;
        dispatch_table[OP_BUF_READ16]     = &&vg_op_buf_read16;
        dispatch_table[OP_BUF_WRITE16]    = &&vg_op_buf_write16;
        dispatch_table[OP_BUF_READ32]     = &&vg_op_buf_read32;
        dispatch_table[OP_BUF_WRITE32]    = &&vg_op_buf_write32;
        dispatch_table[OP_BUF_SIZE]       = &&vg_op_buf_size;
        dispatch_table[OP_BUF_RESIZE]     = &&vg_op_buf_resize;
        // v6.2: Global VGMemoryBuffer fast path (fused OP_GET_GLOBAL + OP_GET_ARRAY)
        dispatch_table[OP_GET_GLOBAL_BUF8] = &&vg_op_get_global_buf8;
        dispatch_table[OP_SET_GLOBAL_BUF8] = &&vg_op_set_global_buf8;
        // M6: Optimization Hints (v6.0)
        dispatch_table[OP_HINT_ACCUMULATOR] = &&vg_op_hint_accum;
        dispatch_table[OP_HINT_LOOP_COUNTER] = &&vg_op_hint_counter;
        dispatch_table[OP_HINT_PURE_CALL]    = &&vg_op_hint_pure;
        dispatch_table[OP_JUMP_TABLE]        = &&vg_op_jump_table;
        dispatch_table[OP_BYREF_LOAD]        = &&vg_op_byref_load;
        dispatch_table[OP_DRAW_RECT]         = &&vg_op_draw_rect;
        dispatch_table[OP_DRAW_LINE]         = &&vg_op_draw_line;
        dispatch_table[OP_DRAW_RECT_F64]     = &&vg_op_draw_rect_f64;
        dispatch_table[OP_DRAW_LINE_F64]     = &&vg_op_draw_line_f64;
        dispatch_table[OP_DRAW_RECT_GRID_IDX]         = &&vg_op_draw_rect_grid_idx;
        dispatch_table[OP_DRAW_LINE_GRID_IDX]         = &&vg_op_draw_line_grid_idx;
        dispatch_table[OP_DRAW_CIRCLE_GRID_IDX]       = &&vg_op_draw_circle_grid_idx;
        dispatch_table[OP_DRAW_TEXTURE_RECT_GRID_IDX] = &&vg_op_draw_texture_rect_grid_idx;
        dispatch_table[OP_DRAW_CIRCLE_F64]            = &&vg_op_draw_circle_f64;
        dispatch_table[OP_DRAW_TEXTURE_RECT_F64]      = &&vg_op_draw_texture_rect_f64;
        dispatch_table[OP_DRAW_RECT_GRID_LOOP]         = &&vg_op_draw_rect_grid_loop;
        dispatch_table[OP_DRAW_LINE_GRID_LOOP]         = &&vg_op_draw_line_grid_loop;
        dispatch_table[OP_DRAW_CIRCLE_GRID_LOOP]       = &&vg_op_draw_circle_grid_loop;
        dispatch_table[OP_DRAW_TEXTURE_RECT_GRID_LOOP] = &&vg_op_draw_texture_rect_grid_loop;
        dispatch_table[OP_DRAW_POLYLINE_GRID_LOOP]     = &&vg_op_draw_polyline_grid_loop;
        dispatch_table[OP_DRAW_RECT_OFFSET_LOOP]       = &&vg_op_draw_rect_offset_loop;
        dispatch_table[OP_VECTOR_UNIFORM_RECT_GRID_LOOP] = &&vg_op_vector_uniform_rect_grid_loop;
        dispatch_table[OP_ADD_LOCAL_F64_STACK]  = &&vg_op_add_local_f64_stack;
        dispatch_table[OP_SUB_LOCAL_F64_STACK]  = &&vg_op_sub_local_f64_stack;
        dispatch_table[OP_ADD_LOCAL_F64_CONST]  = &&vg_op_add_local_f64_const;
        dispatch_table[OP_SUB_LOCAL_F64_CONST]  = &&vg_op_sub_local_f64_const;
        dispatch_table[OP_GET_ARRAY_I64_LOCAL]  = &&vg_op_get_array_i64_local;
        dispatch_table[OP_SET_ARRAY_I64_LOCAL]  = &&vg_op_set_array_i64_local;
        dispatch_table[OP_LESS_I64]             = &&vg_op_less_i64;
        dispatch_table[OP_PACKED_HP_STATE_TICK] = &&vg_op_packed_hp_state_tick;
        dispatch_table[OP_PACKED_NEAREST_I64]   = &&vg_op_packed_nearest_i64;
        dispatch_table[OP_PACKED_RIBBON_EXPAND_LOCAL] = &&vg_op_packed_ribbon_expand_local;
        dispatch_table[OP_PACKED_RIBBON_EXPAND_GLOBAL] = &&vg_op_packed_ribbon_expand_global;
        dispatch_table[OP_CLASS_STATIC_CALL] = &&vg_op_class_static_call;
        dispatch_table[OP_FOREACH_STEP]         = &&vg_op_foreach_step;
        dispatch_table[OP_NEW_PACKED_LITERAL]   = &&vg_op_new_packed_literal;
        dispatch_table[OP_PACKED_APPEND_LITERAL] = &&vg_op_packed_append_literal;
        dispatch_table[OP_GET_INDEX_LOCAL] = &&vg_op_get_index_local;
        dispatch_table[OP_SET_INDEX_LOCAL] = &&vg_op_set_index_local;
        dispatch_table[OP_APPEND_LOCAL] = &&vg_op_append_local;
        dispatch_table[OP_GET_INDEX_GLOBAL] = &&vg_op_get_index_global;
        dispatch_table[OP_SET_INDEX_GLOBAL] = &&vg_op_set_index_global;
        dispatch_table[OP_APPEND_GLOBAL] = &&vg_op_append_global;
        dispatch_table[OP_APPEND_INDEX_LOCAL] = &&vg_op_append_index_local;
        dispatch_table[OP_APPEND_INDEX_GLOBAL] = &&vg_op_append_index_global;
        dispatch_table[OP_APPEND_SUB_INDEX_LOCAL] = &&vg_op_append_sub_index_local;
        dispatch_table[OP_APPEND_SUB_INDEX_GLOBAL] = &&vg_op_append_sub_index_global;
        for (int _i = 0; _i < 256; _i++) {
            dispatch_table_fast[_i] = vg_fastloop_handles((uint8_t)_i) ? &&vg_op_fastloop : dispatch_table[_i];
        }
        dispatch_table_ready.store(true, std::memory_order_release);
      }
    }
    // The lean loop's opcodes enter it through the second table.
    fast_frame_sync();
    const void *const *const vg_dispatch = fastloop_ok ? dispatch_table_fast : dispatch_table;

    // VG_CASE(label, opcode):  on GCC/Clang emits `label: case opcode:`
    //                          on MSVC emits `case opcode:` only.
	// A direct jump first leaves the opcode scope and runs its destructors.
	// Jumping indirectly from the handler bypasses Variant/Array cleanup.
#define VG_CASE(label, opcode)  label: case opcode
#define VG_BREAK goto vg_dispatch_next

#else  // !VG_USE_COMPUTED_GOTO  (MSVC fallback)
#define VG_CASE(label, opcode)  case opcode
#define VG_BREAK  break
#endif // VG_USE_COMPUTED_GOTO

    while (true) {
	vg_dispatch_next:
		if (vm.ip >= effective_code_end) {
			// End of an inline callee's body: back to its caller.
			if (vm.inline_frame_count > inline_base_count) {
				inline_frame_return(false);
				continue;
			}
			goto cleanup;
		}
        last_opcode_offset = vm.ip;
        debug_bc_ip = vm.ip;
        // Markers stripped: remember this opcode's line. Two stores, no call.
        // The fast loop does not pass through here. File and Include mapping
        // wait until raise_error(), which is the only reader that needs them.
        if (!chunk->has_debug_lines) {
            const int nlines = chunk->lines.size();
            if ((unsigned)vm.ip < (unsigned)nlines) {
                const int line = chunk->lines.ptr()[vm.ip];
                if (line > 0) {
                    debug_state.merged_line = line;
                    debug_state.current_line = line;
                }
            }
        }
        if (error_state.has_error) {
            // A Whenever chain limit (or any raise during a store) must honor
            // On Error Resume Next here. Leaving has_error set makes the VM
            // return failure and the AST fallback re-runs the whole procedure.
            // An error propagated out of an inline callee is the OP_CALL
            // recovery (the call's value slot is filled with NIL on resume).
            const bool from_inline_call = inline_call_error_pending;
            inline_call_error_pending = false;
            if (!try_recover_error(Variant(), from_inline_call)) {
                if (vm.inline_frame_count > inline_base_count) {
                    // Unhandled in the callee: propagate to the inline caller,
                    // whose own recovery runs on the next pass.
                    inline_frame_pop(false, true);
                    continue;
                }
                success = false;
                goto cleanup;
            }
        }
        uint8_t op = code[vm.ip++];
        current_opcode = op;
        if (full_profile_enabled) {
            // Attribute the cycles since the previous opcode started to that
            // opcode (exclusive of nested execute_bytecode frames), open this one.
            const uint64_t now = vg_profile_tsc();
            if (full_profile_prev_op >= 0) {
                full_profile_close_prev(now);
            }
            full_profile_prev_op = op;
            full_profile_prev_tsc = now;
            full_profile_nested_mark = vg_opcode_profile_nested_acc();
        }
#if VG_USE_COMPUTED_GOTO
        goto *vg_dispatch[op];  // skip the switch on GCC/Clang
#endif
        switch (op) {
            VG_CASE(vg_op_constant, OP_CONSTANT): {
                if (vm.ip + 1 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                int idx = read_const_index();
                // Push straight from the pool: a POD constant (numbers,
                // Vector*/Color, …) is a raw 24-byte copy; only refcounted
                // constants (strings, arrays) go through the engine copy.
                // read_constant() returned by value, which was an engine
                // copy + a move for every one of the ~560k constant loads
                // of a Backlight City build.
                if (idx >= 0 && idx < chunk->constants.size()) {
                    push_value(chunk->constants[idx]);
                } else {
                    push_value(Variant());
                }
                break;
            }
            VG_CASE(vg_op_constant_long, OP_CONSTANT_LONG): {
                if (vm.ip + 1 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                int idx = read_const_index();
                if (idx >= 0 && idx < chunk->constants.size()) {
                    push_value(chunk->constants[idx]);
                } else {
                    push_value(Variant());
                }
                break;
            }
            VG_CASE(vg_op_pop, OP_POP): {
                if (vm.stack.size() > stack_base) {
                    vm.stack.pop_back();
                }
                break;
            }
            VG_CASE(vg_op_dup, OP_DUP): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(vm.stack[vm.stack.size() - 1]);
                break;
            }
            VG_CASE(vg_op_to_f64, OP_TO_F64): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant &top = vm.stack.back();
                const Variant::Type tt = vgfast::vtype(top);
                if (tt == Variant::INT) {
                    vgfast::set_float(top, (double)vgfast::vint(top));
                } else if (tt != Variant::FLOAT) {
                    top = Variant(vb_to_double(top));
                }
                break;
            }
            VG_CASE(vg_op_to_str, OP_TO_STR): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant &top = vm.stack.back();
                if (vgfast::vtype(top) != Variant::STRING) {
                    top = Variant(vb_display_string(top));
                }
                break;
            }
            VG_CASE(vg_op_get_local_axis, OP_GET_LOCAL_AXIS): {
                // [SLOT] [AXIS] [SKIP_HI] [SKIP_LO]. A Vector2/Vector3 axis is
                // pushed as a Double and the generic GET_LOCAL + GET_MEMBER
                // that follows is skipped. Anything else runs that generic code.
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                uint8_t axis = code[vm.ip++];
                int skip = (code[vm.ip] << 8) | code[vm.ip + 1];
                vm.ip += 2;
                const bool direct = slot < locals.size() &&
                        (!needs_var_sync || isolated_locals || is_fast_slot(slot));
                if (direct && vgfast::g_layout_ok) {
                    const Variant &src = locals[slot];
                    const Variant::Type bt = vgfast::vtype(src);
                    if (bt == Variant::VECTOR2 && axis <= 1) {
                        push_value(Variant((double)vgfast::vvec2(src)[axis]));
                        vm.ip += skip;
                        break;
                    }
                    if (bt == Variant::VECTOR3 && axis <= 2) {
                        push_value(Variant((double)vgfast::vvec3(src)[axis]));
                        vm.ip += skip;
                        break;
                    }
                }
                break;
            }
            VG_CASE(vg_op_set_local_axis, OP_SET_LOCAL_AXIS): {
                // Value is on the stack. On a numeric write into a Vector2/Vector3
                // the generic SET_MEMBER + SET_LOCAL is skipped. Otherwise the
                // value stays, with the local pushed under it, for that code.
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                uint8_t axis = code[vm.ip++];
                int skip = (code[vm.ip] << 8) | code[vm.ip + 1];
                vm.ip += 2;
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                const bool direct = slot < locals.size() &&
                        (!needs_var_sync || isolated_locals || is_fast_slot(slot));
                if (direct && vgfast::g_layout_ok) {
                    Variant &vv = vm.stack.back();
                    const Variant::Type vt = vgfast::vtype(vv);
                    Variant &dst = locals.write[slot];
                    const Variant::Type bt = vgfast::vtype(dst);
                    if ((vt == Variant::INT || vt == Variant::FLOAT) &&
                            ((bt == Variant::VECTOR2 && axis <= 1) ||
                                    (bt == Variant::VECTOR3 && axis <= 2))) {
                        const double d = vgfast::vnum(vv);
                        if (bt == Variant::VECTOR2) {
                            Vector2 v = vgfast::vvec2(dst);
                            v[axis] = (real_t)d;
                            vgfast::raw_init_vector2(&dst, v);
                        } else {
                            Vector3 v = vgfast::vvec3(dst);
                            v[axis] = (real_t)d;
                            vgfast::raw_init_vector3(&dst, v);
                        }
                        vm.stack.pop_back();
                        sync_local_tail(slot);
                        vm.ip += skip;
                        break;
                    }
                }
                Variant value = pop_value();
                push_value(read_local(slot));
                push_value(value);
                break;
            }
            VG_CASE(vg_op_add_local_vec2_const, OP_ADD_LOCAL_VEC2_CONST): {
                // [SLOT] [CONST_LO] [CONST_HI]. Vector2 + Vector2 updates the
                // local in place. Every other pair follows OP_ADD.
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int cidx = read_const_index();
                if (slot >= locals.size() || cidx < 0 || cidx >= chunk->constants.size()) {
                    raise_error("Invalid vector add");
                    if (try_recover_error(Variant())) { VG_BREAK; }
                    success = false;
                    goto cleanup;
                }
                const Variant &c = chunk->constants[cidx];
                const bool direct = !needs_var_sync || isolated_locals || is_fast_slot(slot);
                if (direct && vgfast::g_layout_ok &&
                        vgfast::vtype(locals[slot]) == Variant::VECTOR2 &&
                        vgfast::vtype(c) == Variant::VECTOR2) {
                    Variant &dst = locals.write[slot];
                    vgfast::raw_init_vector2(&dst, vgfast::vvec2(dst) + vgfast::vvec2(c));
                    sync_local_tail(slot);
                    break;
                }
                Variant cur = read_local(slot);
                Variant res;
                bool valid = false;
                Variant::evaluate(Variant::OP_ADD, cur, c, res, valid);
                if (!valid && !vg_evaluate_vb_numeric(Variant::OP_ADD, cur, c, res)) {
                    raise_error("Invalid vector add");
                    if (try_recover_error(Variant())) { VG_BREAK; }
                    success = false;
                    goto cleanup;
                }
                sync_local(slot, res);
                break;
            }
            VG_CASE(vg_op_copy_record, OP_COPY_RECORD): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant &top = vm.stack.back();
                if (top.get_type() == Variant::DICTIONARY) {
                    Dictionary rec = top;
                    if (rec.has(STRUCT_TYPE_KEY_CSTR)) {
                        top = rec.duplicate(true);
                    }
                }
                break;
            }
            VG_CASE(vg_op_array_resize, OP_ARRAY_RESIZE): {
                // Stack: [... array new_size]  →  [... resized_array]
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant new_size_v = pop_value();
                Variant arr_v = pop_value();
                int new_size = (int)(int64_t)new_size_v;
                if (vgfast::vtype(arr_v) == Variant::ARRAY) {
                    Array arr = arr_v;
                    arr.resize(new_size);
                    push_value(arr);
                } else if (vgfast::vtype(arr_v) == Variant::PACKED_INT64_ARRAY) {
                    PackedInt64Array arr = arr_v;
                    arr.resize(new_size);
                    push_value(arr);
                } else if (vgfast::vtype(arr_v) == Variant::PACKED_FLOAT64_ARRAY) {
                    PackedFloat64Array arr = arr_v;
                    arr.resize(new_size);
                    push_value(arr);
                } else if (vgfast::vtype(arr_v) == Variant::PACKED_VECTOR2_ARRAY) {
                    PackedVector2Array arr = arr_v;
                    arr.resize(new_size);
                    push_value(arr);
                } else {
                    // Not an array — create a new one
                    Array arr;
                    arr.resize(new_size);
                    push_value(arr);
                }
                break;
            }
            VG_CASE(vg_op_new_packed_literal, OP_NEW_PACKED_LITERAL): {
                // [OP] [CLASS_NAME_IDX(2)] [COUNT] — PackedXArray(Array(e1, …, en))
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                uint8_t count = code[vm.ip++];
                if (!ensure_stack(count)) { success = false; goto cleanup; }
                MemberNameCacheEntry &_nc = ensure_member_cache_entry(name_idx);
                Variant::Type packed_type = Variant::NIL;
                if (_nc.new_object_kind >= 10) {
                    packed_type = (Variant::Type)(_nc.new_object_kind - 10);
                } else {
                    packed_type = vg_packed_type_from_name(_nc.primary_string);
                    if (packed_type != Variant::NIL) {
                        _nc.new_object_kind = (int8_t)(10 + (int)packed_type);
                    }
                }
                if (packed_type == Variant::NIL) {
                    raise_error("Unknown packed array type: " + _nc.primary_string, 13);
                    if (try_recover_error(Variant())) { VG_BREAK; }
                    success = false;
                    goto cleanup;
                }
                const Variant *elems = &vm.stack[vm.stack.size() - count];
                Variant made;
                switch (packed_type) {
                    case Variant::PACKED_BYTE_ARRAY:
                        made = vg_build_packed_literal<PackedByteArray, uint8_t, Variant::NIL, 0>(elems, count); break;
                    case Variant::PACKED_INT32_ARRAY:
                        made = vg_build_packed_literal<PackedInt32Array, int32_t, Variant::NIL, 0>(elems, count); break;
                    case Variant::PACKED_INT64_ARRAY:
                        made = vg_build_packed_literal<PackedInt64Array, int64_t, Variant::INT, sizeof(int64_t)>(elems, count); break;
                    case Variant::PACKED_FLOAT32_ARRAY:
                        made = vg_build_packed_literal<PackedFloat32Array, float, Variant::NIL, 0>(elems, count); break;
                    case Variant::PACKED_FLOAT64_ARRAY:
                        made = vg_build_packed_literal<PackedFloat64Array, double, Variant::FLOAT, sizeof(double)>(elems, count); break;
                    case Variant::PACKED_STRING_ARRAY:
                        made = vg_build_packed_literal<PackedStringArray, String, Variant::NIL, 0>(elems, count); break;
                    case Variant::PACKED_VECTOR2_ARRAY:
                        made = vg_build_packed_literal<PackedVector2Array, Vector2, Variant::VECTOR2, sizeof(Vector2)>(elems, count); break;
                    case Variant::PACKED_VECTOR3_ARRAY:
                        made = vg_build_packed_literal<PackedVector3Array, Vector3, Variant::VECTOR3, sizeof(Vector3)>(elems, count); break;
                    case Variant::PACKED_VECTOR4_ARRAY:
                        made = vg_build_packed_literal<PackedVector4Array, Vector4, Variant::VECTOR4, sizeof(Vector4)>(elems, count); break;
                    default:
                        made = vg_build_packed_literal<PackedColorArray, Color, Variant::COLOR, sizeof(Color)>(elems, count); break;
                }
                vm.stack.resize(vm.stack.size() - count);
                push_value(std::move(made));
                VG_BREAK;
            }
            VG_CASE(vg_op_packed_append_literal, OP_PACKED_APPEND_LITERAL): {
                // [OP] [RECV_KIND] [RECV_LO] [RECV_HI] [CLASS_IDX(2)] [COUNT] [SKIP_HI] [SKIP_LO] [SLOT]*COUNT
                // Guarded prefix of `recv.append_array(PackedXArray(Array(v1, …, vn)))`:
                // the ordinary code for the statement follows this opcode, and
                // runs untouched whenever any guard below fails (nothing has
                // been consumed at that point).  On the fast path the elements
                // go straight from the local slots into the receiver's storage
                // with the same push_back ptrcall OP_METHOD_CALL's packed fast
                // path uses — no literal, no receiver copy, no stack traffic.
                // Packed arrays are reference-shared, so appending through the
                // variable's own Variant is exactly what the stack-copy path did.
                if (vm.ip + 7 >= code_size) { success = false; goto cleanup; }
                const uint8_t recv_kind = code[vm.ip++];
                const int recv_idx = read_const_index();
                const int class_idx = read_const_index();
                const uint8_t count = code[vm.ip++];
                const uint8_t skip_hi = code[vm.ip++];
                const uint8_t skip_lo = code[vm.ip++];
                const int skip = (skip_hi << 8) | skip_lo;
                const int skip_base = vm.ip;   // byte after the offset (jump base)
                if (vm.ip + count > code_size) { success = false; goto cleanup; }
                const uint8_t *slots = &code[vm.ip];
                vm.ip += count;

                Variant *recv = nullptr;
                if (recv_kind == 0) {
                    if (recv_idx < locals.size() && (!needs_var_sync || isolated_locals || is_fast_slot(recv_idx))) {
                        recv = &locals.write[recv_idx];
                    }
                } else if (class_idx >= 0 && class_idx < chunk->constants.size() &&
                        recv_idx >= 0 && recv_idx < chunk->constants.size()) {
                    MemberNameCacheEntry &_ge = ensure_member_cache_entry(recv_idx);
                    if (_ge.is_special_global == 0) {
                        recv = global_value_ptr(recv_idx, _ge.primary_name);
                    }
                }
                if (!recv) { VG_BREAK; }
                const Variant::Type rt = vgfast::vtype(*recv);
                if (rt < Variant::PACKED_BYTE_ARRAY || rt > Variant::PACKED_VECTOR4_ARRAY) { VG_BREAK; }
                if (class_idx < 0 || class_idx >= chunk->constants.size()) { VG_BREAK; }
                MemberNameCacheEntry &_nc = ensure_member_cache_entry(class_idx);
                Variant::Type packed_type = Variant::NIL;
                if (_nc.new_object_kind >= 10) {
                    packed_type = (Variant::Type)(_nc.new_object_kind - 10);
                } else {
                    packed_type = vg_packed_type_from_name(_nc.primary_string);
                    if (packed_type != Variant::NIL) {
                        _nc.new_object_kind = (int8_t)(10 + (int)packed_type);
                    }
                }
                if (packed_type != rt) { VG_BREAK; }
                const VgPackedFastMethods *pm = vg_packed_fast_methods(rt);
                if (!pm || !pm->push_back) { VG_BREAK; }
                if (pm->element_type != Variant::STRING && !vgfast::g_layout_ok) { VG_BREAK; }
                const bool slots_direct = !needs_var_sync || isolated_locals;
                bool all_exact = true;
                for (int i = 0; i < count; i++) {
                    const uint8_t s = slots[i];
                    if (s >= locals.size() || !(slots_direct || is_fast_slot(s)) ||
                            vgfast::vtype(locals[s]) != pm->element_type) {
                        all_exact = false;
                        break;
                    }
                }
                if (!all_exact) { VG_BREAK; }
                void *base_p = pm->internal_ptr(recv->_native_ptr());
                for (int i = 0; i < count; i++) {
                    Variant &elem = locals.write[slots[i]];
                    const void *arg_p;
                    if (pm->element_type == Variant::STRING) {
                        static const GDExtensionVariantGetInternalPtrFunc str_getter =
                                internal::gdextension_interface_variant_get_ptr_internal_getter(GDEXTENSION_VARIANT_TYPE_STRING);
                        arg_p = str_getter(elem._native_ptr());
                    } else {
                        arg_p = reinterpret_cast<const uint8_t *>(&elem) + vgfast::PAYLOAD_OFFSET;
                    }
                    const GDExtensionConstTypePtr args[1] = { arg_p };
                    GDExtensionBool ok = 0;
                    pm->push_back(base_p, args, &ok, 1);
                }
                vm.ip = skip_base + skip;
                VG_BREAK;
            }
            VG_CASE(vg_op_new_object, OP_NEW_OBJECT): {
                // [OP] [CLASS_NAME_IDX(2)] [ARG_COUNT]
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                uint8_t arg_count = code[vm.ip++];
                MemberNameCacheEntry &_nc = ensure_member_cache_entry(name_idx);
                const String &class_name = _nc.primary_string;

                // Vector2/Vector3/Color with their full-arity numeric forms:
                // read the operands straight off the VM stack.  Same arithmetic
                // as construct_godot_type_by_kind, minus the godot Array build
                // (one heap alloc + an interface call per element) that made a
                // Vector3(x, y, z) cost ~1.1k cycles.
                if (_nc.new_object_kind == 1 && arg_count >= 2 && arg_count <= 4 && ensure_stack(arg_count)) {
                    const Variant *a = &vm.stack[vm.stack.size() - arg_count];
                    bool numeric = true;
                    for (int i = 0; i < arg_count; i++) {
                        const Variant::Type t = vgfast::vtype(a[i]);
                        if (t != Variant::FLOAT && t != Variant::INT) { numeric = false; break; }
                    }
                    if (numeric) {
                        // The operands are INT/FLOAT (inline payloads, nothing
                        // to release), so the result is written straight over
                        // the first operand's slot: no Variant constructor /
                        // destructor engine calls and no to_float conversions.
                        Variant *out = &vm.stack[vm.stack.size() - arg_count];
                        bool built = true;
                        switch ((GodotCtorKind)_nc.godot_ctor_kind) {
                            case GODOT_CTOR_VECTOR2:
                                if (arg_count == 2) {
                                    const Vector2 v2((float)vgfast::vnum(a[0]), (float)vgfast::vnum(a[1]));
                                    vgfast::raw_init_vector2(out, v2);
                                } else built = false;
                                break;
                            case GODOT_CTOR_VECTOR3:
                                if (arg_count == 3) {
                                    const Vector3 v3((float)vgfast::vnum(a[0]), (float)vgfast::vnum(a[1]), (float)vgfast::vnum(a[2]));
                                    vgfast::raw_init_vector3(out, v3);
                                } else built = false;
                                break;
                            case GODOT_CTOR_COLOR:
                                if (arg_count == 4) {
                                    const Color c((float)vgfast::vnum(a[0]), (float)vgfast::vnum(a[1]), (float)vgfast::vnum(a[2]), (float)vgfast::vnum(a[3]));
                                    vgfast::raw_init_color(out, c);
                                } else if (arg_count == 3) {
                                    const Color c((float)vgfast::vnum(a[0]), (float)vgfast::vnum(a[1]), (float)vgfast::vnum(a[2]), 1.0f);
                                    vgfast::raw_init_color(out, c);
                                } else built = false;
                                break;
                            default:
                                built = false;
                                break;
                        }
                        if (built) {
                            vm.stack.resize(vm.stack.size() - arg_count + 1);
                            break;
                        }
                    }
                }

                // Pop args (pushed left-to-right, so collect in reverse)
                Array args_arr;
                args_arr.resize(arg_count);
                for (int i = arg_count - 1; i >= 0; i--) {
                    args_arr[i] = pop_value();
                }

                // Vector3(...)/Color(...)/Basis(...) resolved to the Godot
                // type-constructor branch at the bottom on an earlier run of
                // this site.  Every branch above it is a pure function of the
                // name (packed arrays, structs, class_registry, ClassDB), so
                // skip the ~60 nocasecmp_to probes it took to get there.
                if (_nc.new_object_kind == 1) {
                    push_value(construct_godot_type_by_kind((GodotCtorKind)_nc.godot_ctor_kind, args_arr));
                    break;
                }

                // Dim As Packed*Array. Each evaluation must own its buffer.
                // Resolved once per site into new_object_kind (10 + Variant::Type);
                // a helper that Dims a PackedVector3Array per call paid eight
                // nocasecmp_to probes to get here on every invocation.
                {
                    Variant::Type packed_type = Variant::NIL;
                    if (_nc.new_object_kind >= 10) {
                        packed_type = (Variant::Type)(_nc.new_object_kind - 10);
                    } else if (_nc.new_object_kind == 0) {
                        packed_type = vg_packed_type_from_name(class_name);
                        if (packed_type != Variant::NIL) {
                            _nc.new_object_kind = (int8_t)(10 + (int)packed_type);
                        }
                    }
                    if (packed_type != Variant::NIL) {
                        // Packed*Array(arr): convert an Array / other packed
                        // array (GDScript constructor form).  Nothing → empty.
                        if (arg_count >= 1 && vgfast::vtype(args_arr[0]) != Variant::NIL) {
                            const Variant &src = args_arr[0];
                            switch (packed_type) {
                                case Variant::PACKED_BYTE_ARRAY: push_value((PackedByteArray)src); break;
                                case Variant::PACKED_INT32_ARRAY: push_value((PackedInt32Array)src); break;
                                case Variant::PACKED_INT64_ARRAY: push_value((PackedInt64Array)src); break;
                                case Variant::PACKED_FLOAT32_ARRAY: push_value((PackedFloat32Array)src); break;
                                case Variant::PACKED_FLOAT64_ARRAY: push_value((PackedFloat64Array)src); break;
                                case Variant::PACKED_STRING_ARRAY: push_value((PackedStringArray)src); break;
                                case Variant::PACKED_VECTOR2_ARRAY: push_value((PackedVector2Array)src); break;
                                case Variant::PACKED_VECTOR3_ARRAY: push_value((PackedVector3Array)src); break;
                                case Variant::PACKED_VECTOR4_ARRAY: push_value((PackedVector4Array)src); break;
                                default: push_value((PackedColorArray)src); break;
                            }
                            break;
                        }
                        switch (packed_type) {
                            case Variant::PACKED_BYTE_ARRAY: push_value(PackedByteArray()); break;
                            case Variant::PACKED_INT32_ARRAY: push_value(PackedInt32Array()); break;
                            case Variant::PACKED_INT64_ARRAY: push_value(PackedInt64Array()); break;
                            case Variant::PACKED_FLOAT32_ARRAY: push_value(PackedFloat32Array()); break;
                            case Variant::PACKED_FLOAT64_ARRAY: push_value(PackedFloat64Array()); break;
                            case Variant::PACKED_STRING_ARRAY: push_value(PackedStringArray()); break;
                            case Variant::PACKED_VECTOR2_ARRAY: push_value(PackedVector2Array()); break;
                            case Variant::PACKED_VECTOR3_ARRAY: push_value(PackedVector3Array()); break;
                            case Variant::PACKED_VECTOR4_ARRAY: push_value(PackedVector4Array()); break;
                            default: push_value(PackedColorArray()); break;
                        }
                        break;
                    }
                }
                // MemoryBlock → PackedByteArray
                if (class_name.nocasecmp_to("MemoryBlock") == 0) {
                    int sz = 0;
                    if (arg_count > 0) sz = (int)(int64_t)args_arr[0];
                    PackedByteArray pba;
                    pba.resize(sz);
                    push_value(pba);
                    break;
                }
                // Dictionary (with args — shouldn't normally happen, but be safe)
                if (class_name.nocasecmp_to("Dictionary") == 0) {
                    push_value(Dictionary());
                    break;
                }
                // Struct definitions
                if (script.is_valid() && script->ast_root) {
                    bool found_struct = false;
                    for (int i = 0; i < script->ast_root->structs.size(); i++) {
                        if (script->ast_root->structs[i]->name.nocasecmp_to(class_name) == 0) {
                            StructDefinition* def = script->ast_root->structs[i];
                            if (struct_prototypes.has(def->name)) {
                                push_value(((Dictionary)struct_prototypes[def->name]).duplicate(true));
                            } else {
                                Dictionary d;
                                for (int m = 0; m < def->members.size(); m++) {
                                    d[def->members[m].name] = Variant();
                                }
                                push_value(d);
                            }
                            found_struct = true;
                            break;
                        }
                    }
                    if (found_struct) break;
                }
                // VG class definitions
                if (class_registry.has(class_name)) {
                    Variant result = instantiate_class(class_name, args_arr);
                    push_value(result);
                    break;
                }
                if (class_name.nocasecmp_to("Exception") == 0) {
                    String ex_msg = arg_count > 0 ? String(args_arr[0]) : String("Application error");
                    push_value(vg_make_exception(ex_msg, 5));
                    break;
                }

                // VB6-friendly aliases for system classes (v2.9.0)
                {
                    String resolved;
                    if (class_name.nocasecmp_to("Process") == 0) resolved = "VGProcess";
                    else if (class_name.nocasecmp_to("Database") == 0) resolved = "VGDatabase";
                    else if (class_name.nocasecmp_to("FileSystemWatcher") == 0) resolved = "VGFileWatcher";
                    else if (class_name.nocasecmp_to("CommonDialog") == 0) resolved = "VGCommonDialog";
                    else if (class_name.nocasecmp_to("WinSock") == 0 || class_name.nocasecmp_to("Socket") == 0) resolved = "VGSocket";
                    else if (class_name.nocasecmp_to("SysTray") == 0) resolved = "VGSysTray";
                    else if (class_name.nocasecmp_to("Settings") == 0) resolved = "VGSettings";
                    else if (class_name.nocasecmp_to("FileSystemObject") == 0) resolved = "VGFileSystemObject";
                    else if (class_name.nocasecmp_to("ScriptingDictionary") == 0) resolved = "VGScriptingDict";
                    else if (class_name.nocasecmp_to("WScriptShell") == 0) resolved = "VGWScriptShell";
                    else if (class_name.nocasecmp_to("ComObject") == 0) resolved = "VGComObject";
                    // v2.10.0 aliases
                    else if (class_name.nocasecmp_to("HttpRequest") == 0 || class_name.nocasecmp_to("XMLHTTP") == 0) resolved = "VGHttpRequest";
                    else if (class_name.nocasecmp_to("Collection") == 0) resolved = "VGCollection";
                    else if (class_name.nocasecmp_to("RegExp") == 0) resolved = "VGRegEx";
                    else if (class_name.nocasecmp_to("Timer") == 0 || class_name.nocasecmp_to("VBTimer") == 0) resolved = "VGTimer";
                    // v3.0 aliases
                    else if (class_name.nocasecmp_to("NativeLibrary") == 0) resolved = "VGNativeLibrary";
                    else if (class_name.nocasecmp_to("NativeStruct") == 0) resolved = "VGNativeStruct";
                    else if (class_name.nocasecmp_to("Odbc") == 0) resolved = "VGOdbc";
                    else if (class_name.nocasecmp_to("Crypto") == 0) resolved = "VGCrypto";
                    else if (class_name.nocasecmp_to("Xml") == 0) resolved = "VGXml";
                    else if (class_name.nocasecmp_to("Zip") == 0) resolved = "VGZip";
                    else if (class_name.nocasecmp_to("Task") == 0) resolved = "VGTask";
                    else if (class_name.nocasecmp_to("TaskRunner") == 0) resolved = "VGTaskRunner";
                    // v3.1 aliases
                    else if (class_name.nocasecmp_to("System") == 0) resolved = "VGSystem";
                    else if (class_name.nocasecmp_to("SignalHandler") == 0) resolved = "VGSignalHandler";
                    else if (class_name.nocasecmp_to("FilePermissions") == 0) resolved = "VGFilePermissions";
                    else if (class_name.nocasecmp_to("MemoryBuffer") == 0) resolved = "VGMemoryBuffer";
                    else if (class_name.nocasecmp_to("IPC") == 0) resolved = "VGIPC";
                    else if (class_name.nocasecmp_to("AndroidBridge") == 0) resolved = "VGAndroidBridge";
                    // v3.2 aliases – GPU & ECS
                    else if (class_name.nocasecmp_to("Gpu") == 0 || class_name.nocasecmp_to("VGGpu") == 0) resolved = "VisualGasicGPU";
                    else if (class_name.nocasecmp_to("ECS") == 0 || class_name.nocasecmp_to("VGEcs") == 0) resolved = "VisualGasicECS";
                    // v4.3 aliases – Database controls
                    else if (class_name.nocasecmp_to("Recordset") == 0 || class_name.nocasecmp_to("ADODB.Recordset") == 0) resolved = "VGRecordset";
                    // Also resolve full VG* names for v3.0+ (bypass can_instantiate issue)
                    else if (class_name.begins_with("VG") && ClassDB::class_exists(class_name)) resolved = class_name;

                    if (!resolved.is_empty() && ClassDB::class_exists(resolved)) {
                        Variant inst = ClassDB::instantiate(resolved);
                        if (vgfast::vtype(inst) == Variant::OBJECT) {
                            // v4.4.0: New MemoryBuffer(size) via the generic OP_NEW_OBJECT
                            // path (e.g. assigning to a module-level/global var) never used
                            // to allocate the backing storage — only the local-slot fast
                            // path (OP_BUF_ALLOC) did. Allocate here too so global
                            // MemoryBuffer objects actually work.
                            if (resolved == "VGMemoryBuffer" && arg_count > 0) {
                                Object *obj = inst;
                                VGMemoryBuffer *mb = Object::cast_to<VGMemoryBuffer>(obj);
                                if (mb) mb->allocate((int64_t)to_int(args_arr[0]));
                            }
                            push_value(inst);
                            break;
                        }
                    }
                }

                // Godot ClassDB
                if (ClassDB::class_exists(class_name)) {
                    // Guard: singletons like ProjectSettings crash if you
                    // call ClassDB::instantiate() on them.  Return the
                    // existing singleton instead.
                    if (Engine::get_singleton()->has_singleton(class_name)) {
                        Object *s = Engine::get_singleton()->get_singleton(class_name);
                        push_value(s ? Variant(s) : Variant());
                        break;
                    }
                    if (!ClassDB::can_instantiate(class_name)) {
                        push_value(Variant());
                        break;
                    }
                    // instantiate() returns Variant — keep it as Variant so that
                    // RefCounted subclasses (SphereMesh, StandardMaterial3D, …)
                    // retain their reference count instead of being freed when a
                    // temporary Object* goes out of scope.
                    Variant inst = ClassDB::instantiate(class_name);
                    if (vgfast::vtype(inst) == Variant::OBJECT) {
                        push_value(inst);
                        break;
                    }
                }
                // Godot built-in type constructors (Vector2i, Rect2i, Color, etc.)
                {
                    const GodotCtorKind _ck = godot_type_constructor_kind(class_name);
                    if (_ck != GODOT_CTOR_NONE) {
                        _nc.new_object_kind = 1;
                        _nc.godot_ctor_kind = (int8_t)_ck;
                        push_value(construct_godot_type_by_kind(_ck, args_arr));
                        break;
                    }
                }
                // Unknown class — push Nil
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_get_global, OP_GET_GLOBAL): {
                if (vm.ip + 1 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                int idx = read_const_index();
                // Per-constant cached String (no Variant→String conversion per
                // read) and, when the name is a plain variable, a single
                // Dictionary probe: `get` with a non-NIL result is the whole
                // opcode.  Everything else (special identifiers, NIL-valued
                // globals, builtin constants, autoloads, owner props) takes
                // the unchanged path below.
                static const String _vg_empty_global_name;
                const bool _gc_ok = (idx >= 0 && idx < chunk->constants.size());
                const String &name = _gc_ok ? ensure_member_cache_entry(idx).primary_string : _vg_empty_global_name;
                if (static_method_blocks_instance_member(name)) {
                    raise_error("Static method cannot access instance variable '" + name + "'");
                    push_value(Variant());
                    break;
                }
                if (_gc_ok && (*member_name_cache_ptr)[idx].is_special_global == 0) {
                    // Cached value pointer (VgVariables generation-checked); the
                    // probe below runs only on the first read or after an erase.
                    // String and StringName keys are the same Dictionary key and
                    // the StringName hash is precomputed.
                    const Variant *quick = global_value_ptr(idx, (*member_name_cache_ptr)[idx].primary_name);
                    if (quick && vgfast::vtype(*quick) != Variant::NIL) {
                        push_value(*quick);
                        break;
                    }
                }
                
                // Handle special keywords first
                // "Me" - returns owner (self reference), or the current class
                // instance's object ID when executing inside a Class method
                // (see visual_gasic_instance_evaluate.inc for the tree-walk
                // equivalent — class methods currently only run via the tree-
                // walk interpreter, but keep this in sync in case that changes).
                // ── Perf gate (Part E) ── the special-identifier cascade below
                // (Me/Super/Input/Godot/App/Screen/Err/Printer) issued up to 8
                // nocasecmp_to GDExtension ptrcalls on EVERY global read, which
                // dominated hot loops that read module-level variables (10.76% of
                // C64-emulator runtime, per perf). Every one of these identifiers
                // is rare; the common case is an ordinary user/global variable.
                // Probe one lowercased-name HashSet and enter the cascade only
                // when the name really is special — same pattern/justification as
                // the OP_CALL special-call gate (commit f2a6213b). The dynamic
                // owner form-name self-reference (name == owner node's Name) can't
                // live in a static set, so it moved to the not-a-variable fallback
                // path below.
                static const HashSet<String> _vg_global_special_names = []() {
                    HashSet<String> s;
                    const char *nm[] = { "me", "super", "input", "godot", "app", "screen", "err", "printer" };
                    for (const char *n : nm) s.insert(String(n));
                    return s;
                }();
                // Part F: memoize the special-name test per constant index so the
                // to_lower ptrcall runs once per distinct global name, not per read.
                bool _name_is_special;
                if (idx >= 0 && idx < chunk->constants.size()) {
                    // Lazy first-touch allocation of the memo cache (see decl).
                    if ((*member_name_cache_ptr).size() != chunk->constants.size()) {
                        (*member_name_cache_ptr).resize(chunk->constants.size());
                    }
                    int8_t &_sp = (*member_name_cache_ptr).write[idx].is_special_global;
                    if (_sp < 0) {
                        _sp = _vg_global_special_names.has(name.to_lower()) ? 1 : 0;
                    }
                    _name_is_special = (_sp == 1);
                } else {
                    _name_is_special = _vg_global_special_names.has(name.to_lower());
                }
                if (_name_is_special) {
                if (name.nocasecmp_to("Me") == 0) {
                    if (current_sub && current_sub->is_static_method) {
                        raise_error("Static method cannot use Me");
                        push_value(Variant());
                        break;
                    }
                    if (current_object_id != -1) {
                        push_value(Variant((int64_t)current_object_id));
                        break;
                    }
                    push_value(owner ? Variant(owner) : Variant());
                    break;
                }
                // "Super" - returns owner (parent-class method dispatch is handled at call site)
                if (name.nocasecmp_to("Super") == 0) {
                    push_value(owner ? Variant(owner) : Variant());
                    break;
                }
                // "Input" singleton — declared Dim input / Dim Input wins
                if (name.nocasecmp_to("Input") == 0) {
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
                    push_value(Variant(Input::get_singleton()));
                    break;
                }
                // "Godot" (Engine) singleton
                if (name.nocasecmp_to("Godot") == 0) {
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
                    push_value(Variant(Engine::get_singleton()));
                    break;
                }

                // VB6 virtual objects: App, Screen, Err (v2.10.0)
                if (name.nocasecmp_to("App") == 0) {
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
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
                    push_value(app);
                    break;
                }
                if (name.nocasecmp_to("Screen") == 0) {
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
                    Dictionary screen;
                    Vector2i screen_size = DisplayServer::get_singleton()->screen_get_size();
                    screen["Width"] = screen_size.x;
                    screen["Height"] = screen_size.y;
                    screen["TwipsPerPixelX"] = 1;
                    screen["TwipsPerPixelY"] = 1;
                    screen["MousePointer"] = 0;
                    push_value(screen);
                    break;
                }
                if (name.nocasecmp_to("Err") == 0) {
                    // Declared error/Error/Err wins over the VB Err object,
                    // except Err/err keeps the builtin when only `error` exists.
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
                    // Return the Err dictionary from variables, or create default
                    if (variables.has("Err")) {
                        push_value(variables["Err"]);
                    } else {
                        Dictionary err;
                        err["Number"] = 0;
                        err["Description"] = String("");
                        err["Source"] = String("");
                        variables["Err"] = err;
                        push_value(err);
                    }
                    break;
                }
                // VB6 Printer global object (v3.5.0) — persistent dictionary
                if (name.nocasecmp_to("Printer") == 0) {
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
                    if (variables.has("__vg_Printer")) {
                        push_value(variables["__vg_Printer"]);
                    } else {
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
                        push_value(printer);
                    }
                    break;
                }
                }  // end special-identifier gate (Part E)
                
                Variant val = variables.get(name, Variant());
                // The name exists in variables[] (a ByRef / Optional parameter
                // bound to Nothing, or a module Dim never assigned): that NIL
                // is the value. The AST walker returns variables[name] here;
                // the fallbacks below (singletons, root scan, res://Name.tscn
                // probe, owner->get, recursive find_child) are for undeclared
                // identifiers and cost ~1 ms per read.
                if (vgfast::vtype(val) == Variant::NIL && variables.has(name)) {
                    push_value(val);
                    break;
                }
                if (vgfast::vtype(val) == Variant::NIL) {
                    String declared;
                    if (declared_variable_key(name, declared)) {
                        push_value(variables[declared]);
                        break;
                    }
                }
                
                // Fallback to built-in constants (separated so debugger only shows user vars)
                if (vgfast::vtype(val) == Variant::NIL && builtin_constants.has(name)) {
                    val = builtin_constants[name];
                }
                if (vgfast::vtype(val) == Variant::NIL) {
                    Variant native_const;
                    String native_cls = "Node";
                    if (owner) {
                        native_cls = owner->get_class();
                    } else if (script.is_valid()) {
                        native_cls = String(script->_get_instance_base_type());
                    }
                    if (vg_try_classdb_integer_constant(native_cls, name, native_const)) {
                        val = native_const;
                    }
                }

                // Fallback to project-wide "Global Const"/"Global Dim" registry (v4.4.0)
                if (vgfast::vtype(val) == Variant::NIL && get_global_scope().has(name)) {
                    val = get_global_scope()[name];
                }

                // Project autoloads (e.g. GameManager) — /root/<Name> from project.godot
                if (vgfast::vtype(val) == Variant::NIL) {
                    Node *al = VGAutoloads::get_node(name);
                    if (al) {
                        push_value(Variant(al));
                        break;
                    }
                }
                
                // Owner form-name self-reference (e.g. "Form1" → the owning
                // form/node itself). Moved here from before the variable lookup
                // (Part E) so ordinary global reads no longer pay its
                // nocasecmp_to + get_name() on every access; it runs only when
                // the name isn't a plain variable.
                if (vgfast::vtype(val) == Variant::NIL && owner) {
                    Node *owner_node = Object::cast_to<Node>(owner);
                    if (owner_node && name.nocasecmp_to(owner_node->get_name()) == 0) {
                        push_value(Variant(owner));
                        break;
                    }
                }
                
                // If not found in variables, try Godot engine singletons
                if (vgfast::vtype(val) == Variant::NIL) {
                    if (Engine::get_singleton()->has_singleton(name)) {
                        Object *singleton = Engine::get_singleton()->get_singleton(name);
                        if (singleton) {
                            push_value(Variant(singleton));
                            break;
                        }
                    }
                }
                
                // Cross-form reference: search scene tree root for another
                // loaded form Window with the matching name (e.g. "Form1"
                // accessed from MyCalculator context).  VB6 allows referencing
                // any loaded form by its Name.
                if (vgfast::vtype(val) == Variant::NIL && owner) {
                    SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
                    if (tree) {
                        Window *root = tree->get_root();
                        if (root) {
                            // First check already-loaded forms
                            for (int i = 0; i < root->get_child_count(); i++) {
                                Node *child = root->get_child(i);
                                if (child && name.nocasecmp_to(child->get_name()) == 0) {
                                    val = Variant(child);
                                    break;
                                }
                            }
                            // VB6 auto-load: if not found, try to load the .tscn
                            // from the project (res://<Name>.tscn).  In VB6,
                            // referencing a form by name implicitly loads it.
                            if (vgfast::vtype(val) == Variant::NIL) {
                                String tscn_path = "res://" + name + ".tscn";
                                if (ResourceLoader::get_singleton()->exists(tscn_path)) {
                                    Ref<PackedScene> scene = ResourceLoader::get_singleton()->load(tscn_path);
                                    if (scene.is_valid()) {
                                        Node *instance = scene->instantiate();
                                        if (instance) {
                                            root->add_child(instance);
                                            val = Variant(instance);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // If not found in variables, try owner node properties (PascalCase → snake_case)
                // e.g. "Position" → owner->get("position") for Area2D/CharacterBody2D
                if (vgfast::vtype(val) == Variant::NIL && owner) {
                    Variant prop = owner->get(name);
                    if (vgfast::vtype(prop) != Variant::NIL) {
                        val = prop;
                    } else {
                        String snake = name.to_snake_case();
                        if (snake != name) {
                            prop = owner->get(snake);
                            if (vgfast::vtype(prop) != Variant::NIL) {
                                val = prop;
                            }
                        }
                    }
                    if (vgfast::vtype(val) == Variant::NIL) {
                        Variant vb6_owner_prop;
                        if (VisualGasicInstance::try_read_vb6_property(owner, name, vb6_owner_prop)) {
                            val = vb6_owner_prop;
                        }
                    }
                }

                // If not found in variables, search for child control by name (VB6 style)
                if (vgfast::vtype(val) == Variant::NIL && owner) {
                    Node* owner_node = Object::cast_to<Node>(owner);
                    if (owner_node) {
                        Node *found = owner_node->find_child(name, true, false);
                        // Fallback: search parent (VGASIC helper node pattern)
                        if (!found && owner_node->get_parent()) {
                            found = owner_node->get_parent()->find_child(name, true, false);
                        }
                        if (found) {
                            val = found;
                        }
                    }
                }

                // Builtin namespace sentinels — names like SoundGen, Clipboard,
                // Debug, RegExp are not variables but dispatch targets handled by
                // call_builtin_for_base_variable.  Push a sentinel dict so that
                // OP_METHOD_CALL's call_builtin_for_base_variant can recognise them.
                if (vgfast::vtype(val) == Variant::NIL) {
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
                            val = ns_dict;
                            break;
                        }
                    }
                }

                if (vgfast::vtype(val) == Variant::NIL) {
                    val = vg_classdb_type_sentinel(name);
                }

                push_value(val);
                break;
            }
            VG_CASE(vg_op_set_global, OP_SET_GLOBAL): {
                if (vm.ip + 1 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                int idx = read_const_index();
                String name;
                // Interned key for the Dictionary traffic below (String and
                // StringName keys are interchangeable; the StringName hash is
                // precomputed, the String hash is recomputed on every probe).
                StringName key_name;
                if (idx >= 0 && idx < chunk->constants.size()) {
                    const MemberNameCacheEntry &_sg = ensure_member_cache_entry(idx);
                    name = _sg.primary_string;   // ref-copy, no Variant→String
                    key_name = _sg.primary_name;
                } else {
                    name = String(read_constant(idx));
                    key_name = name;
                }
                if (!ensure_stack(1)) {
                    success = false;
                    goto cleanup;
                }
                Variant value = pop_value();
                if (static_method_blocks_instance_member(name)) {
                    raise_error("Static method cannot access instance variable '" + name + "'");
                    break;
                }
                // One cached value pointer serves the rollback snapshot, the
                // evidence recorder and the type-preserving store below (no
                // Dictionary probe after the first write at this site).
                const bool _sg_cached = (idx >= 0 && idx < chunk->constants.size());
                Variant *existing_ptr = nullptr;
                if (_sg_cached) {
                    existing_ptr = global_value_ptr(idx, key_name);
                } else if (variables.has(key_name)) {
                    existing_ptr = &variables[key_name];
                }
                const bool had_existing = existing_ptr != nullptr;
                if (had_existing) {
                    snapshot_global_before_write(idx, name, true, *existing_ptr);
                }
                const bool evidence_on = vg_evidence_recording();
                Variant evidence_old;
                if (evidence_on) {
                    evidence_from_bytecode = true;
                    if (had_existing) {
                        evidence_old = *existing_ptr;
                    }
                }
                
                // Check for data breakpoint (watchpoint)
                if (VisualGasicLanguage::check_watchpoint(name, value)) {
                    // Watchpoint hit - variable value changed
                    int wp_line = debug_state.current_line > 0 ? debug_state.current_line : 0;
                    // Part O: debug_file is no longer computed unconditionally per
                    // call (the debug-frame push is gated on is_active); a watchpoint
                    // only fires when one is registered, so resolve the path here from
                    // the same memoized cache (falling back to a fresh get_path()).
                    String wp_file;
                    if (_debug_script_path_owner == script.ptr()) {
                        wp_file = _debug_script_path;
                    } else if (script.is_valid()) {
                        wp_file = script->get_path();
                    }
                    VisualGasicLanguage::set_current_break_location(wp_file, wp_line);
                    EngineDebugger* debugger = EngineDebugger::get_singleton();
                    debugger->send_message("visualgasic:watchpoint_hit", 
                        Array::make(name, variables.get(name, Variant()), value, wp_file, wp_line));
                    VisualGasicLanguage::vg_debug_wait();
                    // The paused debugger may have edited `variables`; re-resolve.
                    if (had_existing) {
                        existing_ptr = _sg_cached ? global_value_ptr(idx, key_name)
                                : (variables.has(key_name) ? &variables[key_name] : nullptr);
                        if (!existing_ptr) {
                            variables[key_name] = Variant();
                            existing_ptr = &variables[key_name];
                        }
                    }
                }
                
                // Type-preservation matching assign_variable() behavior,
                // written straight into the Dictionary's value slot.
                if (had_existing) {
                    Variant &target = *existing_ptr;
                    const Variant::Type target_type = vgfast::vtype(target);
                    const Variant::Type value_type = vgfast::vtype(value);
                    if (target_type == Variant::INT) {
                        vgfast::set_int(target, to_int(value));
                    } else if (target_type == Variant::FLOAT) {
                        vgfast::set_float(target, to_double(value));
                    } else if (target_type == Variant::STRING) {
                        if (value_type == Variant::STRING) {
                            target = std::move(value);
                        } else {
                            target = (String)value;
                        }
                    } else if (target_type == Variant::BOOL) {
                        // Engine booleanize semantics (exact-zero test for floats).
                        const bool b = (value_type == Variant::BOOL) ? vgfast::vbool(value)
                                : (value_type == Variant::INT) ? (vgfast::vint(value) != 0)
                                : (bool)value;
                        vgfast::set_bool(target, b);
                    } else {
                        target = std::move(value);
                    }
                } else {
                    // Check if it's an owner node property (PascalCase → snake_case)
                    // e.g. "Position = val" → owner->set("position", val) for Area2D
                    bool wrote_to_owner = false;
                    if (owner) {
                        Variant current = owner->get(name);
                        if (vgfast::vtype(current) != Variant::NIL) {
                            owner->set(name, value);
                            wrote_to_owner = true;
                        } else {
                            String snake = name.to_snake_case();
                            if (snake != name) {
                                current = owner->get(snake);
                                if (vgfast::vtype(current) != Variant::NIL) {
                                    owner->set(snake, value);
                                    wrote_to_owner = true;
                                }
                            }
                        }
                    }
                    if (!wrote_to_owner) {
                        variables[name] = value;
                    }
                }
                
                if (evidence_on && variables.has(key_name)) {
                    vg_evidence_note_module_write(script.ptr(), current_sub, debug_state.current_line, "bytecode", name, evidence_old, variables[key_name]);
                }

                // Trigger Whenever system (must match assign_variable behavior).
                // Same early-out as check_whenever_conditions, hoisted so the
                // no-Whenever case skips the extra Dictionary read.
                if (!whenever_init_suppress && !whenever_sections.is_empty()) {
                    check_whenever_conditions(name, had_existing ? *existing_ptr : variables[key_name]);
                }
                check_expression_conditions();
                
                break;
            }
            VG_CASE(vg_op_byref_load, OP_BYREF_LOAD): {
                // Push the post-call value of a ByRef parameter captured by the
                // most recent call_internal() (stored in _last_byref_captures).
                // The compiler follows this with an OP_SET_LOCAL / OP_SET_GLOBAL
                // to write the value back into the caller's variable — giving
                // ByRef write-back the same semantics as a normal assignment.
                if (vm.ip + 4 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                int idx = read_const_index();
                Variant pname_var = read_constant(idx);
                String pname = pname_var;
                uint8_t is_global = code[vm.ip++];
                int dest_lo = code[vm.ip++];
                int dest_hi = code[vm.ip++];
                int dest_idx = dest_lo | (dest_hi << 8);

                Variant result;
                bool found = false;
                for (int ci = 0; ci < _last_byref_captures.size(); ci++) {
                    if (_last_byref_captures[ci].first == pname) {
                        result = _last_byref_captures[ci].second;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    // No write-back was actually captured for this parameter —
                    // most commonly because the call the compiler resolved
                    // target_func against for write-back purposes wasn't what
                    // actually executed at runtime (e.g. a builtin of the same
                    // name always wins over a same-named user Sub/Function).
                    // Re-push the destination's CURRENT value so the following
                    // OP_SET_LOCAL/OP_SET_GLOBAL is a true no-op instead of
                    // overwriting the variable with Nil.
					if (is_global == 2) {
						if (!ensure_stack(2)) { success = false; goto cleanup; }
						bool valid = false;
						result = vm.stack[vm.stack.size() - 2].get(vm.stack.back(), &valid);
						if (!valid) {
							raise_error("Invalid indexed ByRef destination", 9);
							if (try_recover_error(Variant())) break;
							success = false;
							goto cleanup;
						}
					} else if (is_global) {
                        Variant dest_name_var = read_constant(dest_idx);
                        String dest_name = dest_name_var;
                        result = variables.has(dest_name) ? variables[dest_name] : Variant();
                    } else {
                        result = read_local(dest_idx);
                    }
                }
                push_value(result);
                break;
            }
            VG_CASE(vg_op_get_local, OP_GET_LOCAL): {
                if (vm.ip >= code_size) {
                    success = false;
                    goto cleanup;
                }
                uint8_t slot = code[vm.ip++];
                // Part AD: single-copy fast path.  For a slot that read_local()
                // would resolve purely from locals[] (no Whenever var-sync, or an
                // isolated worker, or a fast-call param/return slot) AND holds a
                // non-NIL value, push it straight onto the stack.  This copies the
                // value once (into the stack) instead of twice — read_local()
                // returns by value (copy A) and the trailing push_value(val)
                // copies again (copy B).  NIL values fall through to the full
                // control-name / form-lookup resolution below, unchanged.
                if (slot < locals.size() && (!needs_var_sync || isolated_locals || is_fast_slot(slot))) {
                    const Variant &lv = locals[slot];
                    if (vgfast::vtype(lv) != Variant::NIL) {
                        push_value(lv);
                        break;
                    }
                }
                Variant val = read_local(slot);
                
                // A declared parameter or Dim holding NIL is Nothing. The
                // control-name / form lookup below is for undeclared
                // identifiers only (AST parity: variables[name] wins when the
                // name exists). An omitted `Optional normal As Variant` read
                // on every call otherwise pays two recursive find_child()
                // walks plus a ResourceLoader::exists() probe.
                const bool declared_slot = slot < chunk->local_declared.size() &&
                        chunk->local_declared[slot] != 0;

                // If local is NIL, check if it's actually a control name (VB6 style)
                // or a form name reference (Form1.BackColor from within Form1)
                if (vgfast::vtype(val) == Variant::NIL && owner && !declared_slot) {
                    String local_name;
                    if (slot < chunk->local_names.size()) {
                        local_name = chunk->local_names[slot];
                    }
                    if (!local_name.is_empty()) {
                        Node* owner_node = Object::cast_to<Node>(owner);
                        if (owner_node) {
                            // Form name self-reference (e.g. "Form1" inside Form1's code)
                            if (local_name.nocasecmp_to(owner_node->get_name()) == 0) {
                                val = Variant(owner);
                            } else {
                                // Child control lookup (e.g. btnPlay, txtName)
                                Node *found = owner_node->find_child(local_name, true, false);
                                // Fallback: search parent (VGASIC helper node pattern)
                                if (!found && owner_node->get_parent()) {
                                    found = owner_node->get_parent()->find_child(local_name, true, false);
                                }
                                if (found) {
                                    val = found;
                                }
                            }
                        }
                        // Cross-form reference: search scene tree for another form
                        if (vgfast::vtype(val) == Variant::NIL) {
                            SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
                            if (tree) {
                                Window *root = tree->get_root();
                                if (root) {
                                    for (int i = 0; i < root->get_child_count(); i++) {
                                        Node *child = root->get_child(i);
                                        if (child && local_name.nocasecmp_to(child->get_name()) == 0) {
                                            val = Variant(child);
                                            break;
                                        }
                                    }
                                    // VB6 auto-load: try to load .tscn from project
                                    if (vgfast::vtype(val) == Variant::NIL) {
                                        String tscn_path = "res://" + local_name + ".tscn";
                                        if (ResourceLoader::get_singleton()->exists(tscn_path)) {
                                            Ref<PackedScene> scene = ResourceLoader::get_singleton()->load(tscn_path);
                                            if (scene.is_valid()) {
                                                Node *instance = scene->instantiate();
                                                if (instance) {
                                                    root->add_child(instance);
                                                    val = Variant(instance);
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        if (vgfast::vtype(val) == Variant::NIL) {
                            Variant vb6_owner_prop;
                            if (VisualGasicInstance::try_read_vb6_property(owner, local_name, vb6_owner_prop)) {
                                val = vb6_owner_prop;
                            }
                        }
                    }
                }
                
                push_value(val);
                break;
            }
            VG_CASE(vg_op_set_local, OP_SET_LOCAL): {
                if (vm.ip >= code_size) {
                    success = false;
                    goto cleanup;
                }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1)) {
                    success = false;
                    goto cleanup;
                }
                sync_local_owned(slot, pop_value());
                break;
            }
            VG_CASE(vg_op_push_scope, OP_PUSH_SCOPE): {
                if (vm.ip >= code_size) {
                    success = false;
                    goto cleanup;
                }
                uint8_t count = code[vm.ip++];
                VMState::BlockScopeFrame frame;
                frame.base_slot = locals.size();
                frame.slot_count = count;
                locals.resize(frame.base_slot + count);
                for (int i = 0; i < count; i++) {
                    locals.write[frame.base_slot + i] = Variant();
                }
                vm.block_scope_frames.push_back(frame);
                break;
            }
            VG_CASE(vg_op_pop_scope, OP_POP_SCOPE): {
                if (vm.block_scope_frames.empty()) {
                    success = false;
                    goto cleanup;
                }
                VMState::BlockScopeFrame frame = vm.block_scope_frames.back();
                vm.block_scope_frames.pop_back();
                if (frame.base_slot >= 0 && frame.base_slot <= locals.size()) {
                    locals.resize(frame.base_slot);
                }
                break;
            }
            VG_CASE(vg_op_get_block_local, OP_GET_BLOCK_LOCAL): {
                if (vm.ip + 1 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                uint8_t frame_from_top = code[vm.ip++];
                uint8_t offset = code[vm.ip++];
                int frame_idx = (int)vm.block_scope_frames.size() - 1 - (int)frame_from_top;
                if (frame_idx < 0 || frame_idx >= (int)vm.block_scope_frames.size()) {
                    push_value(Variant());
                    break;
                }
                const VMState::BlockScopeFrame &frame = vm.block_scope_frames[frame_idx];
                int slot = frame.base_slot + offset;
                if (slot >= 0 && slot < locals.size()) {
                    push_value(locals[slot]);
                } else {
                    push_value(Variant());
                }
                break;
            }
            VG_CASE(vg_op_set_block_local, OP_SET_BLOCK_LOCAL): {
                if (vm.ip + 1 >= code_size) {
                    success = false;
                    goto cleanup;
                }
                uint8_t frame_from_top = code[vm.ip++];
                uint8_t offset = code[vm.ip++];
                if (!ensure_stack(1)) {
                    success = false;
                    goto cleanup;
                }
                Variant value = pop_value();
                int frame_idx = (int)vm.block_scope_frames.size() - 1 - (int)frame_from_top;
                if (frame_idx < 0 || frame_idx >= (int)vm.block_scope_frames.size()) {
                    break;
                }
                VMState::BlockScopeFrame &frame = vm.block_scope_frames[frame_idx];
                int slot = frame.base_slot + offset;
                if (slot >= 0) {
                    while (locals.size() <= slot) locals.push_back(Variant());
                    locals.write[slot] = value;
                }
                break;
            }
            VG_CASE(vg_op_add, OP_ADD):
                if (!apply_variant_op(Variant::OP_ADD)) {
                    success = false;
                    goto cleanup;
                }
                break;
            VG_CASE(vg_op_subtract, OP_SUBTRACT):
                if (!apply_variant_op(Variant::OP_SUBTRACT)) {
                    success = false;
                    goto cleanup;
                }
                break;
            VG_CASE(vg_op_multiply, OP_MULTIPLY):
                if (!apply_variant_op(Variant::OP_MULTIPLY)) {
                    success = false;
                    goto cleanup;
                }
                break;
            VG_CASE(vg_op_divide, OP_DIVIDE): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                // Vector2 / Vector3 / Color divided by a tuple or scalar is
                // Godot's component-wise division (shared with the AST tier
                // through vg_divide_non_scalar); `/` on VB scalars is the
                // Double division below.
                {
                    const Variant &bv = vm.stack.back();
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    if (!vg_is_vb_scalar(vgfast::vtype(av)) || !vg_is_vb_scalar(vgfast::vtype(bv))) {
                        Variant result;
                        if (vg_divide_non_scalar(av, bv, result)) {
                            vm.stack.pop_back();
                            vm.stack.pop_back();
                            push_value(std::move(result));
                            break;
                        }
                    }
                }
                Variant b = pop_value();
                Variant a = pop_value();
                // Check for division by zero
                double divisor = (double)b;
                if (divisor == 0.0) {
                    raise_error("Division by zero", 11);
                    if (try_recover_error(Variant(0.0))) break;
                    success = false;
                    goto cleanup;
                }
                push_value(Variant((double)a / divisor));
                break;
            }
            VG_CASE(vg_op_mod, OP_MOD): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                Variant b = pop_value();
                Variant a = pop_value();
                // GDScript-style string format: "fmt" % value
                if (vgfast::vtype(a) == Variant::STRING) {
                    String fmt = a;
                    // Godot's String::operator% expects Array for multiple placeholders
                    // or single Variant. Wrap non-Array values in Array for consistency.
                    if (vgfast::vtype(b) == Variant::ARRAY) {
                        push_value(Variant(fmt % b));
                    } else {
                        Array arr;
                        arr.push_back(b);
                        push_value(Variant(fmt % arr));
                    }
                    break;
                }
                int64_t ival_b = to_int(b);
                if (ival_b == 0) {
                    raise_error("Division by zero", 11);
                    if (try_recover_error(Variant((int64_t)0))) break;
                    success = false;
                    goto cleanup;
                }
                push_value(Variant(to_int(a) % ival_b));
                break;
            }
            VG_CASE(vg_op_int_divide, OP_INT_DIVIDE): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                Variant b = pop_value();
                Variant a = pop_value();
                int64_t ival_a = to_int(a);
                int64_t ival_b = to_int(b);
                if (ival_b == 0) {
                    raise_error("Division by zero", 11);
                    if (try_recover_error(Variant((int64_t)0))) break;
                    success = false;
                    goto cleanup;
                } else {
                    push_value(Variant(ival_a / ival_b));
                }
                break;
            }
            VG_CASE(vg_op_power, OP_POWER): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                Variant b = pop_value();
                Variant a = pop_value();
                double val = UtilityFunctions::pow((double)a, (double)b);
                push_value(Variant(val));
                break;
            }
            VG_CASE(vg_op_like, OP_LIKE): {
                // VB-style Like pattern matching
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                String pattern = String(pop_value());
                String value = String(pop_value());
                // Use full VB6 Like pattern matching
                bool matches = vb_like_match(value, pattern);
                push_value(Variant(matches));
                break;
            }
            VG_CASE(vg_op_shl, OP_SHL): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant b = pop_value();
                Variant a = pop_value();
                push_value(Variant((int64_t)a << (int64_t)b));
                break;
            }
            VG_CASE(vg_op_shr, OP_SHR): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant b = pop_value();
                Variant a = pop_value();
                push_value(Variant((int64_t)a >> (int64_t)b));
                break;
            }
            VG_CASE(vg_op_negate, OP_NEGATE): {
                // OP_NEGATE is a unary operation - only pop and push 1 value
                if (!ensure_stack(1)) {
                    success = false;
                    goto cleanup;
                }
                Variant value = pop_value();
                // Keep Integer as Integer. Godot Variant::OP_NEGATE can widen
                // INT to FLOAT; VB Dim As Integer expects Integer results.
                if (vgfast::vtype(value) == Variant::INT) {
                    push_value(Variant(-(int64_t)value));
                    break;
                }
                Variant result;
                bool valid = false;
                Variant::evaluate(Variant::OP_NEGATE, value, Variant(), result, valid);
                if (!valid) {
                    UtilityFunctions::printerr("VisualGasic: invalid negate operation on type ", (int)value.get_type(),
                        " in ", func ? func->name : String("?"), " line ", debug_state.current_line);
                    success = false;
                    goto cleanup;
                }
                push_value(result);
                break;
            }
            VG_CASE(vg_op_concat, OP_CONCAT): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                Variant b = pop_value();
                Variant a = pop_value();
                // Fast path: avoid conversion if already strings
                if (vgfast::vtype(a) == Variant::STRING && vgfast::vtype(b) == Variant::STRING) {
                    push_value(Variant(String(a) + String(b)));
                } else {
                    push_value(Variant(vb_display_string(a) + vb_display_string(b)));
                }
                break;
            }
            VG_CASE(vg_op_string_repeat, OP_STRING_REPEAT): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                String literal = String(pop_value());
                int64_t count = to_int(pop_value());
                push_value(vg_repeat_literal(literal, count));
                break;
            }
            VG_CASE(vg_op_string_repeat_outer, OP_STRING_REPEAT_OUTER): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int lit_idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant outer_variant = pop_value();
                Variant inner_variant = pop_value();
                int64_t outer_count = to_int(outer_variant);
                int64_t inner_count = to_int(inner_variant);
                if (outer_count <= 0) {
                    break;
                }
                if (inner_count < 0) {
                    inner_count = 0;
                }
                String literal = read_constant(lit_idx);
                String result;
                if (inner_count <= 0) {
                    result = String();
                } else {
                    result = vg_repeat_literal(literal, inner_count);
                }
                sync_local(slot, result);
                break;
            }
            VG_CASE(vg_op_interop_set_name_len, OP_INTEROP_SET_NAME_LEN): {
                if (vm.ip + 0 >= code_size) { success = false; goto cleanup; }
                uint8_t sum_slot = code[vm.ip++];
                if (!ensure_stack(3)) { success = false; goto cleanup; }
                String prefix_str = pop_value().stringify();
                int64_t outer_to = to_int(pop_value());
                int64_t inner_to = to_int(pop_value());
                int64_t n_outer = vg_loop_count(outer_to);
                int64_t n_inner = vg_loop_count(inner_to);
                int64_t prefix_len = (int64_t)prefix_str.length();
                int64_t current_sum = to_int(read_local(sum_slot));

                // Compute sum of Len(prefix & CStr(j)) for j = 0..n_inner-1
                // = n_inner * prefix_len + sum_of_digit_lengths(0..n_inner-1)
                // digit_count(j) = floor(log10(max(j,1))) + 1
                // We compute sum of digit lengths in O(log10(n)) using powers of 10
                int64_t digit_len_sum = 0;
                if (n_inner > 0) {
                    // Single-digit numbers: j=0..min(9, n_inner-1), all have 1 digit
                    int64_t single_digit_count = (n_inner < 10) ? n_inner : 10;
                    digit_len_sum = single_digit_count;  // each contributes 1 digit
                    // Multi-digit numbers: groups of 10^d .. 10^(d+1)-1
                    int64_t power = 10;
                    int digits = 2;  // 10..99 have 2 digits, 100..999 have 3, etc.
                    while (power < n_inner) {
                        int64_t next_power = power * 10;
                        int64_t upper = (next_power < n_inner) ? next_power : n_inner;
                        digit_len_sum += (int64_t)digits * (upper - power);
                        power = next_power;
                        digits++;
                    }
                }
                int64_t per_outer = n_inner * prefix_len + digit_len_sum;
                int64_t delta = per_outer * n_outer;
                if (delta != 0) {
                    current_sum += delta;
                }
                push_value(current_sum);
                break;
            }
            VG_CASE(vg_op_add_i64, OP_ADD_I64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                // Direct int64 extraction avoids to_int() type-switch overhead.
                // The compiler only emits OP_ADD_I64 when both operands are INT.
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value((int64_t)(a + b));
                } else {
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_sub_i64, OP_SUB_I64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value((int64_t)(a - b));
                } else {
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_mul_i64, OP_MUL_I64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value((int64_t)(a * b));
                } else {
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_add_f64, OP_ADD_F64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                {
                    // Operands are read in place and the result overwrites the
                    // left slot: no Variant temporaries, so no engine
                    // destructor calls for the two scalars (the F64 ops are
                    // ~285k of a Backlight City build).
                    Variant &av2 = vm.stack[vm.stack.size() - 2];
                    const Variant &bv2 = vm.stack[vm.stack.size() - 1];
                    Variant::Type at2 = vgfast::vtype(av2), bt2 = vgfast::vtype(bv2);
                    bool an2 = (at2 == Variant::INT || at2 == Variant::FLOAT || at2 == Variant::BOOL || at2 == Variant::NIL);
                    bool bn2 = (bt2 == Variant::INT || bt2 == Variant::FLOAT || bt2 == Variant::BOOL || bt2 == Variant::NIL);
                    if (an2 && bn2) {
                        const double r2 = to_double(av2) + to_double(bv2);
                        vm.stack.pop_back();
                        vgfast::set_float(av2, r2);
                    } else {
                        Variant res2; bool ok2 = false;
                        Variant::evaluate(Variant::OP_ADD, av2, bv2, res2, ok2);
                        if (!ok2) { success = false; goto cleanup; }
                        vm.stack.pop_back();
                        vm.stack.pop_back();
                        push_value(std::move(res2));
                    }
                }
                break;
            }
            VG_CASE(vg_op_sub_f64, OP_SUB_F64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                {
                    Variant &av2 = vm.stack[vm.stack.size() - 2];
                    const Variant &bv2 = vm.stack[vm.stack.size() - 1];
                    Variant::Type at2 = vgfast::vtype(av2), bt2 = vgfast::vtype(bv2);
                    bool an2 = (at2 == Variant::INT || at2 == Variant::FLOAT || at2 == Variant::BOOL || at2 == Variant::NIL);
                    bool bn2 = (bt2 == Variant::INT || bt2 == Variant::FLOAT || bt2 == Variant::BOOL || bt2 == Variant::NIL);
                    if (an2 && bn2) {
                        const double r2 = to_double(av2) - to_double(bv2);
                        vm.stack.pop_back();
                        vgfast::set_float(av2, r2);
                    } else {
                        Variant res2; bool ok2 = false;
                        Variant::evaluate(Variant::OP_SUBTRACT, av2, bv2, res2, ok2);
                        if (!ok2) { success = false; goto cleanup; }
                        vm.stack.pop_back();
                        vm.stack.pop_back();
                        push_value(std::move(res2));
                    }
                }
                break;
            }
            VG_CASE(vg_op_mul_f64, OP_MUL_F64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                Variant &av = vm.stack[vm.stack.size() - 2];
                const Variant &bv = vm.stack[vm.stack.size() - 1];
                // Only use fast float path for numeric types; fall back to
                // generic Variant::evaluate for Vector2, Color, etc.
                Variant::Type at = vgfast::vtype(av);
                Variant::Type bt = vgfast::vtype(bv);
                bool a_numeric = (at == Variant::INT || at == Variant::FLOAT || at == Variant::BOOL || at == Variant::NIL);
                bool b_numeric = (bt == Variant::INT || bt == Variant::FLOAT || bt == Variant::BOOL || bt == Variant::NIL);
                if (a_numeric && b_numeric) {
                    const double r = to_double(av) * to_double(bv);
                    vm.stack.pop_back();
                    vgfast::set_float(av, r);
                } else {
                    Variant result;
                    bool valid = false;
                    Variant::evaluate(Variant::OP_MULTIPLY, av, bv, result, valid);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    if (!valid) {
                        // Report and bail
                        static int mul_err_count = 0;
                        static uint64_t mul_err_time = 0;
                        uint64_t now2 = Time::get_singleton()->get_ticks_msec();
                        mul_err_count++;
                        if (now2 - mul_err_time > 1000) {
                            UtilityFunctions::printerr("VisualGasic: MUL_F64 fallback failed Op:8 TypeA:", (int)at, " TypeB:", (int)bt, " line:", debug_state.current_line);
                            mul_err_time = now2;
                            mul_err_count = 0;
                        }
                        success = false;
                        goto cleanup;
                    }
                    push_value(std::move(result));
                }
                break;
            }
            VG_CASE(vg_op_div_f64, OP_DIV_F64): {
                if (!ensure_stack(2)) {
                    success = false;
                    goto cleanup;
                }
                {
                    Variant &av3 = vm.stack[vm.stack.size() - 2];
                    const Variant &bv3 = vm.stack[vm.stack.size() - 1];
                    Variant::Type at3 = vgfast::vtype(av3), bt3 = vgfast::vtype(bv3);
                    bool an3 = (at3 == Variant::INT || at3 == Variant::FLOAT || at3 == Variant::BOOL || at3 == Variant::NIL);
                    bool bn3 = (bt3 == Variant::INT || bt3 == Variant::FLOAT || bt3 == Variant::BOOL || bt3 == Variant::NIL);
                    if (an3 && bn3) {
                        double b3 = to_double(bv3);
                        if (b3 == 0.0) {
                            vm.stack.pop_back();
                            vm.stack.pop_back();
                            raise_error("Division by zero", 11);
                            if (try_recover_error(Variant(0.0))) break;
                            success = false;
                            goto cleanup;
                        }
                        const double r3 = to_double(av3) / b3;
                        vm.stack.pop_back();
                        vgfast::set_float(av3, r3);
                    } else {
                        Variant res3; bool ok3 = false;
                        Variant::evaluate(Variant::OP_DIVIDE, av3, bv3, res3, ok3);
                        vm.stack.pop_back();
                        vm.stack.pop_back();
                        if (!ok3) { success = false; goto cleanup; }
                        push_value(std::move(res3));
                    }
                }
                break;
            }
            VG_CASE(vg_op_add_i64_const, OP_ADD_I64_CONST): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                pop_value(); // discard literal operand on stack
                int64_t a;
                {
                    const Variant &av = vm.stack[vm.stack.size() - 1];
                    a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                }
                int64_t c;
                {
                    const Variant &cv = read_constant(idx);
                    c = (vgfast::vtype(cv) == Variant::INT) ? vgfast::vint(cv) : to_int(cv);
                }
                push_value((int64_t)(a + c));
                break;
            }
            VG_CASE(vg_op_sub_i64_const, OP_SUB_I64_CONST): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                pop_value();
                int64_t a;
                {
                    const Variant &av = vm.stack[vm.stack.size() - 1];
                    a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                }
                int64_t c;
                {
                    const Variant &cv = read_constant(idx);
                    c = (vgfast::vtype(cv) == Variant::INT) ? vgfast::vint(cv) : to_int(cv);
                }
                push_value((int64_t)(a - c));
                break;
            }
            VG_CASE(vg_op_mul_i64_const, OP_MUL_I64_CONST): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                pop_value();
                int64_t a;
                {
                    const Variant &av = vm.stack[vm.stack.size() - 1];
                    a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                }
                int64_t c;
                {
                    const Variant &cv = read_constant(idx);
                    c = (vgfast::vtype(cv) == Variant::INT) ? vgfast::vint(cv) : to_int(cv);
                }
                push_value((int64_t)(a * c));
                break;
            }
            VG_CASE(vg_op_add_local_i64_stack, OP_ADD_LOCAL_I64_STACK): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int64_t delta = to_int(pop_value());
                int64_t base = read_local_i64(slot);
                int64_t result = base + delta;
                sync_local_i64(slot, result);
                break;
            }
            VG_CASE(vg_op_sub_local_i64_stack, OP_SUB_LOCAL_I64_STACK): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int64_t delta = to_int(pop_value());
                int64_t base = read_local_i64(slot);
                sync_local_i64(slot, base - delta);
                break;
            }
            VG_CASE(vg_op_add_local_i64_const, OP_ADD_LOCAL_I64_CONST): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int idx = read_const_index();
                int64_t base = read_local_i64(slot);
                sync_local_i64(slot, base + to_int(read_constant(idx)));
                break;
            }
            VG_CASE(vg_op_sub_local_i64_const, OP_SUB_LOCAL_I64_CONST): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int idx = read_const_index();
                int64_t base = read_local_i64(slot);
                sync_local_i64(slot, base - to_int(read_constant(idx)));
                break;
            }
            VG_CASE(vg_op_inc_local_i64, OP_INC_LOCAL_I64): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int64_t base = read_local_i64(slot);
                sync_local_i64(slot, base + 1);
                break;
            }
            VG_CASE(vg_op_add_local_f64_stack, OP_ADD_LOCAL_F64_STACK): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                double delta = to_double(pop_value());
                sync_local_f64(slot, read_local_f64(slot) + delta);
                break;
            }
            VG_CASE(vg_op_sub_local_f64_stack, OP_SUB_LOCAL_F64_STACK): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                double delta = to_double(pop_value());
                sync_local_f64(slot, read_local_f64(slot) - delta);
                break;
            }
            VG_CASE(vg_op_add_local_f64_const, OP_ADD_LOCAL_F64_CONST): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int idx = read_const_index();
                sync_local_f64(slot, read_local_f64(slot) + to_double(read_constant(idx)));
                break;
            }
            VG_CASE(vg_op_sub_local_f64_const, OP_SUB_LOCAL_F64_CONST): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                int idx = read_const_index();
                sync_local_f64(slot, read_local_f64(slot) - to_double(read_constant(idx)));
                break;
            }
            VG_CASE(vg_op_get_array_i64_local, OP_GET_ARRAY_I64_LOCAL): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1) || slot >= (uint32_t)locals.size()) { success = false; goto cleanup; }
                int64_t idx = to_int(pop_value());
                Variant &arr_v = locals.write[slot];
                if (vgfast::vtype(arr_v) == Variant::PACKED_INT64_ARRAY) {
                    PackedInt64Array *arr = VariantInternal::get_int64_array(&arr_v);
                    if (idx < 0 || idx >= arr->size()) {
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(Variant((int64_t)0))) break;
                        success = false;
                        goto cleanup;
                    }
                    push_value((int64_t)(*arr)[(int)idx]);
                } else if (vgfast::vtype(arr_v) == Variant::ARRAY) {
                    Array *arr = VariantInternal::get_array(&arr_v);
                    if (idx < 0 || idx >= arr->size()) {
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(Variant((int64_t)0))) break;
                        success = false;
                        goto cleanup;
                    }
                    push_value(to_int((*arr)[(int)idx]));
                } else {
                    raise_error("Fast i64 array base is not an array");
                    if (try_recover_error(Variant((int64_t)0))) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_set_array_i64_local, OP_SET_ARRAY_I64_LOCAL): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(2) || slot >= (uint32_t)locals.size()) { success = false; goto cleanup; }
                int64_t value = to_int(pop_value());
                int64_t idx = to_int(pop_value());
                Variant &arr_v = locals.write[slot];
                if (vgfast::vtype(arr_v) == Variant::PACKED_INT64_ARRAY) {
                    PackedInt64Array *arr = VariantInternal::get_int64_array(&arr_v);
                    if (idx < 0 || idx >= arr->size()) {
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(Variant(), false)) break;
                        success = false;
                        goto cleanup;
                    }
                    (*arr)[(int)idx] = value;
                } else if (vgfast::vtype(arr_v) == Variant::ARRAY) {
                    Array *arr = VariantInternal::get_array(&arr_v);
                    if (idx < 0 || idx >= arr->size()) {
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(Variant(), false)) break;
                        success = false;
                        goto cleanup;
                    }
                    (*arr)[(int)idx] = Variant(value);
                } else {
                    raise_error("Fast i64 array assignment base is not an array");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_get_index_local, OP_GET_INDEX_LOCAL): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1) || slot >= (uint32_t)locals.size()) { success = false; goto cleanup; }
                Variant &idxv = vm.stack.back();
                Variant &base = locals.write[slot];
                // A Variant local may hold a Dictionary. Keep the key; do not
                // coerce it to an integer packed-array index.
                if (vgfast::vtype(base) == Variant::DICTIONARY) {
                    const Dictionary *dict_ptr = VariantInternal::get_dictionary(&base);
                    // A Variant local may hold a lambda (callable) dict. A call
                    // such as fn(arg) on a local is compiled to an index op, so
                    // dispatch to invoke_lambda instead of a plain key lookup
                    // (matches the OP_GET_ARRAY and AST-interpreter paths).
                    if (dict_ptr->has("__vg_lambda") && (bool)(*dict_ptr)["__vg_lambda"]) {
                        Dictionary lam = *dict_ptr;
                        Array call_args;
                        call_args.push_back(idxv);
                        vm.stack.pop_back();
                        push_value(invoke_lambda(lam, call_args));
                        break;
                    }
                    idxv = dict_ptr->get(vg_dictionary_key(idxv), Variant());
                    break;
                }
                int64_t idx = (vgfast::vtype(idxv) == Variant::INT) ? vgfast::vint(idxv) : to_int(idxv);
                vgidx::StoreResult sr;
                if (vgfast::g_layout_ok && vgfast::is_pod_type(vgfast::vtype(idxv))) {
                    sr = vgidx::load(locals.write[slot], idx, idxv);
                } else {
                    vm.stack.pop_back();
                    vm.stack.resize(vm.stack.size() + 1);
                    sr = vgidx::load(locals.write[slot], idx, vm.stack.back());
                }
                if (sr != vgidx::STORE_OK) {
                    vm.stack.pop_back();
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Unsupported array base type",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_set_index_local, OP_SET_INDEX_LOCAL): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(2) || slot >= (uint32_t)locals.size()) { success = false; goto cleanup; }
                Variant value = pop_value();
                Variant key = pop_value();
                Variant &base = locals.write[slot];
                if (vgfast::vtype(base) == Variant::DICTIONARY) {
                    Dictionary *dict_ptr = VariantInternal::get_dictionary(&base);
                    (*dict_ptr)[vg_dictionary_key(key)] = value;
                    break;
                }
                int64_t idx = to_int(key);
                const vgidx::StoreResult sr = vgidx::store(locals.write[slot], idx, value);
                if (sr == vgidx::STORE_OUT_OF_RANGE) {
                    raise_error("Array subscript out of range", 9);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_TYPE_MISMATCH ? "Type mismatch" : "Unsupported array assignment base",
                            sr == vgidx::STORE_TYPE_MISMATCH ? 13 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_append_local, OP_APPEND_LOCAL): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1) || slot >= (uint32_t)locals.size()) { success = false; goto cleanup; }
                Variant value = pop_value();
                if (!vgidx::append(locals.write[slot], value)) {
                    raise_error("Invalid packed array append");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_get_index_global, OP_GET_INDEX_GLOBAL): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                if (!ensure_stack(1) || name_idx < 0 || name_idx >= chunk->constants.size()) {
                    success = false;
                    goto cleanup;
                }
                Variant key = vm.stack.back();
                vm.stack.pop_back();
                MemberNameCacheEntry &mc = ensure_member_cache_entry(name_idx);
                Variant *gp = global_value_ptr(name_idx, mc.primary_name);
                if (!gp) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                if (vgfast::vtype(*gp) == Variant::DICTIONARY) {
                    const Dictionary *dict_ptr = VariantInternal::get_dictionary(gp);
                    // Module-level Variant holding a lambda: dispatch a call
                    // fn(arg) to invoke_lambda rather than a plain key lookup.
                    if (dict_ptr->has("__vg_lambda") && (bool)(*dict_ptr)["__vg_lambda"]) {
                        Dictionary lam = *dict_ptr;
                        Array call_args;
                        call_args.push_back(key);
                        push_value(invoke_lambda(lam, call_args));
                        break;
                    }
                    push_value(dict_ptr->get(vg_dictionary_key(key), Variant()));
                    break;
                }
                int64_t idx = (vgfast::vtype(key) == Variant::INT) ? vgfast::vint(key) : to_int(key);
                vm.stack.resize(vm.stack.size() + 1);
                const vgidx::StoreResult sr = vgidx::load(*gp, idx, vm.stack.back());
                if (sr != vgidx::STORE_OK) {
                    vm.stack.resize(vm.stack.size() - 1);
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Unsupported array base type",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_set_index_global, OP_SET_INDEX_GLOBAL): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant value = pop_value();
                Variant key = pop_value();
                const bool okc = (name_idx >= 0 && name_idx < chunk->constants.size());
                if (!okc) { success = false; goto cleanup; }
                MemberNameCacheEntry &mc = ensure_member_cache_entry(name_idx);
                Variant *gp = global_value_ptr(name_idx, mc.primary_name);
                if (!gp) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (snapshot_globals_active) {
                    MemberNameCacheEntry &sm = mc;
                    if (sm.gw_index == -2) {
                        sm.gw_index = chunk->globals_written.find(mc.primary_string);
                    }
                    const int gi = sm.gw_index;
                    if (gi >= 0) {
                        const uint64_t mask = (uint64_t)1 << (gi & 63);
                        if (!(gw_bits[gi >> 6] & mask)) {
                            gw_bits[gi >> 6] |= mask;
                            saved_globals.push_back({ mc.primary_string, *gp });
                            *gp = gp->duplicate();
                        }
                    }
                }
                if (VisualGasicLanguage::has_watchpoints()) {
                    VisualGasicLanguage::check_watchpoint(mc.primary_string, value);
                }
                if (vgfast::vtype(*gp) == Variant::DICTIONARY) {
                    Dictionary *dict_ptr = VariantInternal::get_dictionary(gp);
                    (*dict_ptr)[vg_dictionary_key(key)] = value;
                    if (!whenever_init_suppress && !whenever_sections.is_empty()) {
                        check_whenever_conditions(mc.primary_string, *gp);
                    }
                    break;
                }
                int64_t idx = to_int(key);
                const vgidx::StoreResult sr = vgidx::store(*gp, idx, value);
                if (sr == vgidx::STORE_OUT_OF_RANGE) {
                    raise_error("Array subscript out of range", 9);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_TYPE_MISMATCH ? "Type mismatch" : "Unsupported array assignment base",
                            sr == vgidx::STORE_TYPE_MISMATCH ? 13 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (!whenever_init_suppress && !whenever_sections.is_empty()) {
                    check_whenever_conditions(mc.primary_string, *gp);
                }
                break;
            }
            VG_CASE(vg_op_append_global, OP_APPEND_GLOBAL): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant value = pop_value();
                const bool okc = (name_idx >= 0 && name_idx < chunk->constants.size());
                if (!okc) { success = false; goto cleanup; }
                MemberNameCacheEntry &mc = ensure_member_cache_entry(name_idx);
                Variant *gp = global_value_ptr(name_idx, mc.primary_name);
                if (!gp) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (snapshot_globals_active) {
                    if (mc.gw_index == -2) {
                        mc.gw_index = chunk->globals_written.find(mc.primary_string);
                    }
                    const int gi = mc.gw_index;
                    if (gi >= 0) {
                        const uint64_t mask = (uint64_t)1 << (gi & 63);
                        if (!(gw_bits[gi >> 6] & mask)) {
                            gw_bits[gi >> 6] |= mask;
                            saved_globals.push_back({ mc.primary_string, *gp });
                            *gp = gp->duplicate();
                        }
                    }
                }
                if (!vgidx::append(*gp, value)) {
                    raise_error("Invalid packed array append");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (!whenever_init_suppress && !whenever_sections.is_empty()) {
                    check_whenever_conditions(mc.primary_string, *gp);
                }
                break;
            }
            VG_CASE(vg_op_append_index_local, OP_APPEND_INDEX_LOCAL): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t dst = code[vm.ip++];
                uint8_t src = code[vm.ip++];
                if (!ensure_stack(1) || dst >= (uint32_t)locals.size() || src >= (uint32_t)locals.size()) {
                    success = false;
                    goto cleanup;
                }
                const Variant &idxv = vm.stack.back();
                int64_t idx = (vgfast::vtype(idxv) == Variant::INT) ? vgfast::vint(idxv) : to_int(idxv);
                vm.stack.pop_back();
                const vgidx::StoreResult sr = vgidx::copy_index(locals.write[dst], locals.write[src], idx);
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Invalid packed array append",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_append_sub_index_local, OP_APPEND_SUB_INDEX_LOCAL): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t dst = code[vm.ip++];
                uint8_t src = code[vm.ip++];
                if (!ensure_stack(2) || dst >= (uint32_t)locals.size() || src >= (uint32_t)locals.size()) {
                    success = false;
                    goto cleanup;
                }
                int64_t idx_right = to_int(pop_value());
                int64_t idx_left = to_int(pop_value());
                const vgidx::StoreResult sr = vgidx::append_sub_index(locals.write[dst], locals.write[src], idx_left, idx_right);
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Invalid packed array append",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_append_index_global, OP_APPEND_INDEX_GLOBAL): {
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                int dst_idx = read_const_index();
                int src_idx = read_const_index();
                if (!ensure_stack(1) || dst_idx < 0 || src_idx < 0 ||
                        dst_idx >= chunk->constants.size() || src_idx >= chunk->constants.size()) {
                    success = false;
                    goto cleanup;
                }
                const Variant &idxv = vm.stack.back();
                int64_t idx = (vgfast::vtype(idxv) == Variant::INT) ? vgfast::vint(idxv) : to_int(idxv);
                vm.stack.pop_back();
                MemberNameCacheEntry &dc = ensure_member_cache_entry(dst_idx);
                MemberNameCacheEntry &sc = ensure_member_cache_entry(src_idx);
                Variant *dp = global_value_ptr(dst_idx, dc.primary_name);
                Variant *sp = global_value_ptr(src_idx, sc.primary_name);
                if (!dp || !sp) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                const vgidx::StoreResult sr = vgidx::copy_index(*dp, *sp, idx);
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Invalid packed array append",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_append_sub_index_global, OP_APPEND_SUB_INDEX_GLOBAL): {
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                int dst_idx = read_const_index();
                int src_idx = read_const_index();
                if (!ensure_stack(2) || dst_idx < 0 || src_idx < 0 ||
                        dst_idx >= chunk->constants.size() || src_idx >= chunk->constants.size()) {
                    success = false;
                    goto cleanup;
                }
                int64_t idx_right = to_int(pop_value());
                int64_t idx_left = to_int(pop_value());
                MemberNameCacheEntry &dc = ensure_member_cache_entry(dst_idx);
                MemberNameCacheEntry &sc = ensure_member_cache_entry(src_idx);
                Variant *dp = global_value_ptr(dst_idx, dc.primary_name);
                Variant *sp = global_value_ptr(src_idx, sc.primary_name);
                if (!dp || !sp) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                const vgidx::StoreResult sr = vgidx::append_sub_index(*dp, *sp, idx_left, idx_right);
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Invalid packed array append",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_accum_i64_muladd_const, OP_ACCUM_I64_MULADD_CONST): {
                // [OP] [S_SLOT] [J_SLOT] [K_CONST(2)]
                // locals[s] += locals[j] * K
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                uint8_t s_slot = code[vm.ip++];
                uint8_t j_slot = code[vm.ip++];
                int k_idx  = read_const_index();
                int64_t s_val = read_local_i64(s_slot);
                int64_t j_val = read_local_i64(j_slot);
                int64_t k_val = to_int(read_constant(k_idx));
                sync_local_i64(s_slot, s_val + j_val * k_val);
                break;
            }
            VG_CASE(vg_op_arith_sum, OP_ARITH_SUM): {
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                int k_idx = read_const_index();
                int c_idx = read_const_index();
                if (!ensure_stack(3)) { success = false; goto cleanup; }
                Variant current_sum_var = pop_value();
                Variant outer_variant = pop_value();
                Variant inner_variant = pop_value();
                int64_t current_sum = to_int(current_sum_var);
                int64_t outer_to = to_int(outer_variant);
                int64_t inner_to = to_int(inner_variant);
                int64_t k = to_int(read_constant(k_idx));
                int64_t c = to_int(read_constant(c_idx));
                int64_t n_inner = vg_loop_count(inner_to);
                int64_t n_outer = vg_loop_count(outer_to);
                int64_t result_sum = current_sum;
                if (n_inner > 0 && n_outer > 0) {
                    int64_t inner_end = inner_to >= 0 ? inner_to : -1;
                    int64_t sum_j = (inner_end >= 0) ? (inner_end * (inner_end + 1)) / 2 : 0;
                    int64_t per_inner = k * sum_j + c * n_inner;
                    result_sum += per_inner * n_outer;
                }
                push_value(result_sum);
                break;
            }
            VG_CASE(vg_op_branch_sum, OP_BRANCH_SUM): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t flag_slot = code[vm.ip++];
                if (!ensure_stack(3)) { success = false; goto cleanup; }
                int64_t current_sum = to_int(pop_value());
                int64_t n_outer = to_int(pop_value());
                int64_t n_inner = to_int(pop_value());
                if (n_inner < 0) n_inner = 0;
                if (n_outer < 0) n_outer = 0;
                int64_t result_sum = current_sum;
                if (n_inner > 0 && n_outer > 0) {
                    int64_t pairs = n_inner / 2;
                    int64_t per_inner = -pairs;
                    if ((n_inner % 2) == 1) {
                        int64_t last_index = n_inner - 1;
                        if (last_index >= 0) {
                            per_inner += last_index;
                        }
                    }
                    result_sum += per_inner * n_outer;
                    int64_t final_flag = (n_inner % 2) == 1 ? 1 : 0;
                    sync_local(flag_slot, final_flag);
                } else if (n_outer > 0) {
                    sync_local(flag_slot, (int64_t)0);
                }
                push_value(result_sum);
                break;
            }
            VG_CASE(vg_op_len, OP_LEN): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(vg_len_value(pop_value()));
                break;
            }
            VG_CASE(vg_op_equal, OP_EQUAL): {
                if (!apply_variant_op(Variant::OP_EQUAL)) { success = false; goto cleanup; }
                break;
            }
            VG_CASE(vg_op_eq_str_const, OP_EQ_STR_CONST): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                const int cidx = read_const_index();
                if (cidx < 0 || cidx >= chunk->constants.size()) { success = false; goto cleanup; }
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                {
                    const Variant &lit = chunk->constants[cidx];
                    Variant &left = vm.stack.back();
                    if (vgfast::vtype(left) == Variant::STRING && vgfast::vtype(lit) == Variant::STRING) {
                        const String *a = VariantInternal::get_string(&left);
                        const String *b = VariantInternal::get_string(&lit);
                        bool eq = false;
                        if (a && b) {
                            if (option_compare_text) {
                                eq = a->nocasecmp_to(*b) == 0;
                            } else if (a->length() == b->length()) {
                                eq = a->length() == 0 ||
                                        memcmp(a->ptr(), b->ptr(), (size_t)a->length() * sizeof(char32_t)) == 0;
                            }
                        }
                        left = eq;
                        break;
                    }
                }
                push_value(chunk->constants[cidx]);
                if (!apply_variant_op(Variant::OP_EQUAL)) { success = false; goto cleanup; }
                break;
            }
            VG_CASE(vg_op_not_equal, OP_NOT_EQUAL):
                if (!apply_variant_op(Variant::OP_NOT_EQUAL)) { success = false; goto cleanup; }
                break;
            VG_CASE(vg_op_greater, OP_GREATER):
                if (!apply_variant_op(Variant::OP_GREATER)) { success = false; goto cleanup; }
                break;
            VG_CASE(vg_op_less, OP_LESS):
                if (!apply_variant_op(Variant::OP_LESS)) { success = false; goto cleanup; }
                break;
            VG_CASE(vg_op_greater_equal, OP_GREATER_EQUAL):
                if (!apply_variant_op(Variant::OP_GREATER_EQUAL)) { success = false; goto cleanup; }
                break;
            VG_CASE(vg_op_less_equal, OP_LESS_EQUAL):
                if (!apply_variant_op(Variant::OP_LESS_EQUAL)) { success = false; goto cleanup; }
                break;
            VG_CASE(vg_op_equal_i64, OP_EQUAL_I64): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value(a == b);
                } else { success = false; goto cleanup; }
                break;
            }
            VG_CASE(vg_op_not_equal_i64, OP_NOT_EQUAL_I64): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value(a != b);
                } else { success = false; goto cleanup; }
                break;
            }
            VG_CASE(vg_op_less_equal_i64, OP_LESS_EQUAL_I64): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value(a <= b);
                } else { success = false; goto cleanup; }
                break;
            }
            VG_CASE(vg_op_less_i64, OP_LESS_I64): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                if (vm.stack.size() >= 2) {
                    const Variant &bv = vm.stack[vm.stack.size() - 1];
                    const Variant &av = vm.stack[vm.stack.size() - 2];
                    int64_t b = (vgfast::vtype(bv) == Variant::INT) ? vgfast::vint(bv) : to_int(bv);
                    int64_t a = (vgfast::vtype(av) == Variant::INT) ? vgfast::vint(av) : to_int(av);
                    vm.stack.pop_back();
                    vm.stack.pop_back();
                    push_value(a < b);
                } else { success = false; goto cleanup; }
                break;
            }
            VG_CASE(vg_op_packed_hp_state_tick, OP_PACKED_HP_STATE_TICK): {
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                uint8_t hp_slot = code[vm.ip++];
                uint8_t st_slot = code[vm.ip++];
                uint8_t sum_slot = code[vm.ip++];
                uint8_t tag_slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t n = to_int(pop_value());
                if (n < 0) n = 0;
                if (hp_slot >= locals.size() || st_slot >= locals.size() || sum_slot >= locals.size()) {
                    success = false; goto cleanup;
                }
                if (vgfast::vtype(locals[hp_slot]) != Variant::PACKED_INT64_ARRAY ||
                        vgfast::vtype(locals[st_slot]) != Variant::PACKED_INT64_ARRAY) {
                    raise_error("OP_PACKED_HP_STATE_TICK requires PackedInt64Array locals");
                    success = false; goto cleanup;
                }
                PackedInt64Array *hp = VariantInternal::get_int64_array(&locals.write[hp_slot]);
                PackedInt64Array *st = VariantInternal::get_int64_array(&locals.write[st_slot]);
                PackedInt64Array *tag = nullptr;
                if (tag_slot != 255) {
                    if (tag_slot >= locals.size() || vgfast::vtype(locals[tag_slot]) != Variant::PACKED_INT64_ARRAY) {
                        success = false; goto cleanup;
                    }
                    tag = VariantInternal::get_int64_array(&locals.write[tag_slot]);
                }
                int64_t hn = hp->size();
                int64_t sn = st->size();
                int64_t tn = tag ? tag->size() : n;
                if (n > hn) n = hn;
                if (n > sn) n = sn;
                if (tag && n > tn) n = tn;
                int64_t *hpw = hp->ptrw();
                int64_t *stw = st->ptrw();
                int64_t *tagw = tag ? tag->ptrw() : nullptr;
                int64_t sum = read_local_i64(sum_slot);
                for (int64_t i = 0; i < n; i++) {
                    int64_t state = stw[i];
                    int64_t h = hpw[i];
                    if (state == 0) {
                        h -= 1;
                    } else if (state == 1) {
                        h += 2;
                    } else {
                        state = (state + 1) % 4;
                    }
                    hpw[i] = h;
                    stw[i] = state;
                    int64_t tagged = h + state;
                    if (tagw) {
                        tagw[i] = tagged;
                    }
                    sum += tagged;
                }
                sync_local_i64(sum_slot, sum);
                break;
            }
            VG_CASE(vg_op_packed_nearest_i64, OP_PACKED_NEAREST_I64): {
                if (vm.ip + 5 >= code_size) { success = false; goto cleanup; }
                uint8_t px_slot = code[vm.ip++];
                uint8_t py_slot = code[vm.ip++];
                uint8_t tx_slot = code[vm.ip++];
                uint8_t ty_slot = code[vm.ip++];
                uint8_t best_slot = code[vm.ip++];
                uint8_t bidx_slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t n = to_int(pop_value());
                if (n < 0) n = 0;
                if (px_slot >= locals.size() || py_slot >= locals.size()) {
                    success = false; goto cleanup;
                }
                if (vgfast::vtype(locals[px_slot]) != Variant::PACKED_INT64_ARRAY ||
                        vgfast::vtype(locals[py_slot]) != Variant::PACKED_INT64_ARRAY) {
                    raise_error("OP_PACKED_NEAREST_I64 requires PackedInt64Array locals");
                    success = false; goto cleanup;
                }
                PackedInt64Array *px = VariantInternal::get_int64_array(&locals.write[px_slot]);
                PackedInt64Array *py = VariantInternal::get_int64_array(&locals.write[py_slot]);
                if (n > px->size()) n = px->size();
                if (n > py->size()) n = py->size();
                const int64_t *pxr = px->ptrw();
                const int64_t *pyr = py->ptrw();
                int64_t tx = read_local_i64(tx_slot);
                int64_t ty = read_local_i64(ty_slot);
                int64_t best = read_local_i64(best_slot);
                int64_t best_idx = read_local_i64(bidx_slot);
                for (int64_t i = 0; i < n; i++) {
                    int64_t dx = pxr[i] - tx;
                    int64_t dy = pyr[i] - ty;
                    int64_t d = dx * dx + dy * dy;
                    if (d < best) {
                        best = d;
                        best_idx = i;
                    }
                }
                sync_local_i64(best_slot, best);
                sync_local_i64(bidx_slot, best_idx);
                break;
            }
            VG_CASE(vg_op_packed_ribbon_expand_local, OP_PACKED_RIBBON_EXPAND_LOCAL): {
                if (vm.ip + 8 >= code_size) { success = false; goto cleanup; }
                uint8_t e_slot = code[vm.ip++];
                uint8_t c_slot = code[vm.ip++];
                uint8_t v_slot = code[vm.ip++];
                uint8_t n_slot = code[vm.ip++];
                uint8_t vc_slot = code[vm.ip++];
                uint8_t u_slot = code[vm.ip++];
                uint8_t loop_slot = code[vm.ip++];
                uint8_t cursor_slot = code[vm.ip++];
                uint8_t flags = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t to_val = to_int(pop_value());
                if (e_slot >= (uint32_t)locals.size() || c_slot >= (uint32_t)locals.size() ||
                        v_slot >= (uint32_t)locals.size() || n_slot >= (uint32_t)locals.size() ||
                        vc_slot >= (uint32_t)locals.size() || u_slot >= (uint32_t)locals.size()) {
                    success = false; goto cleanup;
                }
                int64_t loop_out = 0;
                int64_t written = 0;
                const vgidx::StoreResult sr = vgidx::expand_ribbon(
                        locals.write[e_slot], locals.write[c_slot],
                        locals.write[v_slot], locals.write[n_slot],
                        locals.write[vc_slot], locals.write[u_slot],
                        to_val, (flags & 1) != 0, loop_out, written);
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Invalid packed ribbon expand",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (loop_slot != 255) {
                    sync_local_i64(loop_slot, loop_out);
                }
                if (cursor_slot != 255) {
                    sync_local_i64(cursor_slot, written);
                }
                break;
            }
            VG_CASE(vg_op_packed_ribbon_expand_global, OP_PACKED_RIBBON_EXPAND_GLOBAL): {
                if (vm.ip + 14 >= code_size) { success = false; goto cleanup; }
                int e_idx = read_const_index();
                int c_idx = read_const_index();
                int v_idx = read_const_index();
                int n_idx = read_const_index();
                int vc_idx = read_const_index();
                int u_idx = read_const_index();
                uint8_t loop_slot = code[vm.ip++];
                uint8_t cursor_slot = code[vm.ip++];
                uint8_t flags = code[vm.ip++];
                if (!ensure_stack(1) || e_idx < 0 || c_idx < 0 || v_idx < 0 || n_idx < 0 ||
                        vc_idx < 0 || u_idx < 0) {
                    success = false; goto cleanup;
                }
                int64_t to_val = to_int(pop_value());
                MemberNameCacheEntry &ee = ensure_member_cache_entry(e_idx);
                MemberNameCacheEntry &ce = ensure_member_cache_entry(c_idx);
                MemberNameCacheEntry &ve = ensure_member_cache_entry(v_idx);
                MemberNameCacheEntry &ne = ensure_member_cache_entry(n_idx);
                MemberNameCacheEntry &vce = ensure_member_cache_entry(vc_idx);
                MemberNameCacheEntry &ue = ensure_member_cache_entry(u_idx);
                Variant *ep = global_value_ptr(e_idx, ee.primary_name);
                Variant *cp = global_value_ptr(c_idx, ce.primary_name);
                Variant *vp = global_value_ptr(v_idx, ve.primary_name);
                Variant *np = global_value_ptr(n_idx, ne.primary_name);
                Variant *vcp = global_value_ptr(vc_idx, vce.primary_name);
                Variant *up = global_value_ptr(u_idx, ue.primary_name);
                if (!ep || !cp || !vp || !np || !vcp || !up) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                int64_t loop_out = 0;
                int64_t written = 0;
                const vgidx::StoreResult sr = vgidx::expand_ribbon(
                        *ep, *cp, *vp, *np, *vcp, *up,
                        to_val, (flags & 1) != 0, loop_out, written);
                if (sr != vgidx::STORE_OK) {
                    raise_error(sr == vgidx::STORE_OUT_OF_RANGE ? "Array subscript out of range" : "Invalid packed ribbon expand",
                            sr == vgidx::STORE_OUT_OF_RANGE ? 9 : 0);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (loop_slot != 255) {
                    sync_local_i64(loop_slot, loop_out);
                }
                if (cursor_slot != 255) {
                    sync_local_i64(cursor_slot, written);
                }
                break;
            }
            VG_CASE(vg_op_not, OP_NOT): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                if (vgfast::vtype(vm.stack.back()) == Variant::BOOL) {
                    vgfast::set_bool(vm.stack.back(), !vgfast::vbool(vm.stack.back()));
                    break;
                }
                push_value(!to_bool(pop_value()));
                break;
            }
            VG_CASE(vg_op_and, OP_AND): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                {
                    Variant &bv = vm.stack.back();
                    Variant &av = vm.stack[vm.stack.size() - 2];
                    if (vgfast::vtype(av) == Variant::BOOL && vgfast::vtype(bv) == Variant::BOOL) {
                        const bool r = vgfast::vbool(av) && vgfast::vbool(bv);
                        vm.stack.pop_back();
                        vgfast::set_bool(vm.stack.back(), r);
                        break;
                    }
                }
                Variant b = pop_value();
                Variant a = pop_value();
                // VB6: bitwise when both operands are numeric, logical otherwise
                if ((vgfast::vtype(a) == Variant::INT || vgfast::vtype(a) == Variant::FLOAT) &&
                    (vgfast::vtype(b) == Variant::INT || vgfast::vtype(b) == Variant::FLOAT)) {
                    push_value(Variant((int64_t)a & (int64_t)b));
                } else {
                    push_value(to_bool(a) && to_bool(b));
                }
                break;
            }
            VG_CASE(vg_op_or, OP_OR): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                {
                    Variant &bv = vm.stack.back();
                    Variant &av = vm.stack[vm.stack.size() - 2];
                    if (vgfast::vtype(av) == Variant::BOOL && vgfast::vtype(bv) == Variant::BOOL) {
                        const bool r = vgfast::vbool(av) || vgfast::vbool(bv);
                        vm.stack.pop_back();
                        vgfast::set_bool(vm.stack.back(), r);
                        break;
                    }
                }
                Variant b = pop_value();
                Variant a = pop_value();
                if ((vgfast::vtype(a) == Variant::INT || vgfast::vtype(a) == Variant::FLOAT) &&
                    (vgfast::vtype(b) == Variant::INT || vgfast::vtype(b) == Variant::FLOAT)) {
                    push_value(Variant((int64_t)a | (int64_t)b));
                } else {
                    push_value(to_bool(a) || to_bool(b));
                }
                break;
            }
            VG_CASE(vg_op_xor, OP_XOR): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant b = pop_value();
                Variant a = pop_value();
                if ((vgfast::vtype(a) == Variant::INT || vgfast::vtype(a) == Variant::FLOAT) &&
                    (vgfast::vtype(b) == Variant::INT || vgfast::vtype(b) == Variant::FLOAT)) {
                    push_value(Variant((int64_t)a ^ (int64_t)b));
                } else {
                    bool ab = to_bool(a);
                    bool bb = to_bool(b);
                    push_value((ab && !bb) || (!ab && bb));
                }
                break;
            }
            VG_CASE(vg_op_jump, OP_JUMP): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t hi = code[vm.ip++];
                uint8_t lo = code[vm.ip++];
                int offset = (hi << 8) | lo;
                vm.ip += offset;
                break;
            }
            VG_CASE(vg_op_jump_if_false, OP_JUMP_IF_FALSE): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t hi = code[vm.ip++];
                uint8_t lo = code[vm.ip++];
                int offset = (hi << 8) | lo;
                bool condition;
                if (vm.stack.size() > stack_base) {
                    // Test in place, then drop: avoids the moved-out temporary's
                    // construct/destroy pair that pop_value() would cost.
                    condition = to_bool(vm.stack.back());
                    vm.stack.pop_back();
                } else {
                    condition = to_bool(pop_value());
                }
                if (!condition) {
                    vm.ip += offset;
                }
                break;
            }
            VG_CASE(vg_op_jump_if_true, OP_JUMP_IF_TRUE): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t hi = code[vm.ip++];
                uint8_t lo = code[vm.ip++];
                int offset = (hi << 8) | lo;
                bool condition;
                if (vm.stack.size() > stack_base) {
                    condition = to_bool(vm.stack.back());
                    vm.stack.pop_back();
                } else {
                    condition = to_bool(pop_value());
                }
                if (condition) {
                    vm.ip += offset;
                }
                break;
            }
            VG_CASE(vg_op_loop, OP_LOOP): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t hi = code[vm.ip++];
                uint8_t lo = code[vm.ip++];
                int offset = (hi << 8) | lo;
                vm.ip -= offset;
                break;
            }
            VG_CASE(vg_op_for_inc_le_loop, OP_FOR_INC_LE_LOOP): {
                // INC_LOCAL_I64 var; LOOP → header (GET_LOCAL var, GET_LOCAL lim,
                // LESS_EQUAL_I64, JUMP_IF_FALSE exit), with the header's test done
                // here: continue at the body or fall through to the exit.
                if (vm.ip + 3 >= code_size) { success = false; goto cleanup; }
                const uint8_t var_slot = code[vm.ip];
                const uint8_t lim_slot = code[vm.ip + 1];
                const int offset = (code[vm.ip + 2] << 8) | code[vm.ip + 3];
                vm.ip += 4;
                sync_local_i64(var_slot, read_local_i64(var_slot) + 1);
                int64_t cur;
                int64_t lim;
                if (!needs_var_sync || isolated_locals) {
                    const Variant &cv = locals[var_slot];
                    const Variant &lv = locals[lim_slot];
                    cur = (vgfast::vtype(cv) == Variant::INT) ? vgfast::vint(cv) : to_int(cv);
                    lim = (vgfast::vtype(lv) == Variant::INT) ? vgfast::vint(lv) : to_int(lv);
                } else {
                    cur = to_int(read_local(var_slot));
                    lim = to_int(read_local(lim_slot));
                }
                if (cur <= lim) {
                    vm.ip -= offset;
                }
                break;
            }
            VG_CASE(vg_op_foreach_step, OP_FOREACH_STEP): {
                // [COLL_SLOT] [IDX_SLOT] [VAR_SLOT] [EXIT_HI] [EXIT_LO]
                // Fused For Each header — behaviour-identical to the sequence
                //   GET idx; GET coll; LEN; GREATER_EQUAL; JUMP_IF_TRUE exit;
                //   GET coll; GET idx; GET_ARRAY 1; SET var
                // the compiler used to emit (Len() of a non-collection is 0, so
                // the body never runs for Nothing / objects / numbers).
                if (vm.ip + 4 >= code_size) { success = false; goto cleanup; }
                const uint8_t coll_slot = code[vm.ip++];
                const uint8_t idx_slot = code[vm.ip++];
                const uint8_t var_slot = code[vm.ip++];
                const uint8_t exit_hi = code[vm.ip++];
                const uint8_t exit_lo = code[vm.ip++];
                const int exit_offset = (exit_hi << 8) | exit_lo;
                const int64_t fe_idx = read_local_i64(idx_slot);
                // read_local() honours Whenever var-sync; the fast reference is
                // enough when the slot is a plain local.
                Variant fe_coll_slow;
                const Variant *fe_coll = nullptr;
                if (coll_slot < locals.size() && (!needs_var_sync || isolated_locals || is_fast_slot(coll_slot))) {
                    fe_coll = &locals[coll_slot];
                } else {
                    fe_coll_slow = read_local(coll_slot);
                    fe_coll = &fe_coll_slow;
                }
                const Variant::Type ct = fe_coll->get_type();
                if (ct == Variant::ARRAY || (ct >= Variant::PACKED_BYTE_ARRAY && ct <= Variant::PACKED_VECTOR4_ARRAY)) {
                    bool _valid = false, _oob = false;
                    Variant elem = (fe_idx >= 0) ? fe_coll->get_indexed(fe_idx, _valid, _oob) : Variant();
                    if (fe_idx < 0 || !_valid || _oob) {
                        // idx >= Len(coll) (or a negative index, which the old
                        // header would also have bounced via GREATER_EQUAL=false
                        // then GET_ARRAY error 9 — unreachable: idx starts at 0
                        // and only ever increments).
                        vm.ip += exit_offset;
                        break;
                    }
                    sync_local(var_slot, elem);
                    break;
                }
                // Cold types: same Len() table as OP_LEN, same element rules
                // as OP_GET_ARRAY.
                int64_t fe_len = 0;
                switch (ct) {
                    case Variant::STRING:
                    case Variant::STRING_NAME:
                        fe_len = String(*fe_coll).length();
                        break;
                    case Variant::DICTIONARY:
                        fe_len = ((Dictionary)*fe_coll).size();
                        break;
                    default:
                        fe_len = 0;
                        break;
                }
                if (fe_idx >= fe_len) {
                    vm.ip += exit_offset;
                    break;
                }
                Variant fe_elem;
                if (ct == Variant::DICTIONARY) {
                    Dictionary dict = *fe_coll;
                    if (dict.has("__vg_lambda") && (bool)dict["__vg_lambda"]) {
                        Array call_args;
                        call_args.push_back(fe_idx);
                        fe_elem = invoke_lambda(dict, call_args);
                    } else {
                        fe_elem = dict.get(vg_dictionary_key(fe_idx), Variant());
                    }
                } else if (!try_variant_subscript_get(*fe_coll, fe_idx, fe_elem)) {
                    raise_error("Unsupported array base type");
                    // Statement context: nothing to push on recovery.
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                sync_local(var_slot, fe_elem);
                break;
            }
            VG_CASE(vg_op_draw_rect, OP_DRAW_RECT): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count)) { success = false; goto cleanup; }
                constexpr int OPCALL_INLINE_ARGS = 8;
                Variant _draw_args_inline[OPCALL_INLINE_ARGS];
                Vector<Variant> _draw_args_heap;
                Variant *args_ptr = _draw_args_inline;
                if (arg_count > OPCALL_INLINE_ARGS) {
                    _draw_args_heap.resize(arg_count);
                    args_ptr = _draw_args_heap.ptrw();
                }
                for (int i = arg_count - 1; i >= 0; i--) {
                    args_ptr[i] = pop_value();
                }
                {
                    bool _draw_found = false;
                    dispatch_draw_kind(1, args_ptr, arg_count, _draw_found);
                }
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_draw_line, OP_DRAW_LINE): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count)) { success = false; goto cleanup; }
                constexpr int OPCALL_INLINE_ARGS = 8;
                Variant _draw_args_inline[OPCALL_INLINE_ARGS];
                Vector<Variant> _draw_args_heap;
                Variant *args_ptr = _draw_args_inline;
                if (arg_count > OPCALL_INLINE_ARGS) {
                    _draw_args_heap.resize(arg_count);
                    args_ptr = _draw_args_heap.ptrw();
                }
                for (int i = arg_count - 1; i >= 0; i--) {
                    args_ptr[i] = pop_value();
                }
                {
                    bool _draw_found = false;
                    dispatch_draw_kind(2, args_ptr, arg_count, _draw_found);
                }
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_draw_rect_f64, OP_DRAW_RECT_F64): {
                if (vm.ip + 10 >= code_size) { success = false; goto cleanup; }
                union { float f; uint32_t u; } w_conv, h_conv;
                w_conv.u = (uint32_t)code[vm.ip]
                        | ((uint32_t)code[vm.ip + 1] << 8)
                        | ((uint32_t)code[vm.ip + 2] << 16)
                        | ((uint32_t)code[vm.ip + 3] << 24);
                vm.ip += 4;
                h_conv.u = (uint32_t)code[vm.ip]
                        | ((uint32_t)code[vm.ip + 1] << 8)
                        | ((uint32_t)code[vm.ip + 2] << 16)
                        | ((uint32_t)code[vm.ip + 3] << 24);
                vm.ip += 4;
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                uint8_t filled = code[vm.ip++];
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant vy = pop_value();
                Variant vx = pop_value();
                bool _draw_found = false;
                dispatch_draw_rect_f64((double)vx, (double)vy, w_conv.f, h_conv.f,
                        (Color)chunk->constants[color_idx], filled != 0, _draw_found);
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_draw_line_f64, OP_DRAW_LINE_F64): {
                if (vm.ip + 5 >= code_size) { success = false; goto cleanup; }
                union { float f; uint32_t u; } width_conv;
                width_conv.u = (uint32_t)code[vm.ip]
                        | ((uint32_t)code[vm.ip + 1] << 8)
                        | ((uint32_t)code[vm.ip + 2] << 16)
                        | ((uint32_t)code[vm.ip + 3] << 24);
                vm.ip += 4;
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                if (!ensure_stack(4)) { success = false; goto cleanup; }
                Variant vy2 = pop_value();
                Variant vx2 = pop_value();
                Variant vy1 = pop_value();
                Variant vx1 = pop_value();
                bool _draw_found = false;
                dispatch_draw_line_f64((double)vx1, (double)vy1, (double)vx2, (double)vy2,
                        width_conv.f, (Color)chunk->constants[color_idx], _draw_found);
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_draw_rect_grid_idx, OP_DRAW_RECT_GRID_IDX): {
                if (vm.ip + 18 >= code_size) { success = false; goto cleanup; }
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float w = read_f32_local();
                float h = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                uint8_t filled = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t idx = to_int(pop_value());
                if (cols <= 0) cols = 1;
                if (cell < 0) cell = 0;
                double x = (double)((idx % cols) * cell);
                double y = (double)((idx / cols) * cell);
                bool _draw_found = false;
                dispatch_draw_rect_f64(x, y, w, h, (Color)chunk->constants[color_idx], filled != 0, _draw_found);
                push_value(Variant(x));
                push_value(Variant(y));
                break;
            }
            VG_CASE(vg_op_draw_line_grid_idx, OP_DRAW_LINE_GRID_IDX): {
                if (vm.ip + 21 >= code_size) { success = false; goto cleanup; }
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float x2_off = read_f32_local();
                float y2_off = read_f32_local();
                float width = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t idx = to_int(pop_value());
                if (cols <= 0) cols = 1;
                double x = (double)((idx % cols) * cell);
                double y = (double)((idx / cols) * cell);
                bool _draw_found = false;
                dispatch_draw_line_f64(x, y, x + x2_off, y + y2_off, width,
                        (Color)chunk->constants[color_idx], _draw_found);
                push_value(Variant(x));
                push_value(Variant(y));
                break;
            }
            VG_CASE(vg_op_draw_circle_grid_idx, OP_DRAW_CIRCLE_GRID_IDX): {
                if (vm.ip + 21 >= code_size) { success = false; goto cleanup; }
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float ox = read_f32_local();
                float oy = read_f32_local();
                float radius = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t idx = to_int(pop_value());
                if (cols <= 0) cols = 1;
                double x = (double)((idx % cols) * cell);
                double y = (double)((idx / cols) * cell);
                bool _draw_found = false;
                dispatch_draw_circle_f64(x + ox, y + oy, radius, (Color)chunk->constants[color_idx], _draw_found);
                push_value(Variant(x));
                push_value(Variant(y));
                break;
            }
            VG_CASE(vg_op_draw_texture_rect_grid_idx, OP_DRAW_TEXTURE_RECT_GRID_IDX): {
                if (vm.ip + 18 >= code_size) { success = false; goto cleanup; }
                int tex_idx = read_const_index();
                if (tex_idx < 0 || tex_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float w = read_f32_local();
                float h = read_f32_local();
                uint8_t tile = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t idx = to_int(pop_value());
                if (cols <= 0) cols = 1;
                double x = (double)((idx % cols) * cell);
                double y = (double)((idx / cols) * cell);
                Variant tex;
                String tex_name = chunk->constants[tex_idx];
                if (!get_variable(tex_name, tex)) {
                    tex = Variant();
                }
                bool _draw_found = false;
                dispatch_draw_texture_rect_f64(tex, x, y, w, h, tile != 0, _draw_found);
                push_value(Variant(x));
                push_value(Variant(y));
                break;
            }
            VG_CASE(vg_op_draw_circle_f64, OP_DRAW_CIRCLE_F64): {
                if (vm.ip + 5 >= code_size) { success = false; goto cleanup; }
                union { float f; uint32_t u; } radius_conv;
                radius_conv.u = (uint32_t)code[vm.ip]
                        | ((uint32_t)code[vm.ip + 1] << 8)
                        | ((uint32_t)code[vm.ip + 2] << 16)
                        | ((uint32_t)code[vm.ip + 3] << 24);
                vm.ip += 4;
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant vy = pop_value();
                Variant vx = pop_value();
                bool _draw_found = false;
                dispatch_draw_circle_f64((double)vx, (double)vy, radius_conv.f,
                        (Color)chunk->constants[color_idx], _draw_found);
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_draw_texture_rect_f64, OP_DRAW_TEXTURE_RECT_F64): {
                if (vm.ip + 10 >= code_size) { success = false; goto cleanup; }
                int tex_idx = read_const_index();
                if (tex_idx < 0 || tex_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                union { float f; uint32_t u; } w_conv, h_conv;
                w_conv.u = (uint32_t)code[vm.ip]
                        | ((uint32_t)code[vm.ip + 1] << 8)
                        | ((uint32_t)code[vm.ip + 2] << 16)
                        | ((uint32_t)code[vm.ip + 3] << 24);
                vm.ip += 4;
                h_conv.u = (uint32_t)code[vm.ip]
                        | ((uint32_t)code[vm.ip + 1] << 8)
                        | ((uint32_t)code[vm.ip + 2] << 16)
                        | ((uint32_t)code[vm.ip + 3] << 24);
                vm.ip += 4;
                uint8_t tile = code[vm.ip++];
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant vy = pop_value();
                Variant vx = pop_value();
                Variant tex;
                String tex_name = chunk->constants[tex_idx];
                if (!get_variable(tex_name, tex)) {
                    tex = Variant();
                }
                bool _draw_found = false;
                dispatch_draw_texture_rect_f64(tex, (double)vx, (double)vy, w_conv.f, h_conv.f, tile != 0, _draw_found);
                push_value(Variant());
                break;
            }
            VG_CASE(vg_op_draw_rect_grid_loop, OP_DRAW_RECT_GRID_LOOP): {
                if (vm.ip + 23 >= code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float w = read_f32_local();
                float h = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                uint8_t filled = code[vm.ip++];
                int32_t cs_add = read_i32();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                cs = run_draw_rect_grid_loop(count, cs, cols, cell, w, h,
                        (Color)chunk->constants[color_idx], filled != 0, cs_add);
                sync_local(cs_slot, Variant(cs));
                break;
            }
            VG_CASE(vg_op_draw_line_grid_loop, OP_DRAW_LINE_GRID_LOOP): {
                if (vm.ip + 26 >= code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float x2_off = read_f32_local();
                float y2_off = read_f32_local();
                float width = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                int32_t cs_add = read_i32();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                cs = run_draw_line_grid_loop(count, cs, cols, cell, x2_off, y2_off, width,
                        (Color)chunk->constants[color_idx], cs_add);
                sync_local(cs_slot, Variant(cs));
                break;
            }
            VG_CASE(vg_op_draw_circle_grid_loop, OP_DRAW_CIRCLE_GRID_LOOP): {
                if (vm.ip + 27 >= code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float ox = read_f32_local();
                float oy = read_f32_local();
                uint8_t half_slot = code[vm.ip++];
                float radius = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                int32_t cs_add = read_i32();
                if (half_slot != 0xFF) {
                    ox = (float)to_double(read_local(half_slot));
                    oy = ox;
                }
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                cs = run_draw_circle_grid_loop(count, cs, cols, cell, ox, oy, radius,
                        (Color)chunk->constants[color_idx], cs_add);
                sync_local(cs_slot, Variant(cs));
                break;
            }
            VG_CASE(vg_op_draw_texture_rect_grid_loop, OP_DRAW_TEXTURE_RECT_GRID_LOOP): {
                if (vm.ip + 23 >= code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                int tex_idx = read_const_index();
                if (tex_idx < 0 || tex_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float w = read_f32_local();
                float h = read_f32_local();
                uint8_t tile = code[vm.ip++];
                int32_t cs_add = read_i32();
                String tex_name = chunk->constants[tex_idx];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                cs = run_draw_texture_rect_grid_loop(count, cs, tex_name, cols, cell, w, h, tile != 0, cs_add);
                sync_local(cs_slot, Variant(cs));
                break;
            }
            VG_CASE(vg_op_draw_polyline_grid_loop, OP_DRAW_POLYLINE_GRID_LOOP): {
                if (vm.ip + 18 >= code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float width = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                int32_t cs_add = read_i32();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                cs = run_draw_polyline_grid_loop(count, cs, cols, cell, width,
                        (Color)chunk->constants[color_idx], cs_add);
                sync_local(cs_slot, Variant(cs));
                break;
            }
            VG_CASE(vg_op_draw_rect_offset_loop, OP_DRAW_RECT_OFFSET_LOOP): {
                if (vm.ip + 37 > code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                int arr_idx = read_const_index();
                if (arr_idx < 0 || arr_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t offset_divisor = read_i32();
                if (offset_divisor <= 0) { success = false; goto cleanup; }
                int32_t y_mul = read_i32();
                int32_t y_mod = read_i32();
                int32_t cell = read_i32();
                float w = read_f32_local();
                float h = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                uint8_t filled = code[vm.ip++];
                int32_t cs_add = read_i32();
                uint8_t i_slot = code[vm.ip++];
                uint8_t x_slot = code[vm.ip++];
                uint8_t y_slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                int64_t loop_index = 0;
                double x = (double)read_local(x_slot);
                double y = (double)read_local(y_slot);
                String arr_name = chunk->constants[arr_idx];
                cs = run_draw_rect_offset_loop(count, cs, arr_name, offset_divisor, y_mul, y_mod, cell, w, h,
                        (Color)chunk->constants[color_idx], filled != 0, cs_add, loop_index, x, y);
                sync_local(i_slot, Variant(loop_index));
                sync_local(x_slot, Variant(x));
                sync_local(y_slot, Variant(y));
                sync_local(cs_slot, Variant(cs));
                if (error_state.has_error && !try_recover_error(Variant(), false)) {
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_vector_uniform_rect_grid_loop, OP_VECTOR_UNIFORM_RECT_GRID_LOOP): {
                if (vm.ip + 23 >= code_size) { success = false; goto cleanup; }
                uint8_t cs_slot = code[vm.ip++];
                auto read_i32 = [&]() -> int32_t {
                    int32_t v = (int32_t)((uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24));
                    vm.ip += 4;
                    return v;
                };
                auto read_f32_local = [&]() -> float {
                    union { float f; uint32_t u; } conv;
                    conv.u = (uint32_t)code[vm.ip]
                            | ((uint32_t)code[vm.ip + 1] << 8)
                            | ((uint32_t)code[vm.ip + 2] << 16)
                            | ((uint32_t)code[vm.ip + 3] << 24);
                    vm.ip += 4;
                    return conv.f;
                };
                int32_t cols = read_i32();
                int32_t cell = read_i32();
                float w = read_f32_local();
                float h = read_f32_local();
                int color_idx = read_const_index();
                if (color_idx < 0 || color_idx >= chunk->constants.size()) { success = false; goto cleanup; }
                uint8_t filled = code[vm.ip++];
                int32_t cs_add = read_i32();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                int64_t cs = to_int(read_local(cs_slot));
                cs = run_vector_uniform_rect_grid_loop(count, cs, cols, cell, w, h,
                        (Color)chunk->constants[color_idx], filled != 0, cs_add);
                sync_local(cs_slot, Variant(cs));
                break;
            }
            VG_CASE(vg_op_call, OP_CALL): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count)) { success = false; goto cleanup; }
                // Part Z: pop the arguments into a C++-stack SBO buffer instead of a
                // godot Array.  For a resolved user-Sub call — the hot path in call-
                // heavy code — the args go straight to call_internal's Variant* fast
                // overload and the godot Array is NEVER built, eliminating its per-
                // call heap lifecycle (Array() ArrayPrivate alloc + CowData<Variant>
                // resize + Memory::alloc_static + _copy_on_write + ~CowData were ~6%
                // of call-heavy runtime).  The two COLD dispatch paths (builtin/
                // special cascade, and the variable/lambda/engine fallback) each
                // materialize a real Array from this buffer locally, on demand.  A
                // small inline array covers the common arity; >8 args spill to heap.
                constexpr int OPCALL_INLINE_ARGS = 8;
                // Elements are move-constructed straight out of the operand
                // stack (byte swaps), then the stack is trimmed once: no
                // per-slot engine new_nil/destroy for the inline capacity and
                // no per-argument pop_back.
                vgfast::VariantBuf<OPCALL_INLINE_ARGS> _opcall_args(arg_count);
                Variant* args_ptr = _opcall_args.ptr;
                {
                    const size_t _first = vm.stack.size() - (size_t)arg_count;
                    for (int i = 0; i < arg_count; i++) {
                        _opcall_args.construct_move(i, std::move(vm.stack[_first + (size_t)i]));
                    }
                    vm.stack.resize(_first);
                    if (stack_profile_enabled) {
                        stack_profile_sample.pop_count += arg_count;
                    }
                }
                // Part K: reference the method name straight from the per-constant
                // member cache instead of rebuilding it (Variant copy + String ctor,
                // 2 refcount ops) on every call.  primary_string is initialised once
                // per distinct constant and the name at this site is immutable.
                static const String _vg_empty_method_name;
                const String &method = (name_idx >= 0 && name_idx < chunk->constants.size())
                    ? ensure_member_cache_entry(name_idx).primary_string
                    : _vg_empty_method_name;
				if (!_last_byref_captures.is_empty()) _last_byref_captures.clear();

                // ── Draw builtin fast path (perf) ──
                if (name_idx >= 0 && name_idx < chunk->constants.size()) {
                    MemberNameCacheEntry &_mc = ensure_member_cache_entry(name_idx);
                    if (_mc.draw_kind != 0) {
                        bool _draw_found = false;
                        if (dispatch_draw_kind(_mc.draw_kind, args_ptr, arg_count, _draw_found) && _draw_found) {
                            push_value(Variant());
                            break;
                        }
                    }
                    // VB6 Array(a, b, c): same result as the special-case
                    // cascade below, reached without the builtin strcmp walk.
                    // The builtin cascade has no "Array" entry, so this is the
                    // only handler that can claim the name.
                    if (_mc.is_array_ctor) {
                        Array literal;
                        literal.resize(arg_count);
                        // Inline payloads are copied raw into the fresh (NIL) slots;
                        // everything else goes through the engine copy.
                        for (int _ai = 0; _ai < arg_count; _ai++) vgfast::assign(literal[_ai], args_ptr[_ai]);
                        push_value(literal);
                        break;
                    }
                    // VarType(x): same codes as the builtin cascade entry.
                    if (_mc.is_vartype && arg_count == 1) {
                        push_value(VisualGasicBuiltins::vb6_var_type(args_ptr[0]));
                        break;
                    }
                    // Min/Max/Int/Fix/LerpF: inline copies of the cascade entries
                    // (same arity guards, same coercions).  The builtin cascade
                    // runs before user-Sub resolution, so claiming them here
                    // preserves the existing precedence.
                    if (_mc.pure_builtin != MemberNameCacheEntry::PB_NONE) {
                        bool _pb_done = true;
                        switch (_mc.pure_builtin) {
                            case MemberNameCacheEntry::PB_MIN:
                                if (arg_count == 2) { double a = (double)args_ptr[0]; double b = (double)args_ptr[1]; push_value(a < b ? a : b); }
                                else _pb_done = false;
                                break;
                            case MemberNameCacheEntry::PB_MAX:
                                if (arg_count == 2) { double a = (double)args_ptr[0]; double b = (double)args_ptr[1]; push_value(a > b ? a : b); }
                                else _pb_done = false;
                                break;
                            case MemberNameCacheEntry::PB_INT:
                                if (arg_count == 1) {
                                    if (vgfast::vtype(args_ptr[0]) == Variant::INT) push_value((int64_t)args_ptr[0]);
                                    else push_value((int64_t)floor((double)args_ptr[0]));
                                } else _pb_done = false;
                                break;
                            case MemberNameCacheEntry::PB_FIX:
                                if (arg_count == 1) { double v = (double)args_ptr[0]; push_value(v < 0 ? ceil(v) : floor(v)); }
                                else _pb_done = false;
                                break;
                            case MemberNameCacheEntry::PB_LERPF:
                                if (arg_count == 3) { double a = args_ptr[0]; double b = args_ptr[1]; double t = args_ptr[2]; push_value(Math::lerp(a, b, t)); }
                                else _pb_done = false;
                                break;
                            case MemberNameCacheEntry::PB_TO_I64:
                                if (arg_count == 1) push_value(vb_to_integer(args_ptr[0]));
                                else _pb_done = false;
                                break;
                            default:
                                _pb_done = false;
                                break;
                        }
                        if (_pb_done) break;
                    }
                }
#ifndef VG_WEB_BUILD
                {
                    if (!_t3_cached) {
                        if (!vm.jit3) vm.jit3 = &vgjit3::thread_jit3();
                        _t3_cached = static_cast<vgjit3::Tier3 *>(vm.jit3);
                    }
                    vgjit3::Tier3& t3 = *_t3_cached;
                    if (t3.enabled() && func && !vgfast::str_empty(method)) {
                        std::string caller_name(func->name.utf8().get_data());
                        std::string callee_name(method.utf8().get_data());
                        if (!caller_name.empty() && !callee_name.empty()) {
                            t3.record_call(caller_name, callee_name);
                        }
                    }
                }
#endif

                bool handled = false;
                Variant call_ret;

                // Array/dictionary variables shadow builtins such as Keys() and
                // Values(). The AST walker already does this; bytecode OP_CALL
                // used to run the builtin first, so `Const KEYS = {...}` then
                // `KEYS(KEY_P)` returned Keys(KEY_P) → empty Array.
                // A module Function still wins over a same-named Const/array
                // unless this procedure declares that name (`Const FRIENDLY`
                // and `Function friendly` are the same VB identifier).
                bool _vg_call_local_indexing = false;
                if (arg_count >= 1 && !vgfast::str_empty(method) &&
                        !procedure_call_preferred(method)) {
                    Variant idx_var;
                    bool have_idx_var = false;
                    if (variables.has(method)) {
                        idx_var = variables[method];
                        have_idx_var = true;
                    } else {
                        Array vkeys = variables.keys();
                        for (int ki = 0; ki < vkeys.size(); ki++) {
                            String k = vkeys[ki];
                            if (k.nocasecmp_to(method) == 0) {
                                idx_var = variables[k];
                                have_idx_var = true;
                                break;
                            }
                        }
                    }
                    if (!have_idx_var) {
                        for (int li = 0; li < chunk->local_names.size() && li < locals.size(); li++) {
                            if (chunk->local_names[li].nocasecmp_to(method) == 0) {
                                idx_var = locals[li];
                                have_idx_var = true;
                                break;
                            }
                        }
                    }
                    if (have_idx_var) {
                        const Variant::Type it = vgfast::vtype(idx_var);
                        _vg_call_local_indexing = it == Variant::ARRAY || it == Variant::DICTIONARY ||
                                (it >= Variant::PACKED_BYTE_ARRAY && it <= Variant::PACKED_COLOR_ARRAY);
                    }
                }

                // ── Part B: skip the builtin + special-case cascades for calls
                // already resolved as user Subs (perf) ──
                // call_internal() — and therefore a _call_resolution_cache entry
                // for this (name, arg count) — is reached ONLY when BOTH cascades
                // below returned handled=false.  Both cascades are pure functions
                // of (method name, arg count): call_builtin_expr_evaluated() sets
                // r_handled solely on name + args.size() (verified: never on arg
                // type/value), and the special cascade matches on name alone.  So
                // a cached "resolved user Sub" entry proves both cascades will miss
                // again for this exact (name, arg count) — skip them and dispatch
                // straight to call_internal().  This removes the 449-entry builtin
                // strcmp cascade plus its per-call lowercase/utf8 setup (10.30% of
                // total C64-emulator runtime, per perf) from every hot user-Sub
                // call.  The key format matches call_internal()'s own _res_key.
                // ── Per-call-site resolution memo (Part H, this session) ──
                // to_lower() + the "name#argcount" concat + the two HashMap
                // string-key probes below ran on EVERY call and were ~25% of total
                // runtime (perf: String::to_lower 12.7%, operator+/String ctor
                // ~13%).  The call target at a given bytecode site (constant index
                // name_idx + arg_count) is IMMUTABLE, so memoize the decision in the
                // per-constant member_name_cache (Part F vehicle — local to this
                // execute_bytecode run, so it persists across a hot loop's repeated
                // calls to the same helper).  On a memo hit we do ZERO string work.
                // Lazily computed (cache miss / cascade only).  Held in OptString
                // slots: two default-constructed Strings were two engine
                // constructor + two destructor calls on EVERY memo-hit call.
                vgfast::OptString _method_lower_slot;
                vgfast::OptString _pc_res_key_slot;
                auto _compute_call_keys = [&]() {
                    _method_lower_slot.set_move(method.to_lower());
                    _pc_res_key_slot.set_move(_method_lower_slot.get() + "#" + String::num_int64(arg_count));
                };
                bool _pb_known_user_sub = false;
                bool _pc_engine_call = false;   // Part C: cached deep-fallback call (statement builtin / owner method)
				bool _pc_owner_call = false;
				auto cache_owner_call = [&](const StringName &resolved_name) {
					if (current_object_id == -1 && name_idx >= 0 && name_idx < chunk->constants.size()) {
						MemberNameCacheEntry &entry = ensure_member_cache_entry(name_idx);
						entry.owner_call_name = resolved_name;
						entry.call_disp = 2;
						entry.call_argc = arg_count;
						entry.owner_draw_line = resolved_name == StringName("draw_line") &&
								!script->_has_method(resolved_name);
					}
				};
                const CallResolutionCacheEntry* _pc_pre_resolved = nullptr;   // Part I: threaded into call_internal on a hit
                {
                    const bool _cc_ok = (name_idx >= 0 && name_idx < (*member_name_cache_ptr).size());
                    MemberNameCacheEntry *_cc = _cc_ok ? &(*member_name_cache_ptr).write[name_idx] : nullptr;
                    if (_cc && _cc->call_disp >= 0 && _cc->call_argc == (int)arg_count) {
                        // Memoized decision for this immutable site: no to_lower,
                        // no concat, no hashmap probe.
                        if (_cc->call_disp == 0) {
                            _pb_known_user_sub = true;
                            _pc_pre_resolved = &_cc->call_res;   // Part I: skip call_internal's re-resolution
                        } else if (_cc->call_disp == 1 && current_object_id == -1) {
                            _pc_engine_call = true;
						} else if (_cc->call_disp == 2 && current_object_id == -1) {
							_pc_engine_call = true;
							_pc_owner_call = true;
                        }
                    } else {
                        _compute_call_keys();
                        const String &_pc_res_key = _pc_res_key_slot.get();
                        if (_call_resolution_cache.has(_pc_res_key)) {
                            const CallResolutionCacheEntry &_pb_cached = _call_resolution_cache[_pc_res_key];
                            if (_pb_cached.resolved) {
                                _pb_known_user_sub = true;
                                if (_cc) _cc->call_res = _pb_cached;   // Part I: cache full resolution for threading
                            }
                        }
                        // Part C: (name, arg count) pairs proven to resolve only at
                        // the deep fallback — statement/drawing builtins
                        // (SetImagePixel, BlitImage, …) or owner-node methods — skip
                        // the builtin-expr cascade + the variables.keys() scan below.
                        // Same determinism argument as Part B: both cascades are pure
                        // functions of (name, arg count), so a proven resolution
                        // repeats.  Restricted to module-level scope so in-class
                        // sibling-method resolution in call_internal() is unaffected.
                        if (!_pb_known_user_sub && current_object_id == -1 &&
                            _engine_call_cache.has(_pc_res_key)) {
                            _pc_engine_call = true;
                        }
                        // Record the immutable decision for subsequent calls here.
                        // Left at -1 when neither cache resolved yet (they populate
                        // after the first real dispatch) so the next call re-probes.
                        if (_cc) {
                            if (_pb_known_user_sub) { _cc->call_disp = 0; _cc->call_argc = (int)arg_count; _pc_pre_resolved = &_cc->call_res; }
                            else if (_pc_engine_call) { _cc->call_disp = 1; _cc->call_argc = (int)arg_count; }
                        }
                    }
                    // The cascade path (both flags false) still needs the lowered
                    // name for the special-name gate + the key for the engine-cache
                    // insert; compute them if the memo hit skipped that above.
                    if (!_pb_known_user_sub && !_pc_engine_call && !_pc_res_key_slot.engaged()) {
                        _compute_call_keys();
                    }
                }

                // Return <constant> with no parameters and no global writes is
                // the constant. The next trip through the lean loop pushes it
                // without building a frame. A debugger or a profiler still
                // enters the function (inline_calls_ok is false there).
                if (_pb_known_user_sub && arg_count == 0 && inline_calls_ok &&
                        _pc_pre_resolved && _pc_pre_resolved->chunk_for_locals &&
                        _pc_pre_resolved->func && _pc_pre_resolved->owning_module_index < 0 &&
                        current_object_id == -1 && name_idx >= 0) {
                    MemberNameCacheEntry &ent = ensure_member_cache_entry(name_idx);
                    if (ent.leaf_kind == 0) {
                        Variant leaf;
                        if (vg_chunk_leaf_const(_pc_pre_resolved->chunk_for_locals, _pc_pre_resolved->func, leaf)) {
                            const Variant::Type lt = vgfast::vtype(leaf);
                            if (lt == Variant::INT) {
                                ent.leaf_kind = 2;
                                ent.leaf_i64 = vgfast::vint(leaf);
                            } else if (lt == Variant::FLOAT) {
                                ent.leaf_kind = 3;
                                ent.leaf_f64 = vgfast::vfloat(leaf);
                            } else if (lt == Variant::BOOL) {
                                ent.leaf_kind = 4;
                                ent.leaf_i64 = (bool)leaf ? 1 : 0;
                            } else if (lt == Variant::NIL) {
                                ent.leaf_kind = 5;
                            } else {
                                ent.leaf_kind = 1;
                            }
                        } else {
                            ent.leaf_kind = 1;
                        }
                    }
                    if (ent.leaf_kind >= 2) {
                        if (ent.leaf_kind == 2) push_value(ent.leaf_i64);
                        else if (ent.leaf_kind == 3) push_value(ent.leaf_f64);
                        else if (ent.leaf_kind == 4) push_value(ent.leaf_i64 != 0);
                        else push_value(Variant());
                        break;
                    }
                }

                // The same gate as the constant Return above. The lean loop
                // applies the add on later calls; this call still enters the
                // Sub, which is what classifies it.
                if (_pb_known_user_sub && arg_count == 1 && inline_calls_ok &&
                        _pc_pre_resolved && _pc_pre_resolved->chunk_for_locals &&
                        _pc_pre_resolved->func && _pc_pre_resolved->owning_module_index < 0 &&
                        current_object_id == -1 && name_idx >= 0 && !needs_var_sync &&
                        !vg_evidence_recording() && !whenever_evaluating) {
                    BytecodeChunk *ga_chunk = _pc_pre_resolved->chunk_for_locals;
                    SubDefinition *ga_func = _pc_pre_resolved->func;
                    MemberNameCacheEntry &ent = ensure_member_cache_entry(name_idx);
                    if (ent.gadd_kind == 0) {
                        const VgGlobalAddShape ga = vg_chunk_global_add(ga_chunk, ga_func);
                        if (ga.kind >= 2 && ga.const_idx >= 0 && ga.const_idx < ga_chunk->constants.size()) {
                            const StringName key = String(ga_chunk->constants[ga.const_idx]);
                            if (variables.has(key)) {
                                ent.gadd_ptr = &variables[key];
                                ent.gadd_gen = variables.generation;
                                ent.gadd_kind = ga.kind;
                                ent.gadd_arg_left = ga.arg_left;
                                ent.gadd_coerce = ga_chunk->fast_param_coerce[0];
                                ent.gadd_to_f64 = ga.to_f64;
                                ent.gadd_const = ga.const_idx;
                            } else {
                                ent.gadd_kind = 1;
                            }
                        } else {
                            ent.gadd_kind = 1;
                        }
                    } else if (ent.gadd_kind >= 2 &&
                            (ent.gadd_ptr == nullptr || ent.gadd_gen != variables.generation) &&
                            ent.gadd_const >= 0 && ent.gadd_const < ga_chunk->constants.size()) {
                        const StringName key = String(ga_chunk->constants[ent.gadd_const]);
                        if (variables.has(key)) {
                            ent.gadd_ptr = &variables[key];
                            ent.gadd_gen = variables.generation;
                        } else {
                            ent.gadd_ptr = nullptr;
                        }
                    }
                }

                // Same gate as the add above, for any argument count. The
                // lean loop applies the body on later calls. This call still
                // enters the Sub.
                if (_pb_known_user_sub && arg_count >= 1 && arg_count <= 8 && inline_calls_ok &&
                        _pc_pre_resolved && _pc_pre_resolved->chunk_for_locals &&
                        _pc_pre_resolved->func && _pc_pre_resolved->owning_module_index < 0 &&
                        _pc_pre_resolved->func->parameters.size() == arg_count &&
                        current_object_id == -1 && name_idx >= 0 && !needs_var_sync &&
                        !vg_evidence_recording() && !whenever_evaluating) {
                    MemberNameCacheEntry &ent = ensure_member_cache_entry(name_idx);
                    if (ent.bref_kind == 0) {
                        BytecodeChunk *br_chunk = _pc_pre_resolved->chunk_for_locals;
                        SubDefinition *br_func = _pc_pre_resolved->func;
                        if (vg_chunk_byref_scalar(br_chunk, br_func)) {
                            ent.bref_chunk = br_chunk;
                            ent.bref_func = br_func;
                            ent.bref_kind = 2;
                        } else {
                            ent.bref_kind = 1;
                        }
                    }
                }

                // A Function, so the ByRef Sub check above does not claim it.
                // Later calls leave the Return value on the stack. This call
                // still enters the Function. Len(global) resolves the module
                // pointers here and again when variables.generation moves.
                if (_pb_known_user_sub && arg_count >= 1 && arg_count <= 8 && inline_calls_ok &&
                        _pc_pre_resolved && _pc_pre_resolved->chunk_for_locals &&
                        _pc_pre_resolved->func && _pc_pre_resolved->owning_module_index < 0 &&
                        _pc_pre_resolved->func->parameters.size() == arg_count &&
                        current_object_id == -1 && name_idx >= 0 && !needs_var_sync &&
                        !vg_evidence_recording() && !whenever_evaluating) {
                    MemberNameCacheEntry &ent = ensure_member_cache_entry(name_idx);
                    BytecodeChunk *nr_chunk = _pc_pre_resolved->chunk_for_locals;
                    SubDefinition *nr_func = _pc_pre_resolved->func;
                    if (ent.nret_kind == 0) {
                        const VgNretShape nr = vg_chunk_nret(nr_chunk, nr_func);
                        if (nr.ok) {
                            ent.nret_chunk = nr_chunk;
                            ent.nret_func = nr_func;
                            ent.nret_ng = (int8_t)nr.ng;
                            bool all = true;
                            for (int g = 0; g < nr.ng; g++) {
                                ent.nret_gconst[g] = nr.gconst[g];
                                ent.nret_gptr[g] = nullptr;
                                if (nr.gconst[g] < 0 || nr.gconst[g] >= nr_chunk->constants.size()) {
                                    all = false;
                                    continue;
                                }
                                const StringName key = String(nr_chunk->constants[nr.gconst[g]]);
                                if (variables.has(key)) {
                                    ent.nret_gptr[g] = &variables[key];
                                } else {
                                    all = false;
                                }
                            }
                            for (int g = nr.ng; g < 4; g++) {
                                ent.nret_gconst[g] = -1;
                                ent.nret_gptr[g] = nullptr;
                            }
                            if (all) {
                                ent.nret_ggen = variables.generation;
                                ent.nret_kind = 2;
                            } else {
                                ent.nret_kind = 1;
                            }
                        } else {
                            ent.nret_kind = 1;
                        }
                    } else if (ent.nret_kind >= 2 && ent.nret_ng > 0 &&
                            (ent.nret_ggen != variables.generation || ent.nret_gptr[0] == nullptr)) {
                        bool all = true;
                        for (int g = 0; g < ent.nret_ng; g++) {
                            ent.nret_gptr[g] = nullptr;
                            if (ent.nret_gconst[g] < 0 ||
                                    ent.nret_gconst[g] >= nr_chunk->constants.size()) {
                                all = false;
                                continue;
                            }
                            const StringName key = String(nr_chunk->constants[ent.nret_gconst[g]]);
                            if (variables.has(key)) {
                                ent.nret_gptr[g] = &variables[key];
                            } else {
                                all = false;
                            }
                        }
                        if (all) {
                            ent.nret_ggen = variables.generation;
                        }
                    }
                }

                if (!_vg_call_local_indexing && !_pb_known_user_sub && !_pc_engine_call) {
                // Cold path: materialize a real godot Array from the SBO buffer for
                // the builtin-expr + special-case cascade below (they take Array).
                Array args;
                args.resize(arg_count);
                for (int _ai = 0; _ai < arg_count; _ai++) args[_ai] = args_ptr[_ai];
                call_ret = VisualGasicBuiltins::call_builtin_expr_evaluated(this, method, args, handled);

                // ── Special-case engine-method cascade gate (perf) ──
                // The ~17 checks below (Array/GetNode/Vector2/Load/CreateTween/
                // IsOnFloor/IsOnWall/MoveAndSlide/SetVelocity/GetCollisionCount/
                // GetAxis/IsAction*/Connect/Sleep/Kill) each construct a String
                // from a literal, do a case-insensitive compare, then destruct.
                // A normal user-Sub call — the hot path in call-heavy code
                // (emulators, interpreters, recursive algorithms) — matches NONE
                // of them, yet paid all 17 String-construct+compare+destruct ops
                // on EVERY call (16.35% of total C64-emulator runtime, per perf).
                // Gate the whole cascade behind one lowercased-name HashSet
                // lookup so user-Sub calls skip it entirely.  Semantically
                // identical: the inner nocasecmp_to checks are only reachable
                // when the name IS one of these special names, and only one can
                // ever match a given name.  C++11 guarantees the function-local
                // static is initialised exactly once, thread-safely (matters for
                // Parallel-For worker threads that reach this OP_CALL).
                static const HashSet<String> _vg_special_call_names = []() {
                    HashSet<String> s;
                    const char *names[] = {
                        "array", "getnode", "vector2", "vector2i", "vector3i", "vector4i", "rect2i",
                        "load", "createtween",
                        "isonfloor", "isonwall", "moveandslide", "setvelocity",
                        "getcollisioncount", "getaxis", "isactionpressed",
                        "isactionjustpressed", "isactionjustreleased", "connect",
                        "sleep", "kill"
                    };
                    for (const char *n : names) s.insert(String(n));
                    return s;
                }();
                if (!handled && _vg_special_call_names.has(_method_lower_slot.get())) {

                // VB6 Array() — build a Godot Array from the arguments
                if (!handled && method.nocasecmp_to("Array") == 0) {
                    call_ret = args;   // args is already a Godot Array of the evaluated arguments
                    handled = true;
                }

                // GetNode("path") — Godot node path lookup (bytecode path)
                if (!handled && method.nocasecmp_to("GetNode") == 0 && args.size() == 1) {
                    String path = args[0];
                    Node *resolve_from = nullptr;
                    if (owner) {
                        resolve_from = Object::cast_to<Node>(owner);
                    }
                    if (resolve_from && resolve_from->is_inside_tree()) {
                        call_ret = resolve_from->get_node_or_null(NodePath(path));
                    } else {
                        call_ret = Variant();
                    }
                    handled = true;
                }

                // Vector2(x, y) — convenience constructor
                if (!handled && method.nocasecmp_to("Vector2") == 0 && args.size() == 2) {
                    call_ret = Vector2(args[0], args[1]);
                    handled = true;
                }

                // Vector2i(x, y) — integer vector constructor
                if (!handled && method.nocasecmp_to("Vector2i") == 0 && args.size() == 2) {
                    call_ret = Vector2i((int)args[0], (int)args[1]);
                    handled = true;
                }

                // Vector3i(x, y, z) — integer 3D vector constructor
                if (!handled && method.nocasecmp_to("Vector3i") == 0 && args.size() == 3) {
                    call_ret = Vector3i((int)args[0], (int)args[1], (int)args[2]);
                    handled = true;
                }

                // Vector4i(x, y, z, w) — integer 4D vector constructor
                if (!handled && method.nocasecmp_to("Vector4i") == 0 && args.size() == 4) {
                    call_ret = Vector4i((int)args[0], (int)args[1], (int)args[2], (int)args[3]);
                    handled = true;
                }

                // Rect2i(x, y, width, height) — integer rectangle constructor
                if (!handled && method.nocasecmp_to("Rect2i") == 0 && args.size() == 4) {
                    call_ret = Rect2i((int)args[0], (int)args[1], (int)args[2], (int)args[3]);
                    handled = true;
                }

                // Load("path") — load a resource (PackedScene, Texture, etc.)
                if (!handled && method.nocasecmp_to("Load") == 0 && args.size() == 1) {
                    call_ret = ResourceLoader::get_singleton()->load(args[0]);
                    handled = true;
                }

                // CreateTween() — create a Tween on the owner node
                if (!handled && method.nocasecmp_to("CreateTween") == 0 && args.size() == 0) {
                    if (owner) {
                        Node *n = Object::cast_to<Node>(owner);
                        if (n) {
                            call_ret = n->create_tween();
                        } else {
                            call_ret = Variant();
                        }
                    } else {
                        call_ret = Variant();
                    }
                    handled = true;
                }

                // IsOnFloor(body) — CharacterBody2D/3D floor check
                if (!handled && method.nocasecmp_to("IsOnFloor") == 0 && args.size() == 1) {
                    Object *o = args[0];
                    if (o) {
                        CharacterBody2D *cb2 = Object::cast_to<CharacterBody2D>(o);
                        if (cb2) { call_ret = cb2->is_on_floor(); }
                        else {
                            CharacterBody3D *cb3 = Object::cast_to<CharacterBody3D>(o);
                            if (cb3) { call_ret = cb3->is_on_floor(); }
                            else { call_ret = false; }
                        }
                    } else { call_ret = false; }
                    handled = true;
                }

                // IsOnWall(body) — CharacterBody2D/3D wall check
                if (!handled && method.nocasecmp_to("IsOnWall") == 0 && args.size() == 1) {
                    Object *o = args[0];
                    if (o) {
                        CharacterBody2D *cb2 = Object::cast_to<CharacterBody2D>(o);
                        if (cb2) { call_ret = cb2->is_on_wall(); }
                        else {
                            CharacterBody3D *cb3 = Object::cast_to<CharacterBody3D>(o);
                            if (cb3) { call_ret = cb3->is_on_wall(); }
                            else { call_ret = false; }
                        }
                    } else { call_ret = false; }
                    handled = true;
                }

                // MoveAndSlide(body) — CharacterBody2D/3D move and slide
                if (!handled && method.nocasecmp_to("MoveAndSlide") == 0 && args.size() >= 1) {
                    Object *o = args[0];
                    if (o) {
                        CharacterBody2D *cb2 = Object::cast_to<CharacterBody2D>(o);
                        if (cb2) { cb2->move_and_slide(); }
                        else {
                            CharacterBody3D *cb3 = Object::cast_to<CharacterBody3D>(o);
                            if (cb3) { cb3->move_and_slide(); }
                        }
                    }
                    call_ret = Variant();
                    handled = true;
                }

                // SetVelocity(body, x, y [, z]) — set velocity on CharacterBody/RigidBody 2D/3D
                if (!handled && method.nocasecmp_to("SetVelocity") == 0 && args.size() >= 3) {
                    Object *o = args[0];
                    if (o) {
                        double x = args[1];
                        double y = args[2];
                        if (o->is_class("CharacterBody2D")) {
                            Object::cast_to<CharacterBody2D>(o)->set_velocity(Vector2(x, y));
                        } else if (o->is_class("CharacterBody3D")) {
                            double z = (args.size() >= 4) ? (double)args[3] : 0.0;
                            Object::cast_to<CharacterBody3D>(o)->set_velocity(Vector3(x, y, z));
                        } else if (o->is_class("RigidBody2D")) {
                            Object::cast_to<RigidBody2D>(o)->set_linear_velocity(Vector2(x, y));
                        } else if (o->is_class("RigidBody3D")) {
                            double z = (args.size() >= 4) ? (double)args[3] : 0.0;
                            Object::cast_to<RigidBody3D>(o)->set_linear_velocity(Vector3(x, y, z));
                        }
                    }
                    call_ret = Variant();
                    handled = true;
                }

                // GetCollisionCount(body) — CharacterBody2D/3D slide collision count
                if (!handled && method.nocasecmp_to("GetCollisionCount") == 0 && args.size() == 1) {
                    Object *o = args[0];
                    if (o) {
                        CharacterBody2D *cb2 = Object::cast_to<CharacterBody2D>(o);
                        if (cb2) { call_ret = cb2->get_slide_collision_count(); }
                        else {
                            CharacterBody3D *cb3 = Object::cast_to<CharacterBody3D>(o);
                            if (cb3) { call_ret = cb3->get_slide_collision_count(); }
                            else { call_ret = (int64_t)0; }
                        }
                    } else { call_ret = (int64_t)0; }
                    handled = true;
                }

                // GetAxis("negative", "positive") — Input axis
                if (!handled && method.nocasecmp_to("GetAxis") == 0 && args.size() == 2) {
                    call_ret = Input::get_singleton()->get_axis(args[0], args[1]);
                    handled = true;
                }

                // IsActionPressed / IsActionJustPressed / IsActionJustReleased
                if (!handled && method.nocasecmp_to("IsActionPressed") == 0 && args.size() == 1) {
                    call_ret = Input::get_singleton()->is_action_pressed(String(args[0]));
                    handled = true;
                }
                if (!handled && method.nocasecmp_to("IsActionJustPressed") == 0 && args.size() == 1) {
                    call_ret = Input::get_singleton()->is_action_just_pressed(String(args[0]));
                    handled = true;
                }
                if (!handled && method.nocasecmp_to("IsActionJustReleased") == 0 && args.size() == 1) {
                    call_ret = Input::get_singleton()->is_action_just_released(String(args[0]));
                    handled = true;
                }

                // Connect / Disconnect — bound args + lambda handlers (see vg_connect.cpp).
                if (!handled && method.nocasecmp_to("Connect") == 0 && args.size() >= 2) {
                    call_ret = VisualGasicConnect::builtin_connect(this, args);
                    handled = true;
                }
                if (!handled && method.nocasecmp_to("Disconnect") == 0 && args.size() >= 2) {
                    call_ret = VisualGasicConnect::builtin_disconnect(this, args);
                    handled = true;
                }

                // Sleep(ms) — block the calling thread for N milliseconds.
                // Mirror the AST interpreter handler (execute.inc ~1006).
                if (!handled && method.nocasecmp_to("Sleep") == 0 && args.size() == 1) {
                    int ms = (int)(int64_t)args[0];
                    if (ms > 0) OS::get_singleton()->delay_msec(ms);
                    call_ret = Variant();
                    handled = true;
                }

                if (!handled && method.nocasecmp_to("Kill") == 0 && args.size() == 1) {
					file_kill(args[0]);
                    call_ret = Variant();
                    handled = true;
                }

                }  // end special-case engine-method cascade gate

                }  // end Part B: skip builtin+special cascades for cached user Subs

                // ── In-VM inline call (see inline_frame_push above) ──
                // Only a site already resolved to a module-level user Sub with
                // a compiled fast_params body, at module scope, in the host
                // script, with no observer that reads per-call C++ state
                // (debugger hook, evidence recorder, Whenever evaluation,
                // Declare'd externs that could shadow the name, Tier 3 call
                // graph).  The Tier 2 JIT keeps precedence: a body it has not
                // tried yet still goes through call_internal so it can get hot.
                if (!handled && _pb_known_user_sub && _pc_pre_resolved && inline_calls_ok &&
                        _pc_pre_resolved->func && _pc_pre_resolved->chunk_for_locals &&
                        _pc_pre_resolved->owning_module_index < 0 &&
                        current_object_id == -1 && !needs_var_sync &&
                        vgfast::str_empty(debug_bc_source_file) &&
                        !vg_evidence_recording() && !whenever_evaluating &&
                        declared_functions.is_empty() &&
                        !VisualGasicLanguage::is_debug_hook_active()) {
                    BytecodeChunk *_ic_chunk = _pc_pre_resolved->chunk_for_locals;
                    SubDefinition *_ic_func = _pc_pre_resolved->func;
                    bool _ic_ok = vg_chunk_inline_eligible(_ic_chunk, _ic_func);
#ifndef VG_WEB_BUILD
                    if (_ic_ok && _t3_cached && _t3_cached->enabled()) _ic_ok = false;
#endif
#if VG_JIT_NATIVE
                    if (_ic_ok) {
                        if (!vm.jit2) vm.jit2 = &vgjit2::thread_jit();
                        _ic_ok = static_cast<vgjit2::Tier2 *>(vm.jit2)->settled_not_native(_ic_chunk);
                    }
#endif
                    if (_ic_ok && inline_frame_push(_ic_chunk, _ic_func, args_ptr, arg_count)) {
                        break;   // the callee's first opcode dispatches next
                    }
                }

                if (!handled) {
                    bool found = false;
                    if (!_pc_engine_call && !_vg_call_local_indexing) {
                        // Statement calls emit OP_POP and stay fire-and-forget so
                        // overlapping Await Subs can run together. Expression calls
                        // wait for an awaiting Function and receive its result.
                        await_call_must_join = !(vm.ip < code_size && code[vm.ip] == OP_POP);
                        call_ret = call_internal(method, args_ptr, arg_count, found, _pc_pre_resolved, &vm);
                        await_call_must_join = true;
                    }
                    if (!found) {
                        // Cold path: materialize a real godot Array from the SBO
                        // buffer for the variable-index / lambda / dispatch_builtin /
                        // owner->callv fallbacks below (they all take an Array).
                        Array args;
                        args.resize(arg_count);
                        for (int _ai = 0; _ai < arg_count; _ai++) args[_ai] = args_ptr[_ai];
                        // Check if this is a variable used as array/dict index or lambda
                        // (matches AST interpreter's CallExpression → variable fallback).
                        // Must search BOTH the variables[] dict AND the local slot
                        // array, because the fast-path (needs_var_sync==false) does
                        // NOT sync locals into variables[].
                        Variant v;
                        bool have_var = false;
                        if (variables.has(method)) {
                            v = variables[method];
                            have_var = true;
                        }
                        // Case-insensitive fallback: VB identifiers are
                        // case-insensitive, but Dictionary keys are not.
                        // Part C: skip this O(n) variables.keys() scan for names
                        // already proven to be deep-fallback engine/statement calls.
                        if (!have_var && !_pc_engine_call) {
                            Array keys = variables.keys();
                            for (int ki = 0; ki < keys.size(); ki++) {
                                String k = keys[ki];
                                if (k.nocasecmp_to(method) == 0) {
                                    v = variables[k];
                                    have_var = true;
                                    break;
                                }
                            }
                        }
                        if (!have_var) {
                            for (int li = 0; li < chunk->local_names.size() && li < locals.size(); li++) {
                                if (chunk->local_names[li].nocasecmp_to(method) == 0) {
                                    v = locals[li];
                                    have_var = true;
                                    break;
                                }
                            }
                        }
                        if (have_var) {
                            if (vgfast::vtype(v) == Variant::ARRAY) {
                                // Array indexing: arr(idx) → arr[idx]
                                Variant current = v;
                                bool fail = false;
                                for (int ai = 0; ai < args.size(); ai++) {
                                    if (vgfast::vtype(current) != Variant::ARRAY) {
                                        fail = true;
                                        break;
                                    }
                                    Array arr = current;
                                    int idx = args[ai];
                                    if (idx >= 0 && idx < arr.size()) {
                                        current = arr[idx];
                                    } else {
                                        raise_error("Subscript out of range", 9);
                                        if (try_recover_error(Variant())) {
                                            current = Variant();
                                            fail = true;
                                        } else {
                                            success = false;
                                            goto cleanup;
                                        }
                                    }
                                }
                                if (!fail) {
                                    call_ret = current;
                                    found = true;
                                }
                            } else if (vgfast::vtype(v) == Variant::DICTIONARY) {
                                Dictionary d = v;
                                if (d.has("__vg_lambda") && (bool)d["__vg_lambda"]) {
                                    call_ret = invoke_lambda(d, args);
                                    found = true;
                                } else if (args.size() == 1) {
                                    // Dictionary indexing: dict(key) → dict[key]
                                    call_ret = d.get(vg_dictionary_key(args[0]), Variant());
                                    found = true;
                                }
                            } else if (vgfast::vtype(v) >= Variant::PACKED_BYTE_ARRAY && vgfast::vtype(v) <= Variant::PACKED_COLOR_ARRAY) {
                                // Packed array indexing
                                if (args.size() == 1) {
                                    int idx = args[0];
                                    bool valid = false;
                                    bool oob = false;
                                    Variant res = v.get_indexed(idx, valid, oob);
                                    if (oob) {
                                        raise_error("Subscript out of range", 9);
                                        if (!try_recover_error(Variant())) {
                                            success = false;
                                            goto cleanup;
                                        }
                                    } else if (valid) {
                                        call_ret = res;
                                        found = true;
                                    }
                                }
                            }
                        } // have_var
						if (!found && _pc_owner_call && owner) {
							MemberNameCacheEntry &entry = ensure_member_cache_entry(name_idx);
							if (!entry.owner_draw_line || !dispatch_native_owner_draw_line(args_ptr, arg_count)) {
								call_ret = owner->callv(entry.owner_call_name, args);
							}
							found = true;
						}
                        if (!found) {
                            bool stmt_found = false;
                            dispatch_builtin_call(method, args, stmt_found, &call_ret);
                            bool _pc_resolved_deep = stmt_found;
                            if (!stmt_found && owner) {
                                // Fallback: try calling the method on the owner node
                                // (matches AST interpreter's STMT_CALL fallback at end)
                                Variant virt_ret;
                                if (call_vg_engine_virtual(owner, method, args, virt_ret)) {
                                    call_ret = virt_ret;
                                    _pc_resolved_deep = true;
                                } else if (owner->has_method(method)) {
                                    call_ret = owner->callv(method, args);
                                    _pc_resolved_deep = true;
									cache_owner_call(method);
                                } else {
                                    String snake = method.to_snake_case();
                                    if (owner->has_method(snake)) {
                                        call_ret = owner->callv(snake, args);
                                        _pc_resolved_deep = true;
										cache_owner_call(snake);
                                    } else {
                                        raise_error("[FROM BYTECODE_VM_4090] Sub or Function not defined: " + method, 35);
                                        if (try_recover_error(Variant())) {
                                            call_ret = Variant();
                                        } else {
                                            success = false;
                                            goto cleanup;
                                        }
                                    }
                                }
                            } else if (!stmt_found) {
                                raise_error("[FROM BYTECODE_VM_4103] Sub or Function not defined: " + method, 35);
                                if (try_recover_error(Variant())) {
                                    call_ret = Variant();
                                } else {
                                    success = false;
                                    goto cleanup;
                                }
                            }
                            // ── Part C: cache this (name, arg count) as a deep
                            // engine/statement call so subsequent calls skip the
                            // builtin-expr cascade + the variables.keys() scan.
                            // Only when it actually resolved here (not the
                            // undefined-name error path) and only at module-level
                            // scope, so class sibling-method calls are unaffected.
                            if (_pc_resolved_deep && !_pc_engine_call && current_object_id == -1) {
                                if (!_pc_res_key_slot.engaged()) _compute_call_keys();
                                _engine_call_cache.insert(_pc_res_key_slot.get());
                            }
                        }
                    }
                }
                // Bug fix: this used to gate on `mode == NONE`, so a builtin
                // (e.g. Kill) that raised an error under On Error Resume Next
                // or On Error GoTo Label left error_state.has_error stuck at
                // true — try_recover_error() (which actually clears it for
                // RESUME_NEXT) was never invoked. The stale flag then looked
                // like a fresh unhandled error to the very next check (e.g.
                // after `On Error GoTo 0` reset mode to NONE, or on the next
                // OP_CALL), silently aborting the rest of the Sub. Always
                // run recovery when has_error is set; try_recover_error()
                // already branches correctly per mode (clears + resumes for
                // RESUME_NEXT, unwinds Try/Catch, or returns false to abort
                // for GOTO_LABEL/NONE).
                // On Error Resume Next must leave the call's value slot filled
                // (NIL, like every other expression-site recovery): `x = F()`
                // continues with OP_SET_LOCAL, which underflowed when nothing
                // was pushed — the VM then bailed without has_error and the AST
                // fallback re-ran the whole procedure, repeating its side effects.
                if (error_state.has_error) {
                    if (!try_recover_error(Variant(), true)) {
                        success = false;
                        goto cleanup;
                    }
                    break;
                }
                if (await_call_suspended) {
                    const int64_t join_target = pending_await_join_id;
                    await_call_suspended = false;
                    CoroutineState cs;
                    // Keep the original id across later Awaits so GDScript
                    // `await vg_fn()` stays bound to the first suspension.
                    cs.id = (p_resume && p_resume->id != 0) ? p_resume->id : next_ast_coroutine_id++;
                    cs.chunk = chunk; cs.function = func;
                    cs.function_name = func ? func->name : String("<main>");
                    cs.instruction_pointer = vm.ip;
                    cs.vm_locals = locals;
                    for (int i = 0; i < VGDICT_POOL_MAX; i++) {
                        if (vgdict_slot_active[i]) {
                            cs.fast_dictionaries.push_back({i, vgdict_pool[i].to_godot_dict()});
                        }
                    }
                    cs.operands.assign(vm.stack.begin() + stack_base, vm.stack.end());
                    cs.blocks = vm.block_scope_frames;
                    for (const TryHandler &handler : try_handler_stack) {
                        cs.handlers.push_back({handler.catch_ip, handler.stack_depth - (int)stack_base});
                    }
                    cs.contexts = with_stack;
                    cs.source_file = debug_bc_source_file;
                    cs.error_mode = error_state.mode; cs.error_label = error_state.label;
                    cs.join_target_id = join_target;
                    coroutine_stack.push_back(cs);
                    bytecode_coroutine_suspended = true;
                    last_suspended_coroutine_id = cs.id;
                    register_await_join(join_target, cs.id, false);
                    with_stack.resize(initial_with_depth);
                    goto cleanup;
                }
                push_value(std::move(call_ret));
                if (vm.ip < code_size && code[vm.ip] == OP_AWAIT) {
                    pending_await_from_call = true;
                }
                break;
            }
            VG_CASE(vg_op_return, OP_RETURN): {
                vm.ip = code_size;
                break;
            }
            VG_CASE(vg_op_return_value, OP_RETURN_VALUE): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                if (vm.inline_frame_count > inline_base_count) {
                    inline_frame_return(true);   // the Return value is the stack top
                    break;
                }
                r_ret = pop_value();
                has_explicit_return = true;
                vm.ip = code_size;
                break;
            }
            VG_CASE(vg_op_print, OP_PRINT): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant val = vb_display_string(pop_value());
                UtilityFunctions::print(val);
                VGQbScreen::note_console_print(this, String(val), true);
                if (owner) {
                    Node *owner_node = Object::cast_to<Node>(owner);
                    if (owner_node && owner_node->is_inside_tree()) {
                        Node *console = owner_node->get_tree()->get_root()->find_child("ImmediateWindow", true, false);
                        if (console && console->has_method("append_text")) {
                            console->call("append_text", String(val) + "\n");
                        } else {
                            Node *dbg = owner_node->get_tree()->get_root()->find_child("DebugConsole", true, false);
                            if (dbg && dbg->has_method("append_text")) {
                                dbg->call("append_text", String(val) + "\n");
                            }
                        }
                    }
                }
                break;
            }
            VG_CASE(vg_op_debug_print, OP_DEBUG_PRINT): {
                // Debug.Print → route to Immediate Window via debugger protocol
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant val = vb_display_string(pop_value());
                UtilityFunctions::print(val);  // Also print to Output console
                EngineDebugger* engine_debugger = EngineDebugger::get_singleton();
                if (engine_debugger && engine_debugger->is_active()) {
                    Array data;
                    data.push_back(String(val));
                    engine_debugger->send_message("visualgasic:debug_print", data);
                }
                // Also try scene tree approach as fallback
                if (owner) {
                    Node *owner_node = Object::cast_to<Node>(owner);
                    if (owner_node && owner_node->is_inside_tree()) {
                        Node *console = owner_node->get_tree()->get_root()->find_child("ImmediateWindow", true, false);
                        if (console && console->has_method("append_text")) {
                            console->call("append_text", "[Debug] " + String(val) + "\n");
                        }
                    }
                }
                break;
            }
            VG_CASE(vg_op_new_array, OP_NEW_ARRAY):
            VG_CASE(vg_op_new_array_i64, OP_NEW_ARRAY_I64): {
                PROFILE_OPCODE(NewArray);
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t length = to_int(pop_value());
                if (length < 0) {
                    length = 0;
                }
                if (op == OP_NEW_ARRAY_I64) {
                    PackedInt64Array arr;
                    arr.resize((int)length);
                    push_value(arr);
                } else {
                    Array arr;
                    arr.resize(length);
                    push_value(arr);
                }
                break;
            }
            VG_CASE(vg_op_new_dict, OP_NEW_DICT): {
                PROFILE_OPCODE(NewDict);
                Dictionary dict;
                push_value(dict);
                break;
            }
            VG_CASE(vg_op_get_array, OP_GET_ARRAY):
            VG_CASE(vg_op_get_array_unchecked, OP_GET_ARRAY_UNCHECKED): {
                PROFILE_OPCODE(GetArray);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count + 1)) { success = false; goto cleanup; }
                // Fast path for the overwhelmingly common `arr(i)` on a Godot
                // Array / packed array with a numeric index: read straight from
                // the stack slots (no indices Vector heap alloc, no base/index
                // Variant copies) via one Variant::get_indexed call.  Only the
                // in-range hit is claimed; out-of-range and every other base
                // type fall through to the unchanged generic path so the error
                // text and UNCHECKED semantics stay identical.
                if (arg_count == 1) {
                    const Variant &idx_ref = vm.stack[vm.stack.size() - 1];
                    const Variant &base_ref = vm.stack[vm.stack.size() - 2];
                    const Variant::Type bt = vgfast::vtype(base_ref);
                    const Variant::Type it = vgfast::vtype(idx_ref);
                    if ((bt == Variant::ARRAY || (bt >= Variant::PACKED_BYTE_ARRAY && bt <= Variant::PACKED_VECTOR4_ARRAY)) &&
                            (it == Variant::INT || it == Variant::FLOAT)) {
                        const int64_t idx = (it == Variant::INT) ? (int64_t)idx_ref : (int64_t)to_int(idx_ref);
                        bool _valid = false, _oob = false;
                        // idx >= 0: get_indexed wraps negatives Python-style,
                        // VG raises "subscript out of range" for them.
                        Variant fast_result = idx >= 0 ? base_ref.get_indexed(idx, _valid, _oob) : Variant();
                        if (idx >= 0 && _valid && !_oob) {
                            vm.stack.resize(vm.stack.size() - 2);
                            push_value(fast_result);
                            VG_BREAK;
                        }
                    }
                }
                Vector<Variant> indices;
                indices.resize(arg_count);
                for (int i = arg_count - 1; i >= 0; i--) {
                    indices.write[i] = pop_value();
                }
                Variant base = pop_value();
                Variant result;
                if (vgfast::vtype(base) == Variant::ARRAY && arg_count == 1) {
                    Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) {
                            result = Variant();
                        } else {
                            raise_error("Array subscript out of range", 9);
                            if (try_recover_error(Variant())) break;
                            success = false;
                            goto cleanup;
                        }
                    } else {
                        result = arr[idx];
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_STRING_ARRAY && arg_count == 1) {
                    PackedStringArray psa = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= psa.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) {
                            result = Variant();
                        } else {
                            raise_error("Array subscript out of range", 9);
                            if (try_recover_error(Variant())) break;
                            success = false;
                            goto cleanup;
                        }
                    } else {
                        result = psa[idx];
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_INT64_ARRAY && arg_count == 1) {
                    PackedInt64Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) {
                            result = Variant();
                        } else {
                            raise_error("Array subscript out of range", 9);
                            if (try_recover_error(Variant())) break;
                            success = false;
                            goto cleanup;
                        }
                    } else {
                        result = Variant((int64_t)arr[idx]);
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_FLOAT64_ARRAY && arg_count == 1) {
                    PackedFloat64Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) {
                            result = Variant();
                        } else {
                            raise_error("Array subscript out of range", 9);
                            if (try_recover_error(Variant())) break;
                            success = false;
                            goto cleanup;
                        }
                    } else {
                        result = Variant(arr[idx]);
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_FLOAT32_ARRAY && arg_count == 1) {
                    PackedFloat32Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) { result = Variant(); }
                        else { raise_error("Array subscript out of range", 9); if (try_recover_error(Variant())) break; success = false; goto cleanup; }
                    } else {
                        result = Variant((double)arr[idx]);
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_INT32_ARRAY && arg_count == 1) {
                    PackedInt32Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) { result = Variant(); }
                        else { raise_error("Array subscript out of range", 9); if (try_recover_error(Variant())) break; success = false; goto cleanup; }
                    } else {
                        result = Variant((int64_t)arr[idx]);
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_VECTOR3_ARRAY && arg_count == 1) {
                    PackedVector3Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) { result = Variant(); }
                        else { raise_error("Array subscript out of range", 9); if (try_recover_error(Variant())) break; success = false; goto cleanup; }
                    } else {
                        result = arr[idx];
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_VECTOR2_ARRAY && arg_count == 1) {
                    PackedVector2Array arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) { result = Variant(); }
                        else { raise_error("Array subscript out of range", 9); if (try_recover_error(Variant())) break; success = false; goto cleanup; }
                    } else {
                        result = arr[idx];
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_COLOR_ARRAY && arg_count == 1) {
                    PackedColorArray arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) { result = Variant(); }
                        else { raise_error("Array subscript out of range", 9); if (try_recover_error(Variant())) break; success = false; goto cleanup; }
                    } else {
                        result = arr[idx];
                    }
                } else if (vgfast::vtype(base) == Variant::PACKED_BYTE_ARRAY && arg_count == 1) {
                    PackedByteArray arr = base;
                    int idx = (int)to_int(indices[0]);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_UNCHECKED) { result = Variant(); }
                        else { raise_error("Array subscript out of range", 9); if (try_recover_error(Variant())) break; success = false; goto cleanup; }
                    } else {
                        result = Variant((int64_t)arr[idx]);
                    }
                } else if (vgfast::vtype(base) == Variant::DICTIONARY) {
                    Dictionary dict = base;
                    if (dict.has("__vg_lambda") && (bool)dict["__vg_lambda"]) {
                        Array call_args;
                        for (int i = 0; i < arg_count; i++) call_args.push_back(indices[i]);
                        result = invoke_lambda(dict, call_args);
                    } else if (arg_count == 1) {
                        result = dict.get(vg_dictionary_key(indices[0]), Variant());
                    } else {
                        raise_error("Unsupported array base type");
                        if (try_recover_error(Variant())) break;
                        success = false;
                        goto cleanup;
                    }
                } else if (arg_count == 1 && try_variant_subscript_get(base, indices[0], result)) {
                    // INT object-id, Object-backed dicts, and other helper types
                } else if (vgfast::vtype(base) == Variant::NIL) {
                    raise_error("Object variable not set", 91);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                } else {
                    raise_error("Unsupported array base type");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                push_value(result);
                break;
            }
            VG_CASE(vg_op_get_array_fast, OP_GET_ARRAY_FAST):
            VG_CASE(vg_op_get_array_fast_unchecked, OP_GET_ARRAY_FAST_UNCHECKED): {
                PROFILE_OPCODE(GetArray);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (arg_count != 1) {
                    raise_error("Fast array opcode supports exactly one index");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant index_var = pop_value();
                Variant base = pop_value();
                if (vgfast::vtype(base) == Variant::PACKED_INT64_ARRAY) {
                    PackedInt64Array arr = base;
                    int64_t idx = to_int(index_var);
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_GET_ARRAY_FAST_UNCHECKED) {
                            push_value(Variant((int64_t)0));
                            break;
                        }
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(Variant())) break;
                        success = false;
                        goto cleanup;
                    }
                    push_value(Variant((int64_t)arr[(int)idx]));
                    break;
                }
                if (vgfast::vtype(base) == Variant::PACKED_STRING_ARRAY) {
                    // Convert PackedStringArray to Array for uniform handling
                    PackedStringArray psa = base;
                    Array converted;
                    converted.resize(psa.size());
                    for (int i = 0; i < psa.size(); i++) { converted[i] = psa[i]; }
                    base = converted;
                }
                if (vgfast::vtype(base) != Variant::ARRAY) {
                    raise_error("Fast array base is not an array");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                const Array *arr_ptr = VariantInternal::get_array(&base);
                int64_t idx = to_int(index_var);
                if (idx < 0 || idx >= arr_ptr->size()) {
                    if (op == OP_GET_ARRAY_FAST_UNCHECKED) {
                        push_value(Variant());
                        break;
                    }
                    raise_error("Array subscript out of range", 9);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                push_value((*arr_ptr)[idx]);
                break;
            }
            VG_CASE(vg_op_get_dict_const, OP_GET_DICT_CONST): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                const int cidx = read_const_index();
                if (cidx < 0 || cidx >= chunk->constants.size()) { success = false; goto cleanup; }
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                {
                    Variant key = chunk->constants[cidx];
                    if (vgfast::vtype(key) == Variant::FLOAT) {
                        key = vg_dictionary_key(key);
                    }
                    Variant &base_ref = vm.stack.back();
                    if (vgfast::vtype(base_ref) == Variant::DICTIONARY) {
                        alignas(Variant) unsigned char result_raw[sizeof(Variant)];
                        memset(result_raw, 0, sizeof(result_raw));
                        GDExtensionBool valid = false;
                        internal::gdextension_interface_variant_get_keyed(
                                base_ref._native_ptr(), key._native_ptr(), result_raw, &valid);
                        (void)valid;
                        if (!vgfast::is_pod_type(vgfast::vtype(base_ref))) {
                            base_ref.~Variant();
                        }
                        memcpy((void *)&base_ref, result_raw, sizeof(Variant));
                        break;
                    }
                    pop_value();
                    raise_error("Fast dictionary base is not a dictionary");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
            }
            VG_CASE(vg_op_get_dict_fast, OP_GET_DICT_FAST):
            VG_CASE(vg_op_get_dict_trusted, OP_GET_DICT_TRUSTED): {
                PROFILE_OPCODE(GetDict);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (arg_count != 1) {
                    raise_error("Fast dictionary opcode supports exactly one key");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                {
                    // In place on the operand stack: one engine keyed lookup
                    // (getptr + placement copy) instead of popping copies of
                    // key/base, a normalized key copy, a NIL default and a
                    // Dictionary::get method-bind call.
                    const size_t top = vm.stack.size() - 1;
                    Variant &key_ref = vm.stack[top];
                    Variant &base_ref = vm.stack[top - 1];
                    if (vgfast::vtype(base_ref) == Variant::DICTIONARY) {
                        alignas(Variant) unsigned char result_raw[sizeof(Variant)];
                        GDExtensionBool valid = false;
                        if (vgfast::vtype(key_ref) == Variant::FLOAT) {
                            Variant norm_key = vg_dictionary_key(key_ref);
                            internal::gdextension_interface_variant_get_keyed(base_ref._native_ptr(), norm_key._native_ptr(), result_raw, &valid);
                        } else {
                            internal::gdextension_interface_variant_get_keyed(base_ref._native_ptr(), key_ref._native_ptr(), result_raw, &valid);
                        }
                        vm.stack.pop_back();
                        Variant &slot = vm.stack[top - 1];
                        if (!vgfast::is_pod_type(vgfast::vtype(slot))) slot.~Variant();
                        memcpy((void *)&slot, result_raw, sizeof(Variant));
                        break;
                    }
                }
                Variant key_var = pop_value();
                Variant base = pop_value();
                if (op == OP_GET_DICT_FAST) {
                    if (vgfast::vtype(base) != Variant::DICTIONARY) {
                        raise_error("Fast dictionary base is not a dictionary");
                        if (try_recover_error(Variant())) break;
                        success = false;
                        goto cleanup;
                    }
                }
#ifdef DEBUG_ENABLED
                else {
                    if (vgfast::vtype(base) != Variant::DICTIONARY) {
                        raise_error("Trusted dictionary base is not a dictionary");
                        if (try_recover_error(Variant())) break;
                        success = false;
                        goto cleanup;
                    }
                }
#endif
                // Direct dictionary access via pointer
                const Dictionary *dict_ptr = VariantInternal::get_dictionary(&base);
                push_value(dict_ptr->get(vg_dictionary_key(key_var), Variant()));
                break;
            }
            VG_CASE(vg_op_set_array, OP_SET_ARRAY):
            VG_CASE(vg_op_set_array_unchecked, OP_SET_ARRAY_UNCHECKED): {
                PROFILE_OPCODE(SetArray);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count + 2)) { success = false; goto cleanup; }
                Variant value = pop_value();
                Vector<Variant> indices;
                indices.resize(arg_count);
                for (int i = arg_count - 1; i >= 0; i--) {
                    indices.write[i] = pop_value();
                }
                Variant base = pop_value();
                Variant updated = base;
                if (vgidx::is_sequence(vgfast::vtype(base)) && arg_count == 1) {
                    const vgidx::StoreResult sr = vgidx::store(updated, to_int(indices[0]), value);
                    if (sr == vgidx::STORE_OUT_OF_RANGE) {
                        if (op == OP_SET_ARRAY_UNCHECKED) {
                            updated = base;
                        } else {
                            raise_error("Array subscript out of range", 9);
                            if (try_recover_error(base)) break;
                            success = false;
                            goto cleanup;
                        }
                    } else if (sr == vgidx::STORE_TYPE_MISMATCH) {
                        raise_error("Type mismatch", 13);
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                } else if (vgfast::vtype(base) == Variant::DICTIONARY && arg_count == 1) {
                    Dictionary dict = base;
                    dict[vg_dictionary_key(indices[0])] = value;
                    updated = dict;
                } else if (vgfast::vtype(base) == Variant::OBJECT && arg_count == 1) {
                    if (!try_variant_subscript_set(updated, indices[0], value, updated)) {
                        raise_error("Unsupported array assignment base");
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                } else if (vgfast::vtype(base) == Variant::INT && arg_count == 1) {
                    if (!try_variant_subscript_set(updated, indices[0], value, updated)) {
                        raise_error("Unsupported array assignment base");
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                } else {
                    raise_error("Unsupported array assignment base");
                    if (try_recover_error(base)) break;
                    success = false;
                    goto cleanup;
                }
                push_value(updated);
                break;
            }
            VG_CASE(vg_op_set_array_fast, OP_SET_ARRAY_FAST):
            VG_CASE(vg_op_set_array_fast_unchecked, OP_SET_ARRAY_FAST_UNCHECKED): {
                PROFILE_OPCODE(SetArray);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (arg_count != 1) {
                    raise_error("Fast array opcode supports exactly one index");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (!ensure_stack(arg_count + 2)) { success = false; goto cleanup; }
                Variant value = pop_value();
                Variant index_var = pop_value();
                Variant base = pop_value();
                int64_t idx = to_int(index_var);
                if (vgfast::vtype(base) == Variant::PACKED_INT64_ARRAY) {
                    PackedInt64Array arr = base;
                    if (idx < 0 || idx >= arr.size()) {
                        if (op == OP_SET_ARRAY_FAST_UNCHECKED) {
                            push_value(base);
                            break;
                        }
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                    arr[(int)idx] = to_int(value);
                    push_value(arr);
                    break;
                }
                if (vgidx::is_sequence(vgfast::vtype(base))) {
                    const vgidx::StoreResult sr = vgidx::store(base, idx, value);
                    if (sr == vgidx::STORE_OUT_OF_RANGE) {
                        if (op == OP_SET_ARRAY_FAST_UNCHECKED) {
                            push_value(base);
                            break;
                        }
                        raise_error("Array subscript out of range", 9);
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                    if (sr != vgidx::STORE_OK) {
                        raise_error(sr == vgidx::STORE_TYPE_MISMATCH ? "Type mismatch" : "Fast array assignment base is not an array",
                                sr == vgidx::STORE_TYPE_MISMATCH ? 13 : 0);
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                    push_value(base);
                    break;
                }
                if (vgfast::vtype(base) != Variant::ARRAY) {
                    raise_error("Fast array assignment base is not an array");
                    if (try_recover_error(base)) break;
                    success = false;
                    goto cleanup;
                }
                Array *arr_ptr = VariantInternal::get_array(&base);
                if (idx < 0 || idx >= arr_ptr->size()) {
                    if (op == OP_SET_ARRAY_FAST_UNCHECKED) {
                        push_value(base);
                        break;
                    }
                    raise_error("Array subscript out of range", 9);
                    if (try_recover_error(base)) break;
                    success = false;
                    goto cleanup;
                }
                (*arr_ptr)[idx] = value;
                push_value(base);
                break;
            }
            VG_CASE(vg_op_set_dict_fast, OP_SET_DICT_FAST):
            VG_CASE(vg_op_set_dict_trusted, OP_SET_DICT_TRUSTED): {
                PROFILE_OPCODE(SetDict);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                if (arg_count != 1) {
                    raise_error("Fast dictionary opcode supports exactly one key");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (!ensure_stack(arg_count + 2)) { success = false; goto cleanup; }
                Variant value = pop_value();
                Variant key_var = pop_value();
                Variant base = pop_value();
                if (op == OP_SET_DICT_FAST) {
                    if (vgfast::vtype(base) != Variant::DICTIONARY) {
                        raise_error("Fast dictionary assignment base is not a dictionary");
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                }
#ifdef DEBUG_ENABLED
                else {
                    if (vgfast::vtype(base) != Variant::DICTIONARY) {
                        raise_error("Trusted dictionary assignment base is not a dictionary");
                        if (try_recover_error(base)) break;
                        success = false;
                        goto cleanup;
                    }
                }
#endif
                // Direct dictionary modification via pointer
                Dictionary *dict_ptr = VariantInternal::get_dictionary(&base);
                (*dict_ptr)[vg_dictionary_key(key_var)] = value;
                push_value(base);
                break;
            }
            VG_CASE(vg_op_set_dict_local, OP_SET_DICT_LOCAL):
            VG_CASE(vg_op_set_dict_global, OP_SET_DICT_GLOBAL): {
                PROFILE_OPCODE(SetDict);
                int slot_or_idx;
                if (op == OP_SET_DICT_LOCAL) {
                    if (vm.ip >= code_size) { success = false; goto cleanup; }
                    slot_or_idx = code[vm.ip++];
                } else {
                    if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                    slot_or_idx = read_const_index();
                }
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t arg_count = code[vm.ip++];
                
                if (arg_count != 1) {
                    raise_error("In-place dictionary opcode supports exactly one key");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                
                Variant value = pop_value();
                Variant key_var = pop_value();
                
                // Get reference to the dict variable without copying
                Variant *dict_var_ptr = nullptr;
                if (op == OP_SET_DICT_LOCAL) {
                    if (slot_or_idx < 0 || slot_or_idx >= locals.size()) {
                        raise_error("Invalid local slot in OP_SET_DICT_LOCAL");
                        if (try_recover_error(Variant(), false)) break;
                        success = false;
                        goto cleanup;
                    }
                    dict_var_ptr = &locals.write[slot_or_idx];
                } else {  // OP_SET_DICT_GLOBAL
                    String var_name = read_constant(slot_or_idx);
                    if (!variables.has(var_name)) {
                        raise_error("Global variable not found: " + var_name);
                        if (try_recover_error(Variant(), false)) break;
                        success = false;
                        goto cleanup;
                    }
                    dict_var_ptr = &variables[var_name];
                }
                
                if (dict_var_ptr->get_type() != Variant::DICTIONARY) {
                    raise_error("In-place dictionary opcode: variable is not a dictionary");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                
                // Direct dictionary modification via pointer
                Dictionary *dict_ptr = VariantInternal::get_dictionary(dict_var_ptr);
                (*dict_ptr)[vg_dictionary_key(key_var)] = value;
                
                // Note: No need to sync to variables HashMap - COW ensures both point to same data
                break;
            }
            // ── VGFastStringDict opcodes (sole-owner fast path) ──────────
            VG_CASE(vg_op_new_vgdict, OP_NEW_VGDICT): {
                PROFILE_OPCODE(NewDict);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (slot >= VGDICT_POOL_MAX) {
                    raise_error("OP_NEW_VGDICT: slot out of range");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
				if (vgdict_pool.empty()) vgdict_pool.resize(VGDICT_POOL_MAX);
                vgdict_pool[slot].clear();
                vgdict_slot_active[slot] = true;
                // Also put a placeholder in locals[] so the rest of the VM
                // doesn't trip on an uninitialised slot (e.g. variable sync at cleanup)
                if (slot < locals.size()) {
                    locals.write[slot] = Dictionary();  // placeholder
                }
                break;
            }
            VG_CASE(vg_op_get_vgdict_local, OP_GET_VGDICT_LOCAL): {
                PROFILE_OPCODE(GetDict);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (vm.stack.size() <= stack_base) { success = false; goto cleanup; }
                if (slot >= VGDICT_POOL_MAX || !vgdict_slot_active[slot]) {
                    raise_error("OP_GET_VGDICT_LOCAL: invalid VGDict slot");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                {
                    // Access key directly on TOS without copy, then replace TOS with result
                    int top = vm.stack.size() - 1;
                    const Variant &key_ref = vm.stack[top];
                    Variant *vptr = nullptr;
                    if (vgfast::vtype(key_ref) == Variant::STRING) {
                        vptr = vgdict_pool[slot].getptr(key_ref);
                    } else {
                        String skey = key_ref;
                        vptr = vgdict_pool[slot].getptr(skey);
                    }
                    // Replace TOS in-place (avoids pop+push Variant copy)
                    vm.stack[top] = vptr ? *vptr : Variant();
                }
                break;
            }
            VG_CASE(vg_op_set_vgdict_local, OP_SET_VGDICT_LOCAL): {
                PROFILE_OPCODE(SetDict);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (vm.stack.size() < stack_base + 2) { success = false; goto cleanup; }
                if (slot >= VGDICT_POOL_MAX || !vgdict_slot_active[slot]) {
                    raise_error("OP_SET_VGDICT_LOCAL: invalid VGDict slot");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                {
                    int top = vm.stack.size() - 1;
                    // Stack: [..., key, value]  (value is TOS)
                    const Variant &val_ref = vm.stack[top];
                    const Variant &key_ref = vm.stack[top - 1];
                    if (vgfast::vtype(key_ref) == Variant::STRING) {
                        vgdict_pool[slot].set(key_ref, val_ref);
                    } else {
                        String skey = key_ref;
                        vgdict_pool[slot].set(skey, val_ref);
                    }
                    // Pop both key and value
                    vm.stack.resize(top - 1);
                }
                break;
            }
            VG_CASE(vg_op_sum_array_i64, OP_SUM_ARRAY_I64): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant arr_var = pop_value();
                int64_t sum = 0;
                if (vgfast::vtype(arr_var) == Variant::PACKED_INT64_ARRAY) {
                    PackedInt64Array arr = arr_var;
                    const int count = arr.size();
                    for (int i = 0; i < count; i++) {
                        sum += arr[i];
                    }
                } else if (vgfast::vtype(arr_var) == Variant::ARRAY) {
                    const Array *arr_ptr = VariantInternal::get_array(&arr_var);
                    int count = arr_ptr->size();
                    for (int i = 0; i < count; i++) {
                        sum += to_int((*arr_ptr)[i]);
                    }
                }
                push_value(sum);
                break;
            }
            VG_CASE(vg_op_sum_dict_i64, OP_SUM_DICT_I64): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant dict_var = pop_value();
                int64_t sum = 0;
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    Dictionary dict = dict_var;
                    Array keys = dict.keys();
                    for (int i = 0; i < keys.size(); i++) {
                        Variant key = keys[i];
                        sum += to_int(dict.get(key, Variant()));
                    }
                } else {
                    // Non-dictionary type, sum stays 0
                }
                push_value(sum);
                break;
            }
            VG_CASE(vg_op_sum_vgdict_all_i64, OP_SUM_VGDICT_ALL_I64): {
                PROFILE_OPCODE(SumVGDictAll);
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (slot >= VGDICT_POOL_MAX || !vgdict_slot_active[slot]) {
                    raise_error("OP_SUM_VGDICT_ALL_I64: invalid VGDict slot");
                    if (try_recover_error(Variant((int64_t)0))) break;
                    success = false;
                    goto cleanup;
                }
                {
                    int64_t sum = 0;
                    VGFastStringDict &d = vgdict_pool[slot];
                    if (d.table) {
                        for (uint32_t i = 0; i < d.capacity; i++) {
                            if (d.table[i].occupied) {
                                sum += to_int(d.table[i].value);
                            }
                        }
                    }
                    push_value(sum);
                }
                break;
            }
            VG_CASE(vg_op_array_fill_i64_seq, OP_ARRAY_FILL_I64_SEQ): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                Variant arr_var = pop_value();
                Array arr;
                if (vgfast::vtype(arr_var) == Variant::ARRAY) {
                    arr = arr_var;
                }
                if (count < 0) {
                    count = 0;
                }
                arr.resize((int)count);
                for (int64_t i = 0; i < count; i++) {
                    arr[(int)i] = (int64_t)i;
                }
                push_value(arr);
                break;
            }
            VG_CASE(vg_op_alloc_fill_i64, OP_ALLOC_FILL_I64): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t count = to_int(pop_value());
                if (count < 0) {
                    count = 0;
                }
                Array arr;
                arr.resize((int)count);
                for (int64_t i = 0; i < count; i++) {
                    arr[(int)i] = (int64_t)i;
                }
                push_value(arr);
                break;
            }
            VG_CASE(vg_op_alloc_fill_repeat_i64, OP_ALLOC_FILL_REPEAT_I64): {
                if (vm.ip + 6 >= code_size) { success = false; goto cleanup; }
                uint8_t sum_slot = code[vm.ip++];
                uint8_t arr_slot = code[vm.ip++];
                uint8_t tmp_slot = code[vm.ip++];
                int lit_idx = read_const_index();
                uint8_t iter_slot = code[vm.ip++];
                uint8_t size_slot = code[vm.ip++];

                int64_t iterations = to_int(read_local(iter_slot));
                if (iterations < 0) {
                    iterations = 0;
                }
                int64_t size = to_int(read_local(size_slot));
                if (size < 0) {
                    size = 0;
                }

                // Simulate the final state of the arrays
                Array arr;
                arr.resize((int)size);
                for (int64_t i = 0; i < size; i++) {
                    arr[(int)i] = (int64_t)(iterations - 1 + i);
                }
                sync_local(arr_slot, arr);

                String literal = read_constant(lit_idx);
                String tmp = vg_repeat_literal(literal, size);
                sync_local(tmp_slot, tmp);

                // Compute closed-form sum:
                // For each iter in 0..iterations-1:
                //   inner_sum = sum(iter + i, i=0..size-1) = iter*size + size*(size-1)/2
                //   len_text = size (number of chars in text = "x" repeated size times)
                //   total_per_iter = inner_sum + len_text
                // Total = sum over iter: size * iterations*(iterations-1)/2 + iterations * (size*(size-1)/2 + size)
                //       = size * iterations*(iterations-1)/2 + iterations * size * (size+1) / 2
                int64_t base_sum = to_int(read_local(sum_slot));
                int64_t sum_increase = size * (iterations * (iterations - 1) / 2)
                                     + iterations * size * (size + 1) / 2;
                base_sum += sum_increase;
                push_value(base_sum);
                break;
            }
            VG_CASE(vg_op_get_member, OP_GET_MEMBER): {
                PROFILE_OPCODE(GetMember);
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int member_idx = idx;
                if (member_idx < 0 || member_idx >= chunk->constants.size()) {
                    raise_error("Invalid member constant index");
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                MemberNameCacheEntry &cache = ensure_member_cache_entry(member_idx);
                {
                    // Tuple axis reads overwrite the inline payload in place.
                    Variant &top = vm.stack.back();
                    const Variant::Type bt = vgfast::vtype(top);
                    if (vgfast::g_layout_ok) {
                        if (bt == Variant::VECTOR2 && (cache.axis == 0 || cache.axis == 1)) {
                            const double r = (double)vgfast::vvec2(top)[cache.axis];
                            vgfast::set_float(top, r);
                            break;
                        }
                        if (bt == Variant::VECTOR3 && cache.axis >= 0 && cache.axis <= 2) {
                            const double r = (double)vgfast::vvec3(top)[cache.axis];
                            vgfast::set_float(top, r);
                            break;
                        }
                        if (bt == Variant::COLOR && cache.color_axis >= 0) {
                            const double r = (double)vgfast::vcolor(top).components[cache.color_axis];
                            vgfast::set_float(top, r);
                            break;
                        }
                    }
                }
                Variant base = pop_value();
                {
                    const Variant::Type bt = vgfast::vtype(base);
                    if (bt == Variant::VECTOR2 && (cache.axis == 0 || cache.axis == 1)) {
                        const Vector2 v = vgfast::vvec2(base);
                        push_value(Variant((double)v[cache.axis]));
                        break;
                    }
                    if (bt == Variant::VECTOR3 && cache.axis >= 0 && cache.axis <= 2) {
                        const Vector3 v = vgfast::vvec3(base);
                        push_value(Variant((double)v[cache.axis]));
                        break;
                    }
                    if (bt == Variant::COLOR && cache.color_axis >= 0) {
                        const Color c = vgfast::vcolor(base);
                        push_value(Variant((double)c.components[cache.color_axis]));
                        break;
                    }
                }
                
                Variant result;
                // VG class instance (object ID is an integer)
                if (vgfast::vtype(base) == Variant::INT) {
                    int obj_id = (int)base;
                    if (object_instances.has(obj_id)) {
                        if (get_object_member(obj_id, cache.primary_string, result)) {
                            push_value(result);
                            break;
                        }
                        // Me compiled as a class object-id still needs Node2D
                        // engine properties (global_position) from the owner.
                        if (obj_id == current_object_id && owner &&
                            try_native_node_property_get(owner, cache.primary_string, result)) {
                            push_value(result);
                            break;
                        }
                        push_value(result);
                        break;
                    }
                }
                if (vgfast::vtype(base) == Variant::DICTIONARY) {
                    const Dictionary *dict = VariantInternal::get_dictionary(&base);
                    String member = cache.primary_string;
                    if (member.nocasecmp_to("Count") == 0) result = dict->size();
                    else if (member.nocasecmp_to("Keys") == 0) result = dict->keys();
                    else if (member.nocasecmp_to("Items") == 0 || member.nocasecmp_to("Values") == 0) result = dict->values();
                    else if (dict->has(cache.primary_string)) result = dict->get(cache.primary_string, Variant());
                    else result = record_member_ci(*dict, member);
                } else if (vgfast::vtype(base) == Variant::ARRAY) {
                    const Array *arr = VariantInternal::get_array(&base);
                    String member = cache.primary_string;
                    if (member.nocasecmp_to("Count") == 0 || member.nocasecmp_to("Length") == 0)
                        result = (int64_t)arr->size();
                    else result = Variant();
                } else if (vgfast::vtype(base) == Variant::PACKED_INT64_ARRAY ||
                           vgfast::vtype(base) == Variant::PACKED_FLOAT64_ARRAY ||
                           vgfast::vtype(base) == Variant::PACKED_STRING_ARRAY ||
                           vgfast::vtype(base) == Variant::PACKED_INT32_ARRAY ||
                           vgfast::vtype(base) == Variant::PACKED_FLOAT32_ARRAY) {
                    String member = cache.primary_string;
                    if (member.nocasecmp_to("Count") == 0 || member.nocasecmp_to("Length") == 0) {
                        int sz = 0;
                        if (vgfast::vtype(base) == Variant::PACKED_INT64_ARRAY) sz = VariantInternal::get_int64_array(&base)->size();
                        else if (vgfast::vtype(base) == Variant::PACKED_FLOAT64_ARRAY) sz = VariantInternal::get_float64_array(&base)->size();
                        else if (vgfast::vtype(base) == Variant::PACKED_STRING_ARRAY) sz = VariantInternal::get_string_array(&base)->size();
                        else if (vgfast::vtype(base) == Variant::PACKED_INT32_ARRAY) sz = VariantInternal::get_int32_array(&base)->size();
                        else if (vgfast::vtype(base) == Variant::PACKED_FLOAT32_ARRAY) sz = VariantInternal::get_float32_array(&base)->size();
                        result = (int64_t)sz;
                    } else result = Variant();
                } else if (vgfast::vtype(base) == Variant::VECTOR2) {
                    // Handle Vector2.x, Vector2.y member access
                    Vector2 vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = vec.x;
                    else if (member == "y") result = vec.y;
                } else if (vgfast::vtype(base) == Variant::VECTOR2I) {
                    Vector2i vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = vec.x;
                    else if (member == "y") result = vec.y;
                } else if (vgfast::vtype(base) == Variant::VECTOR3I) {
                    Vector3i vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = vec.x;
                    else if (member == "y") result = vec.y;
                    else if (member == "z") result = vec.z;
                } else if (vgfast::vtype(base) == Variant::VECTOR4I) {
                    Vector4i vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = vec.x;
                    else if (member == "y") result = vec.y;
                    else if (member == "z") result = vec.z;
                    else if (member == "w") result = vec.w;
                } else if (vgfast::vtype(base) == Variant::RECT2I) {
                    Rect2i rect = base;
                    const String &member = cache.lower_string;
                    if (member == "position") result = rect.position;
                    else if (member == "size") result = rect.size;
                    else if (member == "end") result = rect.get_end();
                } else if (vgfast::vtype(base) == Variant::VECTOR3) {
                    // Handle Vector3.x, Vector3.y, Vector3.z member access
                    Vector3 vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = vec.x;
                    else if (member == "y") result = vec.y;
                    else if (member == "z") result = vec.z;
                } else if (vgfast::vtype(base) == Variant::COLOR) {
                    // Handle Color.r, Color.g, Color.b, Color.a member access
                    Color col = base;
                    const String &member = cache.lower_string;
                    if (member == "r" || member == "red") result = col.r;
                    else if (member == "g" || member == "green") result = col.g;
                    else if (member == "b" || member == "blue") result = col.b;
                    else if (member == "a" || member == "alpha") result = col.a;
                } else if (vgfast::vtype(base) == Variant::RECT2) {
                    // Handle Rect2.position, Rect2.size member access
                    Rect2 rect = base;
                    const String &member = cache.lower_string;
                    if (member == "position") result = rect.position;
                    else if (member == "size") result = rect.size;
                    else if (member == "end") result = rect.get_end();
                } else if (vgfast::vtype(base) == Variant::QUATERNION) {
                    // Pass 1: Quaternion.x/y/z/w
                    Quaternion q = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = q.x;
                    else if (member == "y") result = q.y;
                    else if (member == "z") result = q.z;
                    else if (member == "w") result = q.w;
                } else if (vgfast::vtype(base) == Variant::PLANE) {
                    // Pass 1: Plane.normal / .d / .x / .y / .z
                    Plane pl = base;
                    const String &member = cache.lower_string;
                    if (member == "normal") result = pl.normal;
                    else if (member == "d") result = pl.d;
                    else if (member == "x") result = pl.normal.x;
                    else if (member == "y") result = pl.normal.y;
                    else if (member == "z") result = pl.normal.z;
                } else if (vgfast::vtype(base) == Variant::AABB) {
                    // Pass 1: AABB.position / .size / .end
                    AABB box = base;
                    const String &member = cache.lower_string;
                    if (member == "position") result = box.position;
                    else if (member == "size") result = box.size;
                    else if (member == "end") result = box.get_end();
                } else if (vgfast::vtype(base) == Variant::TRANSFORM2D) {
                    // Pass 1: Transform2D.origin / .x / .y (basis columns)
                    Transform2D t = base;
                    const String &member = cache.lower_string;
                    if (member == "origin") result = t.get_origin();
                    else if (member == "x") result = t.columns[0];
                    else if (member == "y") result = t.columns[1];
                } else if (vgfast::vtype(base) == Variant::TRANSFORM3D) {
                    // Pass 1: Transform3D.origin / .basis
                    Transform3D t = base;
                    const String &member = cache.lower_string;
                    if (member == "origin") result = t.origin;
                    else if (member == "basis") result = t.basis;
                } else if (vgfast::vtype(base) == Variant::BASIS) {
                    Basis b = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = b.get_column(0);
                    else if (member == "y") result = b.get_column(1);
                    else if (member == "z") result = b.get_column(2);
                    else vg_try_variant_type_constant("Basis", cache.primary_string, result);
                } else if (vgfast::vtype(base) == Variant::PROJECTION) {
                    bool valid = false;
                    result = base.get_named(cache.primary_name, valid);
                    if (!valid) {
                        result = base.get_named(cache.lower_string, valid);
                    }
                    if (!valid) vg_try_variant_type_constant("Projection", cache.primary_string, result);
                } else if (vgfast::vtype(base) == Variant::VECTOR4) {
                    // Pass 1: Vector4.x/y/z/w
                    Vector4 v = base;
                    const String &member = cache.lower_string;
                    if (member == "x") result = v.x;
                    else if (member == "y") result = v.y;
                    else if (member == "z") result = v.z;
                    else if (member == "w") result = v.w;
                } else if (vgfast::vtype(base) == Variant::OBJECT) {
                    Object *obj = base;
                    if (obj) {
                        // Node2D/Node3D engine properties (global_position, …)
                        // must not go through Object::get — a VG script instance
                        // get() can return NIL and shadow ClassDB.
                        if (try_native_node_property_get(obj, cache.primary_string, result)) {
                            push_value(result);
                            break;
                        }
                        // VB6 Property Aliasing for common properties (READ)
                        String prop_name = cache.primary_string;
                        bool handled = false;
                        
                        // Text/Caption properties
                        if (prop_name == "Text" || prop_name == "Caption") {
                            result = obj->get("text");
                            handled = true;
                        }
                        // Visibility
                        else if (prop_name == "Visible") {
                            result = obj->get("visible");
                            handled = true;
                        }
                        // Enabled (invert Godot's "disabled")
                        else if (prop_name == "Enabled") {
                            // Try to get disabled property using StringName
                            StringName disabled_sn = StringName("disabled");
                            Variant disabled_val = obj->get(disabled_sn);
                            if (vgfast::vtype(disabled_val) == Variant::BOOL) {
                                result = !(bool)disabled_val;
                            } else {
                                // Fallback: try editable property for LineEdit, etc.
                                StringName editable_sn = StringName("editable");
                                Variant editable_val = obj->get(editable_sn);
                                if (vgfast::vtype(editable_val) == Variant::BOOL) {
                                    result = (bool)editable_val;
                                } else {
                                    result = true; // Default to enabled
                                }
                            }
                            handled = true;
                        }
                        // Position properties
                        else if (prop_name == "Left") {
                            Control* ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                result = ctrl->get_position().x;
                                handled = true;
                            }
                        }
                        else if (prop_name == "Top") {
                            Control* ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                result = ctrl->get_position().y;
                                handled = true;
                            }
                        }
                        // Size properties
                        else if (prop_name == "Width") {
                            Window* win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = (double)win->get_size().x;
                                handled = true;
                            } else {
                                Control* ctrl = Object::cast_to<Control>(obj);
                                if (ctrl) {
                                    result = ctrl->get_size().x;
                                    handled = true;
                                }
                            }
                        }
                        else if (prop_name == "Height") {
                            Window* win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = (double)win->get_size().y;
                                handled = true;
                            } else {
                                Control* ctrl = Object::cast_to<Control>(obj);
                                if (ctrl) {
                                    result = ctrl->get_size().y;
                                    handled = true;
                                }
                            }
                        }
                        // Value property
                        else if (prop_name == "Value" && obj->is_class("Range")) {
                            result = obj->get("value");
                            handled = true;
                        }
                        // ToolTipText → tooltip_text
                        else if (prop_name == "ToolTipText") {
                            result = obj->get("tooltip_text");
                            handled = true;
                        }
                        // TabStop → focus_mode (True = FOCUS_ALL, False = FOCUS_NONE)
                        else if (prop_name == "TabStop") {
                            int fm = (int)obj->get("focus_mode");
                            result = (fm != 0);  // FOCUS_NONE=0
                            handled = true;
                        }
                        // Opacity → modulate.a (0–100 VB6 scale → 0.0–1.0)
                        else if (prop_name == "Opacity") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                result = (int)(ctrl->get_modulate().a * 100.0f);
                                handled = true;
                            }
                        }
                        // MousePointer → mouse_default_cursor_shape
                        else if (prop_name == "MousePointer") {
                            result = obj->get("mouse_default_cursor_shape");
                            handled = true;
                        }
                        // Locked → !editable (TextEdit/LineEdit)
                        else if (prop_name == "Locked") {
                            Variant ed = obj->get("editable");
                            if (vgfast::vtype(ed) == Variant::BOOL) {
                                result = !(bool)ed;
                            } else {
                                result = false;
                            }
                            handled = true;
                        }
                        // MaxLength → max_length (LineEdit)
                        else if (prop_name == "MaxLength") {
                            result = obj->get("max_length");
                            handled = true;
                        }
                        // Alignment → horizontal_alignment
                        else if (prop_name == "Alignment") {
                            result = obj->get("horizontal_alignment");
                            handled = true;
                        }
                        // WordWrap → autowrap_mode (Label)
                        else if (prop_name == "WordWrap") {
                            int mode = (int)obj->get("autowrap_mode");
                            result = (mode != 0);  // OFF=0
                            handled = true;
                        }
                        // FontSize (runtime read)
                        else if (prop_name == "FontSize") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                result = ctrl->get_theme_font_size("font_size");
                                handled = true;
                            }
                        }
                        // ForeColor → theme font_color
                        else if (prop_name == "ForeColor") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                result = ctrl->get_theme_color("font_color");
                                handled = true;
                            }
                        }
                        // BackColor → StyleBox bg_color or self_modulate fallback
                        else if (prop_name == "BackColor") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            // If obj is a Window (form root), target _FormBackground Panel child
                            if (!ctrl) {
                                Window *win = Object::cast_to<Window>(obj);
                                if (win) {
                                    Node *bg = win->find_child("_FormBackground", false, false);
                                    if (bg) ctrl = Object::cast_to<Control>(bg);
                                }
                            }
                            if (ctrl) {
                                String sb_name = (ctrl->get_class() == "Panel") ? "panel" : "normal";
                                Ref<StyleBox> sb = ctrl->get_theme_stylebox(sb_name);
                                if (sb.is_valid()) {
                                    Ref<StyleBoxFlat> sbf = sb;
                                    if (sbf.is_valid()) {
                                        result = sbf->get_bg_color();
                                        handled = true;
                                    }
                                }
                                if (!handled) {
                                    result = ctrl->get_self_modulate();
                                    handled = true;
                                }
                            }
                        }
                        // ---- Font properties ----
                        // FontBold → theme font override embolden > 0
                        else if (prop_name == "FontBold") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Ref<Font> fnt = ctrl->get_theme_font("font");
                                if (fnt.is_valid()) {
                                    Ref<FontVariation> fv = fnt;
                                    if (fv.is_valid()) {
                                        result = fv->get_variation_embolden() > 0.0f;
                                    } else {
                                        Ref<SystemFont> sf = fnt;
                                        if (sf.is_valid()) {
                                            PackedStringArray names = sf->get_font_names();
                                            // Heuristic: check if name contains "Bold"
                                            for (int fi = 0; fi < names.size(); fi++) {
                                                if (String(names[fi]).findn("Bold") >= 0) { result = true; break; }
                                            }
                                            if (vgfast::vtype(result) == Variant::NIL) result = false;
                                        } else {
                                            result = false;
                                        }
                                    }
                                } else {
                                    result = false;
                                }
                                handled = true;
                            }
                        }
                        // FontItalic → theme font override variation_transform skew
                        else if (prop_name == "FontItalic") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Ref<Font> fnt = ctrl->get_theme_font("font");
                                if (fnt.is_valid()) {
                                    Ref<FontVariation> fv = fnt;
                                    if (fv.is_valid()) {
                                        Transform2D t = fv->get_variation_transform();
                                        result = (t[0][1] != 0.0f); // skew indicates italic
                                    } else {
                                        Ref<SystemFont> sf = fnt;
                                        if (sf.is_valid()) {
                                            result = sf->get_font_italic();
                                        } else {
                                            result = false;
                                        }
                                    }
                                } else {
                                    result = false;
                                }
                                handled = true;
                            }
                        }
                        // FontName → system font family name
                        else if (prop_name == "FontName") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Ref<Font> fnt = ctrl->get_theme_font("font");
                                if (fnt.is_valid()) {
                                    Ref<FontVariation> fv = fnt;
                                    if (fv.is_valid()) {
                                        Ref<Font> base = fv->get_base_font();
                                        Ref<SystemFont> sf = base;
                                        if (sf.is_valid()) {
                                            PackedStringArray names = sf->get_font_names();
                                            result = names.size() > 0 ? String(names[0]) : String("");
                                        } else {
                                            result = String("");
                                        }
                                    } else {
                                        Ref<SystemFont> sf = fnt;
                                        if (sf.is_valid()) {
                                            PackedStringArray names = sf->get_font_names();
                                            result = names.size() > 0 ? String(names[0]) : String("");
                                        } else {
                                            result = String("");
                                        }
                                    }
                                } else {
                                    result = String("");
                                }
                                handled = true;
                            }
                        }
                        // FontUnderline → stored as meta (Godot has no native underline on Control fonts)
                        else if (prop_name == "FontUnderline") {
                            result = obj->has_meta("vg_font_underline") ? (bool)obj->get_meta("vg_font_underline") : false;
                            handled = true;
                        }
                        // FontStrikethrough → stored as meta
                        else if (prop_name == "FontStrikethrough") {
                            result = obj->has_meta("vg_font_strikethrough") ? (bool)obj->get_meta("vg_font_strikethrough") : false;
                            handled = true;
                        }
                        // ---- Border / Appearance ----
                        // BorderStyle → 0=None, 1=FixedSingle (check if stylebox has border)
                        else if (prop_name == "BorderStyle") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Ref<StyleBox> sb = ctrl->get_theme_stylebox("normal");
                                Ref<StyleBoxFlat> sbf = sb;
                                if (sbf.is_valid()) {
                                    // If any border width > 0 → FixedSingle (1)
                                    result = (sbf->get_border_width(SIDE_LEFT) > 0 ||
                                              sbf->get_border_width(SIDE_TOP) > 0 ||
                                              sbf->get_border_width(SIDE_RIGHT) > 0 ||
                                              sbf->get_border_width(SIDE_BOTTOM) > 0) ? 1 : 0;
                                } else {
                                    result = 0;
                                }
                                handled = true;
                            }
                        }
                        // Style / Flat → Button.flat
                        else if (prop_name == "Style" || prop_name == "Flat") {
                            Button *btn = Object::cast_to<Button>(obj);
                            if (btn) {
                                result = btn->is_flat();
                                handled = true;
                            }
                        }
                        // ---- TextBox-specific ----
                        // MultiLine → true if the control IS a TextEdit (vs LineEdit)
                        else if (prop_name == "MultiLine") {
                            TextEdit *te = Object::cast_to<TextEdit>(obj);
                            result = (te != nullptr);
                            handled = true;
                        }
                        // ScrollBars → TextEdit scroll settings (0=None,1=Horiz,2=Vert,3=Both)
                        else if (prop_name == "ScrollBars") {
                            TextEdit *te = Object::cast_to<TextEdit>(obj);
                            if (te) {
                                if (te->has_meta("vg_scrollbars")) result = (int)te->get_meta("vg_scrollbars"); else result = 2;
                                handled = true;
                            }
                        }
                        // PasswordChar → LineEdit secret_character
                        else if (prop_name == "PasswordChar") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                if (le->is_secret()) {
                                    result = String(le->get("secret_character"));
                                } else {
                                    result = String("");
                                }
                                handled = true;
                            }
                        }
                        // PlaceholderText → placeholder_text
                        else if (prop_name == "PlaceholderText") {
                            result = obj->get("placeholder_text");
                            handled = true;
                        }
                        // Editable → editable (direct, not inverted like Locked)
                        else if (prop_name == "Editable") {
                            Variant ed = obj->get("editable");
                            if (vgfast::vtype(ed) == Variant::BOOL) {
                                result = ed;
                            } else {
                                result = true;
                            }
                            handled = true;
                        }
                        // SelStart → caret column / selection start
                        else if (prop_name == "SelStart") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                if (le->has_selection()) {
                                    // selection_begin gives the start of the selection
                                    result = le->get("caret_column");
                                } else {
                                    result = le->get_caret_column();
                                }
                                handled = true;
                            } else {
                                TextEdit *te = Object::cast_to<TextEdit>(obj);
                                if (te) {
                                    result = te->get_caret_column();
                                    handled = true;
                                }
                            }
                        }
                        // SelLength → length of current selection
                        else if (prop_name == "SelLength") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                if (le->has_selection()) {
                                    String sel = le->get_selected_text();
                                    result = sel.length();
                                } else {
                                    result = 0;
                                }
                                handled = true;
                            } else {
                                TextEdit *te = Object::cast_to<TextEdit>(obj);
                                if (te) {
                                    String sel = te->get_selected_text();
                                    result = sel.length();
                                    handled = true;
                                }
                            }
                        }
                        // SelText → selected text content
                        else if (prop_name == "SelText") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                result = le->get_selected_text();
                                handled = true;
                            } else {
                                TextEdit *te = Object::cast_to<TextEdit>(obj);
                                if (te) {
                                    result = te->get_selected_text();
                                    handled = true;
                                }
                            }
                        }
                        // ---- Picture / Icon ----
                        // Picture → TextureRect.texture or meta path
                        else if (prop_name == "Picture") {
                            TextureRect *tr = Object::cast_to<TextureRect>(obj);
                            if (tr) {
                                result = Variant(tr->get_texture());
                                handled = true;
                            } else if (obj->has_meta("vg_picture_path")) {
                                result = obj->get_meta("vg_picture_path");
                                handled = true;
                            }
                        }
                        // Icon → Button.icon
                        else if (prop_name == "Icon") {
                            Button *btn = Object::cast_to<Button>(obj);
                            if (btn) {
                                result = Variant(btn->get_button_icon());
                                handled = true;
                            }
                        }
                        // ---- Tag (generic user data) ----
                        else if (prop_name == "Tag") {
                            result = obj->has_meta("vg_tag") ? obj->get_meta("vg_tag") : Variant();
                            handled = true;
                        }
                        // ---- Timer properties ----
                        // Interval → wait_time * 1000 (Godot seconds → VB6 milliseconds)
                        else if (prop_name == "Interval") {
                            Timer *tmr = Object::cast_to<Timer>(obj);
                            if (tmr) {
                                result = (int)(tmr->get_wait_time() * 1000.0);
                                handled = true;
                            }
                        }
                        // OneShot → one_shot (Timer)
                        else if (prop_name == "OneShot") {
                            Timer *tmr = Object::cast_to<Timer>(obj);
                            if (tmr) {
                                result = tmr->is_one_shot();
                                handled = true;
                            }
                        }
                        // Autostart → autostart (Timer)
                        else if (prop_name == "Autostart") {
                            Timer *tmr = Object::cast_to<Timer>(obj);
                            if (tmr) {
                                result = tmr->has_autostart();
                                handled = true;
                            }
                        }
                        // ---- ListBox / ComboBox properties ----
                        // ListCount → item_count (ItemList / OptionButton)
                        else if (prop_name == "ListCount") {
                            ItemList *il = Object::cast_to<ItemList>(obj);
                            if (il) {
                                result = il->get_item_count();
                                handled = true;
                            } else {
                                OptionButton *ob = Object::cast_to<OptionButton>(obj);
                                if (ob) {
                                    result = ob->get_item_count();
                                    handled = true;
                                }
                            }
                        }
                        // ListIndex → selected index
                        else if (prop_name == "ListIndex") {
                            ItemList *il = Object::cast_to<ItemList>(obj);
                            if (il) {
                                PackedInt32Array sel = il->get_selected_items();
                                result = sel.size() > 0 ? (int)sel[0] : -1;
                                handled = true;
                            } else {
                                OptionButton *ob = Object::cast_to<OptionButton>(obj);
                                if (ob) {
                                    result = ob->get_selected();
                                    handled = true;
                                }
                            }
                        }
                        // Sorted → meta flag (ItemList)
                        else if (prop_name == "Sorted") {
                            result = obj->has_meta("vg_sorted") ? (bool)obj->get_meta("vg_sorted") : false;
                            handled = true;
                        }
                        // ---- AutoSize / ClipText ----
                        // AutoSize → Label clip_text inverted
                        else if (prop_name == "AutoSize") {
                            Label *lbl = Object::cast_to<Label>(obj);
                            if (lbl) {
                                result = (lbl->get_autowrap_mode() == TextServer::AUTOWRAP_OFF &&
                                          !lbl->is_clipping_text());
                                handled = true;
                            }
                        }
                        // ClipText → Button clip_text
                        else if (prop_name == "ClipText") {
                            Button *btn = Object::cast_to<Button>(obj);
                            if (btn) {
                                result = btn->get_clip_text();
                                handled = true;
                            }
                        }
                        // ---- Form-level properties (Window) ----
                        // WindowState → 0=Normal, 1=Minimized, 2=Maximized
                        else if (prop_name == "WindowState") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                if (win->get_mode() == Window::MODE_MINIMIZED) result = 1;
                                else if (win->get_mode() == Window::MODE_MAXIMIZED) result = 2;
                                else result = 0;
                                handled = true;
                            }
                        }
                        // ShowInTaskbar → Window flag (always_on_top inverse proxy)
                        else if (prop_name == "ShowInTaskbar") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = !win->get_flag(Window::FLAG_NO_FOCUS);
                                handled = true;
                            }
                        }
                        // Moveable → Window unresizable inverse
                        else if (prop_name == "Moveable") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = !win->get_flag(Window::FLAG_RESIZE_DISABLED);
                                handled = true;
                            }
                        }
                        // MinButton → Window flag
                        else if (prop_name == "MinButton") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = !win->get_flag(Window::FLAG_RESIZE_DISABLED);
                                handled = true;
                            }
                        }
                        // MaxButton → Window flag
                        else if (prop_name == "MaxButton") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = !win->get_flag(Window::FLAG_RESIZE_DISABLED);
                                handled = true;
                            }
                        }
                        // ControlBox → borderless inverse
                        else if (prop_name == "ControlBox") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                result = !win->get_flag(Window::FLAG_BORDERLESS);
                                handled = true;
                            }
                        }
                        // ---- Misc ----
                        // ZOrder / ZIndex → z_index (Control/Node2D)
                        else if (prop_name == "ZOrder" || prop_name == "ZIndex") {
                            result = obj->get("z_index");
                            handled = true;
                        }
                        // Rotation → rotation_degrees (Control)
                        else if (prop_name == "Rotation") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                result = Math::rad_to_deg(ctrl->get_rotation());
                                handled = true;
                            }
                        }
                        // hWnd → instance ID (compatibility alias)
                        else if (prop_name == "hWnd") {
                            result = (int64_t)obj->get_instance_id();
                            handled = true;
                        }
                        // Name → node name
                        else if (prop_name == "Name") {
                            Node *node = Object::cast_to<Node>(obj);
                            if (node) {
                                result = node->get_name();
                                handled = true;
                            }
                        }
                        // ---- New properties (v4.4.0) ----
                        // BackStyle: 0=Transparent, 1=Opaque
                        else if (prop_name == "BackStyle") {
                            result = obj->has_meta("vg_backstyle") ? (int)obj->get_meta("vg_backstyle") : 1;
                            handled = true;
                        }
                        // Appearance: 0=Flat, 1=3D
                        else if (prop_name == "Appearance") {
                            result = obj->has_meta("vg_appearance") ? (int)obj->get_meta("vg_appearance") : 1;
                            handled = true;
                        }
                        // TabIndex
                        else if (prop_name == "TabIndex") {
                            result = obj->has_meta("vg_tabindex") ? (int)obj->get_meta("vg_tabindex") : 0;
                            handled = true;
                        }
                        // Parent — returns parent Node
                        else if (prop_name == "Parent") {
                            Node *node = Object::cast_to<Node>(obj);
                            if (node && node->get_parent()) {
                                result = Variant(node->get_parent());
                            }
                            handled = true;
                        }
                        // Container — returns parent container
                        else if (prop_name == "Container") {
                            Node *node = Object::cast_to<Node>(obj);
                            if (node && node->get_parent()) {
                                result = Variant(node->get_parent());
                            }
                            handled = true;
                        }
                        // Index (control array index)
                        else if (prop_name == "Index") {
                            result = obj->has_meta("vg_index") ? (int)obj->get_meta("vg_index") : -1;
                            handled = true;
                        }
                        // DragMode: 0=Manual, 1=Automatic
                        else if (prop_name == "DragMode") {
                            result = obj->has_meta("vg_dragmode") ? (int)obj->get_meta("vg_dragmode") : 0;
                            handled = true;
                        }
                        // ---- Custom control VG_Properties support ----
                        // If the node has a "VG_Properties" meta dictionary, look
                        // up the VB6 property name there.  The dictionary maps
                        //   "PropertyName" → "godot_property"       (on self)
                        //   "PropertyName" → "Child:godot_property"  (on child)
                        if (!handled) {
                            Node *node = Object::cast_to<Node>(obj);
                            if (node && node->has_meta("VG_Properties")) {
                                Dictionary vgp = node->get_meta("VG_Properties");
                                if (vgp.has(prop_name)) {
                                    String mapping = vgp[prop_name];
                                    int colon = mapping.find(":");
                                    if (colon >= 0) {
                                        String child_path = mapping.substr(0, colon);
                                        String gprop = mapping.substr(colon + 1);
                                        Node *child = node->find_child(child_path, false, false);
                                        if (!child) child = node->get_node_or_null(NodePath(child_path));
                                        if (child) {
                                            result = child->get(gprop);
                                            handled = true;
                                        }
                                    } else {
                                        result = obj->get(mapping);
                                        handled = true;
                                    }
                                }
                            }
                        }
                        
                        if (handled) {
                            push_value(result);
                            break;
                        }
                        
                        StringName class_name = StringName(obj->get_class());
                        const int class_pref_idx = resolve_class_preference(cache, class_name);
                        auto set_class_pref = [&](MemberNameCacheEntry::AccessPreference p) {
                            if (class_pref_idx < cache.class_preferences.size()) {
                                cache.class_preferences.write[class_pref_idx].preference = p;
                            }
                        };
                        auto read_engine_prop = [&](const StringName &name) -> Variant {
                            Variant value;
                            if (try_native_node_property_get(obj, String(name), value)) {
                                return value;
                            }
                            value = obj->get(name);
                            if (vgfast::vtype(value) != Variant::NIL) {
                                return value;
                            }
                            return ClassDB::class_get_property(obj, name);
                        };
                        auto try_primary = [&]() -> bool {
                            Variant value = read_engine_prop(cache.primary_name);
                            if (vgfast::vtype(value) != Variant::NIL) {
                                result = value;
                                set_class_pref(MemberNameCacheEntry::AccessPreference::PRIMARY);
                                return true;
                            }
                            return false;
                        };
                        auto try_snake = [&]() -> bool {
                            if (!ensure_snake_case(cache)) {
                                return false;
                            }
                            Variant value = read_engine_prop(cache.snake_name);
                            if (vgfast::vtype(value) != Variant::NIL) {
                                result = value;
                                set_class_pref(MemberNameCacheEntry::AccessPreference::SNAKE);
                                return true;
                            }
                            return false;
                        };

                        switch (cache.class_preferences[class_pref_idx].preference) {
                            case MemberNameCacheEntry::AccessPreference::SNAKE:
                                if (try_snake()) {
                                    break;
                                }
                                try_primary();
                                break;
                            case MemberNameCacheEntry::AccessPreference::PRIMARY:
                                if (try_primary()) {
                                    break;
                                }
                                try_snake();
                                break;
                            default:
                                if (!try_primary()) {
                                    try_snake();
                                }
                                break;
                        }
                        // Fallback: if result is still NIL, try class integer constants
                        // This handles ClassName.ENUM_VALUE (e.g. Input.MOUSE_MODE_CAPTURED)
                        // Try as-is first, then UPPER_CASE (tokeniser normalises keywords
                        // like READ → "Read" but Godot constants are ALL_CAPS).
                        if (vgfast::vtype(result) == Variant::NIL && obj) {
                            StringName cn = obj->get_class();
                            StringName mname = cache.primary_string;
                            if (!ClassDB::class_has_integer_constant(cn, mname)) {
                                mname = String(mname).to_upper();
                            }
                            if (ClassDB::class_has_integer_constant(cn, mname)) {
                                result = (int)ClassDB::class_get_integer_constant(cn, mname);
                            }
                        }
                        // VB6-style child control access: Me.btnPlay, Form1.txtName
                        // If the property wasn't found on the object, try find_child()
                        // to locate a child node with that name.
                        if (vgfast::vtype(result) == Variant::NIL && obj) {
                            Node *node = Object::cast_to<Node>(obj);
                            if (node) {
                                Node *child = node->find_child(cache.primary_string, true, false);
                                if (child) {
                                    result = Variant(child);
                                }
                            }
                        }
                    }
                }
                push_value(result);
                break;
            }
            VG_CASE(vg_op_set_member, OP_SET_MEMBER): {
                PROFILE_OPCODE(SetMember);
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                int member_idx = idx;
                if (member_idx < 0 || member_idx >= chunk->constants.size()) {
                    raise_error("Invalid member constant index");
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                MemberNameCacheEntry &cache = ensure_member_cache_entry(member_idx);
                if (vgfast::g_layout_ok) {
                    // Numeric axis write into a tuple: patch the base slot in
                    // place and drop the value slot.
                    Variant &vv = vm.stack.back();
                    Variant *bp = &vm.stack[vm.stack.size() - 2];
                    const Variant::Type vt = vgfast::vtype(vv);
                    const Variant::Type bt = vgfast::vtype(*bp);
                    if (vt == Variant::INT || vt == Variant::FLOAT) {
                        const double d = vgfast::vnum(vv);
                        bool done = true;
                        if (bt == Variant::VECTOR2 && (cache.axis == 0 || cache.axis == 1)) {
                            Vector2 v = vgfast::vvec2(*bp);
                            v[cache.axis] = (real_t)d;
                            vgfast::raw_init_vector2(bp, v);
                        } else if (bt == Variant::VECTOR3 && cache.axis >= 0 && cache.axis <= 2) {
                            Vector3 v = vgfast::vvec3(*bp);
                            v[cache.axis] = (real_t)d;
                            vgfast::raw_init_vector3(bp, v);
                        } else if (bt == Variant::COLOR && cache.color_axis >= 0) {
                            Color c = vgfast::vcolor(*bp);
                            c.components[cache.color_axis] = (float)d;
                            vgfast::raw_init_color(bp, c);
                        } else {
                            done = false;
                        }
                        if (done) {
                            vm.stack.pop_back();
                            break;
                        }
                    }
                }
                Variant value = pop_value();
                Variant base = pop_value();
                {
                    const Variant::Type bt = vgfast::vtype(base);
                    if (bt == Variant::VECTOR2 && (cache.axis == 0 || cache.axis == 1)) {
                        Vector2 v = vgfast::vvec2(base);
                        v[cache.axis] = (real_t)(double)value;
                        push_value(Variant(v));
                        break;
                    }
                    if (bt == Variant::VECTOR3 && cache.axis >= 0 && cache.axis <= 2) {
                        Vector3 v = vgfast::vvec3(base);
                        v[cache.axis] = (real_t)(double)value;
                        push_value(Variant(v));
                        break;
                    }
                    if (bt == Variant::COLOR && cache.color_axis >= 0) {
                        Color c = vgfast::vcolor(base);
                        c.components[cache.color_axis] = (float)(double)value;
                        push_value(Variant(c));
                        break;
                    }
                }
                // VG class instance (object ID is an integer)
                if (vgfast::vtype(base) == Variant::INT) {
                    int obj_id = (int)base;
                    if (object_instances.has(obj_id)) {
                        set_object_member(obj_id, cache.primary_string, value);
                        push_value(base);  // Push base back (object ID unchanged)
                        break;
                    }
                }
                if (vgfast::vtype(base) == Variant::DICTIONARY) {
                    Dictionary *dict = VariantInternal::get_dictionary(&base);
                    if (dict->has(STRUCT_TYPE_KEY_CSTR)) {
                        String member_name = cache.primary_string;
                        value = coerce_struct_member((*dict)[STRUCT_TYPE_KEY_CSTR], member_name, value, &member_name);
                        (*dict)[member_name] = value;
                    } else {
                        (*dict)[cache.primary_string] = value;
                    }
                    push_value(base);  // Push modified dictionary back
                } else if (vgfast::vtype(base) == Variant::VECTOR2) {
                    // Value types need to be reconstructed
                    Vector2 vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") vec.x = (real_t)(double)value;
                    else if (member == "y") vec.y = (real_t)(double)value;
                    push_value(vec);
                } else if (vgfast::vtype(base) == Variant::VECTOR3) {
                    Vector3 vec = base;
                    const String &member = cache.lower_string;
                    if (member == "x") vec.x = (real_t)(double)value;
                    else if (member == "y") vec.y = (real_t)(double)value;
                    else if (member == "z") vec.z = (real_t)(double)value;
                    push_value(vec);
                } else if (vgfast::vtype(base) == Variant::COLOR) {
                    Color col = base;
                    const String &member = cache.lower_string;
                    if (member == "r" || member == "red") col.r = (float)(double)value;
                    else if (member == "g" || member == "green") col.g = (float)(double)value;
                    else if (member == "b" || member == "blue") col.b = (float)(double)value;
                    else if (member == "a" || member == "alpha") col.a = (float)(double)value;
                    push_value(col);
                } else if (vgfast::vtype(base) == Variant::RECT2 ||
                        vgfast::vtype(base) == Variant::RECT2I ||
                        vgfast::vtype(base) == Variant::PROJECTION) {
                    bool valid = false;
                    base.set_named(cache.lower_string, value, valid);
                    if (!valid) {
                        raise_error("Invalid member assignment: " + cache.primary_string, 438);
                        if (try_recover_error(Variant(), false)) break;
                        success = false;
                        goto cleanup;
                    }
                    push_value(base);
                } else if (vgfast::vtype(base) == Variant::QUATERNION) {
                    Quaternion q = base;
                    const String &member = cache.lower_string;
                    if (member == "x") q.x = (real_t)(double)value;
                    else if (member == "y") q.y = (real_t)(double)value;
                    else if (member == "z") q.z = (real_t)(double)value;
                    else if (member == "w") q.w = (real_t)(double)value;
                    push_value(q);
                } else if (vgfast::vtype(base) == Variant::PLANE) {
                    Plane pl = base;
                    const String &member = cache.lower_string;
                    if (member == "normal") pl.normal = (Vector3)value;
                    else if (member == "d") pl.d = (real_t)(double)value;
                    else if (member == "x") pl.normal.x = (real_t)(double)value;
                    else if (member == "y") pl.normal.y = (real_t)(double)value;
                    else if (member == "z") pl.normal.z = (real_t)(double)value;
                    push_value(pl);
                } else if (vgfast::vtype(base) == Variant::AABB) {
                    AABB box = base;
                    const String &member = cache.lower_string;
                    if (member == "position") box.position = (Vector3)value;
                    else if (member == "size") box.size = (Vector3)value;
                    push_value(box);
                } else if (vgfast::vtype(base) == Variant::TRANSFORM2D) {
                    Transform2D t = base;
                    const String &member = cache.lower_string;
                    if (member == "origin") t.set_origin((Vector2)value);
                    else if (member == "x") t.columns[0] = (Vector2)value;
                    else if (member == "y") t.columns[1] = (Vector2)value;
                    push_value(t);
                } else if (vgfast::vtype(base) == Variant::TRANSFORM3D) {
                    Transform3D t = base;
                    const String &member = cache.lower_string;
                    if (member == "origin") t.origin = (Vector3)value;
                    else if (member == "basis") t.basis = (Basis)value;
                    push_value(t);
                } else if (vgfast::vtype(base) == Variant::BASIS) {
                    Basis b = base;
                    const String &member = cache.lower_string;
                    if (member == "x") b.set_column(0, (Vector3)value);
                    else if (member == "y") b.set_column(1, (Vector3)value);
                    else if (member == "z") b.set_column(2, (Vector3)value);
                    push_value(b);
                } else if (vgfast::vtype(base) == Variant::VECTOR4) {
                    Vector4 v = base;
                    const String &member = cache.lower_string;
                    if (member == "x") v.x = (real_t)(double)value;
                    else if (member == "y") v.y = (real_t)(double)value;
                    else if (member == "z") v.z = (real_t)(double)value;
                    else if (member == "w") v.w = (real_t)(double)value;
                    push_value(v);
                } else if (vgfast::vtype(base) == Variant::OBJECT) {
                    Object *obj = base;
                    if (obj) {
                        if (try_native_node_property_set(obj, cache.primary_string, value)) {
                            push_value(base);
                            break;
                        }
                        // VB6 Property Aliasing for common properties
                        String prop_name = cache.primary_string;
                        String godot_prop;
                        
                        // Text/Caption properties
                        if (prop_name == "Text" || prop_name == "Caption") {
                            godot_prop = "text";
                        }
                        // Visibility
                        else if (prop_name == "Visible") {
                            godot_prop = "visible";
                        }
                        // Enabled/Disabled
                        else if (prop_name == "Enabled") {
                            // Check if object has "disabled" property (Button, CheckBox, etc.)
                            // or "editable" property (LineEdit, TextEdit)
                            Variant test_disabled = obj->get("disabled");
                            if (vgfast::vtype(test_disabled) == Variant::BOOL) {
                                godot_prop = "disabled";
                                // Invert the boolean for Godot's "disabled" property
                                value = !(bool)value;
                            } else {
                                // Try editable for LineEdit/TextEdit
                                Variant test_editable = obj->get("editable");
                                if (vgfast::vtype(test_editable) == Variant::BOOL) {
                                    godot_prop = "editable";
                                    // editable is not inverted (Enabled=True means editable=True)
                                }
                            }
                        }
                        // Position properties
                        else if (prop_name == "Left") {
                            Node* node = Object::cast_to<Node>(obj);
                            Control* ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Vector2 pos = ctrl->get_position();
                                pos.x = (real_t)(double)value;
                                ctrl->set_position(pos);
                                push_value(base);
                                break;
                            }
                        }
                        else if (prop_name == "Top") {
                            Control* ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Vector2 pos = ctrl->get_position();
                                pos.y = (real_t)(double)value;
                                ctrl->set_position(pos);
                                push_value(base);
                                break;
                            }
                        }
                        // Size properties
                        else if (prop_name == "Width") {
                            Control* ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Vector2 sz = ctrl->get_size();
                                sz.x = (real_t)(double)value;
                                ctrl->set_size(sz);
                                push_value(base);
                                break;
                            }
                        }
                        else if (prop_name == "Height") {
                            Control* ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Vector2 sz = ctrl->get_size();
                                sz.y = (real_t)(double)value;
                                ctrl->set_size(sz);
                                push_value(base);
                                break;
                            }
                        }
                        // Value property (for sliders, spinboxes, progress bars)
                        else if (prop_name == "Value" && obj->is_class("Range")) {
                            godot_prop = "value";
                        }
                        // ToolTipText → tooltip_text
                        else if (prop_name == "ToolTipText") {
                            godot_prop = "tooltip_text";
                        }
                        // TabStop → focus_mode (True = FOCUS_ALL=2, False = FOCUS_NONE=0)
                        else if (prop_name == "TabStop") {
                            int mode = (bool)value ? 2 : 0;  // FOCUS_ALL=2, FOCUS_NONE=0
                            obj->set("focus_mode", mode);
                            push_value(base);
                            break;
                        }
                        // Opacity → modulate.a (0–100 VB6 → 0.0–1.0)
                        else if (prop_name == "Opacity") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Color mod = ctrl->get_modulate();
                                mod.a = CLAMP((double)value / 100.0, 0.0, 1.0);
                                ctrl->set_modulate(mod);
                            }
                            push_value(base);
                            break;
                        }
                        // MousePointer → mouse_default_cursor_shape
                        else if (prop_name == "MousePointer") {
                            godot_prop = "mouse_default_cursor_shape";
                        }
                        // Locked → !editable (TextEdit/LineEdit)
                        else if (prop_name == "Locked") {
                            Variant test_ed = obj->get("editable");
                            if (vgfast::vtype(test_ed) == Variant::BOOL) {
                                obj->set("editable", !(bool)value);
                            }
                            push_value(base);
                            break;
                        }
                        // MaxLength → max_length (LineEdit)
                        else if (prop_name == "MaxLength") {
                            godot_prop = "max_length";
                        }
                        // Alignment → horizontal_alignment
                        else if (prop_name == "Alignment") {
                            godot_prop = "horizontal_alignment";
                        }
                        // WordWrap → autowrap_mode (True=WORD_SMART=3, False=OFF=0)
                        else if (prop_name == "WordWrap") {
                            int mode = (bool)value ? 3 : 0;  // AUTOWRAP_WORD_SMART=3
                            obj->set("autowrap_mode", mode);
                            push_value(base);
                            break;
                        }
                        // FontSize → theme_override font size
                        else if (prop_name == "FontSize") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                ctrl->add_theme_font_size_override("font_size", (int)value);
                            }
                            push_value(base);
                            break;
                        }
                        // ForeColor → theme_override font_color
                        else if (prop_name == "ForeColor") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                Color c = value;
                                ctrl->add_theme_color_override("font_color", c);
                            }
                            push_value(base);
                            break;
                        }
                        // BackColor → StyleBox override bg_color
                        else if (prop_name == "BackColor") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            bool is_form_background = false;
                            // If obj is a Window (form root), target _FormBackground Panel child
                            if (!ctrl) {
                                Window *win = Object::cast_to<Window>(obj);
                                if (win) {
                                    Node *bg = win->find_child("_FormBackground", false, false);
                                    if (bg) {
                                        ctrl = Object::cast_to<Control>(bg);
                                        is_form_background = true;
                                    }
                                }
                            }
                            if (ctrl) {
                                Color c = value;
                                // Panel uses "panel" theme stylebox, other Controls use "normal"
                                bool is_panel = (ctrl->get_class() == "Panel");
                                String sb_name = is_panel ? "panel" : "normal";

                                // Helper: create a StyleBoxFlat with the given color,
                                // cloning from the existing stylebox if possible.
                                auto make_color_sbf = [&](const String &name) -> Ref<StyleBoxFlat> {
                                    Ref<StyleBoxFlat> sbf;
                                    Ref<StyleBox> existing = ctrl->get_theme_stylebox(name);
                                    if (existing.is_valid()) {
                                        Ref<StyleBoxFlat> ef = existing;
                                        if (ef.is_valid()) sbf = ef->duplicate();
                                    }
                                    if (sbf.is_null()) sbf.instantiate();
                                    sbf->set_bg_color(c);
                                    return sbf;
                                };

                                Ref<StyleBoxFlat> sbf = make_color_sbf(sb_name);
                                ctrl->add_theme_stylebox_override(sb_name, sbf);

                                // For Button-like controls, also override hover/pressed/disabled
                                // so the color persists across all interaction states.
                                if (!is_panel) {
                                    static const char* extra_states[] = {"hover", "pressed", "disabled", nullptr};
                                    for (int si = 0; extra_states[si]; si++) {
                                        Ref<StyleBoxFlat> state_sbf = make_color_sbf(extra_states[si]);
                                        ctrl->add_theme_stylebox_override(extra_states[si], state_sbf);
                                    }
                                }

                                // Immediately update the theme cache so that the new
                                // stylebox is used during the next force_draw() or
                                // normal render.  add_theme_stylebox_override() defers
                                // the NOTIFICATION_THEME_CHANGED via call_deferred,
                                // which means force_draw() in MsgBox would still see
                                // the OLD theme cache.  Sending the notification now
                                // forces an immediate cache update.
                                ctrl->notification(Control::NOTIFICATION_THEME_CHANGED);

                                // Force immediate visual update ONLY for the form
                                // background Panel.  For other controls (Button, etc.)
                                // canvas_item_clear is destructive — it wipes text,
                                // icons, and all child drawing.  Those controls will
                                // re-draw properly on force_draw() since the theme
                                // cache is now up-to-date.
                                if (is_form_background) {
                                    RID ci = ctrl->get_canvas_item();
                                    if (ci.is_valid()) {
                                        RenderingServer::get_singleton()->canvas_item_clear(ci);
                                        sbf->draw(ci, Rect2(Vector2(), ctrl->get_size()));
                                    }
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // ---- Font properties (SET) ----
                        // FontBold → create/modify FontVariation with embolden
                        else if (prop_name == "FontBold") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                bool bold = (bool)value;
                                Ref<Font> existing = ctrl->get_theme_font("font");
                                Ref<FontVariation> fv;
                                if (existing.is_valid()) {
                                    fv = existing;
                                }
                                if (fv.is_null()) {
                                    fv.instantiate();
                                    if (existing.is_valid()) fv->set_base_font(existing);
                                }
                                fv->set_variation_embolden(bold ? 1.2f : 0.0f);
                                ctrl->add_theme_font_override("font", fv);
                            }
                            push_value(base);
                            break;
                        }
                        // FontItalic → create/modify FontVariation with skew transform
                        else if (prop_name == "FontItalic") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                bool italic = (bool)value;
                                Ref<Font> existing = ctrl->get_theme_font("font");
                                Ref<FontVariation> fv;
                                if (existing.is_valid()) {
                                    fv = existing;
                                }
                                if (fv.is_null()) {
                                    fv.instantiate();
                                    if (existing.is_valid()) fv->set_base_font(existing);
                                }
                                Transform2D t = Transform2D();
                                if (italic) {
                                    t[0][1] = 0.2f; // skew for italic effect
                                }
                                fv->set_variation_transform(t);
                                ctrl->add_theme_font_override("font", fv);
                            }
                            push_value(base);
                            break;
                        }
                        // FontName → create SystemFont with given family name
                        else if (prop_name == "FontName") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                String font_name = value;
                                Ref<SystemFont> sf;
                                sf.instantiate();
                                PackedStringArray names;
                                names.push_back(font_name);
                                sf->set_font_names(names);
                                // Preserve existing bold/italic via FontVariation wrapper
                                Ref<Font> existing = ctrl->get_theme_font("font");
                                Ref<FontVariation> fv_existing;
                                if (existing.is_valid()) fv_existing = existing;
                                if (fv_existing.is_valid()) {
                                    // Keep the variation, just swap base font
                                    Ref<FontVariation> fv;
                                    fv.instantiate();
                                    fv->set_base_font(sf);
                                    fv->set_variation_embolden(fv_existing->get_variation_embolden());
                                    fv->set_variation_transform(fv_existing->get_variation_transform());
                                    ctrl->add_theme_font_override("font", fv);
                                } else {
                                    ctrl->add_theme_font_override("font", sf);
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // FontUnderline → stored as meta (no native Godot support on Control fonts)
                        else if (prop_name == "FontUnderline") {
                            obj->set_meta("vg_font_underline", (bool)value);
                            push_value(base);
                            break;
                        }
                        // FontStrikethrough → stored as meta
                        else if (prop_name == "FontStrikethrough") {
                            obj->set_meta("vg_font_strikethrough", (bool)value);
                            push_value(base);
                            break;
                        }
                        // ---- Border / Appearance (SET) ----
                        // BorderStyle → 0=None (remove borders), 1=FixedSingle (1px border)
                        else if (prop_name == "BorderStyle") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                int bs = (int)value;
                                String sb_name = "normal";
                                Ref<StyleBox> existing = ctrl->get_theme_stylebox(sb_name);
                                Ref<StyleBoxFlat> sbf;
                                if (existing.is_valid()) {
                                    sbf = existing;
                                    if (sbf.is_valid()) sbf = sbf->duplicate();
                                }
                                if (sbf.is_null()) sbf.instantiate();
                                if (bs == 0) {
                                    sbf->set_border_width(SIDE_LEFT, 0);
                                    sbf->set_border_width(SIDE_TOP, 0);
                                    sbf->set_border_width(SIDE_RIGHT, 0);
                                    sbf->set_border_width(SIDE_BOTTOM, 0);
                                } else {
                                    sbf->set_border_width(SIDE_LEFT, 1);
                                    sbf->set_border_width(SIDE_TOP, 1);
                                    sbf->set_border_width(SIDE_RIGHT, 1);
                                    sbf->set_border_width(SIDE_BOTTOM, 1);
                                    sbf->set_border_color(Color(0, 0, 0));
                                }
                                ctrl->add_theme_stylebox_override(sb_name, sbf);
                                ctrl->notification(Control::NOTIFICATION_THEME_CHANGED);
                            }
                            push_value(base);
                            break;
                        }
                        // Style / Flat → Button.flat
                        else if (prop_name == "Style" || prop_name == "Flat") {
                            Button *btn = Object::cast_to<Button>(obj);
                            if (btn) {
                                btn->set_flat((bool)value);
                            }
                            push_value(base);
                            break;
                        }
                        // ---- TextBox-specific (SET) ----
                        // ScrollBars → TextEdit (placeholder — Godot always has vert scroll)
                        else if (prop_name == "ScrollBars") {
                            // Godot TextEdit doesn't expose h/v scroll toggles directly;
                            // store as meta for design-time reference.
                            obj->set_meta("vg_scrollbars", (int)value);
                            push_value(base);
                            break;
                        }
                        // PasswordChar → LineEdit secret + secret_character
                        else if (prop_name == "PasswordChar") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                String ch = value;
                                if (ch.is_empty()) {
                                    le->set_secret(false);
                                } else {
                                    le->set_secret(true);
                                    le->set("secret_character", String(String::chr(ch[0])));
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // PlaceholderText → placeholder_text
                        else if (prop_name == "PlaceholderText") {
                            godot_prop = "placeholder_text";
                        }
                        // Editable → editable (direct)
                        else if (prop_name == "Editable") {
                            godot_prop = "editable";
                        }
                        // SelStart → set caret column
                        else if (prop_name == "SelStart") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                le->set_caret_column((int)value);
                            } else {
                                TextEdit *te = Object::cast_to<TextEdit>(obj);
                                if (te) {
                                    te->set_caret_column((int)value);
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // SelLength → select from current caret
                        else if (prop_name == "SelLength") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                int start = le->get_caret_column();
                                le->select(start, start + (int)value);
                            } else {
                                TextEdit *te = Object::cast_to<TextEdit>(obj);
                                if (te) {
                                    int col = te->get_caret_column();
                                    int line = te->get_caret_line();
                                    te->select(line, col, line, col + (int)value);
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // SelText → replace selected text
                        else if (prop_name == "SelText") {
                            LineEdit *le = Object::cast_to<LineEdit>(obj);
                            if (le) {
                                if (le->has_selection()) {
                                    le->delete_text(le->get_selection_from_column(), le->get_selection_to_column());
                                    le->insert_text_at_caret(String(value));
                                } else {
                                    le->insert_text_at_caret(String(value));
                                }
                            } else {
                                TextEdit *te = Object::cast_to<TextEdit>(obj);
                                if (te) {
                                    te->insert_text_at_caret(String(value));
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // ---- Picture / Icon (SET) ----
                        // Picture → load texture from path and set on TextureRect
                        else if (prop_name == "Picture") {
                            TextureRect *tr = Object::cast_to<TextureRect>(obj);
                            if (tr) {
                                if (vgfast::vtype(value) == Variant::STRING) {
                                    String path = value;
                                    Ref<Texture2D> tex = ResourceLoader::get_singleton()->load(path);
                                    if (tex.is_valid()) tr->set_texture(tex);
                                    obj->set_meta("vg_picture_path", path);
                                } else if (vgfast::vtype(value) == Variant::OBJECT) {
                                    Ref<Texture2D> tex = value;
                                    if (tex.is_valid()) tr->set_texture(tex);
                                }
                            } else {
                                // For non-TextureRect, store path as meta
                                obj->set_meta("vg_picture_path", String(value));
                            }
                            push_value(base);
                            break;
                        }
                        // Icon → Button icon
                        else if (prop_name == "Icon") {
                            Button *btn = Object::cast_to<Button>(obj);
                            if (btn) {
                                if (vgfast::vtype(value) == Variant::STRING) {
                                    String path = value;
                                    Ref<Texture2D> tex = ResourceLoader::get_singleton()->load(path);
                                    if (tex.is_valid()) btn->set_button_icon(tex);
                                } else if (vgfast::vtype(value) == Variant::OBJECT) {
                                    Ref<Texture2D> tex = value;
                                    if (tex.is_valid()) btn->set_button_icon(tex);
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // ---- Tag (SET) ----
                        else if (prop_name == "Tag") {
                            obj->set_meta("vg_tag", value);
                            push_value(base);
                            break;
                        }
                        // ---- Timer properties (SET) ----
                        // Interval → wait_time (VB6 milliseconds → Godot seconds)
                        else if (prop_name == "Interval") {
                            Timer *tmr = Object::cast_to<Timer>(obj);
                            if (tmr) {
                                double ms = (double)value;
                                tmr->set_wait_time(ms / 1000.0);
                                push_value(base);
                                break;
                            }
                            // Fall through for non-Timer objects (e.g. VGTimer)
                        }
                        // OneShot → one_shot (Timer)
                        else if (prop_name == "OneShot") {
                            Timer *tmr = Object::cast_to<Timer>(obj);
                            if (tmr) {
                                tmr->set_one_shot((bool)value);
                                push_value(base);
                                break;
                            }
                        }
                        // Autostart → autostart (Timer)
                        else if (prop_name == "Autostart") {
                            Timer *tmr = Object::cast_to<Timer>(obj);
                            if (tmr) {
                                tmr->set_autostart((bool)value);
                                push_value(base);
                                break;
                            }
                        }
                        // ---- ListBox / ComboBox (SET) ----
                        // ListIndex → select item
                        else if (prop_name == "ListIndex") {
                            ItemList *il = Object::cast_to<ItemList>(obj);
                            if (il) {
                                int idx_val = (int)value;
                                il->deselect_all();
                                if (idx_val >= 0 && idx_val < il->get_item_count()) {
                                    il->select(idx_val);
                                }
                            } else {
                                OptionButton *ob = Object::cast_to<OptionButton>(obj);
                                if (ob) {
                                    ob->select((int)value);
                                }
                            }
                            push_value(base);
                            break;
                        }
                        // Sorted → meta flag + sort items
                        else if (prop_name == "Sorted") {
                            obj->set_meta("vg_sorted", (bool)value);
                            ItemList *il = Object::cast_to<ItemList>(obj);
                            if (il && (bool)value) {
                                il->sort_items_by_text();
                            }
                            push_value(base);
                            break;
                        }
                        // ---- AutoSize / ClipText (SET) ----
                        // AutoSize → Label: turn off clip_text + set autowrap OFF
                        else if (prop_name == "AutoSize") {
                            Label *lbl = Object::cast_to<Label>(obj);
                            if (lbl) {
                                bool autosize = (bool)value;
                                lbl->set_clip_text(!autosize);
                                if (autosize) lbl->set_autowrap_mode(TextServer::AUTOWRAP_OFF);
                            }
                            push_value(base);
                            break;
                        }
                        // ClipText → Button clip_text
                        else if (prop_name == "ClipText") {
                            Button *btn = Object::cast_to<Button>(obj);
                            if (btn) btn->set_clip_text((bool)value);
                            push_value(base);
                            break;
                        }
                        // ---- Form-level (SET) ----
                        // WindowState → 0=Normal, 1=Minimized, 2=Maximized
                        else if (prop_name == "WindowState") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                int ws = (int)value;
                                if (ws == 1) win->set_mode(Window::MODE_MINIMIZED);
                                else if (ws == 2) win->set_mode(Window::MODE_MAXIMIZED);
                                else win->set_mode(Window::MODE_WINDOWED);
                            }
                            push_value(base);
                            break;
                        }
                        // ShowInTaskbar → Window no-focus flag
                        else if (prop_name == "ShowInTaskbar") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                win->set_flag(Window::FLAG_NO_FOCUS, !(bool)value);
                            }
                            push_value(base);
                            break;
                        }
                        // Moveable → Window resize-disabled flag (inverse)
                        else if (prop_name == "Moveable") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                win->set_flag(Window::FLAG_RESIZE_DISABLED, !(bool)value);
                            }
                            push_value(base);
                            break;
                        }
                        // MinButton / MaxButton → Window resize-disabled flag
                        else if (prop_name == "MinButton" || prop_name == "MaxButton") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                win->set_flag(Window::FLAG_RESIZE_DISABLED, !(bool)value);
                            }
                            push_value(base);
                            break;
                        }
                        // ControlBox → Window borderless flag (inverse)
                        else if (prop_name == "ControlBox") {
                            Window *win = Object::cast_to<Window>(obj);
                            if (win) {
                                win->set_flag(Window::FLAG_BORDERLESS, !(bool)value);
                            }
                            push_value(base);
                            break;
                        }
                        // ---- Misc (SET) ----
                        // ZOrder / ZIndex → z_index (both spellings accepted)
                        else if (prop_name == "ZOrder" || prop_name == "ZIndex") {
                            godot_prop = "z_index";
                        }
                        // Rotation → rotation in degrees
                        else if (prop_name == "Rotation") {
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                ctrl->set_rotation(Math::deg_to_rad((double)value));
                            }
                            push_value(base);
                            break;
                        }
                        // hWnd → read-only, ignore SET
                        else if (prop_name == "hWnd") {
                            push_value(base);
                            break;
                        }
                        // Name → node name
                        else if (prop_name == "Name") {
                            Node *node = Object::cast_to<Node>(obj);
                            if (node) {
                                node->set_name(String(value));
                            }
                            push_value(base);
                            break;
                        }
                        // ---- New properties (v4.4.0) ----
                        // BackStyle: 0=Transparent, 1=Opaque
                        else if (prop_name == "BackStyle") {
                            obj->set_meta("vg_backstyle", (int)value);
                            Control *ctrl = Object::cast_to<Control>(obj);
                            if (ctrl) {
                                ctrl->set_self_modulate((int)value == 0 ? Color(1,1,1,0) : Color(1,1,1,1));
                            }
                            push_value(base);
                            break;
                        }
                        // Appearance: 0=Flat, 1=3D
                        else if (prop_name == "Appearance") {
                            obj->set_meta("vg_appearance", (int)value);
                            push_value(base);
                            break;
                        }
                        // TabIndex
                        else if (prop_name == "TabIndex") {
                            obj->set_meta("vg_tabindex", (int)value);
                            push_value(base);
                            break;
                        }
                        // Index (control array index)
                        else if (prop_name == "Index") {
                            obj->set_meta("vg_index", (int)value);
                            push_value(base);
                            break;
                        }
                        // DragMode: 0=Manual, 1=Automatic
                        else if (prop_name == "DragMode") {
                            obj->set_meta("vg_dragmode", (int)value);
                            push_value(base);
                            break;
                        }
                        // ---- Custom control VG_Properties support (SET) ----
                        {
                            bool custom_handled = false;
                            Node *node = Object::cast_to<Node>(obj);
                            if (node && node->has_meta("VG_Properties")) {
                                Dictionary vgp = node->get_meta("VG_Properties");
                                if (vgp.has(prop_name)) {
                                    String mapping = vgp[prop_name];
                                    int colon = mapping.find(":");
                                    if (colon >= 0) {
                                        String child_path = mapping.substr(0, colon);
                                        String gprop = mapping.substr(colon + 1);
                                        Node *child = node->find_child(child_path, false, false);
                                        if (!child) child = node->get_node_or_null(NodePath(child_path));
                                        if (child) {
                                            child->set(gprop, value);
                                            custom_handled = true;
                                        }
                                    } else {
                                        obj->set(mapping, value);
                                        custom_handled = true;
                                    }
                                }
                            }
                            if (custom_handled) {
                                push_value(base);
                                break;
                            }
                        }
                        
                        if (!godot_prop.is_empty()) {
                            obj->set(godot_prop, value);
                            // Fire _Change event for data-changing properties (VB6 compat)
                            if (prop_name == "Text" || prop_name == "Caption" || prop_name == "Value") {
                                Node *_ce_node = Object::cast_to<Node>(obj);
                                if (_ce_node) {
                                    String _ce_sub = String(_ce_node->get_name()) + "_Change";
                                    bool _ce_found = false;
                                    call_internal(_ce_sub, Array(), _ce_found, nullptr, &vm);
                                }
                            }
                            push_value(base);
                            break;
                        }
                        
                        StringName class_name = StringName(obj->get_class());
                        const int class_pref_idx = resolve_class_preference(cache, class_name);
                        auto set_class_pref = [&](MemberNameCacheEntry::AccessPreference p) {
                            if (class_pref_idx < cache.class_preferences.size()) {
                                cache.class_preferences.write[class_pref_idx].preference = p;
                            }
                        };
                        
                        // Optimization: Once preference is established, trust it without verification
                        // This eliminates the extra get() call that was creating Variant allocations
                        switch (cache.class_preferences[class_pref_idx].preference) {
                            case MemberNameCacheEntry::AccessPreference::SNAKE:
                                if (ensure_snake_case(cache)) {
                                    obj->set(cache.snake_name, value);
                                } else {
                                    obj->set(cache.primary_name, value);
                                    set_class_pref(MemberNameCacheEntry::AccessPreference::PRIMARY);
                                }
                                break;
                            case MemberNameCacheEntry::AccessPreference::PRIMARY:
                                obj->set(cache.primary_name, value);
                                break;
                            default:
                                // First time: try primary, then snake if needed
                                obj->set(cache.primary_name, value);
                                Variant verify = obj->get(cache.primary_name);
                                if (vgfast::vtype(verify) == Variant::NIL) {
                                    if (ensure_snake_case(cache)) {
                                        obj->set(cache.snake_name, value);
                                        set_class_pref(MemberNameCacheEntry::AccessPreference::SNAKE);
                                    }
                                } else {
                                    set_class_pref(MemberNameCacheEntry::AccessPreference::PRIMARY);
                                }
                                break;
                        }
                    }
                    push_value(base);
                } else if (vgfast::vtype(base) != Variant::NIL && vgfast::vtype(base) != Variant::INT) {
                    // Remaining builtin value types (Vector2i/3i/4i, Rect2, ...) — previously the
                    // assignment was silently dropped.
                    bool valid = false;
                    base.set_named(cache.lower_string, value, valid);
                    if (!valid) {
                        raise_error("Invalid member assignment: " + cache.primary_string, 438);
                        if (try_recover_error(Variant(), false)) break;
                        success = false;
                        goto cleanup;
                    }
                    push_value(base);
                } else {
                    push_value(base);
                }
                break;
            }
            VG_CASE(vg_op_nil, OP_NIL):
                push_value(Variant());
                break;
            VG_CASE(vg_op_true, OP_TRUE):
                push_value(true);
                break;
            VG_CASE(vg_op_false, OP_FALSE):
                push_value(false);
                break;
            VG_CASE(vg_op_abs, OP_ABS): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant value = pop_value();
                if (vgfast::vtype(value) == Variant::INT) {
                    push_value(Math::abs((int64_t)value));
                } else {
                    push_value(Math::abs(to_double(value)));
                }
                break;
            }
            VG_CASE(vg_op_sgn, OP_SGN): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                double v = to_double(pop_value());
                int64_t sign = (v > 0.0) - (v < 0.0);
                push_value(sign);
                break;
            }
            VG_CASE(vg_op_sin, OP_SIN): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::sin(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_cos, OP_COS): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::cos(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_sqrt, OP_SQRT): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::sqrt(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_tan, OP_TAN): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::tan(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_atan2, OP_ATAN2): {
                // x pushed first, y pushed second → y is TOS
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                double y = to_double(pop_value());
                double x = to_double(pop_value());
                push_value(::atan2(y, x));
                break;
            }
            VG_CASE(vg_op_floor_f, OP_FLOOR_F): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::floor(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_ceil_f, OP_CEIL_F): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::ceil(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_exp, OP_EXP): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::exp(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_log, OP_LOG): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                push_value(::log(to_double(pop_value())));
                break;
            }
            VG_CASE(vg_op_dict_has_key, OP_DICT_HAS_KEY): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant key = pop_value();
                Variant dict_var = pop_value();
                bool result = false;
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    const Dictionary *dict = VariantInternal::get_dictionary(&dict_var);
                    result = dict->has(key);
                }
                push_value(result);
                break;
            }
            VG_CASE(vg_op_dict_size, OP_DICT_SIZE): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant dict_var = pop_value();
                int64_t size = 0;
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    const Dictionary *dict = VariantInternal::get_dictionary(&dict_var);
                    size = dict->size();
                }
                push_value(size);
                break;
            }
            VG_CASE(vg_op_dict_clear_inplace, OP_DICT_CLEAR_INPLACE): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant dict_var = pop_value();
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    Dictionary *dict = VariantInternal::get_dictionary(&dict_var);
                    dict->clear();
                }
                push_value(dict_var);
                break;
            }
            VG_CASE(vg_op_dict_keys, OP_DICT_KEYS): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant dict_var = pop_value();
                Array keys;
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    const Dictionary *dict = VariantInternal::get_dictionary(&dict_var);
                    keys = dict->keys();
                }
                push_value(keys);
                break;
            }
            VG_CASE(vg_op_dict_values, OP_DICT_VALUES): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant dict_var = pop_value();
                Array values;
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    const Dictionary *dict = VariantInternal::get_dictionary(&dict_var);
                    values = dict->values();
                }
                push_value(values);
                break;
            }
            VG_CASE(vg_op_dict_erase, OP_DICT_ERASE): {
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant key = pop_value();
                Variant dict_var = pop_value();
                if (vgfast::vtype(dict_var) == Variant::DICTIONARY) {
                    Dictionary *dict = VariantInternal::get_dictionary(&dict_var);
                    dict->erase(key);
                }
                push_value(dict_var);
                break;
            }
            VG_CASE(vg_op_register_whenever, OP_REGISTER_WHENEVER): {
                // Register a Whenever section from compiled bytecode
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int data_idx = read_const_index();
                Variant data_var = read_constant(data_idx);
                if (vgfast::vtype(data_var) != Variant::DICTIONARY) {
                    UtilityFunctions::printerr("VisualGasic: OP_REGISTER_WHENEVER expected Dictionary");
                    success = false;
                    goto cleanup;
                }
                Dictionary section_data = data_var;
                
                WheneverSection section;
                section.section_name = String(section_data.get("section_name", ""));
                section.variable_name = String(section_data.get("variable_name", ""));
                section.comparison_operator = String(section_data.get("comparison_operator", ""));
                section.is_active = true;
                section.declared_line = (int)section_data.get("declared_line", 0);
                section.debounce_ms = (uint64_t)(int64_t)section_data.get("debounce_ms", (int64_t)0);
                
                // Get callback procedures
                Array callbacks = section_data.get("callback_procedures", Array());
                for (int cb_i = 0; cb_i < callbacks.size(); cb_i++) {
                    section.callback_procedures.push_back(String(callbacks[cb_i]));
                }
                
                // Get comparison values if available as constants
                if (section_data.has("comparison_value")) {
                    section.comparison_value = section_data.get("comparison_value", Variant());
                } else if (section_data.has("comparison_value_ptr")) {
                    // Evaluate the expression at runtime
                    int64_t ptr = (int64_t)section_data.get("comparison_value_ptr", 0);
                    if (ptr != 0) {
                        ExpressionNode* expr = (ExpressionNode*)(uintptr_t)ptr;
                        section.comparison_value = evaluate_expression(expr);
                    }
                }
                
                if (section_data.has("comparison_value2")) {
                    section.comparison_value2 = section_data.get("comparison_value2", Variant());
                } else if (section_data.has("comparison_value2_ptr")) {
                    int64_t ptr = (int64_t)section_data.get("comparison_value2_ptr", 0);
                    if (ptr != 0) {
                        ExpressionNode* expr = (ExpressionNode*)(uintptr_t)ptr;
                        section.comparison_value2 = evaluate_expression(expr);
                    }
                }
                
                // Store condition expression pointer for runtime evaluation
                if (section_data.has("condition_expression_ptr")) {
                    int64_t ptr = (int64_t)section_data.get("condition_expression_ptr", 0);
                    section.condition_expression = (ExpressionNode*)(uintptr_t)ptr;
                }
                
                // Set scope information
                bool is_local_scope = (bool)section_data.get("is_local_scope", false);
                if (is_local_scope) {
                    section.scope_type = "local";
                    section.scope_context = String(section_data.get("scope_context", "global"));
                } else {
                    section.scope_type = "global";
                    section.scope_context = "";
                }
                
                // Initialize last_value with current variable value
                Variant current_value;
                if (get_variable(section.variable_name, current_value)) {
                    section.last_value = current_value;
                }
                
                whenever_sections.push_back(section);
                // Match the AST registration path: fused local writes must
                // publish into variables[] so Whenever can see them.
                needs_var_sync = true;
                break;
            }
            VG_CASE(vg_op_suspend_whenever, OP_SUSPEND_WHENEVER): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                String section_name = read_constant(name_idx);
                
                for (int ws_i = 0; ws_i < whenever_sections.size(); ws_i++) {
                    if (whenever_sections[ws_i].section_name == section_name) {
                        whenever_sections.write[ws_i].is_active = false;
                        break;
                    }
                }
                break;
            }
            VG_CASE(vg_op_resume_whenever, OP_RESUME_WHENEVER): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                String section_name = read_constant(name_idx);
                
                for (int ws_i = 0; ws_i < whenever_sections.size(); ws_i++) {
                    if (whenever_sections[ws_i].section_name == section_name) {
                        whenever_sections.write[ws_i].is_active = true;
                        // Sync last_value to current variable value to prevent
                        // stale state from before suspension causing false triggers
                        String var_name = whenever_sections[ws_i].variable_name;
                        if (variables.has(var_name)) {
                            whenever_sections.write[ws_i].last_value = variables[var_name];
                        }
                        break;
                    }
                }
                break;
            }
            VG_CASE(vg_op_restore_data, OP_RESTORE_DATA): {
                // Reset DATA pointer based on value on stack
                // -1 means reset to start, otherwise it's a label name to restore to
                Variant restore_val = pop_value();
                if (vgfast::vtype(restore_val) == Variant::INT && (int64_t)restore_val == -1) {
                    data_pointer = 0;
                    break;
                }
                String key = String(restore_val).to_lower();
                if (label_to_data_index.has(key)) {
                    data_pointer = (int)label_to_data_index[key];
                } else {
                    raise_error("Restore label not found: " + String(restore_val), 5);
                    if (try_recover_error(Variant(), false)) break;
                    success = false;
                    goto cleanup;
                }
                break;
            }
            VG_CASE(vg_op_read_data, OP_READ_DATA): {
                // Read the next value from DATA segments and push onto stack
                if (data_pointer >= data_segments.size()) {
                    raise_error("Out of Data", 5);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                } else {
                    Variant val = get_data_value_at(data_pointer);
                    data_pointer++;
                    push_value(val);
                }
                break;
            }
            VG_CASE(vg_op_load_data, OP_LOAD_DATA): {
                // LoadData — pop path string, load file, append to data tape
                Variant v_path = pop_value();
                String path = v_path;
                if (!FileAccess::file_exists(path)) {
                    raise_error("LoadData: File not found: " + path, 200);
                    if (try_recover_error(Variant())) break;
                    success = false;
                    goto cleanup;
                }
                {
                    Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ);
                    if (file.is_null()) {
                        raise_error("LoadData: Could not open file: " + path, 201);
                        if (try_recover_error(Variant())) break;
                        success = false;
                        goto cleanup;
                    }
                    String content = file->get_as_text();
                    file->close();
                    Vector<ExpressionNode*> new_data = VisualGasicParser::parse_data_values_from_text(content);
                    for (int i = 0; i < new_data.size(); i++) {
                        data_segments.push_back(new_data[i]);
                        runtime_data_nodes.push_back(new_data[i]);
                    }
                    build_data_flat_cache();
                }
                break;
            }
            VG_CASE(vg_op_data_from_string, OP_DATA_FROM_STRING): {
                // DataFromString — pop string, parse as CSV data values, append to tape
                Variant v_str = pop_value();
                String content = v_str;
                Vector<ExpressionNode*> new_data = VisualGasicParser::parse_data_values_from_text(content);
                for (int i = 0; i < new_data.size(); i++) {
                    data_segments.push_back(new_data[i]);
                    runtime_data_nodes.push_back(new_data[i]);
                }
                build_data_flat_cache();
                break;
            }
            VG_CASE(vg_op_clear_data, OP_CLEAR_DATA): {
                clear_data_tape();
                break;
            }
            VG_CASE(vg_op_coerce_type, OP_COERCE_TYPE): {
                int type_idx = read_const_index();
                String type_name = chunk->constants[type_idx];
                Variant val = pop_value();
                push_value(coerce_to_type(val, type_name));
                break;
            }
            VG_CASE(vg_op_on_error_resume_next, OP_ON_ERROR_RESUME_NEXT): {
                // Enable On Error Resume Next mode
                error_state.mode = ErrorState::RESUME_NEXT;
                break;
            }
            VG_CASE(vg_op_on_error_goto, OP_ON_ERROR_GOTO): {
                // Set On Error Goto label
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int label_idx = read_const_index();
                String label_name = read_constant(label_idx);
                error_state.mode = ErrorState::GOTO_LABEL;
                error_state.label = label_name;
                break;
            }
            VG_CASE(vg_op_on_error_goto_0, OP_ON_ERROR_GOTO_0): {
                // Disable error handling (On Error Goto 0)
                error_state.mode = ErrorState::NONE;
                error_state.label = "";
                break;
            }
            VG_CASE(vg_op_resume, OP_RESUME): {
                if (error_state.resume_ip < 0) {
                    raise_error("Resume without error", 20);
                    if (!try_recover_error(Variant(), false)) {
                        success = false;
                        goto cleanup;
                    }
                    break;
                }
                vm.ip = error_state.resume_ip;
                error_state.resume_ip = -1;
                error_state.resume_next_ip = -1;
                error_state.has_error = false;
                break;
            }
            VG_CASE(vg_op_resume_next, OP_RESUME_NEXT): {
                if (error_state.resume_next_ip < 0) {
                    raise_error("Resume without error", 20);
                    if (!try_recover_error(Variant(), false)) {
                        success = false;
                        goto cleanup;
                    }
                    break;
                }
                vm.ip = error_state.resume_next_ip;
                error_state.resume_ip = -1;
                error_state.resume_next_ip = -1;
                error_state.has_error = false;
                break;
            }
            VG_CASE(vg_op_resume_clear, OP_RESUME_CLEAR): {
                error_state.has_error = false;
                error_state.resume_ip = -1;
                error_state.resume_next_ip = -1;
                break;
            }
            VG_CASE(vg_op_debug_line, OP_DEBUG_LINE): {
                // Read the line number (16-bit)
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t line_lo = code[vm.ip++];
                uint8_t line_hi = code[vm.ip++];

                // Parallel workers: skip ALL debug/debugger logic.
                // The debug stack, EngineDebugger, debug_state, and
                // VisualGasicLanguage singletons are NOT thread-safe.
                if (is_parallel_worker) {
                    break;
                }

                int line_number = (line_hi << 8) | line_lo;

                // Keep merged line for Set Next Statement / breakpoint scans.
                debug_state.merged_line = line_number;

                if (script.is_valid() && _debug_script_path_owner != script.ptr()) {
                    _debug_script_path = script->get_path();
                    _debug_script_path_owner = script.ptr();
                }

                // Import modules use their own res:// path + source line numbers
                // (not the host script's Include line map). Always update
                // debug_state here — runtime errors use it even when Godot's
                // debugger is not attached (see raise_error()).
                //
                // No debugger hook: only debug_state needs to be current.  The
                // file changes at Include boundaries and across calls, so key it
                // by (script, file id) and copy the String only when that key
                // moves.  The unconditional resolve + three String copies per
                // executed line were ~5% of the Backlight City build.
                if (!VisualGasicLanguage::is_debug_hook_active()) {
                    debug_state.current_line = line_number;
                    if (!vgfast::str_empty(debug_bc_source_file)) {
                        if (debug_state.current_file_id != -2) {
                            debug_state.current_file = debug_bc_source_file;
                            debug_state.current_file_script = nullptr;
                            debug_state.current_file_id = -2;
                        }
                    } else if (script.is_valid()) {
                        int fast_src_line = line_number;
                        const int fid = script->source_file_id_for_line(line_number, fast_src_line);
                        if (debug_state.current_file_id != fid || debug_state.current_file_script != script.ptr()) {
                            debug_state.current_file = (fid < 0) ? _debug_script_path : script->source_file_by_id(fid);
                            debug_state.current_file_script = script.ptr();
                            debug_state.current_file_id = fid;
                        }
                        debug_state.current_line = fast_src_line;
                    }
                    break;
                }
                String script_path;
                int src_line = line_number;
                debug_state.current_file_id = -2;   // slow path: fast path must re-key
                if (!debug_bc_source_file.is_empty()) {
                    script_path = debug_bc_source_file;
                    debug_state.current_file = script_path;
                    debug_state.current_line = src_line;
                } else {
                    // Same mapping as resolve_debug_location(), fed the
                    // cached script path: get_path() is an engine call per
                    // executed line and was ~3% of a geometry build.
                    String src_file;
                    if (script.is_valid()) {
                        vg_resolve_source_location(script->get_source_line_map(), _debug_script_path,
                                line_number, src_file, src_line);
                    }
                    script_path = src_file.is_empty() ? _debug_script_path : src_file;
                    debug_state.current_file = script_path;
                    debug_state.current_line = src_line;
                }

                EngineDebugger* engine_debugger = EngineDebugger::get_singleton();
                if (!VisualGasicLanguage::is_debug_hook_active()) {
                    break;
                }

                // ── Set Next Statement (early check) ──
                // If a set_next_statement message arrived between
                // instructions (after the previous vg_debug_wait
                // returned), catch it NOW before executing this line.
                if (VisualGasicLanguage::is_next_statement_requested()) {
                    const String sns_file = VisualGasicLanguage::get_next_statement_file();
                    const int sns_src_line = VisualGasicLanguage::get_next_statement_line();
                    const int sns_target = sns_file.is_empty()
                            ? sns_src_line
                            : resolve_merged_line_for_source(sns_file, sns_src_line);
                    if (sns_target != line_number) {
                        VisualGasicLanguage::clear_next_statement();
                        // Scan bytecode for the target OP_DEBUG_LINE
                        for (int si = 0; si + 2 < code_size; si += VisualGasicOptimizer::instruction_size(chunk->code, si)) {
                            if (code[si] == OP_DEBUG_LINE) {
                                int el = (code[si + 2] << 8) | code[si + 1];
                                if (el == sns_target) {
                                    vm.ip = si;  // point AT the target OP_DEBUG_LINE
                                    UtilityFunctions::print("[VG Debug] Set Next Statement (early): redirected to line ", sns_target);
                                    break;  // exit scan loop — the main dispatch will process the target OP_DEBUG_LINE
                                }
                            }
                        }
                        break;  // exit this OP_DEBUG_LINE handler; the VM loop will fetch the target
                    } else {
                        // Already at the target line — just clear the flag
                        VisualGasicLanguage::clear_next_statement();
                    }
                }

                // Keep stack frame file/line aligned with import-module source (Play.vg not Main.vg).
                VisualGasicLanguage::update_stack_frame_location(script_path, src_line);

                // Godot's built-in step (F11/F10/Shift+F11) sets lines_left and depth,
                // then returns from script_debug. This is the same check GDScript
                // runs on OPCODE_LINE. Our own step mode covers headless traces.
                bool should_break = false;
                const VGStepMode mode_before = VisualGasicLanguage::get_step_mode();
                if (engine_debugger && engine_debugger->is_active()) {
                    int lines_left = engine_debugger->get_lines_left();
                    if (lines_left > 0) {
                        if (engine_debugger->get_depth() <= 0) {
                            lines_left -= 1;
                            engine_debugger->set_lines_left(lines_left);
                        }
                        if (lines_left <= 0) {
                            should_break = true;
                            VisualGasicLanguage::set_step_mode(VG_STEP_NONE);
                        }
                    }
                }

                VGStepMode current_step_mode = VisualGasicLanguage::get_step_mode();
                if (!should_break && current_step_mode != VG_STEP_NONE && VisualGasicLanguage::is_debug_hook_active()) {
                    int current_depth = VisualGasicLanguage::get_current_stack_depth();
                    int target_depth = VisualGasicLanguage::get_step_target_depth();
                    
                    bool step_wants_break = false;
                    switch (current_step_mode) {
                        case VG_STEP_INTO:
                            step_wants_break = true;
                            break;
                        case VG_STEP_OVER:
                            step_wants_break = (current_depth <= target_depth);
                            break;
                        case VG_STEP_OUT:
                            step_wants_break = (current_depth <= target_depth);
                            break;
                        default:
                            break;
                    }

                    if (step_wants_break) {
                        should_break = true;
                        VisualGasicLanguage::set_step_mode(VG_STEP_NONE);
                    }
                }

                // The board renderer is hundreds of statements per frame. Pausing
                // on each one never returns from _Process, so the canvas is never
                // presented and a key that already updated the cell looks ignored.
                // Breakpoints in that file still stop.
                if (should_break && VisualGasicLanguage::step_skips_file(script_path)) {
                    should_break = false;
                    if (mode_before != VG_STEP_NONE) {
                        VisualGasicLanguage::set_step_mode(mode_before);
                    } else {
                        VisualGasicLanguage::set_step_mode(VG_STEP_INTO);
                    }
                    if (engine_debugger && engine_debugger->get_lines_left() == 0) {
                        engine_debugger->set_lines_left(1);
                    }
                }
                
                // Unified step-break handler: pause if ANY mechanism set should_break
                // (Godot's lines_left/depth OR our custom step mode)
                if (should_break && !script_path.is_empty()) {
                    VisualGasicLanguage::set_current_break_location(script_path, src_line);

                    if (engine_debugger && engine_debugger->is_active()) {
                        Array break_data;
                        break_data.push_back(script_path);
                        break_data.push_back(src_line);
                        engine_debugger->send_message("visualgasic:break_hit", break_data);
                        // One locals dictionary. Godot's own stack-var protocol
                        // rebuilds the inspector once per entry, so those callbacks
                        // stay empty.
                        Array locals_msg;
                        locals_msg.push_back(get_debug_locals());
                        engine_debugger->send_message("visualgasic:variables_list", locals_msg);
                        _send_call_stack_to_debugger(engine_debugger);
                    }

                    VisualGasicLanguage::vg_debug_wait();
                }
                
                // Check for breakpoints using Godot's EngineDebugger
                if (!should_break && engine_debugger && engine_debugger->is_active() && !script_path.is_empty()) {
                    // .vg breakpoints live in VG JSON / set_breakpoints — Godot's Script
                    // editor cache can keep a stale hit after the VG gutter is cleared.
                    bool has_bp = VisualGasicLanguage::has_breakpoint(script_path, src_line);
                    if (!has_bp && !script_path.ends_with(".vg")) {
                        has_bp = engine_debugger->is_breakpoint(src_line, StringName(script_path));
                    }
                    
                    if (has_bp) {
                        // Store breakpoint location before blocking (for editor query)
                        VisualGasicLanguage::set_current_break_location(script_path, src_line);
                        
                        // Send break notification directly to editor via EngineDebugger
                        Array break_data;
                        break_data.push_back(script_path);
                        break_data.push_back(src_line);
                        engine_debugger->send_message("visualgasic:break_hit", break_data);
                        
                        // Send current variables and call stack for inspection
                        _send_variables_to_debugger(engine_debugger);
                        _send_call_stack_to_debugger(engine_debugger);
                        
                        // Poll to ensure messages are sent before blocking
                        engine_debugger->line_poll();
                        
                        VisualGasicLanguage::vg_debug_wait();
                    }
                }
                
                // Also check our internal debugger for conditional breakpoints
                VisualGasicDebugger* debugger = VisualGasicDebuggerGlobal::get_global_debugger();
                if (debugger && engine_debugger && engine_debugger->is_active() && !script_path.is_empty()) {
                    Dictionary context;
                    context["variables"] = variables;
                    if (current_sub) {
                        context["function"] = current_sub->name;
                    }
                    
                    if (debugger->should_break_at(script_path, src_line, context)) {
                        debug_state.debug_paused = true;
                        UtilityFunctions::print_rich("[color=cyan][VG Debug] Conditional breakpoint at ", 
                            script_path, ":", src_line, "[/color]");
                        
                        if (current_sub) {
                            debugger->record_execution_frame(
                                current_sub->name,
                                script_path,
                                src_line,
                                variables
                            );
                        }
                        
                        // Send enhanced break data with reason
                        Array cond_break_data;
                        cond_break_data.push_back(script_path);
                        cond_break_data.push_back(src_line);
                        engine_debugger->send_message("visualgasic:break_hit", cond_break_data);
                        
                        _send_variables_to_debugger(engine_debugger);
                        _send_call_stack_to_debugger(engine_debugger);
                        engine_debugger->line_poll();
                        
                        VisualGasicLanguage::vg_debug_wait();
                    }
                }
                
                // ── v3.2: Data Breakpoints (Watchpoints) ──
                // Check if any watched variables changed value since last debug line.
                if (!should_break && engine_debugger && engine_debugger->is_active() && !script_path.is_empty()) {
                    Array wp_list = VisualGasicLanguage::get_watchpoints();
                    for (int wi = 0; wi < wp_list.size(); wi++) {
                        Dictionary wp_info = wp_list[wi];
                        String wp_name = wp_info["name"];
                        if (variables.has(wp_name)) {
                            Variant current_val = variables[wp_name];
                            if (VisualGasicLanguage::check_watchpoint(wp_name, current_val)) {
                                // Value changed — break!
                                VisualGasicLanguage::set_current_break_location(script_path, line_number);
                                
                                // Send watchpoint hit notification with old/new values
                                Array wp_break_data;
                                wp_break_data.push_back(script_path);
                                wp_break_data.push_back(line_number);
                                engine_debugger->send_message("visualgasic:break_hit", wp_break_data);
                                
                                // Send watchpoint-specific info
                                Dictionary wp_hit;
                                wp_hit["variable"] = wp_name;
                                wp_hit["new_value"] = current_val;
                                wp_hit["reason"] = "watchpoint";
                                Array wp_hit_data;
                                wp_hit_data.push_back(wp_hit);
                                engine_debugger->send_message("visualgasic:watchpoint_hit", wp_hit_data);
                                
                                _send_variables_to_debugger(engine_debugger);
                                _send_call_stack_to_debugger(engine_debugger);
                                engine_debugger->line_poll();
                                
                                VisualGasicLanguage::vg_debug_wait();
                                break;  // Only break once per debug line
                            }
                        }
                    }
                }
                
                // Check for pause request (Break/Pause button) in bytecode path
                if (!should_break && engine_debugger && engine_debugger->is_active() && !script_path.is_empty()
                    && VisualGasicLanguage::is_break_requested()
                    && VisualGasicLanguage::begin_debug_pause_at(
                            script_path, src_line, VisualGasicLanguage::get_current_stack_depth())) {
                    VisualGasicLanguage::clear_break_request();
                    
                    VisualGasicLanguage::set_current_break_location(script_path, src_line);
                    
                    Array break_data;
                    break_data.push_back(script_path);
                    break_data.push_back(src_line);
                    engine_debugger->send_message("visualgasic:break_hit", break_data);
                    
                    _send_variables_to_debugger(engine_debugger);
                    _send_call_stack_to_debugger(engine_debugger);
                    engine_debugger->line_poll();
                    
                    VisualGasicLanguage::vg_debug_wait();
                }
                
                // ── Set Next Statement: after ANY debug wait returns, check if the
                //    user dragged the yellow arrow to a new line.  Scan the bytecode
                //    chunk for the first OP_DEBUG_LINE that encodes the target line
                //    and redirect vm.ip there. ──
                if (VisualGasicLanguage::is_next_statement_requested()) {
                    const String sns_file = VisualGasicLanguage::get_next_statement_file();
                    const int sns_src_line = VisualGasicLanguage::get_next_statement_line();
                    const int target_line = sns_file.is_empty()
                            ? sns_src_line
                            : resolve_merged_line_for_source(sns_file, sns_src_line);
                    VisualGasicLanguage::clear_next_statement();
                    
                    // Scan bytecode for OP_DEBUG_LINE with matching line number
                    bool found_target = false;
                    for (int scan_ip = 0; scan_ip + 2 < code_size; scan_ip += VisualGasicOptimizer::instruction_size(chunk->code, scan_ip)) {
                        if (code[scan_ip] == OP_DEBUG_LINE) {
                            uint8_t lo = code[scan_ip + 1];
                            uint8_t hi = code[scan_ip + 2];
                            int encoded_line = (hi << 8) | lo;
                            if (encoded_line == target_line) {
                                // Point vm.ip AT the target OP_DEBUG_LINE so
                                // the VM naturally processes it on the next
                                // dispatch cycle — step mode, breakpoints,
                                // watchpoints etc. all work without an extra
                                // pause.  The main loop does op=code[vm.ip++],
                                // so placing ip at scan_ip means the target
                                // OP_DEBUG_LINE fires as if the VM just
                                // reached that line.
                                vm.ip = scan_ip;
                                found_target = true;
                                UtilityFunctions::print("[VG Debug] Set Next Statement: redirected to line ", target_line);
                                break;
                            }
                        }
                    }
                    if (!found_target) {
                        UtilityFunctions::print("[VG Debug] Set Next Statement: line ", target_line,
                            sns_file.is_empty() ? "" : String(" (") + sns_file.get_file() + ":" + String::num_int64(sns_src_line) + ")",
                            " not found in bytecode — ignoring");
                        // Notify the editor so it can snap the yellow arrow back
                        EngineDebugger* sns_dbg = EngineDebugger::get_singleton();
                        if (sns_dbg && sns_dbg->is_active()) {
                            Array fail_data;
                            fail_data.push_back(sns_src_line > 0 ? sns_src_line : target_line);
                            fail_data.push_back(src_line > 0 ? src_line : debug_state.current_line);
                            sns_dbg->send_message("visualgasic:set_next_statement_failed", fail_data);
                        }
                    }
                }
                break;
            }
            VG_CASE(vg_op_stop, OP_STOP): {
                // VB6 Stop statement: pause execution like a breakpoint
                EngineDebugger* stop_debugger = EngineDebugger::get_singleton();
                if (stop_debugger && stop_debugger->is_active()) {
                    String stop_path;
                    if (script.is_valid()) {
                        stop_path = script->get_path();
                    }
                    int stop_line = debug_state.current_line;
                    VisualGasicLanguage::set_current_break_location(stop_path, stop_line);
                    Array break_data;
                    break_data.push_back(stop_path);
                    break_data.push_back(stop_line);
                    stop_debugger->send_message("visualgasic:break_hit", break_data);
                    _send_variables_to_debugger(stop_debugger);
                    _send_call_stack_to_debugger(stop_debugger);
                    stop_debugger->line_poll();
                    VisualGasicLanguage::vg_debug_wait();
                } else {
                    UtilityFunctions::print("[VG] Stop statement hit (no debugger attached)");
                }
                break;
            }
            VG_CASE(vg_op_is_class, OP_IS_CLASS): {
                // Type-check: pop class-name (String) and value, push bool.
                // Implements TypeOf / Is for ClassDB objects and Variant types
                // (Dictionary, Array, Boolean, String, ...).
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant class_v = pop_value(); // class name (String)
                Variant obj_v   = pop_value(); // value
                bool result = false;
                if (vgfast::vtype(class_v) == Variant::STRING) {
                    result = vg_value_matches_type(obj_v, String(class_v));
                }
                push_value(result);
                VG_BREAK;
            }
            VG_CASE(vg_op_class_static_call, OP_CLASS_STATIC_CALL): {
                // Unbound ClassName.method(args). Operands: class idx, method idx, argc.
                // Stack (top→bottom): argN … arg1.
                if (vm.ip + 4 >= code_size) { success = false; goto cleanup; }
                int class_idx = read_const_index();
                int method_idx = read_const_index();
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count)) { success = false; goto cleanup; }
                Array static_args;
                static_args.resize(arg_count);
                for (int ai = arg_count - 1; ai >= 0; ai--) {
                    static_args[ai] = pop_value();
                }
                String static_class;
                String static_method;
                if (class_idx >= 0 && class_idx < chunk->constants.size()) {
                    static_class = chunk->constants[class_idx];
                }
                if (method_idx >= 0 && method_idx < chunk->constants.size()) {
                    static_method = chunk->constants[method_idx];
                }
                Variant static_ret;
                if (!VisualGasicBuiltins::call_builtin_for_base_variable(this, static_class, static_method, static_args, static_ret) &&
                        !vg_try_classdb_static_method(static_class, static_method, static_args, static_ret)) {
                    raise_error("Static method not found: " + static_class + "." + static_method, 438);
                    if (try_recover_error(Variant())) { VG_BREAK; }
                    success = false;
                    goto cleanup;
                }
                if (error_state.has_error) {
                    if (try_recover_error(Variant())) { VG_BREAK; }
                    success = false;
                    goto cleanup;
                }
                push_value(std::move(static_ret));
                VG_BREAK;
            }
            VG_CASE(vg_op_method_call, OP_METHOD_CALL): {
                // Object method call: base_object.Method(args...)
                // Stack layout (top→bottom): argN, ..., arg1, base_object
                // Operands: [METHOD_NAME_IDX(2)] [ARG_COUNT]
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count + 1)) { success = false; goto cleanup; }

                Variant call_ret;
                bool handled = false;

                // Math structs and packed arrays (v.normalized(), points.append(p),
                // points.append_array(a)) have no VG-level overrides: the cascade
                // below ends in Variant::callp for them anyway, after a
                // to_lower().utf8() in try_resolve_node_on_base, a String→StringName
                // intern for has_method and another for callp, and two heap
                // Vectors for the argument pointers. Use the per-constant cached
                // StringName and call directly. Claimed only when has_method is
                // true, so a miss falls through to the unchanged cascade.
                // The arguments stay on the VM stack (callp only needs pointers)
                // and the receiver is mutated IN PLACE on the stack slot — no
                // godot Array, no Variant copies.  has_method is memoised per
                // (site, receiver type): it is a pure function of the name.
                // Godot Arrays qualify too: the only VG-level Array overrides
                // (call_array_instance_method) are append/push_back, which are
                // identical to the Godot methods, and `has`, whose VG version
                // uses vg_values_match rather than Godot's hash-compare — so
                // `has` stays on the cascade.  Dictionaries have many VB6 overrides
                // (Add/Remove/Exists/Item/Count/…) and are excluded.
                {
                    Variant &base_ref = vm.stack[vm.stack.size() - 1 - arg_count];
                    const Variant::Type bt = vgfast::vtype(base_ref);
                    const bool struct_or_packed =
                            (bt >= Variant::VECTOR2 && bt <= Variant::COLOR) ||
                            (bt >= Variant::PACKED_BYTE_ARRAY && bt <= Variant::PACKED_VECTOR4_ARRAY) ||
                            bt == Variant::ARRAY;
                    // Packed-array append_array / append / push_back / size with
                    // exactly-typed operands: one GDExtension ptrcall on the
                    // receiver's internal storage (same in-place mutation as
                    // callp, minus the name lookup and argument validation).
                    if (bt >= Variant::PACKED_BYTE_ARRAY && bt <= Variant::PACKED_VECTOR4_ARRAY &&
                            name_idx >= 0 && name_idx < chunk->constants.size()) {
                        MemberNameCacheEntry &_mc = ensure_member_cache_entry(name_idx);
                        if (_mc.packed_fast_kind == VG_PACKED_FAST_UNSET) {
                            const String &pn = _mc.primary_string;
                            if (pn.nocasecmp_to("append_array") == 0) _mc.packed_fast_kind = VG_PACKED_FAST_APPEND_ARRAY;
                            else if (pn.nocasecmp_to("push_back") == 0 || pn.nocasecmp_to("append") == 0) _mc.packed_fast_kind = VG_PACKED_FAST_PUSH_BACK;
                            else if (pn.nocasecmp_to("size") == 0) _mc.packed_fast_kind = VG_PACKED_FAST_SIZE;
                            else _mc.packed_fast_kind = VG_PACKED_FAST_NONE;
                        }
                        if (_mc.packed_fast_kind > 0) {
                            const VgPackedFastMethods *pm = vg_packed_fast_methods(bt);
                            if (pm) {
                                bool done = false;
                                void *base_p = pm->internal_ptr(base_ref._native_ptr());
                                if (_mc.packed_fast_kind == VG_PACKED_FAST_APPEND_ARRAY && arg_count == 1 && pm->append_array) {
                                    Variant &arg = vm.stack[vm.stack.size() - 1];
                                    if (vgfast::vtype(arg) == bt) {
                                        const void *arg_p = pm->internal_ptr(arg._native_ptr());
                                        const GDExtensionConstTypePtr args[1] = { arg_p };
                                        pm->append_array(base_p, args, nullptr, 1);
                                        // Pop receiver + argument, leave a NIL result
                                        // (grow zero-fills: no engine new_nil).
                                        vm.stack.resize(vm.stack.size() - 2);
                                        vm.stack.resize(vm.stack.size() + 1);
                                        done = true;
                                    }
                                } else if (_mc.packed_fast_kind == VG_PACKED_FAST_PUSH_BACK && arg_count == 1 && pm->push_back) {
                                    Variant &arg = vm.stack[vm.stack.size() - 1];
                                    if (vgfast::vtype(arg) == pm->element_type) {
                                        // Inline payloads (int/float/Vector*/Color) start at
                                        // PAYLOAD_OFFSET; a String payload is reached through
                                        // the engine's internal getter for STRING.
                                        const void *arg_p = nullptr;
                                        if (pm->element_type == Variant::STRING) {
                                            static const GDExtensionVariantGetInternalPtrFunc str_getter =
                                                    internal::gdextension_interface_variant_get_ptr_internal_getter(GDEXTENSION_VARIANT_TYPE_STRING);
                                            arg_p = str_getter(arg._native_ptr());
                                        } else if (vgfast::g_layout_ok) {
                                            arg_p = reinterpret_cast<const uint8_t *>(&arg) + vgfast::PAYLOAD_OFFSET;
                                        }
                                        if (arg_p) {
                                            const GDExtensionConstTypePtr args[1] = { arg_p };
                                            GDExtensionBool ok = 0;
                                            pm->push_back(base_p, args, &ok, 1);
                                            vm.stack.resize(vm.stack.size() - 2);
                                            push_value((bool)ok);
                                            done = true;
                                        }
                                    }
                                } else if (_mc.packed_fast_kind == VG_PACKED_FAST_SIZE && arg_count == 0 && pm->size) {
                                    int64_t n = 0;
                                    pm->size(base_p, nullptr, &n, 0);
                                    vm.stack.resize(vm.stack.size() - 1);
                                    push_value(n);
                                    done = true;
                                }
                                if (done) {
                                    VG_BREAK;
                                }
                            }
                        }
                    }
                    if (struct_or_packed && name_idx >= 0 && name_idx < chunk->constants.size()) {
                        MemberNameCacheEntry &_mc = ensure_member_cache_entry(name_idx);
                        const StringName *sn = nullptr;
                        if (_mc.method_call_type == (int8_t)bt) {
                            sn = (_mc.method_call_spelling == 2) ? &_mc.snake_name : &_mc.primary_name;
                        } else if (bt == Variant::ARRAY && _mc.primary_string.nocasecmp_to("has") == 0) {
                            // leave sn null → VG Array.has override on the cascade
                        } else if (base_ref.has_method(_mc.primary_name)) {
                            sn = &_mc.primary_name;
                            _mc.method_call_type = (int8_t)bt;
                            _mc.method_call_spelling = 1;
                        } else if (ensure_snake_case(_mc) && base_ref.has_method(_mc.snake_name)) {
                            sn = &_mc.snake_name;
                            _mc.method_call_type = (int8_t)bt;
                            _mc.method_call_spelling = 2;
                        }
                        if (sn) {
                            constexpr int METHOD_INLINE_ARGS = 8;
                            const Variant *ptrs_inline[METHOD_INLINE_ARGS];
                            Vector<const Variant *> ptrs_heap;
                            const Variant **ptrs = ptrs_inline;
                            if (arg_count > METHOD_INLINE_ARGS) {
                                ptrs_heap.resize(arg_count);
                                ptrs = ptrs_heap.ptrw();
                            }
                            const Variant *first_arg = &vm.stack[vm.stack.size() - arg_count];
                            for (int i = 0; i < arg_count; i++) {
                                ptrs[i] = first_arg + i;
                            }
                            GDExtensionCallError err;
                            memset(&err, 0, sizeof(err));
                            base_ref.callp(*sn, ptrs, arg_count, call_ret, err);
                            vm.stack.resize(vm.stack.size() - arg_count - 1);
                            if (error_state.has_error) {
                                if (try_recover_error(Variant())) { VG_BREAK; }
                                success = false;
                                goto cleanup;
                            }
                            push_value(std::move(call_ret));
                            VG_BREAK;
                        }
                    }
                }

                // Pop arguments (reverse order)
                Array args;
                args.resize(arg_count);
                for (int i = arg_count - 1; i >= 0; i--) {
                    args[i] = pop_value();
                }
                // Pop the base object
                Variant base = pop_value();
                String method = read_constant(name_idx);

                // GetNode/GetNodeOrNull on explicit base (Brotato: current_scene.GetNode("GameObjects")).
                // Must run before owner-relative dispatch_builtin_call fallback.
                if (!handled && VGGodotOwnerBuiltins::try_resolve_node_on_base(this, base, method, args, call_ret)) {
                    handled = true;
                }

                // --- Check builtin-for-base-variable dispatchers ---
                if (!handled) {
                    Variant br;
                    if (VisualGasicBuiltins::call_builtin_for_base_variant(this, base, method, args, br)) {
                        call_ret = br;
                        handled = true;
                    }
                }

                // --- VG class instance method call (object ID stored as int) ---
                if (!handled && vgfast::vtype(base) == Variant::INT) {
                    int obj_id = (int)base;
                    if (object_instances.has(obj_id)) {
                        call_ret = call_object_method(obj_id, method, args);
                        handled = true;
                    }
                }

                // --- Godot Object method call ---
                if (!handled && vgfast::vtype(base) == Variant::OBJECT) {
                    Object* obj = Object::cast_to<Object>(base);
                    if (obj) {
                        // DrawRect/DrawLine snake_case to CanvasItem.draw_* (illegal
                        // outside _draw). Queue on VGVectorCanvas2D, else RS.
                        if (try_vg_vector_canvas_call(obj, method, args, call_ret)) {
                            handled = true;
                        } else if (CanvasItem *ci = Object::cast_to<CanvasItem>(obj)) {
                            String ml = method.to_lower();
                            if ((ml == "drawrect" || ml == "draw_rect") && args.size() >= 1 && vgfast::vtype(args[0]) == Variant::RECT2) {
                                bool fill = true;
                                Color col(1, 1, 1, 1);
                                if (args.size() >= 5) {
                                    fill = (bool)args[3];
                                    col = fill ? Color(args[4]) : Color(args[2]);
                                } else {
                                    if (args.size() > 1) col = Color(args[1]);
                                    if (args.size() > 2) fill = (bool)args[2];
                                }
                                VisualGasicInstance::safe_canvas_draw_rect(ci, (Rect2)args[0], col, fill);
                                handled = true;
                            } else if ((ml == "drawline" || ml == "draw_line") && args.size() >= 2 && vgfast::vtype(args[0]) == Variant::VECTOR2) {
                                Color col = args.size() > 2 ? Color(args[2]) : Color(1, 1, 1, 1);
                                float width = args.size() > 3 ? (float)args[3] : 1.0f;
                                VisualGasicInstance::safe_canvas_draw_line(ci, (Vector2)args[0], (Vector2)args[1], col, width);
                                handled = true;
                            } else if ((ml == "drawcircle" || ml == "draw_circle") && args.size() >= 2 && vgfast::vtype(args[0]) == Variant::VECTOR2) {
                                Color col = args.size() > 2 ? Color(args[2]) : Color(1, 1, 1, 1);
                                VisualGasicInstance::safe_canvas_draw_circle(ci, (Vector2)args[0], (float)args[1], col);
                                handled = true;
                            }
                        }
                        if (!handled) {
                            Variant virt_ret;
                            if (call_vg_engine_virtual(obj, method, args, virt_ret)) {
                                call_ret = virt_ret;
                                handled = true;
                            }
                        }
                        if (!handled && Object::cast_to<VisualGasicScript>(obj) &&
                                try_call_vg_owner_method(obj, method, args, call_ret)) {
                            handled = true;
                        }
                        if (!handled && obj->has_method(method)) {
                            String snake_check = method.to_snake_case();
                            if (snake_check != "draw_rect" && snake_check != "draw_line" && snake_check != "draw_circle") {
                                call_ret = obj->callv(method, args);
                                handled = true;
                            }
                        }
                        if (!handled) {
                            String snake = method.to_snake_case();
                            if (snake != "draw_rect" && snake != "draw_line" && snake != "draw_circle" && obj->has_method(snake)) {
                                call_ret = obj->callv(snake, args);
                                handled = true;
                            } else if (try_call_vg_owner_method(obj, method, args, call_ret)) {
                                handled = true;
                            }
                        }
                    }
                }

                // --- Variant method call (structs like Vector2, Rect2, etc.) ---
                if (!handled && vgfast::vtype(base) != Variant::OBJECT && vgfast::vtype(base) != Variant::NIL) {
                    // VB/C# ToString() — structs have stringify(), not a bound method.
                    if (args.is_empty() && method.nocasecmp_to("ToString") == 0) {
                        call_ret = base.stringify();
                        handled = true;
                    }
                    String method_to_call;
                    if (!handled) {
                        method_to_call = VisualGasicBuiltins::resolve_variant_method_name(base, method);
                    }
                    if (!handled && !method_to_call.is_empty()) {
                        GDExtensionCallError err;
                        Variant res;
                        Vector<Variant> args_store;
                        args_store.resize(args.size());
                        Variant *args_w = args_store.ptrw();
                        Vector<const Variant*> arg_ptrs;
                        arg_ptrs.resize(args.size());
                        const Variant **ptrs_w = arg_ptrs.ptrw();
                        String dict_method = method_to_call.to_lower();
                        bool coerce_dict_key = vgfast::vtype(base) == Variant::DICTIONARY && args.size() >= 1 &&
                                vg_dictionary_method_uses_key(dict_method);
                        for (int i = 0; i < args.size(); i++) {
                            args_w[i] = (coerce_dict_key && i == 0) ? vg_dictionary_key(args[i]) : args[i];
                            ptrs_w[i] = &args_w[i];
                        }
                        base.callp(method_to_call, ptrs_w, args.size(), res, err);
                        call_ret = res;
                        handled = true;
                    }
                }

                // obj.prop(i) parses as OP_METHOD_CALL. Public arrays/dicts are
                // properties, not methods — index the property instead of
                // returning Nil (which later crashes as Runtime Error 5).
                if (!handled && arg_count == 1) {
                    if (try_property_index_get(base, method, args[0], call_ret)) {
                        handled = true;
                    }
                }

                if (!handled) {
                    // Method call on Null / Nothing — raise error
                    const bool base_is_null = vgfast::vtype(base) == Variant::NIL ||
                            (vgfast::vtype(base) == Variant::OBJECT && !Object::cast_to<Object>(base));
                    if (base_is_null) {
                        raise_error("Method call on Null object: ." + method, 91);
                        if (try_recover_error(Variant())) { VG_BREAK; }
                        success = false;
                        goto cleanup;
                    }
                    // Last resort: call_internal with the method name
                    // (some builtins might only exist in the statement path)
                    bool stmt_found = false;
                    dispatch_builtin_call(method, args, stmt_found);
                    call_ret = Variant();
                }

				if (error_state.has_error) {
					if (try_recover_error(Variant())) { VG_BREAK; }
					success = false;
					goto cleanup;
				}
                push_value(std::move(call_ret));
                if (vm.ip < code_size && code[vm.ip] == OP_AWAIT) {
                    pending_await_from_call = true;
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_iter_array, OP_ITER_ARRAY): {
                // Push arr[idx] for For Each loop body (currently unused —
                // For Each uses OP_GET_ARRAY instead, but reserved for future
                // optimization with fused iteration).
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t arr_slot = code[vm.ip++];
                uint8_t idx_slot = code[vm.ip++];
                if (arr_slot >= locals.size() || idx_slot >= locals.size()) {
                    success = false; goto cleanup;
                }
                Variant &arr_v = locals.write[arr_slot];
                int64_t idx = (int64_t)locals[idx_slot];
                if (vgfast::vtype(arr_v) == Variant::ARRAY) {
                    Array a = arr_v;
                    if (idx >= 0 && idx < a.size()) {
                        push_value(a[idx]);
                    } else {
                        push_value(Variant());
                    }
                } else {
                    push_value(Variant());
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_dict_keys_call, OP_DICT_KEYS_CALL): {
                // If TOS is a Dictionary, replace it with its keys() array.
                // Strings become character arrays; arrays pass through unchanged.
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant &top = vm.stack.back();
                if (vgfast::vtype(top) == Variant::DICTIONARY) {
                    Dictionary dict = top;
                    if (!dict.is_empty()) {
                        top = dict.keys();
                    } else {
                        // Empty Dictionary placeholder — check VGDict pool.
                        // The For Each collection was likely loaded from a local slot
                        // that uses sole-owner VGDict optimization. Reconstruct keys.
                        Array keys;
                        // Scan backward in bytecode for the source local slot
                        // Pattern: OP_GET_LOCAL(1) slot(1) | OP_DICT_KEYS_CALL(1)
                        // vm.ip currently points past OP_DICT_KEYS_CALL:
                        //   vm.ip - 1 = OP_DICT_KEYS_CALL
                        //   vm.ip - 2 = slot byte
                        //   vm.ip - 3 = OP_GET_LOCAL
                        int dkc_pos = (int)vm.ip - 1;
                        if (dkc_pos >= 2 && code[dkc_pos - 2] == OP_GET_LOCAL) {
                            uint8_t slot = code[dkc_pos - 1];
                            if (slot < VGDICT_POOL_MAX && vgdict_slot_active[slot]) {
                                keys = vgdict_pool[slot].keys();
                            }
                        }
                        if (keys.size() > 0) {
                            top = keys;
                        } else {
                            top = dict.keys(); // empty array
                        }
                    }
				} else if (vgfast::vtype(top) == Variant::STRING) {
					String text = top;
					Array chars;
					chars.resize(text.length());
					for (int i = 0; i < text.length(); i++) {
						chars[i] = String::chr(text[i]);
					}
					top = chars;
				} else if (vgfast::vtype(top) == Variant::OBJECT) {
					// Collection iterates its items in order.
					VGCollection *vg_coll = Object::cast_to<VGCollection>((Object *)top);
					if (vg_coll) {
						top = vg_coll->to_array();
					}
				}
                VG_BREAK;
            }
            VG_CASE(vg_op_push_with, OP_PUSH_WITH): {
                // Pop TOS and push onto the With context stack.
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                Variant val = pop_value();
                // Handle VGDict sole-owner optimization: if the value is an
                // empty Dictionary placeholder, check if it came from a VGDict slot
                // and materialize the real dictionary.
                if (vgfast::vtype(val) == Variant::DICTIONARY) {
                    Dictionary d = val;
                    if (d.is_empty()) {
                        // Check preceding bytecode for OP_GET_LOCAL pattern
                        int pw_pos = (int)vm.ip - 1; // OP_PUSH_WITH position
                        if (pw_pos >= 2 && code[pw_pos - 2] == OP_GET_LOCAL) {
                            uint8_t slot = code[pw_pos - 1];
                            if (slot < VGDICT_POOL_MAX && vgdict_slot_active[slot]) {
                                val = vgdict_pool[slot].to_godot_dict();
                            }
                        }
                    }
                }
                with_stack.push_back(val);
                VG_BREAK;
            }
            VG_CASE(vg_op_pop_with, OP_POP_WITH): {
                // Pop the With context stack.
                if (!with_stack.is_empty()) {
                    with_stack.remove_at(with_stack.size() - 1);
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_get_with, OP_GET_WITH): {
                // Push the current With context object onto the value stack.
                if (with_stack.is_empty()) {
                    UtilityFunctions::printerr("VisualGasic: OP_GET_WITH outside With block");
                    push_value(Variant());
                } else {
                    push_value(with_stack[with_stack.size() - 1]);
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_setup_try, OP_SETUP_TRY): {
                // Set up an exception handler: [OP] [OFFSET_16]
                // v3.2: Push onto handler stack (supports nested Try/Catch).
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                uint8_t hi = code[vm.ip++];
                uint8_t lo = code[vm.ip++];
                int offset = (hi << 8) | lo;
                int catch_ip = (int)vm.ip + offset;
                
                TryHandler handler;
                handler.catch_ip = catch_ip;
                handler.stack_depth = (int)vm.stack.size();
                try_handler_stack.push_back(handler);
                sync_try_depth();
                error_state.has_error = false;
                VG_BREAK;
            }
            VG_CASE(vg_op_pop_try, OP_POP_TRY): {
                // No error in try block — pop the handler.
                if (!try_handler_stack.is_empty()) {
                    try_handler_stack.resize(try_handler_stack.size() - 1);
                    sync_try_depth();
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_throw, OP_THROW): {
                // Throw an exception: stack has [error_code, message]
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                Variant msg_v = pop_value();
                Variant code_v = pop_value();
                String msg;
                int err_code;
                if (msg_v.get_type() == Variant::NIL) {
                    // Throw <operand> without a separate message (Throw "text", Throw New Exception(...)).
                    vg_exception_from_operand(code_v, msg, err_code);
                } else {
                    msg = (String)msg_v;
                    err_code = (int)code_v;
                }
                
                // Always update the Err object (VB6 Err.Raise contract)
                raise_error(msg, err_code);
                
                // v3.2: Use centralized error recovery (try/catch, On Error, etc.)
                if (!try_recover_error(Variant(), false)) {
                    // A caller may catch this; the top-level dispatcher reports
                    // errors that remain unhandled after propagation.
                    success = false;
                    goto cleanup;
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_rethrow, OP_RETHROW): {
                String msg = "Application error";
                int err_code = 0;
                if (variables.has("Err") && variables["Err"].get_type() == Variant::DICTIONARY) {
                    Dictionary d = variables["Err"];
                    if (d.has("Description")) msg = String(d["Description"]);
                    if (d.has("Number")) err_code = (int)d["Number"];
                }
                raise_error(msg, err_code);
                if (!try_recover_error(Variant(), false)) {
                    success = false;
                    goto cleanup;
                }
                VG_BREAK;
            }

            // ── v2.10.0: File I/O Opcodes ──
            VG_CASE(vg_op_open_file, OP_OPEN_FILE): {
                uint8_t mode = code[vm.ip++];
                int file_num = (int)pop_value();
                String path = pop_value();
                if (open_files.has(file_num)) {
                    raise_error(String("File already open: ") + String::num(file_num), 55);
                    if (!try_recover_error(Variant(), false)) {
                        // In NONE mode, keep VB6 behavior: error printed, continue
                    }
                } else {
                    Ref<FileAccess> fa;
                    if (mode == 0) fa = FileAccess::open(path, FileAccess::READ);
                    else if (mode == 1) fa = FileAccess::open(path, FileAccess::WRITE);
                    else if (mode == 2) {
                        if (FileAccess::file_exists(path)) {
                            fa = FileAccess::open(path, FileAccess::READ_WRITE);
                            if (fa.is_valid()) fa->seek_end();
                        } else {
                            fa = FileAccess::open(path, FileAccess::WRITE);
                        }
                    }
                    if (fa.is_null()) {
                        raise_error(String("Failed to open file: ") + path, 53);
                        if (!try_recover_error(Variant(), false)) {
                            // In NONE mode, keep VB6 behavior: error printed, continue
                        }
                    } else {
                        open_files[file_num] = fa;
                    }
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_close_file, OP_CLOSE_FILE): {
                int file_num = (int)pop_value();
                if (file_num == 0) {
                    open_files.clear();
                } else if (open_files.has(file_num)) {
                    open_files.erase(file_num);
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_print_file, OP_PRINT_FILE): {
                uint8_t arg_count = code[vm.ip++];
                // Pop args in reverse (they were pushed left-to-right)
                Vector<Variant> args;
                args.resize(arg_count);
                for (int i = arg_count - 1; i >= 0; i--) args.write[i] = pop_value();
                int file_num = (int)pop_value();
                if (open_files.has(file_num)) {
                    Ref<FileAccess> fa = open_files[file_num];
                    String line;
                    for (int i = 0; i < args.size(); i++) {
                        if (i > 0) line += " ";
                        line += String(args[i]);
                    }
                    fa->store_line(line);
                } else {
                    raise_error(String("Bad file number: ") + String::num(file_num), 52);
                    if (!try_recover_error(Variant(), false)) {
                        // NONE mode: error printed, continue
                    }
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_write_file, OP_WRITE_FILE): {
                uint8_t arg_count = code[vm.ip++];
                Vector<Variant> args;
                args.resize(arg_count);
                for (int i = arg_count - 1; i >= 0; i--) args.write[i] = pop_value();
                int file_num = (int)pop_value();
                if (open_files.has(file_num)) {
                    Ref<FileAccess> fa = open_files[file_num];
                    String line;
                    for (int i = 0; i < args.size(); i++) {
                        if (i > 0) line += ",";
                        Variant v = args[i];
                        if (vgfast::vtype(v) == Variant::STRING) {
                            line += String("\"") + String(v) + String("\"");
                        } else {
                            line += String(v);
                        }
                    }
                    fa->store_line(line);
                } else {
                    raise_error(String("Bad file number: ") + String::num(file_num), 52);
                    if (!try_recover_error(Variant(), false)) {
                        // NONE mode: error printed, continue
                    }
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_input_file, OP_INPUT_FILE): {
                int file_num = (int)pop_value();
                if (open_files.has(file_num)) {
                    Ref<FileAccess> fa = open_files[file_num];
                    PackedStringArray csv = fa->get_csv_line();
                    push_value(csv.size() > 0 ? Variant(csv[0]) : Variant(String()));
                } else {
                    raise_error(String("Bad file number: ") + String::num(file_num), 52);
                    push_value(String());
                    if (!try_recover_error(Variant(), false)) {
                        // NONE mode: error printed, continue
                    }
                }
                VG_BREAK;
            }
            VG_CASE(vg_op_line_input, OP_LINE_INPUT): {
                int file_num = (int)pop_value();
                if (open_files.has(file_num)) {
                    Ref<FileAccess> fa = open_files[file_num];
                    push_value(fa->get_line());
                } else {
                    raise_error(String("Bad file number: ") + String::num(file_num), 52);
                    push_value(String());
                    if (!try_recover_error(Variant(), false)) {
                        // NONE mode: error printed, continue
                    }
                }
                VG_BREAK;
            }

            // ── v2.10.0: GoSub / Return ──
            VG_CASE(vg_op_gosub, OP_GOSUB): {
                // Read 16-bit offset (like OP_JUMP)
                uint8_t hi = code[vm.ip++];
                uint8_t lo = code[vm.ip++];
                int target = (hi << 8) | lo;
                // Push return address
                gosub_return_stack.push_back(vm.ip);
                vm.ip = target;
                VG_BREAK;
            }
            VG_CASE(vg_op_return_gosub, OP_RETURN_GOSUB): {
                if (gosub_return_stack.size() > 0) {
                    vm.ip = gosub_return_stack[gosub_return_stack.size() - 1];
                    gosub_return_stack.resize(gosub_return_stack.size() - 1);
                } else {
                    // No GoSub context — treat as normal return (exit sub/function)
                    r_ret = Variant();
                    success = true;
                    goto cleanup;
                }
                VG_BREAK;
            }

            // Threading (v2.11.0)
            VG_CASE(vg_op_lock, OP_LOCK): {
                instance_mutex_.lock();
                VG_BREAK;
            }
            VG_CASE(vg_op_unlock, OP_UNLOCK): {
                instance_mutex_.unlock();
                VG_BREAK;
            }

            // Bytecode Parallel For (v2.11.0 Phase 4)
            VG_CASE(vg_op_parallel_for_begin, OP_PARALLEL_FOR_BEGIN): {
                // Layout: OP_PARALLEL_FOR_BEGIN [var_slot] [body_len_hi] [body_len_lo]
                // Stack (TOS first): step, end, start
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                int var_slot = code[vm.ip++];
                int body_len = (code[vm.ip] << 8) | code[vm.ip + 1];
                vm.ip += 2;

                Variant v_step  = pop_value();
                Variant v_end   = pop_value();
                Variant v_start = pop_value();

                int64_t start_val = to_int(v_start);
                int64_t end_val   = to_int(v_end);
                int64_t step_val  = to_int(v_step);
                if (step_val == 0) step_val = 1;

                int body_start_ip = vm.ip;
                int body_end_ip   = vm.ip + body_len;

                // Build iteration indices.
                std::vector<int64_t> indices;
                for (int64_t i = start_val;
                     (step_val > 0 ? i <= end_val : i >= end_val);
                     i += step_val) {
                    indices.push_back(i);
                }
                int iter_count = (int)indices.size();

                if (iter_count <= 0) {
                    // No iterations — skip body.
                    vm.ip = body_end_ip;
                    VG_BREAK;
                }

                // Before dispatching body iterations, flush current locals
                // to variables[] so that the body (which uses var_sync) can
                // see the parent scope.
                for (int li = 0; li < locals.size() && li < chunk->local_names.size(); li++) {
                    const String &lname = chunk->local_names[li];
                    if (!lname.is_empty() && !builtin_constants.has(lname)) {
                        variables[lname] = locals[li];
                    }
                }

                // --- Serial fallback for small loops (thread overhead > benefit) ---
                if (iter_count <= 32) {
                    bool saved_vs = needs_var_sync;
                    needs_var_sync = true;
                    for (int idx = 0; idx < iter_count; idx++) {
                        if (var_slot >= 0 && var_slot < chunk->local_names.size()) {
                            String vn = chunk->local_names[var_slot];
                            if (!vn.is_empty()) {
                                variables[vn] = Variant(indices[idx]);
                            }
                        }
                        Variant body_ret;
                        execute_bytecode(chunk, func, body_ret,
                                         body_start_ip, body_end_ip,
                                         nullptr);
                    }
                    needs_var_sync = saved_vs;

                    // Refresh parent locals from variables[] so subsequent
                    // OP_GET_LOCAL picks up body changes (e.g. total).
                    for (int li = 0; li < locals.size() && li < chunk->local_names.size(); li++) {
                        const String &lname = chunk->local_names[li];
                        if (!lname.is_empty()) {
                            if (variables.has(lname)) locals.write[li] = variables[lname];
                            else if (builtin_constants.has(lname)) locals.write[li] = builtin_constants[lname];
                        }
                    }
                    vm.ip = body_end_ip;
                    VG_BREAK;
                }

                // --- Parallel execution via WorkerThreadPool ---
                {
                    // Force locked (serialised) path for ALL parallel workers.
                    // The lock-free path (per-worker isolated locals) requires
                    // a truly thread-safe execution environment, but
                    // execute_bytecode() accesses shared instance state (debug
                    // stack, debug_state, vgdict_pool, EngineDebugger, etc.)
                    // that is NOT thread-safe.  Until a lightweight worker-only
                    // interpreter is implemented, serialise through the mutex
                    // to guarantee correctness.
                    //
                    // Performance is still improved over the original because:
                    //  - No per-iteration deep Dictionary clone
                    //  - Thread-local VM state avoids stack conflicts
                    //  - Serial threshold (≤32) avoids pool overhead for small loops
                    bool body_has_lock = true;

                    PForBytecodeData pf_data;
                    pf_data.instance      = this;
                    pf_data.chunk         = chunk;
                    pf_data.func          = func;
                    pf_data.body_start_ip = body_start_ip;
                    pf_data.body_end_ip   = body_end_ip;
                    pf_data.var_slot      = var_slot;
                    pf_data.needs_lock    = body_has_lock;
                    pf_data.indices.assign(indices.begin(), indices.end());
                    pf_data.parent_locals = locals;  // snapshot for lock-free workers

                    WorkerThreadPool* pool = WorkerThreadPool::get_singleton();
                    int64_t group_id = pool->add_native_group_task(
                        &VisualGasicInstance::_pfor_bytecode_worker,
                        &pf_data,
                        iter_count,
                        -1,    // tasks_needed = auto
                        false  // not high priority
                    );
                    pool->wait_for_group_task_completion(group_id);
                }

                // Refresh parent locals from variables[] after parallel body.
                for (int li = 0; li < locals.size() && li < chunk->local_names.size(); li++) {
                    const String &lname = chunk->local_names[li];
                    if (!lname.is_empty()) {
                        if (variables.has(lname)) locals.write[li] = variables[lname];
                        else if (builtin_constants.has(lname)) locals.write[li] = builtin_constants[lname];
                    }
                }

                vm.ip = body_end_ip;
                VG_BREAK;
            }

            VG_CASE(vg_op_parallel_for_end, OP_PARALLEL_FOR_END): {
                // Workers reach this opcode at the end of the parallel body.
                // The main thread should never execute it (it skips past via
                // vm.ip = body_end_ip above).  Treat as clean exit for safety.
                success = true;
                goto cleanup;
            }

            // Task.Run bytecode (v2.11.0 Phase 5)
            VG_CASE(vg_op_task_run_begin, OP_TASK_RUN_BEGIN): {
                // Layout: OP_TASK_RUN_BEGIN [name_const(2)] [bg_flag] [body_len_hi] [body_len_lo]
                if (vm.ip + 4 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                uint8_t bg_flag  = code[vm.ip++];
                int body_len = (code[vm.ip] << 8) | code[vm.ip + 1];
                vm.ip += 2;

                String task_name = (name_idx < chunk->constants.size())
                    ? String(chunk->constants[name_idx])
                    : String("Task_") + String::num_int64(active_tasks.size());
                bool is_background = (bg_flag != 0);

                int body_start_ip = vm.ip;
                int body_end_ip   = vm.ip + body_len;

                // Flush locals to variables[] so the worker body can see them.
                for (int li = 0; li < locals.size() && li < chunk->local_names.size(); li++) {
                    const String &lname = chunk->local_names[li];
                    if (!lname.is_empty() && !builtin_constants.has(lname)) {
                        variables[lname] = locals[li];
                    }
                }

                // Allocate worker data (freed after wait/completion).
                TaskRunBCData* data = new TaskRunBCData();
                data->instance      = this;
                data->chunk         = chunk;
                data->func          = func;
                data->body_start_ip = body_start_ip;
                data->body_end_ip   = body_end_ip;
                data->task_name     = task_name;
                data->task_idx      = active_tasks.size();

                TaskInfo task_info;
                task_info.task_name = task_name;
                task_info.is_background = is_background;
                task_info.is_completed = false;

                WorkerThreadPool* pool = WorkerThreadPool::get_singleton();
                int64_t pool_task_id = pool->add_native_task(
                    &VisualGasicInstance::_task_run_bc_worker, data);
                task_info.task_id = pool_task_id;
                active_tasks.push_back(task_info);

                // In the bytecode path ALL tasks wait immediately because
                // VMState (vm.ip, vm.stack) is per-instance, not per-thread.
                // A background worker calling execute_bytecode would race
                // with the main thread's VM state.  True background execution
                // will be available when VMState is made per-call (future).
                pool->wait_for_task_completion(pool_task_id);
                active_tasks.write[data->task_idx].is_completed = true;
                // Refresh locals from variables[] after task completes.
                for (int li = 0; li < locals.size() && li < chunk->local_names.size(); li++) {
                    const String &lname = chunk->local_names[li];
                    if (!lname.is_empty()) {
                        if (variables.has(lname)) locals.write[li] = variables[lname];
                        else if (builtin_constants.has(lname)) locals.write[li] = builtin_constants[lname];
                    }
                }
                delete data;

                vm.ip = body_end_ip;
                VG_BREAK;
            }

            VG_CASE(vg_op_task_run_end, OP_TASK_RUN_END): {
                // Workers reach this at the end of a task body.
                success = true;
                goto cleanup;
            }

            VG_CASE(vg_op_task_wait, OP_TASK_WAIT): {
                // Layout: OP_TASK_WAIT [wait_all_flag]
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t wait_all_flag = code[vm.ip++];

                WorkerThreadPool* pool = WorkerThreadPool::get_singleton();

                if (wait_all_flag) {
                    // Wait for ALL active tasks.
                    for (int ti = 0; ti < active_tasks.size(); ti++) {
                        if (!active_tasks[ti].is_completed && active_tasks[ti].task_id >= 0) {
                            pool->wait_for_task_completion(active_tasks[ti].task_id);
                            active_tasks.write[ti].is_completed = true;
                        }
                    }
                } else {
                    // Wait for ANY active task.
                    bool found = false;
                    while (!found) {
                        for (int ti = 0; ti < active_tasks.size(); ti++) {
                            if (!active_tasks[ti].is_completed && active_tasks[ti].task_id >= 0) {
                                if (pool->is_task_completed(active_tasks[ti].task_id)) {
                                    active_tasks.write[ti].is_completed = true;
                                    found = true;
                                    break;
                                }
                            }
                        }
                        if (!found) {
                            OS::get_singleton()->delay_usec(100);
                        }
                    }
                }

                // Refresh locals from variables[] after wait.
                for (int li = 0; li < locals.size() && li < chunk->local_names.size(); li++) {
                    const String &lname = chunk->local_names[li];
                    if (!lname.is_empty()) {
                        if (variables.has(lname)) locals.write[li] = variables[lname];
                        else if (builtin_constants.has(lname)) locals.write[li] = builtin_constants[lname];
                    }
                }
                VG_BREAK;
            }

            // Await (v4.2.0) — coroutine dispatch with Signal/timer/task support.
            // If top-of-stack is a Signal, connect one-shot and create a scene
            // tree timer that resumes after the signal fires.  If it's a numeric
            // value, treat as a timer duration (seconds).  Task-like objects
            // (VGTask, PyAsyncTask) yield until IsComplete / IsFailed.
            VG_CASE(vg_op_await, OP_AWAIT): {
                Variant awaited;
                const bool from_call = pending_await_from_call;
                pending_await_from_call = false;
                if (vgfast::vtype(pending_await_handle) != Variant::NIL) {
                    awaited = pending_await_handle;
                    pending_await_handle = Variant();
                } else {
                    if (!ensure_stack(1)) { success = false; goto cleanup; }
                    awaited = pop_value();
                }

				Object *source = nullptr;
				StringName signal_name;
				Ref<SceneTreeTimer> timer;
				bool task_pending = false;
				if (from_call && vgfast::vtype(awaited) != Variant::SIGNAL) {
					VgAwaitTaskState call_task = vg_inspect_await_task(awaited);
					if (!call_task.recognized) {
						// Await Helper() / Await WaitFlag(): the call already
						// finished, so the return value is not a timer or signal.
						VG_BREAK;
					}
				}
				if (vgfast::vtype(awaited) == Variant::SIGNAL) {
					Signal signal = awaited;
					source = signal.get_object();
					signal_name = signal.get_name();
				} else if (vgfast::vtype(awaited) == Variant::INT || vgfast::vtype(awaited) == Variant::FLOAT) {
					double seconds = awaited;
					SceneTree *tree = resolve_scene_tree();
					if (!Math::is_finite(seconds) || seconds < 0) {
						raise_error("Await duration must be a finite nonnegative number of seconds", 5);
						if (!try_recover_error(Variant(), false)) { success = false; goto cleanup; }
						VG_BREAK;
					}
					if (Math::is_finite(seconds) && seconds >= 0 && tree) {
						timer = tree->create_timer(seconds);
						source = timer.ptr(); signal_name = "timeout";
					}
				} else if (vgfast::vtype(awaited) == Variant::OBJECT) {
					VgAwaitTaskState state = vg_inspect_await_task(awaited);
					if (state.recognized) {
						Object *await_obj = awaited;
						if (await_obj && (await_obj->get_class() == "GDScriptFunctionState" ||
								String(await_obj->get_class()).contains("FunctionState"))) {
							const int64_t state_id = (int64_t)await_obj->get_instance_id();
							if (gdscript_function_await_results.has(state_id)) {
								VG_BREAK;
							}
							source = awaited; signal_name = "completed"; task_pending = true;
						} else {
						if (state.is_failed) {
							raise_error(state.error.is_empty() ? String("Async task failed") : state.error, 5);
							if (!try_recover_error(Variant(), false)) { success = false; goto cleanup; }
							VG_BREAK;
						}
						if (state.is_complete) { VG_BREAK; }
						source = awaited; signal_name = "completed"; task_pending = true;
						}
					}
				}
				if (!owner || !source || signal_name == StringName() || !source->has_signal(signal_name)) {
					raise_error("Await expects a Signal, nonnegative timer duration, or task with a completed signal", 13);
					if (!try_recover_error(Variant(), false)) { success = false; goto cleanup; }
					VG_BREAK;
				}
				CoroutineState cs;
				// Keep the original id across later Awaits so GDScript
				// `await vg_fn()` stays bound to the first suspension.
				cs.id = (p_resume && p_resume->id != 0) ? p_resume->id : next_ast_coroutine_id++;
				cs.chunk = chunk; cs.function = func;
				cs.function_name = func ? func->name : String("<main>");
				cs.instruction_pointer = task_pending ? last_opcode_offset : vm.ip;
				cs.vm_locals = locals;
				for (int i = 0; i < VGDICT_POOL_MAX; i++) {
					if (vgdict_slot_active[i]) {
						cs.fast_dictionaries.push_back({i, vgdict_pool[i].to_godot_dict()});
					}
				}
				cs.operands.assign(vm.stack.begin() + stack_base, vm.stack.end());
				cs.blocks = vm.block_scope_frames;
				for (const TryHandler &handler : try_handler_stack) {
					cs.handlers.push_back({handler.catch_ip, handler.stack_depth - (int)stack_base});
				}
				cs.contexts = with_stack;
				cs.source_file = debug_bc_source_file;
				cs.error_mode = error_state.mode; cs.error_label = error_state.label;
				if (task_pending) cs.await_result = awaited;
				coroutine_stack.push_back(cs);
				bytecode_coroutine_suspended = true;
				last_suspended_coroutine_id = cs.id;
				if (!connect_await_signal(source, signal_name, cs.id, false)) {
					coroutine_stack.remove_at(coroutine_stack.size() - 1);
					bytecode_coroutine_suspended = false;
					raise_error("Cannot connect Await continuation", 5);
					if (!try_recover_error(Variant(), false)) { success = false; goto cleanup; }
					VG_BREAK;
				}
				if (task_pending) {
					VgAwaitTaskState state = vg_inspect_await_task(awaited);
					if (state.is_complete || state.is_failed) {
						Array packed;
						packed.push_back((int64_t)source->get_instance_id());
						packed.push_back(String(signal_name));
						Callable(owner, "_vg_dispatch_await").bind(packed).call_deferred();
					}
				}
				with_stack.resize(initial_with_depth);
				goto cleanup;
                VG_BREAK;
            }

            // RaiseEvent (v3.5.0) — emit a Godot signal on the owner object.
            VG_CASE(vg_op_raise_event, OP_RAISE_EVENT): {
                if (vm.ip + 2 >= code_size) { success = false; goto cleanup; }
                int name_idx = read_const_index();
                uint8_t arg_count = code[vm.ip++];
                if (!ensure_stack(arg_count)) { success = false; goto cleanup; }
                StringName sname = String(read_constant(name_idx));
                if (owner) {
                    if (arg_count == 0) {
                        owner->emit_signal(sname);
                    } else if (arg_count == 1) {
                        Variant a0 = pop_value();
                        owner->emit_signal(sname, a0);
                    } else if (arg_count == 2) {
                        Variant a1 = pop_value();
                        Variant a0 = pop_value();
                        owner->emit_signal(sname, a0, a1);
                    } else if (arg_count == 3) {
                        Variant a2 = pop_value();
                        Variant a1 = pop_value();
                        Variant a0 = pop_value();
                        owner->emit_signal(sname, a0, a1, a2);
                    } else if (arg_count == 4) {
                        Variant a3 = pop_value();
                        Variant a2 = pop_value();
                        Variant a1 = pop_value();
                        Variant a0 = pop_value();
                        owner->emit_signal(sname, a0, a1, a2, a3);
                    } else {
                        // 5+ args: pop all, use first 5
                        Array args;
                        args.resize(arg_count);
                        for (int i = arg_count - 1; i >= 0; i--) {
                            args[i] = pop_value();
                        }
                        owner->emit_signal(sname, args[0], args[1], args[2], args[3], args[4]);
                    }
                } else {
                    // No owner — just pop and discard args
                    for (int i = 0; i < arg_count; i++) pop_value();
                }
                VG_BREAK;
            }

            // AddressOf (v5.0.1) — create a Callable from a method name.
            VG_CASE(vg_op_address_of, OP_ADDRESS_OF): {
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                String method_name = pop_value();
                if (owner) {
                    push_value(Callable(owner, method_name));
                } else {
                    UtilityFunctions::printerr("VisualGasic: AddressOf requires an owner object");
                    push_value(Variant());
                }
                VG_BREAK;
            }

            // ── M5: MemoryBuffer opcodes ──────────────────────────────────
            // Each accesses a PackedByteArray stored in a local slot,
            // performing direct byte/word/dword reads/writes without
            // the Variant overhead of OP_GET_ARRAY / OP_SET_ARRAY.
            // ───────────────────────────────────────────────────────────────

            // OP_BUF_ALLOC [SLOT]  — pop size, create PackedByteArray, store in locals[slot]
            VG_CASE(vg_op_buf_alloc, OP_BUF_ALLOC): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t size = to_int(pop_value());
                if (size < 0) size = 0;
                if (slot >= locals.size()) {
                    raise_error("OP_BUF_ALLOC: slot out of range");
                    if (try_recover_error(Variant())) break;
                    success = false; goto cleanup;
                }
                PackedByteArray buf;
                buf.resize((int)size);
                // Zero-fill
                for (int i = 0; i < buf.size(); i++) buf.set(i, 0);
                sync_local(slot, Variant(buf));
                VG_BREAK;
            }

            // OP_BUF_FREE [SLOT]  — free buffer, set locals[slot] = nil
            VG_CASE(vg_op_buf_free, OP_BUF_FREE): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (slot < locals.size()) {
                    sync_local(slot, Variant());
                }
                VG_BREAK;
            }

            // OP_BUF_READ8 [SLOT]  — pop offset, push byte as int64
            VG_CASE(vg_op_buf_read8, OP_BUF_READ8): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t offset = to_int(pop_value());
                if (slot >= locals.size()) {
                    push_value((int64_t)0);
                    VG_BREAK;
                }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) {
                    push_value((int64_t)0);
                    VG_BREAK;
                }
                PackedByteArray buf = var;
                if (offset >= 0 && offset < buf.size()) {
                    push_value((int64_t)(uint8_t)buf[offset]);
                } else {
                    push_value((int64_t)0);
                }
                VG_BREAK;
            }

            // OP_BUF_WRITE8 [SLOT]  — pop value, pop offset, buf[offset] = (uint8_t)value
            VG_CASE(vg_op_buf_write8, OP_BUF_WRITE8): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                int64_t value = to_int(pop_value());
                int64_t offset = to_int(pop_value());
                if (slot >= locals.size()) { VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) { VG_BREAK; }
                PackedByteArray buf = var;
                if (offset >= 0 && offset < buf.size()) {
                    buf.set((int)offset, (uint8_t)(value & 0xFF));
                    sync_local(slot, Variant(buf));
                }
                VG_BREAK;
            }

            // OP_BUF_READ16 [SLOT]  — pop offset, push 16-bit LE word as int64
            VG_CASE(vg_op_buf_read16, OP_BUF_READ16): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t offset = to_int(pop_value());
                if (slot >= locals.size()) { push_value((int64_t)0); VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) { push_value((int64_t)0); VG_BREAK; }
                PackedByteArray buf = var;
                if (offset >= 0 && offset + 1 < buf.size()) {
                    uint16_t word = (uint8_t)buf[offset] | ((uint16_t)(uint8_t)buf[offset + 1] << 8);
                    push_value((int64_t)word);
                } else {
                    push_value((int64_t)0);
                }
                VG_BREAK;
            }

            // OP_BUF_WRITE16 [SLOT]  — pop value, pop offset, write 16-bit LE
            VG_CASE(vg_op_buf_write16, OP_BUF_WRITE16): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                int64_t value = to_int(pop_value());
                int64_t offset = to_int(pop_value());
                if (slot >= locals.size()) { VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) { VG_BREAK; }
                PackedByteArray buf = var;
                if (offset >= 0 && offset + 1 < buf.size()) {
                    buf.set((int)offset, (uint8_t)(value & 0xFF));
                    buf.set((int)(offset + 1), (uint8_t)((value >> 8) & 0xFF));
                    sync_local(slot, Variant(buf));
                }
                VG_BREAK;
            }

            // OP_BUF_READ32 [SLOT]  — pop offset, push 32-bit LE dword as int64
            VG_CASE(vg_op_buf_read32, OP_BUF_READ32): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t offset = to_int(pop_value());
                if (slot >= locals.size()) { push_value((int64_t)0); VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) { push_value((int64_t)0); VG_BREAK; }
                PackedByteArray buf = var;
                if (offset >= 0 && offset + 3 < buf.size()) {
                    uint32_t dword = (uint8_t)buf[offset]
                        | ((uint32_t)(uint8_t)buf[offset + 1] << 8)
                        | ((uint32_t)(uint8_t)buf[offset + 2] << 16)
                        | ((uint32_t)(uint8_t)buf[offset + 3] << 24);
                    push_value((int64_t)dword);
                } else {
                    push_value((int64_t)0);
                }
                VG_BREAK;
            }

            // OP_BUF_WRITE32 [SLOT]  — pop value, pop offset, write 32-bit LE
            VG_CASE(vg_op_buf_write32, OP_BUF_WRITE32): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                int64_t value = to_int(pop_value());
                int64_t offset = to_int(pop_value());
                if (slot >= locals.size()) { VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) { VG_BREAK; }
                PackedByteArray buf = var;
                if (offset >= 0 && offset + 3 < buf.size()) {
                    buf.set((int)offset, (uint8_t)(value & 0xFF));
                    buf.set((int)(offset + 1), (uint8_t)((value >> 8) & 0xFF));
                    buf.set((int)(offset + 2), (uint8_t)((value >> 16) & 0xFF));
                    buf.set((int)(offset + 3), (uint8_t)((value >> 24) & 0xFF));
                    sync_local(slot, Variant(buf));
                }
                VG_BREAK;
            }

            // OP_BUF_SIZE [SLOT]  — push buf.size()
            VG_CASE(vg_op_buf_size, OP_BUF_SIZE): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (slot >= locals.size()) { push_value((int64_t)0); VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) {
                    push_value((int64_t)0);
                } else {
                    PackedByteArray buf = var;
                    push_value((int64_t)buf.size());
                }
                VG_BREAK;
            }

            // OP_BUF_RESIZE [SLOT]  — pop new_size, buf.resize()
            VG_CASE(vg_op_buf_resize, OP_BUF_RESIZE): {
                if (vm.ip >= code_size) { success = false; goto cleanup; }
                uint8_t slot = code[vm.ip++];
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t new_size = to_int(pop_value());
                if (slot >= locals.size()) { VG_BREAK; }
                Variant &var = locals.write[slot];
                if (vgfast::vtype(var) != Variant::PACKED_BYTE_ARRAY) { VG_BREAK; }
                PackedByteArray buf = var;
                buf.resize((int)new_size);
                sync_local(slot, Variant(buf));
                VG_BREAK;
            }

            // v6.2: Global VGMemoryBuffer fast path — fuses OP_GET_GLOBAL +
            // the Object/VGMemoryBuffer branch of OP_GET_ARRAY into a single
            // opcode for Public/global "New MemoryBuffer(...)" variables
            // (module-level buffer vars stay a real VGMemoryBuffer Object;
            // see OP_BUF_* above for the separate local-slot PackedByteArray
            // path). Removes one opcode dispatch + one Variant stack
            // round-trip + the array-type cascade per access on the hottest
            // per-cycle path in the C64/GBA emulators (Mem_Read/Mem_Write).
            //
            // OP_GET_GLOBAL_BUF8 [NAME_CONST]  — pop offset, push PeekByte(offset)
            VG_CASE(vg_op_get_global_buf8, OP_GET_GLOBAL_BUF8): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(1)) { success = false; goto cleanup; }
                int64_t offset = to_int(pop_value());
                String name = read_constant(idx);
                Variant gvar = variables.get(name, Variant());
                if (vgfast::vtype(gvar) == Variant::OBJECT) {
                    Object *obj = gvar;
                    VGMemoryBuffer *mb = Object::cast_to<VGMemoryBuffer>(obj);
                    if (mb) {
                        push_value((int64_t)mb->peek_byte(offset));
                        VG_BREAK;
                    }
                }
                // Not allocated yet / wrong type — same graceful default as
                // the generic OP_GET_ARRAY Object branch would give.
                push_value((int64_t)0);
                VG_BREAK;
            }

            // OP_SET_GLOBAL_BUF8 [NAME_CONST]  — pop value, pop offset, PokeByte(offset, value)
            VG_CASE(vg_op_set_global_buf8, OP_SET_GLOBAL_BUF8): {
                if (vm.ip + 1 >= code_size) { success = false; goto cleanup; }
                int idx = read_const_index();
                if (!ensure_stack(2)) { success = false; goto cleanup; }
                int64_t value = to_int(pop_value());
                int64_t offset = to_int(pop_value());
                String name = read_constant(idx);
                Variant gvar = variables.get(name, Variant());
                if (vgfast::vtype(gvar) == Variant::OBJECT) {
                    Object *obj = gvar;
                    VGMemoryBuffer *mb = Object::cast_to<VGMemoryBuffer>(obj);
                    if (mb) {
                        mb->poke_byte(offset, (int)(value & 0xFF));
                    }
                }
                VG_BREAK;
            }

            // ── M6: Optimization Hint opcodes ────────────────────────────
            // These are NOPs at runtime — they only serve as markers for the
            // optimizer/fusion passes. The compiler emits them to tell the
            // optimizer that a variable slot has specific properties.
            // ──────────────────────────────────────────────────────────────
            // ── M6: Select Case Jump Table ──────────────────────────
            // Dense integer Select Case (e.g. opcode decoders) compile to
            // O(1) dispatch instead of O(n) if-else chains.
            VG_CASE(vg_op_jump_table, OP_JUMP_TABLE): {
                int min_cix = (int)code[vm.ip] | ((int)code[vm.ip+1] << 8); vm.ip += 2;
                int max_cix = (int)code[vm.ip] | ((int)code[vm.ip+1] << 8); vm.ip += 2;
                int16_t def_off = (int16_t)(code[vm.ip] | (code[vm.ip+1] << 8)); vm.ip += 2;
                int num_cases = (int)code[vm.ip] | ((int)code[vm.ip+1] << 8); vm.ip += 2;
                // Table entries occupy [vm.ip, vm.ip + num_cases*2); all stored
                // offsets (def_off and per-slot offsets) are relative to the end
                // of the table (table_end), not to vm.ip itself (table_start) —
                // see try_compile_jump_table() in visual_gasic_compiler.cpp.
                int table_bytes = num_cases * 2;

                Variant top = pop_value();
                int64_t val = 0;
                if (vgfast::vtype(top) == Variant::INT) val = (int64_t)top;
                else if (vgfast::vtype(top) == Variant::FLOAT) {
                    double dv = (double)top;
                    val = (int64_t)dv;
                    // 2.5 must not match Case 2: only whole Doubles index the table.
                    if ((double)val != dv) { vm.ip += table_bytes + def_off; VG_BREAK; }
                }
                else { vm.ip += table_bytes + def_off; VG_BREAK; }

                int64_t min_val = (int64_t)chunk->constants[min_cix];
                int64_t max_val = (int64_t)chunk->constants[max_cix];

                if (val < min_val || val > max_val) {
                    vm.ip += table_bytes + def_off;
                } else {
                    int64_t idx = val - min_val;
                    if (idx >= 0 && idx < (int64_t)num_cases) {
                        int16_t _off = (int16_t)(code[vm.ip + idx*2] | (code[vm.ip + idx*2 + 1] << 8));
                        vm.ip += table_bytes + _off;
                    } else {
                        vm.ip += table_bytes + def_off;
                    }
                }
                VG_BREAK;
            }


            VG_CASE(vg_op_hint_accum, OP_HINT_ACCUMULATOR):
            VG_CASE(vg_op_hint_counter, OP_HINT_LOOP_COUNTER):
            VG_CASE(vg_op_hint_pure, OP_HINT_PURE_CALL): {
                // Hint opcodes: just skip the implicit 1-byte operand (slot/idx)
                // without executing anything. The optimizer will consume them
                // during the optimize() pass (they are NOP'd out before runtime).
                vm.ip++; // skip slot byte
                VG_BREAK;
            }

#if VG_USE_COMPUTED_GOTO
            vg_op_fastloop: {
                // Reached through dispatch_table_fast only: `op` is one of the
                // lean loop's opcodes.  The loop runs from this instruction
                // until one it does not take, and reports where it stopped.
                // When that is this very instruction (not its plain case, or a
                // Whenever section is mirroring the locals), the opcode's own
                // handler runs it as if the loop were not there.
                if (VG_LIKELY(!needs_var_sync)) {
                    if (VG_UNLIKELY(fastloop_verify)) {
                        // VG_FASTLOOP_VERIFY=1: the frame description must be
                        // what a fresh fast_frame_sync() gives.  A frame
                        // variable set anywhere but the prologue and the
                        // inline call push/pop shows up here.
                        const VMFastFrame seen = fast_frame;
                        fast_frame_sync();
                        if (!seen.same_as(fast_frame)) {
                            fprintf(stderr, "VG_FASTLOOP_VERIFY: stale frame description in %s at offset %d (inline depth %d)\n",
                                    func ? func->name.utf8().get_data() : "<main>",
                                    vm.ip - 1, (int)vm.inline_frame_count);
                            abort();
                        }
                    }
                    const int fast_ip = vm_fast_run(fast_frame, vm.ip - 1);
                    if (fast_ip != vm.ip - 1) {
                        vm.ip = fast_ip;
                        VG_BREAK;
                    }
                }
                goto *dispatch_table[op];
            }
#endif

            vg_op_default: default:
                UtilityFunctions::printerr("VisualGasic: unsupported opcode ", (int)op);
                success = false;
                goto cleanup;
        }
    }

#undef VG_CASE
#undef VG_BREAK
#if VG_USE_COMPUTED_GOTO
#undef VG_USE_COMPUTED_GOTO
#endif

cleanup:
    // Bail-outs from inside an inline callee land here with its frame still
    // live.  A runtime error propagates to the inline caller (call_internal's
    // unhandled-error path) and this run carries on at the call site, where
    // the caller's recovery decides; any other bail (stack underflow, bad
    // operand …) fails the whole run, so every inline frame is unwound first
    // and the base frame's cleanup below sees its own state.
    if (vm.inline_frame_count > inline_base_count) {
        if (!success && error_state.has_error) {
            inline_frame_pop(false, true);
            success = true;
            goto vg_dispatch_next;
        }
        while (vm.inline_frame_count > inline_base_count) {
            inline_frame_pop(false, true);
        }
    }
    // Materialize any active VGFastStringDict pools back into locals[]
    // so that cleanup/return-value logic sees a proper Godot Dictionary.
    for (int i = 0; i < VGDICT_POOL_MAX; i++) {
        if (vgdict_slot_active[i]) {
            if (i < locals.size()) {
                locals.write[i] = vgdict_pool[i].to_godot_dict();
            }
            vgdict_pool[i].clear();
            vgdict_slot_active[i] = false;
        }
    }

    // When fast-path was active (needs_var_sync == false), locals were NOT
    // written to the variables[] Dictionary during execution.  Flush them
    // now so that the caller / AST interpreter can read the final values.
    // IMPORTANT: Only flush on success.  On failure the AST fallback will
    // re-execute the function from scratch, so we must leave variables[]
    // untouched.  This eliminates the need for variables.duplicate(true)
    // in call_internal() — the single biggest performance bottleneck.
    // NOTE: Skip the flush for parallel workers (p_initial_locals != nullptr)
    // because worker locals are private; shared state goes through
    // OP_GET_GLOBAL / OP_SET_GLOBAL protected by Lock/Unlock.
    // Declared slots (Dim'd locals, params, return) stay out of variables[]
    // too: call_internal erases every callee local right after the call, so
    // flushing them was a dead insert+erase pair per local per call.  The
    // only reader of a flushed declared local is a top-level run with no
    // SubDefinition (test runner / tooling), which keeps the full flush.
    const bool flush_declared = (func == nullptr);
    // Undeclared (implicit) locals of a Sub/Function are dead on exit too:
    // call_internal snapshots every such name that already existed in
    // variables[] and restores it after the call, and erases the rest — so
    // the flushed value is never observable.  Only a top-level run (no func)
    // or a body that publishes its locals for Parallel For / Task.Run
    // workers has a reader.  call_internal's save/erase scans skip the same
    // case (see skip_local_scope there) — keep the two in step.
    const bool flush_implicit = (func == nullptr) || chunk->publishes_locals;
    if (success && !needs_var_sync && !p_initial_locals && flush_implicit) {
        for (int i = 0; i < locals.size() && i < chunk->local_names.size(); i++) {
            if (is_fast_slot(i)) continue; // fast-call params/return never enter variables[]
            if (!flush_declared && is_declared_slot(i)) continue;
            const String &name = chunk->local_names[i];
            if (name.is_empty()) continue;
            // Part Y: compiler-generated temporaries (__cse_*, __inv_to_*,
            // __const_step_*) are pure intraprocedural scratch — written before
            // read, dead the moment their consuming opcode runs, and "__"-
            // prefixed so they can never be a user/global name the caller or
            // AST fallback reads back (VB6 identifiers start with a letter).
            // Flushing them into variables[] is doubly wasteful: a guaranteed-
            // miss builtin_constants.has() probe (the dominant residual per-call
            // Dictionary::has on leaf functions — a leaf `f(x)=x+1` compiles
            // exactly one __cse_ temp, so this fired on every single call) PLUS
            // a variables[] insert that only pollutes the dict with a dead
            // value.  This is the exact mirror of the Part R entry-seed skip —
            // never flush a compiler temp.
            if (name.length() >= 2 && name[0] == '_' && name[1] == '_') continue;
            if (!builtin_constants.has(name)) {
                variables[name] = locals[i];
            }
        }
    }

    // On failure, rollback global variables that OP_SET_GLOBAL wrote directly
    // to variables[].  Without this, the AST fallback would re-execute the
    // entire function, causing globals to be double-mutated (e.g. wave += 1
    // runs in bytecode, then again in AST → wave += 2).
    // Skip for parallel workers — they don't own global rollback.
    // Only for a bail that WILL be re-run: a run that stops on a runtime
    // error is not re-executed (call_internal keeps used_bytecode), and the
    // writes made before the error stand, as in VB6 and in the AST tier —
    // rolling them back made `On Error Resume Next` / Try-Catch callers see
    // different module state per tier.
    if (!success && !error_state.has_error && !p_initial_locals && saved_globals.size() > 0) {
        for (int i = 0; i < saved_globals.size(); i++) {
            variables[saved_globals[i].first] = saved_globals[i].second;
        }
    }

    if (success) {
        if (has_explicit_return) {
            // r_ret already holds the Return value (OP_RETURN_VALUE).
            // Bug fix: Also write to variables[func->name] so that
            // call_internal's return-value lookup sees it. Otherwise
            // the default-initialized value (0/"") wins over the
            // actual Return value.
            // Fast-call Functions read their result straight from the return
            // slot, so skip the variables[] write (it would leak func->name).
            if (func && func->type == SubDefinition::TYPE_FUNCTION && !fast_call) {
                variables[func->name] = r_ret;
            }
        } else if (vm.stack.size() > stack_base) {
            // Snapshot the stack top before restore_vm() trims it.
            vgfast::assign(r_ret, vm.stack[vm.stack.size() - 1]);
        } else if (vgfast::vtype(r_ret) != Variant::NIL) {
            r_ret = Variant();
        }
    }
    restore_vm();
    finalize_stack_profile();
    finalize_profile();

    // Capture ByRef param post-call values while callee locals are still live.
    // call_internal() used to read debug_bc_locals after we restore the outer
    // frame below, which pointed at the CALLER's slots — stale/wrong captures
    // for fast-param bytecode subs (e.g. Bump arr(1) never wrote back).
    // A callee that stopped on a runtime error still writes back what it had
    // assigned so far (VB6 ByRef is a reference; the AST walker captures the
    // same way).  A non-error bail is re-run by the AST fallback, which
    // captures on its own.
    if (func && (success || error_state.has_error)) {
        bool any_byref = false;
        for (int pi = 0; pi < func->parameters.size(); pi++) {
            if (func->parameters[pi].is_by_ref) {
                any_byref = true;
                break;
            }
        }
        Vector<Pair<String, Variant>> bc_byref_captures;
        for (int pi = 0; any_byref && pi < func->parameters.size(); pi++) {
            if (!func->parameters[pi].is_by_ref) {
                continue;
            }
            const String &pname = func->parameters[pi].name;
            Variant captured;
            if (chunk && pi < chunk->param_count && pi < locals.size()) {
                captured = locals[pi];
            } else if (chunk) {
                for (int s = 0; s < chunk->local_names.size() && s < locals.size(); s++) {
                    if (chunk->local_names[s].nocasecmp_to(pname) == 0) {
                        captured = locals[s];
                        break;
                    }
                }
            }
            // Slot-bound params are authoritative (a ByRef set to Nothing must
            // write Nothing back); only legacy variables[]-bound chunks fall
            // back to the dictionary.
            if (!fast_call && vgfast::vtype(captured) == Variant::NIL && variables.has(pname)) {
                captured = variables[pname];
            }
            bc_byref_captures.push_back({pname, captured});
        }
        if (!bc_byref_captures.is_empty()) {
            _last_byref_captures = bc_byref_captures;
        }
    }

    // Restore the outer frame's debug pointers (for nested calls).
    debug_bc_locals = prev_debug_bc_locals;
    debug_bc_chunk  = prev_debug_bc_chunk;
    debug_bc_ip = prev_debug_bc_ip;
    prev_debug_bc_source_file.move_into(debug_bc_source_file);
    
    // Pop debug stack frame (must match push above; skipped for parallel workers,
    // sub-range bodies, AND when no debugger was attached at entry — Part O).
    if (debug_frames_active) {
        VisualGasicLanguage::pop_stack_frame();
    }
    
    if (!success) {
        if (vgfast::vtype(r_ret) != Variant::NIL) {
            r_ret = Variant();
        }
        return false;
    }

    // r_ret holds the explicit Return value or the stack-top snapshot (or
    // NIL); a Function without an explicit Return reads its named result.
    if (func && func->type == SubDefinition::TYPE_FUNCTION && !has_explicit_return) {
        if (fast_call && fast_return_slot >= 0 && fast_return_slot < locals.size()) {
            // Fast-call: the implicit `FuncName = expr` result lives in the
            // dedicated return slot, never in variables[].
            vgfast::assign(r_ret, locals[fast_return_slot]);
        } else if (variables.has(func->name)) {
            r_ret = variables[func->name];
        }
    }
    return true;
}
