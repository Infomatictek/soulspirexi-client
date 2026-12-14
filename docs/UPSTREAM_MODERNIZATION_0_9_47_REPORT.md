# SoulspireXI Client — VanaCore Upstream Modernization Report (`v0.9.47`)

**Generated:** 2026-12-09  
**Integration Branch:** `feat/vanacore-upstream-0.9.47`  
**Verified Green Code Commit:** `6f28167393bdb4aea4942e414b9d1bbc1dccf4d2`  
**CI Workflow Run:** [`48381485930`](https://github.com/Infomatictek/soulspirexi-client/actions/runs/48381485930) (`completed` / `success` on public `$0.00` `windows-latest`)  
**Confirmation — Infrastructure Sprawl:** **0** new repositories, **0** new launchers, **0** new Docker containers, **0** new databases, **0** new services/management apps, and **0** new release pipelines were created.

---

## 1. Previous and Updated Upstream Versions & Commit Hashes

| Baseline / Ref | Repository / Branch or Tag | Version | Exact Commit SHA |
|---|---|---|---|
| Historical audited upstream baseline | `CatsAndBoats/VanaCore` (`upstream-04545ec5`, tracked by repo `main`) | `0.9.9` | `04545ec52120c2df527ac3c0c4ab32392cfc10c5` |
| Updated official upstream release | `CatsAndBoats/VanaCore` tag `v0.9.47` (`79a4c6f6`) | `v0.9.47` | `79a4c6f668fbe9260bf9c5e55f22192b70adaead` |
| Untagged upstream HEAD (audited, not merged) | `CatsAndBoats/VanaCore` `upstream/main` | `post-v0.9.47` (12 untagged commits) | `74b3c07379b1b7a494ecdc92da8e55959e644dfb` |
| Canonical SoulspireXI client branch | `origin/feat/vanacore-native-soulspire` (`v0.9.9-soulspire-native.34`) | `0.9.9` | `311bf4e2621acae67a619e57d327dc75a72465e8` |
| Published Testing client bundle | `Infomatictek/soulspirexi` `testing-client.bundle` (via `soulspirexi-launcher` `v2.2.3-testing.52`) | `v0.9.9-soulspire-native.35` | `3692013d9adb878ac57af30b89297b52e65cb318` |
| Latest SoulspireXI client branch merged from | `origin/fix/warrior-native-menu-display` (ancestor-verified over `.35` and `.34`) | `0.9.9` | `8f0eea998dad01e309ed1af2e12446301b5e175d` |

Note: `upstream/main` (`74b3c073`) contains 12 untagged commits ahead of `v0.9.47` (including `PolHook` mouse/input and Mbed TLS updates); `tools/upstream_sync_check.py --target upstream/main` predicts **0 merge conflicts** when a subsequent official upstream release tag is published.

---

## 2. SoulspireXI Integration Branch & Candidate Commit

- **Integration Branch:** `feat/vanacore-upstream-0.9.47` in `Infomatictek/soulspirexi-client`
- **Merge Commit (`v0.9.47` integration):** `bc3d01129a83f8b01286d8ec288e7f962f273583`
- **Green Verified Code & CI Candidate Commit:** `6f28167393bdb4aea4942e414b9d1bbc1dccf4d2`
- **Verified Ancestry:** `04545ec5`, `311bf4e2` (`.34`), `3692013d` (`.35`), `8f0eea99` (`fix/warrior-native-menu-display`), and `79a4c6f6` (`v0.9.47`) are all direct ancestors of `6f281673`.
- **Protected Refs Untouched:** `origin/main` (`04545ec5`), `origin/feat/vanacore-native-soulspire` (`311bf4e2`), `v0.9.9-soulspire-native.34`, and Testing/Stable launcher channels were left completely untouched; **0** `v*` tags were pushed.

---

## 3. Upstream Improvements Incorporated (`04545ec5..79a4c6f6`, 426 Commits / 487 Files)

- **Graphics & Rendering (`src/gfx/`, `src/dlss/`):** Direct3D 12 and Direct3D 11 backend improvements, albedo replay (`alb_replay`) / indoor & Mog House lamp lighting, batched emissive/effect lighting (`gfx_d3d12_mobatch.h`), sun shadow near/middle range consistency (`sun_soft_movers`), Stone Relief (`d3d8_kerb.h`), True Sky, settling snow & snow trails (`d3d8_snowfall.h`, `d3d8_snowprints.h`), foliage snow clipping, water ripple heuristics (`water_stretched`), and DLSS/FSR weather particle compositing (`fg_late`). Zero SoulspireXI modifications exist in `src/gfx/` or `src/dlss/`.
- **Authentication & Protocol (`src/shared/vanacore/tls.hpp`, `src/launcher/login.*`, `trust.cpp`, `account.cpp`):** Native Windows Schannel TLS 1.3 (`Credentials13` v5) / TLS 1.2 + SPKI `key_fingerprint` verification, xiloader 2.x/3.0.x negotiation, `lobby_tls`, `profile_relay`, DPAPI trust tokens, and TOFU/pinned server keys.
- **Native Lua Runtime & Windower Compatibility:** Upstream `LuaCore.dll` (`src/luacore/`) clean-room Windower C API stand-in, vendored SQLite + `lsqlite3` (`third_party/sqlite/`, `third_party/lsqlite3/`), `coroutine.schedule`/`close` parity, embedded script NUL-byte termination (`LuaResources` target in `VanaCore.Core.vcxproj`), and `WIN32`/WinHTTP HTTPS adapter (`tools/luatest/https_test.lua`).
- **UI, True Font & Compatibility:** Whole-label & shadow rendering (`textshade.hpp`, `chatfont_whole.h`), XIUI+ split HUD layout and keyboard/mouse/gamepad fixes, F11 Hide UI separation (`hideui::hidden_by_player`), endless Tab-target loop guard (`distance.cpp`), fresh camera matrix calculation (`[camera] view.fresh`), `/vana` UI redesign & Discord app selector, and `tools/luatest` / `tools/luacoretest` suites.

---

## 4. Existing SoulspireXI Functionality Preserved

- **66-Soul Engine & Menus (`src/core/soulspire/*`):** Authoritative JSON registry/weapon-config/visibility/action loading (`soul-identities.json`, `soul-weapon-config.json`, `soul_actions.tsv`, `visibility.tsv`, `soul-dynamic-spellbooks.json`, `soul-companions.json`), native Soul selection UI & `vana.soulspire` Lua API v2.
- **Warrior / Equipment / Flintlock Presentation (`8f0eea99` + `27d66a4`):** Per-player Soul identity resolution in native menus, item equipment job-eligibility tooltip/comparison filtering (`equipment_classes.inc`, `hooks.cpp`), Berserker dual-2H / Spartan spear+shield slot rules, and Flintlock dual-pistol pivot overlays (`flintlock-independent-models`, `soulspirexi`, `flintlock-akimbo-compact` in `src/core/pivot.cpp`).
- **Echo Companions & Branding:** Native combat/system log Echoes rebranding (`echoes_rebrand.hpp`, `chat.cpp`, `buttons.cpp`, `partylist.cpp`, `labeltext.cpp`, `targetwin.cpp`), per-Soul Echo nameplate emblems (`echo_icons.cpp`, `nameplates.cpp`), SoulspireXI Discord/window/menu branding, and `JumpPatch` teardown restoration (`ddc13f4`) ported into `hooks.cpp` for all 9 `imports::jump`/`imports::detour` sites.
- **Launcher, Defaults & Policy:** Default server `play.soulspirexi.com`, `[addons] ashita.enabled=0`, Ashita `4.30` interface/libs defaults, `soulspire_core` required/fixed addon, `[mcp] available=0` opt-in for Client Sentinel, and `/vana2` + dev command gating (`PLAYER-CMD-001` in `vana.lua`).

---

## 5. Obsolete Modifications Removed

- Deleted `src/shared/vanacore/tls_client.hpp` (superseded cleanly by upstream `v0.9.47` `src/shared/vanacore/tls.hpp`).
- Replaced SoulspireXI's custom `src/launcher/login.cpp` / `login.hpp` Schannel/xiloader wrapper with upstream `v0.9.47` `login.{hpp,cpp}`, `trust.cpp`, and `account.cpp`.
- Replaced SoulspireXI's custom `src/core/loader.cpp` Schannel relay with upstream `v0.9.47` native `tls.hpp` relay while keeping `loader_startup.hpp`.
- Removed newly introduced upstream R2/Azure/installer workflows (`.github/workflows/app.yaml`, `.github/workflows/installer.yaml`, `.github/scripts/bundle_app.ps1`) and GPL Section 7 Term 4 artwork (`assets/{appbg,discord_cover,download_retail,play,pol}.png`, `app/res/*.png|jpg|ico`, `installer/*.png`).

---

## 6. Supported Extension Interface (`plugin_api.h`) Investigation

Comparing `04545ec5..v0.9.47` on `src/shared/vanacore/plugin_api.h` showed only a directional enum constant fix (`VANACORE_EVENT_UP`/`DOWN`/`LEFT`/`RIGHT` in `0.9.45`) and **zero** new plugin APIs for `FFXiMain.dll` UI sprite hooks (`CYySprite`), magic/ability/equipment filtering, bootloader `GameStart` exit classification, HKLM `Interface` registry virtualization policy, or CLI argument/stdin credential transport. Moving `src/core/soulspire/*` into an external DLL plugin would force duplicating `imports::detour` / signature scans across separate binaries and risk hook-ordering races during shutdown/zone transitions. Keeping `src/core/soulspire/*` isolated behind minimal coordinated integration hooks inside `VanaCore.Core.dll` avoids competing hooks and aligns with the plugin-first-where-supported, minimal-engine-patch architecture.

---

## 7. Remaining Engine Modifications & Justification

All remaining non-`soulspire` modifications are cataloged in `UPSTREAM_SYNC.md` Section 3:
- **`src/gfx/`, `src/dlss/`:** **0 modified files, 0 modified lines.**
- **`src/launcher/{settings.hpp,settings.cpp,main.cpp}`:** Default `play.soulspirexi.com`, `--password`/`--pass`/INI/JSON plaintext password refusal, `--password-stdin` with `SecureZeroMemory`, SoulspireXI naming.
- **`src/core/{registry.cpp,registry_policy.hpp}`:** Read-only HKLM `Interface\0001` passthrough for retail `polcore.dll` (`3C07C1A3`) `patch.ver` decryption.
- **`src/core/{loader.cpp,loader_startup.hpp,overlay.{hpp,cpp}}`:** Pre-`Direct3DCreate8` `GameStart` failure classification (`kExitGameStartFailed`) and `patch.ver` trace diagnostics.
- **`src/core/{input.cpp,sigs.cpp}`:** Guarded `0x6AE818B4` signatures and pattern-scanned `is_xinput_device` / gamepad selectors.
- **`src/core/{addons,plugins,lua_api,mcp,discord,pivot,gui,window,dllmain,shutdown,packets,singlemenu,chat,buttons,partylist,labeltext,targetwin,statuswindow,nameplates,compat/ashita/core}.*`:** Reuse of upstream hooks/lifecycle without adding duplicate hooks, Ashita `4.30` & `ashita.enabled=0` defaults, `[mcp] available=0` default, SoulspireXI + Flintlock server pivot overlays, and deterministic teardown order.

---

## 8. Before-and-After File and Line Divergence Statistics

| Metric | Before (`04545ec5..8f0eea99`) | After (`v0.9.47..6f281673`) | Delta |
|---|---|---|---|
| Upstream base commits ahead | 86 custom commits | 90 custom commits (incl. 4 modernization/CI commits) | +4 commits |
| Total changed files vs upstream base | `103` files | `119` files (includes upstream Term-4 deletions + `upstream_sync_check.py`) | +16 files |
| Total line insertions / deletions vs upstream base | `+13,843 / -1,642` | `+13,544 / -1,950` | `-299` insertions |
| `src/launcher/` + `src/shared/` divergence | `9` files (`+677 / -298`) | `5` files (`+99 / -38`) | **`-85%` insertions (`-578`)** |
| `src/core/` changed files (non-`soulspire`/non-`test`) | `38` files (`62` total `src/core/`) | `38` files (`62` total `src/core/`) | Unchanged (`0` new hook files) |
| `src/core/soulspire/` size | `21` files, `9,877` lines | `21` files, `9,939` lines | `+62` lines (`JumpPatch` teardown) |
| `src/gfx/` & `src/dlss/` divergence | `0` files (`+0 / -0`) | `0` files (`+0 / -0`) | `0` |

---

## 9. Authentication & Security Verification

- **CLI / INI / JSON Hardening:** Verified in `src/launcher/main.cpp` & `settings.{hpp,cpp}` that `--password`, `--pass`, INI `[server] password=`, and JSON `"password"` are rejected; CI Step 9 executed `VanaCore.exe --user ci_test --password forbidden_plaintext` on `windows-latest` and confirmed non-zero refusal exit without launching.
- **`--password-stdin` & Memory Scrubbing:** Preserved `read_password_stdin()` + `SecureZeroMemory` in `main.cpp` / `settings.cpp` and verified upstream `login::Request::wipe()` & `Result::wipe()` zero secret buffers via `SecureZeroMemory`.
- **TLS 1.3/1.2 & Certificate Key Pinning:** Verified via `VanaCore.SettingsTest.exe` on `windows-latest` (`AcquireCredentialsHandleW` with `Credentials13` `dwVersion=5`, `login::resolve`, closed-port `ServerProblem`, non-TLS loopback `ServerProblem`, zero password leakage, `tls::Client::connect` fail-closed state).
- **Registry & Bootloader Safety:** Preserved `registry_policy.hpp` (read-only HKLM `Interface` passthrough) and `loader_startup.hpp` (`classify_game_start_exit` -> `kExitGameStartFailed`), covered by `VanaCore.SettingsTest.exe`.

---

## 10. Automated & Graphical Test Results

### Automated / CI Verification (`6f281673`, GitHub Run [`48381485930`](https://github.com/Infomatictek/soulspirexi-client/actions/runs/48381485930), `$0.00` public `windows-latest`)
- **Solution Build (`build-release.bat`):** `Release|x86` (`VanaCore.Launcher`, `VanaCore.LuaCore`, `VanaCore.Core`, `VanaCore.Dlss` x64) — **PASSED** (Step 6).
- **`VanaCore.SettingsTest.exe`:** Compiled and exited `0` (zero `FAIL:` annotations) — **PASSED** (Step 7).
- **`VanaCore.GfxTest`:** Compiled cleanly (`Release|x86`) — **PASSED** (Step 7; offscreen GPU execution not run on headless CI VM).
- **`equipment_slots_test.exe`:** Compiled with MSVC x86 `/std:c++20` and executed against Warrior Berserker + Spartan `rules` + `slotEligibility` matrix — **PASSED** (Step 7).
- **Real VanaCore Lua Engine (`tools\luatest\run.cmd`):** Executed all 4 suites with fail-closed exit checks (`pack_test.lua`, `https_test.lua`, `require_test.lua`, `settings_test.lua`) — **PASSED** (Step 7). (Also verified locally under `luajit` inside `soulspirexi/gha-runner:v2.338.2`: `pack_test.lua` `56 checks, 0 failed`; `settings_test.lua` `92 checks, 0 failed`.)
- **Windower `LuaCore.dll` Parity (`tools\luacoretest\run.cmd`):** Export verification + `parity.lua` under `LuaCore.dll` — **PASSED** (Step 7).
- **Hygiene & Package Completeness:** `python tools\verify_soulspire_hygiene.py --package-dir`, CLI `--password` refusal, NVIDIA DLSS/AMD FSR SHA-256 verification, absence of `VanaCore.Core.map` / `ffximain_functions.bin` / `dlss/nvngx_dlssnr.dll` — **PASSED** (Steps 5, 9, 10).
- **20-Table `addons/vanacore/libs/gamedata/` Audit (local `luajit` + `python3` in `gha-runner`):** All 20 tables in `manifest.lua` + 10 `items_*.lua` shards (`25,258` items, `890` spells, `605` abilities, `209` weapon skills, `24` jobs, etc.) + `equip_mods.json` (`12` keys) parsed cleanly with exact expected row counts (`0` upstream changes in `04545ec5..v0.9.47`).
- **Paired Launcher Read-Only Baseline (`soulspirexi-launcher` `origin/main` `1752bb9`):** Inside `soulspirexi/gha-runner:v2.338.2`, `python3 -m unittest discover -s tests` passed **80/80** tests (`4.917s`) and `python3 tests/run_soul_lua_tests.py` passed **24/24** LuaJIT suites.

### Live Graphical / Runtime Verification (NOT Executed)
- Live native Windows graphical runtime testing (authentication against `play.soulspirexi.com`, character select, zoning, DX11/DX12/DLSS/FSR rendering, menus, Echo party presentation, controller/keyboard/mouse live gameplay, clean upgrade & rollback test from `.35`) was **not executed** in this Linux session. Artifact metadata retains `runtime_certified: false` (`DEC-002` / `BLK-005`).

---

## 11. Existing Defects vs. Newly Introduced Defects

- **Pre-Existing Unpublished Client Fix Branches (Preserved Untouched, Not Merged):**
  - `origin/feat/soul-action-002-universal-eligibility` (`7dff9dd`, `d7008cf`, `ddc13f4`): Only teardown-safety `JumpPatch` from `ddc13f4` was ported into `hooks.cpp`; gameplay hook changes were left untouched for independent owner triage.
  - `origin/feat/echo-combat-log-rebranding` (`8bbd6e3`): Fixes color-code word boundaries and chat modes 26–28 in `echoes_rebrand.hpp`; left untouched on `origin` for independent review.
- **Previously Reported Defects Investigated:**
  - *Server SIGSEGV in Echo combat deaths / party disband:* Already diagnosed and resolved server-side in `Infomatictek/soulspirexi` Patches `0084` (`db1a09d`) and `0085` (`463c1e9`) per `PATCH_LEDGER.md` / `SYSTEM_REGISTRY.md`.
  - *Missing game-data categories & Warrior client regressions:* All 20 `addons/vanacore/libs/gamedata/` tables verified intact (`25,258` items, exact `manifest.lua` counts); Warrior Berserker/Spartan equipment & per-player menu display fixes (`27d66a4`, `8f0eea99`) preserved and MSVC-tested in `equipment_slots_test.exe` and `VanaCore.SettingsTest.exe`; `soulspirexi-launcher` `origin/main` passed `80/80` Python + `24/24` LuaJIT tests (`CLIENT_MODERN_001_CLOSEOUT.md`'s earlier Windows POSIX `/tmp` failure is no longer failing on Linux `origin/main`).
- **Newly Discovered Upstream `v0.9.47` Test Defects (Resolved Without Weakening):**
  1. `tools/luatest/require_test.lua` threw on `luacore::ensure();` added by upstream `v0.9.47` in `src/core/lua_api.cpp:3773` (fixed by teaching `require_test.lua`'s parser to recognize `luacore::ensure();` as a non-path initialization call).
  2. `tools/luatest/settings_test.lua` mocked `vana.paths = { install = scratch }` without `addons`, crashing `src/core/lua/vana.lua:524` (fixed by adding `addons = scratch .. '\\addons'`, plus `|| exit /b 1` guards in `tools/luatest/run.cmd`).
  3. Integration merge test assertion in `settings_test.cpp` updated for upstream `login::Request::wipe()` in-place `SecureZeroMemory` behavior (checks every byte/wchar is `\0` without altering `wipe()`).
- **Newly Introduced Unresolved Defects:** None known from CI compilation/automated tests; live DX11/DX12 graphical & gameplay behavior on Windows remains unverified (`BLK-005`).

---

## 12. GPL-3.0-or-Later & Distribution Compliance Findings

- `LICENSE`, `LICENSING.md`, `THIRD_PARTY_NOTICES.md`, `licenses/LICENSE-NVIDIA-DLSS.txt`, and `licenses/LICENSE-AMD-FSR-SDK.md` preserved and verified by CI Step 9.
- `LICENSING.md` updated to identify `v0.9.47` (`79a4c6f668fbe9260bf9c5e55f22192b70adaead`) and SoulspireXI Corresponding Source at `https://github.com/Infomatictek/soulspirexi-client`.
- Section 7 Term 4 artwork & branding hygiene enforced by `tools/verify_soulspire_hygiene.py` (`assets/{appbg,banner,discord_cover,download,download_retail,logo_text,logo_text_transparent,play,pol}.png`, `addons/vanacore/vana/banner.png`, `app/res/*.png|jpg|ico`, `installer/*.png` absent; SoulspireXI logos present; zero `CatsEyeXI` runtime defaults; `VanaCore.Core.map`, `ffximain_functions.bin`, `dlss/nvngx_dlssnr.dll` excluded from runnable stage).

---

## 13. Candidate CI Artifact Location & Provenance

- **Workflow Run:** [`48381485930`](https://github.com/Infomatictek/soulspirexi-client/actions/runs/48381485930) (public `$0.00` `windows-latest` runner; runtime `2026-12-09T19:04:27Z` -> `2026-12-09T19:12:04Z`)
- **Artifact Name:** `soulspirexi-client-experimental-win32-6f28167393` (GitHub Artifact ID `16324028873`)
- **Artifact Size & Digest:** `98,872,213` bytes, `sha256:cadeab99c0c5b6e318adf5bd4d80b271965a23fe4db9a9f333a2a35b9f81afb4` (expires `2026-12-14T19:11:54Z`)
- **Contains:** Runnable client ZIP (`VanaCore.exe`, `VanaCore.Core.dll`, `LuaCore.dll`, `dlss/*`, notices, `SHA256SUMS.txt`), `ARTIFACT_SHA256SUMS.txt`, and `build-provenance.json` (`runtime_certified: false`).
- **Signed Launcher Publication:** **Not performed** (private `ECDSA-P256-SHA256` Testing manifest signing and prerelease tag publication held pending owner approval).

---

## 14. Rollback Verification

- `origin/main` (`04545ec5`), `origin/feat/vanacore-native-soulspire` (`311bf4e2`), experimental tag `v0.9.9-soulspire-native.34`, Testing launcher `v2.2.3-testing.52` (`3692013d` `.35`), and Stable launcher `v2.1.8` remain completely untouched and immediately recoverable.
- Zero destructive operations or force-pushes occurred; `feat/vanacore-upstream-0.9.47` is cleanly isolated in `/mnt/user/soulspire-dev/worktrees/vanacore-upstream-0.9.47`.

---

## 15. Blocked / Incomplete Work

1. **Live Native Windows VM Playtest (`BLK-005` / `DEC-002`):** No interactive Windows VM/GPU runtime session was executed here; DX11/DX12/DLSS/FSR rendering, login to `play.soulspirexi.com`, zoning, menus, controller/keyboard/mouse play, Echo party HUD/nameplates, and `.35 -> v0.9.47` clean upgrade/rollback testing on Windows remain pending (`runtime_certified: false`).
2. **Private Testing Candidate Bundling & Signing (`DEC-027`):** `ECDSA-P256-SHA256` manifest signing and `soulspirexi` private TIPC / `testing-client.bundle` staging require explicit owner authorization and production pipeline secrets.
3. **Host `g++` Absence:** Linux host container `soulspirexi/gha-runner:v2.338.2` lacks `g++`, so `equipment_slots_test.exe` ran on Windows MSVC x86 CI (`Step 7` PASS) rather than locally on Linux.

---

## 16. Final Readiness Recommendation

**Recommendation: READY FOR OWNER REVIEW, PRIVATE WINDOWS VM TESTING, AND TAGGED EXPERIMENTAL CANDIDATE STAGING (`NO` to immediate Testing/Stable promotion until `BLK-005` passes).**

Suggested next steps after owner review:
1. Review `feat/vanacore-upstream-0.9.47` (`6f28167393bdb4aea4942e414b9d1bbc1dccf4d2`) and merge or fast-forward `feat/vanacore-native-soulspire` once approved (also decide whether to cherry-pick `origin/feat/echo-combat-log-rebranding` `8bbd6e3` separately).
2. Download artifact `16324028873` (`soulspirexi-client-experimental-win32-6f28167393`) or cut an owner-authorized experimental prerelease tag to execute the live Windows VM graphical + `play.soulspirexi.com` certification checklist (`logs\vanacore.log` + Tester Command Center cases) before publishing to `Testing`.

---

## 17. Acceptance Remediation Addendum (`v0.9.47`)

Following independent acceptance rejection (**FAIL**) of candidate `e4fa13013bf18d25d3c6ce02143067c852698e4c`, code-level remediation across all 12 acceptance gates was completed across three isolated branches (zero new repositories, launchers, Docker containers, databases, services, or release pipelines; `Testing` and `Stable` channels remain on hold):

- **`Infomatictek/soulspirexi-client` (`feat/vanacore-upstream-0.9.47`):** Code remediation commit `8c14f6ff1ef9fce02439d46b32fc8ee200fc8924` (+ this report commit).
- **`Infomatictek/soulspirexi-launcher` (`feat/vanacore-047-remediation`):** `b157f3a4999c9d1571bef0e11ca55905517cb925` (`[skip ci]`).
- **`Infomatictek/soulspirexi` (`feat/vanacore-047-runner-remediation`):** `9c45352972d68873711c0a52ac26ea4bc54ca59f`.

### Gate-by-Gate Remediation Summary

| Gate | Status | Summary |
|---|---|---|
| 1. Recover audit evidence | **PARTIAL / UNAVAILABLE FIXTURES** | Searched all Linux workspaces and fetched `origin` across all 3 repos: `acceptance-fixtures/047-audit/*` (`ACCEPTANCE.md`, `native-rollback-result.json`, `roster-results.txt`) and local Windows audit commit `92f88d9` are not present in this environment. The three named Codex fixes (DLL branding in `src/core/VanaCore.Core.rc`, `v0.9.47` / `79a4c6f6` attribution in `README-SOULSPIRE-EXPERIMENTAL.txt`, and stopping hosted `windows-latest` candidate runs) were re-implemented directly. |
| 2. P0 Authentication security | **CODE FIXED — MSVC EXECUTION BLOCKED ON LINUX** | Defaulted `[server] keycheck` / `key_check` to `true` (`settings.{hpp,cpp}`, `account.hpp`, `main.cpp`); removed `loopback` silent overwrite & rejected empty presented keys (`trust.cpp:judge`); removed `!key_held`, interactive acceptance bypass, `--diagnose` `[&]{return true;}`, and `lobby_port` mismatch pass-through (`account.cpp`); added `allow_protocol_negotiation()` blocking `3.x -> 2.x` plaintext lobby downgrade & pinned `initial_key` (`login.{hpp,cpp}`); added fail-closed `verify_lobby_peer_key` & `lobby_security_ready` (`src/core/loader_trust.hpp`) terminating `data_connect`, `view_relay_client`, `profile_relay_client`, and `run_game` on empty/mismatched peer keys (`loader_lobby.h`, `loader_profile.h`, `loader.cpp`). Added real callback regression tests in `settings_test.cpp` (`VanaCore.SettingsTest.vcxproj`); Windows MSVC compilation/execution is **BLOCKED** here (no MSVC compiler on Linux host). |
| 3. P0 Transactional native rollback | **CODE FIXED — `.NET` EXECUTION BLOCKED ON LINUX** | Refactored `ModernClientConfigGenerator.cs` and `ModernClientInstallService.cs` to extract into an isolated `.stage-*` dir, verify every staged file against `SHA256SUMS.txt` before activation, snapshot all `ManagedFiles` (no hardcoded 5-file list) into `.rollback/snapshot.json` + `.rollback/files/`, write `.txn-pending.json` before swap for automatic crash recovery, delete all candidate-only files (`LuaCore.dll`, etc.) on rollback with byte-for-byte SHA-256 verification, and preserve user `vanacore.<acct>.ini`, `login/*`, and overlay data. Added disposable-dir C# tests in `ModernClientIntegrationTests.cs`; `dotnet test` execution is **BLOCKED** here (no `.NET` SDK on Linux host). |
| 4. P1 Canonical 66/66 Soul icons | **PASS (Python + Manifests + Lua) / C++ CODE FIXED** | Updated `src/core/soulspire/state.{hpp,cpp}` (`load_companions_json`, `resolve_soul_icon_asset`, `resolve_party_member_icon_asset`, `reset_all`) to parse `jobId`, `branchId`, `internalKey`, and `displayName` from `soul-companions.json` and resolve strictly via `job_branch_to_icon_asset_[job][branch]` -> `soul_key_to_icon_asset_` (zero manual aliases, zero filename guesses). Enforced 66/66 `(jobId, branch)` <-> `(jobId, branchId)` <-> PNG <-> manifest parity in `scripts/verify-launcher-manifest.py` and `tests/test_echo_party_icons.py` (**PASS**, including `Stillwater -> chiweaver.png`, `Martyr -> aegistemplar.png`, `Shinobi -> kurogane.png`). |
| 5. P1 Missing custom functionality | **CODE RECONCILED (`UPSTREAM_SYNC.md` Section 6)** | Ported `8bbd6e3` (`echoes_rebrand.hpp`), `e1a8578` (`packets.{hpp,cpp}` canonical `SS*` + `OX*` compat, `DEC-033` check), and `7dff9dd` + `d7008cf` (casting BLU-range bypass, `spell_res` range/cursor/rule cleanup, `hook_spell_name_lookup`, `decide_menu_spell_range`, `dynamic_runtime` Lua diagnostics) with `JumpPatch` teardown. Explicitly documented excluded `b09d21b` and superseded `a8d5cb3`. |
| 6. P1 Test integrity & Lua failures | **PASS (81/81 Python, 24/24 Ashita Lua, 4/4 VanaCore Lua)** | Added `tools/luacoretest/verify_transcript.py` (`40/40` checks self-tested) wired into `tools/luacoretest/run.cmd` without Windower dependency; fixed POSIX `/tmp` + `rm -rf`/`mkdir -p`/CWD temp failures in `cache_and_sync_test.lua`, `perf_diag_test.lua`, `soulspire_core_integration_test.lua`, `weapon_presentation_test.lua`, `weapon_render_probe_test.lua`, `resource_audit_test.lua`, and `test_vanacore_entrypoint_lifecycle.lua` (refreshed test-file hashes in manifests). Confirmed Echo combat crash cases (`SCMP-27`..`30`) track server Patches `0084`/`0085` and require live Windows + server combat certification. |
| 7. P1 Private Windows runner policy | **PASS (Code + Policy)** | Removed `push:` and `pull_request:` triggers from `.github/workflows/build-windows-x86.yml` (tags/manual only) to prevent hosted `windows-latest` candidate runs. Updated `tools/private_client_build.py`, `scripts/build-private-vanacore.ps1`, `.github/workflows/private-vanacore-windows.yml`, and `tests/test_private_client_build.py` (**6/6 PASS**, plus `prepare` verified on both `.35` and `v0.9.47` candidate `8c14f6ff`) to support safe pinned `client_ref` + 40-hex `client_commit` selection on `[self-hosted, Windows, X64, soulspire-windows]`. |
| 8. Licensing, branding & provenance | **PASS (`verify_soulspire_hygiene.py`)** | Updated `VanaCore.Core.rc` (`SoulspireXI`), `README-SOULSPIRE-EXPERIMENTAL.txt` (`v0.9.47` / `79a4c6f6`), excluded un-cleared `addons/vanacore/libs/gamedata/` from `build-release.bat` + rejected it in `verify_soulspire_hygiene.py` and `private_client_build.py`, documented DAT/CatsEyeXI exclusion in `LICENSING.md` and `UPSTREAM_SYNC.md`. Verified `third_party/dlss/fetch-dlss.ps1` & `third_party/fsr/fetch-fsr.ps1` pinned SHA-256 inventories. |
| 9. Runtime certification | **BLOCKED** | Requires owner-dispatched private Windows VM build + interactive Windows GPU execution against `play.soulspirexi.com` (all 66 Souls, menus/hooks, DX11/DX12, input, login/zoning, Echo `SCMP-27`..`30`, and `.35 -> 0.9.47` live upgrade/rollback). |
| 10–12. No-sprawl & holds | **PASS** | Zero new repos/launchers/containers/DBs/services/pipelines; `Testing` and `Stable` remain on hold; only isolated feature branches pushed. |
