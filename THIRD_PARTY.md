# Third-party code

Everything QGE uses that was written elsewhere. PRD section 4 is the list of what may be added.

| Library | Source | Commit | Licence | Used by |
|---|---|---|---|---|
| Lua 5.5.1 | https://github.com/lua/lua | `7579fc9d7ed90240487251dfb69168f8e64e9294` (tag `v5.5.1`) | MIT, text at the end of `lua.h` | `./check rules`, which downloads it to `.deps/lua` and refuses any other commit |
