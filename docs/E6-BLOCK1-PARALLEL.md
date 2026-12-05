# E6 integrated development — parallel requests

Common base: 1f158650dc7daa0122f0ed9d47bf37ca2b32c1b9. Target: v1/integrated-qualification (#56). Five sibling draft PRs; no direct main merge or individual hardware installation.

| Lane | Ownership | Initial head |
|---|---|---|
| A performance | RPS and scheduler; existing public encoder signature retained | bb60d85ac7a05e5136146b0b810105cfd23dd159 |
| B memory | GGTT evidence and lifecycle; native ownership/fences unchanged | 37ff58af4bfc1007e0c943c2306f3c6707f08032 |
| C visual | EDID admission; preserve qualified color plan | d5db27c769e4d5b20b5495c19a9ab625aca3e579 |
| D display | scanout read bounds; no new modeset/shutdown policy | fdd9cf1cd55232ce30a74967ec2938989633e1a7 |
| E consolidation | merge preview and exact-source qualification | this branch |

A and D both edit kern_xe.cpp in separate function bodies; do not replace the whole file at integration. Inspect combined diff and preserve both hunks. Other headers and fixtures remain lane-specific. No ABI, kext identifier, boot-arg or native ownership changes. Existing required CI remains in force; GitLab QA branches use their own exact GitHub source SHA and restricted branch allowlist.

After review and independent gates, fetch all approved heads, verify ancestry and preview with Git >=2.38:

```sh
python3 tools/ci/preview_e6_merge.py 1f158650dc7daa0122f0ed9d47bf37ca2b32c1b9 bb60d85ac7a05e5136146b0b810105cfd23dd159 37ff58af4bfc1007e0c943c2306f3c6707f08032 d5db27c769e4d5b20b5495c19a9ab625aca3e579 fdd9cf1cd55232ce30a74967ec2938989633e1a7
```

Refresh the four heads before execution; the values above are initial snapshots, not an approval. The preview creates temporary Git objects only, not refs or checkout changes; rejects conflicts, invalid ancestry, duplicate heads and diff whitespace errors. A clean preview is not a build. Merge reviewed heads into the integration branch, include E, compile combined DEBUG/RELEASE and run mandatory GitHub/GitLab gates on the exact resulting source. Then package one RC for Block 2. No automatic merge or publication.

Local script fixture: four divergent nonconflicting commits merged into a tree containing all four files; conflicting commits refused; HEAD and worktree unchanged. Full repository clone unavailable locally (DNS).
