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

/*
 * A dependency-free plain C shared library. The loader C ABI tests use it to
 * prove that `abix_module_open` does not require an ABIX table, a C++ module,
 * or any ABIX runtime library in the consumer.
 */

#if defined(_WIN32)
#  define PLAIN_C_DLL_API __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#  define PLAIN_C_DLL_API __attribute__((visibility("default")))
#else
#  define PLAIN_C_DLL_API
#endif

PLAIN_C_DLL_API int plain_add(int a, int b) { return a + b; }

PLAIN_C_DLL_API const char *plain_name(void) { return "plain_c_dll"; }
