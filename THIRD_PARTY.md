# Third-party code

Everything QGE uses that was written elsewhere. PRD section 4 is the list of what may be added.

| Library | Source | Commit | Licence | Used by |
|---|---|---|---|---|
| Lua 5.5.1 | https://github.com/lua/lua | `7579fc9d7ed90240487251dfb69168f8e64e9294` (tag `v5.5.1`) | MIT, text at the end of `lua.h` | `src/script`. Downloaded to `.deps/lua` |
| SDL 3.4.22 | https://github.com/libsdl-org/SDL | `4efb4a0d95e8187a77f2574d197e6843e483c5bf` (tag `release-3.4.22`) | zlib, `LICENSE.txt` | `src/platform`, `src/gpu`. Downloaded to `.deps/SDL` and built once |
| msdfgen (core) | https://github.com/Chlumsky/msdfgen | `32bd963d1377f107805ca7ab2b729ca54e0285fb` | MIT, `LICENSE.txt` | `tools/cook`. Downloaded to `.deps/msdfgen` |
| miniaudio 0.11.26 | https://github.com/mackron/miniaudio | `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6` | public domain or MIT-0, `third_party/miniaudio/LICENSE` | `src/platform`, drives the speakers |
| stb_truetype, stb_rect_pack, stb_image, stb_vorbis | https://github.com/nothings/stb | `21866938dc8288aec83f31bb02e655a0d3847cd7` | MIT or public domain, `third_party/stb/LICENSE` | `tools/cook`; stb_truetype also in the tests of `src/text` |
| kb_text_shape | https://github.com/JimmyLefevre/kb | `bb4b226e3343f13e3043f3291193f180d54c5c76` | zlib, `third_party/kb/LICENSE` | `src/text`, line breaking and shaping |
| Slug reference shaders | https://github.com/EricLengyel/Slug | `e8c5f6dfdf04c7d855cd4a6d00325a96e72e701d` | MIT, text in `shaders/slug.hlsli` | Ported to `shaders/slug.hlsli` and `src/text/outline.c` |
| Noto Sans Regular 2.015 | https://github.com/notofonts/latin-greek-cyrillic | release `NotoSans-v2.015` | SIL OFL 1.1, `assets/fonts/OFL.txt` | The game's font |
| Noto Sans CJK Regular 2.004 | https://github.com/notofonts/noto-cjk | Debian `fonts-noto-cjk` 1:20230817+repack1-3 | SIL OFL 1.1, `assets/letters/OFL.txt` | Chinese and Japanese, cut and converted by `tools/make_letters.py` |
| Noto Sans SemiBold 2.015 | https://github.com/notofonts/notofonts.github.io | as above | SIL OFL 1.1, `assets/fonts/OFL.txt` | Titles in the editor |
| JetBrains Mono NL Regular 2.304 | https://github.com/JetBrains/JetBrainsMono | tag `v2.304` | SIL OFL 1.1, `assets/fonts/OFL-jetbrains-mono.txt` | Code in the editor |
| Lucide 1.95.0 | https://github.com/lucide-icons/lucide | tag `1.95.0` | ISC, `assets/fonts/LICENSE-lucide.txt` | Icons of the editor, cut out by `tools/cook/make_icons.py` |
| cgltf 1.15 | https://github.com/jkuhlmann/cgltf | tag `v1.15`, `360db1a95480fe102ae9c69b27c5d101167ff5ba` | MIT, `third_party/cgltf/LICENSE` | `tools/cook`, reads `.glb` models |

`tools/cook` is part of `qge`, so the program contains everything in this list. Their licences ask for their notices to come with whatever is given to
others, also with an exported game. `licences.txt` has them all, made by `tools/make_licences.py`: whoever adds a line here adds one there.
