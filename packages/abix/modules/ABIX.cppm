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

export module skl.abix;

export import skl.abix.conf;
export import skl.abix.utils;
export import skl.abix.error;
export import skl.abix.std;
export import skl.abix.model;
export import skl.abix.metadata;
export import skl.abix.proxy;
export import skl.abix.runtime;
export import skl.abix.rcu;
export import skl.abix.lifetime;
export import skl.abix.loader;
export import skl.abix.dll;
export import skl.abix.interface;
export import skl.abix.bridge;
export import skl.abix.binary;

export namespace skl::abix {
void abix_umbrella_anchor() noexcept {}
}   // namespace skl::abix
