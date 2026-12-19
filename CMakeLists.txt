cmake_minimum_required(VERSION 3.13...3.27)

# initialize the SDK based on PICO_SDK_PATH
# note: this must happen before project()
#include(pico_sdk_import.cmake)

include(/home/inpw/Desktop/Pi/pico-sdk/pico_sdk_init.cmake)

project(octo_calc)

# initialize the Raspberry Pi Pico SDK
pico_sdk_init()

# rest of your project
# NEW LINES
add_executable(hello
    hello.c
)

# Add pico_stdlib library which aggregates commonly used features
target_link_libraries(hello pico_stdlib)

# create map/bin/hex/uf2 file in addition to ELF.
pico_add_extra_outputs(hello)
