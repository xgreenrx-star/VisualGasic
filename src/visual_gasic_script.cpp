#include "visual_gasic_script.h"
#include "vg_source_map.h"
#include "visual_gasic_language.h"
#include "visual_gasic_instance.h"
#include "visual_gasic_compiler.h"
#include "visual_gasic_optimizer.h"
#include <godot_cpp/godot.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/os.hpp>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

using namespace godot;

namespace {

// VG_KEEP_DEBUG_LINES=1 leaves OP_DEBUG_LINE in the chunk (the pre-WS3 path).
bool vg_keep_debug_lines() {
    static const bool keep = OS::get_singleton()->get_environment("VG_KEEP_DEBUG_LINES") == "1";
    return keep;
}

bool vg_bc_log_fallbacks() {
    static int cached = -1;
    if (cached < 0) {
        cached = OS::get_singleton()->has_environment("VG_BYTECODE_LOG_FALLBACKS") ? 1 : 0;
    }
    return cached == 1;
}

// Differential / soak harness: skip bytecode compile so call_internal uses the
// AST tree-walk path. Set VG_FORCE_AST=1 in the environment before launching Godot.
bool vg_force_ast() {
    return VisualGasicLanguage::vg_is_force_ast();
}

String variant_preview(const Variant &value) {
    String preview = UtilityFunctions::var_to_str(value);
    preview = preview.replace("\n", " ");
    const int64_t max_len = 60;
    if (preview.length() > max_len) {
        preview = preview.substr(0, max_len - 3) + "...";
    }
    return preview;
}

String describe_constant(const BytecodeChunk *chunk, int idx) {
    if (!chunk) {
        return vformat("const[%d]", idx);
    }
    if (idx >= 0 && idx < chunk->constants.size()) {
        return vformat("const[%d]=%s", idx, variant_preview(chunk->constants[idx]));
    }
    return vformat("const[%d]=<out-of-range>", idx);
}

String describe_local_slot(const BytecodeChunk *chunk, int slot) {
    if (!chunk) {
        return vformat("slot[%d]", slot);
    }
    if (slot >= 0 && slot < chunk->local_names.size()) {
        return vformat("slot[%d]=%s", slot, chunk->local_names[slot]);
    }
    return vformat("slot[%d]", slot);
}

String opcode_name(uint8_t op) {
    switch (op) {
#define OP_NAME_CASE(name) case name: return #name
        OP_NAME_CASE(OP_CONSTANT);
        OP_NAME_CASE(OP_CONSTANT_LONG);
        OP_NAME_CASE(OP_POP);
        OP_NAME_CASE(OP_GET_GLOBAL);
        OP_NAME_CASE(OP_SET_GLOBAL);
        OP_NAME_CASE(OP_GET_GLOBAL_BUF8);
        OP_NAME_CASE(OP_SET_GLOBAL_BUF8);
        OP_NAME_CASE(OP_GET_LOCAL);
        OP_NAME_CASE(OP_SET_LOCAL);
        OP_NAME_CASE(OP_ADD);
        OP_NAME_CASE(OP_SUBTRACT);
        OP_NAME_CASE(OP_MULTIPLY);
        OP_NAME_CASE(OP_DIVIDE);
        OP_NAME_CASE(OP_NEGATE);
        OP_NAME_CASE(OP_CONCAT);
        OP_NAME_CASE(OP_MOD);
        OP_NAME_CASE(OP_INT_DIVIDE);
        OP_NAME_CASE(OP_LIKE);
        OP_NAME_CASE(OP_STRING_REPEAT);
        OP_NAME_CASE(OP_STRING_REPEAT_OUTER);
        OP_NAME_CASE(OP_INTEROP_SET_NAME_LEN);
        OP_NAME_CASE(OP_ADD_I64);
        OP_NAME_CASE(OP_ADD_I64_CONST);
        OP_NAME_CASE(OP_SUB_I64);
        OP_NAME_CASE(OP_SUB_I64_CONST);
        OP_NAME_CASE(OP_MUL_I64);
        OP_NAME_CASE(OP_MUL_I64_CONST);
        OP_NAME_CASE(OP_ADD_F64);
        OP_NAME_CASE(OP_SUB_F64);
        OP_NAME_CASE(OP_MUL_F64);
        OP_NAME_CASE(OP_DIV_F64);
        OP_NAME_CASE(OP_ACCUM_I64_MULADD_CONST);
        OP_NAME_CASE(OP_ADD_LOCAL_I64_STACK);
        OP_NAME_CASE(OP_SUB_LOCAL_I64_STACK);
        OP_NAME_CASE(OP_ADD_LOCAL_I64_CONST);
        OP_NAME_CASE(OP_SUB_LOCAL_I64_CONST);
        OP_NAME_CASE(OP_INC_LOCAL_I64);
        OP_NAME_CASE(OP_ADD_LOCAL_F64_STACK);
        OP_NAME_CASE(OP_SUB_LOCAL_F64_STACK);
        OP_NAME_CASE(OP_ADD_LOCAL_F64_CONST);
        OP_NAME_CASE(OP_SUB_LOCAL_F64_CONST);
        OP_NAME_CASE(OP_GET_ARRAY_I64_LOCAL);
        OP_NAME_CASE(OP_SET_ARRAY_I64_LOCAL);
        OP_NAME_CASE(OP_LESS_I64);
        OP_NAME_CASE(OP_PACKED_HP_STATE_TICK);
        OP_NAME_CASE(OP_PACKED_NEAREST_I64);
        OP_NAME_CASE(OP_PACKED_RIBBON_EXPAND_LOCAL);
        OP_NAME_CASE(OP_PACKED_RIBBON_EXPAND_GLOBAL);
        OP_NAME_CASE(OP_CLASS_STATIC_CALL);
        OP_NAME_CASE(OP_RESUME);
        OP_NAME_CASE(OP_RESUME_NEXT);
        OP_NAME_CASE(OP_RESUME_CLEAR);
        OP_NAME_CASE(OP_RETHROW);
        OP_NAME_CASE(OP_COPY_RECORD);
        OP_NAME_CASE(OP_TO_F64);
        OP_NAME_CASE(OP_TO_STR);
        OP_NAME_CASE(OP_GET_LOCAL_AXIS);
        OP_NAME_CASE(OP_SET_LOCAL_AXIS);
        OP_NAME_CASE(OP_ADD_LOCAL_VEC2_CONST);
        OP_NAME_CASE(OP_FOREACH_STEP);
        OP_NAME_CASE(OP_ARITH_SUM);
        OP_NAME_CASE(OP_BRANCH_SUM);
        OP_NAME_CASE(OP_SUM_ARRAY_I64);
        OP_NAME_CASE(OP_SUM_DICT_I64);
        OP_NAME_CASE(OP_ARRAY_FILL_I64_SEQ);
        OP_NAME_CASE(OP_ALLOC_FILL_I64);
        OP_NAME_CASE(OP_ALLOC_FILL_I64_OFFSET);
        OP_NAME_CASE(OP_ALLOC_FILL_REPEAT_I64);
        OP_NAME_CASE(OP_LEN);
        OP_NAME_CASE(OP_EQUAL);
        OP_NAME_CASE(OP_NOT_EQUAL);
        OP_NAME_CASE(OP_EQ_STR_CONST);
        OP_NAME_CASE(OP_GREATER);
        OP_NAME_CASE(OP_LESS);
        OP_NAME_CASE(OP_GREATER_EQUAL);
        OP_NAME_CASE(OP_LESS_EQUAL);
        OP_NAME_CASE(OP_EQUAL_I64);
        OP_NAME_CASE(OP_NOT_EQUAL_I64);
        OP_NAME_CASE(OP_LESS_EQUAL_I64);
        OP_NAME_CASE(OP_NOT);
        OP_NAME_CASE(OP_AND);
        OP_NAME_CASE(OP_OR);
        OP_NAME_CASE(OP_XOR);
        OP_NAME_CASE(OP_JUMP);
        OP_NAME_CASE(OP_JUMP_IF_FALSE);
        OP_NAME_CASE(OP_JUMP_IF_TRUE);
        OP_NAME_CASE(OP_LOOP);
        OP_NAME_CASE(OP_FOR_INC_LE_LOOP);
        OP_NAME_CASE(OP_CALL);
        OP_NAME_CASE(OP_CALL_BUILTIN);
        OP_NAME_CASE(OP_RETURN);
        OP_NAME_CASE(OP_RETURN_VALUE);
        OP_NAME_CASE(OP_PRINT);
        OP_NAME_CASE(OP_DEBUG_PRINT);
        OP_NAME_CASE(OP_DEBUG_LINE);
        OP_NAME_CASE(OP_NEW_ARRAY);
        OP_NAME_CASE(OP_NEW_ARRAY_I64);
        OP_NAME_CASE(OP_NEW_DICT);
        OP_NAME_CASE(OP_GET_ARRAY);
        OP_NAME_CASE(OP_SET_ARRAY);
        OP_NAME_CASE(OP_GET_ARRAY_UNCHECKED);
        OP_NAME_CASE(OP_SET_ARRAY_UNCHECKED);
        OP_NAME_CASE(OP_GET_ARRAY_FAST);
        OP_NAME_CASE(OP_SET_ARRAY_FAST);
        OP_NAME_CASE(OP_GET_ARRAY_FAST_UNCHECKED);
        OP_NAME_CASE(OP_SET_ARRAY_FAST_UNCHECKED);
        OP_NAME_CASE(OP_GET_DICT_FAST);
        OP_NAME_CASE(OP_GET_DICT_CONST);
        OP_NAME_CASE(OP_SET_DICT_FAST);
        OP_NAME_CASE(OP_GET_DICT_TRUSTED);
        OP_NAME_CASE(OP_SET_DICT_TRUSTED);
        OP_NAME_CASE(OP_ARRAY_FILL_I64_OFFSET);
        OP_NAME_CASE(OP_GET_MEMBER);
        OP_NAME_CASE(OP_SET_MEMBER);
        OP_NAME_CASE(OP_NIL);
        OP_NAME_CASE(OP_TRUE);
        OP_NAME_CASE(OP_FALSE);
        OP_NAME_CASE(OP_ABS);
        OP_NAME_CASE(OP_SGN);
        OP_NAME_CASE(OP_REGISTER_WHENEVER);
        OP_NAME_CASE(OP_SUSPEND_WHENEVER);
        OP_NAME_CASE(OP_RESUME_WHENEVER);
        OP_NAME_CASE(OP_RESTORE_DATA);
        OP_NAME_CASE(OP_READ_DATA);
        OP_NAME_CASE(OP_ON_ERROR_RESUME_NEXT);
        OP_NAME_CASE(OP_ON_ERROR_GOTO);
        OP_NAME_CASE(OP_ON_ERROR_GOTO_0);
        OP_NAME_CASE(OP_BYREF_LOAD);
        OP_NAME_CASE(OP_DRAW_RECT);
        OP_NAME_CASE(OP_DRAW_LINE);
        OP_NAME_CASE(OP_DRAW_RECT_F64);
        OP_NAME_CASE(OP_DRAW_LINE_F64);
        OP_NAME_CASE(OP_DRAW_RECT_GRID_IDX);
        OP_NAME_CASE(OP_DRAW_LINE_GRID_IDX);
        OP_NAME_CASE(OP_DRAW_CIRCLE_GRID_IDX);
        OP_NAME_CASE(OP_DRAW_TEXTURE_RECT_GRID_IDX);
        OP_NAME_CASE(OP_DRAW_CIRCLE_F64);
        OP_NAME_CASE(OP_DRAW_TEXTURE_RECT_F64);
        OP_NAME_CASE(OP_DRAW_RECT_GRID_LOOP);
        OP_NAME_CASE(OP_DRAW_LINE_GRID_LOOP);
        OP_NAME_CASE(OP_DRAW_CIRCLE_GRID_LOOP);
        OP_NAME_CASE(OP_DRAW_TEXTURE_RECT_GRID_LOOP);
        OP_NAME_CASE(OP_DRAW_POLYLINE_GRID_LOOP);
        OP_NAME_CASE(OP_DRAW_RECT_OFFSET_LOOP);
        OP_NAME_CASE(OP_VECTOR_UNIFORM_RECT_GRID_LOOP);
        OP_NAME_CASE(OP_POWER);
        OP_NAME_CASE(OP_SHL);
        OP_NAME_CASE(OP_SHR);
        OP_NAME_CASE(OP_SUM_VGDICT_ALL_I64);
        OP_NAME_CASE(OP_SIN);
        OP_NAME_CASE(OP_COS);
        OP_NAME_CASE(OP_SQRT);
        OP_NAME_CASE(OP_TAN);
        OP_NAME_CASE(OP_ATAN2);
        OP_NAME_CASE(OP_FLOOR_F);
        OP_NAME_CASE(OP_CEIL_F);
        OP_NAME_CASE(OP_EXP);
        OP_NAME_CASE(OP_LOG);
        OP_NAME_CASE(OP_SET_DICT_LOCAL);
        OP_NAME_CASE(OP_SET_DICT_GLOBAL);
        OP_NAME_CASE(OP_DICT_HAS_KEY);
        OP_NAME_CASE(OP_DICT_SIZE);
        OP_NAME_CASE(OP_DICT_CLEAR_INPLACE);
        OP_NAME_CASE(OP_DICT_KEYS);
        OP_NAME_CASE(OP_DICT_VALUES);
        OP_NAME_CASE(OP_DICT_ERASE);
        OP_NAME_CASE(OP_NEW_VGDICT);
        OP_NAME_CASE(OP_GET_VGDICT_LOCAL);
        OP_NAME_CASE(OP_SET_VGDICT_LOCAL);
        OP_NAME_CASE(OP_LOAD_DATA);
        OP_NAME_CASE(OP_DATA_FROM_STRING);
        OP_NAME_CASE(OP_CLEAR_DATA);
        OP_NAME_CASE(OP_COERCE_TYPE);
        OP_NAME_CASE(OP_STOP);
        OP_NAME_CASE(OP_IS_CLASS);
        OP_NAME_CASE(OP_METHOD_CALL);
        OP_NAME_CASE(OP_ITER_ARRAY);
        OP_NAME_CASE(OP_DICT_KEYS_CALL);
        OP_NAME_CASE(OP_PUSH_WITH);
        OP_NAME_CASE(OP_POP_WITH);
        OP_NAME_CASE(OP_GET_WITH);
        OP_NAME_CASE(OP_SETUP_TRY);
        OP_NAME_CASE(OP_POP_TRY);
        OP_NAME_CASE(OP_THROW);
        OP_NAME_CASE(OP_DUP);
        OP_NAME_CASE(OP_ARRAY_RESIZE);
        OP_NAME_CASE(OP_NEW_OBJECT);
        OP_NAME_CASE(OP_NEW_PACKED_LITERAL);
        OP_NAME_CASE(OP_PACKED_APPEND_LITERAL);
        OP_NAME_CASE(OP_GET_INDEX_LOCAL);
        OP_NAME_CASE(OP_SET_INDEX_LOCAL);
        OP_NAME_CASE(OP_APPEND_LOCAL);
        OP_NAME_CASE(OP_GET_INDEX_GLOBAL);
        OP_NAME_CASE(OP_SET_INDEX_GLOBAL);
        OP_NAME_CASE(OP_APPEND_GLOBAL);
        OP_NAME_CASE(OP_APPEND_INDEX_LOCAL);
        OP_NAME_CASE(OP_APPEND_INDEX_GLOBAL);
        OP_NAME_CASE(OP_APPEND_SUB_INDEX_LOCAL);
        OP_NAME_CASE(OP_APPEND_SUB_INDEX_GLOBAL);
        OP_NAME_CASE(OP_OPEN_FILE);
        OP_NAME_CASE(OP_CLOSE_FILE);
        OP_NAME_CASE(OP_PRINT_FILE);
        OP_NAME_CASE(OP_WRITE_FILE);
        OP_NAME_CASE(OP_INPUT_FILE);
        OP_NAME_CASE(OP_LINE_INPUT);
        OP_NAME_CASE(OP_GOSUB);
        OP_NAME_CASE(OP_RETURN_GOSUB);
        OP_NAME_CASE(OP_LOCK);
        OP_NAME_CASE(OP_UNLOCK);
        OP_NAME_CASE(OP_PARALLEL_FOR_BEGIN);
        OP_NAME_CASE(OP_PARALLEL_FOR_END);
        OP_NAME_CASE(OP_TASK_RUN_BEGIN);
        OP_NAME_CASE(OP_TASK_RUN_END);
        OP_NAME_CASE(OP_TASK_WAIT);
        OP_NAME_CASE(OP_AWAIT);
        OP_NAME_CASE(OP_RAISE_EVENT);
        OP_NAME_CASE(OP_ADDRESS_OF);
        OP_NAME_CASE(OP_BUF_ALLOC);
        OP_NAME_CASE(OP_BUF_FREE);
        OP_NAME_CASE(OP_BUF_READ8);
        OP_NAME_CASE(OP_BUF_WRITE8);
        OP_NAME_CASE(OP_BUF_READ16);
        OP_NAME_CASE(OP_BUF_WRITE16);
        OP_NAME_CASE(OP_BUF_READ32);
        OP_NAME_CASE(OP_BUF_WRITE32);
        OP_NAME_CASE(OP_BUF_SIZE);
        OP_NAME_CASE(OP_BUF_RESIZE);
        OP_NAME_CASE(OP_HINT_ACCUMULATOR);
        OP_NAME_CASE(OP_HINT_LOOP_COUNTER);
        OP_NAME_CASE(OP_HINT_PURE_CALL);
        OP_NAME_CASE(OP_JUMP_TABLE);
        OP_NAME_CASE(OP_PUSH_SCOPE);
        OP_NAME_CASE(OP_POP_SCOPE);
        OP_NAME_CASE(OP_GET_BLOCK_LOCAL);
        OP_NAME_CASE(OP_SET_BLOCK_LOCAL);
#undef OP_NAME_CASE
        default:
            return vformat("OP_UNKNOWN_%d", (int)op);
    }
}

String describe_jump_target(uint8_t op, const Array &operands, int offset) {
    if (operands.size() < 2) {
        return String();
    }
    int hi = int(operands[0]);
    int lo = int(operands[1]);
    int delta = (hi << 8) | lo;
    int next_ip = offset + 3;
    int target = (op == OP_LOOP) ? (next_ip - delta) : (next_ip + delta);
    return vformat("delta=%d -> %04d", delta, target);
}

String describe_operands(uint8_t op, const Array &operands, const BytecodeChunk *chunk, int offset) {
    // Helper: read a 16-bit LE constant pool index from two consecutive operand bytes
    auto const16 = [&](int byte_offset) -> int {
        if (byte_offset + 1 >= operands.size()) return 0;
        return (int(operands[byte_offset + 1]) << 8) | int(operands[byte_offset]);
    };

    switch (op) {
        case OP_CONSTANT:
        case OP_CONSTANT_LONG:
        case OP_EQ_STR_CONST:
        case OP_GET_DICT_CONST:
            if (operands.size() >= 2) {
                return describe_constant(chunk, const16(0));
            }
            break;
        case OP_GET_GLOBAL:
        case OP_SET_GLOBAL:
        case OP_GET_GLOBAL_BUF8:
        case OP_SET_GLOBAL_BUF8:
            if (operands.size() >= 2) {
                return describe_constant(chunk, const16(0));
            }
            break;
        case OP_GET_LOCAL_AXIS:
        case OP_SET_LOCAL_AXIS:
            if (operands.size() >= 4) {
                static const char *axis_name[] = { "x", "y", "z" };
                const int axis = int(operands[1]);
                const char *an = (axis >= 0 && axis <= 2) ? axis_name[axis] : "?";
                const int skip = (int(operands[2]) << 8) | int(operands[3]);
                return vformat("%s.%s +%d", describe_local_slot(chunk, int(operands[0])), an, skip);
            }
            break;
        case OP_ADD_LOCAL_VEC2_CONST:
            if (operands.size() >= 3) {
                int cidx = (int(operands[2]) << 8) | int(operands[1]);
                return vformat("%s += %s", describe_local_slot(chunk, int(operands[0])), describe_constant(chunk, cidx));
            }
            break;
        case OP_GET_LOCAL:
        case OP_SET_LOCAL:
        case OP_ADD_LOCAL_I64_STACK:
        case OP_SUB_LOCAL_I64_STACK:
        case OP_ADD_LOCAL_F64_STACK:
        case OP_SUB_LOCAL_F64_STACK:
        case OP_INC_LOCAL_I64:
        case OP_GET_ARRAY_I64_LOCAL:
        case OP_SET_ARRAY_I64_LOCAL:
        case OP_GET_INDEX_LOCAL:
        case OP_SET_INDEX_LOCAL:
        case OP_APPEND_LOCAL:
        case OP_BRANCH_SUM:
            if (operands.size() >= 1) {
                return describe_local_slot(chunk, int(operands[0]));
            }
            break;
        case OP_GET_INDEX_GLOBAL:
        case OP_SET_INDEX_GLOBAL:
        case OP_APPEND_GLOBAL:
            if (operands.size() >= 2) {
                return describe_constant(chunk, const16(0));
            }
            break;
        case OP_APPEND_INDEX_LOCAL:
        case OP_APPEND_SUB_INDEX_LOCAL:
            if (operands.size() >= 2) {
                return vformat("%s, %s", describe_local_slot(chunk, int(operands[0])), describe_local_slot(chunk, int(operands[1])));
            }
            break;
        case OP_APPEND_INDEX_GLOBAL:
        case OP_APPEND_SUB_INDEX_GLOBAL:
            if (operands.size() >= 4) {
                return vformat("%s, %s", describe_constant(chunk, const16(0)), describe_constant(chunk, const16(2)));
            }
            break;
        case OP_PACKED_RIBBON_EXPAND_LOCAL:
            if (operands.size() >= 9) {
                return vformat("%s,%s -> %s,%s,%s,%s loop=%s cursor=%s flags=%d",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_local_slot(chunk, int(operands[1])),
                    describe_local_slot(chunk, int(operands[2])),
                    describe_local_slot(chunk, int(operands[3])),
                    describe_local_slot(chunk, int(operands[4])),
                    describe_local_slot(chunk, int(operands[5])),
                    describe_local_slot(chunk, int(operands[6])),
                    int(operands[7]) == 255 ? String("<none>") : describe_local_slot(chunk, int(operands[7])),
                    int(operands[8]));
            }
            break;
        case OP_PACKED_RIBBON_EXPAND_GLOBAL:
            if (operands.size() >= 15) {
                return vformat("%s,%s -> %s,%s,%s,%s loop=%s flags=%d",
                    describe_constant(chunk, const16(0)),
                    describe_constant(chunk, const16(2)),
                    describe_constant(chunk, const16(4)),
                    describe_constant(chunk, const16(6)),
                    describe_constant(chunk, const16(8)),
                    describe_constant(chunk, const16(10)),
                    describe_local_slot(chunk, int(operands[12])),
                    int(operands[14]));
            }
            break;
        case OP_PACKED_HP_STATE_TICK:
            if (operands.size() >= 4) {
                int tag = int(operands[3]);
                String tag_s = (tag == 255) ? String("tag=<none>") : describe_local_slot(chunk, tag);
                return vformat("%s, %s, %s, %s",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_local_slot(chunk, int(operands[1])),
                    describe_local_slot(chunk, int(operands[2])),
                    tag_s);
            }
            break;
        case OP_PACKED_NEAREST_I64:
            if (operands.size() >= 6) {
                return vformat("%s, %s, %s, %s, %s, %s",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_local_slot(chunk, int(operands[1])),
                    describe_local_slot(chunk, int(operands[2])),
                    describe_local_slot(chunk, int(operands[3])),
                    describe_local_slot(chunk, int(operands[4])),
                    describe_local_slot(chunk, int(operands[5])));
            }
            break;
        case OP_FOREACH_STEP:
            if (operands.size() >= 5) {
                int exit_off = (int(operands[3]) << 8) | int(operands[4]);
                return vformat("coll=%s, idx=%s, var=%s, exit=+%d",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_local_slot(chunk, int(operands[1])),
                    describe_local_slot(chunk, int(operands[2])),
                    exit_off);
            }
            break;
        case OP_PACKED_APPEND_LITERAL:
            // [KIND] [RECV_LO] [RECV_HI] [CLASS_LO] [CLASS_HI] [COUNT] [SKIP_HI] [SKIP_LO] [SLOT]*COUNT
            if (operands.size() >= 8) {
                int recv_idx = (int(operands[2]) << 8) | int(operands[1]);
                String recv = int(operands[0]) == 0
                        ? describe_local_slot(chunk, recv_idx)
                        : describe_constant(chunk, recv_idx);
                int count = int(operands[5]);
                int skip = (int(operands[6]) << 8) | int(operands[7]);
                String slots;
                for (int i = 0; i < count && 8 + i < operands.size(); i++) {
                    if (i) slots += ", ";
                    slots += describe_local_slot(chunk, int(operands[8 + i]));
                }
                return vformat("recv=%s, %s, elems=[%s], skip=+%d",
                    recv, describe_constant(chunk, const16(3)), slots, skip);
            }
            break;
        case OP_ADD_LOCAL_I64_CONST:
        case OP_SUB_LOCAL_I64_CONST:
        case OP_ADD_LOCAL_F64_CONST:
        case OP_SUB_LOCAL_F64_CONST:
            // [LOCAL_SLOT] [CONST_LO] [CONST_HI]
            if (operands.size() >= 3) {
                int cidx = (int(operands[2]) << 8) | int(operands[1]);
                return vformat("%s, %s",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_constant(chunk, cidx));
            }
            break;
        case OP_ADD_I64_CONST:
        case OP_SUB_I64_CONST:
        case OP_MUL_I64_CONST:
            if (operands.size() >= 2) {
                return describe_constant(chunk, const16(0));
            }
            break;
        case OP_ARITH_SUM:
            // [K_LO] [K_HI] [C_LO] [C_HI]
            if (operands.size() >= 4) {
                return vformat("k=%s, c=%s",
                    describe_constant(chunk, const16(0)),
                    describe_constant(chunk, const16(2)));
            }
            break;
        case OP_STRING_REPEAT_OUTER:
        case OP_INTEROP_SET_NAME_LEN:
            // [SLOT] [LIT_LO] [LIT_HI]
            if (operands.size() >= 3) {
                int cidx = (int(operands[2]) << 8) | int(operands[1]);
                return vformat("%s, %s",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_constant(chunk, cidx));
            }
            break;
        case OP_JUMP:
        case OP_JUMP_IF_FALSE:
        case OP_JUMP_IF_TRUE:
        case OP_LOOP:
            return describe_jump_target(op, operands, offset);
        case OP_FOR_INC_LE_LOOP:
            if (operands.size() >= 4) {
                int delta = (int(operands[2]) << 8) | int(operands[3]);
                return vformat("%s++ <= %s -> %04d",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_local_slot(chunk, int(operands[1])),
                    offset + 5 - delta);
            }
            break;
        case OP_CALL:
            // [NAME_LO] [NAME_HI] [ARG_COUNT]
            if (operands.size() >= 3) {
                return vformat("%s, argc=%d",
                    describe_constant(chunk, const16(0)),
                    int(operands[2]));
            }
            break;
        case OP_DRAW_RECT:
        case OP_DRAW_LINE:
            if (operands.size() >= 1) {
                return vformat("argc=%d", int(operands[0]));
            }
            break;
        case OP_DRAW_RECT_F64:
            if (operands.size() >= 11) {
                int cidx = (int(operands[8]) << 8) | int(operands[7]);
                return vformat("w=%g, h=%g, %s, filled=%d",
                        *(float *)&operands[0], *(float *)&operands[4],
                        describe_constant(chunk, cidx), int(operands[10]));
            }
            break;
        case OP_DRAW_LINE_F64:
            if (operands.size() >= 6) {
                int cidx = (int(operands[5]) << 8) | int(operands[4]);
                return vformat("width=%g, %s",
                        *(float *)&operands[0], describe_constant(chunk, cidx));
            }
            break;
        case OP_CALL_BUILTIN:
            if (operands.size() >= 2) {
                return vformat("builtin=%d, argc=%d", int(operands[0]), int(operands[1]));
            }
            break;
        case OP_GET_ARRAY:
        case OP_SET_ARRAY:
        case OP_GET_ARRAY_UNCHECKED:
        case OP_SET_ARRAY_UNCHECKED:
        case OP_GET_ARRAY_FAST:
        case OP_SET_ARRAY_FAST:
        case OP_GET_ARRAY_FAST_UNCHECKED:
        case OP_SET_ARRAY_FAST_UNCHECKED:
        case OP_GET_DICT_FAST:
        case OP_SET_DICT_FAST:
        case OP_GET_DICT_TRUSTED:
        case OP_SET_DICT_TRUSTED:
            if (operands.size() >= 1) {
                return vformat("indices=%d", int(operands[0]));
            }
            break;
        case OP_GET_MEMBER:
        case OP_SET_MEMBER:
            if (operands.size() >= 2) {
                return describe_constant(chunk, const16(0));
            }
            break;
        case OP_ALLOC_FILL_REPEAT_I64:
            // [SUM_SLOT] [ARR_SLOT] [TMP_SLOT] [LIT_LO] [LIT_HI] [ITER_SLOT] [SIZE_SLOT]
            if (operands.size() >= 7) {
                int lit_idx = (int(operands[4]) << 8) | int(operands[3]);
                return vformat("sum=%s, arr=%s, tmp=%s, %s, iter=%s, size=%s",
                    describe_local_slot(chunk, int(operands[0])),
                    describe_local_slot(chunk, int(operands[1])),
                    describe_local_slot(chunk, int(operands[2])),
                    describe_constant(chunk, lit_idx),
                    describe_local_slot(chunk, int(operands[5])),
                    describe_local_slot(chunk, int(operands[6])));
            }
            break;
    }
    return String();
}

} // namespace

// External-linkage name lookup for the VM's VG_OPCODE_PROFILE=2 dump.
String vg_opcode_name(uint8_t op) {
    return opcode_name(op);
}

void VisualGasicScript::_bind_methods() {
    ClassDB::bind_method(D_METHOD("debug_dump_bytecode", "entry_point"), &VisualGasicScript::debug_dump_bytecode);
    ClassDB::bind_method(D_METHOD("has_bytecode_for", "entry_point"), &VisualGasicScript::has_bytecode_for);
    ClassDB::bind_method(D_METHOD("has_reload_errors"), &VisualGasicScript::has_reload_errors);
    ClassDB::bind_method(D_METHOD("new"), &VisualGasicScript::vg_new);
    ClassDB::bind_method(D_METHOD("call_static", "method", "args"), &VisualGasicScript::call_static_method, DEFVAL(Array()));
}

VisualGasicScript::~VisualGasicScript() {
    VisualGasicLanguage::unregister_script(this);
    clear_static_owner();
    if (ast_root) {
        delete ast_root;
    }
}

bool VisualGasicScript::_can_instantiate() const {
    // Typically true if the script is valid
    return true; 
}

Variant VisualGasicScript::vg_new() const {
    if (!_can_instantiate() || !_is_valid()) {
        return Variant();
    }
    const StringName base_type = _get_instance_base_type();
    if (base_type == StringName() || !ClassDB::can_instantiate(base_type)) {
        return Variant();
    }
    Object *obj = ClassDB::instantiate(base_type);
    if (!obj) {
        return Variant();
    }
    obj->set_script(Ref<Script>(const_cast<VisualGasicScript *>(this)));
    if (RefCounted *ref_counted = Object::cast_to<RefCounted>(obj)) {
        return Ref<RefCounted>(ref_counted);
    }
    return obj;
}

Ref<Script> VisualGasicScript::_get_base_script() const {
    return base_script;
}

StringName VisualGasicScript::_get_global_name() const {
    // ClassName statement (v4.2.0) — register script globally so it can be
    // used by class_name in other scripts or instantiated from the editor.
    if (ast_root && !ast_root->class_name_vg.is_empty()) {
        return StringName(ast_root->class_name_vg);
    }
    return StringName();
}

VisualGasicScript *VisualGasicScript::get_vg_base_script() const {
    if (base_script.is_null()) {
        return nullptr;
    }
    return Object::cast_to<VisualGasicScript>(base_script.ptr());
}

bool VisualGasicScript::_inherits_script(const Ref<Script> &p_script) const {
    if (p_script.is_null()) {
        return false;
    }
    Ref<Script> current = base_script;
    int guard = 0;
    while (current.is_valid() && guard++ < 32) {
        if (current == p_script) {
            return true;
        }
        current = current->get_base_script();
    }
    return false;
}

StringName VisualGasicScript::_get_instance_base_type() const {
    if (base_script.is_valid()) {
        return base_script->get_instance_base_type();
    }
    if (ast_root && !ast_root->inherits_path.is_empty()) {
        // If it's not a path (doesn't contain / or .), assume native type
        if (ast_root->inherits_path.find("/") == -1 && ast_root->inherits_path.find(".") == -1) {
            return StringName(ast_root->inherits_path);
        }
    }
    return "Node"; // Default
}

void *VisualGasicScript::_instance_create(Object *p_for_object) const {
    VisualGasicInstance *instance = memnew(VisualGasicInstance(Ref<VisualGasicScript>(this), p_for_object));
    return internal::gdextension_interface_script_instance_create3(VisualGasicInstance::get_script_instance_info(), instance);
}

bool VisualGasicScript::_instance_has(Object *p_object) const {
    // This is hard to check without tracking instances. 
    // Usually, strict tracking is needed, but for now we return false or check script attachment.
    // However, the Engine often calls this.
    return false; 
}

bool VisualGasicScript::_has_source_code() const {
    return true;
}

String VisualGasicScript::_get_source_code() const {
    return source_code;
}

#include <godot_cpp/classes/file_access.hpp>

bool VisualGasicScript::resolve_source_location(int merged_line, String &out_file, int &out_line) const {
    return vg_resolve_source_location(source_line_map, get_path(), merged_line, out_file, out_line);
}

int VisualGasicScript::resolve_merged_line(const String &source_file, int source_line) const {
    return vg_resolve_merged_line(source_line_map, source_file, source_line);
}

void VisualGasicScript::_set_source_code(const String &p_code) {
    source_code = p_code;
    
    // Auto-Format
    // Since _set_source_code is called by Editor when typing or saving,
    // we can trigger format here.
    // However, triggering it on every keystroke is bad.
    // Godot Editor usually sets source code on save/focus lost?
    // Actually, TextEdit updates it frequently.
    // Let's only do it if explicitly requested via a Manual Tool or On Save hook.
    // But since we don't have On Save hook easily without editor plugin magic,
    // we will check formatting in the reload() which happens on save.
}

#include <godot_cpp/classes/project_settings.hpp>

Error VisualGasicScript::_reload(bool p_keep_state) {
    // EMERGENCY: Save source immediately for crash debugging
    if (get_path().is_empty() && source_code.length() > 3000) {
        Ref<FileAccess> debug_file = FileAccess::open("/tmp/vg_crash_script.vg", FileAccess::WRITE);
        if (debug_file.is_valid()) {
            debug_file->store_string(source_code);
            debug_file->close();
        }
    }
    
    // Register with language hot reload tracker (idempotent — set insert)
    VisualGasicLanguage::register_script(this);

    // ResourceLoader may re-enter reload() for an already-parsed script resource
    // (e.g. many spawns loading the same .vg). Hot reload uses p_keep_state=true
    // after _set_source_code() and must always re-parse.
    if (ast_root && !p_keep_state && !last_reload_had_error) {
        return OK;
    }
    
    last_reload_had_error = false;
    clear_bytecode_cache();
    // Apply Formatting just before successful reload?
    format_source_code();
    
    // Reload logic: Validate tokens
    String include_host_path = get_path();
    if (include_host_path.is_empty()) {
        include_host_path = include_host_path_hint;
    }
    if (include_host_path.is_empty()) {
        UtilityFunctions::print("[VG] WARNING: Include resolution with empty script path (source length: ",
                source_code.length(), ")");
    }
    VgIncludeResolveResult resolved = vg_resolve_includes_with_map(include_host_path, source_code);
    source_line_map = resolved.line_map;
    rebuild_source_file_index();
    String processed_code = resolved.code;
    Vector<VisualGasicTokenizer::Token> tokens = tokenizer.tokenize(processed_code);
    // Scan ALL tokens for errors (not just the last — error tokens in the middle
    // can cause the parser to enter an invalid state and crash)
    for (int i = 0; i < tokens.size(); i++) {
        if (tokens[i].type == VisualGasicTokenizer::TOKEN_ERROR) {
            String err_msg = tokens[i].value;
            UtilityFunctions::print("Script Reload Error (Token): ", err_msg);
            last_reload_had_error = true;
            return ERR_PARSE_ERROR;
        }
    }
    
    // Re-parse
    // Ensure parser does not try to delete AST-owned nodes from its
    // tracked allocation lists when the script is torn down. Clear
    // the parser trackers first to avoid double-delete in the
    // parser destructor (parser is a member and will be destroyed
    // after this object).
    parser.clear_tracked_nodes();
    const bool had_previous_ast = ast_root != nullptr;
    if (ast_root) delete ast_root;
	method_names_lower.clear();
	static_method_names_lower.clear();
	instance_variable_names_lower.clear();
	clear_static_owner();
	{
		std::lock_guard<std::mutex> lock(has_method_cache_mutex);
		has_method_cache.clear();
	}
    
    String path = get_path();
    if (path.is_empty()) {
        UtilityFunctions::print("[VG] WARNING: Parsing script with empty path, source length: ", source_code.length());
        // Save the problematic script for debugging
        Ref<FileAccess> f = FileAccess::open("/tmp/vg_crash_script.vg", FileAccess::WRITE);
        if (f.is_valid()) {
            f->store_string(source_code);
            f->close();
            UtilityFunctions::print("[VG] Saved crash script to /tmp/vg_crash_script.vg");
        }
    } else if (OS::get_singleton()->has_environment("VG_VERBOSE_INIT")) {
        UtilityFunctions::print("[VG] Parsing: ", path);
    }
    
    if (tokens.is_empty()) {
        UtilityFunctions::print("[VG] ERROR: Empty token list");
        last_reload_had_error = true;
        return ERR_PARSE_ERROR;
    }
    
    ast_root = parser.parse(tokens);
	if (ast_root) {
		for (int i = 0; i < ast_root->subs.size(); i++) {
			method_names_lower.insert(ast_root->subs[i]->name.to_lower());
			if (ast_root->subs[i]->is_static_method) {
				static_method_names_lower.insert(ast_root->subs[i]->name.to_lower());
			}
		}
		for (int i = 0; i < ast_root->variables.size(); i++) {
			if (ast_root->variables[i]) {
				instance_variable_names_lower.insert(ast_root->variables[i]->name.to_lower());
			}
		}
	}
	{
		std::lock_guard<std::mutex> lock(has_method_cache_mutex);
		has_method_cache.clear();
	}
    if (OS::get_singleton()->has_environment("VG_VERBOSE_INIT")) {
        UtilityFunctions::print("[VG] Parse completed, errors: ", parser.errors.size());
    }
    
    if (parser.errors.size() > 0) {
         for (int i = 0; i < parser.errors.size(); i++) {
             String err_file;
             int err_line = parser.errors[i].line;
             resolve_source_location(parser.errors[i].line, err_file, err_line);
             if (!err_file.is_empty()) {
                 UtilityFunctions::print("[VG] Parser Error: ", parser.errors[i].message,
                     " at ", err_file.get_file(), " line ", err_line,
                     " (merged line ", parser.errors[i].line, ")");
             } else {
                 UtilityFunctions::print("[VG] Parser Error: ", parser.errors[i].message, " at line ", parser.errors[i].line);
             }
         }
         // Continue with partially-parsed AST (VB6-style: errors in one Sub
         // should not prevent other Subs from running).  Mark that we had
         // errors so the editor can show them, but do NOT bail out.
         last_reload_had_error = true;
    }
        if (!ast_root) {
           last_reload_had_error = true;
           return ERR_PARSE_ERROR;
        }

    // Handle Inheritance
    base_script.unref();
    if (ast_root && !ast_root->inherits_path.is_empty()) {
        if (ast_root->inherits_path.find("/") != -1 || ast_root->inherits_path.find(".") != -1) {
            // It is a path to a script
            base_script = ResourceLoader::get_singleton()->load(ast_root->inherits_path);
        }
    }
    
    // Scan Labels
    if (ast_root) {
        for(int i=0; i<ast_root->subs.size(); i++) {
            SubDefinition* sub = ast_root->subs[i];
            for(int j=0; j<sub->statements.size(); j++) {
                if (sub->statements[j]->type == STMT_LABEL) {
                    LabelStatement* lbl = (LabelStatement*)sub->statements[j];
                    sub->label_map[lbl->name] = j;
                }
            }
        }
        // Also scan labels inside class methods (Function/Sub bodies declared
        // inside Class ... End Class) — these were previously skipped entirely,
        // so any GoTo/GoSub/Label pair inside a class method always failed with
        // "Label not found" at runtime.
        for(int c=0; c<ast_root->class_defs.size(); c++) {
            ClassDefinition* cls = ast_root->class_defs[c];
            if (!cls) continue;
            for(int i=0; i<cls->methods.size(); i++) {
                SubDefinition* sub = cls->methods[i];
                if (!sub) continue;
                for(int j=0; j<sub->statements.size(); j++) {
                    if (sub->statements[j]->type == STMT_LABEL) {
                        LabelStatement* lbl = (LabelStatement*)sub->statements[j];
                        sub->label_map[lbl->name] = j;
                    }
                }
            }
        }
    }

    // Live instances still hold module state built from the old AST.
    if (had_previous_ast) {
        VisualGasicDebug::notify_script_reloaded(this);
    }
    
    return OK;
}

uint8_t VisualGasicScript::lookup_has_method_flags(const StringName &p_method) const {
	{
		std::lock_guard<std::mutex> lock(has_method_cache_mutex);
		if (const uint8_t *f = has_method_cache.getptr(p_method)) {
			return *f;
		}
	}
	uint8_t flags = 0;
	if (_has_method_uncached(p_method)) {
		flags = 3;
	} else {
		static const char *const debug_hooks[] = {
			"_vg_get_all_variables", "_vg_get_variable", "_vg_set_variable",
			"_vg_get_whenever_sections", "_vg_set_whenever_active",
			"_vg_profiler_enable", "_vg_profiler_get_report", "_vg_profiler_clear",
		};
		const String m = p_method;
		for (const char *h : debug_hooks) {
			if (m == h) {
				flags = 2;
				break;
			}
		}
	}
	std::lock_guard<std::mutex> lock(has_method_cache_mutex);
	has_method_cache.insert(p_method, flags);
	return flags;
}

bool VisualGasicScript::_has_method(const StringName &p_method) const {
	return (lookup_has_method_flags(p_method) & 1) != 0;
}

bool VisualGasicScript::instance_has_method(const StringName &p_method) const {
	return (lookup_has_method_flags(p_method) & 2) != 0;
}

bool VisualGasicScript::_has_method_uncached(const StringName &p_method) const {
    if (ScriptExtension::_has_method(p_method)) {
        return true;
    }
    if (p_method == StringName("_OnSignal")) return true;
    if (p_method == StringName("_OnArraySignal")) return true;
    if (p_method == StringName("_OnGuiInput")) return true;
    if (p_method == StringName("_vg_resume_coroutine")) return true; // Await resume (v4.2.0)
	if (p_method == StringName("_vg_resume_ast")) return true;
	if (p_method == StringName("_vg_dispatch_await")) return true;
    if (!ast_root) return false;
    
    String method_str = String(p_method);
	if (method_names_lower.has(method_str.to_lower())) return true;
    
    // Godot uses snake_case for virtual methods (e.g. "_unhandled_input")
    // while VG subs use PascalCase ("_UnhandledInput").  nocasecmp_to fails
    // for multi-word names because the underscores differ.
    // Convert snake_case → PascalCase and try again.
    auto try_pascal_alias = [&](const String &pascal_cand) -> bool {
        if (pascal_cand == method_str) {
            return false;
        }
		return method_names_lower.has(pascal_cand.to_lower());
    };

    if (method_str.begins_with("_") && method_str.length() >= 2 && method_str.find("_", 1) >= 0) {
        String pascal_name = "_";
        bool cap_next = true;
        for (int i = 1; i < method_str.length(); i++) {
            char32_t c = method_str[i];
            if (c == '_') {
                cap_next = true;
            } else {
                if (cap_next) {
                    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
                    cap_next = false;
                }
                pascal_name += String::chr(c);
            }
        }
        if (try_pascal_alias(pascal_name)) {
            return true;
        }
    }

    // GDScript interop: roll_shop_weapons → RollShopWeapons
    if (method_str.find("_") >= 0) {
        String pascal_name;
        bool cap_next = true;
        for (int i = 0; i < method_str.length(); i++) {
            char32_t c = method_str[i];
            if (c == '_') {
                cap_next = true;
            } else {
                if (cap_next) {
                    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
                    cap_next = false;
                }
                pascal_name += String::chr(c);
            }
        }
        if (try_pascal_alias(pascal_name)) {
            return true;
        }
    }

    VisualGasicScript *base = get_vg_base_script();
    if (base && base != this) {
        return base->_has_method(p_method);
    }
    return false;
}

Dictionary VisualGasicScript::_get_method_info(const StringName &p_method) const {
    const TypedArray<Dictionary> methods = _get_script_method_list();
    const String want = String(p_method);
    for (int i = 0; i < methods.size(); i++) {
        const Dictionary entry = methods[i];
        const String name = String(entry.get("name", ""));
        if (name.nocasecmp_to(want) == 0) {
            return entry;
        }
    }
    return Dictionary();
}

bool VisualGasicScript::_is_tool() const {
    return false;
}

bool VisualGasicScript::_is_valid() const {
    return !last_reload_had_error;
}

ScriptLanguage *VisualGasicScript::_get_language() const {
    return VisualGasicLanguage::get_singleton();
}

bool VisualGasicScript::_has_script_signal(const StringName &p_signal) const {
    const String want = String(p_signal);
    if (ast_root) {
        for (int i = 0; i < ast_root->events.size(); i++) {
            EventDefinition *evt = ast_root->events[i];
            if (evt && evt->name.nocasecmp_to(want) == 0) {
                return true;
            }
        }
    }
    VisualGasicScript *base = get_vg_base_script();
    if (base && base != this) {
        return base->_has_script_signal(p_signal);
    }
    return false;
}

TypedArray<Dictionary> VisualGasicScript::_get_script_signal_list() const {
    TypedArray<Dictionary> signals;
    HashSet<String> seen;
    VisualGasicScript *base = get_vg_base_script();
    if (base && base != this) {
        TypedArray<Dictionary> inherited = base->_get_script_signal_list();
        for (int i = 0; i < inherited.size(); i++) {
            Dictionary entry = inherited[i];
            signals.push_back(entry);
            seen.insert(String(entry.get("name", "")).to_lower());
        }
    }
    if (!ast_root) {
        return signals;
    }

    for (int i = 0; i < ast_root->events.size(); i++) {
        EventDefinition *evt = ast_root->events[i];
        if (!evt) {
            continue;
        }
        if (seen.has(evt->name.to_lower())) {
            continue;
        }
        Dictionary sig;
        sig["name"] = evt->name;

        TypedArray<Dictionary> args;
        for (int j = 0; j < evt->arguments.size(); j++) {
            Dictionary arg;
            arg["name"] = evt->arguments[j];
            arg["type"] = Variant::NIL;
            arg["class_name"] = StringName();
            arg["hint"] = PROPERTY_HINT_NONE;
            arg["hint_string"] = "";
            arg["usage"] = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT;
            args.push_back(arg);
        }
        sig["args"] = args;
        signals.push_back(sig);
        seen.insert(evt->name.to_lower());
    }
    return signals;
}

bool VisualGasicScript::_has_property_default_value(const StringName &p_property) const {
    // Export variables with default values (v4.2.0)
    if (!ast_root) return false;
    for (int i = 0; i < ast_root->variables.size(); i++) {
        VariableDefinition* v = ast_root->variables[i];
        if (v->is_export && v->name == String(p_property) && v->default_value) {
            return true;
        }
    }
    return false;
}

Variant VisualGasicScript::_get_property_default_value(const StringName &p_property) const {
    // Export variables with default values (v4.2.0)
    if (!ast_root) return Variant();
    for (int i = 0; i < ast_root->variables.size(); i++) {
        VariableDefinition* v = ast_root->variables[i];
        if (v->is_export && v->name == String(p_property) && v->default_value) {
            // Evaluate static literal defaults
            if (v->default_value->type == ExpressionNode::LITERAL) {
                LiteralNode* lit = static_cast<LiteralNode*>(v->default_value);
                return lit->value;
            }
        }
    }
    return Variant();
}

void VisualGasicScript::_update_exports() {
}

static String vg_godot_virtual_method_name(const String &vg_name) {
    // Godot Control virtuals use snake_case (_get_drag_data); VG uses _GetDragData.
    if (!vg_name.begins_with("_") || vg_name.length() < 2) {
        return vg_name;
    }
    if (vg_name.find("_", 1) < 0) {
        return vg_name.to_lower();
    }
    String snake = "_";
    for (int i = 1; i < vg_name.length(); i++) {
        char32_t c = vg_name[i];
        if (c >= 'A' && c <= 'Z') {
            if (snake.length() > 1) {
                snake += "_";
            }
            snake += String::chr(c - 'A' + 'a');
        } else {
            snake += String::chr(c);
        }
    }
    return snake;
}

static Variant::Type vg_variant_type_from_vb(const String &p_type) {
    const String t = p_type.to_lower();
    if (t.is_empty() || t == "variant" || t == "sub") {
        return Variant::NIL;
    }
    if (t == "integer" || t == "long" || t == "int" || t == "byte" || t == "int64") {
        return Variant::INT;
    }
    if (t == "single" || t == "double" || t == "float" || t == "currency") {
        return Variant::FLOAT;
    }
    if (t == "string") {
        return Variant::STRING;
    }
    if (t == "boolean" || t == "bool") {
        return Variant::BOOL;
    }
    if (t == "color") {
        return Variant::COLOR;
    }
    if (t == "vector2") {
        return Variant::VECTOR2;
    }
    if (t == "vector2i") {
        return Variant::VECTOR2I;
    }
    if (t == "vector3") {
        return Variant::VECTOR3;
    }
    if (t == "vector3i") {
        return Variant::VECTOR3I;
    }
    if (t == "vector4") {
        return Variant::VECTOR4;
    }
    if (t == "nodepath") {
        return Variant::NODE_PATH;
    }
    if (t == "dictionary") {
        return Variant::DICTIONARY;
    }
    if (t == "array") {
        return Variant::ARRAY;
    }
    if (t == "object") {
        return Variant::OBJECT;
    }
    if (t == "callable") {
        return Variant::CALLABLE;
    }
    if (t == "signal") {
        return Variant::SIGNAL;
    }
    if (t == "packedstringarray") {
        return Variant::PACKED_STRING_ARRAY;
    }
    if (t == "packedint32array") {
        return Variant::PACKED_INT32_ARRAY;
    }
    if (t == "packedfloat32array") {
        return Variant::PACKED_FLOAT32_ARRAY;
    }
    if (t == "packedvector2array") {
        return Variant::PACKED_VECTOR2_ARRAY;
    }
    if (t == "packedbyte_array" || t == "packedbytearray") {
        return Variant::PACKED_BYTE_ARRAY;
    }
    return Variant::NIL;
}

static Dictionary vg_make_property_info(const String &p_name, Variant::Type p_type, int p_usage, bool p_nil_is_variant = false) {
    Dictionary info;
    info["name"] = p_name;
    info["type"] = p_type;
    info["class_name"] = StringName();
    info["hint"] = PROPERTY_HINT_NONE;
    info["hint_string"] = "";
    int usage = p_usage;
    if (p_type == Variant::NIL && p_nil_is_variant) {
        usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
    }
    info["usage"] = usage;
    return info;
}

static Dictionary vg_method_info_from_sub(SubDefinition *p_sub) {
    Dictionary entry;
    entry["name"] = vg_godot_virtual_method_name(p_sub->name);
    TypedArray<Dictionary> args;
    Array default_args;
    bool has_vararg = false;
    for (int i = 0; i < p_sub->parameters.size(); i++) {
        const Parameter &param = p_sub->parameters[i];
        Variant::Type arg_type = param.is_array || param.is_param_array
                ? Variant::ARRAY
                : vg_variant_type_from_vb(param.type_hint);
        args.push_back(vg_make_property_info(param.name, arg_type, PROPERTY_USAGE_DEFAULT, arg_type == Variant::NIL));
        if (param.is_optional) {
            default_args.push_back(VisualGasicInstance::copy_optional_default(param.default_value));
        }
        if (param.is_param_array) {
            has_vararg = true;
        }
    }
    entry["args"] = args;
    entry["default_args"] = default_args;
    int flags = METHOD_FLAG_NORMAL;
    if (p_sub->is_static_method) {
        flags |= METHOD_FLAG_STATIC;
    }
    if (has_vararg) {
        flags |= METHOD_FLAG_VARARG;
    }
    entry["flags"] = flags;
    Variant::Type ret_type = Variant::NIL;
    bool ret_nil_is_variant = false;
    Dictionary ret_info;
    if (p_sub->type == SubDefinition::TYPE_FUNCTION) {
        String typed_elem;
        if (vg_typed_array_return_elem(p_sub->return_type, typed_elem)) {
            ret_type = Variant::ARRAY;
            ret_info = vg_make_property_info("", ret_type, PROPERTY_USAGE_DEFAULT, false);
            const String hint = vg_godot_array_hint_for_elem(typed_elem);
            if (!hint.is_empty()) {
                ret_info["hint"] = PROPERTY_HINT_ARRAY_TYPE;
                ret_info["hint_string"] = hint;
            }
            entry["return"] = ret_info;
            return entry;
        }
        ret_type = vg_variant_type_from_vb(p_sub->return_type);
        ret_nil_is_variant = ret_type == Variant::NIL;
    }
    entry["return"] = vg_make_property_info("", ret_type, PROPERTY_USAGE_DEFAULT, ret_nil_is_variant);
    return entry;
}

static bool vg_script_property_is_visible(const VariableDefinition *p_var) {
    return p_var && (p_var->visibility == VIS_PUBLIC || p_var->visibility == VIS_DIM || p_var->is_export);
}

TypedArray<Dictionary> VisualGasicScript::_get_script_method_list() const {
    TypedArray<Dictionary> methods;
    HashSet<String> seen;
    VisualGasicScript *base = get_vg_base_script();
    if (base && base != this) {
        TypedArray<Dictionary> inherited = base->_get_script_method_list();
        for (int i = 0; i < inherited.size(); i++) {
            Dictionary entry = inherited[i];
            methods.push_back(entry);
            seen.insert(String(entry.get("name", "")).to_lower());
        }
    }
    if (!ast_root) {
        return methods;
    }
    for (int i = 0; i < ast_root->subs.size(); i++) {
        SubDefinition *sub = ast_root->subs[i];
        if (!sub) {
            continue;
        }
        String godot_name = vg_godot_virtual_method_name(sub->name);
        if (seen.has(godot_name.to_lower()) || seen.has(sub->name.to_lower())) {
            // Child override replaces the inherited entry.
            for (int m = 0; m < methods.size(); m++) {
                Dictionary existing = methods[m];
                String existing_name = String(existing.get("name", ""));
                if (existing_name.nocasecmp_to(godot_name) == 0 || existing_name.nocasecmp_to(sub->name) == 0) {
                    methods.remove_at(m);
                    break;
                }
            }
        }
        methods.push_back(vg_method_info_from_sub(sub));
        seen.insert(godot_name.to_lower());
    }
    return methods;
}

TypedArray<Dictionary> VisualGasicScript::_get_script_property_list() const {
    TypedArray<Dictionary> properties;
    VisualGasicScript *base = get_vg_base_script();
    if (base && base != this) {
        properties = base->_get_script_property_list();
    }
    if (!ast_root) return properties;

    for (int i = 0; i < ast_root->variables.size(); i++) {
        VariableDefinition* v = ast_root->variables[i];
        if (vg_script_property_is_visible(v)) {
            int usage = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_SCRIPT_VARIABLE;
            // Export flag (v4.2.0) — expose to Godot Inspector
            if (v->is_export) {
                usage |= PROPERTY_USAGE_EDITOR;
            }
            Variant::Type prop_type = vg_variant_type_from_vb(v->type);
            Dictionary prop = vg_make_property_info(v->name, prop_type, usage, prop_type == Variant::NIL);
            for (int p = 0; p < properties.size(); p++) {
                Dictionary existing = properties[p];
                if (String(existing.get("name", "")).nocasecmp_to(v->name) == 0) {
                    properties.remove_at(p);
                    break;
                }
            }
            properties.push_back(prop);
        }
    }
    return properties;
}

int32_t VisualGasicScript::_get_member_line(const StringName &p_member) const {
    return -1;
}

Dictionary VisualGasicScript::_get_constants() const {
    Dictionary constants;
    if (!ast_root) {
        return constants;
    }
    for (int i = 0; i < ast_root->constants.size(); i++) {
        ConstStatement *c = ast_root->constants[i];
        if (!c) {
            continue;
        }
        Variant value;
        if (get_script_constant(c->name, value)) {
            constants[c->name] = value;
        }
    }
    for (int ei = 0; ei < ast_root->enums.size(); ei++) {
        EnumDefinition *ed = ast_root->enums[ei];
        if (!ed) {
            continue;
        }
        for (int em = 0; em < ed->values.size(); em++) {
            constants[ed->values[em].name] = ed->values[em].value;
        }
    }
    return constants;
}

TypedArray<StringName> VisualGasicScript::_get_members() const {
    TypedArray<StringName> members;
    if (!ast_root) {
        return members;
    }
    for (int i = 0; i < ast_root->constants.size(); i++) {
        if (ast_root->constants[i]) {
            members.push_back(StringName(ast_root->constants[i]->name));
        }
    }
    for (int ei = 0; ei < ast_root->enums.size(); ei++) {
        EnumDefinition *ed = ast_root->enums[ei];
        if (!ed) {
            continue;
        }
        members.push_back(StringName(ed->name));
        for (int em = 0; em < ed->values.size(); em++) {
            members.push_back(StringName(ed->values[em].name));
        }
    }
    for (int i = 0; i < ast_root->subs.size(); i++) {
        if (ast_root->subs[i]) {
            members.push_back(StringName(ast_root->subs[i]->name));
        }
    }
    return members;
}

bool VisualGasicScript::_get(const StringName &p_name, Variant &r_ret) const {
    // GDScript reads class constants as script properties:
    // `preload("res://checklist_view.vg").RESULT_COLORS`.
    return get_script_constant(String(p_name), r_ret);
}

bool VisualGasicScript::_is_placeholder_fallback_enabled() const {
    return last_reload_had_error;
}

Variant VisualGasicScript::_get_rpc_config() const {
    return Variant();
}

bool VisualGasicScript::_has_static_method(const StringName &p_method) const {
    return is_static_method_name(String(p_method));
}

bool VisualGasicScript::is_static_method_name(const String &p_method) const {
    if (static_method_names_lower.has(p_method.to_lower())) {
        return true;
    }
    if (p_method.find("_") >= 0) {
        String pascal_name;
        bool cap_next = true;
        for (int i = 0; i < p_method.length(); i++) {
            char32_t c = p_method[i];
            if (c == '_') {
                cap_next = true;
            } else {
                if (cap_next && c >= 'a' && c <= 'z') {
                    c = c - 'a' + 'A';
                }
                pascal_name += String::chr(c);
                cap_next = false;
            }
        }
        if (static_method_names_lower.has(pascal_name.to_lower())) {
            return true;
        }
    }
    return false;
}

bool VisualGasicScript::is_instance_variable_name(const String &p_name) const {
    if (instance_variable_names_lower.has(p_name.to_lower())) {
        return true;
    }
    VisualGasicScript *base = get_vg_base_script();
    if (base && base != this) {
        return base->is_instance_variable_name(p_name);
    }
    return false;
}

void VisualGasicScript::clear_static_owner() const {
    if (!static_owner_id.is_valid()) {
        return;
    }
    Object *owner = ObjectDB::get_instance(static_owner_id);
    static_owner_id = ObjectID();
    if (!owner) {
        return;
    }
    if (RefCounted *ref_counted = Object::cast_to<RefCounted>(owner)) {
        if (ref_counted->unreference()) {
            memdelete(ref_counted);
        }
        return;
    }
    memdelete(owner);
}

VisualGasicInstance *VisualGasicScript::ensure_static_owner() const {
    Object *owner_obj = static_owner_id.is_valid() ? ObjectDB::get_instance(static_owner_id) : nullptr;
    if (!owner_obj) {
        const StringName base_type = _get_instance_base_type();
        if (base_type == StringName() || !ClassDB::can_instantiate(base_type)) {
            return nullptr;
        }
        owner_obj = ClassDB::instantiate(base_type);
        if (!owner_obj) {
            return nullptr;
        }
        if (RefCounted *ref_counted = Object::cast_to<RefCounted>(owner_obj)) {
            ref_counted->reference();
        }
        owner_obj->set_script(Ref<Script>(const_cast<VisualGasicScript *>(this)));
        static_owner_id = owner_obj->get_instance_id();
    }
    return VisualGasicDebug::get_instance_for_owner(owner_obj);
}

bool VisualGasicScript::get_script_constant(const String &p_name, Variant &r_ret) const {
    if (!ast_root) {
        return false;
    }
    String const_name;
    for (int i = 0; i < ast_root->constants.size(); i++) {
        ConstStatement *c = ast_root->constants[i];
        if (c && c->name.nocasecmp_to(p_name) == 0) {
            const_name = c->name;
            break;
        }
    }
    if (const_name.is_empty()) {
        for (int ei = 0; ei < ast_root->enums.size(); ei++) {
            EnumDefinition *ed = ast_root->enums[ei];
            if (!ed) {
                continue;
            }
            for (int em = 0; em < ed->values.size(); em++) {
                if (ed->values[em].name.nocasecmp_to(p_name) == 0) {
                    r_ret = ed->values[em].value;
                    return true;
                }
            }
        }
        return false;
    }
    VisualGasicInstance *instance = ensure_static_owner();
    if (instance && instance->get_variable(const_name, r_ret)) {
        return true;
    }
    return false;
}

Variant VisualGasicScript::call_static_method(const String &p_method, const Array &p_args) const {
    if (!is_static_method_name(p_method) || !_is_valid()) {
        return Variant();
    }
    VisualGasicInstance *instance = ensure_static_owner();
    if (!instance) {
        return Variant();
    }
    bool found = false;
    Variant result = instance->call_internal(p_method, p_args, found);
    if (!found) {
        String pascal = p_method;
        if (p_method.find("_") >= 0) {
            pascal = String();
            bool cap_next = true;
            for (int i = 0; i < p_method.length(); i++) {
                char32_t c = p_method[i];
                if (c == '_') {
                    cap_next = true;
                } else {
                    if (cap_next && c >= 'a' && c <= 'z') {
                        c = c - 'a' + 'A';
                    }
                    pascal += String::chr(c);
                    cap_next = false;
                }
            }
            result = instance->call_internal(pascal, p_args, found);
        }
    }
    return found ? result : Variant();
}

TypedArray<Dictionary> VisualGasicScript::_get_documentation() const {
    return TypedArray<Dictionary>();
}

void VisualGasicScript::rebuild_source_file_index() {
    source_line_file_ids.clear();
    source_files.clear();
    source_line_file_ids.resize(source_line_map.size());
    int last_id = -1;
    for (int i = 0; i < source_line_map.size(); i++) {
        const String &file = source_line_map[i].file;
        // Runs of consecutive lines share a file, so check the previous id
        // before scanning the (tiny) distinct-file list.
        if (last_id < 0 || source_files[last_id] != file) {
            last_id = -1;
            for (int f = 0; f < source_files.size(); f++) {
                if (source_files[f] == file) { last_id = f; break; }
            }
            if (last_id < 0) {
                source_files.push_back(file);
                last_id = source_files.size() - 1;
            }
        }
        source_line_file_ids.write[i] = last_id;
    }
}

void VisualGasicScript::clear_bytecode_cache() {
    bytecode.code.clear();
    bytecode.constants.clear();
    bytecode.lines.clear();
    bytecode.local_names.clear();
    bytecode.local_types.clear();
    bytecode.local_count = 0;
    bytecode_cache.clear();
    has_bytecode = false;
    bytecode_generation++;
}

BytecodeChunk *VisualGasicScript::get_bytecode_for(const String &entry_point, const HashSet<String>* extra_buffer_vars, const Vector<ModuleNode*>* import_modules) {
    if (!ast_root || entry_point.is_empty()) {
        return nullptr;
    }

    // Force AST tree-walk for differential testing (see scripts/run_ast_bytecode_diff.sh).
    if (vg_force_ast()) {
        return nullptr;
    }

    String key = entry_point.to_lower();
    CompiledEntry *rebuild = nullptr;
    for (CompiledEntry &entry : bytecode_cache) {
        if (entry.name_lower == key) {
            // Return nullptr for entries that previously failed compilation
            if (entry.compile_failed) {
                return nullptr;
            }
            // Compiled with the line markers removed, and a debugger or a step
            // trace has since attached. Compile this body again, into the same
            // cache node, so breakpoints and stepping see OP_DEBUG_LINE.
            if (!entry.chunk.has_debug_lines && VisualGasicLanguage::is_debug_hook_active()) {
                rebuild = &entry;
                break;
            }
            return &entry.chunk;
        }
    }

    VisualGasicCompiler compiler;
    if (import_modules) {
        compiler.import_modules = *import_modules;
    }
    BytecodeChunk compiled_chunk;
    compiled_chunk.code.clear();
    compiled_chunk.constants.clear();
    compiled_chunk.lines.clear();
    compiled_chunk.local_names.clear();
    compiled_chunk.local_types.clear();
    compiled_chunk.local_count = 0;

    if (!compiler.compile(ast_root, entry_point, &compiled_chunk, extra_buffer_vars)) {
        // Bytecode compilation failed - this is expected for some constructs
        // (e.g., method calls on objects). AST interpreter will handle it.
        // Cache the failure to avoid re-compiling on every call.
        if (vg_bc_log_fallbacks()) {
            UtilityFunctions::print("[VG-BC] FALLBACK to AST: ", entry_point);
        }
        CompiledEntry fail_entry;
        fail_entry.original_name = entry_point;
        fail_entry.name_lower = key;
        fail_entry.compile_failed = true;
        bytecode_cache.push_back(fail_entry);
        return nullptr;
    }

    // Run the bytecode peephole optimizer (v2.4.1). Line markers stay only
    // while a debugger hook is attached; the per-byte line table does not move.
    VisualGasicOptimizer::optimize(&compiled_chunk,
            !vg_keep_debug_lines() && !VisualGasicLanguage::is_debug_hook_active());

    if (rebuild) {
        rebuild->chunk = compiled_chunk;
        bytecode = compiled_chunk;
        has_bytecode = true;
        return &rebuild->chunk;
    }

    CompiledEntry entry;
    entry.original_name = entry_point;
    entry.name_lower = key;
    entry.chunk = compiled_chunk;
    bytecode_cache.push_back(entry);

    bytecode = compiled_chunk;
    has_bytecode = true;

    return &bytecode_cache.back().chunk;
}

bool VisualGasicScript::has_bytecode_for(const String &entry_point) const {
    if (entry_point.is_empty()) {
        return false;
    }
    const String key = entry_point.to_lower();
    for (const CompiledEntry &entry : bytecode_cache) {
        if (entry.name_lower == key) {
            return !entry.compile_failed;
        }
    }
    return false;
}

Dictionary VisualGasicScript::debug_dump_bytecode(const String &entry_point) {
    Dictionary info;
    BytecodeChunk *chunk = get_bytecode_for(entry_point);
    if (!chunk) {
        info["error"] = "No bytecode available";
        return info;
    }

    info["entry_point"] = entry_point;

    PackedByteArray code_bytes;
    code_bytes.resize(chunk->code.size());
    for (int i = 0; i < chunk->code.size(); i++) {
        code_bytes.set(i, chunk->code[i]);
    }
    info["code"] = code_bytes;

    PackedInt32Array line_info;
    line_info.resize(chunk->lines.size());
    for (int i = 0; i < chunk->lines.size(); i++) {
        line_info.set(i, chunk->lines[i]);
    }
    info["lines"] = line_info;

    PackedStringArray local_names;
    local_names.resize(chunk->local_names.size());
    for (int i = 0; i < chunk->local_names.size(); i++) {
        local_names.set(i, chunk->local_names[i]);
    }
    info["local_names"] = local_names;

    PackedByteArray local_types;
    local_types.resize(chunk->local_types.size());
    for (int i = 0; i < chunk->local_types.size(); i++) {
        local_types.set(i, chunk->local_types[i]);
    }
    info["local_types"] = local_types;
    info["local_count"] = chunk->local_count;

    Array constants;
    constants.resize(chunk->constants.size());
    for (int i = 0; i < chunk->constants.size(); i++) {
        constants[i] = chunk->constants[i];
    }
    info["constants"] = constants;

    Array instructions;
    int ip = 0;
    while (ip < chunk->code.size()) {
        uint8_t op = chunk->code[ip];
        Dictionary inst;
        inst["offset"] = ip;
        inst["opcode"] = op;
        inst["name"] = opcode_name(op);
        int line_number = (ip < chunk->lines.size()) ? chunk->lines[ip] : -1;
        inst["line"] = line_number;

        int operand_len = VisualGasicOptimizer::instruction_size(chunk->code, ip) - 1;
        Array operands;
        for (int i = 0; i < operand_len && (ip + 1 + i) < chunk->code.size(); i++) {
            operands.push_back((int)chunk->code[ip + 1 + i]);
        }
        inst["operands"] = operands;
        inst["detail"] = describe_operands(op, operands, chunk, ip);
        instructions.push_back(inst);

        ip += 1 + operand_len;
    }

    info["instructions"] = instructions;
    return info;
}
