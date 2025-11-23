#include "expression.h"
namespace amber
{
auto IRVariableExpr::dump(std::ostream &os) const -> void { os << aloc; }
auto IROperationExpr::dump(std::ostream &os) const -> void
{
    switch (op)
    {
    case IROp::LOAD:
    case IROp::ASSIGN:
    case IROp::INEG:
    case IROp::NOT:
    case IROp::BNOT:
    case IROp::IZEXT:
    case IROp::ISEXT: {
        switch (op)
        {
        case IROp::LOAD: os << "*("; break;
        case IROp::ASSIGN: break;
        case IROp::INEG: os << "-("; break;
        case IROp::NOT: os << "~("; break;
        case IROp::BNOT: os << "!("; break;
        case IROp::IZEXT:
            os << "(zext " << std::dec << code->outputs[0].location->size * 8
               << ")(";
            break;
        case IROp::ISEXT:
            os << "(sext " << std::dec << code->outputs[0].location->size * 8
               << ")(";
            break;
        }
        operands[0]->dump(os);
        os << ")";
        break;
    }
    case IROp::IADD:
    case IROp::ISUB:
    case IROp::IMUL:
    case IROp::ISDIV:
    case IROp::IUDIV:
    case IROp::ISREM:
    case IROp::IUREM:
    case IROp::AND:
    case IROp::BAND:
    case IROp::OR:
    case IROp::BOR:
    case IROp::XOR:
    case IROp::BXOR:
    case IROp::LSL:
    case IROp::LSR:
    case IROp::ASR:
    case IROp::CONCAT:
    case IROp::EQ:
    case IROp::NEQ:
    case IROp::ISLT:
    case IROp::ILT:
    case IROp::ISLEQ:
    case IROp::ILEQ:
    case IROp::ICARRY:
    case IROp::IADDOV:
    case IROp::ISUBOV: {
        os << "(";
        operands[0]->dump(os);
        os << ")";
        switch (op)
        {
        case IROp::IADD: os << " + "; break;
        case IROp::ISUB: os << " - "; break;
        case IROp::IMUL: os << " * "; break;
        case IROp::ISDIV: os << " s/ "; break;
        case IROp::IUDIV: os << " u/ "; break;
        case IROp::ISREM: os << " s% "; break;
        case IROp::IUREM: os << " u% "; break;
        case IROp::AND: os << " & "; break;
        case IROp::BAND: os << " && "; break;
        case IROp::OR: os << " | "; break;
        case IROp::BOR: os << " || "; break;
        case IROp::XOR: os << " ^ "; break;
        case IROp::BXOR: os << " ^ "; break;
        case IROp::LSL: os << " << "; break;
        case IROp::LSR: os << " u>> "; break;
        case IROp::ASR: os << " s>> "; break;
        case IROp::CONCAT: os << " concat "; break;
        case IROp::EQ: os << " = "; break;
        case IROp::NEQ: os << " != "; break;
        case IROp::ISLT: os << " (s)< "; break;
        case IROp::ILT: os << " (u)< "; break;
        case IROp::ISLEQ: os << " (s)<= "; break;
        case IROp::ILEQ: os << " (u)<= "; break;
        case IROp::ICARRY: os << " icarry "; break;
        case IROp::IADDOV: os << " iaddov "; break;
        case IROp::ISUBOV: os << " isubov "; break;
        }
        os << "(";
        operands[1]->dump(os);
        os << ")";
        break;
    }
    case IROp::SUBPART: {
        os << "(";
        operands[0]->dump(os);
        os << ")[";
        operands[1]->dump(os);
        os << ":";
        operands[2]->dump(os);
        os << "]";
        break;
    }
    case IROp::PHI: {
        os << "p(";
        operands[0]->dump(os);
        for (std::size_t i = 1; i < operands.size(); ++i)
        {
            os << ',';
            operands[i]->dump(os);
        }
        os << ")";
        break;
    }
    }
}
}  // namespace amber