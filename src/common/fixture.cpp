#include "fixture.hpp"

#include "../core/internal.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <limits>
#include <optional>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace aibc::app {

AuthorizedRoot::~AuthorizedRoot() {
    if (native_handle_ == -1) {
        return;
    }
#if defined(_WIN32)
    CloseHandle(reinterpret_cast<HANDLE>(native_handle_));
#else
    (void)::close(static_cast<int>(native_handle_));
#endif
}

AuthorizedRoot::AuthorizedRoot(AuthorizedRoot&& other) noexcept
    : path_(std::move(other.path_)), native_handle_(other.native_handle_) {
    other.native_handle_ = -1;
}

AuthorizedRoot& AuthorizedRoot::operator=(AuthorizedRoot&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    AuthorizedRoot previous;
    previous.native_handle_ = native_handle_;
    path_ = std::move(other.path_);
    native_handle_ = other.native_handle_;
    other.native_handle_ = -1;
    return *this;
}

namespace {

std::uint32_t read_u32(const std::uint8_t* data) noexcept {
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8u) |
           (static_cast<std::uint32_t>(data[2]) << 16u) |
           (static_cast<std::uint32_t>(data[3]) << 24u);
}

std::uint64_t read_u64(const std::uint8_t* data) noexcept {
    std::uint64_t value = 0;
    for (unsigned int index = 0; index < 8; ++index) {
        value |= static_cast<std::uint64_t>(data[index]) << (index * 8u);
    }
    return value;
}

std::string comparable_path(const std::filesystem::path& path) {
    auto value = path.lexically_normal().generic_string();
#if defined(_WIN32)
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char current) { return static_cast<char>(std::tolower(current)); });
#endif
    return value;
}

bool inside_root(const std::filesystem::path& path, const std::filesystem::path& root) {
    const auto path_value = comparable_path(path);
    auto root_value = comparable_path(root);
    if (!root_value.empty() && root_value.back() != '/') {
        root_value.push_back('/');
    }
    return path_value == comparable_path(root) || path_value.starts_with(root_value);
}

#if defined(_WIN32)
bool unsafe_windows_path(const std::filesystem::path& path) {
    const auto value = path.native();
    if (value.rfind(L"\\\\", 0) == 0 || value.find(L"\\\\?\\") != std::wstring::npos ||
        value.find(L"\\\\.\\") != std::wstring::npos) {
        return true;
    }
    const auto colon = value.find(L':', 2);
    return colon != std::wstring::npos;
}
#endif

bool path_has_nul(const std::filesystem::path& path) {
    const auto& native = path.native();
    return std::find(native.begin(), native.end(), typename std::filesystem::path::value_type{}) !=
           native.end();
}

#if defined(_WIN32)

class FileHandle final {
  public:
    explicit FileHandle(HANDLE value) noexcept : value_(value) {}
    ~FileHandle() {
        if (value_ != INVALID_HANDLE_VALUE) {
            CloseHandle(value_);
        }
    }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    HANDLE get() const noexcept { return value_; }
    HANDLE release() noexcept {
        const HANDLE value = value_;
        value_ = INVALID_HANDLE_VALUE;
        return value;
    }

  private:
    HANDLE value_ = INVALID_HANDLE_VALUE;
};

std::optional<std::filesystem::path> final_path_from_handle(HANDLE handle) {
    const auto required =
        GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (required == 0 || required > 32768) {
        return std::nullopt;
    }
    std::wstring value(required, L'\0');
    const auto written = GetFinalPathNameByHandleW(handle, value.data(), required,
                                                   FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (written == 0 || written >= required) {
        return std::nullopt;
    }
    value.resize(written);
    if (value.rfind(L"\\\\?\\UNC\\", 0) == 0) {
        return std::nullopt;
    }
    if (value.rfind(L"\\\\?\\", 0) == 0) {
        value.erase(0, 4);
    }
    std::filesystem::path result(value);
    return unsafe_windows_path(result) ? std::nullopt
                                       : std::optional<std::filesystem::path>(std::move(result));
}

aibc_v1_status read_authorized_file(const std::filesystem::path& input,
                                    const std::vector<AuthorizedRoot>& allowed_roots,
                                    std::vector<std::uint8_t>& bytes, std::string& error_code) {
    const auto absolute = std::filesystem::absolute(input).lexically_normal();
    if (path_has_nul(absolute) || unsafe_windows_path(absolute)) {
        error_code = "unsafe_path";
        return AIBC_STATUS_IO_ERROR;
    }
    bool allowed = allowed_roots.empty();
    for (const auto& root : allowed_roots) {
        if (!inside_root(absolute, root.path())) {
            continue;
        }
        const auto frozen_path =
            final_path_from_handle(reinterpret_cast<HANDLE>(root.native_handle()));
        if (!frozen_path || comparable_path(*frozen_path) != comparable_path(root.path())) {
            error_code = "unsafe_path";
            return AIBC_STATUS_IO_ERROR;
        }
        allowed = true;
        break;
    }
    if (!allowed) {
        error_code = "root_escape";
        return AIBC_STATUS_IO_ERROR;
    }
    FileHandle handle(CreateFileW(
        absolute.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (handle.get() == INVALID_HANDLE_VALUE || GetFileType(handle.get()) != FILE_TYPE_DISK) {
        error_code = "source_unavailable";
        return AIBC_STATUS_IO_ERROR;
    }
    FILE_ATTRIBUTE_TAG_INFO attributes{};
    if (GetFileInformationByHandleEx(handle.get(), FileAttributeTagInfo, &attributes,
                                     sizeof(attributes)) == 0 ||
        (attributes.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) !=
            0) {
        error_code = "source_unavailable";
        return AIBC_STATUS_IO_ERROR;
    }
    const auto final_path = final_path_from_handle(handle.get());
    if (!final_path) {
        error_code = "unsafe_path";
        return AIBC_STATUS_IO_ERROR;
    }
    if (comparable_path(absolute) != comparable_path(*final_path)) {
        error_code = "unsafe_path";
        return AIBC_STATUS_IO_ERROR;
    }
    LARGE_INTEGER size{};
    if (GetFileSizeEx(handle.get(), &size) == 0 || size.QuadPart < 40 ||
        static_cast<std::uint64_t>(size.QuadPart) > internal::kMaxImageBytes + 40u) {
        error_code = "fixture_size";
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    bytes.resize(static_cast<std::size_t>(size.QuadPart));
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        DWORD read = 0;
        const auto remaining = static_cast<DWORD>(bytes.size() - offset);
        if (ReadFile(handle.get(), bytes.data() + offset, remaining, &read, nullptr) == 0 ||
            read == 0) {
            error_code = "fixture_truncated";
            return AIBC_STATUS_IO_ERROR;
        }
        offset += read;
    }
    std::uint8_t extra = 0;
    DWORD extra_read = 0;
    if (ReadFile(handle.get(), &extra, 1, &extra_read, nullptr) == 0 || extra_read != 0) {
        error_code = "fixture_changed";
        return AIBC_STATUS_IO_ERROR;
    }
    return AIBC_STATUS_OK;
}

#else

class FileDescriptor final {
  public:
    explicit FileDescriptor(int value) noexcept : value_(value) {}
    ~FileDescriptor() {
        if (value_ >= 0) {
            (void)::close(value_);
        }
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    int get() const noexcept { return value_; }
    int release() noexcept {
        const int value = value_;
        value_ = -1;
        return value;
    }

  private:
    int value_ = -1;
};

std::optional<std::filesystem::path> final_path_from_descriptor(int descriptor) {
    const std::string link = "/proc/self/fd/" + std::to_string(descriptor);
    std::array<char, 4097> value{};
    const auto size = ::readlink(link.c_str(), value.data(), value.size() - 1);
    if (size <= 0 || static_cast<std::size_t>(size) >= value.size() - 1) {
        return std::nullopt;
    }
    value[static_cast<std::size_t>(size)] = '\0';
    return std::filesystem::path(value.data()).lexically_normal();
}

bool root_path_matches_descriptor(const AuthorizedRoot& root) {
    struct stat frozen_metadata {};
    struct stat path_metadata {};
    return ::fstat(static_cast<int>(root.native_handle()), &frozen_metadata) == 0 &&
           ::lstat(root.path().c_str(), &path_metadata) == 0 && S_ISDIR(path_metadata.st_mode) &&
           frozen_metadata.st_dev == path_metadata.st_dev &&
           frozen_metadata.st_ino == path_metadata.st_ino;
}

int open_from_authorized_root(const AuthorizedRoot& root, const std::filesystem::path& absolute) {
    const auto relative = absolute.lexically_relative(root.path());
    if (relative.empty() || relative.is_absolute()) {
        return -1;
    }
    std::vector<std::filesystem::path> components;
    for (const auto& component : relative) {
        if (component.empty() || component == "." || component == "..") {
            return -1;
        }
        components.push_back(component);
    }
    if (components.empty()) {
        return -1;
    }
    int current = ::fcntl(static_cast<int>(root.native_handle()), F_DUPFD_CLOEXEC, 0);
    if (current < 0) {
        return -1;
    }
    for (std::size_t index = 0; index < components.size(); ++index) {
        const bool final_component = index + 1 == components.size();
        const int flags = final_component ? O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK
                                          : O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_DIRECTORY;
        const int next = ::openat(current, components[index].c_str(), flags);
        (void)::close(current);
        if (next < 0) {
            return -1;
        }
        current = next;
    }
    return current;
}

aibc_v1_status read_authorized_file(const std::filesystem::path& input,
                                    const std::vector<AuthorizedRoot>& allowed_roots,
                                    std::vector<std::uint8_t>& bytes, std::string& error_code) {
    const auto absolute = std::filesystem::absolute(input).lexically_normal();
    if (path_has_nul(absolute)) {
        error_code = "unsafe_path";
        return AIBC_STATUS_IO_ERROR;
    }
    const AuthorizedRoot* authorized_root = nullptr;
    for (const auto& root : allowed_roots) {
        if (inside_root(absolute, root.path()) && root_path_matches_descriptor(root)) {
            authorized_root = &root;
            break;
        }
    }
    if (!allowed_roots.empty() && authorized_root == nullptr) {
        error_code = "root_escape";
        return AIBC_STATUS_IO_ERROR;
    }
    FileDescriptor descriptor(
        authorized_root != nullptr
            ? open_from_authorized_root(*authorized_root, absolute)
            : ::open(absolute.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
    if (descriptor.get() < 0) {
        error_code = "source_unavailable";
        return AIBC_STATUS_IO_ERROR;
    }
    struct stat metadata {};
    if (::fstat(descriptor.get(), &metadata) != 0 || !S_ISREG(metadata.st_mode)) {
        error_code = "source_unavailable";
        return AIBC_STATUS_IO_ERROR;
    }
    const auto final_path = final_path_from_descriptor(descriptor.get());
    if (!final_path) {
        error_code = "source_unavailable";
        return AIBC_STATUS_IO_ERROR;
    }
    if (comparable_path(absolute) != comparable_path(*final_path)) {
        error_code = "unsafe_path";
        return AIBC_STATUS_IO_ERROR;
    }
    if (metadata.st_size < 40 ||
        static_cast<std::uint64_t>(metadata.st_size) > internal::kMaxImageBytes + 40u) {
        error_code = "fixture_size";
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    bytes.resize(static_cast<std::size_t>(metadata.st_size));
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto result = ::read(descriptor.get(), bytes.data() + offset, bytes.size() - offset);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            error_code = "fixture_truncated";
            return AIBC_STATUS_IO_ERROR;
        }
        offset += static_cast<std::size_t>(result);
    }
    std::uint8_t extra = 0;
    auto result = ::read(descriptor.get(), &extra, 1);
    while (result < 0 && errno == EINTR) {
        result = ::read(descriptor.get(), &extra, 1);
    }
    if (result != 0) {
        error_code = "fixture_changed";
        return AIBC_STATUS_IO_ERROR;
    }
    return AIBC_STATUS_OK;
}

#endif

} // namespace

bool freeze_authorized_root(const std::filesystem::path& input, AuthorizedRoot& output) noexcept {
    output = AuthorizedRoot{};
    try {
        const auto absolute = std::filesystem::absolute(input).lexically_normal();
        const auto canonical = std::filesystem::canonical(absolute);
        if (path_has_nul(absolute) || comparable_path(absolute) != comparable_path(canonical)) {
            return false;
        }
#if defined(_WIN32)
        if (unsafe_windows_path(absolute)) {
            return false;
        }
        FileHandle handle(CreateFileW(
            canonical.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (handle.get() == INVALID_HANDLE_VALUE) {
            return false;
        }
        FILE_ATTRIBUTE_TAG_INFO attributes{};
        const auto final_path = final_path_from_handle(handle.get());
        if (GetFileInformationByHandleEx(handle.get(), FileAttributeTagInfo, &attributes,
                                         sizeof(attributes)) == 0 ||
            (attributes.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
            (attributes.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 || !final_path ||
            comparable_path(*final_path) != comparable_path(canonical)) {
            return false;
        }
        output.path_ = canonical;
        output.native_handle_ = reinterpret_cast<std::intptr_t>(handle.release());
#else
        FileDescriptor descriptor(
            ::open(canonical.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_DIRECTORY));
        if (descriptor.get() < 0) {
            return false;
        }
        struct stat metadata {};
        if (::fstat(descriptor.get(), &metadata) != 0 || !S_ISDIR(metadata.st_mode)) {
            return false;
        }
        output.path_ = canonical;
        output.native_handle_ = descriptor.release();
#endif
        return true;
    } catch (...) {
        output = AuthorizedRoot{};
        return false;
    }
}

void FixtureImage::refresh(std::uint32_t width, std::uint32_t height, std::size_t stride) noexcept {
    plane = {sizeof(aibc_v1_image_plane), pixels.data(), pixels.size(), stride};
    view = {sizeof(aibc_v1_image_view), width, height, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
}

aibc_v1_status parse_gray8_fixture_bytes(const std::uint8_t* data, std::size_t size,
                                         FixtureImage& output, std::string& error_code) noexcept {
    output = FixtureImage{};
    error_code.clear();
    try {
        if ((size != 0 && data == nullptr) || size < 40 || size > internal::kMaxImageBytes + 40u) {
            error_code = "fixture_size";
            return AIBC_STATUS_LIMIT_EXCEEDED;
        }
        static constexpr std::array<std::uint8_t, 8> kMagic = {'A', 'I', 'B', 'C',
                                                               'G', 'R', 'Y', '1'};
        if (!std::equal(kMagic.begin(), kMagic.end(), data) || read_u32(data + 8) != 1 ||
            read_u32(data + 12) != 40 || read_u32(data + 16) != AIBC_PIXEL_FORMAT_GRAY8) {
            error_code = "unsupported_format";
            return AIBC_STATUS_UNSUPPORTED_FORMAT;
        }
        const auto width = read_u32(data + 20);
        const auto height = read_u32(data + 24);
        const auto stride = read_u32(data + 28);
        const auto payload_size = read_u64(data + 32);
        if (width == 0 || height == 0 || width > internal::kMaxDimension ||
            height > internal::kMaxDimension || stride < width ||
            payload_size > internal::kMaxImageBytes ||
            (height != 0 && static_cast<std::uint64_t>(stride) >
                                std::numeric_limits<std::uint64_t>::max() / height) ||
            payload_size != static_cast<std::uint64_t>(stride) * height ||
            size != payload_size + 40u) {
            error_code = "fixture_bounds";
            return AIBC_STATUS_LIMIT_EXCEEDED;
        }
        output.pixels.assign(data + 40, data + size);
        output.refresh(width, height, stride);
        return AIBC_STATUS_OK;
    } catch (const std::bad_alloc&) {
        output = FixtureImage{};
        error_code = "out_of_memory";
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        output = FixtureImage{};
        error_code = "fixture_parse_failure";
        return AIBC_STATUS_INTERNAL_ERROR;
    }
}

aibc_v1_status load_gray8_fixture(const std::filesystem::path& input,
                                  const std::vector<AuthorizedRoot>& allowed_roots,
                                  FixtureImage& output, std::string& error_code) noexcept {
    output = FixtureImage{};
    error_code.clear();
    try {
        std::vector<std::uint8_t> bytes;
        const auto status = read_authorized_file(input, allowed_roots, bytes, error_code);
        if (status != AIBC_STATUS_OK) {
            return status;
        }
        return parse_gray8_fixture_bytes(bytes.data(), bytes.size(), output, error_code);
    } catch (const std::bad_alloc&) {
        error_code = "out_of_memory";
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        error_code = "source_unavailable";
        return AIBC_STATUS_IO_ERROR;
    }
}

} // namespace aibc::app
