#include "rom_validator.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#endif

namespace extreme_g2_launcher {
namespace {

constexpr char kSupportedSha256[] =
    "7076BCD14BF4278DE8CEBE836C37AB48A3B74B21EC03AF32D54BC55BA9900D53";

bool equals(const std::array<std::uint8_t, 4>& actual,
            std::array<std::uint8_t, 4> expected) {
    return actual == expected;
}

std::string size_message(std::uint64_t actual) {
    std::ostringstream message;
    message << "Unsupported ROM size: " << actual << " bytes; expected "
            << supported_rom_size() << " bytes for the tested USA revision.";
    return message.str();
}

} // namespace

const char* supported_rom_sha256() {
    return kSupportedSha256;
}

const char* byte_order_name(ByteOrder order) {
    switch (order) {
    case ByteOrder::BigEndian: return "z64/big-endian";
    case ByteOrder::LittleEndian: return "n64/little-endian";
    case ByteOrder::ByteSwapped: return "v64/byte-swapped";
    case ByteOrder::Unknown: return "unknown";
    }
    return "unknown";
}

ByteOrder detect_byte_order(const std::array<std::uint8_t, 4>& header) {
    if (equals(header, {0x80, 0x37, 0x12, 0x40})) return ByteOrder::BigEndian;
    if (equals(header, {0x40, 0x12, 0x37, 0x80})) return ByteOrder::LittleEndian;
    if (equals(header, {0x37, 0x80, 0x40, 0x12})) return ByteOrder::ByteSwapped;
    return ByteOrder::Unknown;
}

std::string sha256_hex(std::span<const std::uint8_t> bytes) {
#if defined(_WIN32)
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    DWORD object_size = 0;
    DWORD result_size = 0;
    std::vector<std::uint8_t> object;
    std::array<std::uint8_t, 32> digest{};

    if (bytes.size() > static_cast<std::size_t>(ULONG_MAX)) return {};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
        return {};
    if (BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                          reinterpret_cast<PUCHAR>(&object_size), sizeof(object_size),
                          &result_size, 0) != 0) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return {};
    }
    object.resize(object_size);
    if (BCryptCreateHash(algorithm, &hash, object.data(), object.size(), nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return {};
    }
    PUCHAR data = const_cast<PUCHAR>(bytes.data());
    const auto length = static_cast<ULONG>(bytes.size());
    const bool hashed = BCryptHashData(hash, data, length, 0) == 0 &&
                        BCryptFinishHash(hash, digest.data(), digest.size(), 0) == 0;
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!hashed) return {};

    std::ostringstream output;
    output << std::uppercase << std::hex << std::setfill('0');
    for (const auto byte : digest) output << std::setw(2) << static_cast<unsigned>(byte);
    return output.str();
#else
    (void)bytes;
    return {};
#endif
}

RomValidationResult validate_bytes(std::span<const std::uint8_t> bytes) {
    RomValidationResult result;
    result.size = bytes.size();
    if (bytes.size() < 4) {
        result.message = "The selected file is too small to be an N64 ROM.";
        return result;
    }

    std::array<std::uint8_t, 4> header{};
    std::copy_n(bytes.begin(), header.size(), header.begin());
    result.byte_order = detect_byte_order(header);
    if (result.byte_order == ByteOrder::Unknown) {
        result.message = "The selected file has no recognized N64 ROM header.";
        return result;
    }
    if (bytes.size() != supported_rom_size()) {
        result.message = size_message(bytes.size());
        return result;
    }

    result.sha256 = sha256_hex(bytes);
    if (result.sha256.empty()) {
        result.message = "Windows SHA-256 validation could not be completed.";
        return result;
    }
    if (result.sha256 != supported_rom_sha256()) {
        result.message = "Unsupported ROM revision. Expected SHA-256 " +
                         std::string(supported_rom_sha256()) + ", observed " +
                         result.sha256 + ".";
        return result;
    }

    result.valid = true;
    result.message = "Supported Extreme-G 2 USA ROM (" +
                     std::string(byte_order_name(result.byte_order)) + ").";
    return result;
}

RomValidationResult validate_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.good()) {
        RomValidationResult result;
        result.message = "Could not open the selected ROM file.";
        return result;
    }

    input.seekg(0, std::ios::end);
    const auto end = input.tellg();
    if (end < 0) {
        RomValidationResult result;
        result.message = "Could not determine the selected file size.";
        return result;
    }
    const auto size = static_cast<std::uint64_t>(end);
    input.seekg(0, std::ios::beg);
    if (size > 64ull * 1024ull * 1024ull) {
        RomValidationResult result;
        result.size = size;
        result.message = "The selected file is too large to be an N64 ROM.";
        return result;
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) input.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (!bytes.empty() && input.gcount() != static_cast<std::streamsize>(bytes.size())) {
        RomValidationResult result;
        result.size = size;
        result.message = "Could not read the selected ROM file.";
        return result;
    }
    return validate_bytes(bytes);
}

} // namespace extreme_g2_launcher
