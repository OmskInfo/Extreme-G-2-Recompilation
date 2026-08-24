#include "rom_validator.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace extreme_g2_launcher;

int main(int argc, char** argv) {
    assert(detect_byte_order({0x80, 0x37, 0x12, 0x40}) == ByteOrder::BigEndian);
    assert(detect_byte_order({0x40, 0x12, 0x37, 0x80}) == ByteOrder::LittleEndian);
    assert(detect_byte_order({0x37, 0x80, 0x40, 0x12}) == ByteOrder::ByteSwapped);
    assert(detect_byte_order({0x00, 0x01, 0x02, 0x03}) == ByteOrder::Unknown);

    const std::array<std::uint8_t, 3> abc = {'a', 'b', 'c'};
    assert(sha256_hex(abc) ==
           "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD");

    const std::array<std::uint8_t, 4> short_rom = {0x80, 0x37, 0x12, 0x40};
    const auto short_result = validate_bytes(short_rom);
    assert(!short_result.valid);
    assert(short_result.message.find("Unsupported ROM size") != std::string::npos);

    const std::array<std::uint8_t, 4> unknown = {0, 1, 2, 3};
    const auto unknown_result = validate_bytes(unknown);
    assert(!unknown_result.valid);
    assert(unknown_result.byte_order == ByteOrder::Unknown);

    const auto missing = validate_file(std::filesystem::temp_directory_path() /
                                       "extreme-g2-launcher-file-that-does-not-exist.n64");
    assert(!missing.valid);
    assert(missing.message.find("Could not open") != std::string::npos);

    const auto temp = std::filesystem::temp_directory_path() / "extreme-g2-launcher-invalid.n64";
    {
        std::ofstream output(temp, std::ios::binary);
        output.write("\x80\x37\x12\x40", 4);
    }
    const auto invalid_file = validate_file(temp);
    std::error_code ignored;
    std::filesystem::remove(temp, ignored);
    assert(!invalid_file.valid);
    assert(invalid_file.size == 4);

    if (argc > 1) {
        const auto real_rom = validate_file(std::filesystem::path(argv[1]));
        std::cout << real_rom.message << "\n";
        assert(real_rom.valid);
        assert(real_rom.size == supported_rom_size());
        assert(real_rom.sha256 == supported_rom_sha256());
    }

    std::cout << "Extreme-G 2 ROM validator tests passed.\n";
    return 0;
}
