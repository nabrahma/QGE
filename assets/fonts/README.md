# Fonts

`noto-sans.ttf` is Noto Sans Regular, version 2.015, static and unhinted, under the SIL Open Font License 1.1 (`OFL.txt`).

- Release: https://github.com/notofonts/latin-greek-cyrillic/releases/tag/NotoSans-v2.015
- File in `NotoSans-v2.015.zip`: `NotoSans/unhinted/ttf/NotoSans-Regular.ttf`, unchanged
- SHA-256: `f3961a9cde016d41a4879aecda1474d3a36d6bf54fa0e4643de029cc2248b0e8`

`tools/cook/font.cpp` lists the characters that are cooked. The game never opens the `.ttf` itself.

| File | From | Changed? | SHA-256 |
|---|---|---|---|
| `noto-sans-semibold.ttf` | `fonts/NotoSans/unhinted/ttf/NotoSans-SemiBold.ttf` in notofonts.github.io | no | `a7af8d4a11e8e49fea9a19786a6469210b512cd4061413e8036bdd2425722795` |
| `jetbrains-mono.ttf` | `fonts/ttf/JetBrainsMonoNL-Regular.ttf` at `v2.304` | no | `fb3b2575d7b0657359707993288f12a7360344d39387bb26050e276d61f6bd2a` |
| `lucide.ttf` | `lucide-font-1.95.0.zip` | 98 icons cut out by `tools/cook/make_icons.py` | |
