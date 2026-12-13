# Brick & Mortal: the story

Every line of story text in the game, as `src/story/story.cpp` holds it, and how the game tells it. The character limits are
what fits on screen at 720p.

---

## 1. Title subtitle

Under BRICK & MORTAL on the title screen. Max ~45 characters.

> THE FOUNDATIONS OF ASHLAR ARE CRUMBLING...

---

## 2. Prologue cards

Before a new run's first floor, 7 seconds each (A next, START skip). Max ~150-190 characters each.

1. > CENTURIES AGO, THE LAND WHERE ASHLAR STANDS WAS SCORCHED EARTH, MOUNTAINS AND RIVERS OF MOLTEN FIRE. DEEP BENEATH IT LIVED THE EMBER KING, A RULER OF FIRE AND STONE.
2. > THE FIRST PEOPLE MADE A TERRIBLE BARGAIN. HE WOULD GIVE THEM THE FIRE TO FORGE AN EVERLASTING CITY. IN RETURN, THEY WOULD BUILD THEIR KINGDOM AROUND HIS POWER.
3. > ASHLAR WAS BUILT WITH MORTAR MADE FROM HIS FIRE AND ROCK. BUT AS THE CITY GREW, SO DID HIS POWER. THE GROUND SHOOK, AND THE FOUNDATIONS BEGAN TO CRACK.
4. > FOUR CORNERSTONES SEALED HIM AWAY. THREE GUARDIANS HELD STONE, NATURE AND BONE. FLAME BOUND THE KING WITHIN HIS OWN ARMOUR. FOR CENTURIES, THE SEAL HELD.
5. > THEN THE EMBER KING CORRUPTED THE THREE GUARDIANS. THEIR STONES FELL OUT OF HARMONY, AND HIS PRISON WEAKENED. NOW ASHLAR IS FALLING APART.
6. > KILLING HIM IS NOT ENOUGH: HIS FIRE HOLDS THE CITY TOGETHER. FREE THE GUARDIANS, TAKE BACK THE FOUR CORNERSTONES, AND REBUILD THE SEAL.

---

## 3. Regions

The floor's name on the loading screen, the HUD and the load screen. Max ~28 characters.

| Floors | Name | Look and enemies |
|---|---|---|
| 1-4 | THE FALLEN FOUNDATIONS | abandoned city ruins: worn paving, old brick, flooded cellars; mostly shamblers and archers |
| 5 | THE WARDEN'S KEEP | grey stone fortress, water pools |
| 6-9 | THE SUNKEN GARDENS | moss, earth, standing water; mostly slimes |
| 10 | THE BROOD NEST | mossy slime lair |
| 11-14 | THE FORGOTTEN KINGDOM | ancient cemetery, cold blue light; mostly skeleton archers and the dead |
| 15 | THE BONE THRONE | pale fortress of the dead |
| 16-19 | THE MOLTEN DEPTHS | lava-filled forges; brutes and Sappers |
| 20 | THE EMBER KING'S CITADEL | the final volcanic arena |

---

## 4. The guardians and the Ember King

The banner when each wakes (name, then title), and when each falls (title, then line). Max ~28 / ~40 characters.

| Floor | Wakes | Falls |
|---|---|---|
| 5 | THE HOLLOW WARDEN / THE GUARDIAN OF STRENGTH | THE WARDEN FALLS / TAKE THE STONE FROM HIS ARMOUR |
| 10 | THE BROOD MOTHER / THE GUARDIAN OF LIFE | THE BROOD MOTHER FALLS / TAKE THE NATURE STONE FROM HER SHELL |
| 15 | THE BONE LORD / THE GUARDIAN OF DEATH | THE BONE LORD FALLS / TAKE THE BONE STONE FROM HIS THRONE |
| 20 | THE EMBER KING / THE RULER BENEATH ASHLAR | THE EMBER KING FALLS / CLAIM THE FLAME CORNERSTONE |

---

The Hollow Warden, Brood Mother and Bone Lord are the three corrupted guardians. The Ember King is not a guardian: the Flame Cornerstone was originally bound into his armour to imprison him. The first three stones weaken his hold when recovered, but he hopes the player will bring them to him so he can reclaim their power. The player instead restores the seal, binding his fire safely beneath Ashlar so it can continue to sustain the mortar.

---

## 5. The Cornerstones

The banner when one is taken (name, then its gift). Max ~28 / ~40 characters.

| Cornerstone | Banner | What it does |
|---|---|---|
| Stone (floor 5) | THE STONE CORNERSTONE / STRENGTH: YOU TAKE 20% LESS DAMAGE | permanent |
| Nature (floor 10) | THE NATURE CORNERSTONE / LIFE: YOU HEAL WHEN NOT HIT FOR A WHILE | after 4 s unhurt, +2.5 health a second |
| Bone (floor 15) | THE BONE CORNERSTONE / REMEMBRANCE: A SKELETON ALLY JOINS YOU | a ghostly skeleton archer follows you and shoots your enemies; it cannot be hurt |
| Flame (floor 20) | THE FLAME CORNERSTONE / THE SEAL CAN BE RESTORED | revealed in the King’s cracked armour; must be collected before the ending |

---

## 6. Floor notes

One per floor, under the loading bar (the screen holds ~3.5 s, A goes on sooner). Max ~110 characters.

1. > A BUILDER'S NOTE: "THE MORTAR IS WARM AGAIN TODAY. THE FOREMAN SAYS THAT IS NORMAL. IT IS NOT NORMAL."
2. > SCRATCHED ON A CELLAR DOOR: "THE STREET ABOVE FELL IN LAST NIGHT. THREE HOUSES GONE. WE ARE MOVING DOWN."
3. > A CRUMBLING MURAL: THREE FIGURES HOLDING STONES AROUND A BOUND, BURNING KING.
4. > IN A CHILD'S HAND: "PAPA SAYS THE BIG MAN AT THE GATE WILL KEEP US SAFE."
5. > CARVED OVER THE KEEP'S GATE: "THE WARDEN HOLDS THE STONE. NONE PASS WHILE HE STANDS."
6. > A GARDENER'S LOG: "THE MOTHER'S BEDS FED HALF THE CITY ONCE. TODAY THE MOSS BIT ME."
7. > A SIGN ON A ROTTED FENCE: "KEEPERS ONLY BEYOND THIS POINT. DO NOT DISTURB THE BROOD."
8. > PINNED TO A DEAD TREE: "THE SLIMES COME OUT OF HER NOW, NOT THE EGGS. SHE DOES NOT STOP."
9. > A MURAL: A WOMAN TENDING A GARDEN OF LIGHT, A GREEN STONE IN HER HANDS.
10. > WRITTEN IN THE DIRT: "SHE KEEPS THE NATURE CORNERSTONE INSIDE HER OWN SHELL."
11. > A GRAVE MARKER: "HERE LIE THE SOLDIERS OF THE FIRST KING, WHO WENT DOWN TO DESTROY THE EMBER KING."
12. > A DECREE CARVED IN STONE: "BY ORDER OF THE KING: THE FIRE BENEATH US MUST BE DESTROYED."
13. > A SOLDIER'S LAST NOTE: "WE FAILED. HE CURSED US. I CAN FEEL MY BONES MOVING ON THEIR OWN."
14. > A STATUE OF ASHLAR’S FIRST KING, HIS CROWN BROKEN, HOLDING A WHITE STONE.
15. > OVER THE THRONE: "THE FIRST KING STILL RULES. NONE SHALL LEAVE THE KINGDOM OF THE DEAD."
16. > A SMITH'S NOTE: "WE FORGED THE CITY'S MORTAR HERE. WE SHOULD HAVE LET THESE FIRES DIE."
17. > SCORCHED INTO AN ANVIL: "HE DOES NOT WANT TO RULE US ANY MORE. HE WANTS TO MELT US DOWN."
18. > A MURAL: ALL THREE GUARDIANS KNEELING, THE BURNING CROWN ABOVE THEM.
19. > A LAST NOTE: "THE FOUR STONES TOGETHER CAN BIND HIM. KILL HIM ALONE AND THE CITY FALLS WITH HIM."
20. > NO NOTES HERE. ONLY HEAT, AND A VOICE.

---

## 7. The Ember King's voice

On some floors, 7 seconds in, his line flickers across the upper screen in ember red for 6 seconds, with a low rumble
and a shake. Max ~60 characters.

| Floor | Line |
|---|---|
| 2 | > WHO WALKS IN MY CITY? |
| 4 | > THEY BUILT THEIR CITY ON MY FIRE. I AM TAKING IT BACK. |
| 7 | > MY GUARDIANS ANSWER TO ME NOW. |
| 9 | > SHE CANNOT STOP. I WILL NOT LET HER. |
| 12 | > THE FIRST KING TRIED TO BREAK ME. LOOK WHAT HE BECAME. |
| 14 | > TURN BACK, LITTLE MORTAL. |
| 17 | > FROM FIRE AND ROCK YOU CAME. TO FIRE AND ROCK YOU RETURN. |
| 19 | > BRING ME THE STONES. YOU SAVE ME THE TROUBLE. |

---

## 8. The ending

After the Ember King falls, his armour cracks and reveals the Flame Cornerstone. The player must collect it; the fourth HUD mark lights up. Only then does the ending begin. Captions over the scene (max ~100 characters):

| Second | On screen | Caption |
|---|---|---|
| 0.5 | the arena, the King's body beside the seal; the ground shakes | > THE EMBER KING FALLS. BUT THE GROUND STILL SHAKES. |
| 7.5 | you walk to the seal; the Stone, Nature, Bone and Flame Cornerstones rise into it one after another | > YOU PLACE THE FOUR CORNERSTONES INTO THE ANCIENT SEAL. |
| 15 | a flare; the shaking stops; the lava darkens as it cools | > THE GROUND STOPS SHAKING. THE RIVERS OF LAVA BEGIN TO COOL. |
| 21 | the King's armour sinks and crumbles; his fire flows into the seal; the light turns warm | > THE EMBER KING'S ARMOUR CRUMBLES. HIS ANCIENT FIRE IS SEALED AWAY ONCE MORE. |
| 26.5 | the camera rises high over the arena | > FOR THE FIRST TIME IN CENTURIES, ASHLAR IS SAFE. |
| 31.5 | the camera comes down close over the seal; the arena darkens round one small ember | > BUT DEEP BENEATH THE SEAL, A TINY EMBER STILL BURNS. |

Then the epilogue rolls over black (max ~40 characters a line), then the run's numbers (name, difficulty, time, foes,
gems), the last words and the logo:

> THE THREE GUARDIANS ARE FREE.
> THE SEAL HOLDS.
> ASHLAR STANDS.

Last words:

> THE END... OR JUST THE BEGINNING?

---

## 9. How the game tells it

- **Regions:** the four five-floor regions of your table, each with its own look and enemy mix (section 3 here).
- **Cornerstones:** each guardian drops its Cornerstone where it falls; the portal down opens only once it is taken.
  The four marks under the floor's name are now the four stones, each in its own colour, lit when held.
- **Gifts:** Stone (less damage), Nature (healing when unhurt), Bone (a skeleton ally). Flame completes the seal.
- **The guardians at rest:** the Warden's body stays until his stone is pulled, then collapses; the Brood Mother's
  shell breaks and, once her stone is taken, the nest's light clears; taking the Bone Lord's stone releases the souls
  of the dead (pale sparks rising across his hall) and brings the skeleton ally.
- **Environmental storytelling:** the floor notes (held on the loading screen to be read), murals and statues
  described in them, the Ember King's voice on eight floors, and cracks in the walls glowing with his fire, faint near
  the top of the city and fierce in the depths.
- **The ending:** the Flame Cornerstone breaks out of the Ember King's armour when he falls; taking it lights the fourth
  mark and starts the ending (section 8).

Statues and murals appear in the floor notes only, not yet as objects in the levels.
