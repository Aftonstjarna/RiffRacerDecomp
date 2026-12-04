# RiffRacerDecomp agent guide

- Faithful `Game.exe` reconstruction belongs on branch `decomp`; reserve `redux`
  for intentional changes and ReRiff for mods, integration and the native port.
- Keep the three evidence tiers separate: compiler-built matching source,
  assembly reference evidence and behavior-validated source. Never claim
  byte-matching without compiling and comparing the full executable against the
  unmodified original (recorded in ReRiff `packaging/vanilla-reference.json`).
- Preserve exact original IL, tokens, native disassembly, data and provenance;
  record unresolved gaps explicitly. Do not invent substitute gameplay or
  physics, and keep driving disabled until original force/contact integration
  is recovered.
- Use C/C++ or Rust for substantive new implementation (Python only for small
  tools); prefer the repository development container for builds.
- Publish reverse-engineering research notes through the ReRiff wiki
  (`scripts/publish-research.sh`); keep this checkout clean with no untracked
  research files.
- Preserve uncommitted work; run `python3 scripts/check_repo_rules.py` plus the
  affected verification checks before finishing and report only what actually ran.
