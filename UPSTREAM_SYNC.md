# Upstream Synchronization Strategy (`CatsAndBoats/VanaCore`)

This repository (`Infomatictek/soulspirexi-client`) tracks SoulspireXI's native Windows FFXI client fork (`CLIENT-MODERN-001`, governed by `DEC-025`, `DEC-026`, `DEC-030`, and `DEC-043` in `Infomatictek/soulspirexi`).

It is derived from [CatsAndBoats/VanaCore](https://github.com/CatsAndBoats/VanaCore) with full upstream Git history and licensing preserved.

---

## 1. Pinned Upstream Release & Branching Model

| Field | Value |
|---|---|
| Upstream repository | `https://github.com/CatsAndBoats/VanaCore.git` |
| Upstream remote name | `upstream` |
| Current synchronized upstream release | `v0.9.57` (`e5ff4dd5027832823502f2cdf2c2dcda6b3db739`) |
| Historical audited upstream baseline | `04545ec52120c2df527ac3c0c4ab32392cfc10c5` (`upstream-04545ec5`, `0.9.9`) |
| Canonical SoulspireXI development branch | `feat/vanacore-native-soulspire` (`v0.9.9-soulspire-native.*` / `v0.9.47-soulspire-native.*`) |
| Repository `main` branch | Intentionally tracks historical upstream `04545ec5` — **never** develop SoulspireXI features on `main` |
| Upstream license | `GPL-3.0-or-later` with GNU GPL Section 7 additional permissions (NVIDIA DLSS SDK, AMD FSR SDK, game/plugins/addons) and Section 7 Term 4 (name & logo trademark / proprietary artwork restriction) |

### Configuring Remotes Locally

```bash
git remote add upstream https://github.com/CatsAndBoats/VanaCore.git
git fetch upstream --tags
```

New SoulspireXI feature and upstream-sync worktrees must ALWAYS branch from `origin/feat/vanacore-native-soulspire`:

```bash
git worktree add -b sync/upstream-v0.9.XX <path> origin/feat/vanacore-native-soulspire
```

---

### Integration notes for v0.9.57

The review branch combines the canonical Warrior menu and equipment tests at `364824d` with
the previous integration at `e72f2d9`, then merges the official `v0.9.57` tag. The graphics,
DLSS and TLS libraries match upstream. The launcher and settings tests link the same TLS library.
On first contact without an explicit pin, login stops if the client cannot save the server key.

Incoming packets still reach Soulspire when no addon subscribes. The menu uses upstream's
`wanted()` decision and retains the legacy module conflict check. The addon manager reserves
`soulspire_core` and allows VanaCam installation. The lint baseline uses the pre-update
integration's measurements for the existing Soulspire code and settings tests.

The release package includes the Mbed TLS license. The Lua game-data tests use the source
checkout. The package still excludes those tables, so passing those tests does not establish
data availability on a clean profile. The standalone LuaCore check validates the transcript
against the test modules. Comparison with Windower requires a separate reference DLL.

This source update leaves the launcher manifests unchanged. Before promotion, verify installation
and rollback on a disposable profile, then record login, zoning, menu input, Echo rendering and
Direct3D behavior on the candidate build through the existing Windows certification process.

## 2. Obsolete SoulspireXI Patches Replaced by Upstream `v0.9.47`

| Removed Custom Code | Upstream `v0.9.47` Replacement | Notes |
|---|---|---|
| `src/shared/vanacore/tls_client.hpp` | `src/shared/vanacore/tls.hpp` | Upstream Schannel TLS 1.2/1.3 (`Credentials13` v5) + SPKI `key_fingerprint` supersedes SoulspireXI's custom `tls_client.hpp`. |
| Custom `src/launcher/login.{hpp,cpp}` TLS & 3.0.0 framing | Upstream `src/launcher/login.{hpp,cpp}`, `trust.cpp`, `account.cpp` | Native upstream xiloader 2.x/3.0.x negotiation, DPAPI trust tokens, TOFU/pinned keys, and `lobby_tls`/`profile_relay`. |
| Custom `src/core/loader.cpp` Schannel relay | Upstream `src/core/loader.cpp` (`tls.hpp`) | Uses upstream TLS data/view/profile relay while retaining `loader_startup.hpp`. |

---

## 3. Unavoidable Upstream Engine Modification Inventory

`plugin_api.h` v1 (`docs/plugins/README.md`) covers generic frame, Direct3D8, ImGui, packet, chat/command, and DirectInput hooks, but does **not** expose `FFXiMain.dll` UI sprite/hook integration (`buttons.cpp`, `statuswindow.cpp`, `partylist.cpp`, `labeltext.cpp`, `targetwin.cpp`), CLI/INI credential hardening, HKLM `Interface` read-only registry passthrough, or coordinated game-thread/menu teardown ordering. Accordingly, SoulspireXI retains minimal documented engine integration points while isolating all Soulspire gameplay state, equipment policy, DAT/UI rebranding, and custom HUD textures inside `src/core/soulspire/*`.

| File(s) | Purpose | Can Upstream `plugin_api.h` Replace It? |
|---|---|---|
| `src/launcher/{settings.hpp,settings.cpp,main.cpp}` | Default server `play.soulspirexi.com`; refuse `--password`/`--pass`, INI `password=`, and JSON `"password"`; read credentials via `--password-stdin` with `SecureZeroMemory`; SoulspireXI branding. | No (launcher executable runs out-of-process before core/plugins exist). |
| `src/core/registry.cpp`, `registry_policy.hpp` | Keep retail `HKLM\SOFTWARE\WOW6432Node\PlayOnline*\Interface\0001` read-only passthrough so retail `polcore.dll` (`3C07C1A3`) decrypts `patch.ver`, falling back to HKCU only if absent. | No (installed inside `VanaCore.Core` before plugins initialize). |
| `src/core/loader.cpp`, `loader_startup.hpp`, `overlay.{hpp,cpp}` | Track `Direct3DCreate8` & `patch.ver` decryption trace; classify pre-`Direct3DCreate8` `GameStart` return (incl. `S_OK`) as `kExitGameStartFailed`. | No (bootloader lifecycle occurs before plugin load). |
| `src/core/input.cpp`, `sigs.cpp` | Pattern-scan `is_xinput_device` & gamepad selectors safely; guard `FFXiMain.dll` build differences (`0x6AE818B4`). | No (engine signature & input bootstrap). |
| `src/core/{addons,plugins,lua_api,mcp,discord,pivot}.{hpp,cpp}` | Require `soulspire_core`, default `[addons] ashita.enabled=0`, `4.30` Ashita interface default, `dinput_state` Lua forwarding, `[mcp] available=0` default, SoulspireXI Discord app policy, SoulspireXI + Flintlock server overlays first. | No (`VanaCore.Core` subsystem configuration & load order). |
| `src/core/packets.cpp`, `shutdown.cpp`, `window.cpp`, `gui.cpp`, `dllmain.cpp` | Forward frame/device/packets/cursor/teardown lifecycle events to `vanacore::soulspire` and ensure deterministic hook teardown order before exit. | Partially (`window`/`gui`/`packets` callbacks exist in `plugin_api.h`, but coordinated `FFXiMain.dll` hook ordering requires `VanaCore.Core` lifecycle). |
| `src/core/{chat,buttons,partylist,labeltext,targetwin,statuswindow,nameplates}.cpp`, `singlemenu.{hpp,cpp}` | Reuse upstream's existing `FFXiMain.dll` hooks (zero duplicate hooks) for Soul names, Echoes terminology rebrand, Echo nameplate icons, and single-menu cleanup. | No (`plugin_api.h` does not expose `CYySprite` / party / target / nameplate letter draw hooks). |
| `src/gfx/`, `src/dlss/` | **0 modified lines** — 100% unmodified upstream rendering, DX11/DX12, DLSS, and FSR engine. | N/A (unmodified). |

---

## 4. Repeatable Upstream Synchronization Procedure

1. **Inspect & Compatibility Check (Read-Only):**
   ```bash
   git fetch upstream --prune --tags
   python3 tools/upstream_sync_check.py --target v0.9.XX
   ```
   Review generated divergence stats, `git merge-tree` conflict preview, `src/gfx/`/`src/dlss/` deltas, `plugin_api.h` changes, and high-risk security/signature diffs.
2. **Create Isolated Sync Worktree:**
   ```bash
   git worktree add -b feat/vanacore-upstream-0.9.XX ../vanacore-upstream-0.9.XX origin/feat/vanacore-native-soulspire
   cd ../vanacore-upstream-0.9.XX
   git merge --no-ff --no-commit v0.9.XX
   ```
3. **Resolve Conflicts & Verify Hygiene:**
   - Never restore CatsEyeXI server defaults, Discord App IDs, forced `cexidats`/`cexislots`/`customcolors` plugins, plaintext `--password` acceptance, or proprietary Vekien artwork (`assets/logo*.png`, `assets/banner.png`, `assets/appbg.png`, `assets/discord_cover.png`, `assets/download_retail.png`, `assets/play.png`, `assets/pol.png`, `addons/vanacore/vana/banner.png`, `dlss/nvngx_dlssnr.dll`).
   - Run locally:
     ```bash
     python3 tools/verify_soulspire_hygiene.py
     python3 tools/upstream_sync_check.py --target v0.9.XX
     ```
4. **Verify via Private Windows VM Runner (No Hosted Windows Candidate Runs):**
   - Public `.github/workflows/build-windows-x86.yml` triggers **only** on `v*` tags and explicit `workflow_dispatch` — never run GitHub-hosted `windows-latest` candidate builds on feature branch pushes.
   - Use the private self-hosted runner workflow in `Infomatictek/soulspirexi` (`.github/workflows/private-vanacore-windows.yml`, `runs-on: [self-hosted, Windows, X64, soulspire-windows]`) to build `Release|x86` + `Dlss x64`, run `VanaCore.SettingsTest.exe`, `VanaCore.GfxTest` compile, `equipment_slots_test.exe`, `tools/luatest/run.cmd`, `tools/luacoretest/run.cmd` (with `verify_transcript.py`), CLI `--password` refusal, `verify_soulspire_hygiene.py --package-dir`, dependency inventory, and `build-provenance.json`.
5. **Runtime Verification Gate (`DEC-002` / `BLK-005`):**
   - CI passing sets `runtime_certified: false`. Never promote or set `clientVerified: true` without live native Windows VM / client verification against `play.soulspirexi.com` (`logs\vanacore.log` + `/test certifications` evidence).

---

## 5. License & Redistribution Compliance

Every build artifact generated from this repository MUST:

1. Preserve `LICENSE` (`LICENSE.txt`), `LICENSING.md`, `THIRD_PARTY_NOTICES.md`, and `licenses/` (`LICENSE-NVIDIA-DLSS.txt`, `LICENSE-AMD-FSR-SDK.md`, and Ashita SDK GPL/LGPL texts).
2. Comply with GPL Section 7 Term 4 in any modified SoulspireXI distribution:
   - Never present a modified build as upstream VanaCore or as made/endorsed by Vekien (state clearly that it is based on VanaCore, including `VanaCore.Core.rc` DLL metadata).
   - Remove and replace all proprietary all-rights-reserved Vekien artwork and ensure exact Corresponding Source is available in `Infomatictek/soulspirexi-client`.
3. Verify third-party binary SDKs strictly against pinned SHA-256 hashes (`third_party/dlss/fetch-dlss.ps1`, `third_party/fsr/fetch-fsr.ps1`), keep private symbols (`VanaCore.Core.map`, `*.pdb`, `dependency-inventory.json`) and un-cleared game-derived tables (`addons/vanacore/libs/gamedata/`) out of the runnable ZIP, and never bundle restricted binaries such as `nvngx_dlssnr.dll`.

---

## 6. Reconciled, Excluded & Superseded Unpublished Client Branches (`v0.9.47` Remediation)

| Branch / Commit | Status in `feat/vanacore-upstream-0.9.47` | Disposition & Rationale |
|---|---|---|
| `origin/feat/soul-action-002-universal-eligibility` (`7dff9dd`, `d7008cf`) | **Included (surgically ported)** | Ported dynamic `>=512` BLU-range bypass (`should_bypass_magic_list_blu_check`), `spell_res` range/cursor/rule cleanup, `hook_spell_name_lookup` (`/ma` resolution for dynamic spells), `decide_menu_spell_range`, and Lua `dynamic_runtime` diagnostics while preserving `JumpPatch` teardown (omitting `d7008cf`'s unintended partial revert of older `state.cpp` work; `ddc13f4` `JumpPatch` was already merged). |
| `origin/feat/echo-combat-log-rebranding` (`8bbd6e3`) | **Included (cherry-picked)** | Preserves FFXI `0x1E`/`0x1F`/`0x7F`/`0xFD` color codes when matching `Trust`/`alter ego` strings and enables Echo combat log rebranding on modes `26`/`27`/`28` while excluding player chat (`3`/`211`/`217`/`219-222`). |
| `origin/feat/brand-001-phase2-namespace-retirement` (`e1a8578`) | **Included (reconciled)** | Adds canonical `SSHD`/`SSSI`/`SSTL`/`SSKE` + `[SSHUD]`/`[SSMOB]`/`[SSTAL]`/`[SSBST]` packet handling alongside temporary `OX*` fallback, plus `DEC-033` namespace hygiene check in `verify_soulspire_hygiene.py`. |
| `origin/feat/client-modern-001-native-cutover` (`b09d21b`) | **Excluded (launcher scope)** | Packaging change for Ashita runtime removal is superseded by `Infomatictek/soulspirexi-launcher` manifest & transactional installer architecture (`DEC-028`). |
| `origin/feat/art-icon-001-native-party-icons` (`a8d5cb3`) | **Superseded** | Original PR merged earlier in `.22`; its fallback `"assets/crystals/" + norm + ".png"` bug (41/66 mismatch) is superseded by canonical `jobId`/`branchId` lookup from `soul-companions.json` (`66/66` verified). |
