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
#include <stdio.h>
#include <string.h>

#include "SKL/ABIX/Loader/Module.h"

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <module>\n", argv[0]);
        return 2;
    }

    auto opened = skl::abix::loader::Module::open(argv[1]);
    if (!opened) {
        fprintf(stderr, "Module::open failed\n");
        return 1;
    }
    skl::abix::loader::Module module = static_cast<skl::abix::loader::Module &&>(*opened);

    if (!module.is_open() || module.native() == nullptr) {
        fprintf(stderr, "module is not open\n");
        return 1;
    }
    if (module.path() == nullptr || strcmp(module.path(), argv[1]) != 0) {
        fprintf(stderr, "module path was not preserved\n");
        return 1;
    }

    using add_fn = int (*)(int, int);
    auto *symbol = module.symbol("abix_loader_probe_add");
    if (symbol == nullptr) {
        fprintf(stderr, "symbol lookup failed\n");
        return 1;
    }
    auto add = reinterpret_cast<add_fn>(symbol);
    if (add(2, 3) != 5) {
        fprintf(stderr, "unexpected symbol result\n");
        return 1;
    }

    if (!module.close()) {
        fprintf(stderr, "Module::close failed\n");
        return 1;
    }
    if (module.symbol("abix_loader_probe_add") != nullptr || module.native() != nullptr) {
        fprintf(stderr, "symbol/native still available after close\n");
        return 1;
    }
    return 0;
}
