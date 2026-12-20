# Apple Engineering Knowledge Base — 0.1 preview

This isolated preview lives on branch `aekb/v0.1-preview`, based on `docs/intel-macos-driver-research`. Do not merge into the driver release branch without review. FreeLLMAPI Bridge v3 is untouched.

## Deployments (2026-12-20)

- Worker: `aekb-preview`.
- Endpoint: https://aekb-preview.rodrigosalesf-aekb.workers.dev/mcp
- Public health: https://aekb-preview.rodrigosalesf-aekb.workers.dev/health
- Deployment ID: `8d6583c1678d4b2b870276c0dfc14830`; code commit `fd70948fffc96d4b9a6470af37521bccaabb3ce0`.
- Vectorize index `aekb-preview-v1`, cosine, 768 dimensions.
- Workers AI model `@cf/baai/bge-base-en-v1.5`.
- Mutation `3827af57-3abf-462c-90b7-19ea62d9b4a9` confirmed processed; index count 12.

## Authentication

Cloudflare dashboard → Workers & Pages → aekb-preview → Settings → Variables and Secrets. Add a **Secret** named `MCP_TOKEN` using a unique random value of at least 32 characters, then deploy. Do not commit or share the value in chat. Client uses `Authorization: Bearer <token>`. Optional separate `ADMIN_TOKEN` protects the explicit POST /admin/reindex; leave unset unless administering the index. No credentials were stored by this initial deployment. Without the proper secret, the protected endpoint returns 401 by design. Browser Origin headers are rejected. The transport is a stateless JSON-response preview, not a certified full MCP SDK implementation.

Once the secret is installed, test with an MCP client that supports a custom Authorization header; negotiate protocol 2025-11-25 or 2025-06-18, then tools/list and search_knowledge. Health is public and reveals only service/version/catalog count. Production integration and authenticated endpoint test still pending.

## Collector

`node collector.mjs` (Node 22+) updates the local archive-inventory.json only when path/blob SHA changes. It uses an explicit GitHub directory endpoint and never downloads full contents. The checked-in snapshot is based on the real directory listing: 16 files including NGA-23.6. Catalog summaries are original keyword descriptions, not copies of Apple documentation or archive passages. SDK fields are unknown until verified per API/revision; architecture is not a compatibility claim.

## Tests

`node --test worker.test.mjs` is the reproducible Node suite. The terminal environment disconnected, so this entire Node suite was not executed. Nine core verification cases actually passed in an isolated JS runtime; six collector cases using the real GitHub directory listing and manipulated fixtures passed. Real Cloudflare API queries after index processing:

| Query | Top result | Cosine score |
|---|---|---:|
| indirect command buffer pipeline binary archive | metal | 0.8150174 |
| hardware video decoder codec | videotoolbox | 0.8078366 |
| shared GPU surface memory | iosurface | 0.8722974 |

Public health externally fetched successfully: {"service":"aekb","version":"0.1.0","catalog":12}. Protected HTTP MCP end-to-end verification is still pending.

## Scope and next steps

The prototype exposes two MCP read tools, search_knowledge and get_index_status. Search returns retrieved metadata/context for the client's LLM, not generated technical conclusions. No full-text ingestion, automatic periodic updates, release-by-release SDK comparisons, multilingual benchmark, R2/D1 persistence or OAuth integration yet. The 16 archive records are preserved separately and are not individual vectors. Expand only through license-reviewed, version-pinned summaries and evidence. AI/Vectorize usage may incur Cloudflare charges according to the account plan. No scheduler enabled.
