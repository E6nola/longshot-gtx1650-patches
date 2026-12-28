# longshot-gtx1650-patches

Vulkan renderer patches and runtime configuration for **Longshot v4.3.1**, tuned around 4 GB VRAM laptops (tested on Ryzen 5 5600H, GTX 1650 Mobile 4 GB GDDR6, 16 GB DDR4, NVIDIA driver 621.47, 1080p@180Hz).

This repository contains **source patches and config snippets only**. No game files, binaries, shader caches, PGO profiles, or saves are included.

![Hyrule Field Market 1080p native benchmark overlay on GTX 1650 Mobile](assets/hyrule-field-market-1080p.jpg)

*Live smoke capture on `hyrule60_v4` (Hyrule Field Market, 1920x1080 100% native, FG off, upscaling off). Single-frame overlay shows 42 FPS with HUD timing active; full 3x cold boot unprofiled medians are in the table below.*

## Pick the Right Folder (Read First)

Do not copy the 4 GB VRAM caps onto a 6 GB / 8 GB+ GPU, or you will artificially restrict its texture and mirror budgets.

1. **`configs/general-safe/`** — Plug-and-play `longshot_env.txt` for **any GPU (NVIDIA / AMD / Intel, 6 GB+ VRAM)**. Contains only universal flags (`PCACHE_LOAD`, `SHADOW_SPARSE=0`, `MEMORY_PRIORITY`, `TARGET_REUSE_MEMORY`, `IMAGE_PREALLOC`, `WB_MAX_KB`, `RECORDER_RING_MB`) without VRAM caps or NVIDIA Reflex overrides.
2. **`configs/4gb-vram/`** — Plug-and-play `longshot_env.txt` + `settings.toml` snippet specifically for **4 GB VRAM NVIDIA laptops** on Longshot v4.3.1 (`RX_VK_VRAM_MB=1024`, `RX_VK_MIRROR_MB=1201`, `RX_VK_COMPACT_PCT=86`, `RX_VK_SHADOW_SPARSE=0`, `RX_VK_READBACK_LATE=newest`, `RX_VK_MSYNC_PASS=0`, `upload_budget_us = 1`). Works with the stock `longshot_vk.dll` — no compile required.
3. **`patches/`** — Optional C++ source diffs for Longshot v4.3.1 `gpu/vk/` if you want to rebuild `longshot_vk.dll` yourself. **Recommended stack on stock v4.3.1:** apply `03-session3-tdr-clean-fix.patch`, then `04-session4-hyrule60-v4.patch`, and copy `wb_slab_shadow.h` into `gpu/vk/` (keeps stock `ALL_COMMANDS_BIT` barriers intact). Patches `01` and `02` are archived earlier experiments and are **not** prerequisites for `03` + `04`.

## Backup & Rollback First

Before changing anything in your Longshot profile or `builds/default/`:
- Back up your `saves/` folder and original `longshot_vk.dll`.
- Keep a copy of your original `longshot_env.txt` and `settings.toml` so you can revert in one step or switch cleanly when upstream Longshot releases new versions.

## Benchmark Results (4 GB GTX 1650 Mobile, Native 1080p)

Tested at 100% native 1080p (`resolution = 1`, `dlss = "off-no-upscaling"`, `upscaling = "lanczos"`, `sharpness = 30`, stock fog/bloom/shadows) across 6 zones + Quick-Equip (`R`) stress cycles with time-of-day locked to 12:00 noon (uncapped framerate):

| Metric | Session 1 Baseline | Final (`test_7`) | 3x Cold Boot Avg |
|---|---:|---:|---:|
| Median / Mean FPS | 54.11 / 51.68 | 55.99 / 57.37 | 53.70 / 54.20 |
| p95 frame time | 34.63 ms | 29.68 ms | 33.59 ms |
| p99 frame time | 87.16 ms | 42.95 ms | 53.83 ms |
| 1% low | 151.61 ms | 77.48 ms | 108.28 ms |
| Frames > 30 ms | 8.36% | 4.81% | 7.62% |
| Quick-Equip `R` p99 / 1% low | 121.75 / 197.92 ms | 61.83 / 125.64 ms | 67.01 / 119.50 ms |
| `wb_stale` events | 5,453 | 285 | 369 |
| PCIe fallback binds | 4,764 | 0 | 0 / 4,607* / 58 |

\*One cold boot hit a transient DXGI/mirror-trim spike (`pcie=4607`). Visual gate remained `SSIM >= 0.999923` against the native 1080p reference.

Earlier in Session 1 (vs initial tuned baseline on Kakariko): median `47.21 -> 49.23 FPS`, frames `< 17.8 ms` `11.83% -> 29.95%`, `msync` dispatches `940 -> ~280` (`-70%`), full barriers/frame `277 -> ~238`.

### Session 3 TDR Fix Verification (Hyrule Castle Fairy Fountain + 7-Zone Churn)

Narrowing/removing `ALL_COMMANDS_BIT` barriers from Session 1 combined with `RX_VK_SHADOW_SPARSE=1`, `kMaxSyncReap=6` requeueing, and `+192 MB` sparse shadow oversubscription caused `nvlddmkm` Event 153 / `VK_ERROR_DEVICE_LOST` (`copy's fence 4018.5 ms`) under heavy 4 GB VRAM pressure (e.g. Hyrule Castle Fairy Fountain). Keeping stock barriers + applying `03-session3-tdr-clean-fix.patch` and the updated `configs/4gb-vram/longshot_env.txt` eliminates the TDR:

| Scenario | `VK_ERROR_DEVICE_LOST` | `nvlddmkm` 153 | `wb_to` | Max Copy Fence | `p99` | `> 3452 MB` | `wb_stale` |
|---|---:|---:|---:|---:|---:|---:|---:|
| Pre-fix repro (`case_F4_mem_g1`) | YES | 1 | 1 | 4,013.5 ms | 84.73 ms | 7.76% | 427 |
| **Clean 7-zone churn x2** | **no** | **0** | **0** | **236.5 ms** | 88.89 ms | 17.19% | **423** |
| **Hyrule Castle Fairy Fountain (5/5)** | **no** | **0** | **0** | **209.9 ms** | **38.96 ms** | **0.0%** | **67** |
| **FSR 3.1 FG ON check** | **no** | **0** | **0** | **237.6 ms** | 121.82 ms | 36.86% | **288** |

Visual gate (1080p Adult Link Kakariko): `masked SSIM = 0.999913` (`>= 0.9998`).

### Session 4 — Hyrule Field Market (Native 1:1 1080p, FG OFF)

Heaviest field area (`index=31`, 12:00 noon, `resolution = 1`, `dlss = "off-no-upscaling"`, `upscaling = "lanczos"`, `sharpness = 30`, stock barriers intact). Rebuilt with `03` + `04` + `wb_slab_shadow.h` (Full LTO + local Hyrule Field PGO `73.66B` counts, which added ~`+1.10 FPS` median over shipped PGO; record your own `.profdata` locally if rebuilding).

| Metric | Pre-Session 4 Baseline (`03` only) | Winner 3x Cold Boot Avg | Live Smoke (`s4_live_smoke`) | Delta (3-boot vs Base) |
|---|---:|---:|---:|---:|
| Median FPS | 36.39 (27.48 ms) | **44.81** (22.32 ms) | **44.84** (22.30 ms) | **+8.42 FPS (+23.1%)** |
| Mean FPS | 35.92 (27.84 ms) | **43.88** (22.79 ms) | 43.74 (22.86 ms) | +7.96 FPS (+22.2%) |
| p95 / p99 frame time | 33.98 / 38.79 ms | **27.83 / 32.57 ms** | 28.41 / 37.34 ms | -6.15 / -6.22 ms |
| 1% low | 23.88 FPS (41.89 ms) | **27.17 FPS** (best 29.20) | 22.97 FPS (43.54 ms) | +3.29 FPS |
| Frames > 16.67 ms | 100.0% | 99.97% | 99.72% | -0.03 pp |
| Frames > 30.0 ms | 23.40% | **2.40%** | 2.78% | **-89.7%** |
| GPU time (med / max) | 21.5 / 25.2 ms | **18.0 / 19.6 ms** | **17.6 / 19.7 ms** | -3.5 / -5.6 ms |
| `m wb` pass time | 2.317 ms | **0.366 ms** | — | **-84.2%** |
| PCIe fallback max | 1,110.2 MB | **0.0–0.9 MB** | 1.2 MB | **-99.9%** |
| Driver VRAM / allowed | 3,567 / 3,352 MB | 3,515 / 3,354 MB | 3,428 / 3,355 MB | -52 to -139 MB |
| `DEVICE_LOST` / `nvlddmkm` 153 / `wb_to` | no / 0 / 0 | **no / 0 / 0** | **no / 0 / 0** | Clean |

Regressions on the same build:
- **Hyrule Field Lostwood (1080p native):** `47.94 -> 53.42 FPS` median (`gpu_ms_med 17.9 -> 14.7 ms`, PCIe `1,210 -> 0.0 MB`, VRAM `3,314 / 3,355 MB`).
- **Hyrule Castle Fairy Fountain (3/3) & 7-Zone Heavy Churn x2 (14 teleports, 38 compactions, peak 3,875 / 3,360 MB):** PASS (`lost=false`, `wb_to=0`, `nvlddmkm=0`, `env_warn=0`).

## Honest Hardware Limits

- **Not a locked 60 FPS** on a 4 GB GTX 1650 Mobile at native 1080p. In Hyrule Field Market, clocks lock at `1785/6351 MHz` (61–63 C, 90–94% play utilization, no thermal throttling), and frame time splits into two hard ceilings:
  - **GPU-only (`17.6–18.0 ms`, ~55.6–56.8 FPS ceiling):** `PASS_TIMING=2` serial breakdown (`19.83 ms` w/ timestamp overhead) shows `m pass` `12.373 ms` (69.1%), `m dispatch` `3.440 ms` (19.2%), `m barrier` `0.532 ms` (required `ALL_COMMANDS_BIT`), `m sharpen` `0.476 ms`, `m wb` `0.366 ms`, `u msync` DMA `1.008 ms` (`5.90 MB/f`, ~5.85 GB/s on PCIe 3.0 x8), `u astc` `0.562 ms`.
  - **Non-GPU / sync bubble (`4.3–4.7 ms`):** wall `22.30–22.35 ms` vs GPU `17.6–18.0 ms`. Even when accidentally tested at `960x540` (50%, dusk), GPU time dropped to `15.15 ms` while wall time stayed at `19.60 ms` (`51.02 FPS`) with the same `4.45 ms` bubble.
- **FSR 3.1 FG on 4 GB VRAM:** adds extra VRAM and compute load on an already saturated budget (`p99` jumped to `121.82 ms` and `> 3452 MB` hit `36.86%` in the earlier FG check), causing noticeable stuttering in practice.
- **Rejected tweaks (do not waste time retrying):** `RX_VK_WB_MAX_KB=16`, `WB_SLAB_MB=16` (thrashing) or `64` (WDDM spill), `VRAM_MB=640`, `STAGING_KEEP_MB=32`, `IMAGE_PREALLOC=0`, `COMPACT_PCT=92`, `MIRROR_MB=1301`, `TARGET_POOL_MB=64` + `EVICT_BY_PRESENTS=1` + `upload_budget_us=1501/501`, `STAGING_BURST_S=4`, `PRESENTS_AHEAD=2`, `PRESENT_AFTER_SIGNAL=0`, `RECORDER_CHUNK_KB=16`, `RECORDER_SPIN_US=200`, `QUEUE_PRIORITY=high`, `PART_ADAPTIVE=0`, `UB_CUR_ONLY=1`, `ASTC_BC_ROWS=8`, `PCACHE_LOAD=0` (40.1 s compile stall), `NAN_GUARD=0`, and `MMA_UNROLL=1 + STAGE_B=1`.
- **30 FPS cap note:** all measurements above were run **uncapped**. In `zoras_domain`, occasional spikes still exceeded 33.3 ms, so capping at 30 FPS will feel much smoother overall rather than guaranteeing zero hitches everywhere.
- **2-frame blank weapon slot on `R` release:** native UI behavior in the game (slot clears on frame +1, new weapon textures upload on frame +2, icon + count render on frame +3).

## What the Optional Patches Do

**Recommended clean build (apply directly onto stock Longshot v4.3.1 `gpu/vk/`):**

1. Apply `patches/03-session3-tdr-clean-fix.patch` (`vk_memory.cpp`, `vk_vma.cpp`, `vram_compact.h`, `vram_pressure.h`):
   - Keeps `texture_gpu_wrote` unconditional while retaining `wb_mark_followed` + `read_and_promote`.
   - Restores stock `reap_now` in `vk_vma.cpp` (removes `kMaxSyncReap=6` requeueing and stale `got` return).
   - Restores stock `rest(120:600)` and exact `__uint128_t` `floor_within` ramp in `vram_compact.h`.
   - Delegates `sparse_shadows_go` / `sparse_shadow_fits` back to stock `shadows_go` / `shadow_fits` (removes `+192 MB` oversubscription).
   - Leaves all `vk_replay.cpp` and `vk_texture.cpp` `ALL_COMMANDS_BIT` barriers at stock to prevent GPU TDR (`VK_ERROR_DEVICE_LOST`) on 4 GB GPUs.
2. Copy `patches/wb_slab_shadow.h` into `gpu/vk/`.
3. Apply `patches/04-session4-hyrule60-v4.patch` (`vk_memory.cpp`, `vk_draw.cpp`):
   - Integrates the non-sparse 32 MB `wb_slab_shadow` LRU pool (`512 x 64 KB`, zero `vkQueueBindSparse`) with monotonic generation tracking, same-batch anti-evict, `lookup_and_pin_gen`, and overflow-safe `forget_range(UINT64_MAX)`.
   - Adds safe `off + size` clamping in `vk_memory.cpp`.
   - Uses `vkCmdPushDescriptorSetWithTemplateKHR` (`dt->push_tpl`) in `bind_descriptors_lean()`.
4. Rebuild `longshot_vk.dll` (tested with Clang 23, `-O3 -flto=full -march=native -Wl,--icf=safe`, plus local PGO profile if desired).

### Archived Earlier Diffs (Not Required for the `03` + `04` Stack)

1. `patches/01-session1-renderer-overhead.patch` (`vk_draw.cpp`, `vk_memory.cpp`, `vk_replay.cpp`, `vk_texture.cpp`, `vk_work.h`) — narrowed barriers from Session 1; **do not use** on 4 GB GPUs because narrowing `ALL_COMMANDS_BIT` triggers TDR under VRAM pressure.
2. `patches/02-session2-vram-wblearn-stutter.patch` (`vk_memory.cpp`, `vk_texture.cpp`, `vk_vma.cpp`, `vram_compact.h`, `vram_pressure.h`, `wb_learn.h`) — Session 2 eviction/stutter work kept for reference.

## Adapting for Your Own GPU (or Ask Your Coding Agent)

If you have a different GPU, VRAM size, or Longshot version, do not blindly apply the 4 GB values. You can give this repo to your coding/AI agent with a prompt like:

```text
Inspect this repo and my local Longshot installation (version, GPU, VRAM, and driver).
1. Back up my saves/, longshot_vk.dll, longshot_env.txt, and settings.toml first.
2. Check which flags in configs/general-safe/ and configs/4gb-vram/ still exist in my Longshot version's gpu/vk/ and game/settings_abi.h.
3. Do NOT apply RX_VK_VRAM_MB=1024, RX_VK_MIRROR_MB=1201, or compact_pct=86 if my GPU has >4 GB VRAM; remove NVIDIA Reflex overrides on AMD/Intel.
4. Only apply patches/03 + patches/wb_slab_shadow.h + patches/04 if my Longshot version matches v4.3.1 (or rebase cleanly) and verify Longshot.exe verify passes.
```

## Credits & Upstream

All core technology, the Vulkan renderer, and every `RX_VK_*` / `settings.toml` tuning knob used here belong to the **Longshot** project and its upstream contributors. This repo only provides tuned config presets and small `gpu/vk/` diffs on top of their work.

- **Longshot** — MagicBeanDev ([longshot.magicbean.dev](https://longshot.magicbean.dev) / [git.magicbean.dev/MagicBeanDev/Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) / [TheProjectNavi/Longshot](https://github.com/TheProjectNavi/Longshot))
- **Hookshot** & **mkw-recomp** — direct predecessor and the Switch 2 NVN2 Vulkan backend (`gpu/vk/`)
- **TOTKPort (`a64-kit`)** (NotRexed) — Horizon OS (`host/`) and native NVN foundation
- **`totk-pc-recomp`** (Valiantsin Dzerakh) — NVN-on-Vulkan runtime design (VRAM mirror, page write generations, background pipeline builds) and mod/cheat loader foundation
- **Eden Emulator Project / Eglantine**, **yuzu**, and **suyu** — `vk/eden/` SPIR-V shader recompiler, Ampere-to-Maxwell lowering, and `sirit` mesh shader ops
- **LASRecomp** (`Peiikai`) & **MacNativeGames** (`jhaizhou`, `h1k421`) — NVN API and ASTC/block-linear texture decoding (`gpu/vk/texdecode/`)
- **Upscalers & Third-Party Libraries** — AMD FidelityFX SDK, NVIDIA Streamline, Intel XeSS, Qualcomm Snapdragon GSR 2, MAKO (`eugeniosegala/MAKO`), RenoDX (`ShortFuse`), `shaderc`, `SDL2`, `zstd`, and the other open-source components listed in Longshot's `third_party/` notices

## License

GPL-3.0-or-later, matching upstream Longshot.
