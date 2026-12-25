# SPDX-License-Identifier: GPL-3.0-or-later
# Fails unless FILE starts with an ICO header: reserved 0, type 1 (00 00 01 00), then an image count.
# Usage: cmake -DFILE=<file> -P check_ico_header.cmake
file(READ "${FILE}" head LIMIT 4 HEX)
if(NOT head STREQUAL "00000100")
    message(FATAL_ERROR "${FILE} is not an ICO file (starts with ${head})")
endif()
