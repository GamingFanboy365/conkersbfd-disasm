# Twelve Tales: Conker 64 research

**This is documentation only. This project will not reconstruct Twelve Tales: Conker 64**, from leftover
data or otherwise. That is a deliberate choice, made out of respect for Chris Seavor, who directed Bad
Fur Day.

## Background

The game was announced at E3 1997 as *Conker's Quest*, renamed *Twelve Tales: Conker 64* in 1998, and
reworked into *Conker's Bad Fur Day* ([Wikipedia](https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day)).

In a [2021 interview](https://www.scousegamer88.com/2021/01/24/the-full-twelve-tales-of-chris-seavor/),
Seavor describes the early project as an attempt at a Mario 64-style platformer. He was working on art at
the time, without a say in the design, and is blunt about how its E3 showing went.

Rare's own site took a question about it in April 2001, just after release. The reader asked which parts of
Bad Fur Day dated from the Twelve Tales stage. The reply came from the "team leader" of Bad Fur Day, who is
not named on the page:

> "Conker's name... The windmill remained exclusively to provide me with the satisfaction of destroying it!
> Forget Twelve Tales, just forget it. It was never even nearly finished let alone released."
>
> [Rarewhere Scribes, April 11, 2001](https://web.archive.org/web/20010611055856/http://rareware.com/recent/scribes/apr1101.html) (archived)

## What is in the ROMs

### The "CONKER 64" logo and face: confirmed

All four builds, both retail releases included, still contain:

- a "CONKER 64" logo with a trademark sign, in gold-edged blue and green letters
- a large rendered Conker face, stored right before it

| Image | Tiles | US | EU | Debug | ECTS |
|---|---|---|---|---|---|
| Conker face | 4x4 | 2442 | 2444 | 2468 | 2369 |
| CONKER 64 logo | 8x3 | 2458 | 2460 | 2484 | 2385 |

The numbers are each image's first texture. Tiles are 32x32 RGBA32, like the Bad Fur Day logo that sits just before
them (US 2412). The logo carries the older game's name, so its origin is not in doubt. The face is linked to it only by
its place in the ROM, so its age is inferred.

They look unused. No instruction in any build loads either image's first texture number, and no pointer-sized value in game
data holds it. An index computed at run time is still possible.

### The windmill: confirmed as an idea

By the team leader's account, the windmill is one thing that carried over. In the ROMs it is level 6
(`THE_WINDMILL`) and level 59 (`W1_WINDMILL_EXPLODED`). The quote covers the windmill as a feature. It does
not say that the model or textures in these builds are the old ones.

### Text: nothing found

Code, data and every archive entry in the US, debug and ECTS builds were searched for the old titles and
related words. No Twelve Tales text turned up.

### The meadow sky (ECTS build): candidate

Sky 0 of the August 2000 build is a cheerful meadow with snowy mountains and a giant tree stump. It
does not match the art of the build's other eight skies, and no cube-sky level selects it. It is first in
the list, and sky 0 is also the default value in level headers.

That fits a leftover from before the game changed direction, but it is not proof. Nothing in the data
dates it or names it, and we have not matched it to Twelve Tales footage.

### Other models and textures

Apart from the logo and face above, no model or texture has been tied to Twelve Tales so far. Anything added here needs a build, an index and
a reason, and stays a candidate until it can be matched to dated material.
