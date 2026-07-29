#ifndef AIBC_TRACE_HPP
#define AIBC_TRACE_HPP

#include "internal.hpp"

#include <aibc/aibc.h>

#include <cstdint>

namespace aibc::internal {

using TraceClock = std::uint64_t (*)() noexcept;

[[nodiscard]] std::uint64_t monotonic_time_ns() noexcept;

class TraceRecorder final {
  public:
    struct Span {
        std::uint64_t start_ns = 0;
        bool active = false;
    };

    TraceRecorder(aibc_v1_trace_level level, ResultData& output,
                  TraceClock clock = monotonic_time_ns);

    [[nodiscard]] Span begin() const noexcept;
    void end(Span span, aibc_v1_trace_stage stage, aibc_v1_status status) noexcept;
    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    [[nodiscard]] bool truncated() const noexcept { return truncated_; }

  private:
    ResultData& output_;
    TraceClock clock_ = monotonic_time_ns;
    bool enabled_ = false;
    bool truncated_ = false;
};

} // namespace aibc::internal

#endif
