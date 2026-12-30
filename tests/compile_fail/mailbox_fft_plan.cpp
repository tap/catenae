// Copyright 2026 Timothy Place
//
// A mailbox of an FFT plan whose length is known when it runs, against one of a constant length: the
// first may view tables in the caller's storage, which the poster could build again.
// @relation(CAT-FFT-014, CAT-MAILBOX-004, scope=line)
// Expect: catenae: a mailbox carries a value that owns what it refers to, not one that holds a view

#include "catenae/fft.h"
#include "catenae/mailbox.h"

#ifdef CATENAE_CF_CONTROL
using posted_t = catenae::fft_fixed_plan<float, 256>;
#else
using posted_t = catenae::fft_plan<float>;
#endif

catenae::mailbox<posted_t>& plans() noexcept;


catenae::mailbox<posted_t>& plans() noexcept {
    static catenae::mailbox<posted_t> box;
    return box;
}
