---
name: cpr-upstream-sync
description: Use when merging CrossPoint Reader or vCodex into this firmware, porting features from other Xteink firmware (CrossInk, crosspet, papyrix), assessing divergence, or deciding which implementation to keep.
---

# CPR Upstream Sync

Read `agent-docs/upstream-sync.md` and the decisions in `AGENTS.md` first.

## Workflow

1. Check the branch, remotes and working tree. Fetch upstream refs by name.
2. Merge in steps (release tag, then the newer branch). Resolve hunk by hunk;
   where one side barely changed a file, take the other side and re-apply the
   small delta. For the reader, take ours and port upstream commits one by one.
3. For each overlapping feature, compare both implementations and keep the
   better one (or reimplement cleanly). Weigh memory and flash on both
   devices, input and orientation, settings and translations, cache/data
   migration, and offline use. The X4 Pro comes first; adapt or drop for the X4.
4. Ask the owner before choosing between two user-visible behaviours they
   haven't decided on; keep a list of open choices in the PR.
5. Build both devices and run the tests:

```bash
~/.platformio/penv/bin/pio run -e x4pro
```

```bash
~/.platformio/penv/bin/pio run -e default
```

```bash
cmake -S test -B build/test -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/test && ctest --test-dir build/test -j4
```

6. Smoke-test the wiki in the simulator (`agent-docs/simulator.md`).
7. Record the merge in `agent-docs/upstream-sync.md` and `AGENTS.md`.

## Guardrails

- Never rewrite published history; merge, don't rebase shared branches.
- Remove tests only together with the code they test; update the rest.
- Note the upstream commits analysed or ported.
