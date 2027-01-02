#include "PackageApproval.h"

#include <CommonCrypto/CommonDigest.h>
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <type_traits>
#include <unistd.h>

namespace CoreWorker {
namespace {
namespace fs = std::filesystem;
using Digest = std::array<uint8_t, CC_SHA256_DIGEST_LENGTH>;

constexpr uint8_t approvalPublicKey[] = {
#ifdef AQPLUS_HAS_PLUGIN_APPROVAL_KEY
#include "CoreApprovalKey.inc"
#endif
    0
};

template <typename Ref>
using ScopedCF = std::unique_ptr<std::remove_pointer_t<Ref>, decltype(&CFRelease)>;

class InputFile {
public:
    explicit InputFile(const fs::path &path) {
        fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        if (fd < 0)
            return;
        struct stat info{};
        if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) {
            close(fd);
            fd = -1;
            return;
        }
        size = info.st_size;
    }

    ~InputFile() {
        if (fd >= 0)
            close(fd);
    }

    InputFile(const InputFile &) = delete;
    InputFile &operator=(const InputFile &) = delete;

    int fd = -1;
    off_t size = 0;
};

struct StagingDirectory {
    fs::path directory;
    fs::path plugin;

    ~StagingDirectory() {
        std::error_code error;
        fs::remove(plugin, error);
        fs::remove(directory, error);
    }
};

ssize_t readBytes(int fd, void *data, size_t count) {
    ssize_t bytes;
    do {
        bytes = read(fd, data, count);
    } while (bytes < 0 && errno == EINTR);
    return bytes;
}

bool writeBytes(int fd, const uint8_t *data, size_t count) {
    while (count != 0) {
        const auto bytes = write(fd, data, count);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0)
            return false;
        data += bytes;
        count -= static_cast<size_t>(bytes);
    }
    return true;
}

bool matchesHash(const InputFile &file, std::string_view expected, int copyTo = -1) {
    if (file.fd < 0 || expected.size() != 2 * Digest{}.size())
        return false;

    CC_SHA256_CTX sha;
    if (!CC_SHA256_Init(&sha))
        return false;

    std::array<uint8_t, 32 * 1024> buffer;
    for (auto remaining = file.size; remaining > 0;) {
        const auto count = static_cast<size_t>(std::min<off_t>(remaining, buffer.size()));
        const auto bytes = readBytes(file.fd, buffer.data(), count);
        if (bytes <= 0 || !CC_SHA256_Update(&sha, buffer.data(), static_cast<CC_LONG>(bytes)) ||
            (copyTo >= 0 && !writeBytes(copyTo, buffer.data(), static_cast<size_t>(bytes))))
            return false;
        remaining -= bytes;
    }
    if (readBytes(file.fd, buffer.data(), 1) != 0)
        return false;

    Digest digest;
    if (!CC_SHA256_Final(digest.data(), &sha))
        return false;
    constexpr char hex[] = "0123456789abcdef";
    for (size_t index = 0; index < digest.size(); ++index) {
        if (expected[2 * index] != hex[digest[index] >> 4] || expected[2 * index + 1] != hex[digest[index] & 15])
            return false;
    }
    return true;
}
}

bool verifyManifest(std::string_view manifest, const fs::path &signature) {
    if (sizeof(approvalPublicKey) == 1)
        return false;

    const InputFile file(signature);
    std::array<uint8_t, 1025> signedBytes;
    if (file.fd < 0 || file.size <= 0 || file.size >= static_cast<off_t>(signedBytes.size()))
        return false;
    size_t used = 0;
    while (used < static_cast<size_t>(file.size)) {
        const auto bytes = readBytes(file.fd, signedBytes.data() + used, static_cast<size_t>(file.size) - used);
        if (bytes <= 0)
            return false;
        used += static_cast<size_t>(bytes);
    }
    uint8_t trailing;
    if (readBytes(file.fd, &trailing, 1) != 0)
        return false;

    const ScopedCF<CFDataRef> publicKey(CFDataCreate(nullptr, approvalPublicKey, sizeof(approvalPublicKey) - 1), CFRelease);
    const ScopedCF<CFDataRef> message(CFDataCreate(nullptr, reinterpret_cast<const uint8_t *>(manifest.data()),
                                                 static_cast<CFIndex>(manifest.size())), CFRelease);
    const ScopedCF<CFDataRef> signatureData(CFDataCreate(nullptr, signedBytes.data(), static_cast<CFIndex>(used)), CFRelease);
    if (!publicKey || !message || !signatureData)
        return false;

    // The signing tool already exports DER SubjectPublicKeyInfo. Import it without a keychain.
    SecExternalFormat format = kSecFormatOpenSSL;
    SecExternalItemType type = kSecItemTypePublicKey;
    CFArrayRef importedItems = nullptr;
    const auto status = SecItemImport(publicKey.get(), nullptr, &format, &type, 0, nullptr, nullptr, &importedItems);
    const ScopedCF<CFArrayRef> items(importedItems, CFRelease);
    if (status != errSecSuccess || !items || CFArrayGetCount(items.get()) != 1)
        return false;

    const auto item = CFArrayGetValueAtIndex(items.get(), 0);
    if (!item || CFGetTypeID(item) != SecKeyGetTypeID())
        return false;
    const auto key = static_cast<SecKeyRef>(const_cast<void *>(item));
    const auto algorithm = kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256;
    return SecKeyIsAlgorithmSupported(key, kSecKeyOperationTypeVerify, algorithm) &&
           SecKeyVerifySignature(key, algorithm, message.get(), signatureData.get(), nullptr);
}

ApprovedFile verifyFile(const fs::path &path, std::string_view expectedHash) {
    auto file = std::make_shared<InputFile>(path);
    return matchesHash(*file, expectedHash) ? std::move(file) : ApprovedFile{};
}

StagedPlugin stageVerifiedPlugin(const fs::path &path, std::string_view expectedHash) {
    const InputFile source(path);
    if (source.fd < 0 || source.size <= 0)
        return {};

    std::error_code error;
    const auto temporaryRoot = fs::temp_directory_path(error);
    if (error || !temporaryRoot.is_absolute())
        return {};
    auto name = (temporaryRoot / "aqplus-core-XXXXXX").string();
    if (!mkdtemp(name.data()))
        return {};

    auto staging = std::make_shared<StagingDirectory>();
    staging->directory = name;
    staging->plugin = staging->directory / path.filename();
    const int output = open(staging->plugin.c_str(), O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
    if (output < 0)
        return {};

    // Hash the same byte buffers that are written into the private file, then load that copy.
    const bool verified = matchesHash(source, expectedHash, output);
    if (close(output) != 0 || !verified)
        return {};
    return {staging->plugin, std::move(staging)};
}
}
