#include "trace.hpp"

#include <chrono>

namespace aibc::internal {

std::uint64_t monotonic_time_ns() noexcept {
    const auto count = std::chrono::duration_cast<std::chrono::nanoseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    return count > 0 ? static_cast<std::uint64_t>(count) : 0;
}

TraceRecorder::TraceRecorder(aibc_v1_trace_level level, ResultData& output, TraceClock clock)
    : output_(output), clock_(clock == nullptr ? monotonic_time_ns : clock),
      enabled_(level == AIBC_TRACE_BASIC) {
    if (enabled_) {
        output_.trace_events.reserve(kMaxTraceEvents);
    }
}

TraceRecorder::Span TraceRecorder::begin() const noexcept {
    return enabled_ ? Span{clock_(), true} : Span{};
}

void TraceRecorder::end(Span span, aibc_v1_trace_stage stage, aibc_v1_status status) noexcept {
    if (!span.active) {
        return;
    }
    const auto end_ns = clock_();
    if (output_.trace_events.size() >= kMaxTraceEvents) {
        truncated_ = true;
        return;
    }
    output_.trace_events.push_back(
        {stage, status, 0, end_ns >= span.start_ns ? end_ns - span.start_ns : 0});
}

} // namespace aibc::internal
