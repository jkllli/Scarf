#ifndef AMBER_ANALYSIS_ERROR_HANDLING_H
#define AMBER_ANALYSIS_ERROR_HANDLING_H

#include <exception>
#include <string>
#include <source_location>
#include <cassert>
#include <sstream>

namespace amber
{
class RuntimeError : public std::exception
{
  public:
    RuntimeError(
        const std::string &s,
        const std::source_location &location = std::source_location::current())
    {
        std::ostringstream oss;
        oss << location.file_name() << "(" << location.line() << ","
            << location.column() << ") " << location.function_name() << ": "
            << s;
        _str = oss.str();
    }
    virtual ~RuntimeError() = default;

    virtual auto what() const noexcept -> const char * { return _str.c_str(); }

    std::string _str;
};

class NotYetImplemented : public RuntimeError
{
  public:
    NotYetImplemented(
        const std::source_location &location = std::source_location::current())
        : RuntimeError("not yet implemented", location)
    {}

    virtual ~NotYetImplemented() = default;
};

class ViolationOfAssumption : public RuntimeError
{
  public:
    ViolationOfAssumption(
        const std::source_location &location = std::source_location::current())
        : RuntimeError("violation of assumptions", location)
    {}

    virtual ~ViolationOfAssumption() = default;
};
}  // namespace amber
#endif