#!/usr/bin/env python3

import pathlib
import sys


def main():
    source = pathlib.Path(sys.argv[1])
    output = pathlib.Path(sys.argv[2])
    data = source.read_bytes()
    if not data:
        raise SystemExit("ROM file is empty")

    lines = [
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        f"constexpr std::size_t NES_ROM_SIZE = {len(data)};",
        "constexpr std::uint8_t NES_ROM_DATA[NES_ROM_SIZE] = {",
    ]
    for offset in range(0, len(data), 16):
        chunk = data[offset:offset + 16]
        lines.append("    " + ", ".join(f"0x{byte:02x}" for byte in chunk) + ",")
    lines.append("};")

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines) + "\n", encoding="ascii")


if __name__ == "__main__":
    main()