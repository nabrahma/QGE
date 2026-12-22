# Status

**Active module:** M0 `check`
**M9a must be playable by:** (write a date before starting)
**Baseline machine:** AMD Ryzen 7 6800HS, NVIDIA RTX 3060 Laptop (and the built-in Radeon), 16 GB, Windows 11

| Module | State | Gate last run | Notes |
|---|---|---|---|
| M0 check | built, waiting for your review | 2026-12-22 | `selftest`, `fast`, `rules` green on Windows (clang 23.1.7); those and `full` green in WSL2 (clang 18.1.3, gcc 13.3) |
| M1 base | waiting | | |
| M2 sim | waiting | | |
| M3 platform | waiting | | |
| M4 script | waiting | | |
| M5 gpu | waiting | | |
| M6 draw2d | waiting | | |
| M7 text | waiting | | |
| M8 assets | waiting | | |
| M9a toy | waiting | | |
| M9b shift | waiting | | |

## Questions for the person

1. **By what date must M9a be playable?** Write it at the top before M1 starts (PRD section 10). Eight working weeks from 22 December 2026 is 16 February 2027.

## Decisions made while building

**M0**

- Headers of ours are included from `src/`: `#include "base/base.h"`. The linter reads the module from the folder name.
- A module's public header is `<name>.h`, and `qge_script.h` for `script`. Other headers are private to their module. The blueprint also says `plat.h` and `asset.h`; the PRD wins, so they are `platform.h` and `assets.h`.
- "Depends on" is read literally. `draw2d` may include `gpu.h` but not `platform.h`.
- The linter also refuses `stdio.h`, `stdlib.h`, `threads.h` and `time.h` in `src/sim/` and `src/desk/`, except in their tests (R1).
- Lua is downloaded at the pinned commit into `.deps/`, not copied into the repository.
- A parser gets its 60 s of fuzzing by adding `src/<module>/<name>_fuzz.c`. Seeds go in `tests/corpus/<name>/`.
- `./check full` fails as soon as `src/gpu/` exists, until M5 adds the lavapipe image tests to it.
