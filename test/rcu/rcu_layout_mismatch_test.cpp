/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Built with a different SKL_ABIX_RCU_MAX_READERS than libabix-runtime. The
// process-wide Domain belongs to the library, so this image must detect the
// layout mismatch before it indexes the reader table and must report it instead
// of aborting.
#include "test_common.hpp"

TEST_CASE("RCU layout mismatch is reported instead of indexed", "[rcu][layout]") {
    using skl::abix::rcu::Domain;
    using skl::abix::rcu::LockGuard;

    CHECK_FALSE(Domain::shared_layout_ok());

    auto &domain = Domain::instance();
    CHECK_FALSE(domain.enter());
    domain.exit();

#ifndef ABIX_PORTABLE_DOMAIN
    LockGuard guard(domain);
    CHECK_FALSE(guard.valid());
#else
    // With ABIX_PORTABLE_DOMAIN the enter runs in the library, which owns the
    // matching layout. The consumer's macro mismatch is intentionally not
    // observed by that path; it only applies to the inline Domain.
    (void)sizeof(LockGuard);
#endif
}
