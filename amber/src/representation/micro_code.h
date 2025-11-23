#ifndef AMBER_ANALYSIS_MICRO_CODE_H
#define AMBER_ANALYSIS_MICRO_CODE_H

#include <vector>
#include "abstract_location.h"

namespace amber
{
/*
    Micro code:
    1. operands are only bit sequence, no type info associated
    2. Op encode the way to interpret the bit sequence of operands
    3. micro code is the same endianness as the host, 2-complement
*/
enum class MicroOp
{
    // META: architecture specific operation which we can't model
    META,
    // NOP: do nothing
    NOP,
    // data transfer operation
    // G_COPY: OPR0 = OPR1, TYPE: OPR0:INT, OPR1:INT, WIDTH: OPR0=OPR1=ANY
    G_COPY,
    // G_LOAD: OPR0 = *OPR1, TYPE: OPR0:INT, OPR1:ADDR, WIDTH: OPR0:ANY, OPR1:ADDR-WIDTH
    G_LOAD,
    // G_STORE: *OPR1 = OPR0, TYPE: OPR0:INT, OPR1:ADDR, WIDTH: OPR0:ANY, OPR1:ADDR-WIDTH
    G_STORE,
    // jump operation
    // BRANCH: GOTO OPR0, TYPE: OPR0:ADDR, WIDTH: OPR0:ADDR-WIDTH, the target can be Register(indirect), Constant(direct), IntraInstructionLabel(direct in instruction)
    BRANCH,
    // CBRANCH: IF OPR0 GOTO OPR1 ELSE GOTO OPR2, TYPE: OPR1:ADDR,OPR2:ADDR, OPR0:BOOL WIDTH: OPR1,OPR2:ADDR-WIDTH, the target can be Constant(direct), IntraInstructionLabel(direct in instruction)
    CBRANCH,
    // CALL: GOTO OPR0, TYPE: OPR0:ADDR, WIDTH: OPR0:ADDR-WIDTH, the target can be Register(indirect), Constant(direct)
    CALL,
    // TRAP: HANDLE OPR0, TYPE: OPR0:INT, WIDTH: OPR0:ANY, the target is the handler of opr0
    TRAP,
    // integer operations
    // G_EQUAL: OPR0 = OPR1 == OPR2, TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    G_EQUAL,
    // G_NEQUAL: OPR0 = OPR1 != OPR2, TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    G_NEQUAL,
    // INT_SLESS: OPR0 = OPR1 <(SIGNED) OPR2, TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_SLESS,
    // INT_LESS: OPR0 = OPR1 <(UNSIGNED) OPR2, TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_LESS,
    // INT_SLESSEQUAL: OPR0 = OPR1 <=(SIGNED) OPR2, TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_SLESSEQUAL,
    // INT_LESSEQUAL: OPR0 = OPR1 <=(UNSIGNED) OPR2, TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_LESSEQUAL,
    // INT_ADD: OPR0 = OPR1 + OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_ADD,
    // INT_SUB: OPR0 = OPR1 - OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_SUB,
    // INT_CARRY: OPR0 = carry(OPR1,OPR2), TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_CARRY,  // true if there is an overflow on an unsigned addition (can't represent a+b)
    // INT_ADDOVERFLOW: OPR0 = add_overflow(OPR1,OPR2), TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_ADDOVERFLOW,  // true if there is an overflow on an signed addition (P+P=N, N+N=P)
    // INT_SUBOVERFLOW: OPR0 = sub_overflow(OPR1,OPR2), TYPE: OPR0:BOOL, OPR1:INT, OPR2:INT WIDTH: OPR1=OPR2=ANY
    INT_SUBOVERFLOW,  // true if there is an overflow on an signed subtraction (N-P=P, P-N=N)
    // INT_MUL: OPR0 = OPR1 * OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_MUL,
    // INT_DIV: OPR0 = OPR1 / OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_DIV,
    // INT_SDIV: OPR0 = OPR1 /(signed) OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_SDIV,
    // INT_REM: OPR0 = OPR1 % OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_REM,
    // INT_SREM: OPR0 = OPR1 %(signed) OPR2, TYPE: OPR0:INT, OPR1:INT, OPR2:INT WIDTH: OPR0=OPR1=OPR2=ANY
    INT_SREM,
    // INT_NEG: OPR0 = -OPR1, TYPE: OPR0:INT, OPR1:INT WIDTH: OPR0=OPR1=ANY
    INT_NEG,
    // INT_ZEXT: OPR0 = (zero-extended)OPR1, TYPE: OPR0:INT, OPR1:INT WIDTH: OPR0>OPR1=ANY
    INT_ZEXT,
    // INT_SEXT: OPR0 = (sign-extended))OPR1, TYPE: OPR0:INT, OPR1:INT WIDTH: OPR0>OPR1=ANY
    INT_SEXT,
    // bit operations
    // G_NEG: OPR0 = ~OPR1, TYPE: OPR0:BITS, OPR1:BITS WIDTH: OPR0=OPR1=ANY
    G_NEG,
    // G_AND: OPR0 = OPR1 & OPR2, TYPE: OPR0:BITS, OPR1:BITS, OPR2:BITS WIDTH: OPR0=OPR1=OPR2=ANY
    G_AND,
    // G_OR: OPR0 = OPR1 | OPR2, TYPE: OPR0:BITS, OPR1:BITS, OPR2:BITS WIDTH: OPR0=OPR1=OPR2=ANY
    G_OR,
    // G_XOR: OPR0 = OPR1 ^ OPR2, TYPE: OPR0:BITS, OPR1:BITS, OPR2:BITS WIDTH: OPR0=OPR1=OPR2=ANY
    G_XOR,
    // G_LSL: OPR0 = OPR1 << OPR2, TYPE: OPR0:BITS, OPR1:BITS, OPR2:INT WIDTH: OPR0=OPR1:ANY, OPR2=ANY
    G_LSL,
    // G_LSR: OPR0 = OPR1 >> OPR2, TYPE: OPR0:BITS, OPR1:BITS, OPR2:INT WIDTH: OPR0=OPR1:ANY, OPR2=ANY
    G_LSR,
    // G_ASR: OPR0 = OPR1 >>(SIGNED) OPR2, TYPE: OPR0:BITS, OPR1:BITS, OPR2:INT WIDTH: OPR0=OPR1:ANY, OPR2=ANY
    G_ASR,
    // G_CONCAT: OPR0 = OPR1(as high bits) concat OPR2(as low bits), TYPE: OPR0:BITS, OPR1:BITS, OPR2:INT WIDTH: OPR0=OPR1+OPR2, OPR1: ANY, OPR2=ANY
    G_CONCAT,
    // G_SUBPART: OPR0 = OPR1[OPR2:OPR3], TYPE: OPR0:BITS, OPR1:BITS, OPR2:INT(CONSTANT), OPR3:INT(CONSTANT) WIDTH: OPR0<=OPR1-value(OPR2), OPR1:ANY, OPR2:ANY, OPR3:ANY
    G_SUBPART,
    // logic operations
    // SEMA: OPR0 = !OPR1, TYPE: OPR0:BOOL, OPR1:BOOL
    BOOL_NOT,
    // SEMA: OPR0 = OPR1 && OPR2, TYPE: OPR0:BOOL, OPR1:BOOL, OPR2:BOOL
    BOOL_AND,
    // SEMA: OPR0 = OPR1 || OPR2, TYPE: OPR0:BOOL, OPR1:BOOL, OPR2:BOOL
    BOOL_OR,
    // SEMA: OPR0 = OPR1 ^ OPR2, TYPE: OPR0:BOOL, OPR1:BOOL, OPR2:BOOL
    BOOL_XOR,
    // TODO FLOAT
};
class Instruction;
class MicroCode
{
  public:
    MicroCode(Instruction *i, MicroOp op_ = MicroOp::META) : instr(i), op(op_)
    {}
    MicroCode(Instruction *i, MicroOp op_, AbstractLocation *o0)
        : instr(i), op(op_), operands{ o0 }
    {}
    MicroCode(Instruction *i,
              MicroOp op_,
              AbstractLocation *o0,
              AbstractLocation *o1)
        : instr(i), op(op_), operands{ o0, o1 }
    {}
    MicroCode(Instruction *i,
              MicroOp op_,
              AbstractLocation *o0,
              AbstractLocation *o1,
              AbstractLocation *o2)
        : instr(i), op(op_), operands{ o0, o1, o2 }
    {}
    MicroCode(Instruction *i,
              MicroOp op_,
              AbstractLocation *o0,
              AbstractLocation *o1,
              AbstractLocation *o2,
              AbstractLocation *o3)
        : instr(i), op(op_), operands{ o0, o1, o2, o3 }
    {}

    friend auto operator<<(std::ostream &os, const MicroCode &c)
        -> std::ostream &;

    Instruction *const instr;
    const MicroOp op;
    const std::vector<const AbstractLocation *> operands;
};
}  // namespace amber
#endif