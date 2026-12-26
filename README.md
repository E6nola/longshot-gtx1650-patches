# longshot-gtx1650-patches

Vulkan renderer patches and runtime configuration for **Longshot v4.3.1**, tuned around 4 GB VRAM laptops (tested on Ryzen 5 5600H, GTX 1650 Mobile 4 GB GDDR6, 16 GB DDR4, NVIDIA driver 621.47, 1080p@180Hz).

This repository contains **source patches and config snippets only**. No game files, binaries, shader caches, or saves are included.

## Pick the Right Folder (Read First)

Do not copy the 4 GB VRAM caps onto a 6 GB / 8 GB+ GPU, or you will artificially restrict its texture and mirror budgets.

1. **`configs/general-safe/`** — Plug-and-play `longshot_env.txt` for **any GPU (NVIDIA / AMD / Intel, 6 GB+ VRAM)**. Contains only universal flags (`PCACHE_LOAD`, `SHADOW_SPARSE=0`, `MEMORY_PRIORITY`, `TARGET_REUSE_MEMORY`, `IMAGE_PREALLOC`, `WB_MAX_KB`, `RECORDER_RING_MB`) without VRAM caps or NVIDIA Reflex overrides.
2. **`configs/4gb-vram/`** — Plug-and-play `longshot_env.txt` + `settings.toml` snippet specifically for **4 GB VRAM NVIDIA laptops** on Longshot v4.3.1 (`RX_VK_VRAM_MB=1024`, `RX_VK_MIRROR_MB=961`, `RX_VK_COMPACT_PCT=86`, `RX_VK_SHADOW_SPARSE=0`, `upload_budget_us = 1`). Works with the stock `longshot_vk.dll` — no compile required.
3. **`patches/`** — Optional C++ source diffs for Longshot v4.3.1 `gpu/vk/` if you want to rebuild `longshot_vk.dll` yourself. **Important:** use `03-session3-tdr-clean-fix.patch` and keep stock `vk_replay.cpp` / `vk_texture.cpp` `ALL_COMMANDS_BIT` barriers intact (see below).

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

## Honest Hardware Limits

- **Not a locked 60 FPS** on a 4 GB GTX 1650 Mobile at native 1080p. Pure GPU frame time hits `14.95 ms` median / `27.6 ms` max at pinned `1785 MHz` boost (61 C, zero throttling), and fixed overhead leaves ~1.39 GB of the 3.35 GB DXGI allowance for textures, render targets, and shadows.
- **30 FPS cap note:** all measurements above were run **uncapped**. In `zoras_domain`, occasional spikes still exceeded 33.3 ms, so capping at 30 FPS will feel much smoother overall rather than guaranteeing zero hitches everywhere.
- **2-frame blank weapon slot on `R` release:** native UI behavior in the game (slot clears on frame +1, new weapon textures upload on frame +2, icon + count render on frame +3).

## What the Optional Patches Do

Apply in order onto Longshot v4.3.1 `gpu/vk/` and rebuild `longshot_vk.dll` (tested with Clang 23, `-O3 -flto=full -march=native -Wl,--icf=safe`, plus shipped PGO profile):

1. `patches/01-session1-renderer-overhead.patch` (`vk_draw.cpp`, `vk_memory.cpp`, `vk_replay.cpp`, `vk_texture.cpp`, `vk_work.h`):
   - Drops redundant recording-start full barriers and narrows present blit + initial image transitions.
   - Separates upload command buffer barrier tracking from main replay CB epoch.
   - Batches `msync` dispatches per recording (`-70%`).
   - Gates AMD clear workaround to `VK_DRIVER_ID_AMD_PROPRIETARY` and uses `push_descriptor_set_with_template`.
   - Lowers sparse shadow threshold (`256 KB -> 16 KB`) when sparse shadows are enabled.
2. `patches/02-session2-vram-wblearn-stutter.patch` (`vk_memory.cpp`, `vk_texture.cpp`, `vk_vma.cpp`, `vram_compact.h`, `vram_pressure.h`, `wb_learn.h`):
   - Amortizes live VRAM eviction (bounded per-frame budget + `<= 256 KB` guard + FIFO-safe `reap_now` cap + sparse shadow margin).
   - Bounds emergency eviction (`64/96 MB`) with pre-add byte checks and overflow guards.
   - Tracks followed `wb_learn` ranges via `mark_followed`, defers promotion, and chunks promotes to 64 KB.

3. `patches/03-session3-tdr-clean-fix.patch` (`vk_memory.cpp`, `vk_vma.cpp`, `vram_compact.h`, `vram_pressure.h`):
   - Keeps `texture_gpu_wrote` unconditional while retaining `wb_mark_followed` + `read_and_promote`.
   - Restores stock `reap_now` in `vk_vma.cpp` (removes `kMaxSyncReap=6` requeueing and stale `got` return).
   - Restores stock `rest(120:600)` and exact `__uint128_t` `floor_within` ramp in `vram_compact.h`.
   - Delegates `sparse_shadows_go` / `sparse_shadow_fits` back to stock `shadows_go` / `shadow_fits` (removes `+192 MB` oversubscription).
   - Leaves all `vk_replay.cpp` and `vk_texture.cpp` `ALL_COMMANDS_BIT` barriers at stock to prevent GPU TDR (`VK_ERROR_DEVICE_LOST`) on 4 GB GPUs.

## Adapting for Your Own GPU (or Ask Your Coding Agent)

If you have a different GPU, VRAM size, or Longshot version, do not blindly apply the 4 GB values. You can give this repo to your coding/AI agent with a prompt like:

```text
Inspect this repo and my local Longshot installation (version, GPU, VRAM, and driver).
1. Back up my saves/, longshot_vk.dll, longshot_env.txt, and settings.toml first.
2. Check which flags in configs/general-safe/ and configs/4gb-vram/ still exist in my Longshot version's gpu/vk/ and game/settings_abi.h.
3. Do NOT apply RX_VK_VRAM_MB=1024, RX_VK_MIRROR_MB=961, or compact_pct=86 if my GPU has >4 GB VRAM; remove NVIDIA Reflex overrides on AMD/Intel.
4. Only apply patches/ if my Longshot version matches v4.3.1 (or rebase cleanly) and verify Longshot.exe verify passes.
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
