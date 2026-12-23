# M22 ship: one file (the first part)

`build/qge` is the whole of QGE. Copied alone into an empty folder it finds its fonts, shaders, sounds, templates and help. Export of games is order 012.

## The pack

Behind the program stand the files it needs, and at the very end a trailer that says how many bytes that is (`src/platform/pack.h`). The build does it in two
steps: `build/bare/qge` is what the linker made, `cook pack` writes `build/qge.pack`, and `cook join` puts them together.
`cook unpack <program> <folder>` shows what is inside. `build/pack.list` says what goes in, one line per file. CMake writes it when a file comes, goes or gets another name.

| In the pack | From |
|---|---|
| `shaders/*.spv` | `build/shaders`, without `test_*` |
| `assets/fonts`, `assets/sounds` | `build/assets` |
| `templates/empty`, `templates/desk` | `templates/`, and `game/` |
| `api/qge.lua` | `api/` |

**Reading.** Nobody has to know about it. Every function of `platform.h` that reads (`plat_read_file`, `plat_file_size`, `plat_list_files`, `plat_list_folder`,
`plat_is_folder`, `plat_copy_file` as its source, and the file thread) looks at the disk first. If nothing is there and the path is below
`plat_exe_folder()`, it looks into the pack. `pack:/name` is short for the same place. A folder shows both.

**Live reload.** A packed file has the time 0 and never changes, so the watcher looks at it once and is done. When somebody puts a file next to the program, that
one takes over, and when it goes away the packed one is back.

**While a game runs** nothing is allocated: the program file is mapped into memory at the start, and files are unpacked straight into the buffer of whoever asked.

## The codec

Blocks of 64 KiB. Each can be stored as differences to the byte some places before (the writer tries 17 distances, that is what makes pictures small), then
matches with everything before, then Huffman codes of at most 12 bits. The reader is about 100 lines and checks every step. Measured on 2026-12-23:

| | Bytes | Reading all of it |
|---|---|---|
| As they are | 29.8 MB | |
| zlib, level 9 | 8.9 MB | |
| **Ours** | **5.7 MB** | 66 ms |
| lzma | 5.2 MB | |

## Traps

- **The program runs while the build replaces it.** Windows does not allow to overwrite it, but to rename it. `cook join` writes `qge.exe.new`, gives the old one the
  name `qge.exe.old0` and the new one its place. The next build removes the old one. A file is complete from the moment it has its name.
- On Linux `/proc/self/exe` says `qge (deleted)` after that. `plat_exe_path` takes the remark off, so the editor starts the new program.
- **The runtimes are inside**: `/MT` on Windows, `-static-libgcc -static-libstdc++` on Linux. SDL must be built the same way, so there are two of it on Windows:
  `SDL-<commit>-win32-static`, and without `-static` for the sanitizer build, which insists on the DLL.
- The manifest (`tools/cook/qge.manifest`) makes UTF-8 the code page of the program. Without it, a project in a folder called `日本` could not be opened from the command line.
- Two builds of the same code are equal byte for byte. `/Brepro` keeps the time out of the file. `./check portable` tests it.
- Data behind a program is what Godot does too. A signature would have to be made with the pack in place, and it would then stand behind the trailer: order 012 has to look at that.
- The clang variants and the sanitizer build of `./check` take `build/cook` instead of building it again (`QGE_COOK`), and have no program of their own. It would be the
  same one, and `selftest` on Linux makes all of them three times within a limit. gcc builds everything itself.
- **A file that goes away changes no time**, so a build does not notice it. That is what `pack.list` and `assets.list` are for. A `.spv` whose shader is gone stays in `build/shaders`,
  but only shaders with a source are in the list. `selftest` renames and deletes files in a copy and looks into the next program.
- `qge.pack` is made again when `pack.list`, a file in it or `pack.c` changes, not for every change of `cook`: squeezing takes about a second.

## `./check portable`

Lists the libraries that the program asks the system for, copies it alone into an empty folder, imports a sample project there, plays it for 120 ticks and
its own templates too, compares state and picture with the build folder, compares all templates and the help inside with the project (and shows that a program without one of
them fails), replaces the program while it runs, and builds it again to the same bytes.
`qge run <folder> --ticks <n>` is what it uses to play without a window: one line with the hash of the state and of the last picture.
