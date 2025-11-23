#ifndef AMBER_ANALYSIS_IR_H
#define AMBER_ANALYSIS_IR_H

#include <vector>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <string>
#include <optional>
#include <memory>
#include <unordered_set>
#include <iostream>
#include <array>
#include "../utility/hash.h"
#include "micro_code.h"

namespace amber
{
class Function;
/*
    High-Level IR
*/
enum class IROp
{
    MACHINE,  // IRCode
    // data transfer operation
    LOAD,   // o0 = *i0
    STORE,  // *i0 = i1
    // jump operation
    GOTO,      // goto i0(*i0)
    CONDGOTO,  // i0? goto i1(*i1) : i2(*i2)
    CALL,      // o0... = call i0 (i1....)
    TRAP,      // call i0 handler
    // unary
    ASSIGN,  // o0 = i0
    INEG,    // o0 = -i0
    NOT,     // o0 = ~i0
    BNOT,    // o0 = !i0
    // binary
    IADD,    // o0 = i0 + i1
    ISUB,    // o0 = i0 - i1
    IMUL,    // o0 = i0 * i1
    ISDIV,   // o0 = i0 s/ i1
    IUDIV,   // o0 = i0 u/ i1
    ISREM,   // o0 = i0 s% i1
    IUREM,   // o0 = i0 u% i1
    AND,     // o0 = i0 & i1
    BAND,    // o0 = i0 && i1
    OR,      // o0 = i0 | i1
    BOR,     // o0 = i0 || i1
    XOR,     // o0 = i0 ^ i1
    BXOR,    // o0 = i0 ^ i1
    LSL,     // o0 = i0 << i1
    LSR,     // o0 = i0 u>> i1
    ASR,     // o0 = i0 s>> i1
    CONCAT,  // o0 = i0 concat i1
    // compare
    EQ,      // o0 = i0 == i1
    NEQ,     // o0 = i0 != i1
    ISLT,    // o0 = i0 s< i1
    ILT,     // o0 = i0 < i1
    ISLEQ,   // o0 = i0 s<= i1
    ILEQ,    // o0 = i0 <= i1
    ICARRY,  // o0 = i0 icarry i1
    IADDOV,  // o0 = i0 iaddov i1
    ISUBOV,  // o0 = i0 isubov i1
    // conversion
    IZEXT,    // o0 = (zext)i0
    ISEXT,    // o0 = (sext)i0
    SUBPART,  // o0 = i0[i1:i2]
    //
    RET,  // only occurs in the exit block
    PHI,  //
};
class IRCode
{
  public:
    IRCode(MicroCode *c,
           IROp op                                            = IROp::MACHINE,
           const std::vector<VersionedAbstractLocation> &ins  = {},
           const std::vector<VersionedAbstractLocation> &outs = {})
        : micro_code(c), op(op), inputs(ins), outputs(outs)
    {}

    friend auto operator<<(std::ostream &os, const IRCode &c) -> std::ostream &;

    const MicroCode *const micro_code = nullptr;
    const IROp op;
    const std::vector<VersionedAbstractLocation> inputs;
    const std::vector<VersionedAbstractLocation> outputs;
};
}  // namespace amber
#endif