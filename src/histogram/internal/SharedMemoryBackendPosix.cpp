#include <histogram/internal/SharedMemoryBackend.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace HistogramInternal {

namespace {

#if defined(__APPLE__)
// macOS XNU enforces PSHMNAMLEN = 31 characters (including the leading '/').
constexpr std::size_t kMaxSharedMemoryNameLength = 31;
#else
// Linux shm_open maps names into /dev/shm where filenames are limited to NAME_MAX (255).
constexpr std::size_t kMaxSharedMemoryNameLength = 255;
#endif

constexpr std::size_t kHashHexLength = 16;

std::uint64_t HashSharedMemoryName(const std::string &value)
{
    // 64-bit FNV-1a with MurmurHash3 fmix64 finalizer: deterministic and identical
    // across standard library implementations and separate processes.
    std::uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned char c : value) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= UINT64_C(1099511628211);
    }
    hash ^= hash >> 33;
    hash *= UINT64_C(0xff51afd7ed558ccd);
    hash ^= hash >> 33;
    hash *= UINT64_C(0xc4ceb9fe1a85ec53);
    hash ^= hash >> 33;
    return hash;
}

std::string ToHexString(std::uint64_t value)
{
    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string out(kHashHexLength, '0');
    for (std::size_t i = 0; i < kHashHexLength; ++i) {
        out[kHashHexLength - 1 - i] = kHexDigits[static_cast<std::size_t>(value & 0xFU)];
        value >>= 4;
    }
    return out;
}

} // namespace

std::string NormalizeSharedMemoryName(const std::string &name, std::size_t max_length)
{
    if (name.empty() || name == "/") {
        throw std::runtime_error("Shared memory name cannot be empty");
    }
    if (max_length < 2) {
        throw std::invalid_argument("Shared memory max_length must be at least 2");
    }

    const std::string canonical = (name[0] == '/') ? name : ("/" + name);
    if (canonical.size() <= max_length) {
        return canonical;
    }

    const std::string hash_hex = ToHexString(HashSharedMemoryName(canonical));
    if (max_length <= 1 + 1 + kHashHexLength) {
        return "/" + hash_hex.substr(0, max_length - 1);
    }

    const std::size_t prefix_len = max_length - 1 - 1 - kHashHexLength;
    std::string prefix = canonical.substr(1, prefix_len);
    std::replace(prefix.begin(), prefix.end(), '/', '_');
    return "/" + prefix + "_" + hash_hex;
}

std::string NormalizeSharedMemoryName(const std::string &name)
{
    return NormalizeSharedMemoryName(name, kMaxSharedMemoryNameLength);
}

} // namespace HistogramInternal

#if defined(__linux__) || defined(__APPLE__)

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <utility>

namespace HistogramInternal {

namespace {

[[noreturn]] void ThrowErrno(const std::string &prefix)
{
    throw std::runtime_error(prefix + ": " + std::strerror(errno));
}

} // namespace

SharedMemoryHandle::SharedMemoryHandle()
    : fd(-1), address(nullptr), size(0), owner(false), unlink_on_destroy(false)
{
}

SharedMemoryHandle::SharedMemoryHandle(SharedMemoryHandle &&other) noexcept
    : fd(other.fd)
    , address(other.address)
    , size(other.size)
    , name(std::move(other.name))
    , owner(other.owner)
    , unlink_on_destroy(other.unlink_on_destroy)
{
    other.fd = -1;
    other.address = nullptr;
    other.size = 0;
    other.owner = false;
    other.unlink_on_destroy = false;
}

SharedMemoryHandle &SharedMemoryHandle::operator=(SharedMemoryHandle &&other) noexcept
{
    if (this == &other) {
        return *this;
    }
    this->~SharedMemoryHandle();
    fd = other.fd;
    address = other.address;
    size = other.size;
    name = std::move(other.name);
    owner = other.owner;
    unlink_on_destroy = other.unlink_on_destroy;

    other.fd = -1;
    other.address = nullptr;
    other.size = 0;
    other.owner = false;
    other.unlink_on_destroy = false;
    return *this;
}

SharedMemoryHandle::~SharedMemoryHandle()
{
    if (address != nullptr && size > 0) {
        munmap(address, size);
    }
    if (fd >= 0) {
        close(fd);
    }
    if (owner && unlink_on_destroy && !name.empty()) {
        shm_unlink(name.c_str());
    }
}

SharedMemoryHandle CreateSharedMemory(const std::string &name, std::size_t size, bool unlink_on_destroy)
{
    if (size == 0) {
        throw std::runtime_error("Shared memory size must be larger than 0");
    }

    SharedMemoryHandle handle;
    handle.name = NormalizeSharedMemoryName(name);
    handle.size = size;

    handle.fd = shm_open(handle.name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    if (handle.fd < 0) {
        ThrowErrno("Failed to create shared memory");
    }
    handle.owner = true;
    handle.unlink_on_destroy = true;

    if (ftruncate(handle.fd, static_cast<off_t>(size)) != 0) {
        ThrowErrno("Failed to resize shared memory");
    }

    handle.address = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, handle.fd, 0);
    if (handle.address == MAP_FAILED) {
        handle.address = nullptr;
        ThrowErrno("Failed to map shared memory");
    }

    handle.unlink_on_destroy = unlink_on_destroy;
    return handle;
}

SharedMemoryHandle AttachSharedMemory(const std::string &name, bool read_only)
{
    SharedMemoryHandle handle;
    handle.name = NormalizeSharedMemoryName(name);
    handle.owner = false;
    handle.unlink_on_destroy = false;

    const int open_flags = read_only ? O_RDONLY : O_RDWR;
    handle.fd = shm_open(handle.name.c_str(), open_flags, 0600);
    if (handle.fd < 0) {
        ThrowErrno("Failed to open shared memory");
    }

    struct stat sb {};
    if (fstat(handle.fd, &sb) != 0) {
        ThrowErrno("Failed to inspect shared memory");
    }
    if (sb.st_size <= 0) {
        throw std::runtime_error("Shared memory has invalid size");
    }
    handle.size = static_cast<std::size_t>(sb.st_size);

    const int prot = read_only ? PROT_READ : (PROT_READ | PROT_WRITE);
    handle.address = mmap(nullptr, handle.size, prot, MAP_SHARED, handle.fd, 0);
    if (handle.address == MAP_FAILED) {
        handle.address = nullptr;
        ThrowErrno("Failed to map shared memory");
    }

    return handle;
}

} // namespace HistogramInternal

#else

namespace HistogramInternal {

SharedMemoryHandle::SharedMemoryHandle()
    : fd(-1), address(nullptr), size(0), owner(false), unlink_on_destroy(false)
{
}

SharedMemoryHandle::SharedMemoryHandle(SharedMemoryHandle &&other) noexcept = default;
SharedMemoryHandle &SharedMemoryHandle::operator=(SharedMemoryHandle &&other) noexcept = default;
SharedMemoryHandle::~SharedMemoryHandle() = default;

SharedMemoryHandle CreateSharedMemory(const std::string &, std::size_t, bool)
{
    throw std::runtime_error("Shared memory is only supported on Linux and macOS");
}

SharedMemoryHandle AttachSharedMemory(const std::string &, bool)
{
    throw std::runtime_error("Shared memory is only supported on Linux and macOS");
}

} // namespace HistogramInternal

#endif
