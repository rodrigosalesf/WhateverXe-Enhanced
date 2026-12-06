# WhateverXe-Enhanced — CI486 maintenance transition

2026-12-06. Feature development is frozen while the CI486-derived candidate is qualified. This is not a stable-release announcement.

| Role | Reference |
|---|---|
| Immutable baseline | [base/ci486](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/4c030384eca27280a9d578270c8a8cc67bee64c5) |
| Integrated candidate | [PR #63](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/63) |
| Test and defect review | [PR #67](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/67) |
| Historical comparison | [PR #66](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/66), reference only — never merge |
| Policy | [CI486 consolidation and maintenance](docs/CI486-MAINTENANCE.md) |

Reference machine: Acer Aspire A515-57, i5-12450H, PCI 8086:46a3, Tahoe 26.7.3 (25G342). Historical CI486 observations do not establish stability of subsequent builds. Metal 3, HDMI audio, prolonged GPU stress and wider hardware/power coverage remain unqualified. Earlier CSB incidents remain documented.

GitLab [pipeline #223](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3160156187) passed on older revision 12081024835f010f6a41bde5cfaddb7de5d285e2. Current GitHub review has not yet been synchronized. Check exact source identity before comparing CI.

Retain the published experimental [E5 0.8.6](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5), [E4 0.8.5 rollback](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4) and known-good EFI. Publish only after qualification; no stable release is claimed.

[Previous complete status](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/4d28b51fc05e2952dee1409afc5700b25c4b9bb7/STATUS.md) · [Research and archive index](docs/CI486-KNOWLEDGE-INDEX.md). Historical E5/E6/E7 plans are not active roadmaps.
