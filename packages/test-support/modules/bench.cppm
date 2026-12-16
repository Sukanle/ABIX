/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

export module abix.test.bench;

import std.compat;
import mcpplibs.mtest.bench;
import abix.test.support;

export namespace abix::test::bench {

inline constexpr double kNanosecond = 1e-9;
inline constexpr double kMicrosecond = 1e-6;
inline constexpr double kMillisecond = 1e-3;

// Formats into a fixed buffer and always NUL-terminates it.
template<std::size_t N, typename... Args>
void format_into(char (&buffer)[N], std::format_string<Args...> spec, Args &&...args) {
    auto out = std::format_to_n(buffer, N - 1, spec, static_cast<Args &&>(args)...);
    *out.out = '\0';
}

template<typename... Args>
void format_into(char *buffer, std::size_t size, std::format_string<Args...> spec, Args &&...args) {
    auto out = std::format_to_n(buffer, size - 1, spec, static_cast<Args &&>(args)...);
    *out.out = '\0';
}

class State {
public:
    struct iterator {
        int value;
        int operator*() const { return value; }
        iterator &operator++() {
            ++value;
            return *this;
        }
        bool operator!=(const iterator &other) const { return value != other.value; }
    };

    explicit State(std::span<const std::int64_t> args = {})
        : arguments(args.begin(), args.end()) {}

    iterator begin() const { return {0}; }
    iterator end() const { return {1}; }

    std::int64_t range(int index) const {
        return index >= 0 && static_cast<std::size_t>(index) < arguments.size() ? arguments[index] : 0;
    }

    std::int64_t iterations() const { return 1; }
    int thread_index() const { return 0; }
    int threads() const { return 1; }

    void PauseTiming() {}
    void ResumeTiming() {}
    void SetItemsProcessed(std::int64_t) {}
    void SetBytesProcessed(std::int64_t) {}
    void SkipWithError(std::string_view message) {
        error = true;
        error_message = message;
    }

    std::map<std::string, double> counters;
    bool error = false;
    std::string error_message;

private:
    std::vector<std::int64_t> arguments;
};

template<typename T>
void DoNotOptimize(const T &value) {
    mcpplibs::mtest::bench::keep(value);
}

inline void ClobberMemory() { __asm__ __volatile__("" ::: "memory"); }

// Skips the current benchmark when a plugin is unavailable.
template<typename Object>
bool require_plugin(State &state, Object &lib, std::string_view name) {
    std::string reason;
    if (abix::test::load_plugin(lib, name, reason)) return true;
    state.SkipWithError(reason);
    return false;
}

using Function = std::function<void(State &)>;

struct Registrar {
    Registrar(std::string n, Function f)
        : name(std::move(n))
        , function(std::move(f)) {}

    Registrar *operator->() { return this; }

    Registrar *Arg(std::int64_t value) {
        arguments.push_back(value);
        return this;
    }
    Registrar *Args(std::initializer_list<std::int64_t> values) {
        argument_sets.emplace_back(values);
        return this;
    }
    Registrar *Range(std::int64_t, std::int64_t) { return this; }
    Registrar *Threads(int value) {
        thread_counts.push_back(value);
        return this;
    }
    Registrar *Name(std::string value) {
        name = std::move(value);
        return this;
    }
    Registrar *Unit(std::int64_t) { return this; }
    Registrar *Iterations(std::int64_t) { return this; }
    Registrar *UseRealTime() { return this; }
    Registrar *Repetitions(std::int64_t) { return this; }
    Registrar *DisplayAggregatesOnly(bool) { return this; }

    std::string name;
    Function function;
    std::vector<std::int64_t> arguments;
    std::vector<std::vector<std::int64_t>> argument_sets;
    std::vector<int> thread_counts;
};

inline std::vector<Registrar *> &registry() {
    static std::vector<Registrar *> entries;
    return entries;
}

inline Registrar *add(std::string_view name, Function function) {
    auto *entry = new Registrar(std::string(name), std::move(function));
    registry().push_back(entry);
    return entry;
}

inline Registrar *RegisterBenchmark(std::string_view name, Function function) { return add(name, std::move(function)); }

void run_all();

inline void Initialize(int *, char **) {}
inline bool ReportUnrecognizedArguments(int, char **) { return false; }
inline void RunSpecifiedBenchmarks() { run_all(); }
inline void Shutdown() {}
inline void MaybeReenterWithoutASLR(int, char **) {}

}   // namespace abix::test::bench

export namespace abix::test::bench {

void run_all() {
    for (Registrar *entry : registry()) {
        std::vector<std::vector<std::int64_t>> argument_sets = entry->argument_sets;
        if (argument_sets.empty()) {
            if (entry->arguments.empty()) {
                argument_sets.push_back({});
            } else if (entry->arguments.size() == 1) {
                for (auto value : entry->arguments)
                    argument_sets.push_back({value});
            } else {
                argument_sets.push_back(entry->arguments);
            }
        }
        for (const auto &arguments : argument_sets) {
            std::string name = entry->name;
            if (!arguments.empty()) {
                name += "/";
                for (std::size_t i = 0; i < arguments.size(); ++i) {
                    if (i != 0) name += ",";
                    name += std::to_string(arguments[i]);
                }
            }
            mcpplibs::mtest::bench::measure(name, [&] {
                State state(arguments);
                entry->function(state);
                if (state.error) mcpplibs::mtest::skip(state.error_message);
            });
        }
    }
}

}   // namespace abix::test::bench
