#include "rom_data.hpp"

#if __has_include("rom_data.generated.hpp")
#include "rom_data.generated.hpp"
#else
#include "rom_empty.hpp"
#endif

const std::uint8_t* embeddedRomData(std::size_t& size) {
    size = NES_ROM_SIZE;
    return NES_ROM_DATA;
}