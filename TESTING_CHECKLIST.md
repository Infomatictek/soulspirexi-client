# SoulspireXI Client (VanaCore) — Phase 1 Minimal Runtime Test Checklist

## Prerequisites
- Existing Windows FFXI + PlayOnline installation (never mutated).
- Valid SoulspireXI account on canonical `play.soulspirexi.com` (do NOT create a separate game server).
- Download `SoulspireClient-<version>-<sha>-win32-testing.zip` and `.sha256` from GitHub Actions (`Infomatictek/soulspirexi-client`).

## Install (Isolated Side-by-Side Directory)
1. Verify ZIP SHA-256 against the `.sha256` file:
   `Get-FileHash .\SoulspireClient-*.zip -Algorithm SHA256`
2. Extract to an isolated folder beside your existing Ashita install, e.g. `C:\SoulspireXI\ModernClient\` (never overwrite `Ashita\` or `Game\`).
3. Copy `vanacore.minimal.ini` to `vanacore.ini` and `scripts\boot.minimal.txt` to `scripts\boot.txt`.
4. Set `[client] pol=` and `[client] ffxi=` in `vanacore.ini` to your base `PlayOnlineViewer` and `FINAL FANTASY XI` paths (or launch via SoulspireXI Launcher Modern [Experimental] mode).

## Secure Launch (No Plaintext Password Files or CLI Password Exposure)
Option A (Recommended): Launch via **SoulspireXI Launcher** (Testing Channel -> Client Engine: **Modern [Experimental]** -> Phase 1 Safe Mode), which passes credentials via `--password-stdin`.

Option B (Manual PowerShell prompt, never echoed or saved to disk):
```powershell
$pw = Read-Host -AsSecureString "SoulspireXI Password"
$plain = [Runtime.InteropServices.Marshal]::PtrToStringUni([Runtime.InteropServices.Marshal]::SecureStringToBSTR($pw))
$plain | .\VanaCore.exe --ini vanacore.minimal.ini --server play.soulspirexi.com --user YOUR_USERNAME --password-stdin
$plain = $null
```

## Phase 1 Minimal Verification Checklist (Baseline Login Only)
- [ ] TLS auth succeeds against `play.soulspirexi.com:54231` (`Logged in.`).
- [ ] `polcore.dll` boots to Character Select without PlayOnline crash.
- [ ] Character enters game world (`0x00A`), movement & camera work, chat sends/receives.
- [ ] Zone transition succeeds cleanly without hang or disconnect.
- [ ] Logout & clean exit work with zero crash dump.
- [ ] `logs\vanacore.log` shows `FFXiMain.dll` `header 6AE818B4, image C17000` and lists any missed signature patterns.

## Required Logs & Screenshots to Report Back
1. `ModernClient\logs\vanacore.log` (redact any personal Windows paths if desired; never contains passwords).
2. Screenshot of Character Select and in-world viewport (confirming clean rendering and SoulspireXI window title).
3. Any crash dump under `ModernClient\logs\` if an error occurred.

## XInput game controls

- [x] **Passed 2026-12-18 — XInput 1.4 fallback during live gameplay.** On the Windows testing VM, the tester confirmed Player 1 (8BitDo) worked in FFXI with Testing `2.2.3-testing.68` and VanaCore `v0.9.57-soulspire-native.43`. The 32-bit legacy dependency was unavailable and the original wrapper returned Windows error 126. At 07:49:26.101 VM time, the active session logged `Input: FFXI controller wrapper unavailable, using Windows XInput 1.4` and then found one controller. The running game loaded `xinput1_4.dll` without `xinput1_3.dll` or `xinputdll.dll`.

This result covers the fallback. Vibration, reconnect, focus transitions and DirectInput still need separate checks.

### Reproduction and additional checks

- On a clean Windows 10 or 11 machine without the legacy 32-bit XInput 1.3 runtime, connect a controller before launch. Enable the controller and XInput and leave detection enabled. Launch with the ordinary game files and no extra installer.
- Check the VanaCore log for the XInput 1.4 fallback. Close Gamepad Test before testing gameplay, since its capture switch can intentionally suppress input. Check character movement, camera, menu navigation, confirm/cancel and vibration on supported hardware.
- Check loss of focus with background input off and on, unplug/reconnect, then disable controller detection and verify that the game receives no input.
- Repeat with the legacy runtime already installed. The game should use its original wrapper with no fallback log. Check a DirectInput controller separately. Never remove system DLLs to simulate a missing dependency.
