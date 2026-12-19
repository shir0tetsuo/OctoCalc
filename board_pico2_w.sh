#!/bin/bash
cmake -S . -B build \
    -DPICO_BOARD=pico2_w \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON