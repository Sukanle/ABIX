#!/usr/bin/env python3
"""Install a runtime-only ABIX package and consume ABIX::runtime without fmt."""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile


def run(command, **kwargs):
    # Do not rely on the locale encoding: build and loader messages can be UTF-8
    # even on a Windows host whose ANSI code page differs.
    result = subprocess.run(
        command,
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        **kwargs,
    )
    if result.returncode != 0:
        print("command failed:", " ".join(command), file=sys.stderr)
        if result.stdout:
            print(result.stdout, file=sys.stderr)
        if result.stderr:
            print(result.stderr, file=sys.stderr)
        raise SystemExit(result.returncode)
    return result


def runtime_env(bin_dir):
    """Return an environment that can locate the runtime DLLs on Windows.

    POSIX installs carry an RPATH (or the loader has an equivalent search path),
    but Windows has no such mechanism: a consumer run from its build directory
    only finds libabix-runtime-*.dll if the install prefix's bin directory is on
    PATH. Keep the POSIX environment untouched so the existing behavior stays
    the reference.
    """
    env = os.environ.copy()
    if os.name == "nt" and bin_dir:
        env["PATH"] = os.pathsep.join([bin_dir, env.get("PATH", "")])
    return env


def write_version_probe(consumer, requested_version):
    """Write a minimal consumer that only exercises the package version check."""
    os.makedirs(consumer, exist_ok=True)
    with open(os.path.join(consumer, "CMakeLists.txt"), "w", encoding="utf-8") as handle:
        handle.write(
            "cmake_minimum_required(VERSION 3.20)\n"
            "project(abix_version_probe LANGUAGES CXX)\n"
            f"find_package(ABIX {requested_version} CONFIG REQUIRED)\n"
        )


def expect_version_rejected(cmake, prefix, version, work, cxx):
    consumer = os.path.join(work, f"version-{version.replace('.', '-')}")
    write_version_probe(consumer, version)
    configure = [
        cmake,
        "-S",
        consumer,
        "-B",
        os.path.join(consumer, "build"),
        f"-DCMAKE_PREFIX_PATH={prefix}",
        "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF",
        "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF",
    ]
    if cxx:
        configure.append(f"-DCMAKE_CXX_COMPILER={cxx}")
    result = subprocess.run(configure, check=False, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if result.returncode == 0:
        print(f"  [FAIL] ABIX {version} request unexpectedly succeeded", file=sys.stderr)
        return False
    output = (result.stdout or "") + (result.stderr or "")
    if "ABIX" not in output and "version" not in output.lower():
        print(f"  [FAIL] ABIX {version} request failed for an unrelated reason", file=sys.stderr)
        print(output, file=sys.stderr)
        return False
    print(f"  [PASS] ABIX {version} request rejected by the package version file")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source_root", help="ABIX source root")
    parser.add_argument("--cxx", help="C++ compiler for the runtime consumer")
    parser.add_argument("--cc", help="C compiler for the ABIX::c consumer")
    parser.add_argument("--keep-artifacts", action="store_true")
    args = parser.parse_args()

    cmake = shutil.which("cmake")
    if not cmake:
        print("  [SKIP] cmake not found")
        return 0

    work = tempfile.mkdtemp(prefix="abix-runtime-package.")
    prefix = os.path.join(work, "prefix")
    build = os.path.join(work, "build")
    consumer = os.path.join(work, "consumer")
    os.makedirs(consumer)

    try:
        # Build and install only the headers, MICS and the CMake package. No
        # AMC, LLVM, Catch2, benchmark or static library is needed.
        configure = [
            cmake,
            "-S",
            os.path.abspath(args.source_root),
            "-B",
            build,
            "-DABIX_BUILD_RUNTIME_ONLY=ON",
            "-DBUILD_TESTING=OFF",
            "-DBUILD_BENCHMARKS=OFF",
            "-DCMAKE_BUILD_TYPE=Release",
        ]
        if args.cxx:
            configure.append(f"-DCMAKE_CXX_COMPILER={args.cxx}")
        run(configure)
        # The runtime is no longer header-only: libabix-runtime is a small shared
        # support library that owns the process-wide RCU/domain state, so it must
        # be built before the install step can copy it.
        run([cmake, "--build", build, "--config", "Release"])
        run([cmake, "--install", build, "--prefix", prefix])

        with open(os.path.join(consumer, "CMakeLists.txt"), "w", encoding="utf-8") as handle:
            handle.write(
                "cmake_minimum_required(VERSION 3.20)\n"
                "project(abix_runtime_consumer LANGUAGES C CXX)\n"
                "find_package(ABIX 0.6.0 CONFIG REQUIRED)\n"
                'if(NOT EXISTS "${ABIX_OWNER_HANDLE_JSON}")\n'
                '  message(FATAL_ERROR "missing ABIX owner handle metadata: ${ABIX_OWNER_HANDLE_JSON}")\n'
                "endif()\n"
                "add_executable(consumer main.cpp)\n"
                "target_link_libraries(consumer PRIVATE ABIX::runtime)\n"
                "add_executable(c_consumer c_consumer.c)\n"
                "target_link_libraries(c_consumer PRIVATE ABIX::c)\n"
                "add_executable(dll_consumer dll_consumer.cpp)\n"
                "target_link_libraries(dll_consumer PRIVATE ABIX::dll)\n"
                "add_executable(aggregate_consumer aggregate_consumer.cpp)\n"
                "target_link_libraries(aggregate_consumer PRIVATE ABIX::ABIX)\n"
                "add_executable(lifetime_rcu_consumer lifetime_rcu.cpp)\n"
                "target_link_libraries(lifetime_rcu_consumer PRIVATE ABIX::lifetime_rcu)\n"
            )
        with open(os.path.join(consumer, "main.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/ABIX.h>\n"
                "#include <stdio.h>\n"
                "int main() {\n"
                '    const auto id = skl::abix::model::canonical_type_id("prim:i32");\n'
                "    // Touch both state-owner libraries so the installed umbrella is\n"
                "    // verified to link rcu and pool, not just headers.\n"
                "    const auto module = skl::abix::poly::next_module_instance_id();\n"
                "    (void)skl::abix::runtime::SlotPool::instance();\n"
                '    printf("runtime package ok %llu %llu\\n", static_cast<unsigned long long>(id.lo),\n'
                "        static_cast<unsigned long long>(module));\n"
                "    return 0;\n"
                "}\n"
            )

        with open(os.path.join(consumer, "c_consumer.c"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/CABI/CAPI.h>\n"
                "#include <SKL/ABIX/CAPI.h>\n"
                "#include <stdio.h>\n"
                "int main(void) {\n"
                "    if (abix_runtime_abi_version() != ABIX_RUNTIME_ABI_VERSION) return 1;\n"
                "    if (abix_runtime_process() == NULL) return 2;\n"
                '    printf("c api package ok\\n");\n'
                "    return 0;\n"
                "}\n"
            )

        with open(os.path.join(consumer, "dll_consumer.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/DLL/DLL.h>\n"
                "#include <stdio.h>\n"
                "int main() {\n"
                "    skl::abix::dll::Object object;\n"
                "    if (object.is_loaded()) return 1;\n"
                '    printf("dll package ok\\n");\n'
                "    return 0;\n"
                "}\n"
            )

        with open(os.path.join(consumer, "aggregate_consumer.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/ABIX.h>\n"
                "#include <stdio.h>\n"
                "int main() {\n"
                "    skl::abix::dll::Object object;\n"
                "    if (object.is_loaded()) return 1;\n"
                '    printf("aggregate package ok\\n");\n'
                "    return 0;\n"
                "}\n"
            )

        with open(os.path.join(consumer, "lifetime_rcu.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/Lifetime/Rcu.h>\n"
                "#include <stdio.h>\n"
                "struct Probe { int id; };\n"
                "static void reclaim(void *p) noexcept { delete static_cast<Probe *>(p); }\n"
                "int main() {\n"
                "    skl::abix::lifetime::RcuSlot<Probe> slot(reclaim);\n"
                "    if (slot.publish(new Probe{5}) != skl::abix::lifetime::Outcome::ok) return 1;\n"
                "    { auto h = slot.acquire(); if (!h || h->id != 5) return 1; }\n"
                "    if (slot.unload() != skl::abix::lifetime::Outcome::ok) return 1;\n"
                '    printf("rcu lifetime package ok\\n");\n'
                "    return 0;\n"
                "}\n"
            )

        configure = [
            cmake,
            "-S",
            consumer,
            "-B",
            os.path.join(consumer, "build"),
            f"-DCMAKE_PREFIX_PATH={prefix}",
            "-DCMAKE_DISABLE_FIND_PACKAGE_fmt=TRUE",
            "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF",
            "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF",
        ]
        if args.cxx:
            configure.append(f"-DCMAKE_CXX_COMPILER={args.cxx}")
        if args.cc:
            configure.append(f"-DCMAKE_C_COMPILER={args.cc}")
        # Debian/Ubuntu link with --as-needed by default. Force it here so the
        # package test proves the installed libraries carry their own $ORIGIN
        # rpath instead of relying on the consumer's direct NEEDED set.
        if sys.platform.startswith("linux"):
            configure.append("-DCMAKE_EXE_LINKER_FLAGS=-Wl,--as-needed")
        run(configure)
        run([cmake, "--build", os.path.join(consumer, "build")])
        consumer_env = runtime_env(os.path.join(prefix, "bin"))
        result = run([os.path.join(consumer, "build", "consumer")], env=consumer_env)
        if "runtime package ok" not in result.stdout:
            print("  [FAIL] runtime package consumer did not run")
            return 1
        result = run([os.path.join(consumer, "build", "c_consumer")], env=consumer_env)
        if "c api package ok" not in result.stdout:
            print("  [FAIL] ABIX::c consumer did not run")
            return 1
        result = run([os.path.join(consumer, "build", "dll_consumer")], env=consumer_env)
        if "dll package ok" not in result.stdout:
            print("  [FAIL] ABIX::dll consumer did not run")
            return 1
        result = run([os.path.join(consumer, "build", "aggregate_consumer")], env=consumer_env)
        if "aggregate package ok" not in result.stdout:
            print("  [FAIL] ABIX::ABIX consumer did not run")
            return 1
        result = run([os.path.join(consumer, "build", "lifetime_rcu_consumer")], env=consumer_env)
        if "rcu lifetime package ok" not in result.stdout:
            print("  [FAIL] ABIX::lifetime_rcu consumer did not run")
            return 1
        print("  [PASS] runtime-only ABIX package configured, built and ran without fmt (C++ and C)")

        # The composable layers must be consumable without asking for the
        # runtime. `loader` must not need an ABIX runtime link, and `contract`
        # must not need the OS loader either.
        composed = os.path.join(work, "composed")
        os.makedirs(composed)
        with open(os.path.join(composed, "CMakeLists.txt"), "w", encoding="utf-8") as handle:
            handle.write(
                "cmake_minimum_required(VERSION 3.20)\n"
                "project(abix_composed_consumer LANGUAGES CXX)\n"
                "find_package(ABIX 0.6.0 CONFIG REQUIRED COMPONENTS loader contract lifetime wasm)\n"
                "add_executable(loader_consumer loader.cpp)\n"
                "target_link_libraries(loader_consumer PRIVATE ABIX::loader)\n"
                "add_executable(contract_consumer contract.cpp)\n"
                "target_link_libraries(contract_consumer PRIVATE ABIX::contract)\n"
                "add_executable(lifetime_consumer lifetime.cpp)\n"
                "target_link_libraries(lifetime_consumer PRIVATE ABIX::lifetime)\n"
                "add_executable(wasm_consumer wasm.cpp)\n"
                "target_link_libraries(wasm_consumer PRIVATE ABIX::wasm)\n"
            )
        with open(os.path.join(composed, "loader.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/Loader/Module.h>\n"
                "int main() {\n"
                '    auto opened = skl::abix::loader::Module::open("abix-definitely-missing-module");\n'
                "    return opened.ok() ? 1 : 0;\n"
                "}\n"
            )
        with open(os.path.join(composed, "contract.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/Contract/AbixTable.h>\n"
                "#include <SKL/ABIX/Contract/Null.h>\n"
                "int main() {\n"
                "    static const skl::abix::runtime::Entry entries[] = {\n"
                '        {"add", 0x1234U, 0, 0, skl::abix::runtime::name_hash("add"), 0},\n'
                "    };\n"
                "    static const skl::abix::runtime::Table table{1U, SKL_ABIX_TABLE_MAGIC,\n"
                "        SKL_ABIX_TABLE_FORMAT_VERSION, 0U, entries};\n"
                "    const auto view = skl::abix::contract::AbixTableView::from_table(&table);\n"
                "    skl::abix::runtime::index_t index = ~skl::abix::runtime::index_t{0};\n"
                '    return view.find("add", 0x1234U, 0, index) == skl::abix::contract::LookupResult::ok ? 0 : 1;\n'
                "}\n"
            )
        with open(os.path.join(composed, "lifetime.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/Lifetime/RefCount.h>\n"
                "#include <SKL/ABIX/Lifetime/RwLock.h>\n"
                "struct Probe { int id; };\n"
                "static void reclaim(void *p) noexcept { delete static_cast<Probe *>(p); }\n"
                "int main() {\n"
                "    skl::abix::lifetime::RwLockSlot<Probe> rw(reclaim);\n"
                "    if (rw.publish(new Probe{1}) != skl::abix::lifetime::Outcome::ok) return 1;\n"
                "    { auto h = rw.acquire(); if (!h || h->id != 1) return 1; }\n"
                "    if (rw.unload() != skl::abix::lifetime::Outcome::ok) return 1;\n"
                "    skl::abix::lifetime::RefCountSlot<Probe> rc(reclaim);\n"
                "    if (rc.publish(new Probe{2}) != skl::abix::lifetime::Outcome::ok) return 1;\n"
                "    { auto h = rc.acquire(); if (!h || h->id != 2) return 1; }\n"
                "    return rc.unload() == skl::abix::lifetime::Outcome::ok ? 0 : 1;\n"
                "}\n"
            )
        with open(os.path.join(composed, "wasm.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/CABI/WASM/ABI.h>\n"
                "#include <SKL/ABIX/CABI/WASM/Codec.h>\n"
                "#include <SKL/ABIX/CABI/WASM/Contract.h>\n"
                "int main() {\n"
                "    uint8_t fixed[32] = {};\n"
                "    uint8_t data[32] = {};\n"
                "    uint8_t out[64] = {};\n"
                "    abix_wasm_writer writer;\n"
                "    abix_wasm_writer_init(&writer, fixed, sizeof(fixed), data, sizeof(data));\n"
                "    if (!abix_wasm_write_i32(&writer, 42)) return 1;\n"
                "    uint32_t size = 0;\n"
                "    if (abix_wasm_finish(&writer, out, sizeof(out), &size) != ABIX_WASM_OK) return 1;\n"
                "    if (size != 4 || out[0] != 42) return 1;\n"
                "    const uint8_t body[4] = {0, 0, 0, 0};\n"
                "    const abix_wasm_hash128 id =\n"
                "        abix_wasm_contract_id(1, 1, ABIX_WASM_FEATURES_COPY_IN_OUT, 32, body, sizeof(body));\n"
                "    return id.lo == 0 && id.hi == 0 ? 1 : 0;\n"
                "}\n"
            )
        configure = [
            cmake,
            "-S",
            composed,
            "-B",
            os.path.join(composed, "build"),
            f"-DCMAKE_PREFIX_PATH={prefix}",
            "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF",
            "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF",
        ]
        if args.cxx:
            configure.append(f"-DCMAKE_CXX_COMPILER={args.cxx}")
        run(configure)
        run([cmake, "--build", os.path.join(composed, "build")])
        composed_env = runtime_env(os.path.join(prefix, "bin"))
        run([os.path.join(composed, "build", "loader_consumer")], env=composed_env)
        run([os.path.join(composed, "build", "contract_consumer")], env=composed_env)
        run([os.path.join(composed, "build", "lifetime_consumer")], env=composed_env)
        run([os.path.join(composed, "build", "wasm_consumer")], env=composed_env)
        print("  [PASS] ABIX::loader, ABIX::contract, ABIX::lifetime and ABIX::wasm are independently consumable")

        # 0.6.0 is the super-refactor break boundary. SameMinorVersion accepts
        # 0.6.x and rejects the previous 0.5.x line and future 0.7.x/0.8.x
        # requests.
        if not expect_version_rejected(cmake, prefix, "0.5.1", work, args.cxx):
            return 1
        if not expect_version_rejected(cmake, prefix, "0.7.0", work, args.cxx):
            return 1
        if not expect_version_rejected(cmake, prefix, "0.8.0", work, args.cxx):
            return 1

        # The same runtime target must be consumable from a parent project via
        # add_subdirectory, without installing or building AMC or its tests/DLLs.
        subproject = os.path.join(work, "subproject")
        os.makedirs(subproject)
        # CMake source text treats backslashes as escapes, so pass the Windows
        # path with forward slashes and quote it.
        source_dir = os.path.abspath(args.source_root).replace("\\", "/")
        with open(os.path.join(subproject, "CMakeLists.txt"), "w", encoding="utf-8") as handle:
            handle.write(
                "cmake_minimum_required(VERSION 3.20)\n"
                "project(abix_subproject_consumer LANGUAGES CXX)\n"
                'set(ABIX_BUILD_RUNTIME_ONLY ON CACHE BOOL "" FORCE)\n'
                f'add_subdirectory("{source_dir}" abix)\n'
                "add_executable(consumer main.cpp)\n"
                "target_link_libraries(consumer PRIVATE ABIX::runtime)\n"
            )
        with open(os.path.join(subproject, "main.cpp"), "w", encoding="utf-8") as handle:
            handle.write(
                "#include <SKL/ABIX/Model/ABI.h>\n"
                'int main() { return skl::abix::model::i32 == skl::abix::model::canonical_type_id("prim:i32") ? 0 : 1; }\n'
            )
        configure = [
            cmake,
            "-S",
            subproject,
            "-B",
            os.path.join(subproject, "build"),
            "-DCMAKE_BUILD_TYPE=Release",
        ]
        if args.cxx:
            configure.append(f"-DCMAKE_CXX_COMPILER={args.cxx}")
        run(configure)
        run([cmake, "--build", os.path.join(subproject, "build")])
        run(
            [os.path.join(subproject, "build", "consumer")],
            env=runtime_env(os.path.join(subproject, "build", "bin")),
        )
        print("  [PASS] runtime-only add_subdirectory consumer built and ran")
        return 0
    finally:
        if args.keep_artifacts or os.environ.get("KEEP_ARTIFACTS", "") == "1":
            print(f"  [KEEP] retained artifacts: {work}")
        else:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
