# Regional Differences

Conker's Bad Fur Day has two retail versions, one for North America and one for Europe. The **regional differences** between them are small. Text, speech and
tasks are the same.

| | US | EU |
| --- | --- | --- |
| Built | Dec 19 2000 09:57:42 | Jan 31 2001 13:29:42 |
| Header code | `NFUE` | `NFUP` |
| Release[^wp] | March 5, 2001 | April 6, 2001 |
| Publisher[^wp] | Nintendo | THQ |
| Functions in the game code | 5,952 | 5,954 |
| Size of game code | 2,072,880 bytes | 2,074,912 bytes |

Nintendo of Europe chose not to publish the game itself, so THQ took it on.[^wp]

## What is the same

- All dialogue, menu text and help text. The European version is in English only, although both versions have empty places for four other languages.
- All task names and [cheat](Cheats.md) phrases, including the ones that cannot be entered.
- Every texture in the US version is also in the EU version.

## What is different

**Two button icons.** The EU version has two more textures, 2226 and 2227. They are yellow C-down and C-up buttons of 16 by 16 pixels. The left and right
buttons just before them are in both versions. Every later texture number is two higher than in the US version.

**A few data entries.** Twelve entries in the archive have a different length:

| Section | Entries | Content |
| --- | --- | --- |
| 6 | One, in level 41 | The scene where Conker finds the frying pan (41/11). The words are the same |
| 12 | Five: levels 6, 11, 49, 63, 65 | Level data |
| 20 | Six: 23, 62, 144, 159, 186, 203 | Related to tasks |

**A picture page in the options.** The European options menu has a third entry, beside the two that the US version has. It opens a page for moving and
resizing the picture. The control pad moves it and the C buttons change its width and height. The game stores the four values with the other options and changes the video
mode to match. The page draws five marks in a cross, and the two added button icons fit it, although the code that draws them was not traced. This page was read
from the code and not tried on a console. The code is `menu_page_options` (EU `0x151DF6A4`) and `video_mode_set_position_and_scale` (EU `0x80003C10`), which the US version
does not have.

**Other code.** Around fifty functions have a different length. What most of those changes do has not been worked out. The European version was built six weeks later, so
some may be fixes, and some should be for 50 Hz television. That is a guess, not a finding.

## Notes

The comparison is our own, between the `us` and `eu` builds.[^bld] No Japanese version is covered by this project. The options text lists Japanese as a language, but
no Japanese text was found.

## References

[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.
[^bld]: [Supported builds](../../docs/builds.md) in this repository.

Categories: Builds
