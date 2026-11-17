// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <set>
#include <string_view>

namespace apollo::aligner {

/// Asked before each backfill song: true pauses the backfill (songs a client asked for still run).
class GpuGuard {
public:
    virtual ~GpuGuard() = default;
    virtual bool othersBusy() = 0;
};

/// Asks `nvidia-smi` which processes hold GPU memory. Desktop apps (browsers, editors) keep a small CUDA context
/// all day, so only another process holding at least `minMiB` counts as busy; this service and its children
/// (the the external tool aligner) never do. A missing or failing nvidia-smi means not busy.
class NvidiaGpuGuard : public GpuGuard {
public:
    explicit NvidiaGpuGuard(std::int64_t minMiB = 1024) : minMiB_(minMiB) {}
    bool othersBusy() override;

private:
    std::int64_t minMiB_;
};

/// `csv` is nvidia-smi's "pid, used_memory" lines. An unreadable memory figure ("[N/A]") counts as big.
bool othersUsingGpu(std::string_view csv, const std::set<std::int64_t>& own, std::int64_t minMiB);

/// This process and all its descendants, from /proc.
std::set<std::int64_t> ownProcessTree();

}  // namespace apollo::aligner
