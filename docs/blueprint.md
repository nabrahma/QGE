# QGE blueprint: a small C17 engine, scripted in Lua, for desks, documents and isometric rooms

## The short version

**Build** a fixed-tick, single-threaded C17 simulation; one instanced draw that renders every rectangle, glyph, sprite and stamp in painter's order; and game rules in Lua that reload while the game runs. Use SDL3 for the platform and its GPU API behind a header of about fifteen functions. Every module ships with a test that runs without a person watching.

**Skip** fibers, an entity-component library, bindless textures, 3D radiance cascades and run-time wavelets. Lighting, GPU culling, isometric depth and lock-free jobs come after the first playable slice: one desk, one document, one stamp, one zoom lens.

**The biggest correction:** the 0.5 ms per pass goal is reasonable for a few passes and wrong for others. Radiance Cascades, the translucent pass and a full page of outline text will not reach it on an integrated GPU. Sections 2 to 4 show the arithmetic and give usable targets.

**The largest risk is scope.** Section 6 opens with a rule for when to stop and use an existing engine.

## Decisions

| Decision | Choice | Why | When to revisit |
|---|---|---|---|
| Game language | Lua 5.5, with all savable data in one `state` table | Live reload without a compiler, whole numbers for exact replays, small to embed | Scripts pass 1 ms per tick on Deck: move that routine to C |
| Engine language | C17; C++ only in the offline cook tool and in thin wrappers | Plain-data headers, direct SDL3 access, fast DLL reload, mature sanitizers | Rust if you want custom threading; C# if Unity skills matter more |
| Platform and GPU API | SDL3 and its GPU API, behind a thin render hardware interface (RHI) | Vulkan, D3D12 and Metal from C, compute and indirect draws included | wgpu if the browser is a launch target; raw Vulkan if you need descriptor indexing |
| Threads | Fork-join with one counter per batch, one worker at first | Jobs never block, so fibers buy nothing | Profile shows over 4 ms of CPU work per frame |
| Memory | Arenas: permanent, level, two per-frame, scratch | No frees, no locks, no per-frame heap calls | Frames overlap by more than one |
| Entities | Struct-of-arrays pools with generational handles | 10,000 entities at 32 hot bytes is 320 KB | Designers must compose components at run time |
| Simulation | Integer state, fixed 60 Hz tick, input log, state hash | Replay is the oracle for every other change | Physics needs floats: then copy Box2D's flags |
| UI and documents | One instanced draw, side tables for transforms and clips | Dragging a paper changes 2 records | Overdraw above about 4 layers: add tile binning |
| Text | Bitmap below 16 px/em, MSDF from 16 to 512, outline shader in the lens | Each method is used only where its error is low | Your fonts fail the coverage test |
| Textures | BC7 painted art, BC4 masks, R8 plus palette for pixel art, raw MSDF | Lossless where nearest sampling or edges matter | A mobile port needs ASTC |
| Lighting | One baked layer per lamp, 2D cascades on a ground grid, 64-light tile bitmask | Cheap, testable on the CPU, no ray tracing | After the slice, and only if the picture needs it |
| Animation | Baked frames, then quantised skeletal tracks | Few characters, no codec to write | Real 3D characters: adopt ACL |
| Code reload | Lua files in v0.1. A DLL with a host-owned state block and layout hash is a later option for C code | Script reload measured at 0.03 ms | C edits become the slow part of your day |

**On the language.** You know Go and Python best and have used C# in Unity, so C is a deliberate choice. Rust is the better pick if you intend to write your own concurrent code, because the compiler rejects data races in safe code. C# is better if finishing sooner matters more than native control: Noel Berry ships with [SDL3, `dotnet watch` and Native AOT](https://noelberry.ca/posts/making_games_in_2025/). Agent skill does not decide it. My pooling of the [SWE-bench Multilingual results](https://github.com/SWE-bench/swe-bench.github.io/blob/HEAD/data/leaderboards.json) gives Rust 70.8% and C 68.7% over 13 models, which is a tie.

## Where the brief needs correcting

1. **Hades (2020) was all 2D.** Its successor is among the studio's first games with real-time 3D characters, according to [a Supergiant graphics engineer](https://www.digipen.edu/showcase/news/hades-2-graphic-programmer).
2. **Naughty Dog's job system is not lock-free.** The [slides](https://media.gdcvault.com/gdc2015/presentations/Gyrling_Christian_Parallelizing_The_Naughty.pdf) describe mostly spin locks, a job-aware mutex and no job stealing.
3. **The published C11 Chase-Lev deque has two bugs:** a [resize race](http://plrg.eecs.uci.edu/publications/c11modelcheck.pdf) and an [index underflow on an empty deque](https://wingolog.org/archives/2022/10/03/on-correct-and-efficient-work-stealing-for-weak-memory-models).
4. **The id Tech 8 CPU scheduler is undocumented.** I found no primary source. For id Tech 7 there are only [quoted tweets](https://www.dsogaming.com/?p=136950), which describe prebuilt job graphs and say nothing about fibers.
5. **The Decima talk covers the editor's UI,** as [Guerrilla's page](https://www.guerrilla-games.com/read/uipainter-tile-based-ui-rendering-in-one-draw-call) says. I could not open the slides, so this report gives no internals.
6. **Multi-channel distance fields (MSDF) are not infinitely zoomable.** The [2018 paper](https://dcgi.fel.cvut.cz/wp-content/wpallimport-dist/publications/pdf/publications-2018-sloup-cgf-msdf-paper.pdf) lists strokes under about two grid cells as not encodable.
7. **Radiance Cascades are not sub-millisecond at game resolutions.** The holographic variant takes [1.85 ms at 512x512 and 7.67 ms at 1024x1024](https://arxiv.org/pdf/2505.02041) on an RTX 3080 Laptop.
8. **Clustered shading does not have flat cost.** In the [original paper](https://www.cse.chalmers.se/~uffe/clustered_shading_preprint.pdf) light assignment rises from 0.71 to 5.73 ms between 32 and 1M lights on a GTX 480, and shading adds its own cost per overlapping light.
9. **Graded-mesh Haar wavelets belong to numerical analysis.** The term leads to [boundary-layer equation solvers](https://jm.um.ac.ir/article_45503.html). I found no lightmap or PRT paper that uses it.
10. **Wavelet animation compression is advised against** by [the engineer who shipped it in Thief](https://nfrechette.github.io/2016/12/19/anim_compression_signal_processing/).
11. **Nothing shows that a custom engine iterates faster than Unity or Godot.** [Unity 6.6](https://docs.unity.com/en-us/engine/6000.6/manual/programming-environment/code-reload-serialization/code-reload/code-reloading-editor/configurable-enter-play-mode) skips the domain reload by default in new projects, and [Godot](https://github.com/godotengine/godot-docs/blob/master/tutorials/scripting/debug/overview_of_debugging_tools.rst) reloads scripts in a running game.
12. **SDL3 GPU timestamps are not in a stable release.** The [3.4.22 header](https://github.com/libsdl-org/SDL/blob/release-3.4.22/include/SDL3/SDL_gpu.h) lacks them; the [development branch](https://github.com/libsdl-org/SDL/blob/5bd067cf1f16f27db721d142d2fbb6fbcde85c78/docs/README-GPU-3.6.md) marks them for 3.6.

## How to read the numbers

- **Linked figures** belong to the source, on the hardware named beside them.
- **"Measured"** means measured for this report on a 2-core cloud VM (2.1 GHz Xeon), CPU only. No GPU was available.
- **"Target"** means a GPU or frame budget I propose. It must be tested on real hardware.
- Unlinked design advice is engineering judgement.

Three hardware tiers are used throughout: **floor** (Intel UHD or Iris Xe class laptop, dual-channel DDR4, 1920x1080), **Deck** (Steam Deck, 1280x800) and **mid** (RTX 3050 or 3060, 1920x1080). Valve lists [16 GB LPDDR5 at 6400 MT/s on four 32-bit channels](https://www.steamdeck.com/en/tech), which works out to a theoretical 102.4 GB/s shared with the CPU. Dual-channel DDR4-3200 works out to 51.2 GB/s.

**Lavapipe**, Mesa's software Vulkan driver, is for correctness only. In a trial, 32 frames had identical hashes while the "GPU time" of one pass ranged from 148 to 280 ms. Never gate a frame budget on it.

The paths `jobs/`, `lighting/`, `text/`, `hot_reload/`, `textures/`, `shaders/`, `gpu_smoke/` and `script/` refer to the folder `docs/prototypes/`, which holds the tested prototypes and a `verify.sh` that runs them. `PRD.md` turns this report into build steps. Where the two differ, follow the PRD.

## 1. CPU core, memory, and zero-stutter multithreading

### Build this

Run the simulation, batching and submission on the main thread. Add two operating system threads from the start: one for blocking file reads, one for the audio callback. Put the job API in place with a worker count of 1. Enable workers when a profile shows more than about 4 ms of CPU work per frame.

This layout covers memory, jobs and entities. The pool below keeps live entries dense, and the unused tail of `dense_to_slot` doubles as the free list.

```c
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

enum { CACHELINE = 64, DEQUE_CAP = 4096, ITEM_CAP = 4096 };
#define ITEM_NONE UINT32_MAX

typedef struct { uint8_t *base; size_t pos, cap, peak; } Arena;  // one owner thread each

typedef struct { atomic_int left; } Counter;                     // jobs still running in a batch
typedef struct {
    void (*fn)(void *ctx, uint32_t begin, uint32_t end);
    void *ctx;
    Counter *counter;
    uint32_t begin, end;
} Job;                                                           // caller-owned until the wait returns
typedef struct {
    _Alignas(CACHELINE) atomic_llong top;                        // thieves compare-and-swap this
    _Alignas(CACHELINE) atomic_llong bottom;                     // only the owner writes this
    _Alignas(CACHELINE) _Atomic(Job *) buf[DEQUE_CAP];
} JobDeque;

typedef uint32_t Handle;                                         // slot | generation << 16; 0 is invalid
typedef struct {
    float    x[ITEM_CAP], y[ITEM_CAP];                           // hot data, dense, 0..count
    uint32_t sprite[ITEM_CAP];
    uint16_t dense_to_slot[ITEM_CAP], slot_to_dense[ITEM_CAP], gen[ITEM_CAP];
    uint32_t count, cap;
} ItemPool;

_Static_assert(sizeof(Arena) == 32, "Arena");
_Static_assert(sizeof(Job) == 32, "two jobs per cache line");
_Static_assert(sizeof(JobDeque) == 64 + 64 + 8 * DEQUE_CAP, "JobDeque is 32,896 bytes");
_Static_assert(sizeof(ItemPool) == 18 * ITEM_CAP + 8, "ItemPool is 73,736 bytes");

static inline void pool_init(ItemPool *p) {
    p->count = 0; p->cap = ITEM_CAP;
    for (uint32_t i = 0; i < ITEM_CAP; i++) { p->dense_to_slot[i] = (uint16_t)i; p->gen[i] = 1; }
}
static inline uint32_t pool_find(const ItemPool *p, Handle h) {  // dense index or ITEM_NONE
    uint32_t slot = h & 0xFFFFu, g = h >> 16;
    return g && slot < ITEM_CAP && p->gen[slot] == g ? p->slot_to_dense[slot] : ITEM_NONE;
}
static inline Handle pool_add(ItemPool *p) {                     // 0 when full
    if (p->count == p->cap) return 0;
    uint32_t d = p->count++, slot = p->dense_to_slot[d];
    p->slot_to_dense[slot] = (uint16_t)d;
    p->x[d] = p->y[d] = 0; p->sprite[d] = 0;
    return slot | (uint32_t)p->gen[slot] << 16;
}
static inline void pool_remove(ItemPool *p, Handle h) {
    uint32_t d = pool_find(p, h);
    if (d == ITEM_NONE) return;
    uint32_t last = --p->count, slot = h & 0xFFFFu, moved = p->dense_to_slot[last];
    p->x[d] = p->x[last]; p->y[d] = p->y[last]; p->sprite[d] = p->sprite[last];
    p->dense_to_slot[d] = (uint16_t)moved; p->slot_to_dense[moved] = (uint16_t)d;
    p->dense_to_slot[last] = (uint16_t)slot;
    if (++p->gen[slot] == 0) {                                   // generation wrapped: retire the slot
        uint32_t end = --p->cap;
        p->dense_to_slot[last] = p->dense_to_slot[end]; p->dense_to_slot[end] = (uint16_t)slot;
    }
}
```

**Arenas.** `permanent` lives for the process and `level` until a scene change. `frame[2][worker]` alternates, so last frame's data stays readable for one more frame. `scratch[2]` lives for one function scope, one pair per thread.

**Job rules.** A batch is an array of `Job` plus one counter. The submitting thread helps until the counter reaches zero. Chunk boundaries depend on item count and grain only, never on worker count, and each chunk writes its own output slot. That is what makes results identical for any number of workers.

**What the prototype costs (measured).** `jobs/job_system.c` is 231 lines including tests. A batch of 1,000 empty jobs took 19 to 23 µs at the median on one worker and 19 to 152 µs on two. Waking a parked worker took 103 to 108 µs at the median, far more than any scheduling overhead. So fork once or twice per frame, and never for less than about 200 µs of total work.

**Where stutter comes from,** in the order I would check: pipeline creation during play, synchronous disk reads, animation driven by jittery frame deltas, allocation spikes, oversubscribed workers. The third is documented by [Alen Ladavac](https://medium.com/@alen.ladavac/the-elusive-frame-timing-168f899aec92).

### Sources in the build

#### Naughty Dog's fiber job system

- **Source:** "Parallelizing the Naughty Dog Engine Using Fibers", Christian Gyrling, GDC 2015. [Slides PDF](https://media.gdcvault.com/gdc2015/presentations/Gyrling_Christian_Parallelizing_The_Naughty.pdf).
- **Trick:** 160 fibers run on 6 PS4 worker threads pinned to cores. A job that waits parks its fiber on an atomic counter, and a pooled fiber takes over the thread. Separately, a tagged heap of 2 MiB blocks lets each worker bump-allocate from its own block. Copy that idea as `frame[2][worker]`.
- **Pitfalls:** Compilers can cache a thread-local address across a fiber switch. The largest late gain, 25 to 15.5 ms, came from overlapping frames, which costs latency and buys nothing for a game with 1 to 4 ms of CPU work.
- **Verification test:** Fill each reset frame arena with `0xDD`, run 10,000 frames, and fail on any read of the pattern. Count calls to `malloc` and `mmap` after warm-up and require zero.

#### The Chase-Lev work-stealing deque

- **Source:** "Correct and Efficient Work-Stealing for Weak Memory Models", Nhat Minh Lê, Antoniu Pop, Albert Cohen, Francesco Zappa Nardelli, PPoPP 2013. [PDF](https://fzn.fr/readings/ppopp13.pdf). Read it with "CDSChecker: Checking Concurrent Data Structures Written with C/C++ Atomics", Brian Norris and Brian Demsky, OOPSLA 2013. [PDF](http://plrg.eecs.uci.edu/publications/c11modelcheck.pdf).
- **Trick:** The owner pushes and pops at `bottom` without contention. Thieves take from `top` with one compare-and-swap. Only the last item is contested. The kit's version uses signed 64-bit indices and a fixed ring, which removes both published bugs, and runs the job inline when the ring is full.
- **Pitfalls:** Do not let an agent copy the paper's listing. Avoid standalone fences, because ThreadSanitizer does not model them. When I weakened the sequentially consistent operations, ThreadSanitizer passed 5 of 5 runs while an optimised stress test and the Relacy model checker both caught the bug.
- **Verification test:** Run all three layers after any memory-order change. The third needs a clone of [Relacy](https://github.com/dvyukov/relacy).

```sh
gcc -std=c11 -O2 -Wall -Wextra jobs/job_system.c -o js -lpthread && ./js
gcc -std=c11 -O1 -g -fsanitize=thread -DJS_SMALL jobs/job_system.c -o jst -lpthread && ./jst
g++ -std=c++20 -O2 -w -Irelacy jobs/deque_relacy_test.cpp -o rl && ./rl 2   # expect "result 1 iters 22488"
gcc -std=c11 -O1 -g -fsanitize=thread -DJS_SMALL -DJS_BREAK_PUBLISH jobs/job_system.c -o jsb -lpthread && ./jsb
# the last build is a planted bug: it must FAIL
```

#### Arena allocation

- **Source:** "Untangling Lifetimes: The Arena Allocator", Ryan Fleury, 2022. [Article](https://www.dgtlgrove.com/p/untangling-lifetimes-the-arena-allocator). Production code under MIT: [raddebugger base_arena.c](https://github.com/EpicGamesExt/raddebugger/blob/master/src/base/base_arena.c).
- **Trick:** Reserve a large address range once, commit pages as the position grows, and free everything by resetting one integer. Measured: 4.6 to 5.1 ns for a 48-byte push against 39 to 40 ns for `malloc` plus `free`.
- **Pitfalls:** If a scratch arena is also the caller's result arena, results vanish at scope exit, so pass conflicts explicitly. Windows counts committed memory, so commit progressively there. The kit version relies on Linux overcommit.
- **Verification test:** Check alignment for every power of two up to 4096. Run with AddressSanitizer poisoning on, and assert zero heap calls over 10,000 frames.

#### Generational handles

- **Source:** "Handles are the better pointers", Andre Weissflog, 2018. [Post](https://floooh.github.io/2018/06/17/handles-vs-pointers.html). A shipping zlib example is [sokol_gfx.h](https://github.com/floooh/sokol/blob/master/sokol_gfx.h).
- **Trick:** Systems own arrays. Everyone else holds an index plus a generation, and stale handles fail the check.
- **Pitfalls:** Swap-remove changes iteration order. Sort by a stable key before drawing or drawing random numbers. Retire a slot when its generation wraps, as the code above does.
- **Verification test:** Run 1 million random add, remove and find operations against a plain reference map. Stale handles must always fail. Target: update 10,000 entities in under 50 µs on one core.

#### Box2D's determinism test

- **Source:** Box2D v3, Erin Catto, MIT, read at its December 2026 state. [determinism.h](https://github.com/erincatto/box2d/blob/HEAD/shared/determinism.h), [recording.md](https://github.com/erincatto/box2d/blob/HEAD/docs/recording.md).
- **Trick:** Simulate, hash the final state, compare with a constant in the test, and repeat for many worker counts. Recordings are a snapshot plus a log of every mutating call.
- **Pitfalls:** Fused multiply-add changes float results. I rebuilt Box2D with `-ffp-contract=fast` and its golden hash changed, so pass `-ffp-contract=off` everywhere. clang-cl needs [`/clang:-ffp-contract=off`](https://github.com/erincatto/box2d/blob/HEAD/CMakeLists.txt).
- **Verification test:** Replay one input log for 100,000 ticks under gcc and clang at `-O0` and `-O3 -mavx2 -mfma`. All final hashes must be equal.

### Not in the build

| Source | Why it is not in the build |
|---|---|
| [enkiTS](https://github.com/dougbinks/enkiTS), Doug Binks (zlib, 2,409 lines) | **The library to use if you want jobs today.** Range tasks, no fibers, no allocation while scheduling. Its [own source](https://github.com/dougbinks/enkiTS/blob/master/src/LockLessMultiReadPipe.h) says its pipe is not truly lockless. Also a good comparison target for M12 |
| [idParallelJobList](https://github.com/id-Software/DOOM-3-BFG/blob/master/neo/idlib/ParallelJobList.h), id Software (GPLv3, read only) | id's one published job system, from the id Tech 5 era: lists of function and data pairs plus sync points. Take its sizing rule: a job should cost a couple of thousand to a couple of hundred thousand cycles, roughly 1 to 70 µs at 3 GHz |
| [FiberTaskingLib](https://github.com/RichieSams/FiberTaskingLib) (Apache-2.0, 3,552 lines) | Best small Naughty Dog style reference. Defaults to 400 fibers of 512 KiB |
| [minicoro](https://github.com/edubart/minicoro) (public domain or MIT-0, 2,033 lines) | Coroutine switch only. Keep in mind for scripted dialogue |
| [Tina Jobs](https://github.com/slembcke/Tina) (MIT, 810 + 527 lines) | Smallest fiber jobs, one lock per scheduler, no stealing |
| [Jolt's job system](https://github.com/jrouwe/JoltPhysics/blob/master/Jolt/Core/JobSystemThreadPool.h) (MIT) | Copy its per-job dependency counter if you later need a graph |
| [Flecs](https://github.com/SanderMertens/flecs) (MIT) | Archetype tables, 138,546 lines of C amalgamation. Built for run-time composition |
| [EnTT](https://github.com/skypjack/entt) (MIT) | One sparse set per component. The pool above is the same idea without templates |
| [Fibers under the magnifying glass](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1364r0.pdf), Gor Nishanov, 2018, and the [reply by Goodspeed and Kowalke](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0866r0.pdf) | The case against fibers and the case for them. Read both before adding a fiber scheduler |

## 2. GPU-driven 2D and 2.5D rendering pipeline

### Build this

One persistent instance buffer, CPU culling and a stable CPU sort, then one instanced draw per pipeline bucket. Submission is cheap: a [HypeHype benchmark](https://enginearchitecture.org/downloads/reac2023_modern_mobile_rendering_at_hypehype.pdf) recorded 10,000 fully distinct draws in 0.85 ms on one CPU thread of an RDNA2 laptop. Pixels and render passes cost more.

```c
#include <stdint.h>

typedef struct {
    float    x, y;            // world position in pixels
    float    z;               // linear orthographic depth at the pivot
    uint32_t size_px;         // u16 width, u16 height
    uint32_t uv_min, uv_max;  // two u16 unorm each
    uint32_t pivot_rot;       // u8 pivot x, u8 pivot y, u16 angle
    uint32_t color;           // RGBA8 premultiplied tint
    uint32_t layer_mat;       // 12 bits array layer, 12 bits material, 8 bits flags
    uint32_t aux_layers;      // u16 normal layer, u16 depth layer
    float    z_scale;         // depth range of an impostor, 0 = flat sprite
    uint32_t entity_id;       // picking and object-ID tests
} SpriteInst;

typedef struct {              // the API's indexed indirect record
    uint32_t index_count, instance_count, first_index;
    int32_t  vertex_offset;
    uint32_t first_instance;  // keep 0: non-zero is optional in indirect draws
} DrawIndexedArgs;

_Static_assert(sizeof(SpriteInst) == 48, "matches the shader's 12 x uint");
_Static_assert(sizeof(DrawIndexedArgs) == 20, "matches the API record");
```

Declare the instance as twelve 32-bit words in the shader and unpack by hand. That avoids 16-bit shader features and padding surprises. Ten thousand sprites take 480 KB.

**Pass list and targets.** "Bandwidth time" is the uncompressed traffic divided by the tier's theoretical peak. It ignores caches and compression, so use it as a sanity check.

| # | Pass | Input | Output | Cost driver | Bandwidth time, Deck / floor | Target, Deck / floor |
|---|---|---|---|---|---|---|
| 0 | Upload changed ranges | CPU arrays | instance, light, UI buffers | bytes changed | negligible | 0.1 / 0.1 ms |
| 1 | GPU cull (optional, M13) | instances | visible IDs, draw args | instance count | negligible | 0.3 / 0.5 ms |
| 2 | Painted room, full screen | colour, normal, depth layers | albedo RGBA8, normal RGB10A2, depth D32 | pixels | in pass 3 | in pass 3 |
| 3 | Meshes, then cutout sprites front to back | instances, texture arrays | same targets | pixels x layers | 0.12 / 0.49 ms | 0.5 / 1.0 ms with pass 2 |
| 4 | Lighting composite (section 3) | targets above, light data | HDR RGBA16F | pixels x lights | 0.20 / 0.81 ms | 0.5 / 1.5 ms |
| 5 | Sorted translucent sprites, sparks | instances | HDR, depth read-only | overdraw, here 2.5 layers | 0.43 / 1.72 ms | 1.0 / 2.5 ms |
| 6 | Tonemap, grade, upscale | HDR | swapchain | pixels | 0.12 / 0.49 ms | 0.3 / 0.8 ms |
| 7 | UI and documents (section 4) | `Inst` buffer | swapchain at native size | overdraw, here 1.5 layers | 0.14 / 0.55 ms | 0.5 / 1.0 ms |

Pass 5 on the floor tier: 2.5 layers x (8 bytes read + 8 written + 1 of BC7) = 42.5 bytes per pixel, times 2.07 million pixels is 88 MB, divided by 51.2 GB/s is 1.72 ms. Reaching 0.5 ms would need compression or caching to remove over two thirds of that traffic, before any shader time. At 60 frames per second the whole frame moves 100 bytes per pixel: 6.1 GB/s at 1280x800, 12.4 at 1080p and 49.8 at 4K. So render the world at 1080p or below, upscale it, and draw documents at native resolution.

**Draw order.** Inside one draw, Vulkan blends in [instance order](https://github.com/KhronosGroup/Vulkan-Docs/blob/52a587d/chapters/drawing.adoc#L848), so a sorted buffer is correct. If you add GPU culling later, use three dispatches that keep that order:

1. `cs_count`, groups of 256 sprites: test each rectangle, write a 256-bit mask and `groupCount[g]`.
2. `cs_scan`: exclusive prefix sum over `groupCount`; the total goes into the draw arguments. At 65,536 sprites there are 256 groups, which fits one dispatch.
3. `cs_scatter`: `dst = groupOffset[g] + bitcount(mask bits below i)`, then `visible[dst] = i`.

Then issue one indirect draw. SDL3 handles the barrier; raw Vulkan needs one from compute write to indirect and vertex read.

**Isometric depth.** Use a real depth buffer. Under an orthographic camera depth is linear, so a painted prop can carry a depth delta texture and output `z = instance.z + delta * z_scale`. Writing depth in the pixel shader usually disables early rejection, so restrict it to pass 2. Sort only translucent sprites.

### API choice

| | SDL3 GPU | wgpu 31 | Raw Vulkan 1.3 |
|---|---|---|---|
| Backends | [Vulkan, D3D12, Metal](https://github.com/libsdl-org/SDL/blob/5bd067cf1f16f27db721d142d2fbb6fbcde85c78/include/SDL3/SDL_gpu.h) | [Those plus GL and WebGPU](https://github.com/gfx-rs/wgpu/blob/33b2d00cee3e58fe2b210d24bb84b57aae3c8036/wgpu-types/src/features.rs) | Native; macOS through [MoltenVK](https://github.com/KhronosGroup/MoltenVK/blob/5189f8de86ec365860f63bf1da736815cfaea5cd/Docs/Whats_New.md) |
| Compute, multi-draw indirect | Yes; CPU loop on Metal | Yes; CPU loop on Metal and web | Yes |
| Bindless | [No: 16 samplers, 8 storage buffers per stage](https://github.com/libsdl-org/SDL/blob/5bd067cf1f16f27db721d142d2fbb6fbcde85c78/src/gpu/SDL_sysgpu.h#L31) | Native only | `descriptorIndexing` |
| GPU timestamps | From 3.6, unreleased | Yes | Yes |
| Main cost to you | Timing needs a pinned development commit | [Three breaking majors in 2026](https://github.com/gfx-rs/wgpu/blob/33b2d00cee3e58fe2b210d24bb84b57aae3c8036/CHANGELOG.md), and agents trained on older ones write stale calls | You write memory, synchronisation and swapchain code |

SDL3 wins on reach and size. No bindless is workable: painted sprites, distance-field glyphs, masks and rooms each become one texture array, which uses well under 16 slots. I found no published overhead comparison of the three.

If you go to raw Vulkan 1.3, start from dynamic rendering and synchronization2 with [volk](https://github.com/zeux/volk), [VMA](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) and [vk-bootstrap](https://github.com/charles-lunarg/vk-bootstrap).

### Sources in the build

#### GPU-Driven Rendering Pipelines

- **Source:** "GPU-Driven Rendering Pipelines", Ulrich Haar and Sebastian Aaltonen, SIGGRAPH 2015. [PDF](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf).
- **Trick:** Scene data lives on the GPU. Compute culls instances, then 64-unit clusters, compacts the survivors and draws them with one or two indirect calls. Keep the persistent buffer and the compaction. Drop the occlusion and triangle stages.
- **Pitfalls:** The wins come from huge scenes. Their Xbox One test drew 250,000 objects at 1080p in 2.3 ms of GPU time. Triangle culling removed 20 to 40% of main-view triangles yet gained under 10% of geometry time. Indirect multi-draw is a CPU loop [on Metal](https://github.com/libsdl-org/SDL/blob/5bd067cf1f16f27db721d142d2fbb6fbcde85c78/src/gpu/metal/SDL_gpu_metal.m#L3317).
- **Verification test:** Cull 1,000, 10,000 and 100,000 instances on CPU and GPU. Visible ID lists must be identical. Keep the GPU path only if total frame time drops at your real count on the floor tier.

#### Modern Mobile Rendering at HypeHype

- **Source:** "Modern Mobile Rendering @ HypeHype", Sebastian Aaltonen, REAC 2023. [PDF](https://enginearchitecture.org/downloads/reac2023_modern_mobile_rendering_at_hypehype.pdf).
- **Trick:** The RHI takes a 64-byte draw struct of 32-bit handles and offsets, encoded as a dirty mask plus changed fields, about 18 bytes per draw. Bindings are grouped by how often they change. This is the model for the thin RHI in M5.
- **Pitfalls:** More than 80% of the measured time was inside the driver, so a cleverer encoder has little left to win.
- **Verification test:** Record 100, 1,000 and 10,000 draws into a null backend. Compare the text log with a golden file. Fail if nanoseconds per draw regress by over 15%.

#### Order-preserving compaction

- **Source:** GPUPrefixSums, Thomas Smith, 2024, MIT. [Repository](https://github.com/b0nes164/GPUPrefixSums/tree/98d93a4e9ed2f3c8353119515bf9be90a2e137ad).
- **Trick:** Reduce-then-scan sums each block, scans the sums, then scans inside blocks using the carried offset. It never spins on another workgroup.
- **Pitfalls:** The one-pass variant with lookback can hang on GPUs without forward-progress guarantees. The common shortcut, an atomic append counter as in [niagara's cull shader](https://github.com/zeux/niagara/blob/4a6e611ffe68ecdead6ca86b665dd9cf0093b472/src/shaders/drawcull.comp.glsl), makes output order depend on thread timing. In a CPU simulation the append version broke order in 198 of 300 random cases and the three-pass version in none (measured).
- **Verification test:** Compare with a serial filter at 0, 1, 255, 256, 257 and 65,536 sprites. Then render 1,000 overlapping half-transparent sprites 100 times and require identical hashes.

#### Painted rooms with depth

- **Source:** "Update #79: Graphics and Rendering", Adam Brennecke, Obsidian, for Pillars of Eternity, no year on the copy I read. [Post](https://forums.obsidian.net/topic/66254-update-79-graphics-and-rendering/).
- **Trick:** Each room is exported from Maya as four images: colour, depth, normal and albedo. The game recombines them so real-time characters are occluded per pixel and dynamic lights affect the painting.
- **Pitfalls:** A camera angle that differs from the authored one breaks the illusion. Raw room images reached several gigabytes before compression, so page rooms by scene.
- **Verification test:** Render one room as meshes and again as an impostor. Object-ID buffers must agree on over 99.5% of pixels. Then walk a capsule around every prop on a grid and flag any ordering flip between neighbouring steps.

#### Sprite trimming

- **Source:** "Graphics Gems for Games", Emil Persson, Avalanche Studios, no year on the slides I read. [Slides PDF](https://www.humus.name/Articles/Persson_GraphicsGemsForGames.pdf).
- **Trick:** Threshold alpha, build the convex hull, then remove edges that add the least area until 4 to 8 vertices remain. Store them per sprite and draw a fixed 8-vertex shape with 18 indices, collapsing unused corners.
- **Pitfalls:** Returns fade beyond about eight vertices. Tiny sprites lose to partly covered pixel quads instead: by my calculation a 4-pixel square shades about 2.1 times its covered pixels, a 64-pixel one 1.06 times.
- **Verification test:** Every texel above the threshold lies inside its hull, checked exhaustively in the cooker. Log hull area divided by quad area per atlas.

**Hades II as a model.** The [same DigiPen article](https://www.digipen.edu/showcase/news/hades-2-graphic-programmer) says real-time 3D characters allowed twice as many on screen and a PC build over 1 GB smaller. Once a character needs more than a few hundred frames, prefer low-poly skinned meshes with painted textures.

### Not in the build

| Source | Why it is not in the build |
|---|---|
| [niagara](https://github.com/zeux/niagara/tree/4a6e611ffe68ecdead6ca86b665dd9cf0093b472), Arseny Kapoulkine, MIT | Best Vulkan reference. Read it, and his [2020 article](https://github.com/zeux/zeux.github.io/blob/76203505195886600369966f2dd39ae6f5b168ea/_posts/2020-02-27-writing-an-efficient-vulkan-renderer.md), if you choose raw Vulkan |
| ["No Graphics API"](https://www.sebastianaaltonen.com/blog/no-graphics-api), Sebastian Aaltonen, 2025 | Assumes RDNA2, Turing or newer, which cuts off older integrated GPUs |
| [IsometricBlocks](https://github.com/shaunlebron/IsometricBlocks/blob/b448dc11f7f6b09c37cc7435688dd92ebb590c18/src/sortBlocks.js), Shaun Lebron | Topological sort is quadratic and drops cycles. Use it in the cooker to detect them |

## 3. Hybrid lighting: wavelets, Radiance Cascades and clustered shading

### Build this

All of this comes after the playable slice. Four light paths add up:

| Light | Path | Cost depends on |
|---|---|---|
| Fixed lamps, windows | One baked layer per lamp: BC4 direct mask plus BC6H bounce | Lamps reaching the pixel |
| Moving glows, spells, bounce | 2D Radiance Cascades on a ground-plane grid | Grid size only |
| 1 to 64 hero lights | 16x16 pixel tile bitmask plus a shadow march | Lights per pixel |
| Thousands of sparks | Additive sprites, also splatted into the cascade emission buffer | Splatted pixels |

```c
#include <stdint.h>

enum { TILE_PX = 16, MAX_LIGHTS = 64, RC_W = 640, RC_H = 384, RC_LEVELS = 6 };

typedef struct { float x, y, z, radius; float r, g, b; uint32_t flags; } PointLight;
typedef struct { uint32_t bits[MAX_LIGHTS / 32]; } LightTile;      // bit i = light i touches this tile
typedef struct { float r, g, b, intensity; uint32_t mask_layer, bounce_layer, flags, pad; } LampLayer;
typedef struct {
    uint32_t grid_w, grid_h, level, level_count;
    float    interval0;                    // length of the first ray interval, in grid texels
    float    origin_x, origin_y;           // world position of texel 0, snapped to whole texels
    float    texels_per_unit;
} RcParams;

_Static_assert(sizeof(PointLight) == 32, "PointLight");
_Static_assert(sizeof(LightTile) == 8, "1080p: 120 x 68 tiles = 65,280 bytes");
_Static_assert(sizeof(LampLayer) == 32, "LampLayer");
_Static_assert(sizeof(RcParams) == 32, "RcParams");
_Static_assert(RC_W % (1 << (RC_LEVELS - 1)) == 0 && RC_H % (1 << (RC_LEVELS - 1)) == 0,
               "the grid must divide evenly at the coarsest level");
```

**Baked layers.** Light adds linearly, so `lit = albedo * (ambient + sum(intensity_k * colour_k * layer_k) + rc)`. Each layer is baked with unit white light, which gives flicker, colour change and on/off for free. It fails when the lamp moves. A 1920x1080 layer is 1.04 MB in BC4 and 2.07 MB in BC6H. Eight lamps with a full-size BC4 mask and a quarter-area BC6H bounce come to 12.4 MB per room. Do not also inject a baked lamp into the cascades, or it counts twice.

**Why the ground plane.** Run cascades on a world-aligned grid that covers the view plus a margin, and rasterise collision footprints as occluders. Lamps just off-screen still light the view. Light a standing sprite from the ground point under its feet. Height is lost, so give low props partial transmittance and let tall ones block fully. I found no published isometric game that does this, so prototype it early in M11.

**Radiance Cascades passes** (grid 640x384, 4 rays at level 0, 4x more directions per level, first interval 1 texel):

| # | Pass | Output | Notes |
|---|---|---|---|
| 1 | Raster emitters and footprints | `emission` RGBA16F, `occupancy` R8 | Splat sparks 3 to 4 texels wide, energy conserved |
| 2 | Jump flood, then distance | seeds RG16_UINT, `sdf` R16F | About 10 steps plus 2 correction steps |
| 3 | For level 5 down to 1: trace, merge, average | RGBA16F, two ping-pong targets | 3.9 MB in total |
| 4 | Level 0: keep four directions | RGBA16F, 7.9 MB | Four values let normal maps respond |

```hlsl
// Sketch, levels >= 1. rgb = radiance, a = transmittance. Every level fills a W x H texture:
// 2^i x 2^i tiles, one tile per stored direction, so one bilinear fetch blends four neighbour probes.
[numthreads(8, 8, 1)]
void cs_cascade(uint3 id : SV_DispatchThreadID) {
    uint   T = 1u << level;                                   // tiles per axis
    uint2  P = grid >> level;                                 // probes per axis
    uint2  tile = id.xy / P, probe = id.xy % P;
    uint   dir = tile.y * T + tile.x, rays = 4 * T * T;       // rays traced per probe
    float2 pos = (probe + 0.5) * T;                           // in level-0 texels
    float  a = interval0 * (T * T - 1) / 3.0, len = interval0 * T * T;
    float4 sum = 0;
    for (uint k = 0; k < 4; k++) {
        uint  r = 4 * dir + k;
        float th = (r + 0.5) * 6.2831853 / rays;
        float4 c = trace_sdf(pos, float2(cos(th), sin(th)), a, a + len);
        if (level + 1 < level_count) {
            uint2  ut = uint2(r % (2 * T), r / (2 * T)), UP = P / 2;
            float2 up = clamp((probe + 0.5) * 0.5, 0.5, UP - 0.5);  // no bleed between tiles
            float4 f  = upper.SampleLevel(linear_clamp, (ut * UP + up) / float2(grid), 0);
            c.rgb += c.a * f.rgb;  c.a *= f.a;
        }
        sum += c;
    }
    dst[id.xy] = sum * 0.25;
}
```

I ported this tile layout to C (`lighting/rc_layout_check.c`) and compared it with `lighting/rc_ref.c` on a 256x256 scene. The largest difference was 6e-8, so the indexing is right. Both HLSL sketches in this report compile with glslang once bindings are added, but neither has run on a GPU.

**Budget, with arithmetic.** At 640x384 the first configuration traces 24 rays per texel, 5.9 million rays per frame. With 8 distance samples of 2 bytes per ray that is up to 94 MB, plus 24 MB of cascade traffic. On 51.2 GB/s that takes between 0.5 ms (every distance sample cached) and 2.3 ms (none cached), before any shader time. **Target: 2 ms on Deck, 3 ms on the floor tier.** On the floor tier a 0.5 ms gate would leave no time for the shader even in the best case. For the whole pillar, composite included, plan 2.5 ms on Deck and 4.5 ms on the floor tier.

**Hero lights.** Build the tile bitmask on the CPU. The shader loops `while (m) { i = firstbitlow(m); shade(i); m &= m - 1; }`. State limits as lights per pixel, for example 4 on average and 16 at most, because that is what sets the cost.

### Wavelets and precomputed transfer: what I tested, and why they are out

Precomputed Radiance Transfer (PRT) and wavelet relighting solve static scenes under changing distant light. A fixed room with a few named lamps is already covered by per-lamp layers.

The remaining argument is compression. I compared sparse Haar against a simple BC4-style coder on 512x512 single-channel layers (measured, `lighting/haar_ref.c`):

| Layer | Haar, 5% kept, 1.2 bits/texel | Haar, 10% kept, 2.4 bits/texel | BC4-style, 4 bits/texel |
|---|---|---|---|
| Hard shadow | 60.2 dB | 68.4 dB | 64.4 dB |
| Soft shadow | 60.3 dB | 67.8 dB | 64.4 dB |
| Shadow times noisy albedo | 45.2 dB | 50.5 dB | 53.4 dB |

Haar is about 2 to 3 times smaller at equal quality on pure light, and loses once albedo is mixed in. Random access decides it: one texel of a full 512x512 transform needs `1 + 3 * log2(512) = 28` coefficient lookups, times 4 for bilinear filtering. BC4 needs one hardware fetch. If download size ever hurts, decompress a Haar file to BC4 at load. Either way, **bake light separately from albedo**.

### Sources in the build

#### Radiance Cascades

- **Source:** "Radiance Cascades: A Novel Approach to Calculating Global Illumination", Alexander Sannikov, 2023 draft. [PDF and LaTeX, MIT](https://github.com/Raikiri/RadianceCascadesPaper). Teaching code: [GMShaders-Radiance-Cascades](https://github.com/Yaazarai/GMShaders-Radiance-Cascades), Unlicense.
- **Trick:** Near a light you need many positions and few directions; far away the reverse. Split each ray into distance intervals, give each interval its own probe grid, and merge from far to near: `L = L_near + T_near * L_far`.
- **Pitfalls:** There is no random noise, but errors become structured. [Osborne and Sannikov](https://arxiv.org/pdf/2408.14425) report ringing slightly over 10% at worst. Shrinking the lamps to one texel in radius raised my error from 5.8% to 38% in the 16-ray configuration. Snap the grid to whole texels, or light swims as the camera scrolls. Sannikov reports about 3 ms on a GTX 1050 for the screen-space version in Path of Exile 2, resolution not stated.
- **Verification test:** Run `gcc -O3 -march=native -std=gnu11 -o rc_ref lighting/rc_ref.c -lm && ./rc_ref`. A disc of radius r in the open must give `asin(r/d)/pi` at distance d. Then read back the GPU result for the same scenes: root-mean-square error divided by mean must be within 2 points of the CPU table (14.6% for the first configuration in the room scene). GPU time with 1, 100 and 10,000 emitters must stay within 5%, excluding the splat.

#### Holographic Radiance Cascades, the upgrade

- **Source:** "Holographic Radiance Cascades for 2D Global Illumination", Rouli Freeman, Alexander Sannikov, Adrian Margel, 2025. [PDF](https://arxiv.org/pdf/2505.02041). Permissive ports: [Volumetric-HRC](https://github.com/Yaazarai/Volumetric-HRC) (Unlicense), [Unity URP port](https://github.com/Youssef-Afella/UnityURP-HolographicRadianceCascades2DGI) (MIT).
- **Trick:** Handle four 90-degree quadrants separately and thin probes only along the travel axis, so shadow edges stay sharp. Long rays are composed from two shorter ones, which ends ray marching after the first levels.
- **Pitfalls:** It takes 1.85 ms at 512x512 on an RTX 3080 Laptop, so an integrated GPU cannot afford it at full resolution. Lights under about 8 pixels alias. The authors' [own code](https://github.com/entropylost/amitabha) had no licence file, so do not copy it. In the same paper, direct light sampling beat it in a simple scene, which is why hero lights use an explicit shadow march.
- **Verification test:** Use a pinhole scene against 8,192 rays per pixel. The holographic error must be below the plain version's at equal grid size, or you do not switch.

#### Jump flooding

- **Source:** "Jump Flooding in GPU with Applications to Voronoi Diagram and Distance Transform", Guodong Rong and Tiow-Seng Tan, 2006. [PDF](https://www.comp.nus.edu.sg/~tants/jfa/i3d06.pdf).
- **Trick:** Each texel stores the nearest seed it knows. Passes look at 9 neighbours at halving step sizes, so the cost does not depend on seed count.
- **Pitfalls:** The result is approximate, and an overestimate lets a ray jump through a thin wall. Add the two extra passes at steps 2 and 1 that the authors prefer.
- **Verification test:** Compare with an exact CPU distance transform on random and thin-line masks. At least 99.9% of texels match and none overestimates by more than 1 texel. Subtract 1 texel when tracing.

#### Clustered shading

- **Source:** "Clustered Deferred and Forward Shading", Ola Olsson, Markus Billeter, Ulf Assarsson, HPG 2012. [PDF](https://www.cse.chalmers.se/~uffe/clustered_shading_preprint.pdf).
- **Trick:** Bucket visible samples by screen tile and exponential depth slice, then assign lights to occupied buckets through a light tree.
- **Pitfalls:** On a GTX 480 plain tiles were faster below roughly 2,000 lights (0.51 against 0.73 ms at 1,024). Clusters pay off at depth discontinuities, which a tilted orthographic camera has only at silhouettes. So take the paper's assignment idea and drop the third dimension.
- **Verification test:** For 10,000 random configurations the tile mask must be a superset of brute-force "light touches pixel". Record the false positive ratio. Shaded output must match a loop over all lights within 1/255.

### Not in the build

| Source | Why it is not in the build |
|---|---|
| ["Improved Culling for Tiled and Clustered Rendering"](https://www.advances.realtimerendering.com/s2017/2017_Sig_Improved_Culling_final.pdf), Michal Drobot, 2017 | The next step if tall objects cause many false positives: sort lights by depth, then AND the tile mask with a per-depth-bin index range |
| ["Split Radiance Cascades: Real-Time Global Illumination via Sparse Radiance Probes"](https://arxiv.org/pdf/2607.20384), Freeman, Sannikov, Pitt-Francis, 2026 | Sparse 3D probes in hash maps, traced with OptiX: 8.6 ms in Sponza on an RTX 3080 Laptop. The fixed camera removes the problem it solves |
| [Osborne and Sannikov, 2024](https://arxiv.org/pdf/2408.14425) | Source of the bilinear fix, which traces about 4 times the rays. In my room test, 80 plain rays (5.8% error) beat 84 fixed ones (9.8%), so raise the ray count first |
| ["Precomputed Radiance Transfer for Real-Time Rendering in Dynamic, Low-Frequency Lighting Environments"](https://www.microsoft.com/en-us/research/wp-content/uploads/2017/01/prt.pdf), Sloan, Kautz, Snyder, 2002 | Needs distant, low-frequency light |
| ["All-Frequency Shadows Using Non-linear Wavelet Lighting Approximation"](https://cseweb.ucsd.edu/~ravir/papers/allfreq/allfreq.press.pdf), Ng, Ramamoorthi, Hanrahan, 2003 | Closest wavelet work, with a fixed-view mode. Matrices of 314 MB to 1 GB, and flicker as terms change |
| [Gavras thesis](https://odr.chalmers.se/bitstreams/256da4eb-990c-4e51-aae1-c7878609e314/download), Chalmers, 2025 | 3D cascades on an Apple M1 at 1080p: 33 to 156 ms. A clear warning for integrated GPUs |

## 4. Single-draw-call UI, typography, and document rendering

### Build this

Everything on the desk is one array of 64-byte instances in painter's order, pulled in the vertex shader and drawn with one instanced call. Transforms and clips live in side tables, so dragging or rotating a paper changes one `Xform` and one `Clip`, and no instance is rewritten. A second draw renders the zoom lens.

```c
#include <stdint.h>

enum { K_RECT, K_BITMAP_GLYPH, K_MSDF, K_OUTLINE, K_SPRITE, K_STAMP, K_SHADOW };

typedef struct {
    float    x, y, w, h;            // rectangle in local document units
    uint16_t uv[4];                 // atlas rectangle, or outline glyph location and band limits
    uint32_t color, border;         // RGBA8; the shader premultiplies
    uint16_t xform, clip, tex;      // side-table indices and texture array layer
    uint8_t  kind, flags;           // flags: additive, uv_lamp_only, ...
    float    radius, param;         // corner radius; border width, or the MSDF range in local units
    uint16_t extra[4];              // per-corner radii, or stamp seed, pressure, mask layer
    uint16_t angle, pad;            // rotation about the centre, 65536 = one turn
    uint32_t spare;
} Inst;
typedef struct { float m[6]; float px_per_unit; float pad; } Xform;      // document to pixel
typedef struct {
    float    inv[6];                // pixel to clip-local
    float    hx, hy, radius, px_per_unit;
    uint16_t parent, mask_layer;    // parent 0 = none
    uint32_t flags;
} Clip;
typedef struct {                    // simulation state, append-only, saved and replayed
    uint32_t doc_id;
    uint16_t art_id, pressure;
    int32_t  x, y;                  // 1/64 document units, so no floats in the state hash
    uint16_t angle, scale_8_8;      // 65536 = one turn
    uint32_t seed, tick, reserved;
} StampRec;

_Static_assert(sizeof(Inst) == 64, "Inst");
_Static_assert(sizeof(Xform) == 32, "Xform");
_Static_assert(sizeof(Clip) == 48, "Clip");
_Static_assert(sizeof(StampRec) == 32, "StampRec");
```

| Draw | Contents | Output | Cost driver | Target, Deck / floor |
|---|---|---|---|---|
| A | All papers, text, borders, stamps, shadows, panels | swapchain, premultiplied `ONE, ONE_MINUS_SRC_ALPHA` | overdraw | 0.5 / 1.0 ms |
| B | Documents under the lens, text as outlines, one circular clip | same target | lens pixels x curves per band | 0.5 / 1.0 ms at 512 px diameter |

At 4K, 1.5 layers of UI move 112 MB, which is 2.2 ms of theoretical bandwidth on the floor tier. Budget 4K documents only on the mid tier, or redraw just the papers that changed.

```hlsl
// Sketch of the fragment logic. Inst, Xform and Clip are read as raw uints and unpacked by hand.
float sd_rbox(float2 p, float2 h, float r) {
    float2 q = abs(p) - h + r;
    return length(max(q, 0)) + min(max(q.x, q.y), 0) - r;
}
float clip_cov(uint c, float2 px) {
    float cov = 1;
    for (uint n = 0; c != 0 && n < 4; n++) {
        Clip k = load_clip(c);
        cov *= saturate(0.5 - sd_rbox(mul2x3(k.inv, px), k.half_size, k.radius) * k.px_per_unit);
        c = k.parent;
    }
    return cov;
}
float msdf_cov(float3 s, float range_units, float px_per_unit) {   // range_units = pxRange * height / atlas height
    float med = max(min(s.r, s.g), min(max(s.r, s.g), s.b));
    return saturate(max(range_units * px_per_unit, 1) * (med - 0.5) + 0.5);
}
// ps: cov = shape(kind) * clip_cov(clip, px); return float4(rgb * a, additive ? 0 : a) * cov;
```

**CPU side.** Building 10,000 instances, sort included, took 0.29 ms at the median on one thread (measured, `text/batch_bench.c`). Hold that under 0.5 ms, with no heap calls.

The vertex shader grows each quad by half a pixel so edges have room to fade. Clamp hairlines to 1 pixel wide and multiply alpha by the true width: a 0.2-pixel line gained 76 to 109% ink without that rule (measured, `text/rbox_sdf_test.py`).

**Text by use:**

| Situation | Method | Why |
|---|---|---|
| Pixel-art look | Bitmap font, `pixel_aa` sampling | Keeps the drawn shapes |
| Below 16 pixels per em | Bitmap glyphs baked at that size | Distance fields lose thin strokes |
| 16 to 512 pixels per em | MSDF, 64 px per em, range 8, linear RGBA8 | At most 0.58% wrong edge pixels in my test |
| Under the lens, or larger | Curves evaluated in the shader | Error falls as size grows |

Coverage test behind the table (measured: 8 glyphs, Liberation Serif, share of edge pixels wrong by more than 0.25):

| Pixels per em | SDF 32 px | MSDF 48 px, range 4 | MSDF 64 px, range 8 | Outline, 16-bit floats |
|---|---|---|---|---|
| 16 | 0.19% | 0.57% | 0.57% | 0.00% |
| 256 | 23.3% | 0.49% | 0.05% | 0.01% |
| 1024 | 59.4% | 9.67% | 3.45% | 0.00% |
| 4096 | 82.3% | 16.6% | 14.1% | 0.05% |

"Infinite" zoom still ends at number precision. Sixteen-bit floats step by 1/2048 em near the far edge of a glyph. Past 4096 pixels per em, use 32-bit floats.

**Stamps, tears, lamps.** A stamp is a 32-byte record in document space, drawn as an instance and clipped to its paper. Ink break-up is noise from `seed` and document position, thresholded by pressure, so it stays sharp under the lens and replays exactly. A 1024x1448 RGBA8 target per paper would cost 5.9 MB and blur. A torn sheet is two clips sharing one edge mask, each with its own transform. A UV lamp multiplies alpha on instances flagged `uv_lamp_only`. A redaction is an opaque rectangle, while the text record stays available to game logic.

**Resolution.** Choose one mode per game. Vector mode: author against a 1080-line reference, `px = pt * height / 1080 * user_scale`, and snap edges after scaling. Pixel mode: a fixed 640x360 canvas, which fills 720p, 1080p, 1440p and 4K exactly at 2, 3, 4 and 6 times. The Deck's 1280x800 screen shows it at 2 times with 40-pixel bars above and below. Papers, Please itself uses [570x320](https://dukope.com/devlogs/papers-please/mobile), which never divides evenly into those sizes. Lay text out once in document units, so zoom can never re-wrap a line.

### Sources in the build

#### Guerrilla's UIPainter

- **Source:** "UIPainter: Tile-Based UI Rendering in One Draw Call", Wessel Mast, GDC 2024. [Guerrilla page with slides](https://www.guerrilla-games.com/read/uipainter-tile-based-ui-rendering-in-one-draw-call), [GDC Vault](https://gdcvault.com/play/1034768/UIPainter-Tile-Based-UI-Rendering).
- **Trick:** As the public page describes it: screen tiles hold lists of primitives, as in tiled light culling; primitives are signed distance functions; thousands of them go out in one draw.
- **Pitfalls:** I could not open the slides, so take buffer layouts from the next entry. Tiling pays off with many translucent layers, and a desk scene has few.
- **Verification test:** Measure mean overdraw with an additive counter target. Stay with plain instances while it is under 4.

#### onedraw, the readable equivalent

- **Source:** onedraw, Geolm, 2025, zlib. [Repository](https://github.com/Geolm/onedraw), [article](https://dev.to/geolm/onedraw-a-gpu-driven-2d-renderer-151c). Metal only.
- **Trick:** The CPU writes 8-byte commands. Compute bins them into regions of 16x16 tiles, then into 16-pixel tiles, walking each list backwards and stopping at the first opaque box that covers the tile. One indirect draw emits one quad per non-empty tile, and the fragment shader blends that tile's list.
- **Pitfalls:** The author found distance-function Béziers unstable and slow. My glyph-sized items touched about 4.35 tiles each, so text-heavy pages multiply the work.
- **Verification test:** Render each scene with binning and with every command in every tile. Images must be byte-identical. For scale, the author reports [0.54 ms at 1280x720 on an M2 Max](https://github.com/Geolm/onedraw/blob/main/doc/part5.md) for 2,192 commands.

#### Multi-channel distance fields

- **Source:** "Improved Corners with Multi-Channel Signed Distance Fields", Viktor Chlumský, Jaroslav Sloup, Ivan Šimeček, Computer Graphics Forum 37(1), 2018. [PDF](https://dcgi.fel.cvut.cz/wp-content/wpallimport-dist/publications/pdf/publications-2018-sloup-cgf-msdf-paper.pdf). Tools: [msdfgen](https://github.com/Chlumsky/msdfgen), [msdf-atlas-gen](https://github.com/Chlumsky/msdf-atlas-gen), both MIT.
- **Trick:** Colour outline edges so that two edges meeting at a corner share only one channel. The median of the three channels rebuilds the sharp corner that a single distance rounds off.
- **Pitfalls:** The on-screen range must not fall below 1, and [below 2 smoothing will probably fail](https://github.com/Chlumsky/msdfgen/blob/master/README.md). That sets the 16-pixel floor for a 64-pixel, range-8 atlas. Sample as linear data, pad 5 texels, and do not build ordinary mipmaps.
- **Verification test:** Build `text/coverage_test.cpp` against msdfgen and stb with your shipping fonts: `g++ -std=c++17 -O2 -w -DMSDFGEN_PUBLIC= -I$MSDFGEN -I$STB text/coverage_test.cpp $MSDFGEN/core/*.cpp -o cov && ./cov font.ttf`. Under 1% of edge pixels may be wrong from 16 to 512 pixels per em.

#### Outline rendering: Slug and hb-gpu

- **Source:** "GPU-Centered Font Rendering Directly from Glyph Outlines", Eric Lengyel, JCGT 6(2), 2017. [PDF](https://jcgt.org/published/0006/02/02/paper.pdf). Shaders: [EricLengyel/Slug](https://github.com/EricLengyel/Slug), MIT. The patent was [dedicated to the public in March 2026](https://terathon.com/blog/decade-slug.html). Alternative with a CPU encoder: `libharfbuzz-gpu` in [HarfBuzz](https://github.com/harfbuzz/harfbuzz), Behdad Esfahbod and contributors.
- **Trick:** Each pixel casts one horizontal and one vertical ray and sums winding from quadratic roots. The signs of three control points index a 16-bit constant that says which roots count. Glyphs are cut into bands, each with a sorted curve list, so a pixel tests few curves.
- **Pitfalls:** On a GTX 1060 a 2-megapixel page took 1.1 ms in Arial and 3.8 ms in Halloween. A 512-pixel lens is 0.21 megapixels, so about 0.11 ms there in Arial. If an integrated GPU is 5 times slower, my assumption, the lens costs about 0.6 ms and a full page about 5.5 ms. Keep outlines inside the lens, and bake a page to a texture once zooming stops.
- **Verification test:** The same harness must show under 0.1% wrong edge pixels from 24 to 4096 pixels per em. Then time the lens on the floor tier with your most ornate font.

### Not in the build, or used as small parts

| Source | Role |
|---|---|
| ["Leveraging Rust and the GPU to render user interfaces at 120 FPS"](https://zed.dev/blog/videogame), Antonio Scandurra, Zed, 2023 | Copy its cache of shaped text runs. Do not copy its batches per primitive type, which break paint order for overlapping papers |
| ["Cramming 'Papers, Please' Onto Phones"](https://dukope.com/devlogs/papers-please/mobile), Lucas Pope, 2022 | Design precedent: his engine emits a list of quads and audio commands per frame. That makes golden tests possible without a GPU |
| ["Localizing 'Papers, Please'"](https://dukope.com/devlogs/papers-please/localizing-1), Lucas Pope, 2014 | About 4 months of work after launch, partly because text was baked into images. Never bake text into document art |
| [kb_text_shape.h](https://github.com/JimmyLefevre/kb) (zlib), [stb_truetype](https://github.com/nothings/stb) | Use for shaping, outlines and bitmap glyphs. Trusted fonts only |
| [pixel_aa](https://github.com/libretro/slang-shaders/tree/master/pixel-art-scaling/shaders/pixel_aa) (CC0) | Use for non-integer pixel-art scaling |
| [Valve's distance field paper](https://steamcdn-a.akamaihd.net/apps/valve/2007/SIGGRAPH2007_AlphaTestedMagnification.pdf), Chris Green, 2007 | Origin of the method. Single channel rounds corners |
| [Dear ImGui](https://github.com/ocornut/imgui) (MIT) | Debug tools only. It starts a new draw per clip rectangle |

## 5. Asset pipeline, compression, and hot reloading

### Build this

One command-line cook tool turns sources into relocatable blobs, keyed by content hash. The game polls for new files, loads the new version beside the old one, and swaps a handle at the frame boundary. Gameplay is Lua, reloaded as text. The library reload described below is the later option for C code: a shared library that receives one host-owned block of state.

```c
#include <stdint.h>

typedef struct {
    uint32_t magic, type, version, total_size;
    uint64_t content_hash;
    uint32_t cpu_size, gpu_offset, gpu_size, pad;
} BlobHeader;
typedef int32_t Rel;                      // offset from this field's own address, 0 = null
static inline const void *rel_get(const Rel *r) { return *r ? (const char *)r + *r : 0; }

typedef struct {
    uint16_t x, y, w, h;
    int16_t  pivot_x, pivot_y;
    uint16_t hull_first;                  // first of up to 8 trimmed corners
    uint8_t  hull_count, page;
} SpriteRec;
typedef struct { uint32_t count; Rel sprites, name_hashes, debug_names; } AtlasBlob;

typedef struct {                          // start of the host-owned game memory
    uint32_t magic, api_version;
    uint64_t layout_hash;                 // over (name, type, offset, size) of every reachable field
    uint64_t size, capacity;              // address space reserved once, so the block never moves
} MemHeader;                              // game state follows: indices and enums, no pointers into the module

_Static_assert(sizeof(BlobHeader) == 40, "BlobHeader");
_Static_assert(sizeof(SpriteRec) == 16, "SpriteRec");
_Static_assert(sizeof(AtlasBlob) == 16, "AtlasBlob");
_Static_assert(sizeof(MemHeader) == 32, "MemHeader");
```

Self-relative offsets survive `memcpy` and memory mapping, so loading is read, validate, use.

**Cook key.** `H(cooker version, asset type, target, parameters, source bytes, hash of each discovered dependency)` maps to an output hash, and outputs are stored by that hash.

**Texture formats:**

| Content | Format | Bits per texel | Rule |
|---|---|---|---|
| Painted sprites and rooms | BC7 sRGB, premultiplied before encoding | 8 | 4-texel gutters, so no two sprites share a block |
| Masks, stamps, lamp layers | BC4 | 4 | |
| Coloured bounce light | BC6H | 8 | |
| Pixel art | R8 index plus palette | 8 | Same memory as BC7, lossless |
| MSDF atlas | RGBA8 linear | 32 | Try BC7 only after a glyph-sheet comparison |
| Mobile port only | ASTC | 0.89 to 8 | [Under 0.1% of Windows browsers expose it](https://web3dsurvey.com/webgpu/features/texture-compression-astc/platform/Windows) |

Palette indices cannot be filtered: a linear sampler would blend index 3 and index 9 into index 6. Fetch the four texels as integers, look each one up in the palette, then apply the `pixel_aa` weights to the colours.

In my test on synthetic 512x512 images (`textures/`), BC7 plus zstd stored pixel art in 52.5 KiB at 28.2 dB, while lossless RGBA8 plus zstd needed 38.7 KiB. For a painted sprite BC7 reached 47.7 dB and took 109.7 KiB against 260.7.

**Reload sequence at a frame boundary:**

1. The build writes `game.tmp`, then renames it atomically.
2. The host sees a new write time and drains all jobs.
3. Copy to a unique name such as `game_<n>`, in the same directory.
4. Check the image length. Without this, a truncated library killed the host with SIGBUS.
5. Load, check `api_version`, compare `layout_hash`.
6. Same hash: keep the bytes. Different hash: initialise a fresh block and copy fields that match by name, type and size.
7. Swap the function table. Keep old modules loaded until a full restart, since state may still point at their string literals.

Measured with `hot_reload/run.sh`, medians of 21 runs, Linux:

| Compiler | 39-line module | 11,000-line module |
|---|---|---|
| tcc | 4.3 ms | 13.3 ms |
| clang 18 -O0 | 65.7 ms | 571 ms |
| gcc 13 -O0 | 39.7 ms | 1,219 ms |

Copy, load and swap together stayed under 0.7 ms. Compile time is the whole budget.

**Targets:** code reload under 700 ms with clang and under 100 ms with tcc, a shader under 250 ms, a 1K texture under 500 ms.

**Against Unity and Godot.** The claim you can defend is "native code edits applied with full game state preserved, in under one second, measured on my machine". To claim more, build the same small game in all three, change one constant, and time file save to first changed frame over 20 runs. Repeat for a shader, a texture and a struct layout change.

### Sources in the build

#### Texture encoding

- **Source:** bc7enc_rdo, Rich Geldreich, 2020 to 2026, MIT or public domain. [Repository](https://github.com/richgel999/bc7enc_rdo).
- **Trick:** Encode normally, then rewrite each block to repeat bytes from recent blocks when the saved bits justify the added error. The project reports 10 to 50% smaller files after LZ compression.
- **Pitfalls:** Never apply this to an MSDF: one channel was off by up to 62 of 255 on my synthetic field. High settings show blocks on gradients. The current version failed to build on GCC 13 until I added `-DCMAKE_CXX_FLAGS="-include cstdint"`.
- **Verification test:** Decode each cooked atlas with the independent [bcdec](https://github.com/iOrange/bcdec) library. Painted art must exceed 40 dB and index textures must match exactly. No 4x4 block may hold texels of two sprites.

#### Animation compression

- **Source:** Animation Compression Library (ACL), Nicholas Frechette and contributors, 2017 to 2026, MIT. [Repository](https://github.com/nfrechette/acl), [algorithm](https://github.com/nfrechette/acl/blob/develop/docs/algorithm_uniformly_sampled.md).
- **Trick:** Sample uniformly, drop constant tracks, reduce range per clip and per short segment, then give each track the fewest bits that keep a virtual vertex 3 cm from the bone within 0.01 cm. All tracks for one moment sit together, so any seek costs the same. Version 2.2 reports [21:1 on 1.4 GB of motion capture](https://nfrechette.github.io/2026/12/12/acl_v2.2.0/).
- **Pitfalls:** Do not add it before you have real 3D characters. Until then use baked frames, or 30 Hz samples with 48-bit rotations. Mind the arithmetic on frames: 256x256 in BC7 is 64 KiB, so 8 directions of 60 frames are 30 MiB per character.
- **Verification test:** Error at a 3 cm shell stays under 0.01 cm. Forward and random seeks differ by under 20%. Two cooks give identical bytes.

**Why no wavelets here.** Frechette [shipped wavelet clips in Thief and advises simpler methods](https://nfrechette.github.io/2016/12/19/anim_compression_signal_processing/): decoding a block took 800 to 1,300 µs on a PS3 SPU against 30 to 200 µs for other techniques, and Haar in particular shows breaks between pairs. For faces, "Compressed Skinning for Facial Blendshapes" (Kavan et al., 2024, [arXiv](https://arxiv.org/abs/2406.11597)) replaces morph deltas with about 40 sparse bones and reports 5 to 7 times less memory.

#### Code reload

- **Source:** "DLL Hot Reloading in Theory and Practice" and "Little Machines Working Together (Part 2)", Niklas Gray, Our Machinery, 2017. [Mirror 1](https://ruby0x1.github.io/machinery_blog_archive/post/dll-hot-reloading-in-theory-and-practice), [mirror 2](https://ruby0x1.github.io/machinery_blog_archive/post/little-machines-working-together-part-2). The engine itself was [withdrawn in 2022](https://gamedeveloper.com/production/developer-our-machinery-is-ending-its-game-engine-and-asks-users-to-destroy-source-code). Also "Hot Reload Gameplay Code", Karl Zylinski, 2023: [post](https://zylinski.se/posts/hot-reload-gameplay-code/), [template](https://github.com/karl-zylinski/odin-raylib-hot-reload-game-template).
- **Trick:** Gray's modules expose structs of function pointers, and a reload overwrites them. Zylinski's host passes one memory pointer to each new module, which is simpler and is what this design copies.
- **Pitfalls:** On Windows the debugger locks the PDB file, so give every build a uniquely numbered one. Comparing only the state size is not enough: with two equal-sized fields swapped, my prototype would have read 7 gold instead of 100. The layout hash catches that.
- **Verification test:** Run `cd hot_reload && ./run.sh` and expect `ALL PASSED`: code-only change, swapped fields, inserted field, truncated file, dangling literal. Then reload the same code 1,000 times during a replay: memory stays bounded and the state hash is unchanged.

#### Game scripting in Lua

- **Source:** Lua 5.5.1, Roberto Ierusalimschy, Luiz Henrique de Figueiredo, Waldemar Celes, 2026, MIT. [Manual](https://www.lua.org/manual/5.5/manual.html), [repository](https://github.com/lua/lua). Supergiant ships Hades II with its [scripts readable as Lua files](https://gamesradar.com/games/hades/hades-2-developers-left-all-of-the-roguelikes-code-exposed-says-iconic-indie-dev-making-it-the-easiest-to-mod-game-ever).
- **Trick:** The game keeps everything it must remember in one table of whole numbers, strings, booleans and tables. The engine writes that table with sorted keys, which gives saving, hashing, undo and live reload from one routine. Declaring the allowed globals at the top of each file turns a misspelled name into a load error.
- **Pitfalls:** Plain Lua is not repeatable. `pairs` follows memory layout, `table.sort` can [take a random step from the clock](https://github.com/lua/lua/blob/v5.5.1/ltablib.c), and printing a table prints its address. A counter in a file-level `local` is lost on load. `pcall` can swallow an endless-loop guard; my first version had that bug and its own test hung. Coroutines cannot be saved, so waiting is a counter in `state`.
- **Verification test:** Run `script/run.sh`: 100,000 ticks give one hash under gcc at `-O0` and `-O2`, clang at `-O3` and the sanitizers. It also covers 50 save points, 10,000 reloads, 200,000 damaged saves, failed ticks and hidden state. Measured: 0.01 ms per tick for simple rules, 0.22 ms with 300 moving items, 0.03 ms to reload.

#### Content-addressed cooking

- **Source:** "Build Systems à la Carte", Andrey Mokhov, Neil Mitchell, Simon Peyton Jones, ICFP 2018. [PDF](https://www.microsoft.com/en-us/research/uploads/prod/2018/03/build-systems-a-la-carte.pdf).
- **Trick:** Store dependency hashes together with outputs. If a rebuilt output is byte-identical, dependents do not rebuild. Dependencies may be discovered during the build, which materials need.
- **Pitfalls:** Watcher events are hints. On Windows a [buffer overflow drops all events](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw) while the call still succeeds, so rescan and re-hash.
- **Verification test:** Two clean cooks are byte-identical. Touching a file without changing it cooks nothing. Load each blob at 16 random addresses. Fuzz truncated and bit-flipped blobs through the validator for 60 seconds under AddressSanitizer.

#### Shaders in Slang, a later upgrade

Start with `glslc -x hlsl` from the Vulkan SDK and ship SPIR-V only, using the Vulkan backend on every platform. Compiling both stages of a sprite shader took about 190 ms (measured), which meets the 250 ms target. Move to Slang when you need Metal or D3D12, or faster reloads.

- **Source:** Slang, Khronos, Apache-2.0 with LLVM exception. [Repository](https://github.com/shader-slang/slang).
- **Trick:** Keep a compiler session alive in the development build, compile on a file change, and ship offline SPIR-V. [SDL_shadercross](https://github.com/libsdl-org/SDL_shadercross/blob/45ffcfb83004651755c816c196666d0d7456ee63/README.txt) turns SPIR-V into D3D12 and Metal input. The two stages in `shaders/` compiled in 71 ms in a warm session (measured).
- **Pitfalls:** Building a pipeline during play causes hitches. List every pipeline in a manifest, create all at load, and fail the build above 64. Session creation costs about 200 ms once, so do it at startup.
- **Verification test:** Assert that no pipeline is created after loading. Swap a pipeline every frame for 10,000 frames under validation with zero messages. A broken shader must keep the old pipeline and print its error.

### Not in the build

| Source | Why it is not in the build |
|---|---|
| [Basis Universal](https://github.com/BinomialLLC/basis_universal) (Apache-2.0) | Large and fast-moving. Worth pinning if BC7 previews are slow or download size hurts |
| [meshoptimizer](https://github.com/zeux/meshoptimizer), [cgltf](https://github.com/jkuhlmann/cgltf) (MIT) | Use both in the cooker when the first mesh arrives; skip the codecs |
| [Neural texture compression](https://arxiv.org/abs/2305.17105), Vaidyanathan et al., 2023 | Its gain needs 9 to 10 correlated channels; sprites have 4 |
| [Live++](https://liveplusplus.tech/) (commercial) | For large C++ code bases |

## 6. Agentic-coding execution roadmap

### Order and stopping rule

**The first playable slice is module M9: one desk, one document, one stamp, one zoom lens.** It comes before lighting, GPU culling and lock-free jobs, because a desk scene has too few objects to need any of them. M10 to M13 start only when a screenshot or a profile from the slice asks for them.

**Stop and move to an existing engine or framework if any of these happens:**

- The slice is not playable by a date you write down before starting M0. I suggest eight working weeks. That is a judgement, not a sourced figure.
- Two weeks in a row go into engine modules with no change a player could see.
- The game turns out to need blend trees, navigation meshes, a general editor or a console launch. SDL's [console ports are separate forks under NDA](https://github.com/libsdl-org/SDL/blob/HEAD/docs/README-platforms.md).

Fallbacks, nearest first: raylib with the [DLL template](https://github.com/karl-zylinski/odin-raylib-hot-reload-game-template) from section 5, [Foster](https://github.com/FosterFramework/Foster) in C#, then Godot or Unity.

The evidence supports this caution. Billy Basso spent [about three years on a general 3D engine](https://gamedeveloper.com/design/why-animal-well-s-home-brewed-engine-was-key-to-its-success) and dropped it for the focused 2D one behind Animal Well, a game that took [about seven years](https://softwareengineeringdaily.com/wp-content/uploads/2024/05/SED1694-Animal-Well.txt). Tyler Glaiel estimates that [99% of games fit an existing engine](https://www.gamedeveloper.com/game-platforms/how-to-make-your-own-game-engine-and-why-).

### What agents need

[Anthropic's guidance](https://code.claude.com/docs/en/best-practices) is to give the agent a pass or fail check it can run. Instruction files are advice; hooks and tests are enforced. Concurrency deserves extra care: in the [CONCUR benchmark](https://arxiv.org/html/2603.03683v1) of textbook Java tasks, the best of 23 models solved 77% at the first attempt. That is why M12 needs three independent checkers.

### Module table

| Module | Depends on | Public contract | Exit gate the agent runs |
|---|---|---|---|
| M0 `check` | none | `./check fast`, `./check full` | Catches a planted include violation, memory bug and failing test |
| M1 `base` | M0 | `base.h`: arenas, pools, PCG32, FNV-1a, `parallel_for` (serial) | Pool fuzz, float digest equal across compilers |
| M2 `sim` | M1 | `sim.h`: init, step, hash, save, load | 100,000-tick replay hash equal; save-load x 200 seeds |
| M3 `platform` | M1, M2 | `plat.h`: window, input, clock, file thread, audio; null backend | Same replay under null and SDL3 backends |
| M4 `script` | M2, M3 | `qge_script.h`, `kit/api/qge.lua` | All 12 script test groups pass; hidden state is detected in `samples/switchboard/` |
| M5 `gpu` | M3 | `gpu.h`: thin RHI; null, SDL3 and offscreen backends | Triangle hash on lavapipe, zero validation messages |
| M6 `draw2d` | M5 | `draw2d.h`: `Inst`, `Xform`, `Clip` | PSNR over 45 dB against the CPU raster; 10,000 instances under 0.5 ms |
| M7 `text` | M6 | `text.h`: shape, layout, atlas, lens curves | Coverage limits from section 4 |
| M8 `assets` | M2, M5, M7 | `cook` tool, `asset.h`: blobs, handles, watcher | Identical double cook; 60 s fuzz clean |
| M9 `slice` | M2 to M8 | none, this is the game | 30-minute replay without divergence; p99 CPU work and p99 GPU work each under 12 ms on Deck |
| M10 `world` | M9 | `world.h`: `SpriteInst`, rooms, depth | Object-ID agreement over 99.5% |
| M11 `light` | M10 | `light.h`: lamps, cascades, tiles | GPU error within 2 points of `rc_ref`; cascade target 2 ms on Deck |
| M12 `jobs` | M9 and a profile | same `parallel_for`, now threaded | TSan, stress and Relacy pass; hash equal for 1 to 16 workers |
| M13 `cull` | M10 and a profile | compute path behind a flag | IDs identical to the CPU list and lower frame time |

`engine_tests`, `check` and the filters below are names this plan defines. Each module lives in `src/<name>/` with `<name>.h`, `<name>.c`, `<name>_test.c` and, where timing matters, `<name>_bench.c`. An agent may edit only that directory unless a spec says otherwise.

### Module specs

**M0 `check`.** May touch `check`, `tools/`, CI files. `check fast` builds, runs unit tests and one replay hash in under 10 seconds. `check full` adds AddressSanitizer, UndefinedBehaviorSanitizer, lavapipe image tests and 60 seconds of fuzzing per parser. An include linter fails on any `#include` outside the "Depends on" column.
- Test: `./check selftest` plants three faults and must report each one.
- Do not build yet: custom build systems.

**M1 `base`.** Uses the structs from section 1.
- Test: `./build/engine_tests --filter=base`. One million random pool operations match a reference map. Digests of `eng_sinf` and `eng_cosf` over all 2^32 inputs match on gcc and clang at `-O0` and `-O3`.
- Do not build yet: threads, a string library, containers nobody calls.

**M2 `sim`.** The state holds integers and explicit random generators, one stream per system. It may not read clocks, files, pointers or thread IDs. Hash an explicit field list, because padding bytes differ between builds.

```c
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SIM_HZ = 60, SIM_MAX_STEPS_PER_FRAME = 5 };
typedef struct { uint64_t state, inc; } Pcg32;
typedef struct {
    uint32_t tick;
    int16_t  cursor_x, cursor_y;      // in 1/16 canvas units, never window pixels
    uint16_t buttons, keys;
    uint32_t text;                    // one Unicode code point, 0 = none
} InputFrame;
_Static_assert(sizeof(InputFrame) == 16, "one minute of input is 57,600 bytes");

typedef struct SimState SimState;
size_t   sim_size(void);
void     sim_init(SimState *s, uint64_t seed);
void     sim_step(SimState *s, const InputFrame *in);          // exactly 1/60 s
uint64_t sim_hash(const SimState *s);
size_t   sim_save(const SimState *s, void *dst, size_t cap);
bool     sim_load(SimState *s, const void *src, size_t len);   // false on any malformed input
```

- Test: `./build/engine_tests --filter=replay` compares the per-tick hash with a golden file. `--filter=saveload --iters=200` saves at a random tick, loads in a fresh process and runs both for 600 ticks. `--filter=timestep` feeds the same log at 30, 60, 90 and 144 Hz with jitter and one 2-second stall. The loop follows ["Fix Your Timestep!"](https://gafferongames.com/post/fix_your_timestep/) (Glenn Fiedler, 2004). The save-load test targets the two root causes in [Factorio's desync post](https://factorio.com/blog/post/fff-340): container order and caches recomputed on load.
- Do not build yet: rollback, networking, scripting.

**M3 `platform`.** SDL3 window, input and gamepad; one file thread; audio through [miniaudio](https://github.com/mackron/miniaudio) compiled in its own file.
- Test: `--filter=platform` replays one log under the null and SDL3 backends with equal hashes. An offline mix to WAV has a stable hash. The audio callback allocates nothing.
- Do not build yet: your own mixer.

**M4 `script`.** Start from `script/`. The full spec is in the PRD.
- Test: `script/run.sh`, then `--filter=script` with a replay of `samples/switchboard/` saved and reloaded every 100 ticks.
- Do not build yet: coroutines, player mods, live reload of C code.

**M5 `gpu`.** The header stays this small. No SDL or Vulkan type may appear in it.

```c
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { uint32_t id; } GpuBuffer;
typedef struct { uint32_t id; } GpuTexture;
typedef struct { uint32_t id; } GpuPipeline;
typedef enum { GPU_NULL, GPU_SDL3, GPU_OFFSCREEN } GpuBackend;
typedef struct { GpuTexture color[3], depth; float clear[4]; uint32_t flags; } GpuPass;
typedef struct { GpuPipeline pipe; GpuBuffer buffers[6]; GpuTexture textures[6]; uint32_t index_count, instance_count; } GpuDraw;

bool        gpu_init(GpuBackend backend, void *window);
GpuBuffer   gpu_buffer(size_t bytes, uint32_t usage, const char *name);
GpuTexture  gpu_texture_array(uint32_t w, uint32_t h, uint32_t layers, uint32_t format, const char *name);
GpuPipeline gpu_pipeline(const char *manifest_name);       // load time only
void        gpu_upload(GpuBuffer dst, size_t offset, const void *src, size_t bytes);
void        gpu_begin(void);
void        gpu_pass_begin(const GpuPass *pass);
void        gpu_draw(const GpuDraw *draw, const void *constants, size_t bytes);
void        gpu_pass_end(void);
void        gpu_dispatch(const GpuDraw *bindings, const void *constants, size_t bytes, const uint32_t groups[3]);
void        gpu_end(void);
bool        gpu_readback(GpuTexture src, void *dst, size_t bytes);  // tests only
uint32_t    gpu_timings(const char **names, float *ms, uint32_t cap); // 0 when timestamps are missing
```

- Test: `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_VALIDATION_VALIDATE_SYNC=1 ./build/engine_tests --filter=gpu`. Set `VK_KHRONOS_VALIDATION_VALIDATE_SYNC=1` as well, the name SDL's own source uses. Exact hash for a clear and a triangle, zero validation messages. Those messages go to the program's output and not to SDL's log, so the script must search the output for `VUID` and `SYNC-HAZARD`. `gpu_smoke/run.sh` shows how, with a planted bug to prove the search works. The null backend's call log matches its golden text.
- Do not build yet: render graph, bindless path, second real backend.

**M6 `draw2d`.** Structs from section 4. Write the CPU reference raster first.
- Test: `--filter=draw2d`. Rounded boxes stay within 0.06 of 32x32 supersampling. A paper at 0, 10, 45 and 90 degrees with three nested clips leaks no pixel past the clip edge plus 1. Swapping two overlapping instances changes the image. A frame uses at most 2 UI draws. `draw2d_bench` stays under 0.5 ms for 10,000 instances.
- Do not build yet: tile binning, blur, a layout engine.

**M7 `text`.** Atlas and shaping first, lens second.
- Test: the coverage command from section 4, a hash of glyph instances (glyph, position, atlas rectangle) at 1280x720, 1280x800, 1920x1080 and 3840x2160, and a pseudo-locale with 40% longer strings, Cyrillic and Japanese that must not overflow.
- Do not build yet: rich text editing, font fallback chains, right-to-left layout unless you ship it.

**M8 `assets`.** Includes the shader swap from section 5. C++ is allowed inside `tools/cook/`, plus one Slang wrapper if you adopt Slang.
- Test: `./check cook_twice` compares output trees byte by byte. `./fuzz_blob -max_total_time=60 corpus/` is clean. `--filter=watch` writes 10,000 files and compares the watcher with a full rescan.
- Do not build yet: asset database, thumbnails, streaming.

**M9 `slice`.** May touch `samples/switchboard/` only; engine gaps become issues.
- Test: `--filter=slice_replay` runs a recorded 30-minute session with no divergence. A stamp keeps its document position at 1x and 32x zoom, and a save, reload and redraw gives the same image hash. On real hardware, collect 2,000 frames after warm-up and report p50, p95, p99 and maximum for CPU work and GPU work separately, without the vsync wait. A 60 Hz frame is 16.6 ms, so the 12 ms limit leaves room for a clock drop.
- Do not build yet: anything from M10 to M13.

**M10 `world`.** Structs from section 2, CPU sort.
- Test: `--filter=world` runs the mesh against impostor comparison and the capsule walk.
- Do not build yet: GPU culling, order-independent transparency, occlusion.

**M11 `light`.** Order: baked lamps, distance field, cascades, hero lights. Stop as soon as the picture is good enough.
- Test: the `rc_ref` command from section 3, then `--filter=light`. The sum of single-lamp bakes matches the joint bake within 1e-4 before compression, with at least 40 dB after.
- Do not build yet: holographic cascades, 3D probes, wavelets.

**M12 `jobs`.** Replace the body of `parallel_for`, and nothing else.
- Test: the four commands from section 1, then `--filter=replay --workers=1..16` with equal hashes. Targets: 1,000 empty jobs under 0.25 ms at p99 on a 4-core desktop, and a median real job of at least 2,000 cycles.
- Do not build yet: fibers, priorities, job graphs.

**M13 `cull`.** Three dispatches from section 2.
- Test: ID lists equal to the CPU path at all listed sizes, and an A/B run on the floor tier that decides whether the code stays.

### Image and timing gates

- **Same software driver:** compare exact hashes, with the Mesa version pinned. A missing golden image is a failure, and only a person runs `--bless`.
- **Different real GPUs:** use ["FLIP: A Difference Evaluator for Alternating Images"](https://github.com/NVlabs/flip) (Andersson et al., 2020, BSD-3-Clause), and check the maximum as well as the mean. Erasing part of one glyph on a 1280x800 page gave a mean of 0.000028 and a maximum of 0.550 (measured), so a mean-only gate passes a broken letter.
- **Timing:** only on the Deck and floor machines. Until SDL 3.6 ships, build development binaries against a pinned commit for per-pass timestamps, or use [PresentMon](https://github.com/GameTechDev/PresentMon) on Windows for whole frames.

### Rules file for the agent

The rules are in `AGENTS.md`, next to the PRD. By default Claude Code [reads that file only when no `CLAUDE.md` exists](https://code.claude.com/docs/en/memory), so import it if you add one.

Enforce the important lines as well. In Claude Code, a `Stop` hook that runs `./check fast` and exits with code 2 sends the agent back to work, and a `PreToolUse` hook can block edits to `goldens/`.

### Prompts

`START_HERE.md` has the first prompt, the per-module prompt and the review prompt. Use a fresh session per module, and a second session that did not write the code to review it for correctness only.

## What is still unverified

- **No GPU timing in this report is mine.** Every GPU budget needs a run on a Deck and an Intel laptop.
- **SDL3 GPU beyond a small test.** `gpu_smoke/` renders on lavapipe with SDL 3.4.22: 1,000 overlapping half-transparent quads in one draw match a CPU reference within 1 of 255, and 100 repeats are identical. Larger features, compute and real drivers are untested, and I found no sign that SDL's own CI covers GPU rendering.
- **Windows.** The job system, arenas and reload prototypes ran on Linux only. PDB locks, commit behaviour and MSVC's support for C11 atomics need testing.
- **ARM.** The deque was never run on it, and the model check covered 3 items and 2 thieves.
- **Blend order inside one draw on D3D12 and Metal.** I confirmed the guarantee only in the Vulkan specification. The overlapping-instance test in M6 checks it.
- **UIPainter's internals.** Open the slides yourself.
- **id Tech 7 and 8 job scheduling** beyond the quoted tweets.
- **Ground-plane cascades** in an isometric game, including how acceptable the lost height looks.
- **BC7 on a real MSDF atlas.** My test image was synthetic.
- **The 5x factor** between a GTX 1060 and an integrated GPU in the lens estimate.
- **Whether Cursor and OpenCode** read `AGENTS.md` the way Claude Code does.
