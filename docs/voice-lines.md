# Her lines

What she says by herself in the manor (ADR-0236), for its owner to record or generate. Each line is one file, mono or stereo WAV, dry: `assets/Manor/Sounds/Voice/<name>.wav`. A file that is there is said, with its subtitle; nothing else is to be done. The numbers of a subject start at 1 and have no gap. Then `python scripts/make_lips.py assets/Manor/Sounds/Voice/<name>.wav` makes her lips, beside it (ADR-0245): English only. To change what a line says, change its text too: `subtitle.<name>` in `assets/Manor/Text/en.json` and `fr.json`.

**The voice**, as a description for a generator: *woman, early thirties, low and slightly husky, tired, controlled, neutral British accent, close microphone, no reverb*. One voice for every line. Low stability; three to five takes of each, and the best kept. Check that the plan allows commercial use.

**Loudness:** about -26 LUFS, as the breaths are quieter and the wounds louder.

| File | How | Line |
|---|---|---|
| `slam_1` | startled, under her breath | Who's there? |
| `slam_2` | startled, under her breath | Just a draught. Just a draught. |
| `slam_3` | startled, under her breath | That door was open. |
| `slam_4` | startled, under her breath | Stop that. Please. |
| `hears_1` | whispered | Something's moving. |
| `hears_2` | whispered | Don't move. Listen. |
| `hears_3` | whispered | It's close. |
| `hears_4` | whispered | Quiet now. |
| `hears_5` | whispered | It hasn't seen me. |
| `hears_6` | whispered | There's one in there. |
| `last_magazine_1` | flat, to herself | Last one. |
| `last_magazine_2` | flat, to herself | That's all I have left. |
| `last_magazine_3` | flat, to herself | Make them count. |
| `hurt_low_1` | in pain, short of breath | I'm bleeding. |
| `hurt_low_2` | in pain, short of breath | Stay up. Stay up. |
| `hurt_low_3` | in pain, short of breath | I can't take much more. |
| `hurt_low_4` | in pain, short of breath | Something for this... anything. |
| `locked_1` | low, dry | Locked. |
| `locked_2` | low, dry | Somebody has the key. |
| `locked_3` | low, dry | Of course it is. |
| `locked_4` | low, dry | Not without the key. |
| `house_1` | low, shaken | I saw that. |
| `house_2` | low, shaken | That wasn't like this before. |
| `house_3` | low, shaken | It's an old house. That's all. |
| `house_4` | low, shaken | What do you want? |
| `house_5` | low, shaken | No. No, no. |
| `house_6` | low, shaken | It knows I'm here. |
| `house_7` | low, shaken | I'm not alone up here. |
| `house_8` | low, shaken | Keep moving. |
| `silence_1` | low, slow | It's too quiet. |
| `silence_2` | low, slow | Agnès... where are you? |
| `silence_3` | low, slow | Nobody lights that many candles for no one. |
| `silence_4` | low, slow | Say something. Anything. |
