#ifndef AMBER_ANALYSIS_MULTIPLEX_STREAM_H
#define AMBER_ANALYSIS_MULTIPLEX_STREAM_H

#include <iostream>
#include <vector>

namespace amber
{
namespace detail
{
class MultiplexStreamBuf : public std::streambuf
{
  public:
    using traits_type = std::char_traits<char>;
    using int_type    = traits_type::int_type;

    auto attach(std::streambuf *b) -> void { bufs.push_back(b); }

    int_type overflow(int_type c)
    {
        bool eof = false;
        for (auto &b : bufs) eof = (b->sputc(c) == traits_type::eof()) || eof;
        return eof ? traits_type::eof() : c;
    }

  private:
    std::vector<std::streambuf *> bufs;
};
}  // namespace detail
class MultiplexOStream : public std::ostream
{
  public:
    MultiplexOStream() : std::ostream(&streambuf) {}
    auto attach(std::ostream &os) -> void { streambuf.attach(os.rdbuf()); }

  private:
    detail::MultiplexStreamBuf streambuf;
};
}  // namespace amber
#endif