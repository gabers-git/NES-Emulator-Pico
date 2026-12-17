# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-src/otp_header_parser")
  file(MAKE_DIRECTORY "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-src/otp_header_parser")
endif()
file(MAKE_DIRECTORY
  "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser"
  "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser"
  "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser/tmp"
  "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser/src/otp_header_parser-stamp"
  "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser/src"
  "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser/src/otp_header_parser-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser/src/otp_header_parser-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/home/gabe/Projects/NES Emulator Pico/build/_deps/picotool-build/otp_header_parser/src/otp_header_parser-stamp${cfgdir}") # cfgdir has leading slash
endif()
