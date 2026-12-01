/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Function identity must include the parts that change the call ABI, not only
// the fixed parameter prefix. `int(int)` and `int(int, ...)` are different
// functions, and a calling-convention tag is part of the identity too.

#include "SKL/ABIX/DLL/FnSig.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("function identity distinguishes variadic and calling convention", "[dll][fnsig]") {
    using namespace skl::abix;
    static_assert(dll::FnSigV<int(int)> != dll::FnSigV<int(int, ...)>);
    static_assert(dll::FnSigV<int(int, ...)> == dll::FnSigV<int (*)(int, ...)>);
    static_assert(dll::FnSigV<int(int)> == dll::FnSigV<int(int), cc::tag::Cdecl>);
    static_assert(dll::FnSigV<int(int)> != dll::FnSigV<int(int), cc::tag::Stdcall>);
    SUCCEED();
}
