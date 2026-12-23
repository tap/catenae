// Copyright 2026 Timothy Place
#ifndef GRIN_RENDER_PROBE_H
#define GRIN_RENDER_PROBE_H

namespace render_probe {
    struct interval {
        explicit interval(unsigned frames) noexcept;
        ~interval() noexcept;
        interval(const interval&)            = delete;
        interval& operator=(const interval&) = delete;
    };
    int finish() noexcept;
} // namespace render_probe

#endif
