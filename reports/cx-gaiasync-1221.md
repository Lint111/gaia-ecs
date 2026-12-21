# cx-gaiasync-1221 Gaia upstream sync

## Result

**LANDABLE NOW for Gaia ECS.** The rebased branch is `pin/soa31-upstream-2026-12-21` at feature commit `47cefc93` (the report commit follows). It is based on upstream `5bc03ef366785e45f794bdd36fb9757cb6243c83`.

The federation boot witness reached the consumer's explicit Gaia revision guard and therefore did not reach product boot, composition, or digest production. A pin-bump lane is required before federation integration:

- Update `/home/liory/projects/undertow/.claude/worktrees/gaiasync-1221/toolchain/providers/gaia.pin:9-10` from the old SHA/branch to the final Gaia tip `47cefc93` / `pin/soa31-upstream-2026-12-21`.
- The guard is `/home/liory/projects/undertow/.claude/worktrees/gaiasync-1221/VIXEN/dependencies/native/CMakeLists.txt:91`; do not bypass it or edit the consumer in this lane.

The current-pin reference digests remain world `10fc17f580f12ea7` and save `1a643bc47268db02`. They were not freshly re-measured because the consumer rejected the revision before boot.

## Patch classification

The old fork-only range was 32 commits (`upstream/main..origin/pin/soa31-upstream-2026-11-28`, old branch head `12429d17ff7ec43d74aa17407dd845897e5604d3`). Twenty-three changes were retained/adapted; nine were dropped because upstream already supplied the same behavior. The resulting lane has 24 commits over upstream because the current waiter design needed one additional adaptation commit.

Retained/adapted old commit -> lane commit:

```text
97564672 -> ee7a98c9   SoA member limit 15 -> 31
84ba7f10 -> 51d8b63f   per-member SoA size 255 B -> 65535 B
34cf2534 -> 81841043   thread-local allocation arenas
0ff5e6f9 -> 97d474e0   owner-scoped allocation arenas
31fcd1c3 -> c856d659   assert-only remote-free maybe_unused
0a25bfa5 -> 7e74233f   changed-filter field indices
0c331cd5 -> 994fdc85   job state store ordering
6667ee93 -> facae8b9   owner arena reclamation/remote frees
41cf6fcb -> a2432d6d   intentional MSVC arena padding
414960de -> a183d344   late arena retirement
8d410c5d -> 7629b124   oversized archetype row rejection
adc9ac95 -> 4a42d4a1   legacy/fork Component snapshots
f4be4317 -> 3f799f07   worker-context initialization
5545cf70 -> 20301fe6   cached logging serialization/flushes
120862b6 -> 8c76f93b   pinned parallel callback payloads
f5da8efb -> 4070d82d   cached line-callback logging
b6958c2f -> 46349280   pool-worker arena teardown
ed535921 -> 963362d5   strict-MSVC storage test compilation
4a10192d -> 83860187   linear erased-SoA traversal
d4d82055 -> 04be92b4   typed SoA column alignment
d369c058 -> 4d4b3ae3   heap-backed row capacity
6eb143c2 -> 92947a21   process-wide logging test restoration
12429d17 -> 94dde41c   trivial SoA reads from columns
```

The waiter publication adaptation is `e4dd6b84`, applied to the current upstream wake generation. The dropped commits were:

```text
9134ac3b -> upstream reflection aggregate-arity support (5a1343f4/c8d05ddb/f3c5d5bf)
37a07274 -> upstream main-waiter handling (a7f35131)
bb877b48 -> upstream reusable-job reset handling (aac68488)
4bd1b3cb -> upstream atomic job identity/slot recycling (e2d3b9c5)
be2c9065 -> upstream external-wait scheduling architecture (654ae3d5)
c2c81c2c -> upstream prepared query scheduling metadata (c7aac01c)
85d53203 -> merge-only commit, redundant after rebasing
19efb185 -> upstream external-thread scheduling/wait architecture (654ae3d5)
42beacc3 -> upstream dependent signaling order (df16130b)
```

## Upstream changes affecting Gaia

- `5bc03ef3`: added `World::singleton` and `World::singleton_mut` facades.
- `654ae3d5`: added parallel execution primitives, pull schedulers, and compiled execution graphs; this subsumes the old external-wait patch.
- `0941c4e1`: made erased runtime-SoA row moves, swaps, save, and load linear over field pointers with exact padding.
- `50e7a077`: implemented default save/load for runtime SoA; the rebase preserves this current behavior.
- `00a7a432`: rejects default raw `memcmp` comparison for runtime SoA.
- `70d59f30`, `44b72339`, `226119d6`, `609f9dcc`: expanded runtime-SoA storage registration, views, resizing, and iteration behavior.
- `c7aac01c`: batched query-job submission/wait and cached scheduling plans.
- `df16130b`, `a9693ea7`, `db3bd083`, `a7393701`: changed job completion publication, sequencing, polling, and callable completion semantics.
- `e2d3b9c5`, `aac68488`, `a7f35131`: stabilized job identity across recycling, manual-job resets, and dependent waits without workers.
- `781f57b9`, `f689b6d6`, `95ceae21`, `feb8c939`: fixed shared/debug arena teardown and aligned allocation edge cases.
- `4839bea3`, `0b181137`, `2fb45adb`: optimized queue stealing/backoff, removed obsolete futex paths, and improved core hashing/yield behavior.
- `04a2b21e`: bulk-serialized trivially serializable contiguous containers and C arrays.
- `5a1343f4`, `799591b5`: fixed reflection brace-elision/C-array serialization and zeroed alignment padding.
- `c6f64b01`, `a701f516`: fixed deleted-entity storage pointers and sparse-storage command replay validation.

## Verification

All build and test commands were run through `/home/liory/.local/bin/with-test-lock.sh`.

- Release build: passed after queued recovery configure with `-DCMAKE_CXX_FLAGS_RELEASE=-Wno-interference-size`.
- Debug build: passed after queued configure with `-DCMAKE_CXX_FLAGS_DEBUG=-Wno-interference-size`.
- Full Release CTest: **94/94 passed**, 169.66 s.
- Full Debug CTest: **94/94 passed**, 169.81 s.
- Targeted Release and Debug runtime-SoA tests: 2/2 cases, 31/31 assertions each.
- Release multithreading tests after removing the obsolete retained test: 59/59 cases, 65,437 assertions.
- Release JobQueue target: 1 case, 742 assertions.
- Release ECS target: 46 cases, 55,809 assertions.
- Legacy v6 serialization regression: 1 case, 18 assertions.
- `single_include/gaia.h` regenerated with `./make_single_header.sh` and committed.

Deleted-test evidence (review round 2; witnesses run on upstream main 5bc03ef3 and on this tree, 30 s timeout, queue-wrapped):

- `Multithreading - Active wait keeps a completed job slot from being reused`: stays deleted. The same test body HANGS (timeout rc=124, never reaches the helper job) on upstream main 5bc03ef3 itself and on this tree, and passes on the pre-sync fork. It belongs to the dropped fork patch `4bd1b3cb` (retain job slots while waits are active). FINDING: on upstream, an external thread waiting on a Background-flag job does not run queued normal-priority jobs (witness: 1 background worker, 0 normal workers, `tp.wait(bgHandle)` from an external thread with a normal job queued hangs; the same wait on a normal job runs the queued work and passes). No consumer depends on it: undertow, VIXEN and Yeroket-Fantasy use no `sched_background` / `set_background_workers`; undertow only does `pool.wait(pool.sched_par(...))` and `set_max_workers(workers + 1, workers)`.
- `Multithreading - A main-thread wait wakes when its queue gains work`: restored without the fork-only `s_testBeforeWaitForWork` hook (absent upstream). The prerequisite is released from a helper thread after 200 ms and a 3 s watchdog detects a missed wake. Passes on upstream main (witness) and on this tree in Release and Debug.

The GCC15 `-Wno-interference-size` configure override is still needed for Release/Debug builds; it is not added to the repository and is resolved by lane gaiawarnfix1-r4.

## Federation witness

The first queued native boot stopped in Gaia preflight because the pinned source cache was absent despite `FETCHCONTENT_SOURCE_DIR_GAIA`. Re-running the documented boot with `UT_NATIVE_GAIA_PREFLIGHT=allow-fetch` provisioned the source and reached product configure. VIXEN then reported:

```text
VIXEN: Gaia source revision mismatch: declared
12429d17ff7ec43d74aa17407dd845897e5604d3, fetched
94dde41c23f96a22034e41327ec84c3ed9435c58 at
.../provider-roots/FETCHCONTENT_SOURCE_DIR_GAIA.
Refresh the FetchContent source directory for the declared SHA.
```

This is the expected consumer pin boundary, not a Gaia test failure. The fetched source was the pre-commit worktree revision shown in the log; the pin-bump lane must use final tip `47cefc93`.

## Consolidation issues (non-facade deltas needed by this lane)

The committed inbox is `.spt-proposals/cx-gaiasync-1221.jsonl`.

- proposed: Single-header generation silently skips clang-format when clang-format is unavailable
- proposed: Release builds require a manual GCC15 interference-size warning override
- proposed: Federation boot requires a manual Gaia preflight override for an explicit source checkout

