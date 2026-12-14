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

export module skl.abix.interface;

export import skl.abix.proxy;

export import :module;
export import :lease;
export import :module.catalog;
export import :owner;
export import :owner.lease;
export import :module.id;
export import :module.table;
export import :discovery;

export namespace skl::abix::poly {
void abix_interface_anchor() noexcept {}
}   // namespace skl::abix::poly
