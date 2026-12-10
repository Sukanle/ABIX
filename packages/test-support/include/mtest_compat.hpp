#pragma once

#define BENCHMARK(fn) static ::abix::test::bench::Registrar *_bench_reg_##fn = ::abix::test::bench::add(#fn, fn)

#define ABIX_BENCH_SUITE(name) ::mcpplibs::mtest::Bench name{#name, [] { ::abix::test::bench::run_all(); }};
