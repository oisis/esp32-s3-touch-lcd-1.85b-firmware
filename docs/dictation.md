# Dictation

[Back to the README](../README.md)

> This is new and not in a release yet. It has not been tested on a board.

<img src="images/dictation.png" width="180" alt="Dictation"> <img src="images/dictation-done.png" width="180" alt="Finished recording">

Press BOOT twice quickly to record a command for a local AI. The AI is not part of the
firmware yet, so for now the board only records up to 30 seconds and lets you play the
recording back. Press BOOT or tap the screen to finish.

The recording stays in RAM. It is not saved or sent anywhere, and it is wiped when you leave the
screen. Music stops when dictation opens; start it again yourself afterwards.

## For developers

`local_ai_process()` in `components/Assistant/local_ai.cpp` gets each finished recording: mono
16-bit samples at 16 kHz. It is empty now, and a local AI connects there.
