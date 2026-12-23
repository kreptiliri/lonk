# SDK 20.5.22 compatibility

[Local patch](sdk20.patch) for exlaunch
`f9f4b0dd07b68f97958cb9c79228bbca22ca80d5`, applied only to the staged copy.
The Makefile normalizes the four input files to LF and requires zero fuzz.
See upstream [issue 33](https://github.com/shadowninja108/exlaunch/issues/33)
and [PR 31](https://github.com/shadowninja108/exlaunch/pull/31).

* The module entry branch selects the newer loader path. Supply the missing
  SDK pointer at text +8, v1 read-only header, 52-byte MOD0, SDK triple,
  bounded name, GNU note offsets and dedicated 512-byte loader storage.
  Bind immediately and keep the GOT and dynamic section inside page-aligned
  RELRO. Mutable data follows RELRO. The build checks the linked ELF against
  NSO addresses, sizes, hashes and build ID in [verify_module.py](../tests/verify_module.py).
* The loader still invokes the module initializer, fake heap and constructors.
  Skip the upstream eager initializer for module builds. It assumes adjacent
  RX/R/RW modules, logs names using the older header and creates a writable
  alias before application validation. Lonk scans mappings independently.
  No upstream module index, name parser, lookup table or global patcher is used.
* The canary never initializes virtual memory or installs a probe. Observation
  initializes virtual memory only after all checks and uses scoped exlaunch
  page aliases to prepare a return sequence and publish one direct branch.
  The assembly probe owns its entire stack frame, saves NZCV, FPCR, FPSR,
  GPRs and vectors, and passes no register context to C++. This avoids the
  pinned InlineFloatCtx layout mismatch. Out-of-range branches refuse installation.
* The optional comparison site displaces a BL. The return sequence loads
  the original PC+4 into LR and branches to the original target. Host tests
  check the resulting target and link address. A live boot and cadence check
  on each loader are still required. The page-alias utility can abort if
  the loader denies process mapping.
