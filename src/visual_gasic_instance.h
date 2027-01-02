#ifndef VISUAL_GASIC_INSTANCE_H
#define VISUAL_GASIC_INSTANCE_H

#include "visual_gasic_script.h"
#include "visual_gasic_bytecode.h"
#include "visual_gasic_ast.h"
#include "visual_gasic_async.h"
#include <cstdio>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include "vg_fast_dict.h"
#include <mutex>
#include <list>

using namespace godot;
using namespace VisualGasic;

namespace godot {
class VGCanvasDrawDelegate;
}

// Module-level variable storage.  A Dictionary with the three operations that
// can invalidate a pointer into its value map (erase, clear/assign, and
// replacing the whole dictionary) wrapped to bump `generation`.  Godot's
// HashMap<Variant, Variant> allocates every element individually and only
// rebuilds its index array on rehash, so `&variables[name]` stays valid until
// that key is erased or the backing map is swapped — which lets the bytecode
// VM cache the value pointer per OP_GET_GLOBAL / OP_SET_GLOBAL site and read
// or write module variables with no Dictionary probe at all (see
// MemberNameCacheEntry::gptr).  Every other Dictionary member is inherited
// unchanged, so existing `variables.xxx` / `Dictionary d = variables` code
// compiles as before.
struct VgVariables : public Dictionary {
    uint32_t generation = 1;
    VgVariables() = default;
    VgVariables(const VgVariables &p_other) : Dictionary(p_other) {}
    VgVariables &operator=(const Dictionary &p_other) {
        generation++;
        Dictionary::operator=(p_other);
        return *this;
    }
    VgVariables &operator=(const VgVariables &p_other) {
        generation++;
        Dictionary::operator=(p_other);
        return *this;
    }
    bool erase(const Variant &p_key) {
        generation++;
        return Dictionary::erase(p_key);
    }
    void clear() {
        generation++;
        Dictionary::clear();
    }
    void assign(const Dictionary &p_dictionary) {
        generation++;
        Dictionary::assign(p_dictionary);
    }
    void sort() {
        generation++;
        Dictionary::sort();
    }
};

// Owned duplicates of ByRef lvalues whose indices were evaluated once.
// The call that created them deletes every duplicate on every return.
struct VGByRefFrozenArgs {
	struct Item {
		ExpressionNode *src = nullptr;
		ExpressionNode *owned = nullptr;
	};
	Vector<Item> items;
	VGByRefFrozenArgs() = default;
	VGByRefFrozenArgs(const VGByRefFrozenArgs &) = delete;
	VGByRefFrozenArgs &operator=(const VGByRefFrozenArgs &) = delete;
	~VGByRefFrozenArgs() {
		for (int i = 0; i < items.size(); i++) {
			delete items[i].owned;
		}
	}
	void keep(ExpressionNode *src, ExpressionNode *owned) {
		if (!owned) {
			return;
		}
		Item it;
		it.src = src;
		it.owned = owned;
		items.push_back(it);
	}
	ExpressionNode *dest(ExpressionNode *src) const {
		for (int i = 0; i < items.size(); i++) {
			if (items[i].src == src && items[i].owned) {
				return items[i].owned;
			}
		}
		return src;
	}
};

void vg_collect_declared_names(const Vector<Statement *> &statements, Vector<String> &names);

class VisualGasicInstance {
public:
    static inline bool application_ended = false; // Set by the End statement
private:
    friend class VisualGasicExpressionEvaluator;
    friend class VisualGasicScript;
    friend class godot::VGCanvasDrawDelegate;
    Ref<VisualGasicScript> script;
    Object *owner;
    ModuleNode* cached_ast_root = nullptr; // Cached for enum/struct lookups
    VgVariables variables; // Variable storage (user-defined only)
    Dictionary builtin_constants; // Built-in VB6/Godot constants (separate from user vars so they don't clutter debugger)
    Dictionary open_files; // Map<int, Ref<FileAccess>>
    Dictionary static_variables; // Persist across calls (Static keyword)
    Dictionary module_registry; // Module name -> Dictionary of module variables
    Vector<Pair<String, Variant>> _last_byref_captures; // ByRef param values from last call_internal (for AST writeback)
    ClassDefinition *current_method_class = nullptr; // Class that declares the running method (for MyBase)

    // Debug: pointer to the current bytecode frame's locals so the debugger
    // can inspect local variables during a breakpoint pause.
    // Set at the top of execute_bytecode(), cleared on exit.  Only valid
    // during execution (never stored across calls).
    Vector<Variant>* debug_bc_locals = nullptr;
    BytecodeChunk*   debug_bc_chunk  = nullptr;
    int              debug_bc_ip = -1; // opcode offset for the line table (see raise_error)
    String           debug_bc_source_file; // res:// path when executing Import module bytecode

public:
    // Multi-module compilation (v4.3.0) — imported module ASTs for cross-file calls
    // Per-module bytecode cache entry (v4.4.0) — mirrors VisualGasicScript::CompiledEntry
    // so cross-module Sub/Function calls can be bytecode-compiled instead of always
    // falling back to slow AST tree-walk interpretation.
    struct ModuleBytecodeEntry {
        String original_name;
        String name_lower;
        BytecodeChunk chunk;
        bool compile_failed = false; // Cache compilation failures to avoid re-trying
    };
    struct ImportedModule {
        String module_name;         // Base filename without extension
        String full_path;           // Resolved absolute path
        ModuleNode* ast = nullptr;  // Parsed AST (process-wide cache or owned parser)
        VisualGasicParser* parser = nullptr; // Non-null only when not using shared cache
        VisualGasicTokenizer* tokenizer = nullptr;
        bool ast_is_shared = false; // true → AST owned by global import cache
        // Heap-allocated (lazily, on first bytecode compile) rather than embedded by
        // value: imported_modules is a godot::Vector<ImportedModule>, and Vector's
        // CowData grows via raw realloc() (see cowdata.hpp _realloc) which moves bytes
        // without invoking move/copy constructors. std::list's sentinel node is
        // self-referential (points to itself when empty), so an embedded-by-value
        // std::list would be silently corrupted the moment the Vector reallocates —
        // a bare pointer is trivially relocatable and avoids this entirely. std::list
        // (not godot::Vector) is still used *inside* for the same pointer-stability
        // reason as VisualGasicScript::bytecode_cache: appending must not invalidate a
        // chunk pointer already in use higher up the call stack.
        std::list<ModuleBytecodeEntry>* bytecode_cache = nullptr;
    };
    Vector<ImportedModule> imported_modules;

private:
    // ── call_internal() call-site resolution cache (v6.0 perf, Jul 2026) ──
    // Resolving a bare Sub/Function call by name used to re-scan every
    // module-level Sub (twice) plus re-run the bytecode-chunk lookup on
    // EVERY call, even though the result is fully deterministic for a given
    // (method name, arg count) pair for the lifetime of this instance's AST.
    // Keyed by "<method_lower>#<arg_count>". owning_module_index (not a raw
    // ImportedModule*) is stored because imported_modules is a godot::Vector
    // whose backing storage can move on growth — see the ImportedModule
    // comment above re: CowData raw realloc(). func (SubDefinition*) and
    // chunk_for_locals (BytecodeChunk*) are safe to cache as raw pointers:
    // AST nodes are heap-allocated individually (never moved by Vector
    // growth) and bytecode chunks live in pointer-stable std::list-based
    // caches (see VisualGasicScript::bytecode_cache / ImportedModule::bytecode_cache).
    struct CallResolutionCacheEntry {
        bool resolved = false;           // false = no module/import-level function with this name/arity
        SubDefinition* func = nullptr;
        int owning_module_index = -1;    // -1 = resolved from the main script, not an import
        String bytecode_key;
        BytecodeChunk* chunk_for_locals = nullptr;
        // Source file the callee's debug frames / runtime errors report under
        // (empty = the host script).  Constant per resolution; call_internal
        // used to re-derive it per call by scanning every imported module.
        String debug_source;
    };
    HashMap<String, CallResolutionCacheEntry> _call_resolution_cache;

    // Engine-facing call() memo, keyed by the caller's StringName.  Settles
    // once per method name what the slow path would do: SLOW (special
    // _vg_* / _OnSignal / … handlers), GUARD (engine echo of a virtual that
    // notification() already dispatches) or NORMAL (user Sub, with the VG name
    // that resolved and its module-level resolution).  Cleared with the other
    // caches in refresh_script_caches().
    struct ExternalCallEntry {
        enum Kind : uint8_t { SLOW, GUARD, NORMAL };
        Kind kind = SLOW;
        int argc = -1;                   // -1 = NORMAL name not yet resolved
        int miss_argc = -1;              // arity known to resolve to no VG Sub
        bool note_input = false;         // _input / _unhandled_input
        bool unhandled_input = false;
        bool redraw_on_input = false;    // name contains "input"
        bool has_pre = false;
        String resolved_name;
        CallResolutionCacheEntry pre;
        // 0 = not classified, 1 = not a constant Return, 2 = Integer,
        // 3 = Double, 4 = Boolean, 5 = Nothing. The bits are that constant.
        int8_t leaf_kind = 0;
        int64_t leaf_i64 = 0;
        double leaf_f64 = 0.0;
    };
    HashMap<StringName, ExternalCallEntry> _external_call_cache;
    // The last constant-Return call(). The loop in run_gap.gd hits one name,
    // so the next call compares the StringName and skips the map.
    StringName _ext_hot_method;
    int _ext_hot_argc = -1;
    int8_t _ext_hot_leaf = 0;
    int64_t _ext_hot_i64 = 0;
    double _ext_hot_f64 = 0.0;
    uint32_t _ext_hot_gen = 0;
    static bool ext_chunk_leaf(BytecodeChunk *chunk, SubDefinition *func, int8_t &kind, int64_t &i64, double &f64);
    // Per-frame engine hooks (_Process / _PhysicsProcess / _Draw / OnDraw):
    // existence and callee resolution memoized per bytecode generation so a
    // frame does not pay _has_method's StringName builds + to_lower and the
    // "name#argc" resolution-key concat.
    struct FrameHook {
        uint32_t gen = 0;
        bool exists = false;
        bool has_pre = false;
        String name;
        CallResolutionCacheEntry pre;
    };
    FrameHook _hook_process, _hook_physics, _hook_draw, _hook_ondraw;
    FrameHook &prepare_frame_hook(FrameHook &p_hook, const char *p_name);
    bool run_frame_hook(FrameHook &p_hook, const char *p_name, const Variant *p_args, int p_argc);

    // Per-constant-slot memo used by the bytecode VM (OP_CALL / OP_GET_MEMBER /
    // OP_SET_MEMBER / OP_GET_GLOBAL / OP_METHOD_CALL / OP_NEW_OBJECT).  A chunk's
    // constant pool is immutable, so everything derived from a name at slot
    // `idx` — its StringName, snake_case form, draw kind, Array()/VarType()
    // flags, the user-Sub resolution for a call site, and whether `New X(...)`
    // is a Godot type constructor — is valid for as long as the chunk exists.
    struct MemberNameCacheEntry {
        enum class AccessPreference : uint8_t {
            UNKNOWN,
            PRIMARY,
            SNAKE,
        };
        struct ClassPreference {
            StringName class_name;
            AccessPreference preference = AccessPreference::UNKNOWN;
        };
        bool initialized = false;
        String primary_string;
        StringName primary_name;
        // Lowercased name and component index for value-type member access
        // (x/y/z/w and r/g/b/a/red/green/blue/alpha → 0..3, else -1).
        String lower_string;
        int8_t axis = -1;
        int8_t color_axis = -1;
        bool snake_computed = false;
        bool has_snake = false;
        StringName snake_name;
        Vector<ClassPreference> class_preferences;
        // Part F: memoized special-global test (-1 unknown, 0 no, 1 yes).
        int8_t is_special_global = -1;
        // Index of this name in chunk->globals_written (-2 unknown, -1 absent);
        // used by the lazy per-frame global rollback snapshot in OP_SET_GLOBAL.
        int32_t gw_index = -2;
        // OP_GET_GLOBAL / OP_SET_GLOBAL: pointer to this name's value inside
        // `variables` (see VgVariables).  Valid only while
        // gptr_gen == variables.generation; re-resolved otherwise.
        Variant *gptr = nullptr;
        uint32_t gptr_gen = 0;
        // Part H: per-call-site OP_CALL resolution memo.
        // call_disp: -1 unknown, 0 = user Sub, 1 = deep builtin, 2 = owner method.
        // call_argc validates the memo against this site's arg count (overloads).
        int8_t call_disp = -1;
        int32_t call_argc = -1;
        // OP_CALL of a zero-argument function whose body is a constant
        // Return. 0 = not yet classified, 1 = not this shape, 2 = Integer,
        // 3 = Double, 4 = Boolean, 5 = Nothing. The bits are the constant.
        int8_t leaf_kind = 0;
        int64_t leaf_i64 = 0;
        double leaf_f64 = 0.0;
        // One-argument Sub whose body is `global = global + param` (or the
        // two operands swapped). 0 = not classified, 1 = not this shape,
        // 2 = float add, 3 = integer add. gadd_ptr is that module value,
        // valid while gadd_gen == variables.generation. gadd_const is the
        // name's index in the callee's constant pool.
        int8_t gadd_kind = 0;
        int8_t gadd_arg_left = 0;
        int8_t gadd_coerce = 0;
        int8_t gadd_to_f64 = 0;
        int32_t gadd_const = -1;
        Variant *gadd_ptr = nullptr;
        uint32_t gadd_gen = 0;
        // Straight-line numeric Sub with at least one ByRef scalar.
        // 0 = not classified, 1 = not this shape, 2 = eligible. The lean
        // loop runs that body without a frame and stores the ByRef results
        // into the caller's locals. bref_chunk is the callee.
        int8_t bref_kind = 0;
        BytecodeChunk *bref_chunk = nullptr;
        SubDefinition *bref_func = nullptr;
        // Straight-line numeric Function, every parameter ByVal. 0 = not
        // classified, 1 = not this shape, 2 = eligible. The lean loop runs
        // the body and leaves its Return value where the arguments were.
        // Len(global) is allowed: nret_gconst / nret_gptr name those module
        // values (at most four), valid while nret_ggen == variables.generation.
        int8_t nret_kind = 0;
        int8_t nret_ng = 0;
        int32_t nret_gconst[4] = { -1, -1, -1, -1 };
        Variant *nret_gptr[4] = { nullptr, nullptr, nullptr, nullptr };
        uint32_t nret_ggen = 0;
        BytecodeChunk *nret_chunk = nullptr;
        SubDefinition *nret_func = nullptr;
		StringName owner_call_name;
		bool owner_draw_line = false;
        // Part I: cached full resolution for a known user Sub (call_disp==0).
        CallResolutionCacheEntry call_res;
        // Draw builtin kind (classify_draw_kind); 0 = not a draw call.
        int8_t draw_kind = 0;
        // VB6 Array(...) literal.
        bool is_array_ctor = false;
        // VarType(x).
        bool is_vartype = false;
        // Pure numeric builtins the VM evaluates inline instead of walking
        // the ~450-entry strcmp cascade (Min/Int were 33k calls per
        // Backlight City build).  Values mirror the cascade entries exactly.
        // PB_TO_I64 is CLng/CLngLng of one argument: the bytecode
        // cascade's vb_to_integer, not the raising builtin_clng.
        enum PureBuiltin : int8_t { PB_NONE = 0, PB_MIN, PB_MAX, PB_INT, PB_FIX, PB_LERPF, PB_TO_I64 };
        int8_t pure_builtin = PB_NONE;
        // OP_NEW_OBJECT: 0 = not yet classified, 1 = Godot built-in type
        // constructor (Vector3/Color/Basis/...), reached only after the
        // packed-array / struct / class_registry / ClassDB branches all missed.
        int8_t new_object_kind = 0;
        // GodotCtorKind when new_object_kind == 1.
        int8_t godot_ctor_kind = 0;
        // OP_METHOD_CALL on a math struct / packed array: Variant::Type of the
        // receiver for which has_method already succeeded at this site, and
        // which spelling it accepted (1 = primary_name, 2 = snake_name).
        // Variant::callp on the same receiver type is a pure function of the
        // name, so later calls skip the has_method round-trip.
        int8_t method_call_type = -1;
        int8_t method_call_spelling = 0;
        // OP_METHOD_CALL on a packed array: which direct ptrcall this name
        // maps to (0 = unclassified, -1 = none, else vg_packed_fast_kind).
        int8_t packed_fast_kind = 0;
    };

    // The memo above used to live on execute_bytecode()'s stack, so it was
    // rebuilt on every call: a short helper such as _triangle() re-interned
    // and re-classified every name it touched on every invocation (StringName
    // construction, to_lower, classify_draw_kind, the OP_NEW_OBJECT nocasecmp
    // cascade).  Main-thread execution now keeps one vector per chunk here.
    // Parallel-For workers still use a per-run local vector (they run
    // concurrently on other threads).  Keyed by chunk pointer; the map is
    // dropped whenever the script's bytecode generation changes (hot reload
    // frees and recompiles every chunk), so a recycled address cannot alias.
    HashMap<const BytecodeChunk *, Vector<MemberNameCacheEntry>> _member_cache_by_chunk;
    uint32_t _member_cache_generation = 0;
    // One-entry front cache for the HashMap above: a hot loop calling the same
    // helper repeatedly re-enters execute_bytecode with the same chunk, so the
    // per-call pointer-keyed hash probe collapses to a compare.  HashMap nodes
    // are stable; the pair is reset whenever the map is cleared.
    const BytecodeChunk *_member_cache_last_chunk = nullptr;
    Vector<MemberNameCacheEntry> *_member_cache_last_ptr = nullptr;
    // Identity for BytecodeChunk::member_memo (see visual_gasic_bytecode.h):
    // unique per instance for the life of the process.
    static uint64_t _next_instance_serial;
    const uint64_t _instance_serial = ++_next_instance_serial;

    // Part C (v6.0 perf): (name#argcount) pairs proven to resolve only at the
    // deep call fallback — statement/drawing builtins (SetImagePixel, BlitImage,
    // …) or owner-node methods.  Lets hot per-pixel/per-frame engine calls skip
    // the builtin-expr cascade and the O(n) variables.keys() case-insensitive
    // scan.  Populated only from module-level scope; see OP_CALL in the VM.
    HashSet<String> _engine_call_cache;

    // Part J (v6.0 perf): cache script->get_path() for the per-call debug stack
    // frame.  Resource::get_path() ran once per execute_bytecode (i.e. every
    // function call) and was ~6.3% of call-heavy runtime; the path is constant
    // for the instance's script, so memoize it, guarded by the script pointer so
    // a script reassignment refreshes it.
    String _debug_script_path;
    const void* _debug_script_path_owner = nullptr;

    // Cross-module MemoryBuffer var-name cache (see get_global_buffer_var_names() below)
    HashSet<String> _global_buffer_var_names;
    bool _global_buffer_var_names_computed = false;
    static thread_local Vector<String> import_stack; // Circular import detection

    Ref<DirAccess> current_dir; // For Dir() iteration
    String dir_pattern; 
    bool option_compare_text;

    // Guard against double _Ready in GDExtension lifecycle
    bool ready_executed = false;

    // Suppress Whenever triggers during module-level initialization
    bool whenever_init_suppress = false;

    // Re-entrancy guard: prevent Whenever callbacks from recursively triggering more Whenever checks
    bool whenever_evaluating = false;
    // Nested expression scans must not re-enter while a condition is being evaluated.
    bool whenever_expression_scanning = false;
    int whenever_dispatched = 0;
    static constexpr int WHENEVER_CHAIN_LIMIT = 1000;
    struct PendingWhenever {
        int section_index = -1;
        Vector<String> callbacks;
        int assignment_line = 0;
        String section_name;
    };
    Vector<PendingWhenever> whenever_queue;

    // Set only while the evidence recorder is on, so a fire can name its engine.
    bool evidence_from_bytecode = false;

    // VM State
    VMState vm;
    Vector<Variant> with_stack;
    Vector<int> gosub_return_stack; // GoSub return addresses (statement indices)

    // DATA / READ Support
    Vector<ExpressionNode*> data_segments; 
    Vector<ExpressionNode*> runtime_data_nodes; // Nodes created at execution time (LoadData)
    Vector<Variant> data_flat_cache; // E1: materialized literals (parallel to data_segments)
    Vector<uint8_t> data_flat_valid;
    int data_pointer;
    Dictionary label_to_data_index;
    Dictionary label_to_data_buffer; // label (lower) -> Ref VGMemoryBuffer
    Dictionary label_to_buffer_meta; // label -> Dictionary metadata
    
    // Dynamic Nodes Tracking (for CLS)
    Vector<uint64_t> dynamic_nodes;

    void scan_data_sections(ModuleNode* root);
    void collect_data_from_block(const Vector<Statement*>& block, String &pending_label);
    void build_data_flat_cache();
    bool append_data_from_text(const String& content, const String& source);
    bool load_data_file(const String& path);

    // Data introspection helpers
    int get_section_end(int section_start) const;
    int get_current_section_start() const;
    void clear_data_tape();
    static Variant coerce_to_type(const Variant &val, const String &type_name);
public:
    void draw_canvas_pixel(const Vector2 &p_pos, const Color &p_color);
    // VB6 CInt/CLng rounding: nearest integer, ties to even (2.5 -> 2, 3.5 -> 4, -2.5 -> -2).
    static inline int64_t vb_round_half_even(double d) {
        double f = Math::floor(d);
        double diff = d - f;
        if (diff > 0.5) return (int64_t)f + 1;
        if (diff < 0.5) return (int64_t)f;
        int64_t fi = (int64_t)f;
        return (fi % 2 == 0) ? fi : fi + 1;
    }
    // VB6 display form of a Double: 15 significant digits, E notation
    // below 1E-04 or from 1E+15 ("3", "0.3", "1E+20", "-1.5E-07").
    static String vb_format_double(double d) {
        if (d == 0.0) return String("0");
        if (!Math::is_finite(d)) return String(Variant(d));
        char buf[40];
        snprintf(buf, sizeof(buf), "%.15g", d);
        for (char *p = buf; *p; p++) {
            if (*p == 'e') *p = 'E';
        }
        return String(buf);
    }
    // VB6 implicit string conversion (&, Print, CStr, String targets).
    static String vb_display_string(const Variant &v) {
        switch (v.get_type()) {
            case Variant::STRING: return v;
            case Variant::INT: return String::num_int64((int64_t)v);
            case Variant::FLOAT: return vb_format_double((double)v);
            case Variant::BOOL: return (bool)v ? String("True") : String("False");
            case Variant::NIL: return String();
            default: return String(v);
        }
    }
    // Optional `= {}` / `= []` defaults must not alias across omitted calls.
    static Variant copy_optional_default(const Variant &v) {
        if (v.get_type() == Variant::DICTIONARY) {
            return Dictionary(v).duplicate(true);
        }
        if (v.get_type() == Variant::ARRAY) {
            return Array(v).duplicate(true);
        }
        return v;
    }
    // Reads "&H1F", "&O17" and "&B101" strings the way the tokenizer reads the
    // matching source literals.
    static inline bool vb_parse_radix_string(const String &text, int64_t &r_value) {
        const String s = text.strip_edges();
        if (s.length() < 3 || s[0] != '&') return false;
        int bits = 0;
        switch (s[1]) {
            case 'H': case 'h': bits = 4; break;
            case 'O': case 'o': bits = 3; break;
            case 'B': case 'b': bits = 1; break;
            default: return false;
        }
        int end = s.length();
        if (s[end - 1] == '&' || s[end - 1] == '%') end--; // VB6 type suffix
        if (end <= 2) return false;
        uint64_t value = 0;
        for (int i = 2; i < end; i++) {
            const char32_t c = s[i];
            int digit = -1;
            if (c >= '0' && c <= '9') digit = c - '0';
            else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
            else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
            if (digit < 0 || digit >= (1 << bits)) return false;
            value = (value << bits) | (uint64_t)digit;
        }
        r_value = (int64_t)value;
        return true;
    }
    static inline double vb_to_double(const Variant &v) {
        if (v.get_type() == Variant::STRING) {
            int64_t radix = 0;
            if (vb_parse_radix_string(v, radix)) return (double)radix;
        }
        return (double)v;
    }
    // VB6 CBool: "False", "No", a zero number and an empty string are False.
    static inline bool vb_to_bool(const Variant &v) {
        if (v.get_type() != Variant::STRING) return v.booleanize();
        const String s = String(v).strip_edges();
        if (s.is_empty()) return false;
        if (s.is_valid_int()) return s.to_int() != 0;
        if (s.is_valid_float()) return s.to_float() != 0.0;
        int64_t radix = 0;
        if (vb_parse_radix_string(s, radix)) return radix != 0;
        return s.nocasecmp_to("false") != 0 && s.nocasecmp_to("no") != 0;
    }
    static inline Variant vb_to_integer(const Variant &v) {
        switch (v.get_type()) {
            case Variant::INT: return v;
            case Variant::FLOAT: return Variant(vb_round_half_even((double)v));
            case Variant::BOOL: return Variant((int64_t)((bool)v ? 1 : 0));
            case Variant::STRING: {
                String s = v;
                if (s.is_valid_int()) return Variant((int64_t)s.to_int());
                if (s.is_valid_float()) return Variant(vb_round_half_even(s.to_float()));
                int64_t radix = 0;
                if (vb_parse_radix_string(s, radix)) return Variant(radix);
                return Variant((int64_t)0);
            }
            case Variant::NIL: return Variant((int64_t)0);
            default: return Variant((int64_t)v);
        }
    }
private:

    // Struct/Type system
    Dictionary struct_prototypes;  // Name -> Dictionary(default prototype)
    // Hidden key stored in each struct dictionary instance to track its type
    static constexpr const char* STRUCT_TYPE_KEY_CSTR = "__vg_type__";
    // User Type records are values: a ByVal bind gets its own copy.
    static Variant copy_if_record(const Variant &v) {
        if (v.get_type() == Variant::DICTIONARY) {
            Dictionary d = v;
            if (d.has(STRUCT_TYPE_KEY_CSTR)) {
                return d.duplicate(true);
            }
        }
        return v;
    }
    // Look up a StructDefinition by name from the current script AST
    StructDefinition* find_struct_definition(const String &name) const;
    // Coerce a value for strict struct member assignment; returns coerced value
    // r_member_name (optional) receives the declared spelling of the member.
    Variant coerce_struct_member(const String &struct_type, const String &member_name, const Variant &val, String *r_member_name = nullptr);
    // Case-insensitive read of a user Type member; Nil when absent.
    static Variant record_member_ci(const Dictionary &d, const String &member_name) {
        if (!d.has(STRUCT_TYPE_KEY_CSTR)) return Variant();
        const Array keys = d.keys();
        for (int i = 0; i < keys.size(); i++) {
            if (keys[i].get_type() == Variant::STRING && String(keys[i]).nocasecmp_to(member_name) == 0) {
                return d[keys[i]];
            }
        }
        return Variant();
    }
    
    // Class system storage
    struct FastKeyCacheEntry {
        Variant variant;
        uint32_t hit_count = 0;
        uint32_t last_used = 0;
    };

    static constexpr uint32_t FAST_DICT_CACHE_TRIGGER = 3;
    static constexpr uint32_t FAST_DICT_CACHE_MAX_ENTRIES = 256;

    Dictionary class_registry;       // class_name -> ClassDefinition* (as int64_t)
    Dictionary object_instances;     // object_id -> Dictionary of member values
    int next_object_id = 1;         // For unique object IDs
    int current_object_id = -1;     // object_id of the class instance whose method
                                     // is currently executing (-1 = top-level script
                                     // context). Lets call_internal() resolve bare
                                     // same-class sibling calls (e.g. Write16 calling
                                     // Write8) instead of only ever searching the
                                     // top-level module's Subs. Saved/restored around
                                     // execute_class_method() for re-entrancy.
    Dictionary loaded_libraries;     // lib_name -> handle (as int64_t)
    Dictionary declared_functions;   // function_name -> DeclareStatement* (as int64_t)

    // Project-wide shared registry for "Global Const"/"Global Dim" (v4.4.0).
    // A single Dictionary instance shared (by Godot's ref-counted Dictionary
    // semantics) across every VisualGasicInstance in the process, so a value
    // declared Global in one script is readable by bare name from any other
    // script — no Import required. Values are published at module-init time;
    // there is no write-through for mutable Global Dim (each script's own
    // assignments stay local after that point) — this is by design, scoped
    // to the actual need (shared, effectively-read-only project constants).
    static Dictionary &get_global_scope();
    Dictionary with_events_vars;     // WithEvents variable names → true (v3.5.0)
    void wire_with_events(const String &name, const Variant &old_value, const Variant &new_value);
    bool raise_class_event(const String &event_name, const Array &args);
    bool try_call_base_method(const ExpressionNode *base, const String &method_name, const Array &args, Variant &r_ret);
    const PropertyDefinition *find_module_property(const String &name, PropertyDefinition::PropertyType type) const;
    void restore_caller_scope(Dictionary &saved, Vector<String> shadowed, const Vector<Statement *> &body);
    HashMap<StringName, FastKeyCacheEntry> fast_dict_key_cache;
    uint32_t fast_dict_key_cache_generation = 0;
    StringName fast_dict_last_key_name;
    uint32_t fast_dict_last_key_hits = 0;

	// Sole-owner fast dictionaries are private to each bytecode invocation.
    static constexpr int VGDICT_POOL_MAX = 16;

    // Whenever system tracking
    struct WheneverSection {
        String section_name;
        String variable_name;
        String comparison_operator;
        Variant comparison_value;
        Variant comparison_value2;  // For "Between" operator
        ExpressionNode* condition_expression;  // For complex conditions
        Vector<String> callback_procedures;  // Support multiple callbacks
        Variant last_value;  // For tracking changes
        bool is_active;
        uint64_t last_trigger_time;  // For debouncing
        bool has_fired;              // Debounce starts after the first fire
        uint64_t debounce_ms;       // Minimum time between triggers
        String scope_type;          // "global", "local", "member"
        String scope_context;       // Sub/Function name or Class name
        bool last_condition_result;  // For edge detection on expression conditions and Exceeds/Below
        int declared_line;           // 1-based Whenever source line; 0 when unknown
        
        WheneverSection() : condition_expression(nullptr), is_active(true), last_trigger_time(0), has_fired(false), debounce_ms(0), scope_type("global"), last_condition_result(false), declared_line(0) {}
        
        ~WheneverSection() {
            // Note: condition_expression will be cleaned up by AST, don't delete here
        }
    };
    Vector<WheneverSection> whenever_sections;
    Vector<String> scope_stack;  // Track current scope hierarchy

    // Fast-path flag: when false, bytecode GET_LOCAL/SET_LOCAL skip the
    // variables[] Dictionary sync entirely.  Set to true only when
    // whenever_sections is non-empty (callbacks need the Dictionary).
    bool needs_var_sync = false;

    // Multitasking system
    struct TaskInfo {
        String task_name;
        int64_t task_id;  // Godot WorkerThreadPool task ID
        bool is_completed;
        bool is_background;
        Variant result;
        Vector<Statement*> task_body;
        
        TaskInfo() : task_id(-1), is_completed(false), is_background(true) {}
    };
    Vector<TaskInfo> active_tasks;
    Dictionary task_results; // Task name -> result

    // Per-instance recursive mutex for Lock / Unlock statements.
    // Recursive so Lock inside an already-locked Parallel For body won't deadlock.
    // Used by Parallel For / Task Run / Parallel Section worker threads
    // to protect shared variable access.
    std::recursive_mutex instance_mutex_;
    
    struct CoroutineState {
		int64_t id = 0;
		BytecodeChunk *chunk = nullptr;
		SubDefinition *function = nullptr;
		Vector<Variant> vm_locals;
		Vector<Pair<int, Dictionary>> fast_dictionaries;
		std::vector<Variant> operands;
		std::vector<VMState::BlockScopeFrame> blocks;
		Vector<Pair<int, int>> handlers;
		Vector<Variant> contexts;
		String source_file;
		int error_mode = 0;
		String error_label;
        String function_name;
        Vector<Statement*> remaining_statements;
        int instruction_pointer;
        Dictionary local_variables;
        bool is_awaiting;
        Variant await_result;
        int64_t join_target_id = 0;
        bool join_ready = false;
        Variant join_result;
        
        CoroutineState() : instruction_pointer(0), is_awaiting(false) {}
    };
    Vector<CoroutineState> coroutine_stack;
    // Task handle re-supplied when resuming OP_AWAIT after a frame yield.
    Variant pending_await_handle;

    struct ErrorState {
        enum Mode { NONE, RESUME_NEXT, GOTO_LABEL, EXIT_SUB, EXIT_FOR, EXIT_DO, EXIT_WHILE, EXIT_OSCILLATE, EXIT_CYCLE, EXIT_REPEAT, CONTINUE_FOR, CONTINUE_DO, CONTINUE_WHILE, CONTINUE_OSCILLATE, CONTINUE_CYCLE, CONTINUE_REPEAT };
        Mode mode = NONE;
        String label;
        bool has_error = false;
        String message;
        int code = 0; // Added
        int error_line = 0; // Line number where error occurred (Erl)
        String error_file;  // Source file for error_line (Include-aware)
        // Bytecode IP of the statement that raised, and of the following one.
        // Resume / Resume Next read these. -1 means no handler entry yet.
        int resume_ip = -1;
        int resume_next_ip = -1;
        // AST statement index of the statement that raised. -1 = none.
        int resume_stmt = -1;
    } error_state;

    // Save/restore of error_state around a call.  A full `ErrorState copy =
    // error_state; ... error_state = copy;` is three String copies, three
    // assigns and three destroys through the engine on EVERY call; the
    // Strings are empty on the no-error steady state, so they are captured
    // only when (possibly) set — see vgfast::OptString / str_is_null.
    struct ErrorStateSnapshot {
        ErrorState::Mode mode = ErrorState::NONE;
        bool has_error = false;
        int code = 0;
        int error_line = 0;
        vgfast::OptString label;
        vgfast::OptString message;
        vgfast::OptString error_file;

        void capture(const ErrorState &e) {
            mode = e.mode;
            has_error = e.has_error;
            code = e.code;
            error_line = e.error_line;
            label.save_if_set(e.label);
            message.save_if_set(e.message);
            error_file.save_if_set(e.error_file);
        }
        // Byte-for-byte the same end state as `e = <captured copy>`.
        void restore(ErrorState &e) {
            e.mode = mode;
            e.has_error = has_error;
            e.code = code;
            e.error_line = error_line;
            label.restore_into(e.label);
            message.restore_into(e.message);
            error_file.restore_into(e.error_file);
        }
    };

    // Number of enclosing handlers able to catch an error raised right now:
    // bytecode Try handler stack + AST Try bodies + Await-coroutine Try frames
    // + callers whose On Error mode is active (VB6 propagates callee errors
    // to the caller's handler).  Neither is visible in error_state.mode, so
    // raise_error() consults this to log a caught error as "handled" instead
    // of "[VG Runtime Error]" — which the test runner treats as an abort.
    int active_try_depth = 0;

	struct AstAwaitFrame {
		Vector<Statement *> statements;
		Statement *control = nullptr;
		int index = 0;
		int phase = 0;
		int iterations = 0;
		Variant limit;
		Variant step;
		Array items;
		ErrorState saved_error;
		int saved_suppress = -1;
	};
	struct AstAwaitInfo {
		bool has_await = false;
		Vector<String> locals;
	};
	struct AstCallRecord {
		Variant result;
		bool found = false;
	};
	struct AstCoroutine {
		int64_t id = 0;
		SubDefinition *function = nullptr;
		Vector<AstAwaitFrame> frames;
		Vector<String> local_names;
		Dictionary locals;
		Vector<Variant> contexts;
		ErrorState error;
		Variant awaited;
		String source_file;
		int64_t join_target_id = 0;
		Vector<AstCallRecord> call_record;
		int call_replay_cursor = 0;
		bool replaying_calls = false;
	};
	HashMap<SubDefinition *, AstAwaitInfo> ast_await_info;
	Vector<AstCoroutine> ast_coroutines;
	int64_t next_ast_coroutine_id = 1;
	AstCoroutine *active_ast_coroutine = nullptr;
	bool ast_join_pending = false;
	bool bytecode_coroutine_suspended = false;
	bool await_call_suspended = false;
	bool await_call_must_join = true;
	bool pending_await_from_call = false;
	int64_t last_suspended_coroutine_id = 0;
	int64_t pending_await_join_id = 0;
	struct AwaitJoinWaiter {
		int64_t waiter_id = 0;
		bool waiter_is_ast = false;
	};
	HashMap<int64_t, Vector<AwaitJoinWaiter>> await_join_waiters;
	HashMap<int64_t, Variant> await_completed_results;
	// Godot treats Callables that share an object and method as the same
	// connection even when their binds differ, so overlapping Await of one
	// signal cannot use a unique bound resume per coroutine. One dispatcher
	// connection fans out to every waiter of that source+signal.
	struct AwaitSignalWait {
		uint64_t source_id = 0;
		StringName signal_name;
		Vector<int64_t> bytecode_ids;
		Vector<int64_t> ast_ids;
	};
	Vector<AwaitSignalWait> await_signal_waits;
	bool connect_await_signal(Object *source, const StringName &signal_name, int64_t id, bool is_ast);
	void dispatch_await_signal(int64_t source_id, const StringName &signal_name, const Variant &completed_value = Variant());
	Dictionary gdscript_function_await_results;
	HashMap<int64_t, Ref<VGScriptFunctionState>> gdscript_await_states;
	Variant wrap_external_async_result(const Variant &p_ret);
	const AstAwaitInfo &get_ast_await_info(SubDefinition *function);
	void run_ast_coroutine(AstCoroutine &coroutine);
	bool suspend_ast_coroutine(AstCoroutine &coroutine, const Variant &awaited);
	void resume_ast_coroutine(int64_t id);
	bool suspend_ast_for_join(AstCoroutine &coroutine, int64_t target_id);
	void register_await_join(int64_t target_id, int64_t waiter_id, bool waiter_is_ast);
	void complete_await_coroutine(int64_t id, const Variant &result);
	bool try_replay_ast_call(Variant &r_ret, bool &r_found);
	void record_ast_call(const Variant &p_ret, bool p_found);
	bool ast_coroutine_still_suspended(int64_t id) const;
	Variant ast_function_result(SubDefinition *function) const;

    // Re-entrancy guard for the synthetic _OnError callback.  Set while the
    // user's _OnError handler runs so an error raised inside it is reported
    // directly instead of recursing back into report_unhandled_error().
    bool in_error_handler = false;

    // Re-entrancy guard for signal-dispatched Subs (Bug #3 fix).  When a Sub
    // like Button1_Click calls a synchronous blocking function (e.g.
    // Proc.RunAndCapture), the OS queues input events.  On return Godot flushes
    // the backlog and may fire the same signal again before the first handler
    // completes.  This set tracks which signal Subs are currently executing;
    // a second dispatch of the same sub is silently dropped.
    HashSet<String> _active_signal_subs;
    
    // Debug state for breakpoint support
    struct DebugState {
        int merged_line = 0; // Pre-Include-expansion line (bytecode/AST)
        int current_line = 0;
        String current_file;
        // Identity of current_file for the OP_LINE fast path: which script
        // and which source_files id it was copied from.  -2 = unknown /
        // set from an Import module path (always re-checked).
        const void *current_file_script = nullptr;
        int current_file_id = -2;
        bool debug_paused = false;
        enum StepMode { STEP_NONE, STEP_INTO, STEP_OVER, STEP_OUT } step_mode = STEP_NONE;
        int step_depth = 0;  // For step over/out tracking
    } debug_state;
    
    SubDefinition* current_sub;
    // AST walker: declared-Variant tracking keyed by (sub, lower name) so an
    // untyped variable that currently holds an Integer still accepts 3.7.
    HashMap<String, bool> ast_untyped_decls;
    static String ast_decl_key(const SubDefinition *p_sub, const String &p_name) {
        return String::num_uint64((uint64_t)(uintptr_t)p_sub) + ":" + p_name.to_lower();
    }
    void note_ast_decl(const SubDefinition *p_sub, const String &p_name, const String &p_type) {
        String t = p_type.to_lower();
        ast_untyped_decls[ast_decl_key(p_sub, p_name)] = t.is_empty() || t == "variant" || t == "object";
        ast_class_decls[ast_decl_key(p_sub, p_name)] = p_type;
        ast_string_decls[ast_decl_key(p_sub, p_name)] = t == "string";
    }
    HashMap<String, bool> ast_string_decls;
    HashMap<String, String> ast_class_decls;
    bool ast_decl_is_string(const String &p_name) const {
        const bool *b = ast_string_decls.getptr(ast_decl_key(current_sub, p_name));
        if (!b && current_sub) b = ast_string_decls.getptr(ast_decl_key(nullptr, p_name));
        return b && *b;
    }
    bool ast_decl_is_untyped(const String &p_name) const {
        const bool *b = ast_untyped_decls.getptr(ast_decl_key(current_sub, p_name));
        if (!b && current_sub) b = ast_untyped_decls.getptr(ast_decl_key(nullptr, p_name));
        return b && *b;
    }
    bool ast_decl_is_class(const String &p_name);
    bool ast_decl_is_numeric(const String &p_name) const;
    int jump_target;
    int ast_stmt_index = -1; // top-level statement running in the current Sub (GoSub return point)
    // AST GoTo. A pending jump unwinds statement lists until the label's
    // list, running Finally for each Try/Catch frame it leaves.
    bool goto_active = false;
    int goto_serial = 0;
    int goto_suppress_serial = -1;
    Statement *goto_label_stmt = nullptr;
    Vector<TryStatement *> ast_try_frames;
    Vector<int> ast_try_phases;
    bool vg_goto_pending() const;
    bool vg_goto_adjust(const Vector<Statement *> &vec, int &i);
    bool vg_stmt_contains_label(Statement *stmt, Statement *label) const;
    void vg_ensure_goto_sites(SubDefinition *sub);
    bool vg_begin_ast_goto(const String &label_name, bool missing_is_error);
    // AST Resume / Resume Next: next loop index is resume_land (before i++).
    int resume_land = -1;
    
    Variant call_internal(const String& p_method, const Array& p_args, bool &r_found, const CallResolutionCacheEntry* p_pre_resolved = nullptr, VMState* p_vm = nullptr);
    // Part Z: Variant* fast overload — the hot bytecode OP_CALL path pops args
    // into a C++-stack SBO and calls this directly, skipping the per-call godot
    // Array heap lifecycle.  The Array overload above is a thin forwarding
    // wrapper (copies into a buffer) kept for the cold event/AST-fallback callers.
    Variant call_internal(const String& p_method, const Variant* p_args, int p_arg_count, bool &r_found, const CallResolutionCacheEntry* p_pre_resolved = nullptr, VMState* p_vm = nullptr);
	bool refresh_script_caches();

    // Small helper declarations used by statement execution implementation.
    // `dispatch_builtin_call` dispatches built-in method calls (returns via found flag).
    void dispatch_builtin_call(const String &p_method, const Array &p_args, bool &r_found, Variant *r_ret = nullptr);
    // Hot-path CanvasItem draw builtins (DrawRect, DrawLine, …) — callable with a
    // flat Variant* buffer so bytecode OP_CALL skips Array materialization + cascades.
    bool try_dispatch_draw_call(const String &p_method, const Variant *p_args, int p_arg_count, bool &r_found);
    int classify_draw_kind(const String &p_method) const;
	bool dispatch_native_owner_draw_line(const Variant *p_args, int p_arg_count);
    bool dispatch_draw_kind(int p_kind, const Variant *p_args, int p_arg_count, bool &r_found);
    bool dispatch_draw_rect_f64(double p_x, double p_y, float p_w, float p_h, const Color &p_color, bool p_filled, bool &r_found);
    bool dispatch_draw_line_f64(double p_x1, double p_y1, double p_x2, double p_y2, float p_width, const Color &p_color, bool &r_found);
    bool dispatch_draw_circle_f64(double p_x, double p_y, float p_radius, const Color &p_color, bool &r_found);
    bool dispatch_draw_texture_rect_f64(const Variant &p_texture, double p_x, double p_y, float p_w, float p_h, bool p_tile, bool &r_found);
    void begin_draw_batch();
    void end_draw_batch_flush();
    int64_t run_draw_rect_grid_loop(int64_t p_count, int64_t p_cs, int32_t p_cols, int32_t p_cell,
            float p_w, float p_h, const Color &p_color, bool p_filled, int32_t p_checksum_add);
    int64_t run_draw_line_grid_loop(int64_t p_count, int64_t p_cs, int32_t p_cols, int32_t p_cell,
            float p_x2_off, float p_y2_off, float p_width, const Color &p_color, int32_t p_checksum_add);
    int64_t run_draw_circle_grid_loop(int64_t p_count, int64_t p_cs, int32_t p_cols, int32_t p_cell,
            float p_ox, float p_oy, float p_radius, const Color &p_color, int32_t p_checksum_add);
    int64_t run_draw_texture_rect_grid_loop(int64_t p_count, int64_t p_cs, const String &p_texture_name,
            int32_t p_cols, int32_t p_cell, float p_w, float p_h, bool p_tile, int32_t p_checksum_add);
    int64_t run_draw_polyline_grid_loop(int64_t p_count, int64_t p_cs, int32_t p_cols, int32_t p_cell,
            float p_width, const Color &p_color, int32_t p_checksum_add);
    int64_t run_draw_rect_offset_loop(int64_t p_count, int64_t p_cs, const String &p_offset_name,
            int32_t p_offset_divisor, int32_t p_y_mul, int32_t p_y_mod, int32_t p_cell, float p_w, float p_h,
            const Color &p_color, bool p_filled, int32_t p_checksum_add,
            int64_t &r_loop_index, double &r_x, double &r_y);
    int64_t run_vector_uniform_rect_grid_loop(int64_t p_count, int64_t p_cs, int32_t p_cols, int32_t p_cell,
            float p_w, float p_h, const Color &p_color, bool p_filled, int32_t p_checksum_add);
    CanvasItem *get_draw_canvas_item();
    static void safe_canvas_draw_rect(CanvasItem *ci, const Rect2 &rect, const Color &col, bool filled);
    static void safe_canvas_draw_line(CanvasItem *ci, const Vector2 &from, const Vector2 &to, const Color &col, float width);
    static void safe_canvas_draw_circle(CanvasItem *ci, const Vector2 &pos, float radius, const Color &col);
    void run_canvas_draw_handlers();
    void ensure_canvas_draw_delegate_for_helper_script();
    void release_canvas_draw_delegate_for_helper_script();
    Object *_draw_ci_owner_cache = nullptr;
    CanvasItem *_draw_ci_cache = nullptr;
    int _draw_batch_depth = 0;
    struct VGDrawBatchRect {
        float x = 0, y = 0, w = 0, h = 0;
        Color color;
        bool filled = true;
    };
    struct VGDrawBatchLine {
        float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        Color color;
        float width = 1.0f;
    };
    struct VGDrawBatchCircle {
        float x = 0, y = 0, radius = 0;
        Color color;
    };
    struct VGDrawBatchTexRect {
        Ref<Texture2D> texture;
        float x = 0, y = 0, w = 0, h = 0;
        bool tile = false;
    };
    Vector<VGDrawBatchRect> _draw_batch_rects;
    Vector<VGDrawBatchLine> _draw_batch_lines;
    Vector<VGDrawBatchCircle> _draw_batch_circles;
    Vector<VGDrawBatchTexRect> _draw_batch_tex_rects;

    // Retrieve a variable by name into r_ret. Returns true if found.
    bool get_variable(const String &p_name, Variant &r_ret);
    // Exact key first, then a case-insensitive scan. VB identifiers are
    // case-insensitive, and host get("input") must find Dim input.
    bool declared_variable_key(const String &p_name, String &r_key) const;
    bool static_method_blocks_instance_member(const String &p_name) const;

    void assign_to_target(ExpressionNode* target, Variant val);
    // True when AST ByRef write-back may assign into `target` (mirrors
    // VisualGasicCompiler::emit_byref_writebacks — skip nested calls / temps).
    bool is_byref_writeback_target(ExpressionNode* target);
    // Duplicate an indexed ByRef lvalue and replace dynamic indices with the
    // literals just evaluated. Null when `target` has no dynamic index.
    // Caller owns the returned node. On error the duplicate is already freed.
    ExpressionNode *freeze_byref_lvalue(ExpressionNode *target);
    void assign_variable(const String& name, Variant val);
    void check_whenever_conditions(const String& variable_name, const Variant& new_value);
    void check_expression_conditions();  // For complex expression monitoring
    void enqueue_whenever(const WheneverSection &section, int section_index);
    void dispatch_whenever_callbacks(const Vector<String> &callbacks, const String &section_name, int assignment_line);
    void begin_whenever_outermost(const Vector<String> &callbacks, const String &section_name, int assignment_line);
    void note_whenever_chain_limit(const String &section_name, int assignment_line);
    bool whenever_callback_failed() const;

    void execute_statement(Statement* stmt);
    // Pause on End Sub / End Function / End Property when that line is not a body statement.
    void debug_hit_procedure_end(int line);
    Variant evaluate_expression(ExpressionNode* expr);
    // Internal helper implementations moved out into separate translation units
    Variant _evaluate_expression_impl(ExpressionNode* expr);
    void _execute_statement_impl(Statement* stmt);
    // Chunk compiled without OP_DEBUG_LINE: fill debug_state from its line table.
    void apply_stripped_bytecode_line();
    void raise_error(String msg, int code = 5, const String &source = "");
    void resolve_debug_location(int merged_line);
    int resolve_merged_line_for_source(const String &source_file, int source_line) const;

    // Central handler for an unhandled runtime error surfacing from an event
    // Sub.  Logs the error, fires a synthetic _OnError() callback (if the form
    // defines one) so user code can reset app-level state, and otherwise shows
    // the VB6-style native error dialog.  Called by the dispatchers in call().
    void report_unhandled_error(const String &p_sub_name);
    Variant *get_cached_fast_dict_key(const Variant &key_source);
    Variant *insert_fast_dict_key_entry(const StringName &key_name, const Variant &key_source, uint32_t initial_hits);
    void prune_fast_dict_cache_if_needed();

public:
    VisualGasicInstance(Ref<VisualGasicScript> p_script, Object *p_owner);
    ~VisualGasicInstance();

    // Public helper for other modules (builtins) to evaluate expression nodes
    Variant evaluate_expression_for_builtins(ExpressionNode* expr);
    Variant builtin_create_actor2d(const Array &p_args);
    // Godot integration expr builtins (LoadTexture, CreateSprite, GetDelta, …) — shared by AST + bytecode VM.
    Variant dispatch_expr_compat_call(const String &p_method, const Array &p_args, bool &r_found);
    // JIT host calls into user Subs. Builtins stay on the public builtin dispatcher.
    Variant jit_invoke_call(const String &method, const Array &args, bool &handled);
    // Per JIT call site: the resolved user callee, valid for one instance and
    // script generation. Lets a hot native loop skip draw-name lowering and the
    // name#argc resolution probe, as the VM's OP_CALL site memo does.
    struct JitCallSiteMemo {
        const void *inst = nullptr;
        uint32_t generation = 0;
        bool has_res = false;
        CallResolutionCacheEntry res;
    };
    Variant jit_invoke_user_call(const String &method, const Variant *args, int argc, bool &handled, JitCallSiteMemo &memo);
    Variant jit_byref_capture(const String &name, bool &found) const;
    // True when a ByRef write-back from `param` of the user Sub `name` can
    // only be an Integer (the parameter is declared As Integer / As Long).
    bool jit_byref_param_is_integer(const String &name, const String &param) const;
    bool jit_callee_returns_non_numeric(const String &name, int argc);
    // The module-level Sub a compiled caller may call directly for this
    // (name, argc), resolved exactly as the interpreter's OP_CALL resolves it.
    // False when the call has to stay a host call.
    bool jit_resolve_direct_callee(const String &name, int argc, SubDefinition *&r_func, BytecodeChunk *&r_chunk);
    // Identity for pointer caches the JIT keeps per compiled function.
    uint64_t jit_instance_serial() const { return _instance_serial; }
    bool jit_option_compare_text() const { return option_compare_text; }

    // Full expression evaluation including builtins (for fallback from lightweight evaluator)
    Variant evaluate_expression_full(ExpressionNode* expr);

    // VB6 control/form property aliases (Width, Height, Caption, …) on any Object owner.
    static bool try_read_vb6_property(Object *obj, const String &prop_name, Variant &result);

    // File/Directory helpers exposed for builtins (refined names)
    Variant file_lof(int file_num);
    Variant file_loc(int file_num);
    Variant file_eof(int file_num);
    int file_free(int range);
    Variant file_len(const String &path);
    Variant file_dir(const Array &args);
	void file_kill(const String &path);
    void randomize_seed();
    // Allow builtins to raise runtime errors via instance wrapper
    void raise_runtime_error(const String &p_msg, int p_code = 5, const String &p_source = "");

    /// Draw a cached *Sprite DataToArray tape (for DrawDataSprite builtin).
    int draw_data_sprite(const Array &raw, float x, float y, float scale = 1.0f);

    // Data introspection accessors for builtins
    int get_data_count() const { return data_segments.size(); }
    int get_data_pointer() const { return data_pointer; }
    void set_data_pointer(int p) { data_pointer = p < 0 ? 0 : (p > data_segments.size() ? data_segments.size() : p); }
    int get_data_section_end(int section_start) const { return get_section_end(section_start); }
    int get_data_section_start() const { return get_current_section_start(); }
    const Dictionary &get_label_to_data_index() const { return label_to_data_index; }
    const Dictionary &get_label_to_data_buffer() const { return label_to_data_buffer; }
    const Dictionary &get_label_to_buffer_meta() const { return label_to_buffer_meta; }
    ExpressionNode* get_data_segment_at(int index) const { return (index >= 0 && index < data_segments.size()) ? data_segments[index] : nullptr; }
    Variant get_data_value_at(int index);
    Ref<VGMemoryBuffer> get_data_buffer(const String &label_lower) const;
    int get_labeled_item_count(const String &label_lower) const;
    Variant peek_labeled_data(const String &label_lower, int offset) const;
    Array labeled_data_to_array(const String &label_lower) const;
    bool get_buffer_section_meta(const String &label_lower, Dictionary &r_meta) const;
    String get_data_section_name() const {
        int ptr = data_pointer;
        String found;
        Array keys = label_to_data_index.keys();
        for (int i = 0; i < keys.size(); i++) {
            int idx = (int)label_to_data_index[keys[i]];
            if (idx <= ptr && (found.is_empty() || idx > (int)label_to_data_index[found])) {
                found = keys[i];
            }
        }
        return found;
    }

    // Accessors for builtins module (Err.Clear etc.)
    VgVariables &get_variables() { return variables; }
    const Dictionary &get_builtin_constants() const { return builtin_constants; }
    /// Shared VG global constants (vbGreen, KEY_*, vbYesNo, …) for editor hover / tooling.
    static Variant lookup_builtin_constant(const String &p_name);
    static void publish_shared_builtin_constants(const Dictionary &p_constants);
    Dictionary &get_open_files() { return open_files; }
    int get_error_line() const { return error_state.error_line; }
    String get_error_file() const { return error_state.error_file; }
    Variant call_method_by_name(const String &p_name, const Array &p_args);
	bool try_call_enum_method(const String &p_enum, const String &p_method, const Array &p_args, Variant &r_ret);

    // Immediate Window: parse and execute a single VB statement on this instance
    Dictionary evaluate_immediate(const String &p_code);
    
    void clear_error_state() {
        // Used by Err.Clear (VB6 semantics): resets the Err object's info and the
        // "an error occurred" flag only. It must NOT disable the currently active
        // On Error Resume Next/GoTo handler registration (error_state.mode) —
        // doing so previously caused a subsequent error (e.g. after Err.Clear)
        // to go unhandled even though an On Error handler was still active.
        error_state.has_error = false;
        error_state.message = "";
        error_state.code = 0;
        error_state.error_line = 0;
        error_state.error_file = "";
    }
    
    // Whenever system utilities
    String get_whenever_status() const;
    void clear_whenever_sections();
    int get_active_whenever_count() const;
    void cleanup_scoped_whenever(const String& scope_type, const String& scope_context);
    void enter_scope(const String& scope_name);
    void exit_scope(const String& scope_name);
    
    // Multitasking utilities
    void execute_async_function(AsyncFunctionStatement* async_func);
    Variant execute_await(ExpressionNode* expr);
    void execute_task_run(TaskRunStatement* task);
    void execute_task_wait(TaskWaitStatement* wait_stmt);
    void execute_parallel_for(ParallelForStatement* par_for);
    void execute_parallel_section(ParallelSectionStatement* par_section);
    void update_tasks(); // Check task completion
	void _resume_coroutine(int64_t id = 0);
    static void _task_worker_function(void* user_data);
    static void _parallel_worker_function(void* user_data, uint32_t index);
    static void _pfor_bytecode_worker(void* user_data, uint32_t index);
    static void _task_run_bc_worker(void* user_data);
    
    // Advanced type system utilities
    void execute_pattern_match(PatternMatchStatement* match_stmt);
    bool pattern_matches(Pattern* pattern, const Variant& value, Dictionary& captured_vars);
    AdvancedType* infer_type(const Variant& value);
    bool is_type_compatible(const AdvancedType* expected, const AdvancedType* actual);

    // Separate function so its locals are not part of execute_bytecode's frame.
    // Deep interpreted recursion (SumTo(350)) overflows if they are.
    bool try_jit_bytecode(BytecodeChunk *chunk, SubDefinition *func, Variant &r_ret,
                          int p_ip_start, int p_ip_end,
                          const Vector<Variant> *p_initial_locals,
                          const Variant *p_fast_args, int p_fast_count,
                          VMState *vm, size_t stack_base, int previous_ip);

    bool execute_bytecode(BytecodeChunk* chunk, SubDefinition* func, Variant &r_ret,
                          int p_ip_start = 0, int p_ip_end = -1,
                          const Vector<Variant>* p_initial_locals = nullptr,
                          const Variant* p_fast_args = nullptr, int p_fast_count = 0,
                          VMState* p_vm = nullptr, const CoroutineState *p_resume = nullptr);
    // Lean loop for the VM's simple opcodes, entered from execute_bytecode()'s
    // dispatch; returns the offset of the first instruction it did not
    // execute (see visual_gasic_vm_fastloop.h).
    struct VMFastFrame;
    int vm_fast_run(const VMFastFrame &f, int p_ip);

    bool set(const StringName &p_name, const Variant &p_value);
    bool get(const StringName &p_name, Variant &r_ret);
    // Native Node2D/Node3D/CanvasItem property access. Object::get on a
    // VG-scripted node can return NIL for engine properties (script instance
    // get() shadows ClassDB). Used by OP_GET_MEMBER / Me.global_position.
    bool try_native_node_property_get(Object *obj, const String &member, Variant &out) const;
    bool try_native_node_property_set(Object *obj, const String &member, const Variant &value);
    const GDExtensionPropertyInfo *get_property_list(uint32_t *r_count);
    void free_property_list(const GDExtensionPropertyInfo *p_list, uint32_t p_count);
    Variant::Type get_property_type(const StringName &p_name, bool *r_is_valid);
    bool validate_property(GDExtensionPropertyInfo *p_property);
    
    bool property_can_revert(const StringName &p_name);
    bool property_get_revert(const StringName &p_name, Variant &r_ret);

    Object *get_owner();
    Ref<Script> get_script();
    void on_script_reloaded();
    bool is_placeholder();

    void call(const StringName &p_method, const Variant *const *p_args, GDExtensionInt p_argcount, Variant *r_return, GDExtensionCallError *r_error);
    void notification(int32_t p_what);
    void to_string(GDExtensionBool *r_is_valid, GDExtensionStringPtr r_out);

    // Class Management Methods
    Variant instantiate_class(const String& class_name, const Array& args);
    bool get_object_member(int obj_id, const String& member_name, Variant &r_ret);
    void set_object_member(int obj_id, const String& member_name, const Variant& value);
    // Subscript read/write for Array, Dictionary, VG class instances (int object id),
    // VGMemoryBuffer, VGScriptingDict, and other Object-backed dict-like values.
    bool try_variant_subscript_get(const Variant &base, const Variant &key, Variant &r_out) const;
    bool try_variant_subscript_set(Variant &base, const Variant &key, const Variant &value, Variant &r_updated);
    // Parser emits OP_METHOD_CALL for obj.prop(i). If prop is not a method, index the property.
    bool try_property_index_get(const Variant &base, const String &prop, const Variant &key, Variant &r_out);
    Variant call_object_method(int obj_id, const String& method_name, const Array& args);
    void dispose_resource(const Variant &p_resource);
    // Dispatch obj.Method(args) to a VG Sub/Function on another node's VisualGasicInstance
    // (e.g. Bullet.vg calling enemy.take_hit on an Enemy.vg CharacterBody2D).
    static bool try_call_vg_owner_method(Object *obj, const String &method, const Array &args, Variant &r_ret);
    // _Process/_Ready/_Draw/_PhysicsProcess are swallowed in ScriptInstance::call
    // because Godot emits that call in addition to notification(). A VG
    // obj._Process(delta) must still run the sub. Returns true only when the
    // name is one of those virtuals and a VG instance actually ran it.
    static bool call_vg_engine_virtual(Object *obj, const String &method, const Array &args, Variant &r_ret);
    // canvas.DrawRect must queue — never CanvasItem.draw_rect outside _draw().
    static bool try_vg_vector_canvas_call(Object *obj, const String &method, const Array &args, Variant &r_ret);
    void register_class(ClassDefinition* cls);
    void execute_class_method(ClassDefinition* cls, SubDefinition* method, int obj_id, const Array& args, Variant& r_ret);
    bool is_property_accessor(const String& prop_name, PropertyDefinition::PropertyType& type);
    Variant call_property_get(const String& prop_name, const Array& args);
    void call_property_let(const String& prop_name, const Array& args, const Variant& value);
    void call_property_set(const String& prop_name, const Array& args, const Variant& value);
    
    // Inheritance helpers
    ClassDefinition* get_class_def(const String& class_name);
    void collect_class_hierarchy(ClassDefinition* cls, Vector<ClassDefinition*>& chain);
    SubDefinition* find_method_in_hierarchy(ClassDefinition* cls, const String& method_name, int p_arg_count = -1);
    PropertyDefinition* find_property_in_hierarchy(ClassDefinition* cls, const String& prop_name, PropertyDefinition::PropertyType ptype);
    void init_members_from_hierarchy(ClassDefinition* cls, Dictionary& obj_data);
    
    // FFI/DLL Support
    void* load_library(const String& lib_name);
    void* get_function_address(void* lib_handle, const String& func_name);
    Variant call_ffi_function(DeclareStatement* decl, const Array& args);
    void register_declare(DeclareStatement* decl);
    
    // Debug support methods
    int get_debug_line() const { return debug_state.current_line; }
    String get_debug_file() const { return debug_state.current_file; }
    bool is_debug_paused() const { return debug_state.debug_paused; }
    void set_debug_paused(bool p_paused) { debug_state.debug_paused = p_paused; }
    void set_step_mode(DebugState::StepMode mode) { debug_state.step_mode = mode; }
    DebugState::StepMode get_step_mode() const { return debug_state.step_mode; }
    Dictionary get_debug_locals() const;
    Dictionary get_debug_globals() const;
    bool is_builtin_constant(const String& key) const { return builtin_constants.has(key); }
    SubDefinition* get_current_sub() const { return current_sub; }
    void _send_variables_to_debugger(EngineDebugger* debugger);
    void _send_call_stack_to_debugger(EngineDebugger* debugger);
    
    // Whenever section accessors for debugging
    Array get_debug_whenever_sections() const;
    void set_whenever_section_active(const String& section_name, bool active);

    // Lambda invocation helper (used by builtins for Map/Filter/Reduce etc.)
    Variant invoke_lambda(const Dictionary& lambda_dict, const Array& args);

    // Multi-module: find a Sub/Function across imported modules
    SubDefinition* find_imported_sub(const String& name, int arg_count = -1, String* r_module_name = nullptr);
    void apply_vg_script_bases();
    // True when the current procedure declares a scalar (Dim or parameter, not
    // an array/dictionary/buffer) with this name and a Sub or Function of the
    // same name exists. The procedure's own name is excluded so recursion works.
    bool scalar_decl_hides_procedure(const String &name);
    // True when a Sub/Function of this name exists on this script or an import.
    bool has_procedure(const String &name) const;
    // True when the current procedure declares a parameter or Dim of this name.
    bool current_procedure_declares(const String &name) const;
    // `name(args)` is a procedure call unless the current procedure declares name.
    bool procedure_call_preferred(const String &name) const;
    // Multi-module: find a Sub/Function in a specific imported module
    SubDefinition* find_sub_in_module(const String& module_name, const String& sub_name, int arg_count = -1);
    // Multi-module: get (compiling + caching on first use) the bytecode chunk for
    // entry_point within a specific imported module's own AST, analogous to
    // VisualGasicScript::get_bytecode_for() but scoped to that module.
    BytecodeChunk* get_bytecode_for_import(ImportedModule& mod, const String& entry_point);
    BytecodeChunk* get_bytecode_for_sub(const String& entry_point);
    // Compile every module procedure up front so the first interactive call
    // does not hitch on lazy bytecode compilation.
    void compile_all_procedures();
    // Cross-module MemoryBuffer support (v4.4.0): lazily computed, cached union of
    // every "X = New MemoryBuffer(...)" variable name found across the main
    // script's AST *and* every imported module's AST. A Sub compiled out of one
    // module (e.g. a VIC-II renderer module) may index a MemoryBuffer global that
    // is only ever assigned its identity in a *different* module's Init routine
    // (e.g. a shared memory-map module) — no single module's own AST scan can see
    // that assignment, so the compiler needs this cross-module set handed to it.
    const HashSet<String>& get_global_buffer_var_names();

    static const GDExtensionScriptInstanceInfo3 *get_script_instance_info();
};

// Debug registry for Immediate Window runtime access
// ClassDB type sentinels + static dispatch (VGSystem.GetEnv, ClassDB.Instantiate, …)
String vg_resolve_classdb_alias(const String &p_name);
Variant vg_classdb_type_sentinel(const String &p_name);
// Engine ClassDB static method. r_name is the registered spelling (open, not Open).
bool vg_classdb_find_static_method(const String &p_class, const String &p_method, String &r_name);
// ClassDB static call by VB name. Singletons stay on the instance path.
bool vg_try_classdb_static_only(const String &p_name, const String &p_method, const Array &p_args, Variant &r_ret);
// Vector2.UP, Vector3.AXIS_Y, Basis.IDENTITY, and the other builtin-type constants.
bool vg_try_variant_type_constant(const String &p_type, const String &p_member, Variant &r_out);
// Key.KEY_ESCAPE, HorizontalAlignment.HORIZONTAL_ALIGNMENT_CENTER, Error.FAILED.
bool vg_try_global_enum_constant(const String &p_enum, const String &p_member, Variant &r_out);
// Bare Godot names: KEY_ESCAPE, HORIZONTAL_ALIGNMENT_CENTER, MOUSE_BUTTON_LEFT.
bool vg_try_global_enum_value(const String &p_name, Variant &r_out);
// Native class integer constants, walking parents: Node.NOTIFICATION_READY, Control.PRESET_FULL_RECT.
bool vg_try_classdb_integer_constant(const String &p_class, const String &p_name, Variant &r_out);
// Native ClassDB base for an Inherits clause. VG script paths default to Node.
String vg_native_class_from_inherits(const String &p_inherits_path);
// `As String()` / `As Integer()` typed-array Function returns.
bool vg_typed_array_return_elem(const String &p_return_type, String &r_elem);
Variant vg_coerce_typed_array_return(const Variant &p_value, const String &p_elem_type);
String vg_godot_array_hint_for_elem(const String &p_elem_type);
// Color, Vector2, String, and the other builtin Variant types (not ClassDB classes).
bool vg_is_variant_type_name(const String &p_name);
// ClassDB classes, Variant types, VB aliases (Boolean/Integer/...), and Nothing.
bool vg_is_type_check_name(const String &p_name);
bool vg_value_matches_type(const Variant &p_value, const String &p_type_name);
bool vg_try_classdb_static_method(const String &p_class, const String &p_method, const Array &p_args, Variant &r_ret);

namespace VisualGasicDebug {
    Array get_all_instances();
    VisualGasicInstance* get_instance_by_index(int index);
    String get_debug_registry_info();
    Dictionary get_instance_variables(int index);
    Array get_whenever_sections(int index);
    void set_whenever_active(int index, const String& section_name, bool active);
    void register_instance(VisualGasicInstance* instance);
    void unregister_instance(VisualGasicInstance* instance);
    VisualGasicInstance* get_instance_for_owner(godot::Object *owner);
    void notify_script_reloaded(VisualGasicScript *p_script);
}

#endif // VISUAL_GASIC_INSTANCE_H
