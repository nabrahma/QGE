# Review of steps 4 and 5 of 013, and of the commands of 017, 2026-12-26

By somebody who did not build it, at 21a33b7. Repaired in 3e0266d.

| # | Fault | Now | Test |
|---|---|---|---|
| 1 | The number of a file request and the number of an image shared 32 bits. After 512 uses of one place (half an hour of making a game) no change of an image was seen, and requests were never given back | two numbers | `desk_pictures_are_seen_after_many_requests` |
| 2 | One long thin image, such as 5,000 x 16, took all images away | it is made smaller until it fits. One that cannot get smaller stays out alone, and the log names it | `desk_pictures_long_thin_ones` |
| 3 | `qge cook` writes several images. The second one, as large as before and written just after everything was loaded because of the first, was never seen | the time of a file is read before the file | `desk_pictures_see_the_second_of_two` |
| 4 | `play --seeds 20 --show state.ending` ended with the first game that had no ending | `nil` for that game. A mistake only when no game has it | `agent_says_when_and_how_often` |
| 5 | `--seeds` with a recording played the same game again and again | refused, with the reason | the same |
| 6 | `state --changes` compared what it prints, which is only the start of a long text | compares all of it | the same |
| 7 | `./check agent` passed with pages broken | it looks at both sides of the passport, at the stamp on its page and not on the other, at the second picture of a sheet and at a photo turned around | `./check agent` |
| 8 | `qge check` did not know the images in `qge.set_picture`, though the report said so | it does, when the name stands there in quotes | `agent_checks_documents` |
| 9 | `qge.text_size` said 0, 0 after some thousand other texts in one picture | the cache is emptied and it is measured | `desk_session_breaks_long_lines` |
| 10 | A paper keeps what the game wrote under 16 bits of the name. Two names of one document could be the same there | such a document is refused, with both names. One pair in 65,536 | `doc_names_that_look_the_same` |
| 11 | Small: `--show a, b` with a space; seeds above 32 bits in the names of recordings; `draw_image` with more columns than the image has pixels drew nothing and said nothing | as one expects; a pink box and a line in the log | `agent_says_when_and_how_often`, `desk_pictures_cut_anew_have_pixels` |

New in a contract: `plat_file_time` in `src/platform/platform.h`, `doc_key` in `src/script/qge_script.h`.
