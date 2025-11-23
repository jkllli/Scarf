#ifndef AMBER_ANALYSIS_STOP_WATCH_H
#define AMBER_ANALYSIS_STOP_WATCH_H

#include <chrono>

namespace amber
{
class Stopwatch
{
  public:
    auto start() -> void { _start_point = std::chrono::system_clock::now(); }
    auto tick() -> std::chrono::seconds
    {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now() - _start_point);
    }
    

  private:
    decltype(std::chrono::system_clock::now()) _start_point;
};
}  // namespace amber

#endif