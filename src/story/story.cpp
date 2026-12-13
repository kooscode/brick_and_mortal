// The words of Brick & Mortal's story (docs/story.md lists every line and where it shows).

#include "story/story.hpp"

#include <algorithm>
#include <iterator>

namespace brick_and_mortal {

namespace {

constexpr const char *PROLOGUE[] = {
    "CENTURIES AGO, THE LAND WHERE ASHLAR STANDS WAS SCORCHED EARTH, MOUNTAINS AND RIVERS OF MOLTEN FIRE. DEEP BENEATH IT LIVED THE EMBER KING, A RULER OF FIRE AND STONE.",
    "THE FIRST PEOPLE MADE A TERRIBLE BARGAIN. HE WOULD GIVE THEM THE FIRE TO FORGE AN EVERLASTING CITY. IN RETURN, THEY WOULD BUILD THEIR KINGDOM AROUND HIS POWER.",
    "ASHLAR WAS BUILT WITH MORTAR MADE FROM HIS FIRE AND ROCK. BUT AS THE CITY GREW, SO DID HIS POWER. THE GROUND SHOOK, AND THE FOUNDATIONS BEGAN TO CRACK.",
    "FOUR CORNERSTONES SEALED HIM AWAY. THREE GUARDIANS HELD STONE, NATURE AND BONE. FLAME BOUND THE KING WITHIN HIS OWN ARMOUR. FOR CENTURIES, THE SEAL HELD.",
    "THEN THE EMBER KING CORRUPTED THE THREE GUARDIANS. THEIR STONES FELL OUT OF HARMONY, AND HIS PRISON WEAKENED. NOW ASHLAR IS FALLING APART.",
    "KILLING HIM IS NOT ENOUGH: HIS FIRE HOLDS THE CITY TOGETHER. FREE THE GUARDIANS, TAKE BACK THE FOUR CORNERSTONES, AND REBUILD THE SEAL.",
};

// One note a floor, left by the people of Ashlar on their way down, region by region.
constexpr const char *NOTES[] = {
    // The Fallen Foundations.
    "A BUILDER'S NOTE: \"THE MORTAR IS WARM AGAIN TODAY. THE FOREMAN SAYS THAT IS NORMAL. IT IS NOT NORMAL.\"",
    "SCRATCHED ON A CELLAR DOOR: \"THE STREET ABOVE FELL IN LAST NIGHT. THREE HOUSES GONE. WE ARE MOVING DOWN.\"",
    "A CRUMBLING MURAL: THREE FIGURES HOLDING STONES AROUND A BOUND, BURNING KING.",
    "IN A CHILD'S HAND: \"PAPA SAYS THE BIG MAN AT THE GATE WILL KEEP US SAFE.\"",
    "CARVED OVER THE KEEP'S GATE: \"THE WARDEN HOLDS THE STONE. NONE PASS WHILE HE STANDS.\"",
    // The Sunken Gardens.
    "A GARDENER'S LOG: \"THE MOTHER'S BEDS FED HALF THE CITY ONCE. TODAY THE MOSS BIT ME.\"",
    "A SIGN ON A ROTTED FENCE: \"KEEPERS ONLY BEYOND THIS POINT. DO NOT DISTURB THE BROOD.\"",
    "PINNED TO A DEAD TREE: \"THE SLIMES COME OUT OF HER NOW, NOT THE EGGS. SHE DOES NOT STOP.\"",
    "A MURAL: A WOMAN TENDING A GARDEN OF LIGHT, A GREEN STONE IN HER HANDS.",
    "WRITTEN IN THE DIRT: \"SHE KEEPS THE NATURE CORNERSTONE INSIDE HER OWN SHELL.\"",
    // The Forgotten Kingdom.
    "A GRAVE MARKER: \"HERE LIE THE SOLDIERS OF THE FIRST KING, WHO WENT DOWN TO DESTROY THE EMBER KING.\"",
    "A DECREE CARVED IN STONE: \"BY ORDER OF THE KING: THE FIRE BENEATH US MUST BE DESTROYED.\"",
    "A SOLDIER'S LAST NOTE: \"WE FAILED. HE CURSED US. I CAN FEEL MY BONES MOVING ON THEIR OWN.\"",
    "A STATUE OF ASHLAR'S FIRST KING, HIS CROWN BROKEN, HOLDING A WHITE STONE.",
    "OVER THE THRONE: \"THE FIRST KING STILL RULES. NONE SHALL LEAVE THE KINGDOM OF THE DEAD.\"",
    // The Molten Depths.
    "A SMITH'S NOTE: \"WE FORGED THE CITY'S MORTAR HERE. WE SHOULD HAVE LET THESE FIRES DIE.\"",
    "SCORCHED INTO AN ANVIL: \"HE DOES NOT WANT TO RULE US ANY MORE. HE WANTS TO MELT US DOWN.\"",
    "A MURAL: ALL THREE GUARDIANS KNEELING, THE BURNING CROWN ABOVE THEM.",
    "A LAST NOTE: \"THE FOUR STONES TOGETHER CAN BIND HIM. KILL HIM ALONE AND THE CITY FALLS WITH HIM.\"",
    "NO NOTES HERE. ONLY HEAT, AND A VOICE.",
};

// The Ember King's voice: what he says on a floor (none on most).
struct Voice {
    int floor;
    const char *line;
};
constexpr Voice VOICES[] = {
    {2, "WHO WALKS IN MY CITY?"},
    {4, "THEY BUILT THEIR CITY ON MY FIRE. I AM TAKING IT BACK."},
    {7, "MY GUARDIANS ANSWER TO ME NOW."},
    {9, "SHE CANNOT STOP. I WILL NOT LET HER."},
    {12, "THE FIRST KING TRIED TO BREAK ME. LOOK WHAT HE BECAME."},
    {14, "TURN BACK, LITTLE MORTAL."},
    {17, "FROM FIRE AND ROCK YOU CAME. TO FIRE AND ROCK YOU RETURN."},
    {19, "BRING ME THE STONES. YOU SAVE ME THE TROUBLE."},
};

struct Boss {
    EnemyKind kind;
    const char *name;
    const char *title;
    const char *fallTitle;
    const char *fallLine;
};
constexpr Boss BOSSES[] = {
    {EnemyKind::WARDEN, "THE HOLLOW WARDEN", "THE GUARDIAN OF STRENGTH", "THE WARDEN FALLS", "TAKE THE STONE FROM HIS ARMOUR"},
    {EnemyKind::BROOD_MOTHER, "THE BROOD MOTHER", "THE GUARDIAN OF LIFE", "THE BROOD MOTHER FALLS", "TAKE THE NATURE STONE FROM HER SHELL"},
    {EnemyKind::BONE_LORD, "THE BONE LORD", "THE GUARDIAN OF DEATH", "THE BONE LORD FALLS", "TAKE THE BONE STONE FROM HIS THRONE"},
    {EnemyKind::EMBER_KING, "THE EMBER KING", "THE RULER BENEATH ASHLAR", "THE EMBER KING FALLS", "CLAIM THE FLAME CORNERSTONE"},
};

const Boss &BossOf(EnemyKind kind)
{
    for (const Boss &boss : BOSSES) {
        if (boss.kind == kind)
            return boss;
    }
    return BOSSES[0];
}

constexpr const char *CORNERSTONE_NAMES[CORNERSTONE_COUNT] = {
    "THE STONE CORNERSTONE",
    "THE NATURE CORNERSTONE",
    "THE BONE CORNERSTONE",
    "THE FLAME CORNERSTONE",
};

constexpr const char *CORNERSTONE_GIFTS[CORNERSTONE_COUNT] = {
    "STRENGTH: YOU TAKE 20% LESS DAMAGE",
    "LIFE: YOU HEAL WHEN NOT HIT FOR A WHILE",
    "REMEMBRANCE: A SKELETON ALLY JOINS YOU",
    "THE SEAL CAN BE RESTORED",
};

constexpr Caption ENDING[] = {
    {0.5f, "THE EMBER KING FALLS. BUT THE GROUND STILL SHAKES."},
    {7.5f, "YOU PLACE THE FOUR CORNERSTONES INTO THE ANCIENT SEAL."},
    {15.0f, "THE GROUND STOPS SHAKING. THE RIVERS OF LAVA BEGIN TO COOL."},
    {21.0f, "THE EMBER KING'S ARMOUR CRUMBLES. HIS ANCIENT FIRE IS SEALED AWAY ONCE MORE."},
    {26.5f, "FOR THE FIRST TIME IN CENTURIES, ASHLAR IS SAFE."},
    {31.5f, "BUT DEEP BENEATH THE SEAL, A TINY EMBER STILL BURNS."},
};

constexpr const char *EPILOGUE[] = {
    "THE THREE GUARDIANS ARE FREE.",
    "THE SEAL HOLDS.",
    "ASHLAR STANDS.",
};

}  // namespace

const char *TitleSubtitle()
{
    return "THE FOUNDATIONS OF ASHLAR ARE CRUMBLING...";
}

std::span<const char *const> PrologueCards()
{
    return PROLOGUE;
}

const char *FloorNote(int floorNumber)
{
    int index = std::clamp(floorNumber - 1, 0, static_cast<int>(std::size(NOTES)) - 1);
    return NOTES[index];
}

const char *EmberVoice(int floorNumber)
{
    for (const Voice &voice : VOICES) {
        if (voice.floor == floorNumber)
            return voice.line;
    }
    return nullptr;
}

const char *BossName(EnemyKind kind)
{
    return BossOf(kind).name;
}

const char *BossTitle(EnemyKind kind)
{
    return BossOf(kind).title;
}

const char *BossFallTitle(EnemyKind kind)
{
    return BossOf(kind).fallTitle;
}

const char *BossFallLine(EnemyKind kind)
{
    return BossOf(kind).fallLine;
}

const char *CornerstoneName(int cornerstone)
{
    return CORNERSTONE_NAMES[std::clamp(cornerstone, 0, CORNERSTONE_COUNT - 1)];
}

const char *CornerstoneGift(int cornerstone)
{
    return CORNERSTONE_GIFTS[std::clamp(cornerstone, 0, CORNERSTONE_COUNT - 1)];
}

std::span<const Caption> EndingCaptions()
{
    return ENDING;
}

std::span<const char *const> EpilogueLines()
{
    return EPILOGUE;
}

const char *EpilogueEnd()
{
    return "THE END... OR JUST THE BEGINNING?";
}

}  // namespace brick_and_mortal
