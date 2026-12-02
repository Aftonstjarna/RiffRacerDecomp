# Original-game recovery
- Faithful Game.exe recovery belongs on branch `decomp`, including useful
  non-byte-matching source backed by original evidence and behavioral checks.
  Reserve `redux` for intentional behavior changes.

- Use suitable tools from the explicitly supplied project/tool directories to
  accelerate recovery. Use Ghidra for native analysis and ILSpy for managed IL;
  validate recovered behavior against original code, data and execution evidence.
  Claims of exact matching additionally require an actual byte comparison.
- Report byte progress when committing or when requested, with whole-file and
  `.text` fractions and percentages for each tier. Separate compiler-built
  matching source, assembly reference evidence and behavior-validated source.
  Do not call assembly totals overall recovery/port completion or invent a
  behavioral-completion percentage without a defined, audited denominator.

- Continue recovery unattended within the authorized scope. Do not stop for
  routine confirmations or small progress checkpoints; ask the user only for
  an unresolved error, missing input, or a decision that genuinely needs them.

- Use a Distrobox development container for commands and builds, working
  from the repository root. Examples use `distrobox enter development -- ...`;
  substitute your container name. Install needed build packages inside the
  container rather than on the host. Container verification outputs currently
  use `build/decomp-container`.

- Prioritize understandable, maintainable recovery that helps faithful native
  porting and modding. A 100% byte-identical EXE is an optional research target,
  not a prerequisite; lack of the original compiler must not block useful
  source recovery and behavioral validation with other toolchains.
- Continue recovering Game.exe behavior. Leave the user's working DLL changes
  for track generation/sync-server support alone; they are intentional patches.
- Keep original reconstruction and the native Linux C++ port distinct. Numerical
  parity on sampled inputs does not establish a matching decompilation.
- Do not claim a matching rebuild without compiling recovered source and comparing
  the entire resulting executable against the supported original, including
  headers, metadata, native code, resources, padding and trailing data. Do not mask
  differences or count copied original bytes as reconstructed source.
- Preserve exact original IL, tokens, native disassembly, data and provenance.
  Record unresolved reconstruction/build/toolchain gaps explicitly.
- For nonmatching source, record original addresses/tokens, ABI/data layouts,
  tested inputs/outputs and side effects, known differences and untested paths.
  Keep transcribed assembly's origin distinct from semantic review; byte
  equality, renamed labels or comments alone do not certify source recovery.
- Use original code and assets, not invented substitute gameplay or physics.
  Substantive new implementation must be C++/C or Rust; Python only for simple tools.
- Continue to keep driving disabled until the original force/contact integration
  is recovered. Preserve existing uncommitted work.

# Research and evidence
- State the function, format or behavior and its primary evidence before
  searching. Primary evidence is the preserved depot bytes, original
  IL/disassembly, a Ghidra/ILSpy export, an execution log or a reproducible
  comparison; a web snippet or another agent's summary is a lead, not proof.
- Use at most two parallel research lanes for one broad question; the recovery
  coordinator's normal worker pool is separate. Give each lane a distinct
  function/format, source scope and tool budget. Stop at the budget
  with partial findings and unresolved dependencies instead of looping.
- Quote exact RVA/token/bytes, command, file and hash. If lanes conflict or
  evidence is missing, record an explicit Unresolved section in the research
  note.
- Run one targeted follow-up only for important gaps. Use a fresh verification
  lane for a high-stakes matching or behavior claim; an agreeing lane is not a
  byte comparison.
- Keep the three evidence tiers separate: compiler-built matching source,
  assembly reference evidence and behavior-validated source. A byte claim still
  requires the actual full comparison; source review or renamed labels do not
  substitute.
- Publish reverse-engineering notes through the ReRiff checkout with
  `scripts/publish-research.sh`; keep this checkout clean and do not add
  untracked research files.

# Cross-project boundaries and research intake
- ReRiff is the modding, integration and native-port project. Keep intentional
  behavior changes there; they do not belong in this recovery history. Use
  ReRiff findings as leads, but record a recovery claim here only with original
  evidence and the comparisons required above.
- Keep new reverse-engineering notes in the ReRiff wiki Research section and
  publish them from the ReRiff checkout with
  `bash scripts/publish-research.sh NOTE.md`. The decomp coordinator receives
  the wiki snapshot for triage. Do not add research notes or other untracked
  files directly to this checkout; the recovery cycle requires a clean tree.
  Submission records provenance but grants no byte or source credit.
- Preserve original hashes, exact bytes, metadata tokens and provenance across
  both projects. Keep intentional ReRiff patches separate from byte-for-byte
  reconstruction and never claim matching without the required comparison.

# Original-file reference
- The unmodified Windows reference is
  `/var/home/afton/Applications/SteamDepotDownloader/depots/351991/1687655/`
  (Steam app 351990, depot 351991, build 1687655, manifest
  8951408038967536554). ReRiff `packaging/vanilla-reference.json` records its
  file hashes and sizes. The supported `Game.exe` is 8,635,392 bytes with
  SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`;
  the recovery coordinator's preserved copy is
  `/var/home/afton/.dev/RiffRacerOriginals/351991/1687655/Game.exe`. It moved
  from `/var/home/afton/.dev/RiffRacerOriginals` on 2026-12-01; the old path is gone.
  Repoint absolute references rather than recreating the old location.
- Compare working copies and backups against that baseline before treating any
  file as original. Do not substitute unverified downloads for missing files.
