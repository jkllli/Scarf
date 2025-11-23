#include "micro_code.h"
#include <unordered_map>
#include <string_view>
namespace amber
{
static std::unordered_map<MicroOp, std::string_view> op2str = {
    { MicroOp::META, "meta" },
    { MicroOp::NOP, "nop" },
    { MicroOp::G_COPY, "g_mov" },
    { MicroOp::G_LOAD, "g_ldr" },
    { MicroOp::G_STORE, "g_str" },
    { MicroOp::BRANCH, "b" },
    { MicroOp::CBRANCH, "cb" },
    { MicroOp::CALL, "call" },
    { MicroOp::TRAP, "trap" },
    { MicroOp::G_EQUAL, "g_eq" },
    { MicroOp::G_NEQUAL, "g_neq" },
    { MicroOp::INT_SLESS, "int_slt" },
    { MicroOp::INT_LESS, "int_lt" },
    { MicroOp::INT_SLESSEQUAL, "int_sleq" },
    { MicroOp::INT_LESSEQUAL, "int_leq" },
    { MicroOp::INT_ADD, "int_add" },
    { MicroOp::INT_SUB, "int_sub" },
    { MicroOp::INT_CARRY, "int_carry" },
    { MicroOp::INT_ADDOVERFLOW, "int_addov" },
    { MicroOp::INT_SUBOVERFLOW, "int_subov" },
    { MicroOp::INT_MUL, "int_mul" },
    { MicroOp::INT_DIV, "int_div" },
    { MicroOp::INT_SDIV, "int_sdiv" },
    { MicroOp::INT_REM, "int_rem" },
    { MicroOp::INT_SREM, "int_srem" },
    { MicroOp::INT_NEG, "int_neg" },
    { MicroOp::INT_ZEXT, "int_zext" },
    { MicroOp::INT_SEXT, "int_sext" },
    { MicroOp::G_NEG, "g_neg" },
    { MicroOp::G_AND, "g_and" },
    { MicroOp::G_OR, "g_or" },
    { MicroOp::G_XOR, "g_xor" },
    { MicroOp::G_LSL, "g_lsl" },
    { MicroOp::G_LSR, "g_lsr" },
    { MicroOp::G_ASR, "g_asr" },
    { MicroOp::G_CONCAT, "g_concat" },
    { MicroOp::G_SUBPART, "g_subpart" },
    { MicroOp::BOOL_NOT, "b_not" },
    { MicroOp::BOOL_AND, "b_and" },
    { MicroOp::BOOL_OR, "b_or" },
    { MicroOp::BOOL_XOR, "b_xor" }
};
auto operator<<(std::ostream &os, const MicroCode &c) -> std::ostream &
{
    os << op2str[c.op] << ' ';
    switch (c.op)
    {
    case MicroOp::META:
    case MicroOp::NOP: break;
    case MicroOp::BRANCH:
    case MicroOp::CALL:
    case MicroOp::TRAP: os << *c.operands[0]; break;
    case MicroOp::G_COPY:
    case MicroOp::G_LOAD:
    case MicroOp::G_STORE:
    case MicroOp::INT_NEG:
    case MicroOp::INT_ZEXT:
    case MicroOp::INT_SEXT:
    case MicroOp::G_NEG:
    case MicroOp::BOOL_NOT: os << *c.operands[0] << ", " << *c.operands[1]; break;
    case MicroOp::CBRANCH:
    case MicroOp::G_EQUAL:
    case MicroOp::G_NEQUAL:
    case MicroOp::INT_SLESS:
    case MicroOp::INT_LESS:
    case MicroOp::INT_SLESSEQUAL:
    case MicroOp::INT_LESSEQUAL:
    case MicroOp::INT_ADD:
    case MicroOp::INT_SUB:
    case MicroOp::INT_CARRY:
    case MicroOp::INT_ADDOVERFLOW:
    case MicroOp::INT_SUBOVERFLOW:
    case MicroOp::INT_MUL:
    case MicroOp::INT_DIV:
    case MicroOp::INT_SDIV:
    case MicroOp::INT_REM:
    case MicroOp::INT_SREM:
    case MicroOp::G_AND:
    case MicroOp::G_OR:
    case MicroOp::G_XOR:
    case MicroOp::G_LSL:
    case MicroOp::G_LSR:
    case MicroOp::G_ASR:
    case MicroOp::G_CONCAT:
    case MicroOp::BOOL_AND:
    case MicroOp::BOOL_OR:
    case MicroOp::BOOL_XOR:
        os << *c.operands[0] << ", " << *c.operands[1] << ", " << *c.operands[2];
        break;
    case MicroOp::G_SUBPART:
        os << *c.operands[0] << ", " << *c.operands[1] << ", " << *c.operands[2]
           << ", " << *c.operands[3];
        break;
    }
    return os;
}
}  // namespace amber