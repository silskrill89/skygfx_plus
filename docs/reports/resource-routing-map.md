# Resource Routing Map — Free-Tier Angel Swarm

## Philosophy
Resources are pooled and variable: sometimes we have paid tokens, sometimes free GPU credits, sometimes storage. The workflow must adapt: route each micro-task to the cheapest available resource that can handle it, and never block on a single resource type.

## Available Free Resources (2026-12-24)

### Tier 0 — Permanent Free (always available, no quota)
| Resource | Model | Strength | Best For |
|---|---|---|---|
| Beam | `opencode-go/beam-contributor` | Fast, reliable, 1M ctx | Tiny docs, receipt verification, grep/audit |
| Iceman | `opencode-go/iceman-contributor-free` | Fast, reliable | Small code edits, single-file fixes |
| Iceman Heavy | `opencode-go/iceman-contributor-free` (heavy prompt) | Moderate reasoning | Multi-file edits, moderate logic |

### Tier 1 — OpenRouter Free (daily cap, 2 lanes per model)
| Resource | Model | Strength | Best For |
|---|---|---|---|
| Nemotron Ultra | `openrouter/nvidia/nemotron-3-ultra-550b-a55b:free` | Heavy reasoning, 550B | Architecture review, complex analysis |
| GLM 5.2 Free | `openrouter/z-ai/glm-5.2:free` | General, 256K | Docs, analysis, moderate code |
| MiniMax M3 Free | `openrouter/minimax/minimax-m3:free` | 1M ctx, general | Large file analysis, docs |
| MiniMax M2.7 Free | `openrouter/minimax/minimax-m2.7:free` | 196K, fast | Tiny edits, receipts |
| Particle-1 Free | `openrouter/particle-ai/particle-1:free` | General | Docs, analysis |
| Flint v1.1 Free | `openrouter/recursive/flint-v1.1:free` | General | Docs, analysis |
| Nemotron Lightning Free | `openrouter/nvidia/nemotron-3.5-lightning:free` | Fast | Quick audits |
| Nemotron Super VL Free | `openrouter/nvidia/nemotron-3.5-super-vl:free` | Vision | Screenshot analysis |
| Intellect-4 Free | `openrouter/prime-intellect/intellect-4:free` | Reasoning | Architecture review |

### Tier 2 — Paid (when balance available)
| Resource | Model | Strength | Best For |
|---|---|---|---|
| DeepSeek V4 Flash | `opencode-go/deepseek-v4.1-flash` | Fast, strong code | Standard fix lanes |
| DeepSeek V4 Flash Fast | `opencode-go/deepseek-v4.1-flash-fast` | Fastest | Micro edits, receipts |
| DeepSeek V4 Pro | `opencode-go/deepseek-v4-pro` | Heavy reasoning | Architecture, complex RE |
| MiMo V2.6 Pro | `opencode-go/mimo-v2.6-pro` | Architecture | Planning, design |
| MiMo V2.6 Flash | `opencode-go/mimo-v2.6-flash` | Fast | Small fixes |

## Task-to-Resource Mapping

### Docs/Analysis (free-tier, always available)
| Task Type | Resource | Model | Concurrency |
|---|---|---|---|
| Receipt verification | Beam | beam-contributor | 2 |
| Log analysis | Nemotron Ultra | nemotron-3-ultra-550b:free | 1 |
| Screenshot analysis | Nemotron Super VL | nemotron-3.5-super-vl:free | 1 |
| Architecture review | Intellect-4 | intellect-4:free | 1 |
| Dead code inventory | Beam | beam-contributor | 2 |
| INI key audit | Beam | beam-contributor | 2 |
| Report writing | Iceman | iceman-contributor-free | 2 |

### Code Fixes (free-tier, when quota available)
| Task Type | Resource | Model | Concurrency |
|---|---|---|---|
| Single-file edit (≤50 lines) | Iceman | iceman-contributor-free | 2 |
| Multi-file edit (2-6 files) | Iceman Heavy | iceman-contributor-free | 1 |
| Shader fix (SM3.0) | Nemotron Ultra | nemotron-3-ultra-550b:free | 1 |
| Hardening/leak audit | Nemotron Ultra | nemotron-3-ultra-550b:free | 1 |
| Log flood cut | Beam | beam-contributor | 2 |
| Receipt addition | Beam | beam-contributor | 2 |

### Code Fixes (paid-tier, when balance available)
| Task Type | Resource | Model | Concurrency |
|---|---|---|---|
| Standard fix (1-2 files) | DeepSeek V4 Flash | deepseek-v4.1-flash | 2 |
| Heavy fix (RE/arch) | DeepSeek V4 Pro | deepseek-v4-pro | 1 |
| Planning/architecture | MiMo V2.6 Pro | mimo-v2.6-pro | 1 |
| Shader work | DeepSeek V4 Flash | deepseek-v4.1-flash | 1 |

## Resource Pooling Strategy

### When paid balance is empty:
1. Use free-tier for ALL tasks (docs, analysis, simple code)
2. Stagger retries: 60s between same-model dispatches
3. Rotate across distinct free models (max 2 per model)
4. Docs-only lanes when code routes are unavailable
5. Queue complex code tasks for when paid returns

### When paid balance is available:
1. Use paid for code/RE tasks (faster, more reliable)
2. Use free for docs/analysis (save paid for code)
3. Never block on a single resource type

### When GPU resources are available (future):
1. Offload shader compilation/validation to GPU
2. Use GPU for texture format analysis
3. Use GPU for screenshot pixel analysis

### When storage is available (future):
1. Cache compiled shaders
2. Store intermediate receipts
3. Archive log files for trend analysis

## Free Angel Swarm Protocol

### Dispatch rules:
- Max 2 lanes per free model (concurrency limit)
- Rotate across distinct free models only
- Stagger retries >= 60s for same model
- If a model returns rate-limit, mark it locked for the session
- If a model returns "not found", mark it dead permanently
- Two consecutive errors = locked for the session
- Docs-only lanes never need paid models
- Code lanes use free heavy models only for simple edits
- Complex code tasks queue for paid balance

### Task sizing for free agents:
- **Micro** (≤1 file, ≤50 lines): Beam, Iceman, any free model
- **Small** (1 file, logic): Iceman, GLM free, MiniMax free
- **Medium** (2-6 files): Nemotron Ultra, Intellect-4 (if available)
- **Heavy** (RE/arch): Queue for paid, or Nemotron Ultra if free quota available

### Green pathway (resource-conscious):
1. Always try free first for docs/analysis
2. Try free heavy for simple code
3. Queue complex code for paid
4. Never waste paid on docs
5. Never waste free on heavy RE
6. Adapt to available resources each session

## Current Open Items (code tasks that need paid balance)
| Row | Task | File(s) | Priority |
|---|---|---|---|
| IV vehicle | Near-black body fix | vehiclePipe.cpp | P0 |
| Sparkle dots | Deferred additive reassert | spriteFlushShield.cpp | P0 |
| Ped gray | Verify stage-0 MODULATE fix | chars_texture.cpp | P0 |
| Q24 | bldSplatTerrainOnly default-0 key | bld_variants.cpp | P1 |
| Q26 | TAC classifier CUTOUT arm | texalpha.cpp | P1 |
| Q30 | TAC_OPAQUE ALWAYS bypass | buildingPipe.cpp | P1 |
| Q41 | legacyFaithful overrides | main_config.cpp | P1 |
| Q43 | EDED attach + wind gate | main_hooks.cpp | P1 |
| Q65 | Final clean build | all | P2 |

## Current Open Items (docs tasks that can run free)
| Row | Task | File(s) | Priority |
|---|---|---|---|
| Q14 | bldDedupLog time gate | bld_receipts.cpp/.h | P1 |
| Q24 | bldSplatTerrainOnly key | bld_variants.cpp | P1 |
| Q26 | TAC classifier CUTOUT | texalpha.cpp | P1 |
| Q30 | TAC_OPAQUE ALWAYS bypass | buildingPipe.cpp | P1 |
| Q41 | legacyFaithful overrides | main_config.cpp | P1 |
| Q43 | EDED attach + wind gate | main_hooks.cpp | P1 |
| Q65 | Final clean build | all | P2 |
| MP1-MP14 | Morning probes | various | P0 (user) |
- Created `docs/reports/resource-routing-map.md` — full free-tier angel swarm protocol with 3 tiers of free resources, task-to-resource mapping, pooling strategy, dispatch rules, and 10 open code tasks queued for paid balance return.
- Build remains green at `E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,951,680 bytes.
- Overnight queue remains active until the user explicitly says they are up.