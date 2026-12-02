#!/usr/bin/env python3
"""Build and run the ABIX cross-compiler ABI matrix.

The fixture in this directory is deliberately small and C-ABI only:

  provider.cpp   compiled by toolchain P, exports the manifest, an adapter and
                 a runtime/layout probe
  host.cpp       compiled by toolchain H, loads P's provider and checks the C
                 ABI surface
  c_consumer.c   compiled as C, checks the C-valid headers

For every (host, runtime, provider) combination the runner starts H's host with
R's libabix-runtime on the library path and P's provider path. That covers the
two directions that matter:

  * a Clang-built host calling a GCC-built libabix-runtime, and vice versa;
  * a Clang-built provider's inline Domain/allocator calls landing in a
    GCC-built libabix-runtime, and vice versa.

The matrix does not reimplement the full test suite. It is the acceptance gate
for the C ABI boundary; the normal `ctest` suite still owns behaviour.
"""

import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(os.path.dirname(HERE))


def run(command, env=None, cwd=None, check=True):
    result = subprocess.run(command, env=env, cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        print("command failed:", " ".join(command), file=sys.stderr)
        if result.stdout:
            print(result.stdout, file=sys.stderr)
        if result.stderr:
            print(result.stderr, file=sys.stderr)
        raise RuntimeError(command[0] + " failed")
    return result


def shared_library_suffix():
    if sys.platform == "win32":
        return ".dll"
    if sys.platform == "darwin":
        return ".dylib"
    return ".so"


def executable_suffix():
    return ".exe" if sys.platform == "win32" else ""


def derive_cc(cxx):
    name = os.path.basename(cxx)
    if name.startswith("g++"):
        name = "gcc" + name[3:]
    elif name.startswith("clang++"):
        name = "clang" + name[7:]
    elif name.startswith("c++"):
        name = "cc" + name[3:]
    elif name.endswith("++"):
        name = name[:-2]
    else:
        name = name.replace("++", "")
    candidate = shutil.which(name)
    return candidate if candidate else None


class Toolchain:
    def __init__(self, name, cxx, cxx_flags=None):
        self.name = name
        self.cxx = shutil.which(cxx) or cxx
        self.cc = derive_cc(self.cxx)
        self.cxx_flags = list(cxx_flags or [])
        self.build_dir = None

    @property
    def available(self):
        return os.path.exists(self.cxx) and self.cc is not None

    def cmake_flags(self):
        flags = [
            "-DCMAKE_CXX_COMPILER=" + self.cxx,
            "-DCMAKE_C_COMPILER=" + self.cc,
        ]
        if self.cxx_flags:
            joined = " ".join(self.cxx_flags)
            flags.extend(
                [
                    "-DCMAKE_CXX_FLAGS=" + joined,
                    "-DCMAKE_EXE_LINKER_FLAGS=" + joined,
                    "-DCMAKE_SHARED_LINKER_FLAGS=" + joined,
                ]
            )
        return flags


def libcxx_available(cxx):
    """Return True when the compiler can compile and link a trivial libc++ TU."""
    with tempfile.TemporaryDirectory(prefix="abix-libcxx-") as work:
        source = os.path.join(work, "probe.cpp")
        with open(source, "w", encoding="utf-8") as handle:
            handle.write("int main() { return 0; }\n")
        result = subprocess.run(
            [cxx, "-stdlib=libc++", source, "-o", os.path.join(work, "probe")],
            capture_output=True,
            text=True,
        )
        return result.returncode == 0


def artifact_paths(toolchain):
    lib_dir = os.path.join(toolchain.build_dir, "lib")
    bin_dir = os.path.join(toolchain.build_dir, "bin")
    suffix = shared_library_suffix()
    return {
        "lib_dir": lib_dir,
        "bin_dir": bin_dir,
        "provider": os.path.join(bin_dir, "abix_cross_provider" + suffix),
        "host": os.path.join(bin_dir, "abix_cross_host" + executable_suffix()),
        "c_consumer": os.path.join(bin_dir, "abix_cross_c_consumer" + executable_suffix()),
        "runtime_rcu": os.path.join(lib_dir, "libabix-runtime-rcu" + suffix),
        "runtime_pool": os.path.join(lib_dir, "libabix-runtime-pool" + suffix),
    }


def configure_and_build(root, build_root, toolchain, jobs, reuse):
    build_dir = os.path.join(build_root, toolchain.name)
    toolchain.build_dir = build_dir
    if os.path.isdir(build_dir) and not reuse:
        shutil.rmtree(build_dir)

    configure = [
        "cmake",
        "-S",
        root,
        "-B",
        build_dir,
        "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_TESTING=OFF",
        "-DBUILD_BENCHMARKS=OFF",
        "-DABIX_INSTALL=OFF",
        "-DABIX_BUILD_CROSS_COMPILER_FIXTURE=ON",
    ]
    if shutil.which("ninja"):
        configure.extend(["-G", "Ninja"])
    configure.extend(toolchain.cmake_flags())
    run(configure)

    run(
        [
            "cmake",
            "--build",
            build_dir,
            "--target",
            "abix_cross_host",
            "abix_cross_provider",
            "abix_cross_c_consumer",
            "--parallel",
            str(jobs),
        ]
    )
    return artifact_paths(toolchain)


def library_env(lib_dir):
    env = os.environ.copy()
    if sys.platform == "win32":
        key = "PATH"
    elif sys.platform == "darwin":
        key = "DYLD_LIBRARY_PATH"
    else:
        key = "LD_LIBRARY_PATH"
    env[key] = lib_dir + os.pathsep + env.get(key, "")
    return env


def summarize(output):
    for line in output.splitlines():
        if line.startswith("CROSS_RESULT") or line.startswith("C_CONSUMER_RESULT"):
            return line.strip()
    return "no result line"


def loaded_runtime(output):
    for line in output.splitlines():
        if line.startswith("RUNTIME_LIB "):
            return line[len("RUNTIME_LIB ") :].strip()
    return None


def run_host(host, runtime, provider):
    runtime_dir = os.path.realpath(artifact_paths(runtime)["lib_dir"])
    env = library_env(runtime_dir)
    result = subprocess.run(
        [artifact_paths(host)["host"], artifact_paths(provider)["provider"]],
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
    )
    output = result.stdout + result.stderr
    ok = result.returncode == 0
    summary = summarize(result.stdout)
    loaded = loaded_runtime(output)
    if loaded is not None:
        # The matrix only means something if the loader picked the requested
        # runtime build rather than the host's own RUNPATH.
        expected = runtime_dir + os.sep
        if not os.path.realpath(loaded).startswith(expected):
            ok = False
            summary = f"loader chose {loaded}, expected under {runtime_dir}"
    return ok, output, summary, loaded


def run_c_consumer(consumer, provider):
    env = library_env(artifact_paths(consumer)["lib_dir"])
    result = subprocess.run(
        [artifact_paths(consumer)["c_consumer"], artifact_paths(provider)["provider"]],
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
    )
    return result.returncode == 0, result.stdout + result.stderr, summarize(result.stdout)


def print_matrix(rows):
    host_width = max([len("host")] + [len(row["host"]) for row in rows])
    runtime_width = max([len("runtime")] + [len(row["runtime"]) for row in rows])
    provider_width = max([len("provider")] + [len(row["provider"]) for row in rows])
    print()
    print(f"{'host':<{host_width}}  {'runtime':<{runtime_width}}  {'provider':<{provider_width}}  result")
    print(f"{'-' * host_width}  {'-' * runtime_width}  {'-' * provider_width}  ------")
    for row in rows:
        print(
            f"{row['host']:<{host_width}}  {row['runtime']:<{runtime_width}}  "
            f"{row['provider']:<{provider_width}}  {'PASS' if row['ok'] else 'FAIL'}  {row['summary']}"
        )
    print()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", default=PROJECT_ROOT, help="ABIX source root")
    parser.add_argument("--build-root", default=None, help="matrix build directory (default: <root>/build/cross-compiler)")
    parser.add_argument("--gcc", default="g++", help="GCC C++ driver")
    parser.add_argument("--clang", default="clang++", help="Clang C++ driver")
    parser.add_argument("--no-libcxx", action="store_true", help="skip the clang -stdlib=libc++ toolchain")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--reuse", action="store_true", help="reuse existing matrix build directories")
    parser.add_argument("--json", default=None, help="write the matrix result as JSON")
    args = parser.parse_args()

    root = os.path.abspath(args.root)
    build_root = os.path.abspath(args.build_root or os.path.join(root, "build", "cross-compiler"))

    candidates = [
        Toolchain("gcc", args.gcc),
        Toolchain("clang", args.clang),
    ]
    if not args.no_libcxx:
        clangxx = shutil.which(args.clang)
        if clangxx and libcxx_available(clangxx):
            candidates.append(Toolchain("clang-libcxx", clangxx, ["-stdlib=libc++"]))
        else:
            print("note: clang -stdlib=libc++ is unavailable; skipping that toolchain")

    toolchains = [toolchain for toolchain in candidates if toolchain.available]
    for toolchain in candidates:
        if not toolchain.available:
            print(f"note: {toolchain.name} is unavailable ({toolchain.cxx}); skipping")

    if not toolchains:
        print("error: no usable C/C++ toolchain found", file=sys.stderr)
        return 2

    print("toolchains:")
    for toolchain in toolchains:
        print(f"  {toolchain.name:<14} cxx={toolchain.cxx} cc={toolchain.cc}")
    print()

    artifacts = {}
    try:
        for toolchain in toolchains:
            print(f"building {toolchain.name} ...", flush=True)
            artifacts[toolchain.name] = configure_and_build(
                root, build_root, toolchain, args.jobs, args.reuse
            )
            missing = [
                key
                for key in ("provider", "host", "c_consumer", "runtime_rcu")
                if not os.path.exists(artifacts[toolchain.name][key])
            ]
            if missing:
                print(f"error: {toolchain.name} is missing artifacts: {', '.join(missing)}", file=sys.stderr)
                return 2
    except (OSError, RuntimeError) as error:
        print(f"build failed: {error}", file=sys.stderr)
        return 2

    rows = []
    for host in toolchains:
        for runtime in toolchains:
            for provider in toolchains:
                try:
                    ok, output, summary, loaded = run_host(host, runtime, provider)
                except subprocess.TimeoutExpired:
                    ok, output, summary, loaded = False, "timed out after 120s", "timeout", None
                rows.append(
                    {
                        "host": host.name,
                        "runtime": runtime.name,
                        "provider": provider.name,
                        "runtime_lib": loaded,
                        "ok": ok,
                        "summary": summary,
                        "output": output,
                    }
                )

    consumer_rows = []
    for consumer in toolchains:
        for provider in toolchains:
            try:
                ok, output, summary = run_c_consumer(consumer, provider)
            except subprocess.TimeoutExpired:
                ok, output, summary = False, "timed out after 120s", "timeout"
            consumer_rows.append(
                {"consumer": consumer.name, "provider": provider.name, "ok": ok, "summary": summary, "output": output}
            )

    print_matrix(rows)
    for row in consumer_rows:
        print(
            f"C consumer ({row['consumer']:<14}) provider {row['provider']:<14} "
            f"{'PASS' if row['ok'] else 'FAIL'}  {row['summary']}"
        )
    print()

    failures = [row for row in rows if not row["ok"]] + [row for row in consumer_rows if not row["ok"]]
    if failures:
        print("failures:")
        for row in failures:
            label = (
                f"{row['host']} host / {row['runtime']} runtime / {row['provider']} provider"
                if "host" in row
                else f"{row['consumer']} C consumer / {row['provider']} provider"
            )
            print(f"\n--- {label} ---")
            print(row["output"].rstrip())
        print()

    report = {
        "toolchains": [toolchain.name for toolchain in toolchains],
        "matrix": [{key: value for key, value in row.items() if key != "output"} for row in rows],
        "c_consumer": [{key: value for key, value in row.items() if key != "output"} for row in consumer_rows],
        "passed": not failures,
    }
    if args.json:
        with open(args.json, "w", encoding="utf-8") as handle:
            json.dump(report, handle, indent=2)
        print(f"wrote {args.json}")

    passed = sum(1 for row in rows if row["ok"])
    print(f"{passed}/{len(rows)} host/runtime/provider combinations passed")
    print(f"{sum(1 for row in consumer_rows if row['ok'])}/{len(consumer_rows)} C consumers passed")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
