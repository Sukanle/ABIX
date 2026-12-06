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
#ifndef SKL_ABIX_LOADER_OPTIONS_H
#define SKL_ABIX_LOADER_OPTIONS_H

namespace skl::abix::loader {

// Platform loading options for `loader::Module`. The defaults match the
// historical `RTLD_NOW | RTLD_LOCAL` / `LoadLibraryW` behaviour.
//
// `dll::LoadOptions` keeps its own mode field (contract/raw/automatic); this
// type is deliberately the smaller OS-level subset so the loader can be used
// without the contract or lifetime layers.
struct Options {
    bool lazy = false;       // POSIX: RTLD_LAZY; Windows: no-op (/DELAYLOAD is link-time)
    bool global = false;     // POSIX: RTLD_GLOBAL; Windows: no-op
    bool nodelete = false;   // POSIX: RTLD_NODELETE; Windows: pin the module
};

}   // namespace skl::abix::loader

#endif   // SKL_ABIX_LOADER_OPTIONS_H
