#include "plugin_host.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <new>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace aibc::internal {
namespace {

constexpr std::size_t kMaxString = 65536;
constexpr std::size_t kMaxArena = 4u * 1024u * 1024u;

std::mutex g_global_mutex_map_lock;
std::unordered_map<std::string, std::weak_ptr<std::mutex>> g_global_mutexes;
std::recursive_mutex g_plugin_load_mutex;

std::shared_ptr<std::mutex> global_mutex_for(const std::string& id) {
    std::lock_guard lock(g_global_mutex_map_lock);
    auto& slot = g_global_mutexes[id];
    auto value = slot.lock();
    if (!value) {
        value = std::make_shared<std::mutex>();
        slot = value;
    }
    return value;
}

bool valid_thread_model(aibc_v1_thread_model value) noexcept {
    return value == AIBC_THREAD_MODEL_REENTRANT || value == AIBC_THREAD_MODEL_INSTANCE_SERIAL ||
           value == AIBC_THREAD_MODEL_GLOBAL_SERIAL || value == AIBC_THREAD_MODEL_PROCESS_ISOLATED;
}

std::string comparable_plugin_path(const std::filesystem::path& path) {
    auto value = path.lexically_normal().generic_string();
#if defined(_WIN32)
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char current) { return static_cast<char>(std::tolower(current)); });
#endif
    return value;
}

bool valid_utf8(aibc_v1_string_view view) noexcept {
    if ((view.size != 0 && view.data == nullptr) || view.size == 0) {
        return view.size == 0;
    }
    const auto* data = reinterpret_cast<const unsigned char*>(view.data);
    for (std::size_t index = 0; index < view.size;) {
        const auto first = data[index];
        if (first == 0) {
            return false;
        }
        if (first <= 0x7f) {
            ++index;
            continue;
        }
        std::size_t continuation = 0;
        std::uint32_t codepoint = 0;
        if (first >= 0xc2 && first <= 0xdf) {
            continuation = 1;
            codepoint = first & 0x1fu;
        } else if (first >= 0xe0 && first <= 0xef) {
            continuation = 2;
            codepoint = first & 0x0fu;
        } else if (first >= 0xf0 && first <= 0xf4) {
            continuation = 3;
            codepoint = first & 0x07u;
        } else {
            return false;
        }
        if (index + continuation >= view.size) {
            return false;
        }
        for (std::size_t offset = 1; offset <= continuation; ++offset) {
            const auto current = data[index + offset];
            if ((current & 0xc0u) != 0x80u) {
                return false;
            }
            codepoint = (codepoint << 6u) | (current & 0x3fu);
        }
        if ((continuation == 2 && codepoint < 0x800u) ||
            (continuation == 3 && codepoint < 0x10000u) ||
            (codepoint >= 0xd800u && codepoint <= 0xdfffu) || codepoint > 0x10ffffu) {
            return false;
        }
        index += continuation + 1;
    }
    return true;
}

bool copy_view(aibc_v1_string_view view, std::string& out, std::size_t limit) {
    if ((view.size != 0 && view.data == nullptr) || view.size > limit) {
        return false;
    }
    if (!valid_utf8(view)) {
        return false;
    }
    out.assign(view.data == nullptr ? "" : view.data, view.size);
    return true;
}

bool add_arena_bytes(std::size_t& arena, std::size_t amount) noexcept {
    if (amount > kMaxArena - std::min(arena, kMaxArena)) {
        arena = kMaxArena + 1;
        return false;
    }
    arena += amount;
    return true;
}

std::size_t result_bytes(const ResultData& data) noexcept {
    std::size_t total = 0;
    for (const auto& symbol : data.symbols) {
        for (const auto amount : {symbol.symbology.size(), symbol.raw_bytes.size(),
                                  symbol.text.size(), symbol.text_encoding.size()}) {
            if (!add_arena_bytes(total, amount)) {
                return kMaxArena + 1;
            }
        }
    }
    for (const auto& diagnostic : data.diagnostics) {
        if (!add_arena_bytes(total, diagnostic.message.size())) {
            return kMaxArena + 1;
        }
    }
    return total;
}

struct SinkContext {
    ResultData* output = nullptr;
    SymbolData current;
    bool active = false;
    bool failed = false;
    bool symbology_set = false;
    bool raw_set = false;
    bool text_set = false;
    bool confidence_set = false;
    std::size_t arena_bytes = 0;
    std::size_t max_results = kMaxResults;
    std::size_t max_diagnostics = 64;
    std::size_t max_payload_bytes = kMaxString;
    aibc_v1_status failure_status = AIBC_STATUS_OK;
};

aibc_v1_status sink_fail(SinkContext* context,
                         aibc_v1_status status = AIBC_STATUS_MALFORMED_PLUGIN_RESULT) noexcept {
    if (context != nullptr) {
        context->failed = true;
        if (context->failure_status == AIBC_STATUS_OK) {
            context->failure_status = status;
        }
    }
    return status;
}

template <typename Function>
aibc_v1_status sink_guard(SinkContext* context, Function&& function) noexcept {
    try {
        return function();
    } catch (const std::bad_alloc&) {
        return sink_fail(context, AIBC_STATUS_OUT_OF_MEMORY);
    } catch (...) {
        return sink_fail(context);
    }
}

aibc_v1_status AIBC_CALL sink_begin(void* value) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || context->output == nullptr || context->active ||
            context->failed || context->output->symbols.size() >= context->max_results) {
            return sink_fail(context);
        }
        context->current = SymbolData{};
        context->active = true;
        context->symbology_set = false;
        context->raw_set = false;
        context->text_set = false;
        context->confidence_set = false;
        return AIBC_STATUS_OK;
    });
}

aibc_v1_status AIBC_CALL sink_symbology(void* value, aibc_v1_string_view input) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || !context->active || context->symbology_set ||
            !copy_view(input, context->current.symbology, 64) ||
            context->current.symbology.empty() ||
            !add_arena_bytes(context->arena_bytes, input.size)) {
            return sink_fail(context);
        }
        context->symbology_set = true;
        return AIBC_STATUS_OK;
    });
}

aibc_v1_status AIBC_CALL sink_raw(void* value, aibc_v1_bytes_view input) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || !context->active || context->raw_set ||
            (input.size != 0 && input.data == nullptr) || input.size > context->max_payload_bytes ||
            !add_arena_bytes(context->arena_bytes, input.size)) {
            return sink_fail(context);
        }
        if (input.size != 0) {
            context->current.raw_bytes.assign(input.data, input.data + input.size);
        }
        context->raw_set = true;
        return AIBC_STATUS_OK;
    });
}

aibc_v1_status AIBC_CALL sink_text(void* value, aibc_v1_string_view text,
                                   aibc_v1_string_view encoding) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || !context->active || context->text_set ||
            !copy_view(text, context->current.text, kMaxString) ||
            !copy_view(encoding, context->current.text_encoding, 64) ||
            (text.size != 0 && encoding.size == 0) ||
            !add_arena_bytes(context->arena_bytes, text.size) ||
            !add_arena_bytes(context->arena_bytes, encoding.size)) {
            return sink_fail(context);
        }
        context->text_set = true;
        return AIBC_STATUS_OK;
    });
}

aibc_v1_status AIBC_CALL sink_confidence(void* value, double confidence) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    if (context == nullptr || !context->active || !std::isfinite(confidence) || confidence < 0.0 ||
        confidence > 1.0 || context->confidence_set) {
        return sink_fail(context);
    }
    context->current.confidence = confidence;
    context->confidence_set = true;
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL sink_warning(void* value, aibc_v1_string_view input) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || context->output == nullptr || !context->active ||
            context->output->diagnostics.size() >= context->max_diagnostics ||
            !add_arena_bytes(context->arena_bytes, input.size)) {
            return sink_fail(context);
        }
        DiagnosticData warning;
        warning.code = 1;
        if (!copy_view(input, warning.message, 512)) {
            return sink_fail(context);
        }
        context->output->diagnostics.push_back(std::move(warning));
        return AIBC_STATUS_OK;
    });
}

aibc_v1_status AIBC_CALL sink_diagnostic(void* value, std::int32_t code,
                                         aibc_v1_string_view input) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || context->output == nullptr ||
            context->output->diagnostics.size() >= context->max_diagnostics ||
            !add_arena_bytes(context->arena_bytes, input.size)) {
            return sink_fail(context);
        }
        DiagnosticData diagnostic;
        diagnostic.code = code;
        if (!copy_view(input, diagnostic.message, 512)) {
            return sink_fail(context);
        }
        context->output->diagnostics.push_back(std::move(diagnostic));
        return AIBC_STATUS_OK;
    });
}

aibc_v1_status AIBC_CALL sink_end(void* value) noexcept {
    auto* context = static_cast<SinkContext*>(value);
    return sink_guard(context, [&]() {
        if (context == nullptr || context->output == nullptr || !context->active ||
            !context->symbology_set || !context->raw_set || context->failed) {
            return sink_fail(context);
        }
        context->output->symbols.push_back(std::move(context->current));
        context->active = false;
        return AIBC_STATUS_OK;
    });
}

void* open_module(const std::filesystem::path& path, int& retained_descriptor) noexcept {
    retained_descriptor = -1;
#if defined(_WIN32)
    const auto& value = path.native();
    if (std::find(value.begin(), value.end(), L'\0') != value.end() ||
        value.rfind(L"\\\\", 0) == 0 || value.rfind(L"\\\\?\\", 0) == 0 ||
        value.rfind(L"\\\\.\\", 0) == 0 || value.find(L':', 2) != std::wstring::npos) {
        return nullptr;
    }
    const auto file =
        CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE || GetFileType(file) != FILE_TYPE_DISK) {
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
        }
        return nullptr;
    }
    FILE_ATTRIBUTE_TAG_INFO attributes{};
    if (GetFileInformationByHandleEx(file, FileAttributeTagInfo, &attributes, sizeof(attributes)) ==
            0 ||
        (attributes.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) !=
            0) {
        CloseHandle(file);
        return nullptr;
    }
    const auto required =
        GetFinalPathNameByHandleW(file, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (required == 0 || required > 32768) {
        CloseHandle(file);
        return nullptr;
    }
    std::wstring final_path(required, L'\0');
    const auto written = GetFinalPathNameByHandleW(file, final_path.data(), required,
                                                   FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (written == 0 || written >= required) {
        CloseHandle(file);
        return nullptr;
    }
    final_path.resize(written);
    if (final_path.rfind(L"\\\\?\\UNC\\", 0) == 0) {
        CloseHandle(file);
        return nullptr;
    }
    if (final_path.rfind(L"\\\\?\\", 0) == 0) {
        final_path.erase(0, 4);
    }
    if (final_path.rfind(L"\\\\", 0) == 0 || final_path.find(L':', 2) != std::wstring::npos) {
        CloseHandle(file);
        return nullptr;
    }
    const auto module =
        LoadLibraryExW(final_path.c_str(), nullptr,
                       LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    CloseHandle(file);
    return reinterpret_cast<void*>(module);
#else
    const auto& value = path.native();
    if (std::find(value.begin(), value.end(), '\0') != value.end()) {
        return nullptr;
    }
    const auto descriptor = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (descriptor < 0) {
        return nullptr;
    }
    struct stat metadata {};
    if (::fstat(descriptor, &metadata) != 0 || !S_ISREG(metadata.st_mode)) {
        (void)::close(descriptor);
        return nullptr;
    }
    const std::string descriptor_path = "/proc/self/fd/" + std::to_string(descriptor);
    auto* module = dlopen(descriptor_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (module == nullptr) {
        (void)::close(descriptor);
        return nullptr;
    }
    retained_descriptor = descriptor;
    return module;
#endif
}

void close_module(void* module, int retained_descriptor) noexcept {
    if (module != nullptr) {
#if defined(_WIN32)
        FreeLibrary(reinterpret_cast<HMODULE>(module));
#else
        dlclose(module);
#endif
    }
#if !defined(_WIN32)
    if (retained_descriptor >= 0) {
        (void)::close(retained_descriptor);
    }
#else
    (void)retained_descriptor;
#endif
}

using QueryFunction = const aibc_decoder_plugin_v1*(AIBC_CALL*)(std::uint32_t);

QueryFunction find_query(void* module) noexcept {
#if defined(_WIN32)
    const auto address = GetProcAddress(reinterpret_cast<HMODULE>(module), "aibc_plugin_query");
    QueryFunction query = nullptr;
    static_assert(sizeof(query) == sizeof(address));
    std::memcpy(&query, &address, sizeof(query));
    return query;
#else
    return reinterpret_cast<QueryFunction>(dlsym(module, "aibc_plugin_query"));
#endif
}

} // namespace

aibc_v1_status Plugin::load(const std::filesystem::path& path,
                            std::shared_ptr<Plugin>& out) noexcept {
    out.reset();
    try {
        if (!path.is_absolute()) {
            return AIBC_STATUS_INVALID_ARGUMENT;
        }
        std::lock_guard load_lock(g_plugin_load_mutex);
        std::error_code path_error;
        const auto canonical_path = std::filesystem::canonical(path, path_error);
        if (path_error) {
            return AIBC_STATUS_PLUGIN_UNAVAILABLE;
        }
        if (comparable_plugin_path(path) != comparable_plugin_path(canonical_path)) {
            return AIBC_STATUS_PLUGIN_UNAVAILABLE;
        }

        auto plugin = std::shared_ptr<Plugin>(new Plugin());
        plugin->module_ = open_module(canonical_path, plugin->module_descriptor_);
        if (plugin->module_ == nullptr) {
            return AIBC_STATUS_PLUGIN_UNAVAILABLE;
        }
        const auto query = find_query(plugin->module_);
        if (query == nullptr) {
            return AIBC_STATUS_UNSUPPORTED_ABI;
        }
        const aibc_decoder_plugin_v1* table = nullptr;
        try {
            table = query(AIBC_DECODER_PLUGIN_ABI_V1);
        } catch (...) {
            return AIBC_STATUS_PLUGIN_ERROR;
        }
        if (table == nullptr || table->struct_size < AIBC_DECODER_PLUGIN_V1_MIN_SIZE ||
            table->abi_version != AIBC_DECODER_PLUGIN_ABI_V1 || table->get_capability == nullptr ||
            table->create == nullptr || table->destroy == nullptr || table->configure == nullptr ||
            table->decode == nullptr || table->reset == nullptr || table->self_test == nullptr) {
            return AIBC_STATUS_UNSUPPORTED_ABI;
        }
        std::memset(&plugin->table_, 0, sizeof(plugin->table_));
        std::memcpy(&plugin->table_, table,
                    std::min<std::size_t>(table->struct_size, sizeof(plugin->table_)));

        aibc_v1_plugin_capability capability{};
        capability.struct_size = sizeof(capability);
        aibc_v1_status capability_status = AIBC_STATUS_PLUGIN_ERROR;
        try {
            capability_status = plugin->table_.get_capability(&capability);
        } catch (...) {
            return AIBC_STATUS_PLUGIN_ERROR;
        }
        if (capability_status != AIBC_STATUS_OK ||
            capability.struct_size < AIBC_V1_PLUGIN_CAPABILITY_MIN_SIZE ||
            !valid_thread_model(capability.thread_model) ||
            capability.thread_model == AIBC_THREAD_MODEL_PROCESS_ISOLATED ||
            capability.pixel_format_count == 0 || capability.pixel_format_count > 16 ||
            capability.symbology_count > 64 ||
            (capability.pixel_format_count != 0 && capability.pixel_formats == nullptr) ||
            (capability.symbology_count != 0 && capability.symbologies == nullptr) ||
            !copy_view(capability.plugin_id, plugin->id_, 128) || plugin->id_.empty() ||
            !copy_view(capability.plugin_version, plugin->version_, 64) ||
            plugin->version_.empty() ||
            !copy_view(capability.build_fingerprint, plugin->fingerprint_, 128) ||
            plugin->fingerprint_.empty() || capability.max_width == 0 ||
            capability.max_width > kMaxDimension || capability.max_height == 0 ||
            capability.max_height > kMaxDimension || capability.max_payload_bytes > kMaxString ||
            (capability.flags & ~AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA) != 0) {
            return AIBC_STATUS_PLUGIN_ERROR;
        }
        plugin->thread_model_ = capability.thread_model;
        if (capability.pixel_format_count != 0) {
            plugin->pixel_formats_.assign(capability.pixel_formats,
                                          capability.pixel_formats + capability.pixel_format_count);
            if (std::any_of(plugin->pixel_formats_.begin(), plugin->pixel_formats_.end(),
                            [](aibc_v1_pixel_format format) {
                                return format != AIBC_PIXEL_FORMAT_GRAY8;
                            })) {
                return AIBC_STATUS_PLUGIN_ERROR;
            }
        }
        for (std::size_t index = 0; index < capability.symbology_count; ++index) {
            std::string value;
            if (!copy_view(capability.symbologies[index], value, 64) || value.empty() ||
                std::find(plugin->symbologies_.begin(), plugin->symbologies_.end(), value) !=
                    plugin->symbologies_.end()) {
                return AIBC_STATUS_PLUGIN_ERROR;
            }
            plugin->symbologies_.push_back(std::move(value));
        }
        plugin->max_width_ = capability.max_width;
        plugin->max_height_ = capability.max_height;
        plugin->max_payload_bytes_ = capability.max_payload_bytes;
        plugin->flags_ = capability.flags;
        if (plugin->thread_model_ == AIBC_THREAD_MODEL_GLOBAL_SERIAL) {
            plugin->global_mutex_ = global_mutex_for(plugin->id_);
        }

        const auto initialize = [&]() -> aibc_v1_status {
            try {
                const auto create_status = plugin->table_.create(&plugin->instance_);
                if (create_status != AIBC_STATUS_OK || plugin->instance_ == nullptr) {
                    return create_status == AIBC_STATUS_OUT_OF_MEMORY ? create_status
                                                                      : AIBC_STATUS_PLUGIN_ERROR;
                }
                const aibc_v1_string_view empty_config{nullptr, 0};
                if (plugin->table_.configure(plugin->instance_, empty_config) != AIBC_STATUS_OK ||
                    plugin->table_.self_test(plugin->instance_) != AIBC_STATUS_OK) {
                    return AIBC_STATUS_PLUGIN_ERROR;
                }
                return AIBC_STATUS_OK;
            } catch (const std::bad_alloc&) {
                return AIBC_STATUS_OUT_OF_MEMORY;
            } catch (...) {
                return AIBC_STATUS_PLUGIN_ERROR;
            }
        };
        aibc_v1_status initialize_status = AIBC_STATUS_INTERNAL_ERROR;
        if (plugin->thread_model_ == AIBC_THREAD_MODEL_GLOBAL_SERIAL) {
            std::lock_guard lock(*plugin->global_mutex_);
            initialize_status = initialize();
        } else {
            initialize_status = initialize();
        }
        if (initialize_status != AIBC_STATUS_OK) {
            return initialize_status;
        }
        out = std::move(plugin);
        return AIBC_STATUS_OK;
    } catch (const std::bad_alloc&) {
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        return AIBC_STATUS_PLUGIN_ERROR;
    }
}

Plugin::~Plugin() {
    unload();
}

void Plugin::unload() noexcept {
    if (instance_ != nullptr && table_.destroy != nullptr) {
        const auto destroy = [&]() noexcept {
            try {
                table_.destroy(instance_);
            } catch (...) {
            }
        };
        if (thread_model_ == AIBC_THREAD_MODEL_GLOBAL_SERIAL && global_mutex_) {
            std::lock_guard load_lock(g_plugin_load_mutex);
            std::lock_guard lock(*global_mutex_);
            destroy();
        } else if (thread_model_ == AIBC_THREAD_MODEL_INSTANCE_SERIAL) {
            std::lock_guard lock(instance_mutex_);
            destroy();
        } else {
            destroy();
        }
        instance_ = nullptr;
    }
    close_module(module_, module_descriptor_);
    module_ = nullptr;
    module_descriptor_ = -1;
}

bool Plugin::supports(const aibc_v1_image_view& image) const noexcept {
    return image.width <= max_width_ && image.height <= max_height_ &&
           (image.orientation_degrees == AIBC_ORIENTATION_0 ||
            (flags_ & AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA) != 0) &&
           std::find(pixel_formats_.begin(), pixel_formats_.end(), image.pixel_format) !=
               pixel_formats_.end();
}

aibc_v1_status Plugin::decode(const aibc_v1_image_view* image, const aibc_v1_scan_options* options,
                              ResultData& out) noexcept {
    try {
        const auto limit = options != nullptr && options->max_results != 0
                               ? static_cast<std::size_t>(options->max_results)
                               : static_cast<std::size_t>(kMaxResults);
        if (out.symbols.size() >= limit) {
            return AIBC_STATUS_NO_SYMBOL;
        }
        ResultData plugin_result;
        SinkContext context{};
        context.output = &plugin_result;
        context.max_results = limit - out.symbols.size();
        context.max_diagnostics = 64u - std::min<std::size_t>(out.diagnostics.size(), 64u);
        context.max_payload_bytes = max_payload_bytes_ == 0 ? kMaxString : max_payload_bytes_;
        context.arena_bytes = result_bytes(out);
        if (context.arena_bytes > kMaxArena) {
            return AIBC_STATUS_LIMIT_EXCEEDED;
        }
        const aibc_v1_result_sink sink{sizeof(aibc_v1_result_sink),
                                       &context,
                                       sink_begin,
                                       sink_symbology,
                                       sink_raw,
                                       sink_text,
                                       sink_confidence,
                                       sink_warning,
                                       sink_diagnostic,
                                       sink_end};

        auto invoke = [&]() { return table_.decode(instance_, image, options, &sink); };
        aibc_v1_status status = AIBC_STATUS_INTERNAL_ERROR;
        if (thread_model_ == AIBC_THREAD_MODEL_INSTANCE_SERIAL) {
            std::lock_guard lock(instance_mutex_);
            status = invoke();
        } else if (thread_model_ == AIBC_THREAD_MODEL_GLOBAL_SERIAL) {
            std::lock_guard load_lock(g_plugin_load_mutex);
            std::lock_guard lock(*global_mutex_);
            status = invoke();
        } else {
            status = invoke();
        }

        if (context.failed) {
            return context.failure_status == AIBC_STATUS_OUT_OF_MEMORY
                       ? AIBC_STATUS_OUT_OF_MEMORY
                       : AIBC_STATUS_MALFORMED_PLUGIN_RESULT;
        }
        if (context.active || status > AIBC_STATUS_NO_SYMBOL ||
            status < AIBC_STATUS_INTERNAL_ERROR ||
            (status == AIBC_STATUS_NO_SYMBOL && !plugin_result.symbols.empty()) ||
            (status == AIBC_STATUS_OK && plugin_result.symbols.empty()) ||
            (status < AIBC_STATUS_OK &&
             (!plugin_result.symbols.empty() || !plugin_result.diagnostics.empty()))) {
            return AIBC_STATUS_MALFORMED_PLUGIN_RESULT;
        }
        if (status == AIBC_STATUS_OK || status == AIBC_STATUS_NO_SYMBOL) {
            out.symbols.insert(out.symbols.end(),
                               std::make_move_iterator(plugin_result.symbols.begin()),
                               std::make_move_iterator(plugin_result.symbols.end()));
            out.diagnostics.insert(out.diagnostics.end(),
                                   std::make_move_iterator(plugin_result.diagnostics.begin()),
                                   std::make_move_iterator(plugin_result.diagnostics.end()));
        }
        return status;
    } catch (const std::bad_alloc&) {
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        return AIBC_STATUS_PLUGIN_ERROR;
    }
}

} // namespace aibc::internal
