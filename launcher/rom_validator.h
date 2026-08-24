#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace extreme_g2_launcher {

enum class ByteOrder {
    BigEndian,
    LittleEndian,
    ByteSwapped,
    Unknown,
};

struct RomValidationResult {
    bool valid = false;
    ByteOrder byte_order = ByteOrder::Unknown;
    std::uint64_t size = 0;
    std::string sha256;
    std::string message;
};

constexpr std::uint64_t supported_rom_size() {
    return 12582912;
}

const char* supported_rom_sha256();
const char* byte_order_name(ByteOrder order);
ByteOrder detect_byte_order(const std::array<std::uint8_t, 4>& header);
std::string sha256_hex(std::span<const std::uint8_t> bytes);
RomValidationResult validate_bytes(std::span<const std::uint8_t> bytes);
RomValidationResult validate_file(const std::filesystem::path& path);

} // namespace extreme_g2_launcher
