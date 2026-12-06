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
#ifndef ABIX_TEST_CROSS_COMPILER_PROBE_H
#define ABIX_TEST_CROSS_COMPILER_PROBE_H

/*
 * Shared by the host and the provider of the cross-compiler acceptance fixture.
 * Everything here is plain C so the same file can be included by a C consumer.
 *
 * The provider is compiled by one toolchain, the host by another, and the two
 * processes share only the C ABI surface: this record, the module manifest, the
 * interface adapter table and the process-wide runtime handles. Nothing in this
 * file describes a C++ class.
 */

#include <stdint.h>

#define ABIX_CROSS_PROBE_SYMBOL "abix_cross_probe"
#define ABIX_CROSS_INSTANCE_SYMBOL "abix_cross_instance"

#define ABIX_CROSS_ADD_BASE 100
#define ABIX_CROSS_ADD_ARG 22

#define ABIX_CROSS_IFACE_LO UINT64_C(0x0123456789abcdef)
#define ABIX_CROSS_IFACE_HI UINT64_C(0xfedcba9876543210)
#define ABIX_CROSS_IFACE_VERSION 1u

#define ABIX_CROSS_METHOD_SIG_LO UINT64_C(0x1122334455667788)
#define ABIX_CROSS_METHOD_SIG_HI UINT64_C(0x99aabbccddeeff00)

typedef const void *(*abix_cross_instance_fn)(void);
typedef int32_t (*abix_cross_add_fn)(const void *, int32_t);

typedef struct abix_cross_layout {
    uint32_t probe_size;
    uint32_t owner_handle_size;
    uint32_t owner_handle_destroy_offset;
    uint32_t owner_handle_module_instance_offset;
    uint32_t module_manifest_size;
    uint32_t interface_manifest_entry_size;
    uint32_t interface_method_size;
    uint32_t rcu_layout_size;
    /* The one C++ object still shared across images today. Its size/alignment
     * are not a C ABI, so the fixture pins them while the matrix still uses the
     * inline Domain path. */
    uint32_t domain_size;
    uint32_t domain_align;
    uint32_t lockguard_size;
    uint32_t domain_api_size;
} abix_cross_layout;

typedef struct abix_cross_probe_record {
    /* Runtime C ABI, read through the library that is loaded in the process. */ uint32_t runtime_abi_version;
    uint32_t rcu_layout_version;
    uint32_t rcu_max_readers;
    uint32_t rcu_cache_line_size;
    uint32_t rcu_thread_state_size;
    uint32_t rcu_epoch_size;
    uint32_t rcu_epoch_align;
    uint32_t domain_enter_ok;
    uint32_t domain_reenter_ok;
    uint32_t domain_api_ok;

    /* Wire/ABI layout facts the provider observed while compiling. */
    abix_cross_layout layout;
    uint32_t manifest_version;

    /* Allocated by the provider through the process-wide allocator, freed by
     * the host. The bytes are filled with 0xA5. */
    uint64_t allocator_size;
    void *allocator_ptr;
} abix_cross_probe_record;

#endif /* ABIX_TEST_CROSS_COMPILER_PROBE_H */
