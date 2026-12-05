# E6 — CI591 qualification and release handoff

## Qualified binary (not yet a stable release)

- Reference: Acer Aspire A515-57, Intel Xe-LP 8086:46A3, internal 6-bpc eDP panel N156HGA-EA3, macOS Tahoe 26.7.3 build 25G342 (established reference configuration).
- Source: `3b7ae306b26ca377e66b0bef752ff334728ad654`, branch `v1/integrated-qualification`, PR #56. Bundle version 0.8.6 RELEASE; development label v1.0.15 is not the bundle version.
- [CI591 package](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/47460493311/artifacts/15906878852), artifact SHA256 `cc134fbf8430c760bc95c7023457a26c1645f15c8466b4b6bd35ea037849504d`.
- Inner `WhateverXe-0.8.6-RELEASE.zip` SHA256 `ce83287e4573d13947b7163707a4bc6eaae209c2e2229f7429e046e5fa5b453e`; loaded Mach-O UUID `F692A7D1-5778-35CC-AE5B-5A37AC2AED77` confirmed on reference hardware on 2026-12-04. The initial old UUID was rejected before qualification.

## Physical evidence and recommended configuration

Eight initial checks were reported normal: login, Dock/Mission Control, transparency, scrolling, responsiveness, YouTube 1080p60/fullscreen, HDMI picture and brightness. Gradients and the combined artifact/hang criterion were reported worse with ST2; only gradient banding was described. No actual hang was separately confirmed. With the same candidate, remove only `-wex-e6-st2`, restart and retain the existing other arguments. IORegistry experiment 3, planned/live PIPE_MISC 0x01800158 and match=1 changed to experiment 1, planned/live 0x01800154 and match=1. Owner reported gradients much better and normal usability. This is a subjective matched-binary configuration comparison, not a quantified performance result or proof of prolonged stability.

For this exact reference panel, retain `-wex-e6-spatial -wex-e6-trunc -wex-e6-st1`. ST2 is experimental, not recommended for this panel. Do not generalize to other panels. Existing RPS response/V3/RPe and CSB posting arguments were unchanged in this comparison; do not enable them globally on unqualified hardware. Remove the ineffective `-wex-shutdown-black` option from stable recommendations at the next planned EFI update; it was still present during the CI591 test. No EFI was edited by this documentation change. Do not reopen the shutdown experiment.

## Release gate and rollback

Initial physical qualification accepted with ST1; ordinary use reported normal. Prolonged stability and the prior combined artifact/hang criterion remain incompletely characterized. Do not claim leak elimination, guaranteed absence of hangs, Metal 3, HDMI audio, or Linux/Windows performance parity. Experimental i915 remains paused. Preserve the known-good prior EFI and a bootable recovery option. Stop and restore the known-good configuration on panic, persistent corruption, hang or display loss; collect only targeted evidence if symptoms recur. No repeated synthetic stress test or speculative kernel change.

The binary above is the physically qualified candidate. A documentation-only descendant must not silently replace its artifact or UUID. Verify the exact qualified source, final tree compatibility, required gates and artifact checksums before release. Publish release notes with scope, settings, limitations and rollback. Do not publish or tag a stable release until the maintainer's final release decision and required checks. Preserve the actual 0.8.6 bundle identity; no binary relabeling.

GitHub CI591, engineering quality 419/420 and GitLab 3156129322 succeeded for the candidate; see [security evidence](E6-RC-SECURITY-GATE.md). GitLab QA is pinned to the exact candidate SHA. The stacked PRs #50, #51, #52, #54, #55 and #56 were consolidated at `b23e891`; PR #62 is the final integration review. Preserve ancestry, verify the final tree against the qualified candidate, and rerun all required checks on the exact final head. No merge or publication is performed by this record.
