# Retail adapters v1

The native module reads generated `src/core/soulspire/retail.inc`. Run
`python tools/retail_contract.py --write` after reviewing `retail.json`. The inventory
supplies the required hooks even if initialization skips an entire group. The mask
includes native textures and input. The optional DAT virtualization bit is excluded.

An offline profile permits local engineering tests. Distribution additionally needs
a signed manifest row for the exact runtime, retail catalog and registry. Neither
profile has a post-repair playtest result. A failed SHA-256, PE stamp, image size,
function window, data reference or call target withholds the build-sensitive hooks.
The packet and Lua bridge remains available. The window checksum detects local
code drift after loading, while SHA-256 establishes the on-disk identity.

## Validating a change

1. Keep the previous profile and an authorized local backup. Run
   `python tools/retail_audit.py PATH_TO_DLL --log PATH_TO_LOG --pid PID --registry HASH --out report.json`.
   Use one matching process session. Exit 1 means hold. No log is sufficient for an
   offline examination but cannot pass startup. Keep binaries and logs private.
2. Compare code and data references with the previous local image using the upstream
   signature tools. Prefer scanner results. Verify each site, callee, register convention,
   continuation and global reference separately. In the December build the seven sites
   and most menu helpers moved 240 bytes, both allocators moved 256, the sound helper
   and four globals stayed fixed. The inventory and item resource functions resolve
   by signature, and the bone lookup comes from its original call.
3. Add an independently reviewed profile only after checking structure layouts.
   Function triples are RVA, ignored byte mask for relocated operands, and 32-bit FNV-1a
   over the remaining bytes of the first 12. Global pairs are RVA and a referencing
   operand RVA. Supply the target for each call. Add every supported profile to its
   groups. New hooks require an ID, group, capability bit and regression coverage.
4. Run the generator check, `python tools/test_retail.py`, hygiene, MSVC Release x86,
   SettingsTest and equipment tests. Compile `src/core/test/retail_test.cpp` as x86
   C++20 and pipe the bytes returned by `retail_audit.text_section` on stdin with the
   original DLL path as argv[1]. Never commit extracted code. Repeat for all profiles.
5. In the server checkout run the private build with its pinned companion changes.
   Use the isolated Windows QA matrix before authorizing any signed channel entry.
   Validate search, examination, menus and abilities with actual observations.
