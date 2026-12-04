# fps: 1.3 against 1.8 (Ocarina of Time, znver3 PGO)

A player reported more fps on 1.3 than on 1.8. It is real, it is not the PGO/znver3
difference, and most of it is older than 1.8.

## How it was measured

Four znver3 PGO release builds, same `user` (config, keys, `nand`), same settings, and the
same save and spot in Ocarina of Time, standing still. `EDEN_NX2_GPU_PROFILE=1`; the
comparison uses the GPU back thread's CPU per frame (`host_cpu_busy_ms_per_s` over
`present N/s`), which does not move with the scene's frame rate or heat.

| build | presents/s | CPU per frame | vs previous |
|---|---|---|---|
| 1.3 | 79 | 12.26 ms | — |
| 1.5 | 76 | 12.68 ms | +0.42 |
| 1.6 | 76 | 12.50 ms | −0.18 (noise) |
| 1.7 | 73 | 13.31 ms | **+0.81** |
| 1.8 | 72 | 13.50 ms | +0.19 (noise) |

**+1.24 ms per frame from 1.3 to 1.8, about −9% of fps.** 65% of it is 1.6 → 1.7.

Draws per frame are the same in every build (2 014–2 090) and methods per frame are the
same (90 780–91 808), so this is not more work.

### The number to compare: the game's own frame rate, not the display's

The profile line's `present N/s` is the *display* rate. When the game is late the display loop
keeps presenting, repeating the last image, so it runs at roughly twice the game's rate:
Ocarina at 37 game fps showed 74/s. CPU per presented frame is therefore a proxy. It compares
builds consistently, because every build was measured the same way, but it hides how many of
those presents are repeats, and it moves if a build changes how often the display repeats.

`EDEN_NX2_GUEST_THREAD_STATS=1` prints `Guest threads over 10.0 s, N presents` every ten
seconds, and N/10 is the game's own frame rate, with each guest thread's ms per frame beside
it. In Ocarina of Time, 1.8 ran 34.5 game fps at 28.30 ms of GPU thread CPU per game frame
and 1.9 ran 37.1 at 26.11: **7.5% more fps from the retrained profile**, against the 4.6% the
proxy suggested. Use it for any comparison that has to survive scrutiny, and keep the GPU
thread's CPU per game frame as the cost measure.

Measured that way in one session, same save and spot, on the published packages:

| build | game fps | GPU thread CPU per game frame |
|---|---|---|
| 1.3 | 36.3 | 26.63 ms |
| 1.8 | 34.5 | 28.30 ms |
| 1.9 | 37.1 | 26.11 ms |

The player's report held: 1.3 was 5% ahead of 1.8. With the retrained profile, 1.9 is 7.5%
ahead of 1.8 and 2.2% ahead of 1.3. Per-zone numbers move between these runs with the scene,
so compare the totals, not the zones.

`EDEN_NX2_GPU_PROFILE` itself costs about 12% of the frame rate here: the same scene ran 37.1
game fps with the zone timers on and 42.1 with them off, because the counters and the
per-method bookkeeping are per draw. Numbers taken with the profile are comparable to each
other, and to nothing else.

### Where a frame goes, and what is left

`EDEN_NX2_DRAW_REUSE_PROBE=1` over 414 frames, same scene: 4 012 draws per frame, 1 795 of
them with the state key last seen on the previous frame (44.7%, 4.12 µs to prepare, 1.34 on
the delta path), 1 278 repeating a key already seen inside the frame (31.8%), and 939 new
(23.4%, 6.95 µs). Preparing draws is about 13 ms of a 24 ms frame: 5.7 ms of it is the 939
new draws, which is real work, and the full-path hits over the probe's 1.1 µs gate are
1.119 ms. Making those hits take the delta path is therefore worth ~4-5%, not more; the way
to more fps is parallel work (the render follower) or fewer draws, not caching.

Inside `bind stage buffers` (13.7% of the frame) the profile now splits the work: `bind
uniforms` 76%, `bind storage` 18%, and the loop itself 7%. Texture buffers are not used in
this scene. The uniform binds repeat their previous (address, size, buffer) 67.6% of the time,
which looked like free work until the buffer cache's own counters were read: 91% of the binds
already reuse their stream allocation without copying, so what is left is the byte compare
that decides the reuse and the bind itself. Both are needed, so there is nothing left to cache
here: the per-draw configuration cost stays with the scene's 4 000 draws.

### Why the render follower cannot help a fast-draw title

`RasterizerVulkan::TryUnlendDraw` lends, that is runs on the back, every draw while fast draws
are on:

```cpp
if (VideoCommon::Nx2FastDraw::Enabled() || fast_draw_on) {
    return lend(Reason::FastDraw);
}
```

Fast draws are on by default and are what makes Ocarina fast today, so with the follower
enabled every draw is lent, GPURender records none of them, and the follower only adds the
handshakes. It can only help once the fast-draw delta itself is recorded on GPURender: the
pipeline, the kept bindings and the delta state it inherits (`TakeReusableDraw`,
`TakeDeltaStateFrom`, `KeptGraphicsBindingsHash`) all live on the back today. That is a port of
the fast-draw path, not a switch, and it is where the remaining headroom is.

That was tried twice. The first attempt, `EDEN_NX2_RENDER_UNLEND_FASTDRAW=1`, opens the gate and
the follower records the draws with its own fast-draw delta. It works and it is correct: 11.0M
draws unlent against 276k lent, 637 joins in 28.0M packets (0.0%, so the back never waits for
GPURender), every must-be-0 counter 0. It is also slower, and the clean pair is unambiguous — same
build, same user directory, standing still: **32.7 game fps with the follower off against 28.1 with
it on**, 14% worse.

The reason is in the same counters. The unlent path configures **fully** on GPURender for every
draw (textures, render targets, dynamic state, descriptors), while the classic path takes a delta
and skips almost all of it: 276 113 draws kept the pipeline against 7 958 875 that looked it up. So
the follower moves work and ends up doing more of it. Porting that delta to GPURender is what it
needs, and that is the real work, not a switch.

The second attempt moved the buffer half itself to GPURender so the back would only post registers.
It is unsound, not merely slow: `ConfigureBack` reads *and consumes* the back's channel state —
`dirty = std::exchange(channel_state->dirty_uniform_buffers[stage], 0)` — and holds `buffer_id` slot
indices the back can delete in between. Running it on GPURender steals the dirty flags (a flickering
image) and leaves dangling slot ids (an access violation, `0xc0000005`, on the GPURender thread,
twice at the same offset). Both symptoms, one cause, and it was reverted.

An earlier run of the same build had read 42.1 game fps with the follower off, and that number was
used to call the follower 29% slower. It does not reproduce: another session, another moment. Every
comparison in this document that was not taken in one session is worth nothing, and this one is the
proof.

### What the follower costs when it is on, per thread

With `EDEN_NX2_GPU_PROFILE=1` all three threads report: the front (`GPU thread`), the back (`GPU back
thread`) and GPURender (`GPU render thread`). Ocarina of Time, the follower on:

| thread | CPU | what it is doing |
|---|---|---|
| front | 588 ms/s (58%) | waiting for the back: `split drain` 262 + `writer wait` 312 |
| **back** | **967 ms/s (97%)** | **the wall** |
| GPURender | 952 ms/s (95%) | of which **690 is waiting for the back**; its own work is 26% |

So the work is not badly split: the back is simply still the one that matters. Two things took work
off it without changing behaviour, both measured on the same build and spot:

- **the critical section**: everything between the buffer cache lock and the unlock that only reads
  the engine's registers now runs after the lock is released. The lock covers the draw's buffer half
  only. 28.1 game fps before, **32.8 after**, against 32.7 with the follower off: the 14% the
  follower used to lose.
- **the handle reads** (`ReadHandles`): the handle values come from the constant buffers, whose
  bindings the view already holds, so GPURender reads them and the back does not touch guest memory
  there.

What is left on the back is not movable: `bind uniforms` is dominated by comparing the constant
buffers' **bytes** (it needs the data), `update buffers` moves data, and `method` is the game's own
command stream.

With the handle reads moved, the back's `read handles` went from 61.8 to 13.6 ms/s and GPURender's
`configure` from 63.7 to 119.0, taking the work as intended. With the profile on, the same run read
**31.6 game fps against 28.5 before the move**, and since the profile costs about 12%, the follower
is now above the classic path rather than level with it: about 35 against 32.7, an 8% gain. The back
is still the wall at 97%, with `method` (the game's command stream) as its largest zone.

Past that, only the delta's work would help, and that is a port of the fast-draw path.

#### The profile used to force the slow path, and those numbers say so

`EDEN_NX2_GPU_PROFILE=1` turns off more than counters. `fast_maxwell3d` was
`!record_write_history && !trace_first_method_writes && !Nx2Profile::Enabled()`, and it is not a
detail of the method path: the front's state blocks (`FrontState::state_blocks`), the back's
constant-buffer batching and `WriteStateRegisters`' bulk store all hang off it. With the profile
on, the front sent one ring entry per register write and the back ran `CallMethodSlow` for each,
where the shipped build sends up to 128 writes in one entry and the back stores them at once.

So the `method` zone above is a measurement of a build that never ships, and so is the write
histogram next to it. The same is true of the other paths the profile keeps off for the sake of
counting them: the classic renderer's delta descriptors and texture memo
(`vk_graphics_pipeline.cpp`), its fast draw (`vk_rasterizer.cpp`) and two constant buffer paths in
the buffer cache.

The fix is to keep the fast path and count inside it: `maxwell_3d.cpp` no longer reads the profile
in that flag, `ProfileMethodWrite` counts the fast paths the way `CallMethodSlow` counted itself
(in `CallMethod`'s two fast returns, in `CallConstBufferWords` and in `StoreStateRegisters`), and
the back's `Execute` zones the fast branch and the state blocks so the zone still exists. Any
per-thread number taken before this change is the slow path's and must not be used to size a fix.

### Where the shipped build actually spends its time

Measured with the fast paths in, Ocarina of Time, the follower on, the profile's own cost included:

| thread | CPU | own work | what it is |
|---|---|---|---|
| front | 638 ms/s | ~215 ms/s | 1.38M macros/s interpreted, their writes sent |
| **back** | **941 ms/s** | **~780 ms/s** | **the wall** |
| GPURender | 933 ms/s | ~342 ms/s | 591 ms/s of it waiting for the back |

The back, by zone: `method` 430, `bind uniforms` 107, `other` 103, `update buffers` 71,
`pipeline lookup` 26, `macro` 23, `bind storage` 20, `compute buffers` 19, `read handles` 16,
and 157 waiting for the front.

`method` is the game's command stream and it is 46% of the wall. The counts behind it, per second:

| | per second |
|---|---|
| 3D register writes the front sees | **10.3M**, of which **5.47M keep the register's value** |
| those the front drops (same value) | 5.47M — every one of them |
| state blocks it sends with the rest | 1.04M, **2.32 writes each** |
| constant buffer runs the back folds | 0.44M (the 2.4M constant buffer words) |
| macro writes that go in their own entry | 1.24M |
| executable methods from the command stream | ~1.27M |
| everything the back applies | 4.0M entries, **~108 ns each** |

So the front already skips every write it can and gathers the rest, and the back still applies 4M
entries a second. Two thirds of those carry an *executable* method each - `ProcessCBBind`, a draw
begin or end, a query reset, a semaphore release - so they cannot be gathered or dropped: they run
an ordered handler. The state blocks only average 2.32 writes because the writes are interleaved
with those methods, and `Reserve` has to flush the block before anything else can be ordered after
it.

That is why the back cannot be relieved by moving work: what is left in it is the ordered
application of the game's command stream, and the front already does the half that can be done
ahead of it.

### The handle reads belong on the back, and moving them was unsound

`ReadHandles` was moved to GPURender because it only reads guest memory and the draw's view
already carries the constant buffer bindings. It looked like a pure win: the back's `read handles`
went from 61.8 to 13.6 ms/s and GPURender absorbed it, and the game's frame rate rose about 8%.

It also made the image wrong - flicker, misplaced textures, textures without their
transparency - and the reason is a race on the constant buffer memory the handle words live in:
the game rewrites the same constant buffer block on every draw (2.4M words a second), the back
writes it as it runs draw N's methods and then posts draw N's packet, and the ring lets the back
run ahead. By the time GPURender plays packet N and reads the handles, that memory can already
hold draw N+1's. Reading them on the back reads them at the draw's point in the stream, which is
the only point where they are the right ones; that is what the delta path's `handle_spans` and
`ReachesWords` are for.

So the move is reverted whatever it costs (about 46 ms/s of the back). Seeding the render view's
bindings does not help: the staleness is not in the view, which is seeded with every stage's
bindings, but in the guest memory the handles are read from.

### This fork is upstream's work, ported by hand, and upstream moved on

TuttiFrutti's root commit is `TuttiFrutti base: Lichii build-316 + memfix`, a squashed import:
its history shares no ancestor with upstream, so nothing can be merged, only ported. It already
carries many upstream changes ported by hand - the code cites skolvolt, Damfortx, FilDev,
Fritchii, #1161, #1703 and others - including the split itself and the state blocks
(`#1585`, "send the split front's 3D state writes to the back as register blocks"), which a
round of this work re-derived before anyone looked.

Upstream's `nx2` is 546 commits past build-316 (its `build-457` tag and beyond), keeps the GPU
render follower as an opt-in that is **off by default** (`#2425`), and its recent commits land
in exactly the places this document had identified as what was left:

| upstream | what it does | portable here |
|---|---|---|
| `4aa0ca5d9a` #2886 | stream changing uniforms without the extra CPU copy | **yes, ported** (caa3554daa) |
| `4be1cfa52d` #2883 | specialize the dirty dispatch for batched constant uploads | **yes, ported** (8ff2da3fe6) |
| `f266682b3b` #2664 | keep fast draw from losing a write that ends across a resolve | no: it fixes `EndMemoryChange`, which this tree does not have |
| `d86174a243` #2612 | keep fast draws across report semaphore methods | |
| `e981517dfc` #2797 | one barrier pair per batch of command list page copies | |
| `c509b5841f` #2576 | check the stream buffer's first region before wrapping onto it | |
| `9829a1aac5` #2667 | give the GPU back thread a physical core of its own (Linux, four cores) | |

So the way to find work is not to guess: `git diff --name-only build-316 zortos/nx2` against
`git diff --name-only build-316 HEAD` names the files upstream changed and this fork did not,
and a cherry-pick from `zortos/nx2` (unrelated history, same content) tells in one command
whether the change applies. What is left is thin: most upstream fixes sit inside mechanisms
this tree does not have at all, which is the argument for converging with upstream rather than
continuing to patch this fork's own follower.

### The follower costs a core for no frames, measured on one build

Same build, same session, same scene, alternating with the follower off (the settings switch
`render_thread`, which is off by default in this tree as it is upstream):

| | follower on | follower off |
|---|---|---|
| game frames, stable windows | 28.2 | 28.2 |
| GPURender CPU | 946 ms/s | no such thread |
| the back's `method` | 427.8 ms/s | 208.7 ms/s |

So the render follower buys nothing here and costs a whole core; on top of that its view
bookkeeping makes the back's method zone 23% heavier (the 219 ms/s between 427.8 and 208.7,
`NoteWrite` per register write). Everything this document records about making the follower
cheaper - the lock, the handle reads, the uniform keeps - is tuning a path that does not pay.
Upstream reached the same place from the other side: the follower is opt-in there (#2350,
#2425) after eight commits of work on it, and its build measured 34.5 game frames a second in
the same scene where this one measured 29.5.

### What the comparison against upstream can and cannot say

`build-457`'s build measured 34.5 game frames a second against this tree's 29.5 in the same
scene, in one session. It cannot be attributed zone by zone: that run processed 12% more draws
and 13% more register writes per frame, so the two runs were not in the same state, and per
draw the two backs are within 4% of each other (7.40 against 7.12 microseconds). Two claims
made while comparing them and then withdrawn, for whoever repeats this:

- the method zone is not cheaper there: with the follower off, this tree's is 208.7 ms/s
  against 238.5, and per write they are about 39 and 44 ns. Their per entry figure is lower
  only because they route one ring entry per write where this tree gathers state blocks.
- the per-draw cost is not 32% higher: that came from summing zone subsets that are not
  comparable between the builds (their `bind stage buffers` holds what is `bind uniforms` plus
  `bind storage` here, and this tree's `update buffers` has sub-zones theirs folds in).

### The fork that ships a working render thread, measured with the profile matched

Fritchii is the fork this tree ports from, and the one whose GPU render thread is on by
default. Its v6.5 was compared against this tree on one machine (Ryzen 9 5900X, RTX 5060,
16 GiB), same session, alternating, same spot, both builds Release with a PGO profile:

| | game frames | back work a frame | the frame itself |
|---|---|---|---|
| this tree, profile matched (two runs) | 39.9, 39.6 | 23.47, 23.30 ms | 25.08, 25.24 ms |
| Fritchii v6.5 (two runs) | 41.4, 39.9 | 22.15, 23.36 ms | 24.16, 25.04 ms |

They are the same build. The 24% Fritchii showed earlier was this tree running with **no
profile at all**: its advantage is the profile, not its render thread, and Fritchii's own
thread does not shorten the frame either - its back does the same 22-23 ms a frame that this
tree's back does while doing everything itself.

So there is nothing to port here. Everything read into that subsystem - `one_follower.cpp`'s
2925 lines, the 691-line view, the posted lends - is machinery for a split that does not pay on
this title or this machine, which is what this tree's own follower measurements said from the
other side: 28.2 game frames a second with it and 28.2 without, and a core spent.

What the round did leave, besides that answer:

- **the profile retrain** (`8666bbcdda`): the back's work went from about 34 ms a frame
  (yesterday's build, no profile and no `-march`) to **23.4 ms**, the biggest single change of
  the two days, and it says the shipped profile was worth more than the 7.5% this document
  recorded for the last retrain. Part of it is the newer profile and part the `-march=v3` the
  release passes and these local builds did not.
- two ports of upstream's own fixes (`#2886` the uniform copy, `#2883` the constant buffer
  dispatch), together about 18 ms/s of the back.
- the handle reads back on the back, which fixes flicker and misplaced textures at about
  46 ms/s; and a correctness fix in the fast draw's relookup.

## It is cost per call, not more calls

1.6 against 1.7, calls per draw and cost per call:

| zone | calls/draw | ns per call, 1.6 → 1.7 |
|---|---|---|
| bind stage buffers | 2.05 → 2.05 | 358.6 → 405.5 (+13%) |
| update buffers | 1.00 → 1.00 | 362.3 → 399.1 (+10%) |
| read handles | 1.00 → 1.00 | 321.1 → 352.1 (+10%) |
| configure draw | 1.00 → 1.00 | 47.7 → 65.5 (+37%) |
| render targets | 1.00 → 1.00 | 97.4 → 121.1 (+24%) |
| draw | 1.00 → 1.00 | 744.3 → 734.2 (−1%) |

All five live in `GraphicsPipeline::Configure*` in `vk_graphics_pipeline.cpp`, which grew
+304 lines in that window with the render follower (`#2319`, `#2425`) and the two
`BufferArena::SideScope` lines of `#2539`.

## What was tested and ruled out

Every one of these was measured with a **same-build A/B** (same binary family, one thing
changed), so a null result is trustworthy; comparing different sessions is not, it carries
about 1.4% of noise.

| candidate | how | result |
|---|---|---|
| `ProcessMethodCall` table (`0870a89b00`) | ran with and without it | 45.06 → 44.81 ns per method, noise. The table is 3.5 KiB (`NUM_REGS = 0xE00`), not the 64 KiB its `static` suggested, and its guard check is not measurable. |
| Packing the fast draw class and parameter of a method into one byte (`200ae279b0`) | alternating, same spot, four runs with marker-stamped launchers and a watcher keeping each | `method` 74.4 ns a write against 75.75, 4.01 us a draw against 4.20 - no direction, and the window spread (71.9 to 77.0) is wider than the difference. |
| Interleaving the two dirty flag classes so both of a method's entries share a cache line (`56e025b0a4`) | the same, six runs | `all` 4.265 us a draw with the two tables 3.5 KiB apart against 4.255 and 4.285 with them interleaved, and `method`'s two runs bracket the one without it (76.97 and 80.27 against 77.30). With 125 000 draws a second the draw preparation resolves about 2.5 ms/s of the back, so the change is below 0.3% of a frame. |

The last two were worth doing for the answer they gave. A register write touches 24.5 KiB of
pseudo-random indices (14 KiB of registers, 7 KiB of flag classes, 3.5 KiB of classes) against a
32 KiB L1, which read as the write path falling to L2 or L3: `method`'s 210 ms/s over its 2.8M
entries a second is 77 ns an entry and about 155 cycles a register write once the sink flush each
entry does is counted, where ten L1 hits are 40. **It is not memory.** Both reductions in that
footprint measured nothing, so those accesses were hits and free: the cost of the write path is
instructions and branches, which is the compiler's job, and PGO is the lever that has already
shown it (34 to 23.4 ms a frame on the same source).
| Handle and constant-buffer tables | `EDEN_NX2_HANDLE_TABLES=0 EDEN_NX2_CBUF_TABLES=0` | CPU per frame 16.60 → 16.50; `bind stage buffers` 1.94 → 1.93. |
| `#2262` declared sizes of native NVN descriptors | `EDEN_NX2_NVN_DECLARED_SIZES=0` | 16.50 → 16.42; `bind` 1.93 → 1.91. |
| `#2539` `BufferArena::SideScope` in the configure path | read the code | two relaxed atomic loads per call. |
| The follower's `make_shared<const std::vector<DescriptorUpdateEntry>>` | read the code | only under `can_defer`, that is, with the follower on. |
| `PreparedBinding` copied per call | read the code | passed by const reference, and its `rescaling` array is 6 words. |

## The cause: the checked-in PGO profile, not the code

It is a code-*generation* change, as the paragraph above guessed, but the code is not at
fault. The release builds compile with `-fprofile-use=lichii-windows.profdata`, a profile
trained **on 1.3 on 19 November** and used unchanged by 1.5, 1.6, 1.7 and 1.8. `docs/CI.md`
says what that costs:

> "A profile older than the source only produces warnings. Functions whose code changed
> since training lose their profile data and are compiled as in the ThinLTO build."

Three measurements fix the conclusion:

- **Without PGO the code is not slower.** The same tree, the same flags, one build each
  side: 1.6's source 17.20 ms per frame against HEAD's 16.67 (HEAD wins, inside the ±0.26
  of two runs of one binary). The regression needs PGO to appear.
- **The profile no longer covers the hot path.** Recompiling today's `vk_graphics_pipeline.cpp`
  and `maxwell_3d.cpp` with that profile reports 206 `count discarded` warnings — the
  profile has counts for the function but its control flow changed — including
  `StoreStateRegisters`, `CallMethod`, `CallMultiMethod`, `ConsumeSink` and the
  `GraphicsPipeline` constructor. The functions the follower refactor renamed or added
  (`ConfigureImpl`'s new signature, `RecordBinding`, `ConfigureBack`, `TryUnlendDraw`) have
  no entry at all.
- **Retraining gives the fps back.** Retrained with the recipe in `docs/CI.md` (an
  instrumented build, a five-minute Ocarina run, `llvm-profdata merge`), then rebuilt with
  the same flags and the same source, against the published 1.8, alternating runs:
  1.8 14.25 and 14.58 ms per frame, retrained 13.66 and 13.84. **−0.67 ms per frame, +4.6%
  of fps**, and not from doing less work: the retrained runs did slightly *more* methods per
  frame (92 100 against 91 200). The gain sits in the zones the profile had lost — `method`
  −0.42 ms (the register write path), `bind stage buffers` −0.16, `update buffers` −0.16,
  `read handles` −0.08 — and the build lands where the 1.6 release does today (13.55-13.81
  on the same machine).

So the fix for this regression is to replace `lichii-windows.profdata` with a retrained one,
not to revert code. The replacement committed here comes from five minutes of Ocarina of
Time plus a couple of minutes of Mario Kart World and Kirby Air Riders, since a profile
trained on one game marks the rest of the driver as cold. The Linux profile,
`eglantine.profdata`, was retrained the same way on 2 December from CLI replays of recorded
GPU traces: compiling the hot files against it reports none of the 260 discarded counts the
old one gave. Retrain after any refactor of per-draw or per-method code.

## The instrument is not free, and it is not spread evenly

`EDEN_NX2_GPU_PROFILE=1` costs about 3.8 ms of a frame on this machine, and it costs it where
the events are. The same build, the same spot, alternating: **25.08 and 25.24 ms a frame with
it, 21.38 without** (46.8 game frames a second). `ProfileMethodWrite` runs for every 3D
register write and touches a thread-local counter array twice for it, so the zones with the
most events - `method`, `bind uniforms`, `bind stage buffers`, `push descriptors` - carry most
of that, and the back's `method` zone reads 59 ns a call where the shipped path, with
`g_enabled` false, pays one predictable branch instead. Read the profile's zones as a share of
the back, not as the cost of what ships. A zone's name is worth checking against its scope, too:
two of the three `read handles` scopes measured something else. On the split's back the name
wrapped the storage buffer bind loop, and the real `ReadHandles` call - which evaluates each
texture's handle program and resolves its sampler - was in no zone at all, so its cost landed in
whatever zone `ConfigureBack` ran in. `read handles` is that call now, and the bind loops have
their own zone (`storage binds`).

The counters are honest even where the times are not, and they say the state path is already
where it needs to be. On the back: **6.82M 3D register writes a second**, 2.32M of them keeping
the value the register held, and `method` 3.41M calls in 202 ms/s. On the front: **13.9M
writes**, of which **7.37M (53%) are dropped as same value** before they are sent, the rest
travelling in blocks of 1.25M a second. Against Fritchii v6.5, same machine, the profile in
both, the same counter:

| | per call |
|---|---|
| this tree's `method` | 3.41M a second, **59 ns** |
| Fritchii's `method` | 4.42M a second, **103 ns** |
| this tree's `bind uniforms` | 327K a second, **377 ns** |
| Fritchii's `memory fill` | 178K a second, **2087 ns** |

So this tree is 1.7x the cheaper per method call and 5.5x per uniform fill. Fritchii's back is
those two things and nothing else (975 ms/s); this tree's back does both **and** the draws, for
965 ms/s. The frame is the back in both builds, so what is left is in the draw path - which
Fritchii does not have on the back at all, because its follower records it on a third thread,
and this tree's own follower measurements said the hand-off costs what it saves (28.2 game
frames a second with it and 28.2 without, a core spent).

## What this round changed

`IsFastDrawParameter` is asked for every changed register write that is not constant buffer
data - about 1.5M a second on the back and 4.8M a second on the front - and it chained a
twelve-case switch and four predicates, two of which load a device capability. Its answer is a
pure function of the method (plus those two capabilities), so it is now precomputed into
`fast_draw_parameter` by `BuildFastDrawClasses`, and only the two ranges whose answer follows
the capability (`vertex_streams`, `vertex_attrib_format`) still read it. The table is built
from constants, so it is race free with the split's two threads, and a test checks it against
the slow predicate for every method and every combination of the two flags.

## Two tests that were red since 2 December

The 2 December commits that reworked how a state block reaches the back (`d59cabd388`,
`954bf43cf8`, `89ba84ffd4`, `ba0908591b`, `8ff2da3fe6`) changed what the block path does
relative to the same writes sent one by one, and `maxwell_fast_method.cpp` had not been touched
since 28 November. Nothing could notice: `build-check` is `workflow_dispatch` here and its last
run was 23 November. Both failures are now explained, and the tests state what actually holds:

- **`Split front sends state writes to the back as register blocks that match single writes`**
  demanded that the block path's dirty flags be *equal* to the single path's. `ba0908591b` made
  the single path skip the store and the flags of a write whose value the back already held,
  while the block still sets the flags its front gathered for that write. Only one bit
  differed, and only ever extra in the block: the block is the more conservative of the two,
  never the less. The test now requires `single` to be a subset of `blocks`, and asks of the
  break only that a register break happened (`broke`), not which register it is attributed to:
  the block path attributes it to the last write it gathered that ends reuse, the single path
  to the last write that changed the back's register, and those differ exactly where the
  front's copy of a register is not the back's - the same reason as the flags.
- **`Split command list fetches wait only for the writers before the last host sync`** was a
  race in the test, not in the code. `GpuSplitTestAccess::Start` creates the back thread and
  returns, and the thread's startup (thread name, priority, performance cores, host thread
  registration) runs before its loop. The test published both of its blocking entries inside
  that window, so the back saw one wake-up carrying both, ran past the first position without
  publishing its consumption, and the front's wait for that position never ended. `Start` now
  waits for the back's first look at the ring (`back_idle_at`, `~0` until then) - a test-only
  change.

## The draw path, measured with the zones telling the truth

One profile after the `read handles` scope was fixed (Ocarina, back thread, 956 ms/s busy):

| zone | ms/s | a draw |
|---|---|---|
| `method` | 210.2 | 77 ns a call, 2.72M calls |
| `draw` | 108.9 | **887 ns**, every draw |
| `bind uniforms` | 106.7 | 424 ns, twice a draw |
| `other` | 74.2 | - |
| `read handles` | 49.0 | **919 ns**, but on 43% of draws |
| `configure` | 38.9 | 317 ns |
| `fill image views` | 26.9 | 832 ns, a quarter of the draws |
| `render targets`, `dynamic state`, `update buffers`, `bind storage`, `push descriptors` | 21-25 each | 90-236 ns |

Two things stand out. `draw` is the largest per-draw item at 887 ns of *exclusive* time - the
command recording itself, with the configure, uniform and descriptor zones already taken out of
it. And `read handles`, 919 ns a call, runs on **53 300 of 122 700 draws a second**. Those are
the draws that take the full path (`ConfigureBack` -> `ReadHandles` -> `ConfigureRender`); the
other 57% are reusable draws, and `ConfigureDelta` resolves no handle and no image view at all.
So the full path pays an interpreter or a guest read per texture that the delta path does not.

That is the structural lever left, not a per-call one: the per-draw items are a dozen pieces of
100-1000 ns work with no dominator, and shaving each is worth a percent at best. What would
move the frame is more of those 122 700 draws a second being reusable, which is the fast draw
machinery (`TakeReusableDraw`) and its own subject.

### What ends draw reuse

The same profile logs where the reuse ended. Of 122 700 draws a second, 69 400 took the delta
path; of the rest, 45 549 went full because the state had changed, and the break each of those
saw was:

| break | a second |
|---|---|
| `deferred call` | **32 705** |
| `register` | 11 135 |
| `method` | 1 676 |
| `fence release` | 543 |
| `other engine`, `tick work` | about 30 each |

A full draw spends 6.71 us preparing against 2.72 for a delta one, so those 32 705 are **up to
4 ms of a 33.5 ms frame** - second only to the `method` zone, and invisible until now because
the `draw` zone splits its time between the two paths and says nothing about which a draw took.

The defer it names is `GpuSplit::DeferWords`, which sends each macro the front runs to the back.
Of the three call paths (`Defer`, `DeferFunction`, `DeferWords`) it was the one that wrote its
call head without `FastDrawNeutral`, so every macro ended draw reuse. It carries the flag now,
and a macro that writes a register the front did not predict ends reuse inside the defer, once
the macro has run - which is where state the front did not send is first visible. `TickWork` is
the precedent for the combination: neutral, with `Writes::Caches`.

**That change on its own moved nothing**, and the profile said why. `deferred call` fell from
32 705 a second to 17, and `delta` stayed at 70 600, because the defer's break was *masking* the
break that decided the draw: the defer runs after the state block the front sends for the macro,
so its break was the last one the draw saw, with the block's break underneath it.

| break | before | after the defer's break is gone |
|---|---|---|
| `deferred call` | 32 705 | 17 |
| `register` | 11 135 | **48 047**, of which `0x158` **36 827** |

`0x158` is `MME_DMA_READ_FIFOED`: the channel a macro pulls the next words of its own call's
parameters through, and Ocarina of Time writes it for every macro it runs. Nothing a draw
resolves reads it - what those words become reaches the engine as the writes the macro then
makes, and the block carries those with their own flags. It is a fast draw parameter now. Both
changes were needed: with `0x158` still breaking, removing the call break only renamed the
reason the draw went full.

### What it bought

Two builds of this tree, one after the other, same spot and user directory. The draws a second
are nearly the same (126 000 against 128 200), so the two runs did the same work:

| | `0x158` breaking | `0x158` a parameter |
|---|---|---|
| game frames a second | 36.0 | **40.6** |
| the frame | 27.75 ms | **24.64 ms** |
| back thread busy | 970.2 ms/s | 962.5 ms/s |
| `0x158` breaks | 35 807 a second | 0 |
| register breaks | 48 177 | 15 024 |
| full draws, state changed | 49 699 | 16 800 |
| delta draws | 76 354 | 111 422 |
| `read handles` | 49.4 ms/s | 24.8 ms/s |

**+12.8% of frames, 3.1 ms a frame.** The back thread is as busy in both - it is the wall either
way - and what changed is that it does 3.2 ms less work for each frame, so more frames fit in a
second. `read handles` halves because the draws that went full are the ones that read every
handle, and `draw` rises from 109.5 to 139.2 ms/s because that is where a delta draw's
preparation is charged.

What is left is 15 024 breaks a second, and most of it reads as state that really does change:
`0x4c3` is `depth_test_func`, `0x54e` is `zeta_enable`, `0x648` and `0x646` the cull face and
its test. The one group worth a second look is the `0x800`-range addresses (`0x853` 5 991 a
second, plus `0x813`, `0x856`, `0x816`): those are texture header table entries, which
`GetDirtyFlagsForMethod` files under `Descriptors`, and a direct write to one is recorded as a
plain register break where a constant buffer write that reaches the table is recorded as
`TextureHeaders` - the reason that lets a pipeline retexture instead of resolving the draw
again. That path was measured neutral once before (it moves the cost rather than removing it),
so the lead is smaller than 5 991 a second suggests.

## Notes for whoever continues

- Run the unit tests before and after a change to the state path: `build-check` does not run on
  a push in this repository, and the 2 December block work shipped two red tests for a day.

- Use releases of the same CPU variant (znver3 here) and the same `user` directory. Mixing
  the local non-PGO build with a release measures the compiler, not the code.
- The stable measure is CPU per frame from `EDEN_NX2_GPU_PROFILE=1`, never fps between
  sessions.
- The local build is non-PGO, so its absolute numbers are worse everywhere; use it only for
  same-build A/Bs.