# Validation limits for source-1669

This batch is `high_level_unmatched` with **zero compiler-built matching-byte
credit**. The commit summary must not be read as a complete original-versus-
candidate behavioral comparison.

- The trusted harness in `test.cpp` runs candidate dependency checks and, when
  its fixed `.oracle_data` mapping at `0x9FE000` is unavailable, records a
  `LIMIT:` message instead of executing the original null path
  (`test.cpp`, around line 427) and still returns success.
- `validation.json` records `behavior_test_process_passed: true` together with
  `source_rebuild_verified: false`, `compiler_built_matching_bytes: 0` and
  `whole_executable_compared: false`.
- Supplementary independent tests were performed outside the trusted runner but
  their harness and receipts are not preserved in this repository and cannot be
  reproduced from it.

Therefore this batch is useful reviewed recovery evidence, not proof of
behavioral equivalence with the original. Re-run with the required original
mapping and retain the receipts before making a stronger claim.
