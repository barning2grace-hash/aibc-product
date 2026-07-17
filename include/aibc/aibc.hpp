#ifndef AIBC_AIBC_HPP
#define AIBC_AIBC_HPP

#include "aibc.h"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace aibc {

using Status = aibc_v1_status;

class Region {
  public:
    Region() noexcept { value_.struct_size = sizeof(value_); }
    Region(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) noexcept
        : Region() {
        value_.x = x;
        value_.y = y;
        value_.width = width;
        value_.height = height;
    }
    const aibc_v1_region* native_handle() const noexcept { return &value_; }

  private:
    aibc_v1_region value_{};
};

class ScanOptions {
  public:
    ScanOptions() noexcept { value_.struct_size = sizeof(value_); }
    ScanOptions& max_results(std::uint32_t value) noexcept {
        value_.max_results = value;
        return *this;
    }
    ScanOptions& region(const Region& value) noexcept {
        value_.region = *value.native_handle();
        return *this;
    }
    ScanOptions& clear_region() noexcept {
        value_.region = {};
        return *this;
    }
    ScanOptions& trace_level(aibc_v1_trace_level value) noexcept {
        value_.trace_level = value;
        return *this;
    }
    const aibc_v1_scan_options* native_handle() const noexcept { return &value_; }

  private:
    aibc_v1_scan_options value_{};
};

class TraceEvent {
  public:
    TraceEvent() noexcept { value_.struct_size = sizeof(value_); }
    aibc_v1_trace_stage stage() const noexcept { return value_.stage; }
    Status status() const noexcept { return value_.status; }
    std::uint32_t flags() const noexcept { return value_.flags; }
    std::uint64_t duration_ns() const noexcept { return value_.duration_ns; }
    aibc_v1_trace_event_view* native_handle() noexcept { return &value_; }
    const aibc_v1_trace_event_view* native_handle() const noexcept { return &value_; }

  private:
    aibc_v1_trace_event_view value_{};
};

class ResultSet {
  public:
    ResultSet() noexcept = default;
    ~ResultSet() { reset(); }
    ResultSet(const ResultSet&) = delete;
    ResultSet& operator=(const ResultSet&) = delete;
    ResultSet(ResultSet&& other) noexcept : handle_(other.release()) {}
    ResultSet& operator=(ResultSet&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }
    void reset(aibc_v1_result_set* value = nullptr) noexcept {
        if (handle_ == value) {
            return;
        }
        if (handle_ != nullptr) {
            aibc_v1_result_set_release(handle_);
        }
        handle_ = value;
    }
    aibc_v1_result_set* release() noexcept {
        auto* value = handle_;
        handle_ = nullptr;
        return value;
    }
    aibc_v1_result_set* native_handle() const noexcept { return handle_; }
    Status trace_count(std::size_t& out_count) const noexcept {
        return aibc_v1_result_set_get_trace_count(handle_, &out_count);
    }
    Status trace_event(std::size_t index, TraceEvent& out_event) const noexcept {
        return aibc_v1_result_set_get_trace_event(handle_, index, out_event.native_handle());
    }

  private:
    friend class Scanner;
    aibc_v1_result_set* handle_ = nullptr;
};

class Runtime {
  public:
    Runtime() noexcept = default;
    ~Runtime() { reset(); }
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    Runtime(Runtime&& other) noexcept : handle_(other.release()) {}
    Runtime& operator=(Runtime&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }
    static Status create(Runtime& out, const aibc_v1_runtime_options* options = nullptr) noexcept {
        aibc_v1_runtime* value = nullptr;
        const auto status = aibc_v1_runtime_create(options, &value);
        if (status == AIBC_STATUS_OK) {
            out.reset(value);
        }
        return status;
    }
    void reset(aibc_v1_runtime* value = nullptr) noexcept {
        if (handle_ == value) {
            return;
        }
        if (handle_ != nullptr) {
            aibc_v1_runtime_release(handle_);
        }
        handle_ = value;
    }
    aibc_v1_runtime* release() noexcept {
        auto* value = handle_;
        handle_ = nullptr;
        return value;
    }
    aibc_v1_runtime* native_handle() const noexcept { return handle_; }

  private:
    aibc_v1_runtime* handle_ = nullptr;
};

class CancelToken {
  public:
    CancelToken() noexcept = default;
    ~CancelToken() { reset(); }
    CancelToken(const CancelToken&) = delete;
    CancelToken& operator=(const CancelToken&) = delete;
    CancelToken(CancelToken&& other) noexcept : handle_(other.release()) {}
    CancelToken& operator=(CancelToken&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }
    static Status create(CancelToken& out) noexcept {
        aibc_v1_cancel_token* value = nullptr;
        const auto status = aibc_v1_cancel_token_create(&value);
        if (status == AIBC_STATUS_OK) {
            out.reset(value);
        }
        return status;
    }
    Status request() noexcept { return aibc_v1_cancel_token_request(handle_); }
    Status clear() noexcept { return aibc_v1_cancel_token_reset(handle_); }
    void reset(aibc_v1_cancel_token* value = nullptr) noexcept {
        if (handle_ == value) {
            return;
        }
        if (handle_ != nullptr) {
            aibc_v1_cancel_token_release(handle_);
        }
        handle_ = value;
    }
    aibc_v1_cancel_token* release() noexcept {
        auto* value = handle_;
        handle_ = nullptr;
        return value;
    }
    aibc_v1_cancel_token* native_handle() const noexcept { return handle_; }

  private:
    aibc_v1_cancel_token* handle_ = nullptr;
};

class Scanner {
  public:
    Scanner() noexcept = default;
    ~Scanner() { reset(); }
    Scanner(const Scanner&) = delete;
    Scanner& operator=(const Scanner&) = delete;
    Scanner(Scanner&& other) noexcept : handle_(other.release()) {}
    Scanner& operator=(Scanner&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }
    static Status create(Runtime& runtime, Scanner& out) noexcept {
        aibc_v1_scanner* value = nullptr;
        const auto status = aibc_v1_scanner_create(runtime.native_handle(), &value);
        if (status == AIBC_STATUS_OK) {
            out.reset(value);
        }
        return status;
    }
    Status decode(const aibc_v1_image_view& image, ResultSet& out,
                  const aibc_v1_scan_options* options = nullptr,
                  const CancelToken* cancel = nullptr) noexcept {
        aibc_v1_result_set* value = nullptr;
        const auto status =
            aibc_v1_scanner_decode(handle_, &image, options,
                                   cancel == nullptr ? nullptr : cancel->native_handle(), &value);
        if (status == AIBC_STATUS_OK || status == AIBC_STATUS_NO_SYMBOL) {
            out.reset(value);
        }
        return status;
    }
    Status decode(const aibc_v1_image_view& image, ResultSet& out, const ScanOptions& options,
                  const CancelToken* cancel = nullptr) noexcept {
        return decode(image, out, options.native_handle(), cancel);
    }
    void reset(aibc_v1_scanner* value = nullptr) noexcept {
        if (handle_ == value) {
            return;
        }
        if (handle_ != nullptr) {
            aibc_v1_scanner_release(handle_);
        }
        handle_ = value;
    }
    aibc_v1_scanner* release() noexcept {
        auto* value = handle_;
        handle_ = nullptr;
        return value;
    }
    aibc_v1_scanner* native_handle() const noexcept { return handle_; }

  private:
    aibc_v1_scanner* handle_ = nullptr;
};

} // namespace aibc

#endif
