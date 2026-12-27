Sessions that a person played. `./check slice` replays each one and fails if the game state differs anywhere.

To add one, play a while and put the recording next to a copy of the scripts it was made with, because other rules are another game:

    xcopy /E /I samples\switchboard tests\replays\first-shift
    build\qge run samples\switchboard --record tests/replays/first-shift/session.replay

The recording is written when you close the window. A deliberate change of the rules in `src/desk/`, `src/session/` or of what a save holds makes old
recordings differ. Then a person decides whether the change was wanted, and records again.
