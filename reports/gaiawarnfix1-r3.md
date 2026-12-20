# Gaia query validity funnel — gaiawarnfix1-r3

## Commits and scope

- Base: `c85d2f933c52491ae013cd366e5e2226cef7f572` on the existing `lane-gaiawarnfix1-r2` branch.
- Red: `2dad4916` — test-only entry/selector counters and independent cached/uncached fixtures; execution logic unchanged.
- Green: `dad1ed39` — entry validation, removal of selector validity checks, mirrored single header, expanded coverage and README.
- No branch creation, amend, push, or edits in another checkout. The locally recorded `origin/main` (`5fca8a09`) is already an ancestor of the specified base. Kernel/launcher/Undertow/VIXEN integration instructions do not name an additional repository for this Gaia-only revision.

Required scope: Gaia query execution in `query.h` and `query_typed.inl`, observer collection/target matching and system adapters that call those APIs, generated `single_include/gaia.h`, full Release/Debug CTest, and the prior query/observer sanitizer scope plus the new two-header regression. The published r2 witness supplies the existing full-suite baseline; this revision's red is demonstrated directly on its specified tip with fresh targeted binaries.

## LANDABLE NOW

`2dad4916` (red regression) and `dad1ed39` (green implementation) are one passing sequence. Full GCC Release and Debug CTest each pass 64/64; ASan+UBSan passes the query/observer scope and both header regressions. No STOPs or excluded required product reds remain. MinGW, Clang and performance witnesses remain assigned elsewhere, as below.

## Change

Every execution entry returns immediately if `prepare_query()` rejects the query. This function remains the single execution-validity funnel and delegates the shape decision to `validate_kind()`. The direct seed selector, direct target selector and runtime planner no longer check validity. Typed planning is likewise reached only after entry acceptance.

Private matching, counting and chunk-dispatch helpers consume already accepted query information. `arr()` validates once and reuses the count helper. Internal chunk callbacks do not revalidate per chunk. `job()` validates before scheduling; deferred query execution validates again when it begins, as a separate execution boundary. User-facing query signatures are preserved. Invalid queries produce no matches/callbacks, and grouped output is cleared on rejection.

The old sibling-SUBCASE test is replaced by an explicit six-combination loop: cached/uncached × plain/DontFragment/inherited-Is. Each invalid query is built independently from its matching 12-term control. Dedicated assertion-disabled CTest targets run this matrix in both configurations and against both header forms. Observer fixtures cover all three shapes; direct tests of observer collection and target matching prove the query entry boundary independently of observer registration rejecting the builder.

## Evidence and recovery

All builds, generation and tests use `/home/liory/.local/bin/with-test-lock.sh`, agent `gaiawarnfix1-r3`; test runs use `--no-replay`. Scratch/build output is on disk in this assigned worktree, under ignored `.tmp/build-*` paths. Persistent queue logs are under `/home/liory/.local/state/undertow/undertow-box-logs/`.

| Check | Result |
|---|---|
| Red Release, both header targets | Each: 2 cases, 1 passed/1 failed, 342 assertions, 138 failed, 0 skipped; CTest exit 8. |
| Green targeted Debug, both headers | Each: 2 cases, 576/576 assertions, 0 skipped. |
| Green targeted Release, both headers | Each: 2 cases, 576/576 assertions, 0 skipped. |
| Full Release CTest | 64/64 passed; main suite 897 cases, 2,521,569 assertions, 0 skipped. No-autoregistration filter: 2 cases / 11 assertions, 895 filtered out. Both header regressions: 2 cases / 576 assertions each, 0 skipped. |
| Full Debug CTest | 64/64 passed; main suite 893 cases, 2,521,661 assertions, 0 skipped. No-autoregistration filter: 2 cases / 11 assertions, 891 filtered out. Both header regressions: 2 cases / 576 assertions each, 0 skipped. |
| ASan+UBSan query/observer scope | 363/363 cases and 143,611/143,611 assertions passed; 534 cases excluded by the requested filter; no sanitizer diagnostics. Main binary loads libasan and libubsan. |
| ASan+UBSan two-header regression | 2/2 CTest targets passed; each has 2 cases / 576 assertions, 0 skipped, no sanitizer diagnostics. Both binaries load libasan and libubsan. |
| Final header regeneration | Generator completed; code equals the formatting-preserved mirror after comment/whitespace normalization. Both forms compile and pass the targeted regression. |

Sanitizer build log: `1797791811-build-gaiawarnfix1-r3:asan-build.log`; query/observer log: `1797794909-test-gaiawarnfix1-r3:asan-query-observer.log`. The main filter has one fewer case than r2 because its old direct-seed test moved into the expanded dedicated two-header targets.

Sanitizer regression log: `1797794475-test-gaiawarnfix1-r3:asan-validity-ctest.log`. Runtime settings: `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.

Full Release log: `1797793717-test-gaiawarnfix1-r3:full-release-ctest.log`.

Full Debug log: `1797792372-test-gaiawarnfix1-r3:full-debug-ctest.log`; the matching CTest `LastTest.log` contains the main-suite and both header-regression assertion summaries.

Exact red command: `ctest --test-dir .tmp/build-release -R gaia_test_query_validity --output-on-failure`, through queue label `gaiawarnfix1-r3:red-test-independent`. Log: `1797791396-test-gaiawarnfix1-r3:red-test-independent.log`. Its valid controls and invalid-shape assertions pass; the failures concern entry/selector counters and `match_one()` returning a match.

The initial fixture attempts are not used as baseline evidence. `red-build` failed because this no-exceptions build disallows doctest `REQUIRE`; changing the fixture to `CHECK` fixed it. `red-test` exposed a fixture construction mistake (adding a term after fetching the control changed its authored shape); the final fixture constructs both queries independently. `red-build-fixture` also caught reading chunk row count from an archetype-only iterator; the fixture now counts callbacks instead. No product warning suppression was used for these corrections.

Recovery A: live queue, working directory, compiler and documented CMake entry points verified. Recovery B: the documented single-header generator ran; absent clang-format required the same formatting-preserving mirror procedure as r2, with regenerated-code comparison and compilation of both forms. Recovery C: no required product gate was excluded as an unrelated red; the task's entry-funnel red was fixed. CodeGraph explicitly reported no index and directed normal source inspection; no index was created.

GCC 15.2.0, Ninja jobserver, C++17, repository warning flags including `-Werror`; Release uses `-O3 -DNDEBUG`, Debug uses `-g` with no optimization flag. Both full suites retain default assertion configuration. The dedicated regression disables assertion aborts in its translation unit. Sanitizer configuration uses Release, `GAIA_DISABLE_ASSERTS=ON`, `GAIA_USE_SANITIZER=Address;Undefined`, and the r2 warning exceptions `-Wno-error=sign-conversion -Wno-error=maybe-uninitialized`; only the required sanitizer targets are built.

## Entry-point audit

Locations refer to `include/gaia/ecs/query.h` (H) and `include/gaia/ecs/query_typed.inl` (T). All overloads in a row have the same boundary, including cached and uncached storage.

| Public execution entry / adapter | Validity boundary before matching or selection |
|---|---|
| `prepare_query(QueryInfo&)` | H:1108; single execution validity function. |
| `match_all(QueryInfo&)` | Direct `prepare_query`, then private `match_all_validated`. |
| `match_one(QueryInfo&, Archetype&, EntitySpan)` | Direct `prepare_query`, then private `match_one_validated`. |
| `matches_any(QueryInfo&, Archetype&, EntitySpan)` | Direct `prepare_query` before direct-target selection or archetype fallback; observer target matching uses this. |
| `count(Constraints)` | Direct `prepare_query` before the direct seed branch; private `count_validated` follows. |
| `empty(Constraints)` | Direct `prepare_query` before the direct seed branch. |
| `each(Iter callback)` | Immediate delegation to `each_runtime_inter`, which validates before matching/planning. |
| `each(Iter callback, QueryExecType)` | Delegates to the mode/constraints overload and the same runtime boundary. |
| `each(Iter callback, Constraints)` | Delegates to the mode/constraints overload and the same runtime boundary. |
| `each(Iter callback, QueryExecType, Constraints)` | Default mode validates in `each_runtime_inter`; parallel modes validate in `each_runtime_erased`. |
| `each(typed callback)` / `each(typed callback, QueryExecType)` | Default overload immediately delegates; T's mode overload validates before typed argument binding/planning. |
| `job(typed or Iter callback, QueryExecType)` | Validates before typed-access diagnostics, plan selection or scheduling. Parallel preparation consumes accepted info; deferred `each` validates at execution time. |
| `each_arch(Func, Constraints)` | Direct `prepare_query` before archetype matching/dispatch. |
| `each_entity_enabled(context, callback)` | Direct `prepare_query` before matching, world-version update or direct seed selection. |
| `collect_entities_enabled(out)` (observer snapshot path) | Direct `prepare_query` before matching, world-version update or direct seed selection. |
| `arr(out, Constraints)` | Direct `prepare_query` before payload diagnostics, counting or selection; private count helper prevents double validation. |
| `groups(out, sortGroups)` | Direct `prepare_query`; clears output and returns on rejection. |
| `each_walk(Iter/entity callback, relation, order, constraints)` | Direct `prepare_query` before matching and traversal. |
| `each_walk(typed callback, relation, order, constraints)` | Direct `prepare_query` before matching, traversal or target selector. |
| `walk(...).each(Func)` | Adapter delegates immediately to `each_walk`. |
| `each_iter(Iter&, typed callback)` | Direct `prepare_query` before using the supplied iterator. Private internal chunk adapter assumes the outer entry already accepted. |
| `each_runtime_erased(execType, context, callback, constraints)` | Direct `prepare_query`; runtime adapter for non-default iterator execution. |
| `each_typed_erased(execType, context, state, ops)` | Direct `prepare_query`; system typed adapter. |
| `each_iter_erased(execType, context, state, callbacks)` | Direct `prepare_query`; system iterator adapter. |
| `each_iter_erased(Iter&, context, state, callbacks)` | Direct `prepare_query`; private internal chunk adapter avoids repetition. |
| `diag()` | Direct `prepare_query` before matching and iterating archetypes. |
| `test_iter_plan()` / `test_typed_plan(Func)` | Test hooks validate at entry and return an empty plan before invoking selectors. |
| `valid()`, `kind_error()`, `kind_error_str()` | Shape introspection via `validate_kind`; no result execution. |
| `fetch()`, `bytecode()`, `diag_bytecode()`, cache/identity getters and builder setters | Metadata, diagnostics or authoring only; do not execute entity results. |

Other prepared-plan/chunk helpers consume accepted `QueryInfo` from these boundaries; they are not independent user execution APIs. Selector Doxygen preconditions explicitly state that `prepare_query()` must have accepted the query.

## Mutants

- Seed selector validity guard removed in the shipped green implementation, tested with both headers and all six query shapes.
- Target selector validity guard removed in the shipped green implementation; `matches_any` and typed traversal remain protected at entry.
- Runtime-plan validity guard removed in the shipped green implementation; iterator callbacks and deferred/system adapters remain protected at entry.
- All three selector guards are absent simultaneously from the tested green implementation. The tests require **zero selector calls**, so restoring a selector guard cannot conceal a missing entry return.
- Negative mutant: remove only `count()`'s entry check from a scratch copy of the final single header. Queue label `gaiawarnfix1-r3:mutant-count-test`, exit 1: 1 selected case, 570 assertions, 18 failures, 1 observer case filtered out. Every one of the six invalid combinations returned a match, missed validation, and reached a selector. The mutant was compiled with GCC, C++17 and `-O0` against a scratch single header; it is not a performance measurement. The committed header was never mutated. Log: `1797791701-test-gaiawarnfix1-r3:mutant-count-test.log`.

## Remaining witnesses and performance

MinGW and Clang witnesses remain assigned to the laptop/other job, as stated in the dispatch. Optimized compile-time and runtime A/B measurements also remain owed. This report makes correctness claims only; the full builds run under concurrent host load and are not performance evidence. No claim of faster compilation or runtime is made.

## SPT DISPOSITION

No numbered SPT task was assigned. The existing generator workflow proposal receives additional r3 evidence, not a new semantic ECS issue. Sanitizer warning exceptions were already reported by r2 and are reused explicitly here.

## CONSOLIDATION ISSUES (non-facade deltas this lane needed)

- proposed update: Single-header regeneration requires manual formatting-preserving patching
