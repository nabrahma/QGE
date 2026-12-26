# Chinese and Japanese letters

`cjk.ttc` holds 12,680 characters in the forms of simplified Chinese, Japanese and traditional Chinese: three fonts that share their outlines. It is Noto Sans CJK
Regular 2.004 under the SIL Open Font License 1.1 (`OFL.txt`), changed: fewer characters, quadratic curves, no hints, and a long dash that reaches from edge to edge.

- Release: https://github.com/notofonts/noto-cjk, as packed by Debian and Ubuntu in `fonts-noto-cjk` 1:20230817+repack1-3 (`NotoSansCJK-Regular.ttc`)
- Which characters: `tools/make_letters.py` says it, and makes the file. It gives the same bytes every time

`qge cook` takes out of it what the files of a game contain (`tools/cook/letters.cpp`). A finished game never has this file, only those letters.
Korean is not in it.
