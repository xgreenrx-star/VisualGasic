// VisualGasic JIT Tier 2 — Native x86-64 Function Body Compilation
// See visual_gasic_jit_tier2.h for design overview.

#include "visual_gasic_jit_tier2.h"
#include "visual_gasic_instance.h"
#include "visual_gasic_builtins.h"
#include "visual_gasic_optimizer.h"
#include "vg_variant_fast.h"
#include <godot_cpp/variant/variant_internal.hpp>
#include <memory>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <cmath>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <unordered_set>
#if VG_JIT_WIN64
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// minwindef.h defines VOID as void, which breaks IRType::VOID below.
#ifdef VOID
#undef VOID
#endif
#endif
#if VG_JIT_MACOS
#include <pthread.h>
#include <libkern/OSCacheControl.h>
#ifndef MAP_JIT
#define MAP_JIT 0x800
#endif
extern "C" void pthread_jit_write_protect_np(int enable) __attribute__((weak_import));
#endif

using namespace godot;

namespace {

// Tier2 locals are only I64/F64 bit patterns. String (and most Variant) results
// from host_call are dropped to 0, which then surfaces as 0.0 after finish_host_ret
// — e.g. FormatCoordHelper(ByVal Double) As String returned 0.0 for every call
// after HOT_THRESHOLD. Keep those bodies on the interpreter.
bool jit_tier2_name_eq_ci(const char *a, const char *b) {
	if (!a || !b) {
		return false;
	}
	for (int i = 0;; i++) {
		unsigned char ca = (unsigned char)a[i];
		unsigned char cb = (unsigned char)b[i];
		if (ca >= 'A' && ca <= 'Z') {
			ca = (unsigned char)(ca - 'A' + 'a');
		}
		if (cb >= 'A' && cb <= 'Z') {
			cb = (unsigned char)(cb - 'A' + 'a');
		}
		if (ca != cb) {
			return false;
		}
		if (ca == 0) {
			return true;
		}
	}
}

bool jit_tier2_non_numeric_callee(const char *name) {
	if (!name || !name[0]) {
		return false;
	}
	// Builtins whose return value is String (or otherwise not I64/F64).
	static const char *k_names[] = {
		"cstr", "str", "replace", "left", "right", "mid", "trim", "ltrim", "rtrim",
		"lcase", "ucase", "chr", "format", "space", "hex", "oct", "string",
		"join", "typename", "chrw", "strconv", "guidtostring", nullptr
	};
	for (int i = 0; k_names[i]; i++) {
		if (jit_tier2_name_eq_ci(name, k_names[i])) {
			return true;
		}
	}
	// Container / Godot-type constructors in call position
	// (PackedVector3Array(), Array(...), Dictionary(), Color(...)) — their
	// result is never representable as an I64/F64 slot.  A JIT'd
	// `points = PackedVector3Array()` silently became a no-op otherwise.
	static const char *k_ctor_names[] = {
		"array", "dictionary", "createnode", "vector2", "vector2i", "vector3", "vector3i",
		"vector4", "vector4i", "rect2", "rect2i", "color", "color8", "rgb", "transform2d",
		"transform3d", "basis", "quaternion", "plane", "aabb", "callable", "nodepath",
		"stringname", nullptr
	};
	for (int i = 0; k_ctor_names[i]; i++) {
		if (jit_tier2_name_eq_ci(name, k_ctor_names[i])) {
			return true;
		}
	}
	if ((name[0] == 'p' || name[0] == 'P') && std::strlen(name) > 6) {
		char prefix[7];
		for (int i = 0; i < 6; i++) prefix[i] = (char)std::tolower((unsigned char)name[i]);
		prefix[6] = 0;
		if (std::strcmp(prefix, "packed") == 0) {
			return true;
		}
	}
	return false;
}

bool jit_tier2_chunk_has_non_numeric_slots(const BytecodeChunk *chunk) {
	if (!chunk || !chunk->fast_params) {
		return false;
	}
	// 3 = String, 5 = Array, 6 = Variant/other (Vector3, Object, …) in the
	// compiler's fast_*_coerce enum; only 0/1/2/4 slots are representable
	// as I64/F64 bit patterns.
	auto non_numeric = [](int8_t c) { return c == 3 || c == 5 || c == 6; };
	if (non_numeric(chunk->fast_return_coerce)) {
		return true;
	}
	for (int i = 0; i < chunk->fast_param_coerce.size(); i++) {
		if (non_numeric(chunk->fast_param_coerce[i])) {
			return true;
		}
	}
	return false;
}

} // namespace

Variant VisualGasicInstance::jit_invoke_call(const String &method, const Array &args, bool &handled) {
    handled = false;
    // QueueRedraw and the other canvas helpers are instance draw calls. The
    // numeric builtin list does not know them, so a JIT'd hot function would
    // otherwise drop queue_redraw() and keep the first canvas frame.
    Variant draw_args[8];
    const int n = args.size() < 8 ? args.size() : 8;
    for (int i = 0; i < n; i++) {
        draw_args[i] = args[i];
    }
    bool draw_found = false;
    if (try_dispatch_draw_call(method, draw_args, n, draw_found) && draw_found) {
        handled = true;
        return Variant();
    }
    return call_internal(method, args, handled);
}

Variant VisualGasicInstance::jit_invoke_user_call(const String &method, const Variant *args, int argc, bool &handled, JitCallSiteMemo &memo) {
    handled = false;
    refresh_script_caches();
    if (memo.inst != this || memo.generation != _member_cache_generation) {
        memo.inst = this;
        memo.generation = _member_cache_generation;
        memo.has_res = false;
    }
    if (memo.has_res) {
        return call_internal(method, args, argc, handled, &memo.res);
    }
    bool draw_found = false;
    if (try_dispatch_draw_call(method, args, argc, draw_found) && draw_found) {
        handled = true;
        return Variant();
    }
    Variant r = call_internal(method, args, argc, handled);
    if (handled && memo.generation == _member_cache_generation) {
        const String key = method.to_lower() + "#" + String::num_int64(argc);
        if (const CallResolutionCacheEntry *cr = _call_resolution_cache.getptr(key)) {
            if (cr->resolved) {
                memo.res = *cr;
                memo.has_res = true;
            }
        }
    }
    return r;
}

// Tier-2 lowers every OP_CALL to a RUNTIME_CALL whose result is kept as an
// I64/F64 bit pattern.  A user Function returning anything else (Variant,
// Vector3, Array, String, Object, …) would have its result truncated to 0,
// so the lowering must refuse such callees.  Mirrors call_internal's lookup
// order: host script Subs first, then imported modules.
bool VisualGasicInstance::jit_callee_returns_non_numeric(const String &name, int argc) {
	bool numeric_user_callee = false;
    auto non_numeric_return = [](const SubDefinition *sd) -> bool {
        if (!sd || sd->type != SubDefinition::TYPE_FUNCTION) return false;
        String t = sd->return_type.to_lower();
        return !(t == "integer" || t == "long" || t == "longlong" || t == "single" ||
                 t == "double" || t == "boolean" || t == "byte" || t == "short" ||
                 t == "currency" || t == "date");
    };
    if (script.is_valid() && script->ast_root) {
        for (int i = 0; i < script->ast_root->subs.size(); i++) {
            const SubDefinition *sd = script->ast_root->subs[i];
            if (sd && sd->name.nocasecmp_to(name) == 0) {
				if (non_numeric_return(sd)) return true;
				numeric_user_callee = true;
            }
        }
    }
	if (numeric_user_callee) return false;
    const SubDefinition *imported = find_imported_sub(name, argc, nullptr);
	if (imported) return non_numeric_return(imported);
	// host_call has no owner-method fallback or runtime return-type guard.
	if (owner && classify_draw_kind(name) == 0 &&
			(owner->has_method(name) || owner->has_method(name.to_snake_case()))) {
		return true;
	}
	return false;
}

// Tier 2 may `call` a compiled callee directly only when the name resolves the
// way the interpreter's OP_CALL resolves it.  OP_CALL treats a resolved
// _call_resolution_cache entry as proof that both builtin cascades miss for
// this (name, argc) and goes straight to call_internal; the names it claims
// before looking at that cache (draw calls, Array, VarType, Min/Max/Int/Fix/
// LerpF) are excluded here in the same order.  A site that has not run yet
// has no entry and stays a host call.  Imported-module callees, Declare'd
// externs (FFI dispatch runs first), Static locals (call_internal persists
// them), the lifecycle names call_internal swallows in the editor and the
// opcode profiler (it reports per-Sub rows) also stay there.
bool VisualGasicInstance::jit_resolve_direct_callee(const String &name, int argc, SubDefinition *&r_func, BytecodeChunk *&r_chunk) {
	r_func = nullptr;
	r_chunk = nullptr;
	if (!script.is_valid() || !script->ast_root) return false;
	// Caches not refreshed for this script generation yet: call_internal does
	// that on its next call; nothing here may be trusted until then.
	if (_member_cache_generation != script->bytecode_generation) return false;
	if (!declared_functions.is_empty()) return false;
	static const bool s_opcode_profile = []() {
		const char *env = std::getenv("VG_OPCODE_PROFILE");
		return env && env[0] != '\0' && env[0] != '0';
	}();
	if (s_opcode_profile) return false;
	if (classify_draw_kind(name) != 0) return false;
	const String lower = name.to_lower();
	if (lower == "array" || lower == "vartype" || lower == "min" || lower == "max" ||
			lower == "int" || lower == "fix" || lower == "lerpf") {
		return false;
	}
	static const bool s_editor_hint = Engine::get_singleton()->is_editor_hint();
	if (s_editor_hint && (lower == "_ready" || lower == "_process" || lower == "_physics_process" ||
			lower == "_input" || lower == "_unhandled_input" || lower == "_enter_tree" || lower == "_exit_tree")) {
		return false;
	}
	const String res_key = name.to_lower() + "#" + String::num_int64(argc);
	const CallResolutionCacheEntry *cr = _call_resolution_cache.getptr(res_key);
	if (!cr || !cr->resolved || !cr->func || !cr->chunk_for_locals || cr->owning_module_index >= 0) return false;
	SubDefinition *sd = cr->func;
	if (sd->has_static_locals_cache < 0) {
		int hs = 0;
		for (int si = 0; si < sd->statements.size(); si++) {
			if (sd->statements[si] && sd->statements[si]->type == VisualGasic::STMT_DIM &&
					((VisualGasic::DimStatement *)sd->statements[si])->is_static) { hs = 1; break; }
		}
		sd->has_static_locals_cache = hs;
	}
	if (sd->has_static_locals_cache != 0) return false;
	if (sd->is_static_method) return false;
	r_func = sd;
	r_chunk = cr->chunk_for_locals;
	return true;
}

// The value OP_BYREF_LOAD reads after a host call to `name` is an Integer
// for certain when every Sub of that name in this script declares `param`
// As Integer or As Long: call_internal converts the argument to one on
// entry and the compiler puts a CLng on every assignment to the parameter.
// Any other parameter (Single, untyped, LongLong, Boolean, …) can hold a
// fraction, and so can a Sub this script only imports.
// An array parameter (`slots() As Integer`) is not that scalar. Its As
// clause is the element type, the slot holds an Array, and fast_param_coerce
// is 5. Direct-call lowering already refuses code 5, so this parameter never
// becomes a CALLEE_LOAD. The host OP_BYREF_LOAD path still calls this when
// the write-back destination is an i64 local, which a numeric caller of
// `Touch(n)` can be, so `is_array` has to fail here too.
bool VisualGasicInstance::jit_byref_param_is_integer(const String &name, const String &param) const {
	if (!script.is_valid() || !script->ast_root) return false;
	bool found = false;
	for (int i = 0; i < script->ast_root->subs.size(); i++) {
		const SubDefinition *sd = script->ast_root->subs[i];
		if (!sd || sd->name.nocasecmp_to(name) != 0) continue;
		for (int p = 0; p < sd->parameters.size(); p++) {
			if (sd->parameters[p].name.nocasecmp_to(param) != 0) continue;
			if (sd->parameters[p].is_param_array || sd->parameters[p].is_array) return false;
			const String t = sd->parameters[p].type_hint.to_lower();
			if (t != "integer" && t != "long") return false;
			found = true;
		}
	}
	return found;
}

Variant VisualGasicInstance::jit_byref_capture(const String &name, bool &found) const {
    found = false;
    for (int i = 0; i < _last_byref_captures.size(); i++) {
        if (_last_byref_captures[i].first == name) {
            found = true;
            return _last_byref_captures[i].second;
        }
    }
    return Variant();
}

namespace vgjit2 {

// ═══════════════════════════════════════════════════════════════════
//  CompiledFunc destructor — free executable memory
// ═══════════════════════════════════════════════════════════════════

CompiledFunc::~CompiledFunc() {
    if (!code_mem) return;
#if VG_JIT_WIN64
    VirtualFree(code_mem, 0, MEM_RELEASE);
#elif defined(__linux__) || defined(__APPLE__)
    munmap(code_mem, code_size);
#endif
}

void* install_executable_code(const void* code, size_t code_size, size_t* out_alloc_size) {
    if (!code || code_size == 0 || !out_alloc_size) {
        return nullptr;
    }
#if VG_JIT_NATIVE
    size_t page_size = 4096;
    size_t alloc_size = ((code_size + page_size - 1) / page_size) * page_size;
    if (alloc_size == 0) {
        alloc_size = page_size;
    }

#if VG_JIT_WIN64
    void* mem = VirtualAlloc(nullptr, alloc_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem) {
        return nullptr;
    }
    memcpy(mem, code, code_size);
    DWORD old_protect = 0;
    if (!VirtualProtect(mem, alloc_size, PAGE_EXECUTE_READ, &old_protect)) {
        VirtualFree(mem, 0, MEM_RELEASE);
        return nullptr;
    }
    FlushInstructionCache(GetCurrentProcess(), mem, alloc_size);
    {
        using SetTargetsFn = int (WINAPI *)(HANDLE, void*, SIZE_T, ULONG, void*);
        auto set_targets = (SetTargetsFn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessValidCallTargets");
        if (set_targets) {
            struct CfgTarget { ULONG_PTR offset; ULONG_PTR flags; };
            CfgTarget target;
            target.offset = 0;
            target.flags = 0x1;
            set_targets(GetCurrentProcess(), mem, alloc_size, 1, &target);
        }
    }
#elif VG_JIT_MACOS
    void* mem = mmap(nullptr, alloc_size, PROT_READ | PROT_WRITE | PROT_EXEC,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
    bool map_jit = mem != MAP_FAILED;
    if (!map_jit) {
        mem = mmap(nullptr, alloc_size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED) {
            return nullptr;
        }
    }
    if (map_jit && pthread_jit_write_protect_np) {
        pthread_jit_write_protect_np(0);
    }
    memcpy(mem, code, code_size);
    if (map_jit && pthread_jit_write_protect_np) {
        pthread_jit_write_protect_np(1);
    } else if (!map_jit && mprotect(mem, alloc_size, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, alloc_size);
        return nullptr;
    }
    sys_icache_invalidate(mem, code_size);
#else
    void* mem = mmap(nullptr, alloc_size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) {
        return nullptr;
    }
    memcpy(mem, code, code_size);
    if (mprotect(mem, alloc_size, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, alloc_size);
        return nullptr;
    }
#endif
    *out_alloc_size = alloc_size;
    return mem;
#else
    (void)code;
    (void)code_size;
    *out_alloc_size = 0;
    return nullptr;
#endif
}

// ═══════════════════════════════════════════════════════════════════
//  CodeBuf — x86-64 assembler helpers
// ═══════════════════════════════════════════════════════════════════

void CodeBuf::reset() {
    buf_.clear();
    fixups_.clear();
    label_pos_.clear();
}

int CodeBuf::new_label() {
    int id = (int)label_pos_.size();
    label_pos_.push_back(-1);
    return id;
}

void CodeBuf::bind_label(int id) {
    if (id >= 0 && id < (int)label_pos_.size()) {
        label_pos_[id] = (int)buf_.size();
    }
}

bool CodeBuf::resolve() {
    for (auto& f : fixups_) {
        if (f.label_id < 0 || f.label_id >= (int)label_pos_.size()) {
            return false;
        }
        int target = label_pos_[f.label_id];
        if (target < 0) {
            return false;
        }
        // rel32 patch: target - (patch_offset + 4)
        int32_t rel = (int32_t)(target - (int)(f.patch_offset + 4));
        memcpy(&buf_[f.patch_offset], &rel, 4);
    }
    return true;
}

void CodeBuf::emit_i32(int32_t v) {
    uint8_t b[4];
    memcpy(b, &v, 4);
    for (int i = 0; i < 4; i++) buf_.push_back(b[i]);
}

void CodeBuf::emit_u64(uint64_t v) {
    uint8_t b[8];
    memcpy(b, &v, 8);
    for (int i = 0; i < 8; i++) buf_.push_back(b[i]);
}

// REX prefix: [0100WRXB]
void CodeBuf::rex(bool w, bool r, bool x, bool b) {
    uint8_t v = 0x40;
    if (w) v |= 0x08;
    if (r) v |= 0x04;
    if (x) v |= 0x02;
    if (b) v |= 0x01;
    emit(v);
}

void CodeBuf::modrm(uint8_t mod, uint8_t reg, uint8_t rm) {
    emit((uint8_t)((mod << 6) | ((reg & 7) << 3) | (rm & 7)));
}

// Helper: does register need REX.B or REX.R?
static bool needs_ext(Reg r) { return (uint8_t)r >= 8 && (uint8_t)r <= 15; }
static uint8_t lo3(Reg r) { return (uint8_t)r & 7; }

// push r64
void CodeBuf::push_r(Reg r) {
    if (needs_ext(r)) rex(false, false, false, true);
    emit(0x50 + lo3(r));
}

// pop r64
void CodeBuf::pop_r(Reg r) {
    if (needs_ext(r)) rex(false, false, false, true);
    emit(0x58 + lo3(r));
}

// mov r64, r64
void CodeBuf::mov_rr(Reg dst, Reg src) {
    rex(true, needs_ext(src), false, needs_ext(dst));
    emit(0x89);
    modrm(3, lo3(src), lo3(dst));
}

// mov r64, imm64
void CodeBuf::mov_ri64(Reg dst, int64_t imm) {
    rex(true, false, false, needs_ext(dst));
    emit(0xB8 + lo3(dst));
    emit_u64((uint64_t)imm);
}

// mov r32, imm32 (zero-extends to 64-bit)
void CodeBuf::mov_ri32(Reg dst, int32_t imm) {
    if (needs_ext(dst)) rex(false, false, false, true);
    emit(0xB8 + lo3(dst));
    emit_i32(imm);
}

// add r64, r64
void CodeBuf::add_rr(Reg dst, Reg src) {
    rex(true, needs_ext(src), false, needs_ext(dst));
    emit(0x01);
    modrm(3, lo3(src), lo3(dst));
}

// sub r64, r64
void CodeBuf::sub_rr(Reg dst, Reg src) {
    rex(true, needs_ext(src), false, needs_ext(dst));
    emit(0x29);
    modrm(3, lo3(src), lo3(dst));
}

// imul r64, r64
void CodeBuf::imul_rr(Reg dst, Reg src) {
    rex(true, needs_ext(dst), false, needs_ext(src));
    emit(0x0F); emit(0xAF);
    modrm(3, lo3(dst), lo3(src));
}

// and r64, r64
void CodeBuf::and_rr(Reg dst, Reg src) {
    rex(true, needs_ext(src), false, needs_ext(dst));
    emit(0x21);
    modrm(3, lo3(src), lo3(dst));
}

// or r64, r64
void CodeBuf::or_rr(Reg dst, Reg src) {
    rex(true, needs_ext(src), false, needs_ext(dst));
    emit(0x09);
    modrm(3, lo3(src), lo3(dst));
}

// xor r64, r64
void CodeBuf::xor_rr(Reg dst, Reg src) {
    rex(true, needs_ext(src), false, needs_ext(dst));
    emit(0x31);
    modrm(3, lo3(src), lo3(dst));
}

// neg r64
void CodeBuf::neg_r(Reg r) {
    rex(true, false, false, needs_ext(r));
    emit(0xF7);
    modrm(3, 3, lo3(r));
}

// cqo — sign-extend RAX into RDX:RAX (REX.W 99). Required before idiv.
void CodeBuf::cqo() {
    rex(true, false, false, false);
    emit(0x99);
}

// idiv r64 — signed divide RDX:RAX by r64. Quotient -> RAX, remainder -> RDX.
// REX.W + F7 /7
void CodeBuf::idiv_r(Reg r) {
    rex(true, false, false, needs_ext(r));
    emit(0xF7);
    modrm(3, 7, lo3(r));
}

// inc r64
void CodeBuf::inc_r(Reg r) {
    rex(true, false, false, needs_ext(r));
    emit(0xFF);
    modrm(3, 0, lo3(r));
}

// cmp r64, r64
void CodeBuf::cmp_rr(Reg a, Reg b) {
    rex(true, needs_ext(b), false, needs_ext(a));
    emit(0x39);
    modrm(3, lo3(b), lo3(a));
}

// test r64, r64
void CodeBuf::test_rr(Reg a, Reg b) {
    rex(true, needs_ext(b), false, needs_ext(a));
    emit(0x85);
    modrm(3, lo3(b), lo3(a));
}

// Conditional set helpers: setCC r/m8, then movzx r64, r/m8
// Uses the actual destination register directly when possible to avoid
// unnecessary moves through RAX.
static void emit_setcc(CodeBuf& cb, Reg dst, uint8_t cc_byte) {
    // setCC requires an 8-bit register (al, cl, dl, bl, sil, dil, r8b..r15b).
    // We write to the low byte of dst, then zero-extend.
    uint8_t lo = lo3(dst);
    bool ext = needs_ext(dst);
    // REX prefix needed for sil/dil/r8b+ or if dst >= R8
    if (ext || (uint8_t)dst >= 4) {
        cb.rex(false, false, false, ext);
    }
    cb.emit(0x0F); cb.emit(cc_byte);
    cb.modrm(3, 0, lo);
    // movzx r64, low byte of dst
    cb.rex(true, ext, false, ext);
    cb.emit(0x0F); cb.emit(0xB6);
    cb.modrm(3, lo, lo);
}

void CodeBuf::sete(Reg dst)  { emit_setcc(*this, dst, 0x94); }
void CodeBuf::setne(Reg dst) { emit_setcc(*this, dst, 0x95); }
void CodeBuf::setle(Reg dst) { emit_setcc(*this, dst, 0x9E); }
void CodeBuf::setl(Reg dst)  { emit_setcc(*this, dst, 0x9C); }
void CodeBuf::setge(Reg dst) { emit_setcc(*this, dst, 0x9D); }
void CodeBuf::setg(Reg dst)  { emit_setcc(*this, dst, 0x9F); }
// Unsigned conditions (used after ucomisd for float comparisons)
void CodeBuf::setb(Reg dst)  { emit_setcc(*this, dst, 0x92); }
void CodeBuf::setbe(Reg dst) { emit_setcc(*this, dst, 0x96); }
void CodeBuf::seta(Reg dst)  { emit_setcc(*this, dst, 0x97); }
void CodeBuf::setae(Reg dst) { emit_setcc(*this, dst, 0x93); }

// ── SSE2 double-precision ──

// prefix 0xF2 0x0F <op> for scalar double
static void sse2_arith(CodeBuf& cb, uint8_t op, Reg dst, Reg src) {
    uint8_t d = (uint8_t)dst - (uint8_t)Reg::XMM0;
    uint8_t s = (uint8_t)src - (uint8_t)Reg::XMM0;
    cb.emit(0xF2);
    // REX if needed (xmm8+ would need it, but we only use xmm0-xmm7)
    cb.emit(0x0F);
    cb.emit(op);
    cb.modrm(3, d & 7, s & 7);
}

void CodeBuf::addsd(Reg dst, Reg src) { sse2_arith(*this, 0x58, dst, src); }
void CodeBuf::subsd(Reg dst, Reg src) { sse2_arith(*this, 0x5C, dst, src); }
void CodeBuf::mulsd(Reg dst, Reg src) { sse2_arith(*this, 0x59, dst, src); }
void CodeBuf::divsd(Reg dst, Reg src) { sse2_arith(*this, 0x5E, dst, src); }

void CodeBuf::xorpd(Reg dst, Reg src) {
    uint8_t d = (uint8_t)dst - (uint8_t)Reg::XMM0;
    uint8_t s = (uint8_t)src - (uint8_t)Reg::XMM0;
    emit(0x66); emit(0x0F); emit(0x57);
    modrm(3, d & 7, s & 7);
}

void CodeBuf::movsd_rr(Reg dst, Reg src) {
    uint8_t d = (uint8_t)dst - (uint8_t)Reg::XMM0;
    uint8_t s = (uint8_t)src - (uint8_t)Reg::XMM0;
    emit(0xF2); emit(0x0F); emit(0x10);
    modrm(3, d & 7, s & 7);
}

// ucomisd xmm, xmm — sets EFLAGS for float comparison
void CodeBuf::ucomisd(Reg lhs, Reg rhs) {
    uint8_t l = (uint8_t)lhs - (uint8_t)Reg::XMM0;
    uint8_t r = (uint8_t)rhs - (uint8_t)Reg::XMM0;
    emit(0x66); emit(0x0F); emit(0x2E);
    modrm(3, l & 7, r & 7);
}

// ── Memory: locals array [rdi + slot*8] ──

// mov dst, [rdi + slot*8]
void CodeBuf::load_local_i64(Reg dst, int slot) {
    int32_t disp = slot * 8;
    rex(true, needs_ext(dst), false, false);
    emit(0x8B);
    if (disp == 0) {
        modrm(0, lo3(dst), 7); // [rdi]
    } else if (disp >= -128 && disp <= 127) {
        modrm(1, lo3(dst), 7);
        emit((uint8_t)(int8_t)disp);
    } else {
        modrm(2, lo3(dst), 7);
        emit_i32(disp);
    }
}

// mov [rdi + slot*8], src
void CodeBuf::store_local_i64(int slot, Reg src) {
    int32_t disp = slot * 8;
    rex(true, needs_ext(src), false, false);
    emit(0x89);
    if (disp == 0) {
        modrm(0, lo3(src), 7);
    } else if (disp >= -128 && disp <= 127) {
        modrm(1, lo3(src), 7);
        emit((uint8_t)(int8_t)disp);
    } else {
        modrm(2, lo3(src), 7);
        emit_i32(disp);
    }
}

// movsd xmm, [rdi + slot*8]
void CodeBuf::load_local_f64(Reg xmm, int slot) {
    int32_t disp = slot * 8;
    uint8_t x = (uint8_t)xmm - (uint8_t)Reg::XMM0;
    emit(0xF2); emit(0x0F); emit(0x10);
    if (disp == 0) {
        modrm(0, x & 7, 7);
    } else if (disp >= -128 && disp <= 127) {
        modrm(1, x & 7, 7);
        emit((uint8_t)(int8_t)disp);
    } else {
        modrm(2, x & 7, 7);
        emit_i32(disp);
    }
}

// movsd [rdi + slot*8], xmm
void CodeBuf::store_local_f64(int slot, Reg xmm) {
    int32_t disp = slot * 8;
    uint8_t x = (uint8_t)xmm - (uint8_t)Reg::XMM0;
    emit(0xF2); emit(0x0F); emit(0x11);
    if (disp == 0) {
        modrm(0, x & 7, 7);
    } else if (disp >= -128 && disp <= 127) {
        modrm(1, x & 7, 7);
        emit((uint8_t)(int8_t)disp);
    } else {
        modrm(2, x & 7, 7);
        emit_i32(disp);
    }
}

// Spill: mov dst, [rbp - off]
void CodeBuf::load_spill(Reg dst, int off) {
    int32_t disp = -off;
    rex(true, needs_ext(dst), false, false);
    emit(0x8B);
    if (disp >= -128 && disp <= 127) {
        modrm(1, lo3(dst), 5); // [rbp + disp8]
        emit((uint8_t)(int8_t)disp);
    } else {
        modrm(2, lo3(dst), 5);
        emit_i32(disp);
    }
}

void CodeBuf::store_spill(int off, Reg src) {
    int32_t disp = -off;
    rex(true, needs_ext(src), false, false);
    emit(0x89);
    if (disp >= -128 && disp <= 127) {
        modrm(1, lo3(src), 5);
        emit((uint8_t)(int8_t)disp);
    } else {
        modrm(2, lo3(src), 5);
        emit_i32(disp);
    }
}

// ── Jumps ──

void CodeBuf::jmp_label(int id) {
    emit(0xE9);
    Fixup f; f.label_id = id; f.patch_offset = (int)buf_.size();
    fixups_.push_back(f);
    emit_i32(0); // placeholder
}

void CodeBuf::je_label(int id) {
    emit(0x0F); emit(0x84);
    Fixup f; f.label_id = id; f.patch_offset = (int)buf_.size();
    fixups_.push_back(f);
    emit_i32(0);
}

void CodeBuf::jne_label(int id) {
    emit(0x0F); emit(0x85);
    Fixup f; f.label_id = id; f.patch_offset = (int)buf_.size();
    fixups_.push_back(f);
    emit_i32(0);
}

// ── Prologue / Epilogue ──

void CodeBuf::prologue(int spill_bytes) {
    // push rbp; mov rbp, rsp
    push_r(Reg::RBP);
    mov_rr(Reg::RBP, Reg::RSP);
    // Save callee-saved registers we use: rbx, r12, r13, r14, r15.
    // Windows x64 also treats rdi as callee-saved. The locals pointer is
    // copied into rdi after this prologue.
    push_r(Reg::RBX);
    push_r(Reg::R12);
    push_r(Reg::R13);
    push_r(Reg::R14);
    push_r(Reg::R15);
#if VG_JIT_WIN64
    push_r(Reg::RDI);
#endif
    // Allocate spill area
    if (spill_bytes > 0) {
#if VG_JIT_WIN64
        // push rbp + 6 callee saves leaves rsp ≡ 0. Round the spill to 16.
        int aligned = (spill_bytes + 15) & ~15;
#else
        // After push rbp + 5 callee-saved pushes, rsp ≡ 8 (mod 16).
        // Round the spill up to 16, then add 8 so rsp ≡ 0 before a host call.
        int aligned = ((spill_bytes + 15) & ~15) + 8;
#endif
        rex(true, false, false, false);
        emit(0x81); modrm(3, 5, 4); // sub rsp, imm32
        emit_i32(aligned);
    }
}

void CodeBuf::store_rbp_i64(int off, Reg src) {
    int32_t disp = -off;
    rex(true, needs_ext(src), false, false);
    emit(0x89);
    modrm(2, lo3(src), 5);
    emit_i32(disp);
}

void CodeBuf::load_rbp_i64(Reg dst, int off) {
    int32_t disp = -off;
    rex(true, needs_ext(dst), false, false);
    emit(0x8B);
    modrm(2, lo3(dst), 5);
    emit_i32(disp);
}

void CodeBuf::store_rbp_f64(int off, Reg xmm) {
    int32_t disp = -off;
    uint8_t x = (uint8_t)xmm - (uint8_t)Reg::XMM0;
    emit(0xF2); emit(0x0F); emit(0x11);
    modrm(2, x & 7, 5);
    emit_i32(disp);
}

void CodeBuf::load_rbp_f64(Reg xmm, int off) {
    int32_t disp = -off;
    uint8_t x = (uint8_t)xmm - (uint8_t)Reg::XMM0;
    emit(0xF2); emit(0x0F); emit(0x10);
    modrm(2, x & 7, 5);
    emit_i32(disp);
}

void CodeBuf::lea_rbp(Reg dst, int32_t disp) {
    rex(true, needs_ext(dst), false, false);
    emit(0x8D);
    modrm(2, lo3(dst), 5);
    emit_i32(disp);
}

void CodeBuf::call_abs(uint64_t addr, bool stack_arg5, Reg arg5) {
#if VG_JIT_WIN64
    // Microsoft x64: 32-byte shadow space, rsp 16-aligned at the call.
    // A fifth integer argument sits at [rsp+32]. 48 bytes keeps alignment.
    mov_ri64(Reg::R11, (int64_t)addr);
    int shadow = stack_arg5 ? 48 : 32;
    rex(true, false, false, false);
    emit(0x83); modrm(3, 5, 4); emit((uint8_t)shadow); // sub rsp, shadow
    if (stack_arg5 && arg5 != Reg::NONE) {
        rex(true, needs_ext(arg5), false, false);
        emit(0x89);
        modrm(1, lo3(arg5), 4); // [rsp+disp8] via SIB
        emit(0x24);
        emit(32);
    }
    emit(0x41); emit(0xFF); emit(0xD3); // call r11
    rex(true, false, false, false);
    emit(0x83); modrm(3, 0, 4); emit((uint8_t)shadow); // add rsp, shadow
#else
    (void)stack_arg5;
    (void)arg5;
    mov_ri64(Reg::RAX, (int64_t)addr);
    emit(0xFF);
    emit(0xD0);
#endif
}

void CodeBuf::epilogue() {
    // Skip the spill area and land on the callee-saved registers.
#if VG_JIT_WIN64
    // rbx, r12, r13, r14, r15, rdi → 48 bytes
    emit(0x48); emit(0x8D); emit(0x65); emit((uint8_t)(int8_t)-48);
    pop_r(Reg::RDI);
#else
    // rbx, r12, r13, r14, r15 → 40 bytes. 48 8D 65 D8
    emit(0x48); emit(0x8D); emit(0x65); emit((uint8_t)(int8_t)-40);
#endif
    // Restore callee-saved (reverse order)
    pop_r(Reg::R15);
    pop_r(Reg::R14);
    pop_r(Reg::R13);
    pop_r(Reg::R12);
    pop_r(Reg::RBX);
    // pop rbp; ret
    pop_r(Reg::RBP);
    emit(0xC3);
}

// ═══════════════════════════════════════════════════════════════════
//  Bytecode → IR lowering
// ═══════════════════════════════════════════════════════════════════

// Last opcode lower_bytecode was looking at, so a silent bail can be logged.
static int g_jit_lower_ip = -1;
static int g_jit_lower_op = -1;

// Helper to read a 16-bit value from bytecode
static int read_u16(const uint8_t* code, int ip) {
    return ((int)code[ip] << 8) | (int)code[ip+1];
}

bool Tier2::lower_bytecode(BytecodeChunk* chunk, std::vector<IRInst>& ir, int& vreg_count,
                           std::vector<std::pair<std::string, int>>& global_slots, int& total_slots,
                           std::vector<uint8_t>& slot_is_f64, std::vector<uint8_t>& global_kinds,
                           SlotKindHints& hints, void* inst, const std::string &fn_name) {
    // The VM fuses For back-edges into OP_FOR_INC_LE_LOOP; lower the
    // equivalent INC_LOCAL_I64 + LOOP form from a private copy.
    Vector<uint8_t> defused_code;
    const Vector<uint8_t> &bc_code = VisualGasicOptimizer::defuse_for_jit(chunk->code, defused_code) ? defused_code : chunk->code;
    const uint8_t* code = bc_code.ptr();
    int size = bc_code.size();
    int next_vreg = 0;
    
    // Simulated value stack → maps to virtual registers
    std::vector<int> vstack;
    // Jump-target IP → operand-stack height on every edge that lands there.
    // AndAlso/OrElse push False/True on the short-circuit edge after
    // JUMP_IF_* popped the left operand; a linear walk would still hold the
    // fall-through value. Record heights at jumps; reseat at labels.
    std::unordered_map<int, int> label_stack_height;
    bool prev_unconditional_jump = false;
    
    // vreg → integer constant value (for constant-shift-count detection)
    std::unordered_map<int, int64_t> vreg_const_i64;
    // vreg → global constant-pool index (array base or numeric global)
    std::unordered_map<int, int> vreg_global_idx;
    // vreg → string constant-pool index (only valid as a call argument)
    std::unordered_map<int, int> vreg_str_pool;
    
    // Track the type of each vreg so generic comparisons use correct type
    std::vector<IRType> vreg_type_map;
    auto set_vreg_type = [&](int vreg, IRType t) {
        if (vreg >= (int)vreg_type_map.size()) vreg_type_map.resize(vreg + 1, IRType::I64);
        vreg_type_map[vreg] = t;
    };
    auto get_vreg_type = [&](int vreg) -> IRType {
        if (vreg >= 0 && vreg < (int)vreg_type_map.size()) return vreg_type_map[vreg];
        return IRType::I64;
    };
    auto note_label_height = [&](int target_ip, int height) -> bool {
        auto it = label_stack_height.find(target_ip);
        if (it == label_stack_height.end()) {
            label_stack_height[target_ip] = height;
            return true;
        }
        return it->second == height;
    };
    auto reseat_vstack = [&](int height) {
        vstack.clear();
        for (int i = 0; i < height; i++) {
            int ph = next_vreg++;
            set_vreg_type(ph, IRType::I64);
            vstack.push_back(ph);
        }
    };
    
    // ── Slot kinds ───────────────────────────────────────────────────────
    // A slot has one representation for the whole body: every load takes it
    // and every store converts to it. (The type used to follow the last
    // store in program text. A load that comes before a float store in the
    // text but runs after it — any loop — then read the slot as an Integer
    // and truncated: `Dim x As Single = 1`, `x = x * 0.5 + 0.25` in a For.)
    //
    // Locals and block-scoped Dims are Variants in the interpreter and hold
    // whatever was stored last. A slot that is stored a Single/Double
    // anywhere, or that the compiler tagged as one (local_types 2), is F64
    // throughout; the typed Integer opcodes truncate what they read from it,
    // which is the interpreter's to_int. A float store into a slot lowered
    // as I64 so far is recorded in `hints`, and get_or_compile lowers the
    // body again until a pass adds nothing.
    //
    // Module variables keep the type they hold: OP_SET_GLOBAL converts the
    // stored value to it. Their kind is the type found when the body is
    // compiled (module_slot below), stores convert to it, and
    // try_jit_bytecode enters the native body only while it still holds.
    enum : uint8_t {
        KIND_I64 = CompiledFunc::GLOBAL_I64,
        KIND_F64 = CompiledFunc::GLOBAL_F64,
        KIND_BOOL = CompiledFunc::GLOBAL_BOOL,
        KIND_VREF = CompiledFunc::GLOBAL_VREF
    };
    std::unordered_map<int, uint8_t> slot_kind;    // absent = KIND_I64
    std::unordered_set<int> module_slots;          // virtual slots of module variables
    std::unordered_set<int> const_slots;           // the ones backed by a builtin constant (read only)
    std::unordered_map<int, int> block_slot_key;   // block-scoped slot → its key in hints.f64_block
    for (int si = 0; chunk && si < chunk->local_count; si++) {
        if ((si < chunk->local_types.size() && chunk->local_types[si] == 2) || hints.f64_locals.count(si)) {
            slot_kind[si] = KIND_F64;
        }
    }
    auto kind_of = [&](int slot) -> uint8_t {
        auto it = slot_kind.find(slot);
        return it == slot_kind.end() ? (uint8_t)KIND_I64 : it->second;
    };
    auto slot_type = [&](int slot) -> IRType {
        const uint8_t k = kind_of(slot);
        if (k == KIND_F64) return IRType::F64;
        if (k == KIND_VREF) return IRType::VREF;
        return IRType::I64;
    };
    
    // Virtual global→local slot mapping: globals get slots beyond local_count
    int base_locals = chunk->local_count;
    int next_global_slot = base_locals;
    std::unordered_map<int, int> global_const_to_slot; // constant index → virtual slot
    
    // Map bytecode IP → IR label (for jump targets)
    std::unordered_map<int, int> ip_to_label;
    
    // First pass: identify jump targets and create labels
    // We need to pre-scan for all jump destinations
    {
        int ip = 0;
        while (ip < size) {
            uint8_t op = code[ip];
            switch (op) {
                case OP_JUMP:
                case OP_JUMP_IF_FALSE:
                case OP_JUMP_IF_TRUE: {
                    int offset = read_u16(code, ip + 1);
                    int target = ip + 3 + offset;
                    if (ip_to_label.find(target) == ip_to_label.end()) {
                        ip_to_label[target] = -1; // Will assign label IDs later
                    }
                    ip += 3;
                    break;
                }
                case OP_LOOP: {
                    int offset = read_u16(code, ip + 1);
                    int target = ip + 3 - offset;
                    if (ip_to_label.find(target) == ip_to_label.end()) {
                        ip_to_label[target] = -1;
                    }
                    ip += 3;
                    break;
                }
                default:
                    ip += VisualGasicOptimizer::instruction_size(bc_code, ip);
                    break;
            }
        }
    }
    
    // Assign label IDs
    int next_label = 0;
    for (auto& kv : ip_to_label) {
        kv.second = next_label++;
    }
    
    // Block-scoped Dims (Dim inside For/Do) are a side stack in the VM.
    // Each static PUSH_SCOPE owns a fixed range of JIT slots, zeroed every entry.
    struct BlockScope { int base; int count; };
    std::vector<BlockScope> block_scopes;
    auto block_slot = [&](int frame_from_top, int offset, int &slot_out) -> bool {
        int idx = (int)block_scopes.size() - 1 - frame_from_top;
        if (idx < 0 || idx >= (int)block_scopes.size()) return false;
        if (offset < 0 || offset >= block_scopes[idx].count) return false;
        slot_out = block_scopes[idx].base + offset;
        return true;
    };

    // A Single/Double jump condition (a host-call result, a float local) sits
    // in an XMM register, and the emitter's `test` reads general registers
    // only: `If UserFn(i) Then` tested whatever lived in RBX and took the
    // branch on every iteration. Compare with 0.0 first so the jump sees 0/1.
    auto f64_cond_to_i64 = [&](int cond, int at_ip) -> int {
        if (get_vreg_type(cond) != IRType::F64) return cond;
        IRInst cz;
        cz.op = IROp::CONST_F64;
        cz.type = IRType::F64;
        cz.dest = next_vreg++;
        set_vreg_type(cz.dest, IRType::F64);
        cz.imm_f64 = 0.0;
        cz.bc_offset = at_ip;
        ir.push_back(cz);
        IRInst ne;
        ne.op = IROp::NE_F64;
        ne.type = IRType::BOOL;
        ne.dest = next_vreg++;
        set_vreg_type(ne.dest, IRType::I64);
        ne.src1 = cond;
        ne.src2 = cz.dest;
        ne.bc_offset = at_ip;
        ir.push_back(ne);
        return ne.dest;
    };

    // Module variables are virtual slots keyed by name. A slot adopted for a
    // direct callee before this body names the variable itself, or a second
    // constant index with the same name, must land on the one slot.
    auto global_slot_for_const = [&](int name_idx) -> int {
        auto it = global_const_to_slot.find(name_idx);
        if (it != global_const_to_slot.end()) return it->second;
        int vslot = -1;
        if (name_idx < chunk->constants.size()) {
            String gname = chunk->constants[name_idx].stringify();
            std::string key(gname.utf8().get_data());
            for (const auto &gs : global_slots) {
                if (gs.first == key) { vslot = gs.second; break; }
            }
            if (vslot < 0) {
                vslot = next_global_slot++;
                // Record the name for the caller
                global_slots.push_back({ key, vslot });
            }
        } else {
            vslot = next_global_slot++;
        }
        global_const_to_slot[name_idx] = vslot;
        return vslot;
    };

    auto convert_vreg = [&](int v, IRType want, int at_ip) -> int {
        IRType have = (get_vreg_type(v) == IRType::F64) ? IRType::F64 : IRType::I64;
        if (have == want) return v;
        IRInst cv;
        cv.op = (want == IRType::F64) ? IROp::I64_TO_F64 : IROp::F64_TO_I64;
        cv.type = want;
        cv.dest = next_vreg++;
        set_vreg_type(cv.dest, want);
        cv.src1 = v;
        cv.bc_offset = at_ip;
        ir.push_back(cv);
        return cv.dest;
    };

    // Every slot access goes through these three, so the IR agrees with the
    // slot kinds by construction.
    auto load_slot = [&](int slot, int at_ip) -> int {
        IRInst ld;
        ld.op = IROp::LOAD_LOCAL;
        ld.type = slot_type(slot);
        ld.dest = next_vreg++;
        set_vreg_type(ld.dest, ld.type);
        ld.local_slot = slot;
        ld.bc_offset = at_ip;
        ir.push_back(ld);
        return ld.dest;
    };
    // The slot's value as `want`. F64 → I64 truncates toward zero.
    auto load_slot_as = [&](int slot, IRType want, int at_ip) -> int {
        return convert_vreg(load_slot(slot, at_ip), want, at_ip);
    };
    // false: the value is not a number, or the slot is a builtin constant.
    auto store_slot = [&](int slot, int val, int at_ip) -> bool {
        const IRType vt = get_vreg_type(val);
        if (vt != IRType::I64 && vt != IRType::F64) return false;
        if (const_slots.count(slot)) return false;
        const uint8_t kind = kind_of(slot);
        // The slot holds a Variant*. A store of a number would replace that
        // pointer and the next read would follow it.
        if (kind == KIND_VREF) return false;
        if (kind == KIND_BOOL) {
            // A Boolean module variable takes the truth value of a number.
            IRInst cz;
            cz.op = (vt == IRType::F64) ? IROp::CONST_F64 : IROp::CONST_I64;
            cz.type = vt;
            cz.dest = next_vreg++;
            set_vreg_type(cz.dest, vt);
            cz.bc_offset = at_ip;
            ir.push_back(cz);
            IRInst ne;
            ne.op = (vt == IRType::F64) ? IROp::NE_F64 : IROp::NE_I64;
            ne.type = IRType::BOOL;
            ne.dest = next_vreg++;
            set_vreg_type(ne.dest, IRType::I64);
            ne.src1 = val;
            ne.src2 = cz.dest;
            ne.bc_offset = at_ip;
            ir.push_back(ne);
            val = ne.dest;
        } else if (kind == KIND_F64) {
            val = convert_vreg(val, IRType::F64, at_ip);
        } else if (vt == IRType::F64) {
            if (!module_slots.count(slot)) {
                // A local that is stored a Single/Double: F64 from the next
                // pass on. This pass only runs to the end to find the rest.
                auto bk = block_slot_key.find(slot);
                const bool added = (bk != block_slot_key.end())
                        ? hints.f64_block.insert(bk->second).second
                        : hints.f64_locals.insert(slot).second;
                if (!added) return false;
                hints.grew = true;
            }
            // An Integer module variable truncates, as OP_SET_GLOBAL does.
            val = convert_vreg(val, IRType::I64, at_ip);
        }
        IRInst st;
        st.op = IROp::STORE_LOCAL;
        st.src1 = val;
        st.local_slot = slot;
        st.bc_offset = at_ip;
        ir.push_back(st);
        return true;
    };

    // The kind of a module variable: the type it holds now. A name that is
    // not a module variable resolves, in the interpreter, through builtin
    // constants, the global scope, autoloads, the owner's properties and
    // child controls; only a numeric builtin constant is a slot, and a read
    // only one. Everything else stays on the interpreter: a slot for
    // `ProcessPriority` read 0, and the write-back on exit created a module
    // variable of that name which hid the property from then on.
    auto probe_module_kind = [&](const String &gname, uint8_t &kind, bool &is_const) -> bool {
        is_const = false;
        if (!inst) return false;
        VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(inst);
        Variant::Type gt = Variant::NIL;
        if (vi->get_variables().has(gname)) {
            gt = vi->get_variables()[gname].get_type();
            if (gt == Variant::NIL) {
                // No value yet. The first assignment decides its type; a
                // body compiled before that would have to guess.
                nil_retry_ = true;
                const char *jit_log = std::getenv("VG_JIT_LOG");
                if (jit_log && jit_log[0] == '1') {
                    UtilityFunctions::print("[VG_JIT T2] '", String(fn_name.c_str()), "': module variable '", gname,
                            "' has no value yet; not compiled now");
                }
                return false;
            }
        } else if (vi->get_builtin_constants().has(gname)) {
            gt = vi->get_builtin_constants()[gname].get_type();
            is_const = true;
        } else {
            return false;
        }
        if (gt == Variant::INT) kind = KIND_I64;
        else if (gt == Variant::FLOAT) kind = KIND_F64;
        else if (gt == Variant::BOOL) kind = KIND_BOOL;
        else if (gt == Variant::STRING || gt == Variant::DICTIONARY) kind = KIND_VREF;
        else return false; // Object, Array, Vector2, Color, …: not a slot
        return true;
    };
    // The virtual slot of the module variable named by constant `name_idx`.
    // Its kind is settled on the first reference, load or store.
    auto module_slot = [&](int name_idx, int &vslot) -> bool {
        if (name_idx < 0 || name_idx >= chunk->constants.size()) return false;
        vslot = global_slot_for_const(name_idx);
        if (module_slots.count(vslot)) return true;
        const Variant &cv = chunk->constants[name_idx];
        const String gname = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
        uint8_t kind = KIND_I64;
        bool is_const = false;
        if (!probe_module_kind(gname, kind, is_const)) return false;
        slot_kind[vslot] = kind;
        module_slots.insert(vslot);
        if (is_const) const_slots.insert(vslot);
        return true;
    };

    // ── Direct calls ─────────────────────────────────────────────────────
    // OP_CALL to a user Sub whose native body is self-contained
    // (CompiledFunc::direct_ok) becomes a plain `call` on a slot area in this
    // frame instead of host_call → call_internal → execute_bytecode →
    // try_jit_bytecode.  The lowering reproduces what that chain does for
    // such a callee:
    //   - arguments are coerced per fast_param_coerce, as call_internal does;
    //   - the callee's module variables are copied in from this body's
    //     virtual global slots, and the ones it writes are copied back out
    //     (the host path syncs both through variables[]);
    //   - a ByRef write-back reads the callee's parameter slot where
    //     OP_BYREF_LOAD would read _last_byref_captures;
    //   - the result is an F64 vreg, converted as a host-call result is.
    // Whatever it cannot reproduce keeps the RUNTIME_CALL. So does every call
    // under VG_JIT>=3 (try_jit_bytecode offers each callee to Tier 3 first).
    struct DirectByRef { int callee_slot; bool callee_f64; };
    std::unordered_map<int, DirectByRef> direct_byref; // OP_BYREF_LOAD ip → callee slot
    auto lower_direct_call = [&](const String &callee_name, int argc, int call_ip) -> bool {
        if (!inst || tier_level_ >= 3) return false;
        if (argc < 0 || argc > 8 || (int)vstack.size() < argc) return false;
        VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(inst);
        VisualGasic::SubDefinition *cfunc = nullptr;
        BytecodeChunk *cchunk = nullptr;
        if (!vi->jit_resolve_direct_callee(callee_name, argc, cfunc, cchunk)) return false;
        if (cchunk == chunk || !cchunk->fast_params || cchunk->publishes_locals) return false;
        if (cchunk->param_count != argc || cfunc->parameters.size() != argc ||
                cchunk->fast_param_coerce.size() != argc) {
            return false; // omitted Optional argument, ParamArray, no coercion codes
        }
        for (int a = 0; a < argc; a++) {
            if (cfunc->parameters[a].is_param_array) return false;
        }
        const bool is_function = cfunc->type == VisualGasic::SubDefinition::TYPE_FUNCTION;
        if (is_function) {
            if (cchunk->return_slot < 0 || cchunk->return_slot >= cchunk->local_count) return false;
            if (cchunk->fast_return_coerce < 0 && !cfunc->return_type.is_empty()) return false;
        }

        // The callee's native body. It is compiled here if nothing tried yet;
        // a body that is being compiled further up (mutual recursion) or was
        // refused comes back null.
        const int saved_ip = g_jit_lower_ip, saved_op = g_jit_lower_op;
        CompiledFunc *callee = get_or_compile(std::string(cfunc->name.utf8().get_data()), cchunk, inst, true);
        g_jit_lower_ip = saved_ip;
        g_jit_lower_op = saved_op;
        if (!callee || !callee->fn || !callee->direct_ok) return false;
        auto callee_slot_f64 = [&](int slot) -> bool {
            return slot >= 0 && slot < (int)callee->slot_is_f64.size() && callee->slot_is_f64[slot];
        };

        // Arguments: the conversions call_internal applies to an INT / FLOAT
        // argument for each fast_param_coerce code. The coerced value must
        // have the representation the callee compiled its slot with.
        enum { ARG_ASIS, ARG_TO_F64, ARG_ROUND, ARG_TRUTH };
        int arg_v[8];
        int arg_plan[8];
        for (int a = 0; a < argc; a++) {
            arg_v[a] = vstack[vstack.size() - argc + a];
            const IRType at = get_vreg_type(arg_v[a]);
            if ((at != IRType::I64 && at != IRType::F64) || vreg_str_pool.count(arg_v[a])) return false;
            const bool arg_f = at == IRType::F64;
            bool rep_f = arg_f;
            switch (cchunk->fast_param_coerce[a]) {
                case 1: arg_plan[a] = arg_f ? ARG_ROUND : ARG_ASIS; rep_f = false; break; // Integer, Long
                case 2: arg_plan[a] = arg_f ? ARG_ASIS : ARG_TO_F64; rep_f = true; break; // Single, Double
                case 4: arg_plan[a] = ARG_TRUTH; rep_f = false; break;                    // Boolean
                case 0: arg_plan[a] = ARG_ASIS; break;                                    // Byte, Currency, …
                default: return false;
            }
            if (rep_f != callee_slot_f64(a)) return false;
        }

        // Result: the dedicated Return slot when the callee returned 1, the
        // Function-name slot when it returned 0. A Boolean Function hands
        // back 0/1 (try_jit_bytecode's returns_boolean).
        const bool ret_bool = is_function && (cfunc->return_type.nocasecmp_to("boolean") == 0 ||
                cfunc->return_type.nocasecmp_to("bool") == 0);
        const int ret_a = callee->ret_slot;
        const int ret_b = is_function ? cchunk->return_slot : -1;
        if (ret_a >= callee->total_slots || ret_b >= callee->total_slots) return false;
        if (ret_bool && (callee_slot_f64(ret_a) || callee_slot_f64(ret_b))) return false;

        // ByRef write-backs. The compiler emits them straight after the call
        // ([OP_POP] then OP_BYREF_LOAD + OP_SET_LOCAL/OP_SET_GLOBAL pairs).
        // Each must name a ByRef parameter of this callee. Any other
        // OP_BYREF_LOAD before the next call (the indexed arr(i) form) would
        // read captures a direct call never records.
        std::vector<std::pair<int, DirectByRef>> byref_sites;
        {
            int scan = call_ip + 4;
            if (scan < size && code[scan] == OP_POP) {
                if (ip_to_label.count(scan)) return false;
                scan += 1;
            }
            while (scan + 5 < size && code[scan] == OP_BYREF_LOAD) {
                if (ip_to_label.count(scan)) return false;
                const int pname_idx = (code[scan + 2] << 8) | code[scan + 1];
                const int is_global = code[scan + 3];
                const int dest = (code[scan + 5] << 8) | code[scan + 4];
                int next = scan + 6;
                if (ip_to_label.count(next)) return false;
                if (is_global == 0) {
                    if (next + 1 >= size || code[next] != OP_SET_LOCAL || code[next + 1] != dest) return false;
                    next += 2;
                } else if (is_global == 1) {
                    if (next + 2 >= size || code[next] != OP_SET_GLOBAL ||
                            ((code[next + 2] << 8) | code[next + 1]) != dest) return false;
                    next += 3;
                } else {
                    return false;
                }
                if (pname_idx >= chunk->constants.size()) return false;
                const String pname = chunk->constants[pname_idx].stringify();
                int pslot = -1;
                for (int p = 0; p < argc; p++) {
                    if (cfunc->parameters[p].name.nocasecmp_to(pname) == 0) { pslot = p; break; }
                }
                if (pslot < 0 || !cfunc->parameters[pslot].is_by_ref) return false;
                if (pslot >= cchunk->local_names.size() ||
                        cchunk->local_names[pslot].nocasecmp_to(pname) != 0) return false;
                byref_sites.push_back({ scan, { pslot, callee_slot_f64(pslot) } });
                scan = next;
            }
            while (scan < size && code[scan] != OP_CALL) {
                if (code[scan] == OP_BYREF_LOAD) return false;
                scan += VisualGasicOptimizer::instruction_size(bc_code, scan);
            }
        }

        // Module variables the callee uses are, or become, virtual global
        // slots of this body, and travel as raw slot bits. That is what the
        // host path's round trip through variables[] amounts to when both
        // bodies keep the variable as the same kind; a direct call skips
        // the callee's entry check, so this body's check has to cover it.
        struct Adopt { int cslot; int vslot; std::string name; bool written; uint8_t kind; bool is_const; };
        std::vector<Adopt> adopts;
        for (size_t g = 0; g < callee->global_slots.size(); g++) {
            if (g >= callee->global_kinds.size()) return false;
            Adopt ad;
            ad.name = callee->global_slots[g].first;
            ad.cslot = callee->global_slots[g].second;
            ad.vslot = -1;
            ad.written = g < callee->global_written.size() && callee->global_written[g] != 0;
            ad.kind = callee->global_kinds[g] & CompiledFunc::GLOBAL_KIND_MASK;
            ad.is_const = (callee->global_kinds[g] & CompiledFunc::GLOBAL_CONST) != 0;
            if (ad.cslot < 0 || ad.cslot >= callee->total_slots) return false;
            for (const auto &gs : global_slots) {
                if (gs.first == ad.name) { ad.vslot = gs.second; break; }
            }
            if (ad.vslot >= 0) {
                if (!module_slots.count(ad.vslot) || kind_of(ad.vslot) != ad.kind ||
                        (const_slots.count(ad.vslot) != 0) != ad.is_const) {
                    return false;
                }
            } else {
                // The variable as it is now; it may have changed type since
                // the callee was compiled.
                uint8_t kind_now = KIND_I64;
                bool const_now = false;
                if (!probe_module_kind(String::utf8(ad.name.c_str()), kind_now, const_now)) return false;
                if (kind_now != ad.kind || const_now != ad.is_const) return false;
            }
            adopts.push_back(ad);
        }

        // ── Commit. Nothing above touched the IR or the slot tables. ──
        int arg_val[8];
        for (int a = 0; a < argc; a++) {
            int v = arg_v[a];
            if (arg_plan[a] == ARG_TO_F64) {
                v = convert_vreg(v, IRType::F64, call_ip);
            } else if (arg_plan[a] == ARG_ROUND) {
                IRInst rnd;
                rnd.op = IROp::LIBM1;
                rnd.type = IRType::I64;
                rnd.dest = next_vreg++;
                set_vreg_type(rnd.dest, IRType::I64);
                rnd.src1 = v;
                rnd.imm_i64 = 7;
                rnd.bc_offset = call_ip;
                ir.push_back(rnd);
                v = rnd.dest;
            } else if (arg_plan[a] == ARG_TRUTH) {
                const bool is_f = get_vreg_type(v) == IRType::F64;
                IRInst cz;
                cz.op = is_f ? IROp::CONST_F64 : IROp::CONST_I64;
                cz.type = is_f ? IRType::F64 : IRType::I64;
                cz.dest = next_vreg++;
                set_vreg_type(cz.dest, cz.type);
                cz.bc_offset = call_ip;
                ir.push_back(cz);
                IRInst ne;
                ne.op = is_f ? IROp::NE_F64 : IROp::NE_I64;
                ne.type = IRType::BOOL;
                ne.dest = next_vreg++;
                set_vreg_type(ne.dest, IRType::I64);
                ne.src1 = v;
                ne.src2 = cz.dest;
                ne.bc_offset = call_ip;
                ir.push_back(ne);
                v = ne.dest;
            }
            arg_val[a] = v;
        }
        // The host path hands the callee a zeroed frame: its own locals and
        // the Function-name slot start at 0. Parameters and module variables
        // are stored below; the Return slot is written before it is read.
        {
            std::vector<uint8_t> filled((size_t)callee->total_slots, 0);
            for (int a = 0; a < argc && a < callee->total_slots; a++) filled[a] = 1;
            for (const Adopt &ad : adopts) filled[ad.cslot] = 1;
            if (ret_a >= 0) filled[ret_a] = 1;
            int s = 0;
            while (s < callee->total_slots) {
                if (filled[s]) { s++; continue; }
                int e = s;
                while (e < callee->total_slots && !filled[e]) e++;
                IRInst z;
                z.op = IROp::CALLEE_ZERO;
                z.imm_i64 = s;
                z.call_pool[0] = e - s;
                z.bc_offset = call_ip;
                ir.push_back(z);
                s = e;
            }
        }
        for (int a = 0; a < argc; a++) {
            IRInst st;
            st.op = IROp::CALLEE_STORE;
            st.src1 = arg_val[a];
            st.imm_i64 = a;
            st.bc_offset = call_ip;
            ir.push_back(st);
        }
        for (Adopt &ad : adopts) {
            if (ad.vslot < 0) {
                ad.vslot = next_global_slot++;
                global_slots.push_back({ ad.name, ad.vslot });
                slot_kind[ad.vslot] = ad.kind;
                module_slots.insert(ad.vslot);
                if (ad.is_const) const_slots.insert(ad.vslot);
            }
            IRInst ci;
            ci.op = IROp::CALLEE_COPY_IN;
            ci.imm_i64 = ad.cslot;
            ci.call_pool[0] = ad.vslot;
            ci.bc_offset = call_ip;
            ir.push_back(ci);
        }
        IRInst dc;
        dc.op = IROp::DIRECT_CALL;
        // An Integer/Long result stays an integer. Forcing it through F64
        // makes the caller's Integer local a Double on the next pass.
        {
            const String rt = is_function ? cfunc->return_type.to_lower() : String();
            const bool ret_int = rt == "integer" || rt == "long" || rt == "longlong" ||
                    rt == "byte" || rt == "short";
            dc.type = ret_int ? IRType::I64 : IRType::F64;
        }
        dc.dest = next_vreg++;
        set_vreg_type(dc.dest, dc.type);
        dc.imm_i64 = (int64_t)reinterpret_cast<intptr_t>(callee);
        dc.call_pool[0] = ret_a;
        dc.call_pool[1] = ret_b;
        dc.call_kind[0] = ret_bool ? 1 : 0;
        dc.bc_offset = call_ip;
        ir.push_back(dc);
        for (const Adopt &ad : adopts) {
            if (!ad.written) continue;
            IRInst co;
            co.op = IROp::CALLEE_COPY_OUT;
            co.imm_i64 = ad.cslot;
            co.call_pool[0] = ad.vslot;
            co.bc_offset = call_ip;
            ir.push_back(co);
        }
        for (const auto &bs : byref_sites) direct_byref[bs.first] = bs.second;
        for (int a = 0; a < argc; a++) vstack.pop_back();
        vstack.push_back(dc.dest);
        const char *jit_log = std::getenv("VG_JIT_LOG");
        if (jit_log && jit_log[0] == '1') {
            UtilityFunctions::print("[VG_JIT T2] '", String(fn_name.c_str()), "' ip ", call_ip,
                    ": direct call '", cfunc->name, "' (", (int)adopts.size(), " module variables, ",
                    (int)byref_sites.size(), " ByRef write-backs)");
        }
        return true;
    };

    // Name of the last OP_CALL lowered: the Sub whose ByRef parameters the
    // OP_BYREF_LOADs after it read.
    String last_call_name;

    // GET_GLOBAL of a String or Dictionary, then a string constant, then
    // OP_EQUAL / OP_NOT_EQUAL or a one-key OP_GET_DICT_FAST. The pointer is
    // loaded at the use, so a host call's jit_sync_globals refresh is visible
    // on the next iteration. The dict helper deopts back to this GET_GLOBAL,
    // which is only safe when the operand stack was empty here.
    auto lower_vref_use = [&](int at_ip, int vslot) -> int {
        // Len(global). The pointer is read at the use. OP_LEN of a
        // non-collection is 0, so this does not deopt.
        if (at_ip + 3 < size && code[at_ip + 3] == OP_LEN) {
            const int ptr = load_slot(vslot, at_ip);
            IRInst len;
            len.op = IROp::VLEN;
            len.type = IRType::I64;
            len.dest = next_vreg++;
            set_vreg_type(len.dest, IRType::I64);
            len.src1 = ptr;
            len.bc_offset = at_ip;
            ir.push_back(len);
            vstack.push_back(len.dest);
            return at_ip + 4;
        }
        if (!vstack.empty()) return -1;
        if (at_ip + 3 >= size) return -1;
        // The compiler emits the constant index on the compare or the
        // dictionary read, so the constant is not a separate stack value.
        const uint8_t fused = code[at_ip + 3];
        if (fused == OP_EQ_STR_CONST || fused == OP_GET_DICT_CONST) {
            if (at_ip + 5 >= size) return -1;
            const int cidx = (int)code[at_ip + 4] | ((int)code[at_ip + 5] << 8);
            if (cidx < 0 || cidx >= chunk->constants.size()) return -1;
            if (fused == OP_EQ_STR_CONST && chunk->constants[cidx].get_type() != Variant::STRING) return -1;
            const int ptr = load_slot(vslot, at_ip);
            if (fused == OP_EQ_STR_CONST) {
                IRInst cmp;
                cmp.op = IROp::VSTR_EQ_CONST;
                cmp.type = IRType::I64;
                cmp.dest = next_vreg++;
                set_vreg_type(cmp.dest, IRType::I64);
                cmp.src1 = ptr;
                cmp.imm_i64 = cidx;
                cmp.bc_offset = at_ip;
                ir.push_back(cmp);
                vstack.push_back(cmp.dest);
                return at_ip + 6;
            }
            IRInst get;
            get.op = IROp::VDICT_GET_F64;
            get.type = IRType::F64;
            get.dest = next_vreg++;
            set_vreg_type(get.dest, IRType::F64);
            get.src1 = ptr;
            get.imm_i64 = cidx;
            get.bc_offset = at_ip;
            ir.push_back(get);
            vstack.push_back(get.dest);
            return at_ip + 6;
        }
        if (at_ip + 6 >= size) return -1;
        if (code[at_ip + 3] != OP_CONSTANT) return -1;
        const int cidx = (code[at_ip + 5] << 8) | code[at_ip + 4];
        if (cidx < 0 || cidx >= chunk->constants.size()) return -1;
        if (chunk->constants[cidx].get_type() != Variant::STRING) return -1;
        const uint8_t next = code[at_ip + 6];
        const int ptr = load_slot(vslot, at_ip);
        if (next == OP_EQUAL || next == OP_NOT_EQUAL) {
            IRInst cmp;
            cmp.op = IROp::VSTR_EQ_CONST;
            cmp.type = IRType::I64;
            cmp.dest = next_vreg++;
            set_vreg_type(cmp.dest, IRType::I64);
            cmp.src1 = ptr;
            cmp.imm_i64 = cidx;
            cmp.bc_offset = at_ip;
            ir.push_back(cmp);
            int result = cmp.dest;
            if (next == OP_NOT_EQUAL) {
                IRInst one;
                one.op = IROp::CONST_I64;
                one.type = IRType::I64;
                one.dest = next_vreg++;
                set_vreg_type(one.dest, IRType::I64);
                one.imm_i64 = 1;
                one.bc_offset = at_ip;
                ir.push_back(one);
                IRInst xr;
                xr.op = IROp::XOR_I64;
                xr.type = IRType::I64;
                xr.dest = next_vreg++;
                set_vreg_type(xr.dest, IRType::I64);
                xr.src1 = result;
                xr.src2 = one.dest;
                xr.bc_offset = at_ip;
                ir.push_back(xr);
                result = xr.dest;
            }
            vstack.push_back(result);
            return at_ip + 7;
        }
        if ((next == OP_GET_DICT_FAST || next == OP_GET_DICT_TRUSTED) &&
                at_ip + 7 < size && code[at_ip + 7] == 1) {
            IRInst get;
            get.op = IROp::VDICT_GET_F64;
            get.type = IRType::F64;
            get.dest = next_vreg++;
            set_vreg_type(get.dest, IRType::F64);
            get.src1 = ptr;
            get.imm_i64 = cidx;
            get.bc_offset = at_ip;
            ir.push_back(get);
            vstack.push_back(get.dest);
            return at_ip + 8;
        }
        return -1;
    };

    // Second pass: generate IR
    int ip = 0;
    while (ip < size) {
        // Emit label if this IP is a jump target
        auto label_it = ip_to_label.find(ip);
        if (label_it != ip_to_label.end()) {
            IRInst lbl;
            lbl.op = IROp::LABEL;
            lbl.label_id = label_it->second;
            lbl.bc_offset = ip;
            ir.push_back(lbl);
            auto hit = label_stack_height.find(ip);
            if (hit != label_stack_height.end()) {
                const int want = hit->second;
                if (prev_unconditional_jump) {
                    // Dead fall-through after JUMP into the short-circuit arm
                    // (AndAlso/OrElse pushes False/True here). Reseat to the
                    // height the conditional edge recorded.
                    reseat_vstack(want);
                } else if ((int)vstack.size() != want) {
                    return false;
                } else if (want > 0) {
                    // Expression join with a live stack (AndAlso/OrElse): each
                    // edge leaves a different value. Tier 2 has no phi merge
                    // yet — decline and keep the bytecode/interpreter result.
                    return false;
                }
            }
            prev_unconditional_jump = false;
        }
        
        uint8_t op = code[ip];
        g_jit_lower_ip = ip;
        g_jit_lower_op = op;
        
        switch (op) {
            case OP_CONSTANT: {
                int idx = (code[ip + 2] << 8) | code[ip + 1];
                // Check if the constant is an integer or float
                if (idx < chunk->constants.size()) {
                    Variant v = chunk->constants[idx];
                    if (v.get_type() == Variant::INT) {
                        IRInst inst;
                        inst.op = IROp::CONST_I64;
                        inst.type = IRType::I64;
                        inst.dest = next_vreg++;
                        set_vreg_type(inst.dest, IRType::I64);
                        inst.imm_i64 = (int64_t)v;
                        inst.bc_offset = ip;
                        ir.push_back(inst);
                        vstack.push_back(inst.dest);
                        vreg_const_i64[inst.dest] = inst.imm_i64;
                    } else if (v.get_type() == Variant::FLOAT) {
                        IRInst inst;
                        inst.op = IROp::CONST_F64;
                        inst.type = IRType::F64;
                        inst.dest = next_vreg++;
                        set_vreg_type(inst.dest, IRType::F64);
                        inst.imm_f64 = (double)v;
                        inst.bc_offset = ip;
                        ir.push_back(inst);
                        vstack.push_back(inst.dest);
                    } else if (v.get_type() == Variant::STRING) {
                        IRInst inst;
                        inst.op = IROp::CONST_I64;
                        inst.type = IRType::VOID;
                        inst.dest = next_vreg++;
                        set_vreg_type(inst.dest, IRType::VOID);
                        inst.imm_i64 = idx;
                        inst.bc_offset = ip;
                        ir.push_back(inst);
                        vstack.push_back(inst.dest);
                        vreg_str_pool[inst.dest] = idx;
                    } else {
                        return false; // Non-numeric constant — bail
                    }
                } else {
                    return false;
                }
                ip += 3;
                break;
            }
            
            case OP_NIL: {
                IRInst inst;
                inst.op = IROp::CONST_ZERO;
                inst.type = IRType::I64;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            case OP_TRUE: {
                IRInst inst;
                inst.op = IROp::CONST_BOOL;
                inst.type = IRType::BOOL;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.imm_i64 = 1;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            case OP_FALSE: {
                IRInst inst;
                inst.op = IROp::CONST_BOOL;
                inst.type = IRType::BOOL;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.imm_i64 = 0;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            case OP_GET_LOCAL: {
                int slot = code[ip + 1];
                vstack.push_back(load_slot(slot, ip));
                ip += 2;
                break;
            }
            
            case OP_SET_LOCAL: {
                int slot = code[ip + 1];
                if (vstack.empty()) return false;
                int val = vstack.back(); vstack.pop_back();
                if (!store_slot(slot, val, ip)) return false;
                ip += 2;
                break;
            }
            
            // ── Globals mapped to virtual local slots ──
            // Parameters and return values are globals in VisualGasic bytecode.
            // We assign each unique global a virtual local slot beyond local_count
            // so the JIT can treat them as regular locals.
            
            case OP_GET_GLOBAL: {
                int name_idx = (code[ip + 2] << 8) | code[ip + 1];
                int vslot = -1;
                if (!module_slot(name_idx, vslot)) return false;
                if (kind_of(vslot) == KIND_VREF) {
                    const int next_ip = lower_vref_use(ip, vslot);
                    if (next_ip < 0) return false;
                    ip = next_ip;
                    break;
                }
                int loaded = load_slot(vslot, ip);
                vstack.push_back(loaded);
                vreg_global_idx[loaded] = name_idx;
                ip += 3;
                break;
            }
            
            case OP_SET_GLOBAL: {
                int name_idx = (code[ip + 2] << 8) | code[ip + 1];
                if (vstack.empty()) return false;
                int val = vstack.back(); vstack.pop_back();
                int vslot = -1;
                if (!module_slot(name_idx, vslot)) return false;
                if (!store_slot(vslot, val, ip)) return false;
                ip += 3;
                break;
            }
            
            // ── Fused local-modify opcodes ──
            // These are the critical opcodes that bench.vg inner loops emit.
            // The Integer ones read the slot through to_int in the
            // interpreter and leave an Integer; on an F64 slot that is a
            // truncating load and a converting store.

            case OP_INC_LOCAL_I64: {
                int slot = code[ip + 1];
                int loaded = load_slot_as(slot, IRType::I64, ip);
                int result = next_vreg++;
                set_vreg_type(result, IRType::I64);
                {
                    IRInst inc;
                    inc.op = IROp::INC_I64;
                    inc.type = IRType::I64;
                    inc.dest = result;
                    inc.src1 = loaded;
                    inc.bc_offset = ip;
                    ir.push_back(inc);
                }
                if (!store_slot(slot, result, ip)) return false;
                ip += 2;
                break;
            }
            
            // OP_ADD_LOCAL_I64_STACK / OP_SUB_LOCAL_I64_STACK:
            //   [OP] [SLOT] — pop TOS as delta, locals[slot] ±= delta
            case OP_ADD_LOCAL_I64_STACK: case OP_SUB_LOCAL_I64_STACK: {
                int slot = code[ip + 1];
                if (vstack.empty()) return false;
                int delta = vstack.back(); vstack.pop_back();
                if (get_vreg_type(delta) == IRType::VOID) return false;
                // Convert F64 delta to I64 if needed (opcode is explicitly I64)
                delta = convert_vreg(delta, IRType::I64, ip);
                int loaded = load_slot_as(slot, IRType::I64, ip);
                int result = next_vreg++;
                set_vreg_type(result, IRType::I64);
                { IRInst ar; ar.type = IRType::I64; ar.dest = result;
                  ar.src1 = loaded; ar.src2 = delta; ar.bc_offset = ip;
                  ar.op = (op == OP_ADD_LOCAL_I64_STACK) ? IROp::ADD_I64 : IROp::SUB_I64;
                  ir.push_back(ar); }
                if (!store_slot(slot, result, ip)) return false;
                ip += 2;
                break;
            }
            
            // OP_ADD_LOCAL_I64_CONST / OP_SUB_LOCAL_I64_CONST:
            //   [OP] [SLOT] [CONST_IDX] — locals[slot] ±= constants[idx]
            case OP_ADD_LOCAL_I64_CONST: case OP_SUB_LOCAL_I64_CONST: {
                int slot = code[ip + 1];
                int cidx = (code[ip + 3] << 8) | code[ip + 2];
                if (cidx >= chunk->constants.size()) return false;
                Variant cv = chunk->constants[cidx];
                if (cv.get_type() != Variant::INT) return false;
                int64_t cval = (int64_t)cv;
                int loaded = load_slot_as(slot, IRType::I64, ip);
                int result = next_vreg++;
                set_vreg_type(result, IRType::I64);
                { IRInst ar; ar.type = IRType::I64; ar.dest = result;
                  ar.src1 = loaded; ar.imm_i64 = cval; ar.bc_offset = ip;
                  ar.op = (op == OP_ADD_LOCAL_I64_CONST) ? IROp::ADD_I64_CONST : IROp::SUB_I64_CONST;
                  ir.push_back(ar); }
                if (!store_slot(slot, result, ip)) return false;
                ip += 4;
                break;
            }
            
            // OP_ADD_LOCAL_F64_STACK / OP_SUB_LOCAL_F64_STACK:
            //   [OP] [SLOT] — pop TOS as delta, locals[slot] ±= delta (as Double)
            // OP_ADD_LOCAL_F64_CONST / OP_SUB_LOCAL_F64_CONST:
            //   [OP] [SLOT] [CONST_IDX] — locals[slot] ±= constants[idx]
            case OP_ADD_LOCAL_F64_STACK: case OP_SUB_LOCAL_F64_STACK:
            case OP_ADD_LOCAL_F64_CONST: case OP_SUB_LOCAL_F64_CONST: {
                const bool is_const = (op == OP_ADD_LOCAL_F64_CONST || op == OP_SUB_LOCAL_F64_CONST);
                const bool is_add = (op == OP_ADD_LOCAL_F64_STACK || op == OP_ADD_LOCAL_F64_CONST);
                int slot = code[ip + 1];
                int delta;
                if (is_const) {
                    int cidx = (code[ip + 3] << 8) | code[ip + 2];
                    if (cidx >= chunk->constants.size()) return false;
                    Variant cv = chunk->constants[cidx];
                    if (cv.get_type() != Variant::FLOAT && cv.get_type() != Variant::INT) return false;
                    delta = next_vreg++;
                    set_vreg_type(delta, IRType::F64);
                    IRInst c; c.op = IROp::CONST_F64; c.type = IRType::F64;
                    c.dest = delta; c.imm_f64 = (double)cv; c.bc_offset = ip;
                    ir.push_back(c);
                } else {
                    if (vstack.empty()) return false;
                    delta = vstack.back(); vstack.pop_back();
                    if (get_vreg_type(delta) == IRType::VOID) return false;
                    if (get_vreg_type(delta) != IRType::F64) {
                        int conv = next_vreg++;
                        set_vreg_type(conv, IRType::F64);
                        IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                        cv.dest = conv; cv.src1 = delta; cv.bc_offset = ip;
                        ir.push_back(cv);
                        delta = conv;
                    }
                }
                int loaded = load_slot_as(slot, IRType::F64, ip);
                int result = next_vreg++;
                set_vreg_type(result, IRType::F64);
                { IRInst ar; ar.type = IRType::F64; ar.dest = result;
                  ar.src1 = loaded; ar.src2 = delta; ar.bc_offset = ip;
                  ar.op = is_add ? IROp::ADD_F64 : IROp::SUB_F64;
                  ir.push_back(ar); }
                if (!store_slot(slot, result, ip)) return false;
                ip += is_const ? 4 : 2;
                break;
            }

            // OP_ACCUM_I64_MULADD_CONST:
            //   [OP] [S_SLOT(1)] [J_SLOT(1)] [K_LO] [K_HI] — locals[s] += locals[j] * K
            case OP_ACCUM_I64_MULADD_CONST: {
                int s_slot = code[ip + 1];
                int j_slot = code[ip + 2];
                int k_idx  = (code[ip + 4] << 8) | code[ip + 3];
                if (k_idx >= chunk->constants.size()) return false;
                Variant kv = chunk->constants[k_idx];
                if (kv.get_type() != Variant::INT) return false;
                int64_t k_val = (int64_t)kv;
                // Load s, j
                int s_loaded = load_slot_as(s_slot, IRType::I64, ip);
                int j_loaded = load_slot_as(j_slot, IRType::I64, ip);
                // product = j * K
                int product = next_vreg++;
                set_vreg_type(product, IRType::I64);
                { IRInst m; m.op = IROp::MUL_I64_CONST; m.type = IRType::I64;
                  m.dest = product; m.src1 = j_loaded; m.imm_i64 = k_val; m.bc_offset = ip;
                  ir.push_back(m); }
                // result = s + product
                int result = next_vreg++;
                set_vreg_type(result, IRType::I64);
                { IRInst a; a.op = IROp::ADD_I64; a.type = IRType::I64;
                  a.dest = result; a.src1 = s_loaded; a.src2 = product; a.bc_offset = ip;
                  ir.push_back(a); }
                // Store back
                if (!store_slot(s_slot, result, ip)) return false;
                ip += 5;
                break;
            }
            
            // OP_ARITH_SUM: closed-form nested loop sum
            //   [OP] [K_IDX] [C_IDX]
            //   Stack: pops current_sum (top), outer_to, inner_to
            //   Computes: result = current_sum + (k * sum_j + c * n_inner) * n_outer
            //     where sum_j = inner_to * (inner_to + 1) / 2
            //           n_inner = inner_to + 1, n_outer = outer_to + 1
            //   (Assumes inner_to >= 0 and outer_to >= 0; guarded with jumps.)
            case OP_ARITH_SUM: {
                int k_idx = (code[ip + 2] << 8) | code[ip + 1];
                int c_idx = (code[ip + 4] << 8) | code[ip + 3];
                if (k_idx >= chunk->constants.size() || c_idx >= chunk->constants.size()) return false;
                Variant kv = chunk->constants[k_idx];
                Variant cv = chunk->constants[c_idx];
                if (kv.get_type() != Variant::INT || cv.get_type() != Variant::INT) return false;
                int64_t k_val = (int64_t)kv;
                int64_t c_val = (int64_t)cv;
                
                if (vstack.size() < 3) return false;
                int v_current = vstack.back(); vstack.pop_back();
                int v_outer   = vstack.back(); vstack.pop_back();
                int v_inner   = vstack.back(); vstack.pop_back();
                // The interpreter takes all three through to_int.
                if (get_vreg_type(v_current) == IRType::VOID || get_vreg_type(v_outer) == IRType::VOID ||
                        get_vreg_type(v_inner) == IRType::VOID) return false;
                v_current = convert_vreg(v_current, IRType::I64, ip);
                v_outer = convert_vreg(v_outer, IRType::I64, ip);
                v_inner = convert_vreg(v_inner, IRType::I64, ip);
                
                // Allocate internal labels for conditional skip
                int lbl_skip = next_label++;
                int lbl_done = next_label++;
                
                // result vreg — starts as current_sum, may be updated
                int v_result = next_vreg++;
                set_vreg_type(v_result, IRType::I64);
                { IRInst mv; mv.op = IROp::MOV; mv.type = IRType::I64;
                  mv.dest = v_result; mv.src1 = v_current; mv.bc_offset = ip;
                  ir.push_back(mv); }
                
                // Check inner_to >= 0 — compare with CONST_ZERO
                int v_zero = next_vreg++;
                set_vreg_type(v_zero, IRType::I64);
                { IRInst z; z.op = IROp::CONST_ZERO; z.type = IRType::I64;
                  z.dest = v_zero; z.bc_offset = ip; ir.push_back(z); }
                int v_cmp1 = next_vreg++;
                set_vreg_type(v_cmp1, IRType::I64);
                { IRInst c; c.op = IROp::LT_I64; c.type = IRType::BOOL;
                  c.dest = v_cmp1; c.src1 = v_inner; c.src2 = v_zero; c.bc_offset = ip;
                  ir.push_back(c); }
                { IRInst j; j.op = IROp::JUMP_IF_TRUE; j.src1 = v_cmp1;
                  j.label_id = lbl_skip; j.bc_offset = ip; ir.push_back(j); }
                // Check outer_to >= 0
                int v_cmp2 = next_vreg++;
                set_vreg_type(v_cmp2, IRType::I64);                { IRInst c; c.op = IROp::LT_I64; c.type = IRType::BOOL;
                  c.dest = v_cmp2; c.src1 = v_outer; c.src2 = v_zero; c.bc_offset = ip;
                  ir.push_back(c); }
                { IRInst j; j.op = IROp::JUMP_IF_TRUE; j.src1 = v_cmp2;
                  j.label_id = lbl_skip; j.bc_offset = ip; ir.push_back(j); }
                
                // n_inner = inner_to + 1
                int v_n_inner = next_vreg++;
                set_vreg_type(v_n_inner, IRType::I64);
                { IRInst i; i.op = IROp::INC_I64; i.type = IRType::I64;
                  i.dest = v_n_inner; i.src1 = v_inner; i.bc_offset = ip;
                  ir.push_back(i); }
                // n_outer = outer_to + 1
                int v_n_outer = next_vreg++;
                set_vreg_type(v_n_outer, IRType::I64);
                { IRInst i; i.op = IROp::INC_I64; i.type = IRType::I64;
                  i.dest = v_n_outer; i.src1 = v_outer; i.bc_offset = ip;
                  ir.push_back(i); }
                
                // sum_j = inner_to * (inner_to + 1) / 2 = inner_to * n_inner / 2
                int v_prod_j = next_vreg++;
                set_vreg_type(v_prod_j, IRType::I64);
                { IRInst m; m.op = IROp::MUL_I64; m.type = IRType::I64;
                  m.dest = v_prod_j; m.src1 = v_inner; m.src2 = v_n_inner; m.bc_offset = ip;
                  ir.push_back(m); }
                int v_sum_j = next_vreg++;
                set_vreg_type(v_sum_j, IRType::I64);
                { IRInst s; s.op = IROp::SHR_I64_CONST; s.type = IRType::I64;
                  s.dest = v_sum_j; s.src1 = v_prod_j; s.imm_i64 = 1; s.bc_offset = ip;
                  ir.push_back(s); }
                
                // per_inner = k * sum_j + c * n_inner
                int v_k_sum = next_vreg++;
                set_vreg_type(v_k_sum, IRType::I64);
                { IRInst m; m.op = IROp::MUL_I64_CONST; m.type = IRType::I64;
                  m.dest = v_k_sum; m.src1 = v_sum_j; m.imm_i64 = k_val; m.bc_offset = ip;
                  ir.push_back(m); }
                int v_c_n = next_vreg++;
                set_vreg_type(v_c_n, IRType::I64);
                { IRInst m; m.op = IROp::MUL_I64_CONST; m.type = IRType::I64;
                  m.dest = v_c_n; m.src1 = v_n_inner; m.imm_i64 = c_val; m.bc_offset = ip;
                  ir.push_back(m); }
                int v_per_inner = next_vreg++;
                set_vreg_type(v_per_inner, IRType::I64);
                { IRInst a; a.op = IROp::ADD_I64; a.type = IRType::I64;
                  a.dest = v_per_inner; a.src1 = v_k_sum; a.src2 = v_c_n; a.bc_offset = ip;
                  ir.push_back(a); }
                
                // total_delta = per_inner * n_outer
                int v_delta = next_vreg++;
                set_vreg_type(v_delta, IRType::I64);                { IRInst m; m.op = IROp::MUL_I64; m.type = IRType::I64;
                  m.dest = v_delta; m.src1 = v_per_inner; m.src2 = v_n_outer; m.bc_offset = ip;
                  ir.push_back(m); }
                
                // result = current_sum + total_delta
                { IRInst a; a.op = IROp::ADD_I64; a.type = IRType::I64;
                  a.dest = v_result; a.src1 = v_current; a.src2 = v_delta; a.bc_offset = ip;
                  ir.push_back(a); }
                
                // Jump over skip label to done
                { IRInst j; j.op = IROp::JUMP; j.label_id = lbl_done; j.bc_offset = ip;
                  ir.push_back(j); }
                
                // skip: result stays as current_sum (already set by MOV above)
                { IRInst lbl; lbl.op = IROp::LABEL; lbl.label_id = lbl_skip; lbl.bc_offset = ip;
                  ir.push_back(lbl); }
                // done:
                { IRInst lbl; lbl.op = IROp::LABEL; lbl.label_id = lbl_done; lbl.bc_offset = ip;
                  ir.push_back(lbl); }
                
                vstack.push_back(v_result);
                ip += 5;
                break;
            }
            
            // Integer binary ops
            case OP_ADD_I64: case OP_SUB_I64: case OP_MUL_I64: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                auto force_i64 = [&](int v) -> int {
                    if (get_vreg_type(v) == IRType::VOID) return -1;
                    if (get_vreg_type(v) != IRType::F64) return v;
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::I64);
                    IRInst cv; cv.op = IROp::F64_TO_I64; cv.type = IRType::I64;
                    cv.dest = conv; cv.src1 = v; cv.bc_offset = ip;
                    ir.push_back(cv);
                    return conv;
                };
                lhs = force_i64(lhs);
                rhs = force_i64(rhs);
                if (lhs < 0 || rhs < 0) return false;
                IRInst inst;
                if (op == OP_ADD_I64) inst.op = IROp::ADD_I64;
                else if (op == OP_SUB_I64) inst.op = IROp::SUB_I64;
                else inst.op = IROp::MUL_I64;
                inst.type = IRType::I64;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.src1 = lhs;
                inst.src2 = rhs;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            // Integer ops with constant operand
            case OP_ADD_I64_CONST: case OP_SUB_I64_CONST: case OP_MUL_I64_CONST: {
                int const_idx = (code[ip + 2] << 8) | code[ip + 1];
                if (const_idx >= chunk->constants.size()) return false;
                Variant cv = chunk->constants[const_idx];
                if (cv.get_type() != Variant::INT) return false;
                int64_t cval = (int64_t)cv;
                
                // Match the VM's [operand, literal] stack contract.
                if (vstack.size() < 2) return false;
                vstack.pop_back();
                int loaded = vstack.back();
                vstack.pop_back();
                if (get_vreg_type(loaded) == IRType::VOID) return false;
                if (get_vreg_type(loaded) == IRType::F64) {
                    IRInst conv;
                    conv.op = IROp::F64_TO_I64;
                    conv.type = IRType::I64;
                    conv.dest = next_vreg++;
                    conv.src1 = loaded;
                    conv.bc_offset = ip;
                    set_vreg_type(conv.dest, IRType::I64);
                    ir.push_back(conv);
                    loaded = conv.dest;
                }
                IRInst arith;
                if (op == OP_ADD_I64_CONST) arith.op = IROp::ADD_I64_CONST;
                else if (op == OP_SUB_I64_CONST) arith.op = IROp::SUB_I64_CONST;
                else arith.op = IROp::MUL_I64_CONST;
                arith.type = IRType::I64;
                arith.dest = next_vreg++;
                set_vreg_type(arith.dest, IRType::I64);
                arith.src1 = loaded;
                arith.imm_i64 = cval;
                arith.bc_offset = ip;
                ir.push_back(arith);
                vstack.push_back(arith.dest);
                ip += 3;
                break;
            }
            
            // Float binary ops — insert I64→F64 conversions if needed
            case OP_ADD_F64: case OP_SUB_F64: case OP_MUL_F64: case OP_DIV_F64: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                // Convert I64 operands to F64 if needed
                if (get_vreg_type(lhs) != IRType::F64) {
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::F64);
                    IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                    cv.dest = conv; cv.src1 = lhs; cv.bc_offset = ip;
                    ir.push_back(cv);
                    lhs = conv;
                }
                if (get_vreg_type(rhs) != IRType::F64) {
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::F64);
                    IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                    cv.dest = conv; cv.src1 = rhs; cv.bc_offset = ip;
                    ir.push_back(cv);
                    rhs = conv;
                }
                IRInst inst;
                if (op == OP_ADD_F64) inst.op = IROp::ADD_F64;
                else if (op == OP_SUB_F64) inst.op = IROp::SUB_F64;
                else if (op == OP_MUL_F64) inst.op = IROp::MUL_F64;
                else inst.op = IROp::DIV_F64;
                inst.type = IRType::F64;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::F64);
                inst.src1 = lhs;
                inst.src2 = rhs;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            // Negate
            case OP_NEGATE: {
                if (vstack.empty()) return false;
                int src = vstack.back(); vstack.pop_back();
                if (get_vreg_type(src) == IRType::VOID) return false;
                IRInst ninst;
                if (get_vreg_type(src) == IRType::F64) {
                    ninst.op = IROp::LIBM1;
                    ninst.type = IRType::F64;
                    ninst.imm_i64 = 6;
                    ninst.dest = next_vreg++;
                    set_vreg_type(ninst.dest, IRType::F64);
                } else {
                    ninst.op = IROp::NEG_I64;
                    ninst.type = IRType::I64;
                    ninst.dest = next_vreg++;
                    set_vreg_type(ninst.dest, IRType::I64);
                }
                ninst.src1 = src;
                ninst.bc_offset = ip;
                ir.push_back(ninst);
                vstack.push_back(ninst.dest);
                ip += 1;
                break;
            }
            
            // Generic arithmetic — type-aware: use F64 ops when either operand is F64.
            // When one operand is I64 and the other F64, insert I64_TO_F64 conversion.
            case OP_ADD: case OP_SUBTRACT: case OP_MULTIPLY: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                IRType ltype = get_vreg_type(lhs);
                IRType rtype = get_vreg_type(rhs);
                bool use_f64 = (ltype == IRType::F64 || rtype == IRType::F64);
                
                if (use_f64) {
                    // Convert I64 operand to F64 if needed
                    if (ltype != IRType::F64) {
                        int conv = next_vreg++;
                        set_vreg_type(conv, IRType::F64);
                        IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                        cv.dest = conv; cv.src1 = lhs; cv.bc_offset = ip;
                        ir.push_back(cv);
                        lhs = conv;
                    }
                    if (rtype != IRType::F64) {
                        int conv = next_vreg++;
                        set_vreg_type(conv, IRType::F64);
                        IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                        cv.dest = conv; cv.src1 = rhs; cv.bc_offset = ip;
                        ir.push_back(cv);
                        rhs = conv;
                    }
                    IRInst inst;
                    if (op == OP_ADD) inst.op = IROp::ADD_F64;
                    else if (op == OP_SUBTRACT) inst.op = IROp::SUB_F64;
                    else inst.op = IROp::MUL_F64;
                    inst.type = IRType::F64;
                    inst.dest = next_vreg++;
                    set_vreg_type(inst.dest, IRType::F64);
                    inst.src1 = lhs;
                    inst.src2 = rhs;
                    inst.bc_offset = ip;
                    ir.push_back(inst);
                    vstack.push_back(inst.dest);
                } else {
                    IRInst inst;
                    if (op == OP_ADD) inst.op = IROp::ADD_I64;
                    else if (op == OP_SUBTRACT) inst.op = IROp::SUB_I64;
                    else inst.op = IROp::MUL_I64;
                    inst.type = IRType::I64;
                    inst.dest = next_vreg++;
                    set_vreg_type(inst.dest, IRType::I64);
                    inst.src1 = lhs;
                    inst.src2 = rhs;
                    inst.bc_offset = ip;
                    ir.push_back(inst);
                    vstack.push_back(inst.dest);
                }
                ip += 1;
                break;
            }
            
            // Generic comparisons — type-aware: use F64 comparison when either operand is F64
            case OP_EQUAL: case OP_NOT_EQUAL: case OP_GREATER: case OP_LESS:
            case OP_GREATER_EQUAL: case OP_LESS_EQUAL: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                IRType ltype = get_vreg_type(lhs);
                IRType rtype = get_vreg_type(rhs);
                bool use_f64 = (ltype == IRType::F64 || rtype == IRType::F64);
                
                if (use_f64) {
                    // Convert I64 operand to F64 if needed
                    if (ltype != IRType::F64) {
                        int conv = next_vreg++;
                        set_vreg_type(conv, IRType::F64);
                        IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                        cv.dest = conv; cv.src1 = lhs; cv.bc_offset = ip;
                        ir.push_back(cv);
                        lhs = conv;
                    }
                    if (rtype != IRType::F64) {
                        int conv = next_vreg++;
                        set_vreg_type(conv, IRType::F64);
                        IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                        cv.dest = conv; cv.src1 = rhs; cv.bc_offset = ip;
                        ir.push_back(cv);
                        rhs = conv;
                    }
                    IRInst inst;
                    if (op == OP_EQUAL) inst.op = IROp::EQ_F64;
                    else if (op == OP_NOT_EQUAL) inst.op = IROp::NE_F64;
                    else if (op == OP_GREATER) inst.op = IROp::GT_F64;
                    else if (op == OP_LESS) inst.op = IROp::LT_F64;
                    else if (op == OP_GREATER_EQUAL) inst.op = IROp::GE_F64;
                    else inst.op = IROp::LE_F64;
                    inst.type = IRType::BOOL;
                    inst.dest = next_vreg++;
                    set_vreg_type(inst.dest, IRType::I64); // comparison result is boolean/int
                    inst.src1 = lhs;
                    inst.src2 = rhs;
                    inst.bc_offset = ip;
                    ir.push_back(inst);
                    vstack.push_back(inst.dest);
                } else {
                    IRInst inst;
                    if (op == OP_EQUAL) inst.op = IROp::EQ_I64;
                    else if (op == OP_NOT_EQUAL) inst.op = IROp::NE_I64;
                    else if (op == OP_GREATER) inst.op = IROp::GT_I64;
                    else if (op == OP_LESS) inst.op = IROp::LT_I64;
                    else if (op == OP_GREATER_EQUAL) inst.op = IROp::GE_I64;
                    else inst.op = IROp::LE_I64;
                    inst.type = IRType::BOOL;
                    inst.dest = next_vreg++;
                    set_vreg_type(inst.dest, IRType::I64);
                    inst.src1 = lhs;
                    inst.src2 = rhs;
                    inst.bc_offset = ip;
                    ir.push_back(inst);
                    vstack.push_back(inst.dest);
                }
                ip += 1;
                break;
            }
            
            // Integer comparisons (typed)
            case OP_EQUAL_I64: case OP_NOT_EQUAL_I64: case OP_LESS_EQUAL_I64: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                // The interpreter compares to_int of each operand. An F64
                // operand (a counter kept in an F64 slot) sits in an XMM
                // register, which the integer compare cannot read.
                if (get_vreg_type(lhs) == IRType::VOID || get_vreg_type(rhs) == IRType::VOID) return false;
                lhs = convert_vreg(lhs, IRType::I64, ip);
                rhs = convert_vreg(rhs, IRType::I64, ip);
                IRInst inst;
                if (op == OP_EQUAL_I64) inst.op = IROp::EQ_I64;
                else if (op == OP_NOT_EQUAL_I64) inst.op = IROp::NE_I64;
                else inst.op = IROp::LE_I64;
                inst.type = IRType::BOOL;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.src1 = lhs;
                inst.src2 = rhs;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            // Jump
            case OP_JUMP: {
                int offset = read_u16(code, ip + 1);
                int target = ip + 3 + offset;
                auto it = ip_to_label.find(target);
                if (it == ip_to_label.end()) return false;
                if (!note_label_height(target, (int)vstack.size())) return false;
                IRInst inst;
                inst.op = IROp::JUMP;
                inst.label_id = it->second;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 3;
                prev_unconditional_jump = true;
                break;
            }
            
            case OP_JUMP_IF_FALSE: {
                int offset = read_u16(code, ip + 1);
                int target = ip + 3 + offset;
                auto it = ip_to_label.find(target);
                if (it == ip_to_label.end()) return false;
                if (vstack.empty()) return false;
                int cond = f64_cond_to_i64(vstack.back(), ip); vstack.pop_back();
                if (!note_label_height(target, (int)vstack.size())) return false;
                IRInst inst;
                inst.op = IROp::JUMP_IF_FALSE;
                inst.src1 = cond;
                inst.label_id = it->second;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 3;
                prev_unconditional_jump = false;
                break;
            }
            
            case OP_JUMP_IF_TRUE: {
                int offset = read_u16(code, ip + 1);
                int target = ip + 3 + offset;
                auto it = ip_to_label.find(target);
                if (it == ip_to_label.end()) return false;
                if (vstack.empty()) return false;
                int cond = f64_cond_to_i64(vstack.back(), ip); vstack.pop_back();
                if (!note_label_height(target, (int)vstack.size())) return false;
                IRInst inst;
                inst.op = IROp::JUMP_IF_TRUE;
                inst.src1 = cond;
                inst.label_id = it->second;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 3;
                prev_unconditional_jump = false;
                break;
            }
            
            case OP_LOOP: {
                int offset = read_u16(code, ip + 1);
                int target = ip + 3 - offset;
                auto it = ip_to_label.find(target);
                if (it == ip_to_label.end()) return false;
                if (!note_label_height(target, (int)vstack.size())) return false;
                IRInst inst;
                inst.op = IROp::JUMP;
                inst.label_id = it->second;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 3;
                prev_unconditional_jump = false;
                break;
            }
            
            case OP_POP: {
                if (!vstack.empty()) vstack.pop_back();
                IRInst inst;
                inst.op = IROp::NOP;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 1;
                break;
            }
            
            case OP_TO_F64: {
                if (vstack.empty()) return false;
                int src = vstack.back();
                if (get_vreg_type(src) != IRType::F64) {
                    vstack.pop_back();
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::F64);
                    IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                    cv.dest = conv; cv.src1 = src; cv.bc_offset = ip;
                    ir.push_back(cv);
                    vstack.push_back(conv);
                }
                ip += 1;
                break;
            }
            case OP_COPY_RECORD: {
                // Records never reach typed JIT values; nothing to copy.
                ip += 1;
                break;
            }
            case OP_DUP: {
                if (vstack.empty()) return false;
                int top = vstack.back();
                int dup = next_vreg++;
                set_vreg_type(dup, get_vreg_type(top)); // inherit type from source
                IRInst inst;
                inst.op = IROp::MOV;
                inst.type = IRType::I64;
                inst.dest = dup;
                inst.src1 = top;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(dup);
                ip += 1;
                break;
            }
            
            case OP_RETURN: {
                IRInst inst;
                inst.op = IROp::RET;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 1;
                break;
            }
            
            case OP_RETURN_VALUE: {
                if (vstack.empty()) return false;
                int val = vstack.back(); vstack.pop_back();
                IRInst inst;
                inst.op = IROp::RET_VALUE;
                inst.src1 = val;
                inst.type = get_vreg_type(val);
                // local_slot is patched to the dedicated return slot once the
                // slot count is final (see end of lowering).
                inst.local_slot = -1;
                inst.bc_offset = ip;
                ir.push_back(inst);
                ip += 1;
                break;
            }
            
            case OP_DEBUG_LINE: {
                // Skip debug lines in JIT
                ip += 3;
                break;
            }
            
            // ── Bitwise AND / OR / XOR ──
            // The interpreter uses bitwise ops when both operands are numeric
            // (float truncated to int64) and logical ops otherwise. JIT values
            // are only I64 or F64, and booleans are 0/1, where bitwise and
            // logical agree. A non-numeric vreg still bails.
            case OP_AND: case OP_OR: case OP_XOR: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                auto to_i64 = [&](int v) -> int {
                    IRType t = get_vreg_type(v);
                    if (t == IRType::I64) return v;
                    if (t != IRType::F64) return -1;
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::I64);
                    IRInst cv;
                    cv.op = IROp::F64_TO_I64;
                    cv.type = IRType::I64;
                    cv.dest = conv;
                    cv.src1 = v;
                    cv.bc_offset = ip;
                    ir.push_back(cv);
                    return conv;
                };
                lhs = to_i64(lhs);
                rhs = to_i64(rhs);
                if (lhs < 0 || rhs < 0) return false;
                IRInst inst;
                inst.type = IRType::I64;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.src1 = lhs;
                inst.src2 = rhs;
                inst.bc_offset = ip;
                inst.op = (op == OP_AND) ? IROp::AND_I64
                        : (op == OP_OR)  ? IROp::OR_I64
                                         : IROp::XOR_I64;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }

            // Logical Not: !to_bool(x). Numeric 0 is false; any other number is
            // true. The 0/1 result is written back as Boolean when the
            // destination variable already is one.
            case OP_NOT: {
                if (vstack.empty()) return false;
                int src = vstack.back(); vstack.pop_back();
                IRType ty = get_vreg_type(src);
                int zero = next_vreg++;
                IRInst cz;
                cz.dest = zero;
                cz.bc_offset = ip;
                IROp cmp;
                if (ty == IRType::F64) {
                    set_vreg_type(zero, IRType::F64);
                    cz.op = IROp::CONST_F64;
                    cz.type = IRType::F64;
                    cz.imm_f64 = 0.0;
                    cmp = IROp::EQ_F64;
                } else if (ty == IRType::I64) {
                    set_vreg_type(zero, IRType::I64);
                    cz.op = IROp::CONST_I64;
                    cz.type = IRType::I64;
                    cz.imm_i64 = 0;
                    cmp = IROp::EQ_I64;
                } else {
                    return false;
                }
                ir.push_back(cz);
                IRInst inst;
                inst.op = cmp;
                inst.type = IRType::BOOL;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.src1 = src;
                inst.src2 = zero;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            // ── Integer modulo / integer divide by a CONSTANT divisor ────
            // idiv clobbers RDX and can raise #DE (SIGFPE) on divide-by-zero
            // or the INT64_MIN / -1 overflow. To stay trap-free (a hard
            // requirement for eventually enabling the JIT by default) we only
            // compile these when the divisor is a compile-time constant that
            // is neither 0 nor -1. Variable or unsafe divisors bail to the
            // interpreter, which raises a clean VG "Division by zero" error.
            // C++ `%` / `/` on int64 truncate toward zero — identical to the
            // interpreter (to_int(a) % b, ival_a / ival_b) and to x86 idiv.
            case OP_MOD: case OP_INT_DIVIDE: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                if (get_vreg_type(lhs) != IRType::I64 || get_vreg_type(rhs) != IRType::I64) return false;
                auto cit = vreg_const_i64.find(rhs);
                if (cit == vreg_const_i64.end()) return false;
                int64_t divisor = cit->second;
                if (divisor == 0 || divisor == -1) return false;
                IRInst inst;
                inst.op = (op == OP_MOD) ? IROp::MOD_I64_CONST : IROp::IDIV_I64_CONST;
                inst.type = IRType::I64;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.src1 = lhs;
                inst.imm_i64 = divisor;
                inst.bc_offset = ip;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            // ── Shift left / arithmetic shift right by a constant count ──
            // Only constant shift counts in [0,63] with an integer operand are
            // compiled inline (SHL/SAR r64, imm8). Variable counts (which need the
            // count in CL) bail to the interpreter and remain a later increment.
            case OP_SHL: case OP_SHR: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                if (get_vreg_type(lhs) != IRType::I64 || get_vreg_type(rhs) != IRType::I64) return false;
                auto cit = vreg_const_i64.find(rhs);
                if (cit == vreg_const_i64.end()) return false;
                int64_t cnt = cit->second;
                if (cnt < 0 || cnt > 63) return false;
                IRInst inst;
                inst.type = IRType::I64;
                inst.dest = next_vreg++;
                set_vreg_type(inst.dest, IRType::I64);
                inst.src1 = lhs;
                inst.imm_i64 = cnt;
                inst.bc_offset = ip;
                inst.op = (op == OP_SHL) ? IROp::SHL_I64_CONST : IROp::SHR_I64_CONST;
                ir.push_back(inst);
                vstack.push_back(inst.dest);
                ip += 1;
                break;
            }
            
            case OP_DIVIDE: {
                if (vstack.size() < 2) return false;
                int rhs = vstack.back(); vstack.pop_back();
                int lhs = vstack.back(); vstack.pop_back();
                if (get_vreg_type(lhs) == IRType::VOID || get_vreg_type(rhs) == IRType::VOID) return false;
                auto force_f = [&](int v) -> int {
                    if (get_vreg_type(v) == IRType::F64) return v;
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::F64);
                    IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                    cv.dest = conv; cv.src1 = v; cv.bc_offset = ip;
                    ir.push_back(cv);
                    return conv;
                };
                lhs = force_f(lhs);
                rhs = force_f(rhs);
                IRInst dinst;
                dinst.op = IROp::DIV_F64;
                dinst.type = IRType::F64;
                dinst.dest = next_vreg++;
                set_vreg_type(dinst.dest, IRType::F64);
                dinst.src1 = lhs;
                dinst.src2 = rhs;
                dinst.bc_offset = ip;
                ir.push_back(dinst);
                vstack.push_back(dinst.dest);
                ip += 1;
                break;
            }

            case OP_SIN: case OP_COS: case OP_SQRT: case OP_TAN: case OP_ABS: case OP_SGN: {
                if (vstack.empty()) return false;
                int src = vstack.back(); vstack.pop_back();
                if (get_vreg_type(src) == IRType::VOID) return false;
                if (get_vreg_type(src) != IRType::F64 && op != OP_ABS && op != OP_SGN) {
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::F64);
                    IRInst cv; cv.op = IROp::I64_TO_F64; cv.type = IRType::F64;
                    cv.dest = conv; cv.src1 = src; cv.bc_offset = ip;
                    ir.push_back(cv);
                    src = conv;
                }
                if (op == OP_ABS && get_vreg_type(src) != IRType::F64) {
                    // Integer absolute value stays on the integer path via a host call
                    // only when the value is float. Integer abs is a compare/neg below.
                    IRInst ainst;
                    ainst.op = IROp::LIBM1;
                    ainst.imm_i64 = 4;
                    ainst.type = IRType::I64;
                    ainst.dest = next_vreg++;
                    set_vreg_type(ainst.dest, IRType::I64);
                    ainst.src1 = src;
                    ainst.bc_offset = ip;
                    ir.push_back(ainst);
                    vstack.push_back(ainst.dest);
                    ip += 1;
                    break;
                }
                IRInst minst;
                minst.op = IROp::LIBM1;
                minst.type = (op == OP_SGN) ? IRType::I64 : IRType::F64;
                minst.dest = next_vreg++;
                set_vreg_type(minst.dest, minst.type);
                minst.src1 = src;
                minst.bc_offset = ip;
                if (op == OP_SIN) minst.imm_i64 = 0;
                else if (op == OP_COS) minst.imm_i64 = 1;
                else if (op == OP_SQRT) minst.imm_i64 = 2;
                else if (op == OP_TAN) minst.imm_i64 = 3;
                else if (op == OP_ABS) minst.imm_i64 = 4;
                else minst.imm_i64 = 5;
                ir.push_back(minst);
                vstack.push_back(minst.dest);
                ip += 1;
                break;
            }

            case OP_CALL: {
                int name_idx = (code[ip + 2] << 8) | code[ip + 1];
                int argc = code[ip + 3];
                if (argc < 0 || argc > 8) return false;
                // Direct recursion shares the function-name return slot across
                // frames. Leave those bodies on the interpreter.
                String callee_name;
                last_call_name = String();
                if (name_idx >= 0 && name_idx < chunk->constants.size()) {
                    Variant cv = chunk->constants[name_idx];
                    String cn = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                    callee_name = cn;
                    last_call_name = cn;
                    CharString cs = cn.utf8();
                    const char *got = cs.get_data();
                    const char *want = fn_name.c_str();
                    if (jit_tier2_non_numeric_callee(got)) {
                        // CStr/Replace/… return String; host_call drops that to 0.
                        return false;
                    }
                    // CLng/CInt/CLngLng of a number is vb_to_integer: an Integer
                    // is unchanged, a Double rounds half to even. The compiler
                    // emits this call for every store of a possibly fractional
                    // value into an Integer/Long variable, and host_call looked
                    // the builtin up by name on each pass.
                    if (argc == 1 && !vstack.empty() && (jit_tier2_name_eq_ci(got, "clng") ||
                            jit_tier2_name_eq_ci(got, "cint") || jit_tier2_name_eq_ci(got, "clnglng"))) {
                        const int v = vstack.back();
                        const IRType vt = get_vreg_type(v);
                        const bool is_str = vreg_str_pool.find(v) != vreg_str_pool.end();
                        if (!is_str && vt == IRType::I64) {
                            ip += 4;
                            break;
                        }
                        if (!is_str && vt == IRType::F64) {
                            vstack.pop_back();
                            IRInst rnd;
                            rnd.op = IROp::LIBM1;
                            rnd.type = IRType::I64;
                            rnd.dest = next_vreg++;
                            set_vreg_type(rnd.dest, IRType::I64);
                            rnd.src1 = v;
                            rnd.imm_i64 = 7;
                            rnd.bc_offset = ip;
                            ir.push_back(rnd);
                            vstack.push_back(rnd.dest);
                            ip += 4;
                            break;
                        }
                    }
                    if (got && want && !fn_name.empty() && jit_tier2_name_eq_ci(got, want)) {
                        return false;
                    }
                    // User Functions returning Vector3/Array/String/Variant…
                    // would be truncated to an F64 by RUNTIME_CALL.
                    if (inst && static_cast<VisualGasicInstance *>(inst)->jit_callee_returns_non_numeric(cn, argc)) {
                        return false;
                    }
                }
                if ((int)vstack.size() < argc) return false;
                if (!callee_name.is_empty() && lower_direct_call(callee_name, argc, ip)) {
                    ip += 4;
                    break;
                }
                // The callee, or a module variable this call would share
                // with it, has no value yet: wait with this body too rather
                // than settle for a host call for good.
                if (nil_retry_) {
                    if (!no_nil_wait_) return false;
                    nil_retry_ = false;
                }
                IRInst cinst;
                cinst.op = IROp::RUNTIME_CALL;
                cinst.imm_i64 = name_idx;
                cinst.call_n = (uint8_t)argc;
                cinst.type = IRType::F64;
                cinst.dest = next_vreg++;
                set_vreg_type(cinst.dest, IRType::F64);
                cinst.bc_offset = ip;
                for (int a = argc - 1; a >= 0; a--) {
                    int v = vstack.back(); vstack.pop_back();
                    cinst.call_src[a] = v;
                    auto sit = vreg_str_pool.find(v);
                    if (sit != vreg_str_pool.end()) {
                        // String-literal args mean a string-oriented call; Tier2
                        // cannot keep the String result either.
                        return false;
                    } else if (get_vreg_type(v) == IRType::F64) {
                        cinst.call_kind[a] = 1;
                    } else if (get_vreg_type(v) == IRType::VOID) {
                        return false;
                    } else {
                        cinst.call_kind[a] = 0;
                    }
                }
                ir.push_back(cinst);
                {
                    // CLng/CInt return an integral value; keep it I64 so a
                    // typed Integer slot is not rewritten as a Double.
                    bool int_result = false;
                    if (name_idx >= 0 && name_idx < chunk->constants.size()) {
                        Variant cv = chunk->constants[name_idx];
                        String cn = ((cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify()).to_lower();
                        int_result = cn == "clng" || cn == "cint" || cn == "clnglng";
                    }
                    if (int_result) {
                        int conv = next_vreg++;
                        set_vreg_type(conv, IRType::I64);
                        IRInst cv; cv.op = IROp::F64_TO_I64; cv.type = IRType::I64;
                        cv.dest = conv; cv.src1 = cinst.dest; cv.bc_offset = ip;
                        ir.push_back(cv);
                        vstack.push_back(conv);
                    } else {
                        vstack.push_back(cinst.dest);
                    }
                }
                ip += 4;
                break;
            }

            case OP_GET_ARRAY: case OP_GET_ARRAY_FAST:
            case OP_GET_ARRAY_UNCHECKED: case OP_GET_ARRAY_FAST_UNCHECKED: {
                int argc = code[ip + 1];
                if (argc != 1 || vstack.size() < 2) return false;
                int idx = vstack.back(); vstack.pop_back();
                int base = vstack.back(); vstack.pop_back();
                auto git = vreg_global_idx.find(base);
                if (git == vreg_global_idx.end()) return false;
                if (get_vreg_type(idx) == IRType::F64) {
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::I64);
                    IRInst cv; cv.op = IROp::F64_TO_I64; cv.type = IRType::I64;
                    cv.dest = conv; cv.src1 = idx; cv.bc_offset = ip;
                    ir.push_back(cv);
                    idx = conv;
                }
                IRInst ainst;
                ainst.op = IROp::ARRAY_GET;
                ainst.type = IRType::I64;
                ainst.dest = next_vreg++;
                set_vreg_type(ainst.dest, IRType::I64);
                ainst.src1 = idx;
                ainst.imm_i64 = git->second;
                ainst.local_slot = -1;
                ainst.bc_offset = ip;
                ir.push_back(ainst);
                vstack.push_back(ainst.dest);
                ip += 2;
                break;
            }

            case OP_GET_ARRAY_I64_LOCAL: {
                int slot = code[ip + 1];
                if (vstack.empty()) return false;
                int idx = vstack.back(); vstack.pop_back();
                if (get_vreg_type(idx) == IRType::F64) {
                    int conv = next_vreg++;
                    set_vreg_type(conv, IRType::I64);
                    IRInst cv; cv.op = IROp::F64_TO_I64; cv.type = IRType::I64;
                    cv.dest = conv; cv.src1 = idx; cv.bc_offset = ip;
                    ir.push_back(cv);
                    idx = conv;
                }
                IRInst ainst;
                ainst.op = IROp::ARRAY_GET;
                ainst.type = IRType::I64;
                ainst.dest = next_vreg++;
                set_vreg_type(ainst.dest, IRType::I64);
                ainst.src1 = idx;
                ainst.imm_i64 = -1;
                ainst.local_slot = slot;
                ainst.bc_offset = ip;
                ir.push_back(ainst);
                vstack.push_back(ainst.dest);
                ip += 2;
                break;
            }

            case OP_PUSH_SCOPE: {
                int count = code[ip + 1];
                BlockScope sc;
                sc.base = next_global_slot;
                sc.count = count;
                next_global_slot += count;
                block_scopes.push_back(sc);
                for (int s = 0; s < count; s++) {
                    // Slot numbers depend on what was allocated before this
                    // scope; the scope's own ip and the offset do not.
                    const int key = (ip << 8) | s;
                    block_slot_key[sc.base + s] = key;
                    if (hints.f64_block.count(key)) slot_kind[sc.base + s] = KIND_F64;
                    int z = next_vreg++;
                    set_vreg_type(z, IRType::I64);
                    IRInst cz;
                    cz.op = IROp::CONST_I64;
                    cz.type = IRType::I64;
                    cz.dest = z;
                    cz.imm_i64 = 0;
                    cz.bc_offset = ip;
                    ir.push_back(cz);
                    if (!store_slot(sc.base + s, z, ip)) return false;
                }
                ip += 2;
                break;
            }
            case OP_POP_SCOPE: {
                if (block_scopes.empty()) return false;
                block_scopes.pop_back();
                ip += 1;
                break;
            }
            case OP_GET_BLOCK_LOCAL: {
                int frame = code[ip + 1];
                int offset = code[ip + 2];
                int slot = 0;
                if (!block_slot(frame, offset, slot)) return false;
                vstack.push_back(load_slot(slot, ip));
                ip += 3;
                break;
            }
            case OP_SET_BLOCK_LOCAL: {
                int frame = code[ip + 1];
                int offset = code[ip + 2];
                if (vstack.empty()) return false;
                int slot = 0;
                if (!block_slot(frame, offset, slot)) return false;
                int val = vstack.back(); vstack.pop_back();
                if (!store_slot(slot, val, ip)) return false;
                ip += 3;
                break;
            }

            // The value a ByRef parameter had when the last call returned. The
            // OP_SET_LOCAL / OP_SET_GLOBAL that follows stores it as any
            // other value: a local takes it as it is, a module variable
            // converts it to its own type.
            case OP_BYREF_LOAD: {
                int name_idx = (code[ip + 2] << 8) | code[ip + 1];
                int is_global = code[ip + 3];
                int dest = (code[ip + 5] << 8) | code[ip + 4];
                // 2 = an arr(i) destination; element stores are not lowered.
                if (is_global != 0 && is_global != 1) return false;
                if (name_idx >= chunk->constants.size()) return false;
                auto dbr = direct_byref.find(ip);
                if (dbr != direct_byref.end()) {
                    // After a direct call the value is still in the callee's
                    // slot area, in the callee's representation.
                    IRInst ld;
                    ld.op = IROp::CALLEE_LOAD;
                    ld.type = dbr->second.callee_f64 ? IRType::F64 : IRType::I64;
                    ld.dest = next_vreg++;
                    set_vreg_type(ld.dest, ld.type);
                    ld.imm_i64 = dbr->second.callee_slot;
                    ld.bc_offset = ip;
                    ir.push_back(ld);
                    vstack.push_back(ld.dest);
                    ip += 6;
                    break;
                }
                // After a host call it is a Variant in _last_byref_captures,
                // and host_byref says whether it is an Integer or a Double.
                // The IR needs one type here. F64 holds either; I64 would
                // drop the fraction of a Double, so it is used only where
                // that is what the interpreter ends up with as well: an
                // Integer module variable (OP_SET_GLOBAL truncates), or a
                // parameter declared As Integer / As Long, which cannot
                // hold anything else. An I64 local keeps its exact Integer
                // that way; any other capture makes the local an F64 slot.
                IRType ty = IRType::F64;
                if (is_global) {
                    int vslot = -1;
                    if (!module_slot(dest, vslot)) return false;
                    if (kind_of(vslot) == KIND_I64) ty = IRType::I64;
                } else if (kind_of(dest) == KIND_I64 && inst && !last_call_name.is_empty() &&
                        static_cast<VisualGasicInstance *>(inst)->jit_byref_param_is_integer(
                                last_call_name, chunk->constants[name_idx].stringify())) {
                    ty = IRType::I64;
                }
                IRInst binst;
                binst.op = IROp::BYREF_LOAD;
                binst.type = ty;
                binst.dest = next_vreg++;
                set_vreg_type(binst.dest, ty);
                binst.imm_i64 = name_idx;
                binst.call_kind[0] = (uint8_t)(is_global ? 1 : 0);
                binst.call_pool[0] = dest;
                binst.local_slot = is_global ? -1 : dest;
                binst.bc_offset = ip;
                ir.push_back(binst);
                vstack.push_back(binst.dest);
                ip += 6;
                break;
            }

            default: {
                const char *jit_log = std::getenv("VG_JIT_LOG");
                if (jit_log && jit_log[0] == '1') {
                    UtilityFunctions::print("[VG_JIT T2] bail opcode ", (int)op, " at ", ip);
                }
                return false;
            }
        }
    }
    
    // A local turned out to hold a Single/Double after some of its loads and
    // stores were lowered as Integer: this pass is void. `hints` has the
    // slot now; get_or_compile lowers the body again.
    if (hints.grew) return false;

    // Every load and store agrees with its slot's kind when all of them went
    // through load_slot / store_slot. A disagreement would be read back as
    // the wrong bit pattern (an Integer 17 as a Double is 8.4e-323), so a
    // body with one stays on the interpreter.
    for (const IRInst &q : ir) {
        if (q.local_slot < 0) continue;
        IRType t;
        if (q.op == IROp::STORE_LOCAL) t = get_vreg_type(q.src1);
        else if (q.op == IROp::LOAD_LOCAL) t = q.type;
        else continue;
        if (t != slot_type(q.local_slot)) {
            const char *jit_log = std::getenv("VG_JIT_LOG");
            if (jit_log && jit_log[0] == '1') {
                UtilityFunctions::print("[VG_JIT T2] '", String(fn_name.c_str()), "' ip ", q.bc_offset,
                        ": slot ", q.local_slot, " is used as both Integer and Double; not compiled");
            }
            return false;
        }
    }

    vreg_count = next_vreg;
    total_slots = next_global_slot; // local_count + virtual global count
    slot_is_f64.assign(total_slots > 0 ? total_slots : 0, 0);
    for (const auto &kv : slot_kind) {
        if (kv.first >= 0 && kv.first < (int)slot_is_f64.size() && kv.second == KIND_F64) {
            slot_is_f64[kv.first] = 1;
        }
    }
    // One kind per module variable, in global_slots order.
    global_kinds.assign(global_slots.size(), 0);
    for (size_t g = 0; g < global_slots.size(); g++) {
        const int vslot = global_slots[g].second;
        // A name registered by global_slot_for_const whose probe then
        // failed returned false above; anything else here is a slot with no
        // known kind.
        if (!module_slots.count(vslot)) return false;
        global_kinds[g] = (uint8_t)(kind_of(vslot) | (const_slots.count(vslot) ? CompiledFunc::GLOBAL_CONST : 0));
    }
    // `Return expr` hands its value back through a DEDICATED slot appended
    // after the locals and virtual globals.  It used to overwrite slot 0,
    // which under the slot-call convention is the first parameter — a ByRef
    // first param then wrote the return value back into the caller
    // (`For i … AddOne(i)` skipped every other i).  Every RET_VALUE in the
    // body must agree on I64 vs F64 so the host can decode the slot.
    {
        int ret_slot = -1;
        bool ret_f64 = false, ret_i64 = false;
        for (IRInst &inst : ir) {
            if (inst.op != IROp::RET_VALUE) continue;
            if (ret_slot < 0) {
                ret_slot = total_slots++;
                slot_is_f64.push_back(0);
            }
            inst.local_slot = ret_slot;
            if (inst.type == IRType::F64) ret_f64 = true; else ret_i64 = true;
        }
        if (ret_f64 && ret_i64) return false;
        if (ret_slot >= 0 && ret_f64) slot_is_f64[ret_slot] = 1;
    }
    return true;
}

// ═══════════════════════════════════════════════════════════════════
//  Linear Scan Register Allocation
// ═══════════════════════════════════════════════════════════════════

Reg RegAlloc::reg_for(int vreg) const {
    for (const auto& r : ranges) {
        if (r.vreg == vreg) return r.assigned;
    }
    return Reg::NONE;
}

int RegAlloc::spill_for(int vreg) const {
    for (const auto& r : ranges) {
        if (r.vreg == vreg) return r.spill_offset;
    }
    return -1;
}

bool Tier2::alloc_regs(const std::vector<IRInst>& ir, int vreg_count, RegAlloc& out) {
    if (vreg_count == 0) return true;
    
    // Compute live ranges
    std::vector<LiveRange> ranges(vreg_count);
    for (int i = 0; i < vreg_count; i++) {
        ranges[i].vreg = i;
        ranges[i].first_use = INT32_MAX;
        ranges[i].last_use = -1;
        ranges[i].type = IRType::I64;
    }
    
    for (int i = 0; i < (int)ir.size(); i++) {
        const IRInst& inst = ir[i];
        auto touch = [&](int vreg) {
            if (vreg < 0 || vreg >= vreg_count) return;
            if (i < ranges[vreg].first_use) ranges[vreg].first_use = i;
            if (i > ranges[vreg].last_use) ranges[vreg].last_use = i;
        };
        if (inst.dest >= 0) {
            touch(inst.dest);
            if (inst.type == IRType::F64) ranges[inst.dest].type = IRType::F64;
        }
        touch(inst.src1);
        touch(inst.src2);
        for (int c = 0; c < (int)inst.call_n && c < 8; c++) {
            if (inst.call_kind[c] != 2) {
                touch(inst.call_src[c]);
            }
        }
    }
    
    // Remove unused vregs
    std::vector<LiveRange> active_ranges;
    for (auto& r : ranges) {
        if (r.last_use >= 0) active_ranges.push_back(r);
    }
    
    // Sort by start position
    std::sort(active_ranges.begin(), active_ranges.end(),
              [](const LiveRange& a, const LiveRange& b) { return a.first_use < b.first_use; });
    
    // The emitter reserves rax/rcx/rdx and xmm0-xmm2 for temporary operands.
    std::vector<Reg> gp_pool = { Reg::RBX, Reg::R8, Reg::R9,
                                  Reg::R10, Reg::R11, Reg::R12, Reg::R13, Reg::R14, Reg::R15 };
#if VG_JIT_WIN64
    // XMM6 and XMM7 are callee-saved on Windows x64.
    std::vector<Reg> fp_pool = { Reg::XMM3,
                                  Reg::XMM4, Reg::XMM5 };
#else
    std::vector<Reg> fp_pool = { Reg::XMM3,
                                  Reg::XMM4, Reg::XMM5, Reg::XMM6, Reg::XMM7 };
#endif
    
    std::vector<bool> gp_used(gp_pool.size(), false);
    std::vector<bool> fp_used(fp_pool.size(), false);
    
    // Active intervals (currently live)
    std::vector<int> active_indices;  // indices into active_ranges
    
#if VG_JIT_WIN64
    // rbp-8 .. rbp-48 hold rbx, r12-r15, and rdi. Spills start underneath them.
    int next_spill = 56;
#else
    int next_spill = 48; // rbp-8 .. rbp-40 hold callee-saved registers.
#endif
    // Keep spills below the emitter's 960-byte host-call frame.
    for (const auto &inst : ir) {
        if (inst.op == IROp::LIBM1 || inst.op == IROp::RUNTIME_CALL ||
            inst.op == IROp::ARRAY_GET || inst.op == IROp::BYREF_LOAD ||
            inst.op == IROp::DIRECT_CALL || inst.op == IROp::VSTR_EQ_CONST ||
            inst.op == IROp::VDICT_GET_F64 || inst.op == IROp::VLEN) {
            next_spill = 968;
            break;
        }
    }
    
    for (int i = 0; i < (int)active_ranges.size(); i++) {
        LiveRange& cur = active_ranges[i];
        
        // Expire old intervals
        for (auto it = active_indices.begin(); it != active_indices.end(); ) {
            LiveRange& old = active_ranges[*it];
            if (old.last_use < cur.first_use) {
                // Free the register
                if (old.type == IRType::F64) {
                    for (int j = 0; j < (int)fp_pool.size(); j++) {
                        if (fp_pool[j] == old.assigned) { fp_used[j] = false; break; }
                    }
                } else {
                    for (int j = 0; j < (int)gp_pool.size(); j++) {
                        if (gp_pool[j] == old.assigned) { gp_used[j] = false; break; }
                    }
                }
                it = active_indices.erase(it);
            } else {
                ++it;
            }
        }
        
        // Try to allocate a register
        bool allocated = false;
        if (cur.type == IRType::F64) {
            for (int j = 0; j < (int)fp_pool.size(); j++) {
                if (!fp_used[j]) {
                    cur.assigned = fp_pool[j];
                    fp_used[j] = true;
                    allocated = true;
                    break;
                }
            }
        } else {
            for (int j = 0; j < (int)gp_pool.size(); j++) {
                if (!gp_used[j]) {
                    cur.assigned = gp_pool[j];
                    gp_used[j] = true;
                    allocated = true;
                    break;
                }
            }
        }
        
        if (!allocated) {
            // Spill: assign a stack slot
            cur.assigned = Reg::SPILL;
            cur.spill_offset = next_spill;
            next_spill += 8;
        }
        
        active_indices.push_back(i);
    }
    
    out.ranges = active_ranges;
    out.spill_bytes = next_spill;
    return true;
}

// ═══════════════════════════════════════════════════════════════════
//  Host calls from native code (math, PSet/LINE, user Subs, arrays)
// ═══════════════════════════════════════════════════════════════════

static thread_local JitFrame g_jit_frame;

JitFrame jit_swap_frame(JitFrame next) {
    JitFrame prev = g_jit_frame;
    g_jit_frame = next;
    return prev;
}

bool jit_func_active(const CompiledFunc *fn) {
    return fn && g_jit_frame.func == fn;
}

// Truncation toward zero: the interpreter's to_int, and what cvttsd2si gives
// native code (INT64_MIN for a NaN or a value out of range).
static inline int64_t jit_trunc_i64(double d) {
    return (d >= -9223372036854775808.0 && d < 9223372036854775808.0) ? (int64_t)d : INT64_MIN;
}

void jit_variable_to_slot(const Variant &v, int64_t &slot, uint8_t kind) {
    switch (vgfast::vtype(v)) {
        case Variant::FLOAT: {
            const double d = vgfast::vfloat(v);
            if (kind == CompiledFunc::GLOBAL_F64) memcpy(&slot, &d, 8);
            else if (kind == CompiledFunc::GLOBAL_BOOL) slot = (d != 0.0) ? 1 : 0;
            else slot = jit_trunc_i64(d);
            break;
        }
        case Variant::INT:
        case Variant::BOOL: {
            const int64_t i = (vgfast::vtype(v) == Variant::BOOL) ? (vgfast::vbool(v) ? 1 : 0) : vgfast::vint(v);
            if (kind == CompiledFunc::GLOBAL_F64) {
                const double d = (double)i;
                memcpy(&slot, &d, 8);
            } else if (kind == CompiledFunc::GLOBAL_BOOL) {
                slot = (i != 0) ? 1 : 0;
            } else {
                slot = i;
            }
            break;
        }
        default:
            break; // no longer a number: the slot keeps the last one
    }
}

void jit_slot_to_variable(Variant &v, int64_t bits, uint8_t kind) {
    const bool is_f = kind == CompiledFunc::GLOBAL_F64;
    double d = 0;
    if (is_f) memcpy(&d, &bits, 8);
    switch (vgfast::vtype(v)) {
        case Variant::INT:
            vgfast::set_int(v, is_f ? jit_trunc_i64(d) : bits);
            break;
        case Variant::FLOAT:
            vgfast::set_float(v, is_f ? d : (double)bits);
            break;
        case Variant::BOOL:
            // Stays Boolean: an Integer 0/1 here makes `flag = True` fail.
            vgfast::set_bool(v, is_f ? (d != 0.0) : (bits != 0));
            break;
        case Variant::NIL:
            if (is_f) vgfast::set_float(v, d);
            else if (kind == CompiledFunc::GLOBAL_BOOL) vgfast::set_bool(v, bits != 0);
            else vgfast::set_int(v, bits);
            break;
        default:
            break; // a String, an Object, …: not a number slot's to overwrite
    }
}

// Copy the active frame's virtual global slots out to variables[] before a
// host call (to_vars) and back in after it. A body with no global slots has
// nothing to sync. Otherwise each slot's module variable is reached through a
// cached value pointer (see VgVariables): the per-call String build and
// Dictionary probes per global were most of a host call's cost.
static void jit_sync_globals(bool to_vars) {
    VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(g_jit_frame.inst);
    CompiledFunc *fn = g_jit_frame.func;
    int64_t *locals = g_jit_frame.locals;
    if (!vi || !fn || !locals) {
        return;
    }
    const size_t n = fn->global_slots.size();
    if (n == 0) {
        return;
    }
    if (fn->global_slot_names.size() != n || fn->global_slot_strings.size() != n) {
        fn->global_slot_names.clear();
        fn->global_slot_strings.clear();
        for (const auto &gs : fn->global_slots) {
            String gname = String::utf8(gs.first.c_str());
            fn->global_slot_strings.push_back(gname);
            fn->global_slot_names.push_back(StringName(gname));
        }
    }
    VgVariables &vars = vi->get_variables();
    const uint64_t owner = vi->jit_instance_serial();
    if (fn->global_ptr_owner != owner || fn->global_ptr_generation != vars.generation ||
            fn->global_ptrs.size() != n) {
        fn->global_ptrs.assign(n, nullptr);
        fn->global_ptr_owner = owner;
        fn->global_ptr_generation = vars.generation;
    }
    const bool have_kinds = fn->global_kinds.size() == n;
    const bool have_written = fn->global_written.size() == n;
    for (size_t i = 0; i < n; i++) {
        const int slot = fn->global_slots[i].second;
        if (slot < 0) {
            continue;
        }
        const uint8_t kind = have_kinds ? fn->global_kinds[i] : (uint8_t)CompiledFunc::GLOBAL_I64;
        if (kind & CompiledFunc::GLOBAL_CONST) {
            continue; // a builtin constant: the callee cannot change it either
        }
        // A slot the body never stores to still equals its variable.
        if (to_vars && have_written && !fn->global_written[i]) {
            continue;
        }
        Variant *vp = fn->global_ptrs[i];
        if (!vp && vars.has(fn->global_slot_names[i])) {
            vp = &vars[fn->global_slot_names[i]];
            fn->global_ptrs[i] = vp;
        }
        if (!vp) {
            // Erased since the body was entered. A write would create it
            // (and hide an owner property of that name); a read has nothing
            // to read. A VREF slot must not keep the old pointer.
            if (!to_vars && (kind & CompiledFunc::GLOBAL_KIND_MASK) == CompiledFunc::GLOBAL_VREF) {
                locals[slot] = 0;
            }
            continue;
        }
        if ((kind & CompiledFunc::GLOBAL_KIND_MASK) == CompiledFunc::GLOBAL_VREF) {
            // The slot is the Variant*, not a number. A host callee may have
            // erased the variable (generation bump, pointer above is the new
            // one) or assigned it in place (same pointer, new value).
            if (!to_vars) {
                locals[slot] = (int64_t)vp;
            }
            continue;
        }
        if (to_vars) {
            jit_slot_to_variable(*vp, locals[slot], kind & CompiledFunc::GLOBAL_KIND_MASK);
        } else {
            jit_variable_to_slot(*vp, locals[slot], kind & CompiledFunc::GLOBAL_KIND_MASK);
        }
    }
}

static int64_t host_libm(int64_t which, int64_t bits, int64_t is_float, int64_t *flag_out) {
    if (flag_out) {
        *flag_out = 0;
    }
    if (which == 4 && !is_float) {
        int64_t v = bits;
        if (v < 0) {
            v = -v;
        }
        return v;
    }
    double d = 0;
    if (is_float) {
        memcpy(&d, &bits, 8);
    } else {
        d = (double)bits;
    }
    if (which == 5) {
        int64_t s = (d > 0.0) - (d < 0.0);
        return s;
    }
    if (which == 7) {
        // A Single/Double argument for an Integer parameter, or CLng/CInt of
        // a Double (vb_to_integer).
        return is_float ? VisualGasicInstance::vb_round_half_even(d) : bits;
    }
    double r = d;
    if (which == 0) r = ::sin(d);
    else if (which == 1) r = ::cos(d);
    else if (which == 2) r = ::sqrt(d);
    else if (which == 3) r = ::tan(d);
    else if (which == 4) r = ::fabs(d);
    else if (which == 6) r = -d;
    int64_t out = 0;
    memcpy(&out, &r, 8);
    if (flag_out) {
        *flag_out = 1;
    }
    return out;
}

// What a RUNTIME_CALL site resolved to (CompiledFunc::HostCallSite::memo).
struct HostCallMemo {
    String method;
    VisualGasicInstance::JitCallSiteMemo site;
};

static void host_call_memo_free(void *p) {
    delete static_cast<HostCallMemo *>(p);
}

static thread_local int g_jit_deopt_ip = -1;

void jit_note_deopt(int bc_offset) {
    g_jit_deopt_ip = bc_offset;
}

int jit_consume_deopt_ip() {
    const int ip = g_jit_deopt_ip;
    g_jit_deopt_ip = -1;
    return ip;
}

// OP_LEN. A String or StringName reports its character count. An Array,
// Dictionary, or packed array reports its size. Anything else is 0, which
// is what the interpreter pushes. A null box is the erased-variable case
// the entry check already refuses; 0 keeps the read from crashing.
static int64_t vg_jit_vlen(const Variant *box) {
    if (!box) {
        return 0;
    }
    switch (vgfast::vtype(*box)) {
        case Variant::STRING: {
            const String *s = VariantInternal::get_string(box);
            return s ? (int64_t)s->length() : 0;
        }
        case Variant::STRING_NAME:
            return (int64_t)String(*box).length();
        case Variant::ARRAY:
            return (int64_t)((Array)*box).size();
        case Variant::DICTIONARY:
            return (int64_t)((Dictionary)*box).size();
        case Variant::PACKED_BYTE_ARRAY:
            return (int64_t)((PackedByteArray)*box).size();
        case Variant::PACKED_INT32_ARRAY:
            return (int64_t)((PackedInt32Array)*box).size();
        case Variant::PACKED_INT64_ARRAY:
            return (int64_t)((PackedInt64Array)*box).size();
        case Variant::PACKED_FLOAT32_ARRAY:
            return (int64_t)((PackedFloat32Array)*box).size();
        case Variant::PACKED_FLOAT64_ARRAY:
            return (int64_t)((PackedFloat64Array)*box).size();
        case Variant::PACKED_STRING_ARRAY:
            return (int64_t)((PackedStringArray)*box).size();
        case Variant::PACKED_VECTOR2_ARRAY:
            return (int64_t)((PackedVector2Array)*box).size();
        case Variant::PACKED_VECTOR3_ARRAY:
            return (int64_t)((PackedVector3Array)*box).size();
        case Variant::PACKED_COLOR_ARRAY:
            return (int64_t)((PackedColorArray)*box).size();
        case Variant::PACKED_VECTOR4_ARRAY:
            return (int64_t)((PackedVector4Array)*box).size();
        default:
            return 0;
    }
}

// String equality against a constant. Two strings compare by length and then
// memcmp (VB6 binary, the VM's OP_EQUAL). Option Compare Text uses the same
// case-fold as the interpreter. Anything else is Variant::evaluate(OP_EQUAL).
static int vg_jit_vstr_eq(const Variant *box, const Variant *lit) {
    VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(g_jit_frame.inst);
    const bool text = vi && vi->jit_option_compare_text();
    if (box && lit && vgfast::vtype(*box) == Variant::STRING && vgfast::vtype(*lit) == Variant::STRING) {
        const String *a = VariantInternal::get_string(box);
        const String *b = VariantInternal::get_string(lit);
        if (!a || !b) {
            return 0;
        }
        if (text) {
            return a->nocasecmp_to(*b) == 0 ? 1 : 0;
        }
        if (a->length() != b->length()) {
            return 0;
        }
        if (a->length() == 0) {
            return 1;
        }
        return memcmp(a->ptr(), b->ptr(), (size_t)a->length() * sizeof(char32_t)) == 0 ? 1 : 0;
    }
    bool valid = false;
    Variant result;
    const Variant left = box ? *box : Variant();
    const Variant right = lit ? *lit : Variant();
    Variant::evaluate(Variant::OP_EQUAL, left, right, result, valid);
    return result.booleanize() ? 1 : 0;
}

// Numeric value of dictionary[key], or a deopt. Same keyed lookup as
// OP_GET_DICT_FAST. A missing key or a non-numeric value resumes the
// interpreter at the read, which is what reports the result.
static int vg_jit_vdict_get_f64(const Variant *box, const Variant *key, int resume_ip, double *out) {
    if (!box || !key || vgfast::vtype(*box) != Variant::DICTIONARY) {
        jit_note_deopt(resume_ip);
        return 1;
    }
    alignas(Variant) unsigned char raw[sizeof(Variant)];
    memset(raw, 0, sizeof(raw));
    GDExtensionBool valid = false;
    // int 0 and float 0.0 are one key. Same rule as vg_dictionary_key.
    const Variant *use_key = key;
    Variant norm_key;
    if (vgfast::vtype(*key) == Variant::FLOAT) {
        const double v = (double)*key;
        if (v >= -9007199254740992.0 && v <= 9007199254740992.0) {
            const int64_t as_int = (int64_t)v;
            if ((double)as_int == v) {
                norm_key = Variant(as_int);
                use_key = &norm_key;
            }
        }
    }
    internal::gdextension_interface_variant_get_keyed(
            const_cast<Variant *>(box)->_native_ptr(),
            const_cast<Variant *>(use_key)->_native_ptr(), raw, &valid);
    Variant *value = reinterpret_cast<Variant *>(raw);
    if (!valid) {
        if (!vgfast::is_pod_type(vgfast::vtype(*value))) {
            value->~Variant();
        }
        jit_note_deopt(resume_ip);
        return 1;
    }
    const Variant::Type t = vgfast::vtype(*value);
    int status = 1;
    if (t == Variant::FLOAT) {
        if (out) {
            *out = vgfast::vfloat(*value);
        }
        status = 0;
    } else if (t == Variant::INT) {
        if (out) {
            *out = (double)vgfast::vint(*value);
        }
        status = 0;
    }
    if (!vgfast::is_pod_type(t)) {
        value->~Variant();
    }
    if (status) {
        jit_note_deopt(resume_ip);
    }
    return status;
}

static int64_t host_call(int64_t site_ptr, int64_t argc, int64_t bits_ptr, int64_t kind_ptr, int64_t *flag_out) {
    int64_t ret = 0;
    if (flag_out) {
        *flag_out = 0;
    }
    VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(g_jit_frame.inst);
    CompiledFunc::HostCallSite *call_site = reinterpret_cast<CompiledFunc::HostCallSite *>(site_ptr);
    if (!vi || !call_site || !call_site->name || argc < 0 || argc > 8) {
        return ret;
    }
    JitFrame saved = g_jit_frame;
    jit_sync_globals(true);
    const int64_t *bits = reinterpret_cast<const int64_t *>(bits_ptr);
    const int64_t *kinds = reinterpret_cast<const int64_t *>(kind_ptr);
    // Exactly argc arguments are built, numbers without an engine call.
    vgfast::VariantBuf<8> argbuf((int)argc);
    Variant *argv = argbuf.ptr;
    for (int i = 0; i < (int)argc; i++) {
        int kind = kinds ? (int)kinds[i] : 0;
        if (kind == 2) {
            const char *s = reinterpret_cast<const char *>(bits[i]);
            argbuf.construct_move(i, Variant(String(s ? s : "")));
        } else if (kind == 1) {
            double d = 0;
            memcpy(&d, &bits[i], 8);
            vgfast::raw_init_float(argv + i, d);
        } else {
            vgfast::raw_init_int(argv + i, bits[i]);
        }
    }
    bool handled = false;
    Variant r;
    // Per-site memo. Both builtin cascades decide r_handled purely on
    // (name, argc), so once this site has fallen through them to a user Sub
    // every later call skips the ~450-entry strcmp walks. The memo lives in
    // the compiled function's own site record (native code passes its
    // address), so finding it costs nothing and it dies with that code. A
    // nested call through the same site may re-resolve the entry while an
    // outer call still holds it; call_internal reads the resolution only
    // before the callee runs.
    HostCallMemo *memo = static_cast<HostCallMemo *>(call_site->memo);
    if (!memo) {
        String method = String::utf8(call_site->name);
        Array args;
        args.resize((int)argc);
        for (int i = 0; i < (int)argc; i++) {
            args[i] = argv[i];
        }
        r = VisualGasicBuiltins::call_builtin_expr_evaluated(vi, method, args, handled);
        if (!handled) {
            VisualGasicBuiltins::call_builtin(vi, method, args, r, handled);
        }
        if (!handled) {
            VisualGasicInstance::JitCallSiteMemo site;
            r = vi->jit_invoke_user_call(method, argv, (int)argc, handled, site);
            if (handled && !call_site->memo) {
                call_site->memo = new HostCallMemo{ method, site };
                call_site->memo_free = &host_call_memo_free;
            }
        }
    } else {
        r = vi->jit_invoke_user_call(memo->method, argv, (int)argc, handled, memo->site);
    }
    g_jit_frame = saved;
    jit_sync_globals(false);
    if (!handled || r.get_type() == Variant::NIL) {
        return ret;
    }
    if (r.get_type() == Variant::FLOAT) {
        double d = (double)r;
        memcpy(&ret, &d, 8);
        if (flag_out) {
            *flag_out = 1;
        }
        return ret;
    }
    if (r.get_type() == Variant::INT || r.get_type() == Variant::BOOL) {
        ret = (int64_t)r;
    }
    return ret;
}

static int64_t host_array_get(int64_t name_ptr, int64_t index) {
    VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(g_jit_frame.inst);
    if (!vi || !name_ptr) {
        return 0;
    }
    String name(reinterpret_cast<const char *>(name_ptr));
    Dictionary &vars = vi->get_variables();
    if (!vars.has(name)) {
        return 0;
    }
    Variant base = vars[name];
    int idx = (int)index;
    if (idx < 0) {
        return 0;
    }
    if (base.get_type() == Variant::PACKED_INT64_ARRAY) {
        PackedInt64Array a = base;
        if (idx >= a.size()) return 0;
        return (int64_t)a[idx];
    }
    if (base.get_type() == Variant::PACKED_INT32_ARRAY) {
        PackedInt32Array a = base;
        if (idx >= a.size()) return 0;
        return (int64_t)a[idx];
    }
    if (base.get_type() == Variant::ARRAY) {
        Array a = base;
        if (idx >= a.size()) return 0;
        Variant el = a[idx];
        if (el.get_type() == Variant::FLOAT) {
            return (int64_t)(double)el;
        }
        return (int64_t)el;
    }
    return 0;
}

static int64_t host_byref(int64_t name_ptr, int64_t is_global, int64_t dest, int64_t *flag_out) {
    int64_t ret = 0;
    if (flag_out) {
        *flag_out = 0;
    }
    VisualGasicInstance *vi = static_cast<VisualGasicInstance *>(g_jit_frame.inst);
    if (!vi || !name_ptr) {
        return ret;
    }
    String pname(reinterpret_cast<const char *>(name_ptr));
    bool found = false;
    Variant result = vi->jit_byref_capture(pname, found);
    if (!found) {
        if (is_global && dest) {
            String dname(reinterpret_cast<const char *>(dest));
            if (vi->get_variables().has(dname)) {
                result = vi->get_variables()[dname];
            }
        } else if (!is_global && g_jit_frame.locals && dest >= 0) {
            CompiledFunc *fn = g_jit_frame.func;
            int64_t bits = g_jit_frame.locals[dest];
            if (fn && dest < (int64_t)fn->slot_is_f64.size() && fn->slot_is_f64[(size_t)dest]) {
                if (flag_out) {
                    *flag_out = 1;
                }
            }
            return bits;
        }
    }
    if (result.get_type() == Variant::FLOAT) {
        double d = (double)result;
        memcpy(&ret, &d, 8);
        if (flag_out) {
            *flag_out = 1;
        }
        return ret;
    }
    if (result.get_type() == Variant::INT || result.get_type() == Variant::BOOL) {
        ret = (int64_t)result;
    }
    return ret;
}

// ═══════════════════════════════════════════════════════════════════
//  Native Code Generation
// ═══════════════════════════════════════════════════════════════════

// Helper to emit a value into a target register (handles spills)
static void emit_to_reg(CodeBuf& cb, const RegAlloc& alloc, int vreg, Reg target) {
    Reg r = alloc.reg_for(vreg);
    if (r == Reg::NONE) return;
    if (r == Reg::SPILL) {
        cb.load_spill(target, alloc.spill_for(vreg));
    } else if (r != target) {
        cb.mov_rr(target, r);
    }
}

static Reg get_or_load(CodeBuf& cb, const RegAlloc& alloc, int vreg, Reg scratch) {
    Reg r = alloc.reg_for(vreg);
    if (r == Reg::SPILL) {
        cb.load_spill(scratch, alloc.spill_for(vreg));
        return scratch;
    }
    return r;
}

static void store_result(CodeBuf& cb, const RegAlloc& alloc, int vreg, Reg src) {
    Reg r = alloc.reg_for(vreg);
    if (r == Reg::NONE) return;
    if (r == Reg::SPILL) {
        cb.store_spill(alloc.spill_for(vreg), src);
    } else if (r != src) {
        cb.mov_rr(r, src);
    }
}

#if VG_JIT_WIN64
static Reg host_arg_reg(int n) {
    static const Reg r[4] = { Reg::RCX, Reg::RDX, Reg::R8, Reg::R9 };
    return r[n];
}
#else
static Reg host_arg_reg(int n) {
    static const Reg r[6] = { Reg::RDI, Reg::RSI, Reg::RDX, Reg::RCX, Reg::R8, Reg::R9 };
    return r[n];
}
#endif

static void emit_host_imm(CodeBuf &cb, int n, int64_t imm) {
    cb.mov_ri64(host_arg_reg(n), imm);
}

static void emit_host_reg(CodeBuf &cb, int n, Reg src) {
    Reg dst = host_arg_reg(n);
    if (src != dst) cb.mov_rr(dst, src);
}

CompiledFunc* Tier2::emit_native(const std::vector<IRInst>& ir, const RegAlloc& alloc,
                                  BytecodeChunk* chunk, const std::string& name) {
#if !VG_JIT_NATIVE
    (void)ir; (void)alloc; (void)chunk; (void)name;
    return nullptr;
#else
    CompiledFunc *out_func = new CompiledFunc();
    out_func->name = name;
    if (chunk) {
        for (int i = 0; i < chunk->local_names.size(); i++) {
            out_func->local_names.push_back(std::string(String(chunk->local_names[i]).utf8().get_data()));
        }
    }
    auto intern = [&](const String &s) -> const char * {
        out_func->str_pool.push_back(std::string(s.utf8().get_data()));
        return out_func->str_pool.back().c_str();
    };
    CodeBuf cb;
    cb.reset();
    
    // Create labels
    int max_label = 0;
    for (const auto& inst : ir) {
        if (inst.label_id >= max_label) max_label = inst.label_id + 1;
    }
    for (int i = 0; i < max_label; i++) cb.new_label();
    
    bool needs_host = false;
    int callee_slots = 0; // largest slot area a direct callee needs
    for (const auto &probe : ir) {
        if (probe.op == IROp::LIBM1 || probe.op == IROp::RUNTIME_CALL || probe.op == IROp::ARRAY_GET ||
            probe.op == IROp::BYREF_LOAD || probe.op == IROp::DIRECT_CALL ||
            probe.op == IROp::VSTR_EQ_CONST || probe.op == IROp::VDICT_GET_F64 ||
            probe.op == IROp::VLEN) {
            needs_host = true;
        }
        if (probe.op == IROp::DIRECT_CALL) {
            const CompiledFunc *callee = reinterpret_cast<const CompiledFunc *>((intptr_t)probe.imm_i64);
            int n = callee && callee->total_slots > 0 ? callee->total_slots : 1;
            if (n > callee_slots) callee_slots = n;
        }
    }
    int spill_bytes = alloc.spill_bytes;
    if (needs_host && spill_bytes < 960) {
        spill_bytes = 960;
    }
    // Direct callees run on a slot area under the spills: slot k of the
    // callee is [rbp - (callee_area_off - 8k)], so a pointer to slot 0 is the
    // `locals` argument. Offset spill_bytes itself is the allocator's next
    // free spill and stays unused.
    const int callee_area_off = spill_bytes + 8 * callee_slots;
    cb.prologue(callee_area_off);
#if VG_JIT_WIN64
    // Microsoft x64 passes the locals pointer in rcx. The rest of the
    // emitter addresses locals through rdi, matching the Linux body.
    cb.mov_rr(Reg::RDI, Reg::RCX);
#endif
    // rdi = locals pointer. rsi (Linux) / rdx (Windows) = local_count, unused.

    auto reg_live = [&](int ir_index, Reg r, int dest_vreg) {
        for (const auto &range : alloc.ranges) {
            if (range.vreg == dest_vreg) continue;
            if (range.assigned != r) continue;
            if (range.first_use <= ir_index && range.last_use >= ir_index) return true;
        }
        return false;
    };
    auto save_caller = [&](int ir_index, int dest_vreg) {
        const Reg gps[] = { Reg::RCX, Reg::RDX, Reg::R8, Reg::R9, Reg::R10, Reg::R11 };
        for (int i = 0; i < 6; i++) {
            if (reg_live(ir_index, gps[i], dest_vreg)) {
                cb.store_rbp_i64(520 + i * 8, gps[i]);
            }
        }
        for (int i = 0; i < 8; i++) {
            Reg xm = (Reg)((int)Reg::XMM0 + i);
            if (reg_live(ir_index, xm, dest_vreg)) {
                cb.store_rbp_f64(576 + i * 8, xm);
            }
        }
    };
    auto restore_caller = [&](int ir_index, int dest_vreg) {
        const Reg gps[] = { Reg::RCX, Reg::RDX, Reg::R8, Reg::R9, Reg::R10, Reg::R11 };
        for (int i = 0; i < 6; i++) {
            if (reg_live(ir_index, gps[i], dest_vreg)) {
                cb.load_rbp_i64(gps[i], 520 + i * 8);
            }
        }
        for (int i = 0; i < 8; i++) {
            Reg xm = (Reg)((int)Reg::XMM0 + i);
            if (reg_live(ir_index, xm, dest_vreg)) {
                cb.load_rbp_f64(xm, 576 + i * 8);
            }
        }
    };
    // Host return is in rax (bits) and rdx (is_float). XMM0 is scratch here:
    // caller-saved values are already on the stack and restored afterwards.
    auto finish_host_ret = [&](const IRInst &hin, int ir_index) {
        bool want_f = hin.type == IRType::F64;
        int isf_lab = cb.new_label();
        int done_lab = cb.new_label();
        cb.test_rr(Reg::RDX, Reg::RDX);
        cb.jne_label(isf_lab);
        if (want_f) {
            cb.emit(0xF2); cb.rex(true, false, false, false);
            cb.emit(0x0F); cb.emit(0x2A); cb.modrm(3, 0, 0);
            cb.emit(0x66); cb.rex(true, false, false, false);
            cb.emit(0x0F); cb.emit(0x7E); cb.modrm(3, 0, 0);
        }
        cb.jmp_label(done_lab);
        cb.bind_label(isf_lab);
        if (!want_f) {
            cb.emit(0x66); cb.rex(true, false, false, false);
            cb.emit(0x0F); cb.emit(0x6E); cb.modrm(3, 0, 0);
            cb.emit(0xF2); cb.rex(true, false, false, false);
            cb.emit(0x0F); cb.emit(0x2C); cb.modrm(3, 0, 0);
        }
        cb.bind_label(done_lab);
        cb.store_rbp_i64(496, Reg::RAX);
        cb.load_rbp_i64(Reg::RDI, 512);
        restore_caller(ir_index, hin.dest);
        cb.load_rbp_i64(Reg::RAX, 496);
        Reg dst = alloc.reg_for(hin.dest);
        if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
            uint8_t xi = (uint8_t)((uint8_t)dst - (uint8_t)Reg::XMM0);
            cb.emit(0x66); cb.rex(true, false, false, false);
            cb.emit(0x0F); cb.emit(0x6E); cb.modrm(3, xi, 0);
        } else {
            store_result(cb, alloc, hin.dest, Reg::RAX);
        }
    };
    
    for (int ii = 0; ii < (int)ir.size(); ii++) {
        const auto& inst = ir[ii];
        switch (inst.op) {
            case IROp::LABEL:
                cb.bind_label(inst.label_id);
                break;
                
            case IROp::NOP:
                break;
                
            case IROp::CONST_I64: {
                Reg dst = alloc.reg_for(inst.dest);
                if (dst == Reg::SPILL) {
                    cb.mov_ri64(Reg::RAX, inst.imm_i64);
                    cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                } else if (dst != Reg::NONE) {
                    cb.mov_ri64(dst, inst.imm_i64);
                }
                break;
            }
            
            case IROp::CONST_F64: {
                // Load f64 immediate: mov rax, imm64; movq xmm, rax
                Reg dst = alloc.reg_for(inst.dest);
                uint64_t bits;
                memcpy(&bits, &inst.imm_f64, 8);
                cb.mov_ri64(Reg::RAX, (int64_t)bits);
                if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
                    // movq xmm, rax: 66 48 0F 6E /r
                    uint8_t xr = (uint8_t)dst - (uint8_t)Reg::XMM0;
                    cb.emit(0x66);
                    cb.rex(true, false, false, false);
                    cb.emit(0x0F); cb.emit(0x6E);
                    cb.modrm(3, xr & 7, 0); // rax
                } else {
                    // Spill or GP: just store the bits
                    if (dst == Reg::SPILL) {
                        cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                    }
                }
                break;
            }
            
            case IROp::CONST_BOOL:
            case IROp::CONST_ZERO: {
                Reg dst = alloc.reg_for(inst.dest);
                if (dst == Reg::SPILL) {
                    cb.mov_ri32(Reg::RAX, (int32_t)inst.imm_i64);
                    cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                } else if (dst != Reg::NONE) {
                    cb.mov_ri32(dst, (int32_t)inst.imm_i64);
                }
                break;
            }
            
            case IROp::LOAD_LOCAL: {
                Reg dst = alloc.reg_for(inst.dest);
                if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
                    // F64 local → load into XMM register
                    cb.load_local_f64(dst, inst.local_slot);
                } else if (dst == Reg::SPILL) {
                    // Check if this is an F64 type that got spilled
                    if (inst.type == IRType::F64) {
                        cb.load_local_i64(Reg::RAX, inst.local_slot);
                        cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                    } else {
                        cb.load_local_i64(Reg::RAX, inst.local_slot);
                        cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                    }
                } else if (dst != Reg::NONE) {
                    cb.load_local_i64(dst, inst.local_slot);
                }
                break;
            }
            
            case IROp::STORE_LOCAL: {
                Reg src = alloc.reg_for(inst.src1);
                if (src >= Reg::XMM0 && src <= Reg::XMM7) {
                    // F64 value in XMM → store directly
                    cb.store_local_f64(inst.local_slot, src);
                } else {
                    Reg r = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                    cb.store_local_i64(inst.local_slot, r);
                }
                break;
            }
            
            case IROp::ADD_I64: case IROp::SUB_I64: case IROp::MUL_I64: {
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg lhs = get_or_load(cb, alloc, inst.src1, work);
                // Use RCX as scratch for RHS, but avoid clobbering lhs
                Reg rhs_scratch = (lhs == Reg::RCX) ? Reg::RDX : Reg::RCX;
                Reg rhs = get_or_load(cb, alloc, inst.src2, rhs_scratch);
                if (lhs != work) cb.mov_rr(work, lhs);
                if (inst.op == IROp::ADD_I64) cb.add_rr(work, rhs);
                else if (inst.op == IROp::SUB_I64) cb.sub_rr(work, rhs);
                else cb.imul_rr(work, rhs);
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::ADD_I64_CONST: case IROp::SUB_I64_CONST: case IROp::MUL_I64_CONST: {
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg src = get_or_load(cb, alloc, inst.src1, work);
                if (src != work) cb.mov_rr(work, src);
                // Load immediate into a scratch that won't collide with work
                Reg imm_reg = (work == Reg::RCX) ? Reg::RDX : Reg::RCX;
                cb.mov_ri64(imm_reg, inst.imm_i64);
                if (inst.op == IROp::ADD_I64_CONST) cb.add_rr(work, imm_reg);
                else if (inst.op == IROp::SUB_I64_CONST) cb.sub_rr(work, imm_reg);
                else cb.imul_rr(work, imm_reg);
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::NEG_I64: {
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg src = get_or_load(cb, alloc, inst.src1, work);
                if (src != work) cb.mov_rr(work, src);
                cb.neg_r(work);
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::INC_I64: {
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg src = get_or_load(cb, alloc, inst.src1, work);
                if (src != work) cb.mov_rr(work, src);
                cb.inc_r(work);
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::SHR_I64_CONST: {
                // Arithmetic shift right by imm_i64 (SAR reg, imm8)
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg src = get_or_load(cb, alloc, inst.src1, work);
                if (src != work) cb.mov_rr(work, src);
                // REX.W + C1 /7 ib  → SAR r64, imm8
                cb.rex(true, false, false, ((int)work >= 8));
                cb.emit(0xC1);
                cb.modrm(3, 7, (int)work & 7);
                cb.emit((uint8_t)(inst.imm_i64 & 0x3F));
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::SHL_I64_CONST: {
                // Logical shift left by imm_i64 (SHL reg, imm8)
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg src = get_or_load(cb, alloc, inst.src1, work);
                if (src != work) cb.mov_rr(work, src);
                // REX.W + C1 /4 ib  → SHL r64, imm8
                cb.rex(true, false, false, ((int)work >= 8));
                cb.emit(0xC1);
                cb.modrm(3, 4, (int)work & 7);
                cb.emit((uint8_t)(inst.imm_i64 & 0x3F));
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::AND_I64: case IROp::OR_I64: case IROp::XOR_I64: {
                Reg dst = alloc.reg_for(inst.dest);
                Reg work = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                Reg lhs = get_or_load(cb, alloc, inst.src1, work);
                // Use RCX as scratch for RHS, but avoid clobbering lhs
                Reg rhs_scratch = (lhs == Reg::RCX) ? Reg::RDX : Reg::RCX;
                Reg rhs = get_or_load(cb, alloc, inst.src2, rhs_scratch);
                if (lhs != work) cb.mov_rr(work, lhs);
                if (inst.op == IROp::AND_I64) cb.and_rr(work, rhs);
                else if (inst.op == IROp::OR_I64) cb.or_rr(work, rhs);
                else cb.xor_rr(work, rhs);
                store_result(cb, alloc, inst.dest, work);
                break;
            }
            
            case IROp::MOD_I64_CONST: case IROp::IDIV_I64_CONST: {
                // Signed divide by a known-safe constant (never 0 or -1, so no
                // #DE trap). idiv clobbers RAX (quotient) and RDX (remainder).
                // RAX is the reserved scratch; RCX/RDX are allocatable, so we
                // save and restore them around the divide. Spills are rbp-
                // relative and locals rdi-relative, so the balanced push/pop
                // of rsp does not disturb them, and no call occurs in between.
                cb.push_r(Reg::RDX);
                cb.push_r(Reg::RCX);
                // lhs -> RAX. get_or_load reads the current register/spill; the
                // pushes above did not change any register contents, so if lhs
                // lives in RCX/RDX it is still captured into RAX before we
                // overwrite those registers below.
                Reg lhs = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                if (lhs != Reg::RAX) cb.mov_rr(Reg::RAX, lhs);
                cb.mov_ri64(Reg::RCX, inst.imm_i64);   // divisor
                cb.cqo();                              // sign-extend RAX -> RDX:RAX
                cb.idiv_r(Reg::RCX);                   // RAX=quot, RDX=rem
                if (inst.op == IROp::MOD_I64_CONST) cb.mov_rr(Reg::RAX, Reg::RDX);
                cb.pop_r(Reg::RCX);
                cb.pop_r(Reg::RDX);
                store_result(cb, alloc, inst.dest, Reg::RAX);
                break;
            }
            
            case IROp::ADD_F64: case IROp::SUB_F64: case IROp::MUL_F64: case IROp::DIV_F64: {
                // Use allocated XMM registers directly to avoid clobber.
                // Strategy: get lhs into xmm_a, rhs into xmm_b, then
                // op xmm_a, xmm_b (destructive: xmm_a = xmm_a op xmm_b).
                // Finally move result to dest.
                
                Reg lhs = alloc.reg_for(inst.src1);
                Reg rhs = alloc.reg_for(inst.src2);
                Reg dst = alloc.reg_for(inst.dest);
                
                // Helper lambda: load a vreg into an XMM register.
                // If already in an XMM, return it. Otherwise load via GP→movq.
                auto load_xmm = [&](int vreg, Reg allocated, Reg gp_scratch, Reg xmm_scratch) -> Reg {
                    if (allocated >= Reg::XMM0 && allocated <= Reg::XMM7) return allocated;
                    // Spilled or in GP — load into xmm_scratch via movq
                    Reg gp = get_or_load(cb, alloc, vreg, gp_scratch);
                    if (gp != gp_scratch) cb.mov_rr(gp_scratch, gp);
                    // movq xmm_scratch, gp_scratch
                    uint8_t xlo = lo3(xmm_scratch);
                    bool xext = needs_ext(xmm_scratch);
                    bool gpext = ((int)gp_scratch >= 8);
                    cb.emit(0x66); cb.rex(true, xext, false, gpext);
                    cb.emit(0x0F); cb.emit(0x6E);
                    cb.modrm(3, xlo, (int)gp_scratch & 7);
                    return xmm_scratch;
                };
                
                // Pick scratch XMM registers that don't conflict with allocated regs
                Reg xmm_a = load_xmm(inst.src1, lhs, Reg::RAX, Reg::XMM0);
                // For rhs scratch, pick XMM1 unless xmm_a already is XMM1
                Reg rhs_xmm_scratch = (xmm_a == Reg::XMM1) ? Reg::XMM2 : Reg::XMM1;
                Reg xmm_b = load_xmm(inst.src2, rhs, Reg::RCX, rhs_xmm_scratch);
                
                // A spilled destination must not overwrite a still-live source.
                Reg work = Reg::XMM2;
                if (dst >= Reg::XMM0 && dst <= Reg::XMM7 && dst != xmm_a && dst != xmm_b) {
                    work = dst;
                }
                if (work != xmm_a) cb.movsd_rr(work, xmm_a);
                
                if (inst.op == IROp::ADD_F64) cb.addsd(work, xmm_b);
                else if (inst.op == IROp::SUB_F64) cb.subsd(work, xmm_b);
                else if (inst.op == IROp::MUL_F64) cb.mulsd(work, xmm_b);
                else cb.divsd(work, xmm_b);
                
                // Store result
                if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
                    if (dst != work) cb.movsd_rr(dst, work);
                } else if (dst == Reg::SPILL) {
                    // movq rax, work_xmm then store
                    uint8_t wlo = lo3(work);
                    bool wext = needs_ext(work);
                    cb.emit(0x66); cb.rex(true, false, false, wext);
                    cb.emit(0x0F); cb.emit(0x7E);
                    cb.modrm(3, wlo, 0); // movq rax, work
                    cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                }
                break;
            }
            
            // ── I64 → F64 conversion (cvtsi2sd) ──
            case IROp::I64_TO_F64: {
                // Load integer into a GP register
                Reg src = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                if (src != Reg::RAX) cb.mov_rr(Reg::RAX, src);
                
                // Determine target XMM register
                Reg dst = alloc.reg_for(inst.dest);
                Reg xmm_target = Reg::XMM0;
                if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
                    xmm_target = dst;
                }
                
                // cvtsi2sd xmm_target, rax — F2 REX.W 0F 2A /r
                uint8_t xmm_lo = lo3(xmm_target);
                bool xmm_ext = needs_ext(xmm_target);
                cb.emit(0xF2);
                cb.rex(true, xmm_ext, false, false);
                cb.emit(0x0F); cb.emit(0x2A);
                cb.modrm(3, xmm_lo, 0); // modrm(3, xmm_reg, rax=0)
                
                if (dst == Reg::SPILL) {
                    // movq rax, xmm_target → store spill
                    cb.emit(0x66);
                    cb.rex(true, false, false, xmm_ext);
                    cb.emit(0x0F); cb.emit(0x7E);
                    cb.modrm(3, xmm_lo, 0); // movq rax, xmm_target
                    cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                }
                break;
            }
            
            case IROp::F64_TO_I64: {
                // Get F64 source into an XMM register (prefer the one it's already in)
                Reg src = alloc.reg_for(inst.src1);
                Reg xmm_src = Reg::XMM0;
                if (src >= Reg::XMM0 && src <= Reg::XMM7) {
                    xmm_src = src; // use directly, no move needed
                } else {
                    Reg gp = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                    if (gp != Reg::RAX) cb.mov_rr(Reg::RAX, gp);
                    // movq xmm0, rax
                    cb.emit(0x66); cb.rex(true, false, false, false);
                    cb.emit(0x0F); cb.emit(0x6E); cb.modrm(3, 0, 0);
                }
                // cvttsd2si rax, xmm_src — F2 REX.W 0F 2C /r
                uint8_t xmm_lo = lo3(xmm_src);
                bool xmm_ext = needs_ext(xmm_src);
                cb.emit(0xF2); cb.rex(true, false, false, xmm_ext);
                cb.emit(0x0F); cb.emit(0x2C);
                cb.modrm(3, 0, xmm_lo); // cvttsd2si rax, xmm_src
                // Result is now in rax — store to dest
                Reg dst = alloc.reg_for(inst.dest);
                if (dst != Reg::RAX && dst != Reg::SPILL) {
                    cb.mov_rr(dst, Reg::RAX);
                }
                if (dst == Reg::SPILL) {
                    cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                }
                break;
            }
            
            // ── Float comparisons (ucomisd + unsigned setCC) ──
            case IROp::EQ_F64: case IROp::NE_F64: case IROp::LE_F64:
            case IROp::LT_F64: case IROp::GE_F64: case IROp::GT_F64: {
                // Use allocated XMM registers directly to avoid clobber.
                Reg lhs_r = alloc.reg_for(inst.src1);
                Reg rhs_r = alloc.reg_for(inst.src2);
                
                // Helper: get vreg into an XMM register
                auto load_xmm_cmp = [&](int vreg, Reg allocated, Reg gp_scratch, Reg xmm_scratch) -> Reg {
                    if (allocated >= Reg::XMM0 && allocated <= Reg::XMM7) return allocated;
                    Reg gp = get_or_load(cb, alloc, vreg, gp_scratch);
                    if (gp != gp_scratch) cb.mov_rr(gp_scratch, gp);
                    uint8_t xlo = lo3(xmm_scratch);
                    bool xext = needs_ext(xmm_scratch);
                    bool gpext = ((int)gp_scratch >= 8);
                    cb.emit(0x66); cb.rex(true, xext, false, gpext);
                    cb.emit(0x0F); cb.emit(0x6E);
                    cb.modrm(3, xlo, (int)gp_scratch & 7);
                    return xmm_scratch;
                };
                
                Reg xmm_l = load_xmm_cmp(inst.src1, lhs_r, Reg::RAX, Reg::XMM0);
                Reg rhs_xmm_scratch = (xmm_l == Reg::XMM1) ? Reg::XMM2 : Reg::XMM1;
                Reg xmm_r = load_xmm_cmp(inst.src2, rhs_r, Reg::RCX, rhs_xmm_scratch);
                
                cb.ucomisd(xmm_l, xmm_r);
                
                Reg dst = alloc.reg_for(inst.dest);
                Reg target = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                
                // ucomisd sets CF, ZF for unsigned comparison:
                //   a > b  → CF=0, ZF=0  → seta
                //   a >= b → CF=0        → setae
                //   a < b  → CF=1        → setb
                //   a <= b → CF=1|ZF=1   → setbe
                //   a == b → ZF=1, PF=0  → sete (+ check PF for unordered, skip for now)
                //   a != b → ZF=0        → setne
                switch (inst.op) {
                    case IROp::EQ_F64: cb.sete(target); break;
                    case IROp::NE_F64: cb.setne(target); break;
                    case IROp::LE_F64: cb.setbe(target); break;
                    case IROp::LT_F64: cb.setb(target); break;
                    case IROp::GE_F64: cb.setae(target); break;
                    case IROp::GT_F64: cb.seta(target); break;
                    default: break;
                }
                
                if (dst == Reg::SPILL) {
                    cb.store_spill(alloc.spill_for(inst.dest), target);
                }
                break;
            }
            
            case IROp::EQ_I64: case IROp::NE_I64: case IROp::LE_I64:
            case IROp::LT_I64: case IROp::GE_I64: case IROp::GT_I64: {
                Reg lhs = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                // Avoid RCX scratch colliding with lhs
                Reg rhs_scratch = (lhs == Reg::RCX) ? Reg::RDX : Reg::RCX;
                Reg rhs = get_or_load(cb, alloc, inst.src2, rhs_scratch);
                cb.cmp_rr(lhs, rhs);
                
                Reg dst = alloc.reg_for(inst.dest);
                Reg target = (dst != Reg::SPILL && dst != Reg::NONE) ? dst : Reg::RAX;
                
                // setCC + movzx already zero-extends to 64 bits — no pre-clear needed
                switch (inst.op) {
                    case IROp::EQ_I64: cb.sete(target); break;
                    case IROp::NE_I64: cb.setne(target); break;
                    case IROp::LE_I64: cb.setle(target); break;
                    case IROp::LT_I64: cb.setl(target); break;
                    case IROp::GE_I64: cb.setge(target); break;
                    case IROp::GT_I64: cb.setg(target); break;
                    default: break;
                }
                
                if (dst == Reg::SPILL) {
                    cb.store_spill(alloc.spill_for(inst.dest), target);
                }
                break;
            }
            
            case IROp::JUMP:
                cb.jmp_label(inst.label_id);
                break;
                
            case IROp::JUMP_IF_FALSE: {
                Reg cond = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                cb.test_rr(cond, cond);
                cb.je_label(inst.label_id);
                break;
            }
            
            case IROp::JUMP_IF_TRUE: {
                Reg cond = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                cb.test_rr(cond, cond);
                cb.jne_label(inst.label_id);
                break;
            }
            
            case IROp::MOV: {
                Reg src = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                store_result(cb, alloc, inst.dest, src);
                break;
            }
            
            case IROp::LIBM1: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                bool src_f = false;
                for (const auto &range : alloc.ranges) {
                    if (range.vreg == inst.src1 && range.type == IRType::F64) src_f = true;
                }
                if (src_f) {
                    Reg xm = alloc.reg_for(inst.src1);
                    if (xm == Reg::SPILL) {
                        cb.load_spill(Reg::RAX, alloc.spill_for(inst.src1));
                    } else if (xm >= Reg::XMM0 && xm <= Reg::XMM7) {
                        uint8_t xi = (uint8_t)((uint8_t)xm - (uint8_t)Reg::XMM0);
                        cb.emit(0x66); cb.rex(true, false, false, false);
                        cb.emit(0x0F); cb.emit(0x7E);
                        cb.modrm(3, xi, 0);
                    }
                } else {
                    Reg gp = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                    if (gp != Reg::RAX) cb.mov_rr(Reg::RAX, gp);
                }
                emit_host_reg(cb, 1, Reg::RAX);
                emit_host_imm(cb, 0, inst.imm_i64);
                emit_host_imm(cb, 2, src_f ? 1 : 0);
                cb.lea_rbp(host_arg_reg(3), -488);
                cb.call_abs((uint64_t)&host_libm);
                cb.load_rbp_i64(Reg::RDX, 488);
                finish_host_ret(inst, ii);
                break;
            }
            case IROp::RUNTIME_CALL: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                String mname;
                if (chunk && inst.imm_i64 >= 0 && inst.imm_i64 < chunk->constants.size()) {
                    Variant cv = chunk->constants[(int)inst.imm_i64];
                    mname = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                }
                // The site record outlives the code (CompiledFunc::host_sites).
                out_func->host_sites.emplace_back();
                CompiledFunc::HostCallSite *site = &out_func->host_sites.back();
                site->name = intern(mname);
                for (int a = 0; a < (int)inst.call_n; a++) {
                    // Element 0 is the lowest address so a C pointer indexes +i.
                    // Eight bits at rbp-864 and eight kinds at rbp-800, clear of
                    // the XMM spill slots at rbp-576 .. rbp-632.
                    int off = 864 - a * 8;
                    int koff = 800 - a * 8;
                    if (inst.call_kind[a] == 2) {
                        String lit;
                        int pidx = inst.call_pool[a];
                        if (chunk && pidx >= 0 && pidx < chunk->constants.size()) {
                            Variant cv = chunk->constants[pidx];
                            lit = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                        }
                        const char *sp = intern(lit);
                        cb.mov_ri64(Reg::RAX, (int64_t)sp);
                        cb.store_rbp_i64(off, Reg::RAX);
                        cb.mov_ri64(Reg::RAX, 2);
                        cb.store_rbp_i64(koff, Reg::RAX);
                    } else if (inst.call_kind[a] == 1) {
                        Reg xm = alloc.reg_for(inst.call_src[a]);
                        if (xm < Reg::XMM0 || xm > Reg::XMM7) {
                            if (alloc.reg_for(inst.call_src[a]) == Reg::SPILL) {
                                cb.load_spill(Reg::RAX, alloc.spill_for(inst.call_src[a]));
                            }
                        } else {
                            cb.emit(0x66); cb.rex(true, false, false, false);
                            cb.emit(0x0F); cb.emit(0x7E);
                            cb.modrm(3, (uint8_t)((uint8_t)xm - (uint8_t)Reg::XMM0) & 7, 0);
                        }
                        cb.store_rbp_i64(off, Reg::RAX);
                        cb.mov_ri64(Reg::RAX, 1);
                        cb.store_rbp_i64(koff, Reg::RAX);
                    } else {
                        Reg gp = get_or_load(cb, alloc, inst.call_src[a], Reg::RAX);
                        if (gp != Reg::RAX) cb.mov_rr(Reg::RAX, gp);
                        cb.store_rbp_i64(off, Reg::RAX);
                        cb.mov_ri64(Reg::RAX, 0);
                        cb.store_rbp_i64(koff, Reg::RAX);
                    }
                }
                emit_host_imm(cb, 0, (int64_t)reinterpret_cast<intptr_t>(site));
                emit_host_imm(cb, 1, (int64_t)inst.call_n);
                cb.lea_rbp(host_arg_reg(2), -864);
                cb.lea_rbp(host_arg_reg(3), -800);
#if VG_JIT_WIN64
                cb.lea_rbp(Reg::R10, -488);
                cb.call_abs((uint64_t)&host_call, true, Reg::R10);
#else
                cb.lea_rbp(Reg::R8, -488);
                cb.call_abs((uint64_t)&host_call);
#endif
                cb.load_rbp_i64(Reg::RDX, 488);
                finish_host_ret(inst, ii);
                break;
            }
            case IROp::ARRAY_GET: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                String aname;
                if (inst.imm_i64 >= 0 && chunk && inst.imm_i64 < chunk->constants.size()) {
                    Variant cv = chunk->constants[(int)inst.imm_i64];
                    aname = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                } else if (inst.local_slot >= 0 && inst.local_slot < (int)out_func->local_names.size()) {
                    aname = String(out_func->local_names[inst.local_slot].c_str());
                }
                const char *ap = intern(aname);
                Reg gp = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                emit_host_reg(cb, 1, gp);
                emit_host_imm(cb, 0, (int64_t)ap);
                cb.call_abs((uint64_t)&host_array_get);
                cb.store_rbp_i64(496, Reg::RAX);
                cb.load_rbp_i64(Reg::RDI, 512);
                restore_caller(ii, inst.dest);
                cb.load_rbp_i64(Reg::RAX, 496);
                store_result(cb, alloc, inst.dest, Reg::RAX);
                break;
            }
            case IROp::BYREF_LOAD: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                String pname;
                if (chunk && inst.imm_i64 >= 0 && inst.imm_i64 < chunk->constants.size()) {
                    Variant cv = chunk->constants[(int)inst.imm_i64];
                    pname = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                }
                const char *pp = intern(pname);
                emit_host_imm(cb, 0, (int64_t)pp);
                emit_host_imm(cb, 1, inst.call_kind[0] ? 1 : 0);
                if (inst.call_kind[0]) {
                    String dname;
                    int didx = inst.call_pool[0];
                    if (chunk && didx >= 0 && didx < chunk->constants.size()) {
                        Variant cv = chunk->constants[didx];
                        dname = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                    }
                    const char *dp = intern(dname);
                    emit_host_imm(cb, 2, (int64_t)dp);
                } else {
                    emit_host_imm(cb, 2, (int64_t)inst.local_slot);
                }
                cb.lea_rbp(host_arg_reg(3), -488);
                cb.call_abs((uint64_t)&host_byref);
                cb.load_rbp_i64(Reg::RDX, 488);
                finish_host_ret(inst, ii);
                break;
            }
            case IROp::CALLEE_ZERO: {
                cb.mov_ri32(Reg::RAX, 0);
                for (int s = 0; s < inst.call_pool[0]; s++) {
                    cb.store_rbp_i64(callee_area_off - 8 * ((int)inst.imm_i64 + s), Reg::RAX);
                }
                break;
            }
            case IROp::CALLEE_STORE: {
                const int off = callee_area_off - 8 * (int)inst.imm_i64;
                Reg src = alloc.reg_for(inst.src1);
                if (src >= Reg::XMM0 && src <= Reg::XMM7) {
                    cb.store_rbp_f64(off, src);
                } else {
                    Reg r = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                    cb.store_rbp_i64(off, r);
                }
                break;
            }
            case IROp::CALLEE_COPY_IN: {
                cb.load_local_i64(Reg::RAX, inst.call_pool[0]);
                cb.store_rbp_i64(callee_area_off - 8 * (int)inst.imm_i64, Reg::RAX);
                break;
            }
            case IROp::CALLEE_COPY_OUT: {
                cb.load_rbp_i64(Reg::RAX, callee_area_off - 8 * (int)inst.imm_i64);
                cb.store_local_i64(inst.call_pool[0], Reg::RAX);
                break;
            }
            case IROp::CALLEE_LOAD: {
                const int off = callee_area_off - 8 * (int)inst.imm_i64;
                Reg dst = alloc.reg_for(inst.dest);
                if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
                    cb.load_rbp_f64(dst, off);
                } else if (dst == Reg::SPILL) {
                    cb.load_rbp_i64(Reg::RAX, off);
                    cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                } else if (dst != Reg::NONE) {
                    cb.load_rbp_i64(dst, off);
                }
                break;
            }
            case IROp::DIRECT_CALL: {
                // call callee->fn(area, slot count). The callee is this
                // emitter's own output: it keeps rbx, r12-r15 and rbp, and
                // clobbers everything save_caller covers.
                const CompiledFunc *callee = reinterpret_cast<const CompiledFunc *>((intptr_t)inst.imm_i64);
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                cb.lea_rbp(host_arg_reg(0), -callee_area_off);
                emit_host_imm(cb, 1, (int64_t)callee->total_slots);
                cb.call_abs((uint64_t)callee->fn);
                // rax = 1: `Return expr` left the value in the dedicated slot;
                // rax = 0: a Function's value is in its name slot, a Sub has
                // none. Leave bits in rax and is-float in rdx, the shape
                // finish_host_ret takes from a host call.
                auto load_result = [&](int slot) {
                    if (slot < 0) {
                        cb.mov_ri32(Reg::RAX, 0);
                        cb.mov_ri32(Reg::RDX, 0);
                        return;
                    }
                    cb.load_rbp_i64(Reg::RAX, callee_area_off - 8 * slot);
                    const bool is_f = slot < (int)callee->slot_is_f64.size() && callee->slot_is_f64[slot];
                    cb.mov_ri32(Reg::RDX, is_f ? 1 : 0);
                };
                int ret_lab = cb.new_label();
                int got_lab = cb.new_label();
                cb.test_rr(Reg::RAX, Reg::RAX);
                cb.jne_label(ret_lab);
                load_result(inst.call_pool[1]);
                cb.jmp_label(got_lab);
                cb.bind_label(ret_lab);
                load_result(inst.call_pool[0]);
                cb.bind_label(got_lab);
                if (inst.call_kind[0]) {
                    // Boolean Function: any non-zero value is True (1).
                    cb.test_rr(Reg::RAX, Reg::RAX);
                    cb.setne(Reg::RAX);
                }
                finish_host_ret(inst, ii);
                break;
            }
            case IROp::VSTR_EQ_CONST: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                Reg p = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                emit_host_reg(cb, 0, p);
                const Variant *lit = nullptr;
                if (chunk && inst.imm_i64 >= 0 && inst.imm_i64 < chunk->constants.size()) {
                    lit = chunk->constants.ptrw() + (int)inst.imm_i64;
                }
                emit_host_imm(cb, 1, (int64_t)lit);
                cb.call_abs((uint64_t)&vg_jit_vstr_eq);
                cb.store_rbp_i64(496, Reg::RAX);
                cb.load_rbp_i64(Reg::RDI, 512);
                restore_caller(ii, inst.dest);
                cb.load_rbp_i64(Reg::RAX, 496);
                store_result(cb, alloc, inst.dest, Reg::RAX);
                break;
            }
            case IROp::VLEN: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                Reg p = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                emit_host_reg(cb, 0, p);
                cb.call_abs((uint64_t)&vg_jit_vlen);
                cb.store_rbp_i64(496, Reg::RAX);
                cb.load_rbp_i64(Reg::RDI, 512);
                restore_caller(ii, inst.dest);
                cb.load_rbp_i64(Reg::RAX, 496);
                store_result(cb, alloc, inst.dest, Reg::RAX);
                break;
            }
            case IROp::VDICT_GET_F64: {
                save_caller(ii, inst.dest);
                cb.store_rbp_i64(512, Reg::RDI);
                Reg p = get_or_load(cb, alloc, inst.src1, Reg::RAX);
                emit_host_reg(cb, 0, p);
                const Variant *lit = nullptr;
                if (chunk && inst.imm_i64 >= 0 && inst.imm_i64 < chunk->constants.size()) {
                    lit = chunk->constants.ptrw() + (int)inst.imm_i64;
                }
                emit_host_imm(cb, 1, (int64_t)lit);
                emit_host_imm(cb, 2, inst.bc_offset);
                cb.lea_rbp(host_arg_reg(3), -496);
                cb.call_abs((uint64_t)&vg_jit_vdict_get_f64);
                int ok_lab = cb.new_label();
                cb.test_rr(Reg::RAX, Reg::RAX);
                cb.je_label(ok_lab);
                cb.mov_ri32(Reg::RAX, 2);
                cb.epilogue();
                cb.bind_label(ok_lab);
                {
                    Reg dst = alloc.reg_for(inst.dest);
                    if (dst >= Reg::XMM0 && dst <= Reg::XMM7) {
                        cb.load_rbp_f64(dst, 496);
                    } else {
                        cb.load_rbp_f64(Reg::XMM0, 496);
                        cb.emit(0x66); cb.rex(true, false, false, false);
                        cb.emit(0x0F); cb.emit(0x7E); cb.modrm(3, 0, 0);
                        if (dst == Reg::SPILL) {
                            cb.store_spill(alloc.spill_for(inst.dest), Reg::RAX);
                        } else if (dst != Reg::NONE && dst != Reg::RAX) {
                            cb.mov_rr(dst, Reg::RAX);
                        }
                    }
                }
                cb.load_rbp_i64(Reg::RDI, 512);
                restore_caller(ii, inst.dest);
                break;
            }
            case IROp::RET: {
                cb.mov_ri32(Reg::RAX, 0); // return 0 (no value)
                cb.epilogue();
                break;
            }
            
            case IROp::RET_VALUE: {
                // Store return value in the dedicated return slot (patched in
                // by lower_bytecode); the host reads CompiledFunc::ret_slot.
                // An F64 result may live in an XMM register — store it as the
                // raw bit pattern, exactly like STORE_LOCAL.
                const int ret_slot = inst.local_slot >= 0 ? inst.local_slot : 0;
                Reg src = alloc.reg_for(inst.src1);
                if (src >= Reg::XMM0 && src <= Reg::XMM7) {
                    cb.store_local_f64(ret_slot, src);
                } else {
                    Reg val = get_or_load(cb, alloc, inst.src1, Reg::RCX);
                    cb.store_local_i64(ret_slot, val);
                }
                cb.mov_ri32(Reg::RAX, 1); // return 1 (has value)
                cb.epilogue();
                break;
            }
            
            default:
                break;
        }
    }
    
    // Final return (in case no explicit return in IR)
    cb.mov_ri32(Reg::RAX, 0);
    cb.epilogue();
    
    if (!cb.resolve()) {
        delete out_func;
        return nullptr;
    }
    
    size_t alloc_size = 0;
    void* mem = install_executable_code(cb.code().data(), cb.code_size(), &alloc_size);
    if (!mem) {
        delete out_func;
        return nullptr;
    }

    out_func->code_mem = mem;
    out_func->code_size = alloc_size;
    out_func->fn = (CompiledFunc::FnPtr)mem;
    return out_func;
#endif
}

// ═══════════════════════════════════════════════════════════════════
//  Tier2 Engine
// ═══════════════════════════════════════════════════════════════════

Tier2::Tier2() {
    const char* env = std::getenv("VG_JIT");
    // Default on for every x86-64 target this compiler can emit:
    // Linux, Android x86-64, Windows x64, and macOS Intel.
    // VG_JIT=0 keeps every function on the interpreter.
    if (env && env[0] == '0' && env[1] == '\0') {
        enabled_ = false;
        return;
    }
#if VG_JIT_NATIVE
    enabled_ = true;
    tier_level_ = 2;
    if (env && env[0] != '\0') {
        int lvl = std::atoi(env);
        if (lvl >= 1) tier_level_ = lvl;
    }
#else
    if (env && env[0] != '\0' && env[0] != '0') {
        enabled_ = true;
        tier_level_ = std::atoi(env);
        if (tier_level_ < 1) tier_level_ = 1;
    }
#endif
}

Tier2::~Tier2() {
    for (auto& kv : cache_) {
        delete kv.second;
    }
}

Tier2::HotInfo& Tier2::get_hotness(const std::string& name) {
    // Linear search (small N)
    return hot_[name];
}

// Chunk slots whose value at entry the body can see: a load reached on some
// path with no store before it. Also a read: a ByRef write-back that finds
// no capture and keeps its destination, and leaving a Function without a
// `Return expr`, which hands back the return slot. A forward "stored on
// every path" pass over the IR's basic blocks; everything it cannot prove
// stored counts as read.
static void find_entry_reads(const std::vector<IRInst> &ir, int local_count, int return_slot,
                             std::vector<uint8_t> &entry_read) {
    entry_read.assign(local_count > 0 ? (size_t)local_count : 0, 0);
    const size_t n = ir.size();
    const size_t nl = entry_read.size();
    if (n == 0 || nl == 0) return;
    auto ends_block = [](IROp op) {
        return op == IROp::JUMP || op == IROp::JUMP_IF_FALSE || op == IROp::JUMP_IF_TRUE ||
               op == IROp::RET || op == IROp::RET_VALUE;
    };
    std::vector<size_t> start; // first instruction of each block
    std::unordered_map<int, size_t> label_block;
    for (size_t i = 0; i < n; i++) {
        if (i == 0 || ir[i].op == IROp::LABEL || ends_block(ir[i - 1].op)) start.push_back(i);
        if (ir[i].op == IROp::LABEL) label_block[ir[i].label_id] = start.size() - 1;
    }
    const size_t nb = start.size();
    // stored: slots the block stores. exposed: slots it reads before that.
    std::vector<std::vector<uint8_t>> stored(nb, std::vector<uint8_t>(nl, 0));
    std::vector<std::vector<uint8_t>> exposed(nb, std::vector<uint8_t>(nl, 0));
    std::vector<std::vector<size_t>> succ(nb);
    const bool has_ret = return_slot >= 0 && (size_t)return_slot < nl;
    bool lost_target = false;
    for (size_t b = 0; b < nb; b++) {
        const size_t end = (b + 1 < nb) ? start[b + 1] : n;
        for (size_t i = start[b]; i < end; i++) {
            const IRInst &q = ir[i];
            int read = -1;
            if (q.op == IROp::LOAD_LOCAL || (q.op == IROp::BYREF_LOAD && !q.call_kind[0])) read = q.local_slot;
            else if (q.op == IROp::RET && has_ret) read = return_slot;
            if (read >= 0 && (size_t)read < nl && !stored[b][(size_t)read]) exposed[b][(size_t)read] = 1;
            if (q.op == IROp::STORE_LOCAL && q.local_slot >= 0 && (size_t)q.local_slot < nl) {
                stored[b][(size_t)q.local_slot] = 1;
            }
        }
        const IROp last = ir[end - 1].op;
        if (last == IROp::JUMP || last == IROp::JUMP_IF_FALSE || last == IROp::JUMP_IF_TRUE) {
            auto it = label_block.find(ir[end - 1].label_id);
            if (it == label_block.end()) lost_target = true;
            else succ[b].push_back(it->second);
        }
        if (last != IROp::JUMP && last != IROp::RET && last != IROp::RET_VALUE) {
            if (b + 1 < nb) {
                succ[b].push_back(b + 1);
            } else if (has_ret && !stored[b][(size_t)return_slot]) {
                exposed[b][(size_t)return_slot] = 1; // runs off the end: an implicit return
            }
        }
    }
    if (lost_target) {
        // A jump to a label that is not in the body (the emitter refuses
        // that): prove nothing, every slot that is read counts.
        for (size_t b = 0; b < nb; b++) {
            for (size_t k = 0; k < nl; k++) {
                if (exposed[b][k]) entry_read[k] = 1;
            }
        }
        for (const IRInst &q : ir) {
            if (q.op == IROp::LOAD_LOCAL && q.local_slot >= 0 && (size_t)q.local_slot < nl) {
                entry_read[(size_t)q.local_slot] = 1;
            }
        }
        return;
    }
    // in[b]: slots stored on every path from the entry to block b. Blocks
    // nothing reaches keep "all", which takes nothing away from the blocks
    // after them.
    std::vector<std::vector<uint8_t>> in(nb, std::vector<uint8_t>(nl, 1));
    std::fill(in[0].begin(), in[0].end(), 0);
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t b = 0; b < nb; b++) {
            for (size_t s : succ[b]) {
                for (size_t k = 0; k < nl; k++) {
                    if (in[s][k] && !in[b][k] && !stored[b][k]) {
                        in[s][k] = 0;
                        changed = true;
                    }
                }
            }
        }
    }
    for (size_t b = 0; b < nb; b++) {
        for (size_t k = 0; k < nl; k++) {
            if (exposed[b][k] && !in[b][k]) entry_read[k] = 1;
        }
    }
}

CompiledFunc* Tier2::get_or_compile(const std::string& name, BytecodeChunk* chunk, void* inst,
                                    bool compile_now) {
    if (!enabled_ || tier_level_ < 2) return nullptr;
    // Per-chunk memo (see BytecodeChunk::jit_t2): a settled decision by
    // THIS engine short-circuits the string-key build + hash probes below.
    if (chunk && chunk->jit_t2.owner.load(std::memory_order_acquire) == this) {
        CompiledFunc *memo = static_cast<CompiledFunc *>(chunk->jit_t2.func);
        if (memo && !compile_now) memo->exec_count++;
        return memo;
    }
    auto publish_memo = [&](CompiledFunc *decision) {
        if (!chunk) return;
        void *expected = nullptr;
        // First engine to settle the chunk owns the memo; others keep probing
        // their own tables (no cross-thread overwrite).
        if (chunk->jit_t2.owner.load(std::memory_order_acquire) == nullptr) {
            chunk->jit_t2.func = decision;
            chunk->jit_t2.owner.compare_exchange_strong(expected, this, std::memory_order_release);
        }
    };
    // Overloads share a name and must not share native code. The chunk
    // pointer is stable for one compiled body, including recursive calls.
    std::string cache_key = name;
    cache_key.push_back('@');
    cache_key += std::to_string(reinterpret_cast<uintptr_t>(chunk));
	if (inst) {
		Ref<Script> source_script = static_cast<VisualGasicInstance *>(inst)->get_script();
		if (VisualGasicScript *vg_script = Object::cast_to<VisualGasicScript>(source_script.ptr())) {
			cache_key += ":" + std::to_string(vg_script->get_instance_id()) +
					":" + std::to_string(vg_script->bytecode_generation);
		}
	}
    
    // Check cache
    auto cache_it = cache_.find(cache_key);
    if (cache_it != cache_.end()) {
        if (!compile_now) cache_it->second->exec_count++;
        publish_memo(cache_it->second);
        return cache_it->second;
    }
    
    // Update hotness
    HotInfo& hot = get_hotness(cache_key);
    if (!compile_now) hot.calls++;
    
    // `tried` without `failed` and without a cache entry is a compile still in
    // progress further up the stack (a call cycle reached through compile_now).
    if (hot.tried) { if (hot.failed) publish_memo(nullptr); return nullptr; }
    if (!compile_now && hot.calls < (hot.retry_at ? hot.retry_at : HOT_THRESHOLD)) return nullptr;
    if (!chunk || chunk->code.size() == 0) return nullptr;
    if (chunk->code.size() > MAX_BC_SIZE) { hot.tried = true; hot.failed = true; publish_memo(nullptr); return nullptr; }
    if (cache_.size() >= MAX_CACHE) return nullptr;
    // String params/returns are not representable in Tier2 locals (see
    // jit_tier2_chunk_has_non_numeric_slots). Compiling them made ByVal Double
    // helpers that return String hand back 0.0 after the hot threshold.
    if (jit_tier2_chunk_has_non_numeric_slots(chunk)) {
        hot.tried = true;
        hot.failed = true;
        publish_memo(nullptr);
        return nullptr;
    }
    // A body with a Parallel For / Task.Run section publishes its locals to
    // variables[] for the workers; native slots are private to the call.
    if (chunk->publishes_locals) {
        hot.tried = true;
        hot.failed = true;
        publish_memo(nullptr);
        return nullptr;
    }
    
    hot.tried = true;
    
    // Pipeline: bytecode → IR → regalloc → native
    std::vector<IRInst> ir;
    int vreg_count = 0;
    std::vector<std::pair<std::string, int>> global_slots;
    std::vector<uint8_t> slot_is_f64;
    std::vector<uint8_t> global_kinds;
    int total_slots = 0;
    
    const char *jit_log = std::getenv("VG_JIT_LOG");
    if (jit_log && jit_log[0] == '1') {
        UtilityFunctions::print("[VG_JIT T2] Attempting compile: '", String(name.c_str()), "' (", (int)chunk->code.size(), " bytes BC, ", chunk->local_count, " locals)");
    }
    
    // Lower until no pass finds another Single/Double local (see "Slot
    // kinds" in lower_bytecode). Every void pass adds at least one slot.
    SlotKindHints hints;
    auto lower_passes = [&]() -> bool {
        for (int pass = 0; pass < 64; pass++) {
            ir.clear();
            global_slots.clear();
            slot_is_f64.clear();
            global_kinds.clear();
            vreg_count = 0;
            total_slots = 0;
            hints.grew = false;
            nil_retry_ = false;
            if (lower_bytecode(chunk, ir, vreg_count, global_slots, total_slots, slot_is_f64, global_kinds,
                    hints, inst, name)) {
                return true;
            }
            if (!hints.grew || nil_retry_) return false;
        }
        return false;
    };
    // A nested compile (a direct callee) runs with its own flag.
    const bool outer_no_wait = no_nil_wait_;
    no_nil_wait_ = false;
    bool lowered = lower_passes();
    if (!lowered && nil_retry_) {
        // A module variable this body, or a body it would call directly,
        // works on has no value yet (see nil_retry_).
        if (compile_now) {
            // Asked for by a caller: this body keeps its own schedule, and
            // the flag stays set so the caller waits too.
            hot.tried = false;
            no_nil_wait_ = outer_no_wait;
            return nullptr;
        }
        if (hot.retries < MAX_NIL_RETRIES) {
            hot.retries++;
            hot.tried = false;
            hot.retry_at = (hot.calls > 0 ? hot.calls : 1) * 8;
            nil_retry_ = false;
            no_nil_wait_ = outer_no_wait;
            return nullptr;
        }
        // Out of retries: a callee that is still waiting gets a host call.
        // If the variable is this body's own, the lowering fails for good.
        no_nil_wait_ = true;
        lowered = lower_passes();
        nil_retry_ = false;
    }
    no_nil_wait_ = outer_no_wait;
    if (!lowered) {
        if (jit_log && jit_log[0] == '1') {
            String extra;
            if (g_jit_lower_op == (int)OP_CALL && chunk && g_jit_lower_ip >= 0 &&
                g_jit_lower_ip + 3 < chunk->code.size()) {
                int ni = (chunk->code[g_jit_lower_ip + 2] << 8) | chunk->code[g_jit_lower_ip + 1];
                int argc = chunk->code[g_jit_lower_ip + 3];
                String cn;
                if (ni >= 0 && ni < chunk->constants.size()) {
                    Variant cv = chunk->constants[ni];
                    cn = (cv.get_type() == Variant::STRING) ? String(cv) : cv.stringify();
                }
                extra = String(" call ") + cn + " argc " + String::num_int64(argc);
            }
            UtilityFunctions::print("[VG_JIT T2] lower failed '", String(name.c_str()),
                                    "' ip ", g_jit_lower_ip, " op ", g_jit_lower_op, extra);
        }
        hot.failed = true;
        publish_memo(nullptr);
        return nullptr;
    }

    // Slots whose value at entry the body can read. Parameters, the return
    // slot and undeclared locals have one, and try_jit_bytecode checks it. A
    // Dim'd local or a temporary read before its first store (a Dim inside
    // an If that was not taken) is Nothing in the interpreter and would be
    // 0 here, so such a body is not compiled.
    std::vector<uint8_t> entry_read;
    const int fast_return_slot = chunk->fast_params ? chunk->return_slot : -1;
    find_entry_reads(ir, chunk->local_count, fast_return_slot, entry_read);
    for (int s = chunk->param_count; chunk->fast_params && s < (int)entry_read.size(); s++) {
        if (s < 0 || !entry_read[(size_t)s] || s == fast_return_slot) continue;
        const bool named = s < chunk->local_names.size() && !chunk->local_names[s].is_empty();
        const bool declared = s < chunk->local_declared.size() && chunk->local_declared[s] != 0;
        if (named && !declared) continue;
        if (jit_log && jit_log[0] == '1') {
            UtilityFunctions::print("[VG_JIT T2] '", String(name.c_str()), "': local ",
                    named ? chunk->local_names[s] : String("#") + String::num_int64(s),
                    " can be read before it is assigned; not compiled");
        }
        hot.failed = true;
        publish_memo(nullptr);
        return nullptr;
    }
    
    RegAlloc alloc;
    if (!alloc_regs(ir, vreg_count, alloc)) {
        if (jit_log && jit_log[0] == '1') {
            UtilityFunctions::print("[VG_JIT T2] regalloc failed '", String(name.c_str()), "'");
        }
        hot.failed = true;
        publish_memo(nullptr);
        return nullptr;
    }
    
    CompiledFunc* func = emit_native(ir, alloc, chunk, name);
    if (!func) {
        if (jit_log && jit_log[0] == '1') {
            UtilityFunctions::print("[VG_JIT T2] emit failed '", String(name.c_str()), "'");
        }
        hot.failed = true;
        publish_memo(nullptr);
        return nullptr;
    }
    
    func->global_slots = std::move(global_slots);
    func->total_slots = total_slots;
    func->slot_is_f64 = std::move(slot_is_f64);
    func->global_kinds = std::move(global_kinds);
    for (const IRInst &inst : ir) {
        if (inst.op == IROp::RET_VALUE) { func->ret_slot = inst.local_slot; break; }
    }
    // Direct-call contract (see CompiledFunc::direct_ok).
    func->param_count = chunk->param_count;
    func->local_count = chunk->local_count;
    func->global_written.assign(func->global_slots.size(), 0);
    bool self_contained = chunk->fast_params && !chunk->publishes_locals &&
            chunk->param_count >= 0 && chunk->param_count <= chunk->local_count &&
            total_slots <= 64;
    for (const IRInst &inst : ir) {
        if (inst.op == IROp::RUNTIME_CALL || inst.op == IROp::ARRAY_GET || inst.op == IROp::BYREF_LOAD ||
            inst.op == IROp::VSTR_EQ_CONST || inst.op == IROp::VDICT_GET_F64) {
            self_contained = false;
        } else if (inst.op == IROp::STORE_LOCAL || inst.op == IROp::CALLEE_COPY_OUT) {
            const int written = inst.op == IROp::STORE_LOCAL ? inst.local_slot : inst.call_pool[0];
            for (size_t g = 0; g < func->global_slots.size(); g++) {
                if (func->global_slots[g].second == written) {
                    func->global_written[g] = 1;
                    func->writes_module_vars = true;
                }
            }
        }
    }
    // try_jit_bytecode seeds an undeclared local from variables[]; a direct
    // call would start it at 0.
    for (int s = 0; self_contained && s < chunk->local_count && s < chunk->local_names.size(); s++) {
        if (chunk->local_names[s].is_empty()) continue;
        if (s >= chunk->local_declared.size() || chunk->local_declared[s] == 0) self_contained = false;
    }
    // A direct call starts the return slot at 0. That is the interpreter's
    // start value for a Function As Integer / Long / Single / Double /
    // Boolean; any other Function starts it as Nothing, which a body that
    // can read it before storing to it would see.
    if (self_contained && fast_return_slot >= 0 && fast_return_slot < (int)entry_read.size() &&
            entry_read[(size_t)fast_return_slot]) {
        const int8_t rc = chunk->fast_return_coerce;
        if (rc != 1 && rc != 2 && rc != 4) self_contained = false;
    }
    func->local_entry_read = std::move(entry_read);
    func->direct_ok = self_contained;
    cache_[cache_key] = func;
    publish_memo(func);
    
    if (jit_log && jit_log[0] == '1') {
        UtilityFunctions::print("[VG_JIT T2] Compiled '", String(name.c_str()), "' → ",
                                (int)func->code_size, " bytes native x86-64 (",
                                (int)ir.size(), " IR ops, ", vreg_count, " vregs)");
    }
    
    return func;
}

int Tier2::total_calls() const {
    int total = 0;
    for (const auto& kv : cache_) {
        total += (int)kv.second->exec_count;
    }
    return total;
}

// Per-thread JIT engine
thread_local Tier2* tl_jit = nullptr;

Tier2& thread_jit() {
    if (!tl_jit) {
        tl_jit = new Tier2();
    }
    return *tl_jit;
}

} // namespace vgjit2
