# Retail adapters v1

The native module reads generated `src/core/soulspire/retail.inc`. Run
`python tools/retail_contract.py --write` after reviewing `retail.json`. The inventory
supplies the required hooks even if initialization skips an entire group. The mask
includes native textures and input. The optional DAT virtualization bit is excluded.

An offline profile permits local engineering tests. Distribution additionally needs
a signed manifest row for the exact runtime, retail catalog and registry. Neither
profile has a post-repair playtest result. A failed SHA-256, PE stamp, image size,
signature, data reference or call target withholds the build-sensitive hooks.
The packet and Lua bridge remains available. VanaCore supplies the module metadata
through `sigs::build`. The range overload of `scan::find` checks for a unique match
in executable code. `scan::operand` recovers each relocated pointer from two
independent references and checks each relative call against its resolved callee.
Main Commands still needs the custom integration. VanaCore 0.9.57 exposes
`gameui.add` for Config, which places an entry in a different menu.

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
   The audit also tries discovery on unknown images and always holds them.
   For unchanged layouts, reuse layout 1 with new fingerprint metadata. No address
   list needs updating. Each call names a previously declared callee. Each global
   specifies the operand index and a second witness with its operand at byte 8.
   A changed calling convention needs a new adapter. Add every supported profile to its
   groups. New hooks require an ID, group, capability bit and regression coverage.
4. Run the generator check, `python tools/test_retail.py`, hygiene, MSVC Release x86,
   SettingsTest and equipment tests. Compile `src/core/test/retail_test.cpp` and `src/core/scan.cpp` as x86
   C++20 and pipe the bytes returned by `retail_audit.text_section` on stdin with the
   original DLL path as argv[1]. Never commit extracted code. Repeat for all profiles.
5. In the server checkout run the private build with its pinned companion changes.
   Use the isolated Windows QA matrix before authorizing any signed channel entry.
   Validate search, examination, menus and abilities with actual observations.
