# Asset policy (rule #1)

**Nothing from any game is ever stored in this repository.** Chiev VI is built on the user's machine
from source, and runs against a copy of the title the user supplies. The same rule applies to any other
proprietary material.

## What may never be committed

- The game's own files:
  - executables;
  - archives and packages;
  - textures, models, audio and video.
- Material taken from the game:
  - code bytes, disassembly or decompiled code;
  - screenshots, captured frames or recordings;
  - saves.
- Logs that contain the title's data.
- Material from a console SDK: headers, documentation text, samples or libraries.
- Anything that bypasses DRM, anti-cheat or online protections.

## Where these things live instead

On the user's own machine, outside the repository: the game folder, `shvi\` next to it (logs, settings,
favourites, outfits), and any captures.

## Tests

Tests use data written by hand, or data the test makes itself. A test never uses bytes taken from a game.

## When in doubt

Leave it out. If you are not sure whether something counts as game material, ask in an issue and
describe it in your own words, without attaching it.
