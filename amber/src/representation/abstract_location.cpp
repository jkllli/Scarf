#include "abstract_location.h"
namespace amber
{
auto AbstractLocation::identifier() const -> std::string
{
    std::ostringstream oss;
    if (space == AbstractAddressSpace::Constant)
        oss << std::hex << "0x" << addr();
    else if (!mnemonic.empty())
        oss << std::dec << mnemonic;
    else
    {
        switch (space)
        {
        case AbstractAddressSpace::Reserved: oss << "reserved"; break;
        case AbstractAddressSpace::Constant: oss << "const"; break;
        case AbstractAddressSpace::Register: oss << "reg"; break;
        case AbstractAddressSpace::Temporary: oss << "tmp"; break;
        default: oss << "udef" << space; break;
        }
        oss << std::dec << "_";
        if (stride == 0)
            oss << std::hex << "0x" << lower_bound;
        else
            oss << stride << '[' << std::hex << "0x" << lower_bound << ", 0x"
                << upper_bound << ']';
    }
    return oss.str();
}
auto operator<<(std::ostream &os, const AbstractLocation &loc) -> std::ostream &
{
    os << "(" << std::dec;
    switch (loc.space)
    {
    case AbstractAddressSpace::Reserved: os << "reserved"; break;
    case AbstractAddressSpace::Constant: os << "const"; break;
    case AbstractAddressSpace::Register: os << "reg"; break;
    case AbstractAddressSpace::Temporary: os << "tmp"; break;
    default: os << "udef" << loc.space; break;
    }
    os << ", " << loc.size << ", ";
    if (loc.stride == 0)
        os << std::hex << "0x" << loc.lower_bound;
    else
        os << loc.stride << '[' << std::hex << "0x" << loc.lower_bound << ", 0x"
           << loc.upper_bound << ']';
    os << ")";
    return os;
}
auto VersionedAbstractLocation::identifier() const -> std::string
{
    std::ostringstream oss;
    oss << location->identifier();
    if (location->space != AbstractAddressSpace::Constant)
        oss << std::dec << "_" << version;
    return oss.str();
}
auto operator<<(std::ostream &os, const VersionedAbstractLocation &loc)
    -> std::ostream &
{
    os << loc.identifier();
    return os;
}
}  // namespace amber