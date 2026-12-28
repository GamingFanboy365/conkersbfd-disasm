# Character Models

**Character models** are the 187 numbered slots in which Conker's Bad Fur Day keeps its jointed models: characters, vehicles, bosses and moving props. This page
says what each number shows. The ROM has no list of names, so the names here come from matching pictures, level placement and dialogue.

## How the names were found

1. **Pictures.** Every model was rendered with the project's tools and looked at.
2. **Placement.** Each level has a list of characters in the asset archive (section 14; 15 in the ECTS build). A record is 48 bytes long. Byte 4 is the
   model number and byte 40 is the number that cutscenes use for that character. A model number of 255 means no model.
3. **Cutscenes.** A scene lists its actors by those numbers. Actor 1 is always the player. This ties dialogue to models. In scene 34/2, for example, the only
   other character is model 112, and it says that its name is Gregg.
4. **Names.** They come from dialogue, menus, task names, the instruction booklet and the official Player's Guide.[^man][^g]

The meaning of bytes 4 and 40 is our own reading. It fits every scene that was checked.

## Table

*Levels* are the [level numbers](Levels.md) in whose lists the model appears in the US build. A dash means none, though code can still create the character. The
European build has the same lists. *Certainty* is about the subject, not the exact name.

| ID | Subject | Levels | Builds | Certainty |
| --- | --- | --- | --- | --- |
| 0 | [Conker](Conker.md), most detailed version | 29, 58, 60, 64 | all | Certain |
| 1 | Conker, second level of detail | - | all | Certain |
| 2 | Conker, third level of detail | - | all | Certain |
| 3 | Conker, fourth level of detail | - | all | Certain |
| 4 | Conker, simplest version | - | all | Certain |
| 5 | [Wasp](Wasps.md), ordinary | 6, 12, 39 | all | Certain |
| 6 | Rareware logo | 33 | all | Certain |
| 7 | [Queen Bee](Queen-Bee.md) | 6, 39 | all | Certain |
| 8 | [Bullfish](Bullfish.md) | 3, 7, 15, 17 | all | Certain |
| 9 | Safe door | 7 | all, but ECTS differs | Likely |
| 10 | [Catfish](Catfish.md) | 3, 7, 65 | all | Certain |
| 11 | Empty slot. ECTS: a blue mouse | - | ECTS only | Certain |
| 12 | [Franky](Franky.md) | 1, 16, 24 | all | Certain |
| 13 | Hopping [haystack](Barn-Boys-Characters.md#haystacks-and-haybot) | 1 | all | Certain |
| 14 | Sack marked "CORN", with eyes | - | all | Certain |
| 15 | Runaway [cog](Cogs.md), red | 11, 24 | all | Certain |
| 16 | [Rock creature](Rock-Creatures.md) | 2, 29, 49 | all | Certain |
| 17 | [Weasel](Weasels.md), the Panther King's thin guard | 24, 55 | all | Certain |
| 18 | Automatic gun with a searchlight | 14 | all | Likely |
| 19 | Beehive | 6, 39 | all | Certain |
| 20 | Weasel, the Panther King's fat guard | 24, 55 | all | Certain |
| 21 | Wooden crate with eyes | 12 | all | Certain |
| 22 | [Uga](Ugas.md) in a sabertooth headdress | 2, 20, 36, 42, 63, 67 | all | Certain |
| 23 | [Mr. Big Cog](Cogs.md) | 11 | all | Certain |
| 24 | Metal crate: [Jack and Burt](Barn-Boys-Characters.md#crates) | 12 | all | Certain |
| 25 | Scroll, used by [Gregg](Gregg-the-Grim-Reaper.md) | 34 | all | Certain |
| 26 | Half-eaten catfish | 7 | all | Certain |
| 27 | Green tent-like shape in the multiplayer war levels | 45, 48, 52, 62 | all | Unknown |
| 28 | Snapping rope or cable | 7 | all | Likely |
| 29 | Bow or catapult | - | all | Likely |
| 30 | Pink metal crate, [Mrs. Crate](Barn-Boys-Characters.md#crates) | 12 | all, but recolored since debug | Certain |
| 31 | Row of wooden posts | 7 | all | Certain |
| 32 | [Cheese](Barn-Boys-Characters.md#marvin-and-the-cheese) | 12, 13, 24 | all | Certain |
| 33 | [Bull](Minor-Characters.md#bull-and-cows) | 0, 44 | all | Certain |
| 34 | [Marvin](Barn-Boys-Characters.md#marvin-and-the-cheese) the mouse | 12 | all | Certain |
| 35 | Beehive with guns out | 6, 39 | all | Certain |
| 36 | Whirlpool | 6, 59 | all | Certain |
| 37 | Ball of poo | 0, 6, 53, 55, 60 | all | Certain |
| 38 | Mouse's rib cage | 12 | all | Likely |
| 39 | Mouse's swollen belly | 12 | all | Likely |
| 40 | Tank | 14, 22, 35, 48 | all | Certain |
| 41 | Armored Gobling, or [Clang](Goblings.md) | 6, 7, 10, 11, 12, 18 | all | Certain |
| 42 | Missing slot. ECTS: model 41 out of its armor | - | ECTS only | Certain |
| 43 | [Boiler](Minor-Characters.md#boiler) | 10 | all | Certain |
| 44 | [Paint pot](Barn-Boys-Characters.md#paint-pot-and-brush) | 1, 24 | all | Certain |
| 45 | Paintbrush | 1, 24 | all | Certain |
| 46 | Round boulder | 15 | all | Certain |
| 47 | Bow made of bone. ECTS: an untextured biplane | - | all, but ECTS differs | Likely |
| 48 | Metal block or ingot | - | all | Likely |
| 49 | Hooded Gobling, or [Monk](Goblings.md) | 1, 2, 29, 67 | all | Certain |
| 50 | Tongue of the stone head | 2 | all | Likely |
| 51 | Lava boulder | 2, 10 | all | Certain |
| 52 | Gobling with an [explosive barrel](Goblings.md) | 3, 19 | all | Certain |
| 53 | Skeletal hand | 37 | all | Certain |
| 54 | [Baby dinosaur](Raptor.md#baby-dinosaur) | 2, 67 | all | Certain |
| 55 | Franky hanging from a rope | 1 | all | Certain |
| 56 | Rock creature with a bow tie, the doorman | 2, 49, 56 | all | Certain |
| 57 | Tall wooden support with taped feet | 14 | all | Likely |
| 58 | [Fire imp](Fire-Imps.md) | 10, 29 | all | Certain |
| 59 | Weasel in a striped shirt, [Don Weaso](Don-Weaso.md)'s men | 26, 56 | all | Certain |
| 60 | Wad of [money](Money.md) | 1, 2, 6, 7, 11, 12, 14, 17, 18, 20, 25, 30, 41, 44, 49, 50, 53, 55, 59, 64 | all | Certain |
| 61 | Fire imp, burnt black | - | all | Certain |
| 62 | [Worm](Minor-Characters.md#worms) | 6 | all | Certain |
| 63 | Uvula in the stone head | 2, 66 | all | Certain |
| 64 | Wad of money, second copy | 6, 7, 18, 49, 50, 55, 64 | all | Certain |
| 65 | Anvil | 12 | all | Certain |
| 66 | [Flamethrower](Goblings.md) soldier in a protective suit | 30 | all | Certain |
| 67 | Gust of air. ECTS: baby dogfish in a bonnet | 64 | all, but ECTS differs | Likely |
| 68 | [Dung beetle](Dung-Beetles.md) | 6, 44, 53 | all | Certain |
| 69 | Large haystack with arms | 1 | all | Certain |
| 70 | Runaway cog, blue | 11 | all | Certain |
| 71 | Walking mine | 19, 26, 27, 28, 35, 40 | all | Certain |
| 72 | Empty slot | 20, 29, 34, 50, 60 | empty in all builds | Certain |
| 73 | Landing craft | 4, 19, 43 | all | Certain |
| 74 | Submarine | 19, 35 | all | Certain |
| 75 | [Haybot](Barn-Boys-Characters.md#haystacks-and-haybot) | 16, 24 | all | Certain |
| 76 | Runaway cog, green | 11 | all | Certain |
| 77 | Falling bomb | 4, 28 | all | Certain |
| 78 | Pair of pipes | 19 | all | Likely |
| 79 | Missile with a face | 16, 35 | all | Certain |
| 80 | [Bat](Minor-Characters.md#bats) | 1, 11, 24 | all | Certain |
| 81 | Wrecked lower half of the Haybot | 16 | all | Likely |
| 82 | [Carl and Quentin](Carl-and-Quentin.md) | 11 | all | Certain |
| 83 | [Raptor](Raptor.md) | 15, 20, 63 | all | Certain |
| 84 | [Buga the Knut](Buga-the-Knut.md) | 15, 20 | all | Certain |
| 85 | Missing slot. ECTS: a winch with a grab | - | ECTS only | Certain |
| 86 | N64 logo | 33 | all | Certain |
| 87 | Bag of money | 26 | all | Certain |
| 88 | Gray squirrel [soldier](Squirrel-High-Command.md) | 4, 6, 19, 28, 29, 36, 47, 48 | all | Certain |
| 89 | Buga's loincloth | 20 | all | Certain |
| 90 | [Tediz](Tediz.md) | 4, 6, 14, 27, 28, 30, 38, 43, 45, 48 | all | Certain |
| 91 | [Rodent](Rodent.md) | 4, 14, 19, 24, 28, 35, 59 | all | Certain |
| 92 | Parachute | 4, 28 | all | Certain |
| 93 | Tail of a wrecked plane | 19 | all | Certain |
| 94 | [Heinrich](Heinrich.md), the alien | 24, 64 | all | Certain |
| 95 | Tediz with ammunition belts | 14, 38 | all | Certain |
| 96 | Crate on a cable | 19 | all | Certain |
| 97 | Metal crate, no face | 19 | all | Certain |
| 98 | Missing slot. ECTS: a purple hoverboard | 51 | ECTS only | Certain |
| 99 | Robotic legs and spine | 24 | all | Unknown |
| 100 | Uga with a leg bitten off | 20 | all | Likely |
| 101 | Lower half of an Uga | 20 | all | Certain |
| 102 | Wooden crate with eyes looking out | 19 | all | Certain |
| 103 | Propeller plane | 19 | all | Certain |
| 104 | Missing slot. ECTS and debug: Buga without a head | - | ECTS, debug | Certain |
| 105 | [Jugga](Jugga.md) | 20 | all | Certain |
| 106 | Buga's bone | 20 | all | Certain |
| 107 | [Electric eel](Minor-Characters.md#electric-eel) | 19 | all | Certain |
| 108 | [Sunflower](Sunflower.md) | 12 | all | Certain |
| 109 | [King Bee](King-Bee.md) | 1, 12 | all | Certain |
| 110 | Bow, second copy | - | all | Likely |
| 111 | N64 logo with a zipper | 33 | all | Likely |
| 112 | [Gregg](Gregg-the-Grim-Reaper.md) | 29, 34, 65 | all | Certain |
| 113 | Tied sack, held by the guards in the throne room | 24 | all | Certain |
| 114 | [Berri](Berri.md) | 24, 29, 49, 56 | all | Certain |
| 115 | Gun barrel | 4 | all | Likely |
| 116 | Tediz, simpler | - | all | Certain |
| 117 | Tediz, simpler, arms down | 36, 48 | all | Certain |
| 118 | [Panther King](Panther-King.md) | 24, 64 | all | Certain |
| 119 | Tank for multiplayer | 36 | all | Certain |
| 120 | Large green grub | 6 | all | Certain |
| 121 | Cow | 0 | all | Certain |
| 122 | Tediz, simplest | - | all | Certain |
| 123 | [The Experiment](Little-Girl.md#the-experiment), a giant Tediz machine | 35 | all | Certain |
| 124 | [Little Girl](Little-Girl.md) | 35 | all | Certain |
| 125 | Broken half of Franky | 16 | all | Certain |
| 126 | Gray device with a rod; a plunger, lamp or camera | 14, 28, 35, 41, 45, 48, 52, 62 | all | Unknown |
| 127 | [Mr. Barrel](Minor-Characters.md#mr-barrel) | 6, 60, 61, 65 | all | Certain |
| 128 | Soldier, simpler | 45, 48 | all | Certain |
| 129 | Hatch or iris made of six blades | 35 | all | Likely |
| 130 | Powered suit | 64 | all | Certain |
| 131 | Rocket | 35 | all | Certain |
| 132 | Red button | 35 | all | Certain |
| 133 | Cabinet with a glass in it | 10 | all | Certain |
| 134 | [Don Weaso](Don-Weaso.md) | 26, 56, 57, 64 | all | Certain |
| 135 | [Sergeant](Squirrel-High-Command.md#sergeant) | 4, 6, 19, 36, 43, 45, 48 | all | Certain |
| 136 | Uga, simpler, no headdress | 63 | all | Certain |
| 137 | Black bomb | 2, 56, 66, 67 | all | Certain |
| 138 | Turret gun | 38, 43, 48, 52 | all | Certain |
| 139 | [Birdy](Birdy.md) | 6, 29, 41 | all | Certain |
| 140 | Living [key](Minor-Characters.md#keys) | 46, 60 | all | Certain |
| 141 | Tediz surgeon | 38, 47 | all | Certain |
| 142 | [Gargoyle](Minor-Characters.md#gargoyle) | 41 | all | Certain |
| 143 | Long-necked dinosaur | 50 | all | Certain |
| 144 | Uga with sunglasses, a board racer | 49, 50 | all | Certain |
| 145 | Female rock creature, a dancer | 49 | all | Certain |
| 146 | [Great Mighty Poo](Great-Mighty-Poo.md) | 53 | all | Certain |
| 147 | Kernel of sweet corn with eyes | 53 | all | Certain |
| 148 | Cut electric cable | 16 | all | Likely |
| 149 | Hand of poo | 53 | all | Certain |
| 150 | Conker in a black coat and sunglasses | 57 | all | Certain |
| 151 | Berri in black and sunglasses | 54, 57, 58, 64 | all | Certain |
| 152 | Weasel guard in black | 54 | all | Certain |
| 153 | [The Professor](Professor-Von-Kriplespac.md) in his chair | 24, 64 | all | Certain |
| 154 | Conker as a bat | 60 | all | Certain |
| 155 | Bat with a black mask and yellow eyes | 60 | all | Certain |
| 156 | [Villager](Villagers.md), male | 6, 43, 60 | all | Certain |
| 157 | Villager, female | 43, 60 | all | Certain |
| 158 | Large round [Clang](Goblings.md) | 23 | all | Certain |
| 159 | [Zombie](Villagers.md#zombies), male | 60, 65 | all | Certain |
| 160 | Zombie, female | 60, 65 | all | Certain |
| 161 | Spike with a fanged red mouth | - | all | Unknown |
| 162 | [Count Batula](Count-Batula.md) in bat form | 60 | all | Certain |
| 163 | Hanging perch | 60 | all | Certain |
| 164 | Count Batula | 60 | all | Certain |
| 165 | Orange raptor; the chick in multiplayer | 25, 63 | all | Certain |
| 166 | Skeleton worm | 60, 61 | all | Certain |
| 167 | Conker wrapped in tape as a table leg | 24 | all | Certain |
| 168 | Green and white squirrel flag | 48 | all | Certain |
| 169 | Red Tediz flag | 48 | all | Certain |
| 170 | Yellow zigzag tail | 56 | all | Certain |
| 171 | Spotted egg | 63 | all | Certain |
| 172 | Orange ball, one of the boiler's | 10 | all | Certain |
| 173 | Large wasp, the boss | 6, 39 | all | Likely |
| 174 | Large wasp, second | 6, 39 | all | Certain |
| 175 | Large wasp, third | 6, 39 | all | Certain |
| 176 | Sergeant, simpler | - | all | Certain |
| 177 | Tediz with large arms | - | all | Certain |
| 178 | Gregg, simpler | - | all | Certain |
| 179 | Marvin with stitches and plasters | 24 | all | Certain |
| 180 | Skeleton | - | all | Certain |
| 181 | [Barman](Minor-Characters.md#barman) of the pub | 29 | all | Certain |
| 182 | Cow's rib cage | 0 | debug, retail | Certain |
| 183 | Weasel playing a double bass | 29 | debug, retail | Certain |
| 184 | Weasel playing a clarinet | 29 | debug, retail | Certain |
| 185 | Weasel playing drums, marked "The Weasels" | 29 | debug, retail | Certain |
| 186 | White or silver bomb | - | debug, retail | Certain |

## Notes

- **Conker** has five versions, 0 to 4, with 811, 525, 320, 233 and 134 triangles on the same skeleton. They are probably swapped by distance.
- **Not placed anywhere** in retail: 1 to 4, 14, 29, 47, 48, 61, 110, 116, 122, 161, 176, 177, 178, 180 and 186. Several are simpler copies of story characters and
  are probably multiplayer players. Model 14, the corn sack, may belong to one of the characters known to have been cut, whose names included "Cornsacks".[^wp]
- **Model 170**, a yellow zigzag tail, stands in Don Weaso's boardroom (level 56) and takes part in scene 56/3.

## Differences between builds

Numbers mean the same thing in every build, except where the table says otherwise. Slots 182 to 186 do not exist in ECTS. In debug and ECTS the pink crate, model
30, is brighter and has 76 triangles instead of 72.

The ECTS level lists are shorter. Examples, compared with retail:

| Level | Missing from the ECTS list |
| --- | --- |
| 57, 58 (bank) | Everyone: Don Weaso, Berri and Conker in their black outfits |
| 60 (haunted house) | 28 zombies |
| 64 (final arena) | Everyone but the alien |
| 25 (volcano) | Orange raptors. Five Ugas stand there instead |
| 17 (removed level) | Not in retail at all: four baby dogfish |

Debug's lists differ from retail's in only four levels. At the harbor (level 19), for example, it has three walking mines instead of eight. ECTS also has three.

## References

[^man]: *Conker's Bad Fur Day* US instruction booklet, "Characters & Legends" and controls. Scan at <https://archive.org/details/Nintendo64Manuals_201812>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, citing the developers.

Categories: Characters, Technical
