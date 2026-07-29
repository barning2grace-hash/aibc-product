#include "core/internal.hpp"
#include "core/trace.hpp"

#include <aibc/aibc.h>

#include <cstddef>
#include <cstdint>

namespace {

std::uint64_t g_clock_value = 0;
std::size_t g_clock_reads = 0;

std::uint64_t counting_clock() noexcept {
    ++g_clock_reads;
    return ++g_clock_value;
}

std::uint64_t backwards_clock() noexcept {
    ++g_clock_reads;
    return g_clock_reads == 1 ? 10 : 5;
}

} // namespace

int main() {
    aibc::internal::ResultData none_data;
    g_clock_reads = 0;
    g_clock_value = 0;
    aibc::internal::TraceRecorder none(AIBC_TRACE_NONE, none_data, counting_clock);
    const auto inactive = none.begin();
    none.end(inactive, AIBC_TRACE_STAGE_INPUT_VALIDATION, AIBC_STATUS_OK);
    if (none.enabled() || none.truncated() || g_clock_reads != 0 ||
        !none_data.trace_events.empty() || none_data.trace_events.capacity() != 0) {
        return 1;
    }

    aibc::internal::ResultData basic_data;
    g_clock_reads = 0;
    g_clock_value = 0;
    aibc::internal::TraceRecorder basic(AIBC_TRACE_BASIC, basic_data, counting_clock);
    if (!basic.enabled() || g_clock_reads != 0 ||
        basic_data.trace_events.capacity() < aibc::internal::kMaxTraceEvents) {
        return 2;
    }
    for (std::size_t index = 0; index < aibc::internal::kMaxTraceEvents + 1; ++index) {
        const auto span = basic.begin();
        basic.end(span, AIBC_TRACE_STAGE_PLUGIN_DECODE, AIBC_STATUS_NO_SYMBOL);
    }
    if (!basic.truncated() || basic_data.trace_events.size() != aibc::internal::kMaxTraceEvents ||
        g_clock_reads != (aibc::internal::kMaxTraceEvents + 1) * 2) {
        return 3;
    }
    for (const auto& event : basic_data.trace_events) {
        if (event.stage != AIBC_TRACE_STAGE_PLUGIN_DECODE ||
            event.status != AIBC_STATUS_NO_SYMBOL || event.flags != 0 || event.duration_ns != 1) {
            return 4;
        }
    }

    aibc::internal::ResultData backwards_data;
    g_clock_reads = 0;
    aibc::internal::TraceRecorder backwards(AIBC_TRACE_BASIC, backwards_data, backwards_clock);
    const auto backwards_span = backwards.begin();
    backwards.end(backwards_span, AIBC_TRACE_STAGE_FINAL_STATUS, AIBC_STATUS_NO_SYMBOL);
    if (backwards_data.trace_events.size() != 1 ||
        backwards_data.trace_events[0].duration_ns != 0) {
        return 5;
    }
    return 0;
}
