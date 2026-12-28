# Music and Sound

The **music and sound** of Conker's Bad Fur Day take up a large part of its 64 MB cartridge. The game has full recorded speech, which is rare on the
Nintendo 64.

## People

| Work | Name in the credits |
| --- | --- |
| Music and sound design | Robin Beanland |
| Audio software | Mike Currington |
| Voices | Chris Seavor, Louise Ridgeway |
| "Chucky Poo's Lament", words and music | Robin Beanland |
| "Chucky Poo's Lament", performed by | Chris Marlow |
| "Funeral of Queen Mary" | Henry Purcell, arranged by Robin Beanland |
| "La Marseillaise" | Claude-Joseph Rouget de Lisle |

"Chucky Poo's Lament" is the song of the [Great Mighty Poo](Great-Mighty-Poo.md). Sources differ on who wrote it. The credits name Beanland alone.[^cred] Wikipedia
says that Seavor and Beanland wrote it together.[^wp]

## Interactive music

Music often follows the action. In the lobby gunfight of [Heist](Heist.md), shooting fades one set of instruments into another.[^wp] To get 32 channels the
composer ran two MIDI files in step with each other.[^wp]

## Speech

Speech is stored as MP3, at 22,050 Hz in mono, mostly at 24 kbit/s. Lip-sync records sit between the MP3 frames.[^au] The game credits the Miles
Sound System by RAD Game Tools and MP3 technology from Fraunhofer and Thomson.[^text]

| Content | ECTS | Debug | Retail |
| --- | --- | --- | --- |
| Speech files | 377 | 450 | 453 |
| Sound effects | 1,572 | 1,758 | 1,762 |
| Instruments | 166 | 169 | 169 |
| Music sequences | 84 | 146 | 149 |

Of the 377 speech files in the ECTS build, 286 are the same in retail, 84 were replaced and 7 removed.[^au]

## Options

The options screen offers mono, stereo, surround and headphones.[^text] The game supports Dolby Surround. The support for MP3, reverb and surround was
written for the console's own sound processor by one of Rare's programmers.[^wp]

## Unused audio

Retail has 39 speech files that nothing traced so far refers to. Four cutscenes ask for speech slots that are empty in retail but filled in the
ECTS build. See [Unused Content](Unused-Content.md).

## Reception

The game won the BAFTA Interactive award for sound in 2001.[^wp]

## References

[^cred]: Credits text in the US build, `credits` in the extracted menu text.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.
[^au]: [Audio](../../docs/audio.md) in this repository.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).

Categories: Audio and text, Game contents
