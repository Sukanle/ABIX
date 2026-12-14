module;

#ifndef SKL_ABIX_INTERFACE_REGISTRY_CAPACITY
#  define SKL_ABIX_INTERFACE_REGISTRY_CAPACITY 256U
#endif
#ifndef SKL_ABIX_INTERFACE_REF_METHODS
#  define SKL_ABIX_INTERFACE_REF_METHODS 64U
#endif

#ifndef SKL_ABIX_MODULE_REGISTRY_CAPACITY
#  define SKL_ABIX_MODULE_REGISTRY_CAPACITY 64U
#endif
#ifndef SKL_ABIX_MODULE_INTERFACE_CAPACITY
#  define SKL_ABIX_MODULE_INTERFACE_CAPACITY 512U
#endif

#ifndef SKL_ABIX_MODULE_TABLE_CAPACITY
#  define SKL_ABIX_MODULE_TABLE_CAPACITY 64U
#endif
#ifndef SKL_ABIX_METADATA_REGISTRY_CAPACITY
#  define SKL_ABIX_METADATA_REGISTRY_CAPACITY 256U
#endif
#ifndef SKL_ABIX_RUNTIME_REGISTRY_CAPACITY
#  define SKL_ABIX_RUNTIME_REGISTRY_CAPACITY 256U
#endif

#ifndef SKL_ABIX_HASH_THRESHOLD
#  define SKL_ABIX_HASH_THRESHOLD 64U
#endif

#ifndef SKL_ABIX_RCU_EPOCH_BATCH
#  define SKL_ABIX_RCU_EPOCH_BATCH 8U
#endif
#ifndef SKL_ABIX_CACHE_LINE_SIZE
#  define SKL_ABIX_CACHE_LINE_SIZE 64U
#endif
#ifndef SKL_ABIX_RCU_BATCH_PUBLISH
#  define SKL_ABIX_RCU_BATCH_PUBLISH 64U
#endif
#ifndef SKL_ABIX_RCU_ENABLE_STATS
#  define SKL_ABIX_RCU_ENABLE_STATS 0U
#endif
#ifndef SKL_ABIX_RCU_MAX_READERS
#  define SKL_ABIX_RCU_MAX_READERS 4'096U
#endif
#ifndef SKL_ABIX_HASH_POOL_MIN_SLOTS
#  define SKL_ABIX_HASH_POOL_MIN_SLOTS 4'096U
#endif
#ifndef SKL_ABIX_HASH_POOL_MAX_SLOTS
#  define SKL_ABIX_HASH_POOL_MAX_SLOTS (1U << 20)
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#  define SKL_ABIX_DLL_SUFFIX ".dll"
#  define SKL_ABIX_PATHSEPARATOR '\\'
#elif defined(__APPLE__)
#  define SKL_ABIX_DLL_SUFFIX ".dylib"
#  define SKL_ABIX_PATHSEPARATOR '/'
#else
#  define SKL_ABIX_DLL_SUFFIX ".so"
#  define SKL_ABIX_PATHSEPARATOR '/'
#endif

// Host-tunable interface capacities (CAP-01). These are explicit defaults, not
// hidden maxima: a host with a larger plugin set overrides them in its build.
#ifndef SKL_ABIX_INTERFACE_REGISTRY_CAPACITY
#  define SKL_ABIX_INTERFACE_REGISTRY_CAPACITY 256
#endif
#ifndef SKL_ABIX_INTERFACE_REF_METHODS
#  define SKL_ABIX_INTERFACE_REF_METHODS 64
#endif
#ifndef SKL_ABIX_MODULE_REGISTRY_CAPACITY
#  define SKL_ABIX_MODULE_REGISTRY_CAPACITY 64
#endif
#ifndef SKL_ABIX_MODULE_INTERFACE_CAPACITY
#  define SKL_ABIX_MODULE_INTERFACE_CAPACITY 512
#endif

#undef SKL_ABIX_VERSION
#define SKL_ABIX_VERSION(version_name, major, minor, patch)                                                       \
    inline constexpr uint8_t version_name##_VERSION_MAJOR = major##U;                                             \
    inline constexpr uint8_t version_name##_VERSION_MINOR = minor##U;                                             \
    inline constexpr uint8_t version_name##_VERSION_PATCH = patch##U;                                             \
    inline constexpr uint32_t version_name##_VERSION =                                                            \
        version_number(version_name##_VERSION_MAJOR, version_name##_VERSION_MINOR, version_name##_VERSION_PATCH); \
    inline constexpr std::string_view version_name##_VERSION_STR = #major "." #minor "." #patch;


export module skl.abix.conf;

import std.compat;

export namespace skl::abix {

// C++23 consteval replacement for SKL_ABIX_VERSION_NUMBER. The macro remains
// for C headers and preprocessor expressions.
consteval uint32_t version_number(uint8_t major, uint8_t minor, uint8_t patch) noexcept {
    return (major % 100U) * 10'000'000U + (minor % 100U) * 100'000U + (patch % 100'000U);
}

inline constexpr std::string_view DLL_SUFFIX = SKL_ABIX_DLL_SUFFIX;
inline constexpr char PATHSEPARATOR = SKL_ABIX_PATHSEPARATOR;

// LoadOptions contract version.
SKL_ABIX_VERSION(LOAD_OPTIONS, 0, 1, 0)

// Project and artifact versions. These mirror the macro surface in
// SKL/ABIX/Macros.h; C consumers still use the macros, C++ consumers may use
// these constants.
SKL_ABIX_VERSION(PROJECT, 0, 6, 0)

SKL_ABIX_VERSION(FORMAT, 0, 4, 0)

// Runtime / table / metadata contract versions.
SKL_ABIX_VERSION(RUNTIME_ABI, 0, 3, 0)
SKL_ABIX_VERSION(DOMAIN_API, 0, 2, 0)
SKL_ABIX_VERSION(RCU_LAYOUT, 0, 1, 0)
SKL_ABIX_VERSION(TABLE_FORMAT, 0, 1, 0)
SKL_ABIX_VERSION(BOOTSTRAP_FORMAT, 0, 1, 0)
SKL_ABIX_VERSION(MANIFEST, 0, 1, 0)
SKL_ABIX_VERSION(ALLOCATOR_ABI, 0, 1, 0)
SKL_ABIX_VERSION(BINARY_ABI, 0, 1, 0)
SKL_ABIX_VERSION(INTERFACE_CONTRACT, 0, 1, 0)
SKL_ABIX_VERSION(INTERFACE_LIFECYCLE, 0, 1, 0)
SKL_ABIX_VERSION(OWNER_ABI, 0, 1, 0)
SKL_ABIX_VERSION(OWNER_LEASE_ABI, 0, 1, 0)
SKL_ABIX_VERSION(LEASE_API, 0, 1, 0)
SKL_ABIX_VERSION(SEARCH_API, 0, 1, 0)
SKL_ABIX_VERSION(C_API, 0, 1, 0)

// Identity / sentinel values.
inline constexpr size_t MAGIC64 = 0XFDFDFDFDFDFDFDFDULL;
inline constexpr size_t TABLE_MAGIC = 0XAB1E7A81ULL;
inline constexpr uint32_t ENTRY_HOT = 0X1U;
inline constexpr uint32_t BOOTSTRAP_LITTLE_ENDIAN = 0X1U;
inline constexpr size_t CLOSURE_MAGIC = 0XF2A0B1C2D3E4F5A6ULL;
inline constexpr uint32_t HASH_SLOT_EMPTY = ~0U;
inline constexpr std::string_view TABLE_GETTER = "abi_get_table";

// Fixed capacities and policy defaults.
inline constexpr uint32_t RCU_EPOCH_BATCH = SKL_ABIX_RCU_EPOCH_BATCH;
inline constexpr uint32_t RCU_BATCH_PUBLISH = SKL_ABIX_RCU_BATCH_PUBLISH;
inline constexpr uint32_t RCU_MAX_READERS = SKL_ABIX_RCU_MAX_READERS;
inline constexpr uint32_t CACHE_LINE_SIZE = SKL_ABIX_CACHE_LINE_SIZE;
inline constexpr uint32_t HASH_THRESHOLD = SKL_ABIX_HASH_THRESHOLD;


// The hash-index benchmarks measure all of it: `--reclaim` for the
// reclaim cadence, `--pattern` for the reload cadence itself, and an emptied
// window (-DSKL_ABIX_HASH_POOL_MIN_SLOTS=4294967295U) for the pool-on/pool-off
// comparison.
inline constexpr size_t HASH_POOL_MIN_SLOTS = SKL_ABIX_HASH_POOL_MIN_SLOTS;
inline constexpr size_t HASH_POOL_MAX_SLOTS = SKL_ABIX_HASH_POOL_MAX_SLOTS;

inline constexpr size_t INTERFACE_REGISTRY_CAPACITY = SKL_ABIX_INTERFACE_REGISTRY_CAPACITY;
inline constexpr size_t INTERFACE_REF_METHODS = SKL_ABIX_INTERFACE_REF_METHODS;
inline constexpr size_t MODULE_REGISTRY_CAPACITY = SKL_ABIX_MODULE_REGISTRY_CAPACITY;
inline constexpr size_t MODULE_INTERFACE_CAPACITY = SKL_ABIX_MODULE_INTERFACE_CAPACITY;
inline constexpr size_t MODULE_TABLE_CAPACITY = SKL_ABIX_MODULE_TABLE_CAPACITY;
inline constexpr size_t METADATA_REGISTRY_CAPACITY = SKL_ABIX_METADATA_REGISTRY_CAPACITY;
inline constexpr size_t RUNTIME_REGISTRY_CAPACITY = SKL_ABIX_RUNTIME_REGISTRY_CAPACITY;

// Canonical interface-identity domain, matching `AMC::interface_identity`. The
// identity is the content hash of the canonical name, version and ordered
// method signatures, so two interfaces that share a name but differ in version
// or shape stay distinct.
//
// The domain value is the 8-byte ASCII tag "INTERFAC" packed big-endian:
//   0x494E544552464143 = 'I' 'N' 'T' 'E' 'R' 'F' 'A' 'C'
// It is a deliberate truncation of "INTERFACE", which does not fit a uint64_t.
//
// It is never serialized as bytes: `hash_text` mixes it into the initial state
// as an integer (`lo ^= domain`, `hi += domain`), so there is no endianness
// choice to make. A cross-language implementation must use the same integer and
// the same mixing, not a byte-array prefix.
inline constexpr uint64_t INTERFACE_IDENTITY_DOMAIN = 0X494E544552464143ULL;
inline constexpr uint16_t INTERFACE_IDENTITY_ENCODING_VERSION = 2;
inline constexpr uint64_t SIGNATURE_DOMAIN = 0X5349474E41545552ULL;
inline constexpr uint16_t SIGNATURE_ENCODING_VERSION = 2;
inline constexpr bool RCU_ENABLE_STATS = SKL_ABIX_RCU_ENABLE_STATS;

// FNV-1a 64 constants. `fnv1a_offset_basis` is the canonical `lo` seed shared
// with AMC's `hash_text`; the `hi` lane uses the FNV prime + domain and XXH64's
// PRIME64_2 as its multiplier.
inline constexpr uint64_t FNV1A_OFFSET_BASIS = 14'695'981'039'346'656'037ULL;
inline constexpr uint64_t FNV1A_PRIME = 1'099'511'628'211ULL;
inline constexpr uint64_t FNV1A_MIX = 0X9E3779B97F4A7C15ULL;
inline constexpr uint64_t CANONICAL_HI_PRIME = 0XC2B2AE3D27D4EB4;

}   // namespace skl::abix

export namespace skl::abix {
void abix_config_anchor() noexcept {}
}   // namespace skl::abix
