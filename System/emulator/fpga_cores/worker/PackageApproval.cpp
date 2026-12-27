#include "PackageApproval.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <vector>

namespace CoreWorker {
namespace {
using Digest = std::array<uint8_t, 32>;

constexpr uint8_t approvalPublicKey[] = {
#ifdef AQPLUS_HAS_PLUGIN_APPROVAL_KEY
#include "CoreApprovalKey.inc"
#endif
    0 // Sentinel for builds without a configured key.
};

class Sha256 {
public:
    Sha256() {
        DWORD size = 0;
        DWORD copied = 0;
        if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
            BCryptGetProperty(provider, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size), &copied, 0) < 0)
            return;
        buffer.resize(size);
        BCryptCreateHash(provider, &hash, buffer.data(), size, nullptr, 0, 0);
    }

    ~Sha256() {
        if (hash)
            BCryptDestroyHash(hash);
        if (provider)
            BCryptCloseAlgorithmProvider(provider, 0);
    }

    bool update(const void *data, ULONG size) {
        return hash && BCryptHashData(hash, const_cast<PUCHAR>(static_cast<const uint8_t *>(data)), size, 0) >= 0;
    }

    bool finish(Digest &digest) {
        return hash && BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    }

private:
    BCRYPT_ALG_HANDLE provider = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<uint8_t> buffer;
};
}

bool verifyManifest(std::string_view manifest, const std::filesystem::path &signature) {
    if (sizeof(approvalPublicKey) == 1)
        return false;

    std::array<uint8_t, 1025> signedHash{};
    std::ifstream input(signature, std::ios::binary);
    input.read(reinterpret_cast<char *>(signedHash.data()), signedHash.size());
    const auto signatureSize = input.gcount();
    if (!input.eof() || input.bad() || signatureSize <= 0 || signatureSize >= static_cast<std::streamsize>(signedHash.size()))
        return false;

    Digest digest;
    Sha256 sha;
    if (!sha.update(manifest.data(), static_cast<ULONG>(manifest.size())) || !sha.finish(digest))
        return false;

    CERT_PUBLIC_KEY_INFO *decoded = nullptr;
    DWORD size = 0;
    if (!CryptDecodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, approvalPublicKey,
                             sizeof(approvalPublicKey) - 1, CRYPT_DECODE_ALLOC_FLAG, nullptr, &decoded, &size))
        return false;

    BCRYPT_KEY_HANDLE key = nullptr;
    const bool imported = CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, decoded, 0, nullptr, &key);
    LocalFree(decoded);
    if (!imported)
        return false;

    BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
    const bool valid = BCryptVerifySignature(key, &padding, digest.data(), static_cast<ULONG>(digest.size()),
                                             signedHash.data(), static_cast<ULONG>(signatureSize), BCRYPT_PAD_PKCS1) >= 0;
    BCryptDestroyKey(key);
    return valid;
}

ApprovedFile verifyFile(const std::filesystem::path &path, std::string_view expectedHash) {
    if (expectedHash.size() != 64)
        return {};

    // Keep the verified DLL open without write or delete sharing until the worker maps it.
    const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    ApprovedFile hold(file, [](void *handle) { CloseHandle(handle); });

    Sha256 sha;
    std::array<uint8_t, 32 * 1024> data;
    DWORD bytes = 0;
    do {
        if (!ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &bytes, nullptr) ||
            (bytes && !sha.update(data.data(), bytes)))
            return {};
    } while (bytes);

    Digest digest;
    if (!sha.finish(digest))
        return {};

    constexpr char hex[] = "0123456789abcdef";
    for (size_t index = 0; index < digest.size(); index++) {
        if (expectedHash[2 * index] != hex[digest[index] >> 4] ||
            expectedHash[2 * index + 1] != hex[digest[index] & 15])
            return {};
    }
    return hold;
}
}
