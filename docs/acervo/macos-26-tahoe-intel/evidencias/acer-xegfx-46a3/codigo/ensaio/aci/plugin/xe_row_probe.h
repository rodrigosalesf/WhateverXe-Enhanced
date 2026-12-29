// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Laboratory ABI, additive to ACI. Counters refer to this process only.
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef struct {
    uint64_t attempts, small, extended, standins, snapshots, failed;
    uint64_t budgetRejected, pressureRejected, sizeRejected;
    uint64_t live, peak, fills, checks, checkedBytes, copiedBytes, cpuNS, unchanged;
    uint64_t targetChecks, targetCopied, targetCPU;
} XeRowStats;
typedef int (*XeRowRead)(XeRowStats *,size_t);
