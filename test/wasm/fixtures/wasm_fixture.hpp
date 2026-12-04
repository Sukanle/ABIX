#pragma once
#include <stdint.h>

struct AbixWasmPoint {
    int32_t x;
    int32_t y;
};

extern "C" int32_t abix_wasm_add(int32_t a, int32_t b);
extern "C" AbixWasmPoint abix_wasm_make_point(int32_t x, int32_t y);
