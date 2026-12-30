"""Stable IDs and visual curation notes. The purchased drawings are supplied separately."""

CATEGORIES = ("Factions", "Unit Crests", "Starships", "Droids",
              "Helmets", "Portraits", "Initials", "Monograms", "Numbers")

LEGACY = (
    (1, "Jedi", "jedi"), (2, "Sith", "sith"), (3, "Astromech", "droid"),
    (4, "Holocron", "holocron"), (5, "Visor", "visor"), (6, "Starfighter", "starfighter"),
)

# Each tuple holds the permanent ID, picker label, category, source basename,
# and optional lower edge of the artwork (fraction of the original page).
# The cut line falls in blank space above a printed source caption.
PRIVATE = (
    (256, "Rebel Alliance", "Factions", "starwars-24.svg", None),
    (257, "Galactic Empire", "Factions", "75.svg", None),
    (258, "Galactic Republic", "Factions", "Symbol Galactic Republic.svg", .74),
    (259, "First Order", "Factions", "Symbol First Order.svg", .74),
    (260, "Separatist Alliance", "Factions", "Symbol Separatist.svg", .74),
    (261, "New Republic", "Factions", "Symbol New Republic.svg", .74),
    (262, "Jedi Order", "Factions", "76.svg", None),
    (263, "Dark Lord of the Sith", "Factions", "Symbol Dark Lord of the Sith.svg", .72),
    (264, "Sith Sun", "Factions", "Symbol Sith.svg", .57),
    (265, "Alliance and Empire", "Factions", "RebelGalatic.svg", None),
    (266, "Hexagonal Cog", "Factions", "85.svg", None),
    (267, "Republic Credit", "Factions", "Symbol Republic Credits.svg", .72),
    (512, "Mythosaur", "Unit Crests", "starwars-49.svg", None),
    (513, "Mandalorian Crest", "Unit Crests", "Symbol Mandalorian Crest.svg", .74),
    (514, "Dragon Ring", "Unit Crests", "Symbol Mandalorian Clan.svg", .75),
    (515, "Mandalorian Thorn Ring", "Unit Crests", "Symbol Mandalorian Mysteries.svg", .74),
    (516, "Mando Sith", "Unit Crests", "Symbol Mando Sith.svg", .57),
    (517, "Wolfpack", "Unit Crests", "WolfPack.svg", None),
    (518, "Grievous Crest", "Unit Crests", "Symbol Gen Grevious.svg", .72),
    (519, "Starbird Skull", "Unit Crests", "81.svg", None),
    (520, "Winged Cog", "Unit Crests", "SW44.svg", None),
    (521, "Jedi Winged Seal", "Unit Crests", "SW18.svg", None),
    (522, "Starbird Freighter", "Unit Crests", "spacecraft2.svg", None),
    (523, "Winged Eye", "Unit Crests", "starwars-28.svg", None),
    (524, "Temple Wings", "Unit Crests", "74.svg", .835),
    (768, "TIE Fighter", "Starships", "99.svg", None),
    (769, "TIE Interceptor", "Starships", "Shutlle silhouette 7.svg", None),
    (770, "X-wing", "Starships", "SW12.svg", None),
    (771, "X-wing Front", "Starships", "SW13.svg", None),
    (772, "Millennium Falcon", "Starships", "109.svg", None),
    (773, "Death Star", "Starships", "deathstar1.svg", None),
    (774, "Death Star II", "Starships", "SW15.svg", None),
    (775, "Death Star Schematic", "Starships", "108.svg", None),
    (776, "Y-wing", "Starships", "Shutlle silhouette 1.svg", None),
    (777, "Crescent Fighter", "Starships", "Shutlle silhouette 3.svg", None),
    (778, "Longwing Profile", "Starships", "100.svg", None),
    (779, "Patrol Fighter", "Starships", "starwars-31.svg", None),
    (1024, "BB-8", "Droids", "92.svg", None),
    (1025, "C-3PO", "Droids", "34.svg", None),
    (1026, "R2-D2", "Droids", "SW16.svg", None),
    (1280, "Rebel Pilot", "Helmets", "9.svg", None),
    (1281, "First Order Profile", "Helmets", "15.svg", None),
    (1282, "Marked Trooper", "Helmets", "24.svg", None),
    (1283, "Kylo Ren", "Helmets", "28.svg", None),
    (1284, "Hooded Ren", "Helmets", "21.svg", None),
    (1285, "Stormtrooper", "Helmets", "starwars-41.svg", None),
    (1286, "Battle-Worn Trooper", "Helmets", "SW2.svg", None),
    (1287, "Boba Fett", "Helmets", "SW5.svg", None),
    (1288, "Darth Vader", "Helmets", "starwars-39.svg", None),
    (1289, "Vader Profile", "Helmets", "starwars-38.svg", None),
    (1536, "Darth Maul", "Portraits", "SW8.svg", None),
    (1537, "Yoda", "Portraits", "SW45.svg", None),
    (1538, "Porg", "Portraits", "64.svg", None),
    (1539, "Chewbacca", "Portraits", "SW40.svg", None),
    (1540, "Tusken Raider", "Portraits", "Tusken Raider.svg", None),
    (1541, "Fett on Watch", "Portraits", "SW24.svg", None),
    (1542, "Oola", "Portraits", "Oola.svg", None),
    (1543, "Crescent Cameo", "Portraits", "98.svg", None),
    (1544, "Wide-Eyed Mask", "Portraits", "starwars-40.svg", None),
)

ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
SUPPLIED_BLOCK_LETTERS = ALPHABET.replace("Q", "")
# ID slots follow the character value (including Q) rather than the source
# index, which stops matching the letter after P.
INITIALS = tuple(
    (1792+i, "Initial " + c, "Initials",
     f"alphabet-{1+SUPPLIED_BLOCK_LETTERS.index(c)}.svg", None)
    for i,c in enumerate(ALPHABET) if c in SUPPLIED_BLOCK_LETTERS
)
MONOGRAMS = tuple(
    (2048+i, "Seal " + c, "Monograms", f"Letters-{c}.svg", None)
    for i,c in enumerate(ALPHABET)
)
NUMERALS = tuple(
    (2304+i, f"Digit {i}", "Numbers", f"alphabet-{26+i}.svg", None) for i in range(10)
) + tuple(
    (2320+i, f"Seal {i}", "Numbers", f"number-{i}.svg", None) for i in range(10)
)
LOCAL_ENTRIES = PRIVATE + INITIALS + MONOGRAMS + NUMERALS

# Optical adjustments use the large 256-pixel emblem's coordinate system. An
# oval aperture isolates the tiny central skull or the face in a full bust.
SMALL_FOCUS = {516: (88, 89, 168, 168), 1541: (24, 9, 178, 146)}
SMALL_STROKE = {518, 771, 775, 1280, 1283, 1284, 1537, 1539, 1540}

# Every reviewed source outside the selection has an explicit reason.
# No source file is removed, edited or copied by this selection.
OMISSIONS = {
    "29.svg": "A sparse frontal trooper treatment. Kept the bold helmet and battle-worn variant.",
    "30.svg": "A third frontal trooper drawing with finer vents. Kept the more legible frontal variants.",
    "32.svg": "Isolated facial strokes become disconnected at nameplate size.",
    "63.svg": "Same porg body as 64.svg with a different mouth. Kept the smiling face.",
    "72.svg": "Spoked roundel. A more distinctive, supplier-identified Republic cog is in Factions.",
    "82.svg": "Coffee parody with text around a trooper. Neither lettering line reads at nameplate size.",
    "86.svg": "Starbird cut into a freighter. Kept the cleaner solid silhouette in spacecraft2.svg.",
    "87.svg": "First Order alternate. Kept the supplier-captioned version with its stronger sunburst.",
    "alphabet-36.svg": "A solid square used as punctuation. It has no identifying detail.",
    "DeathStar2.svg": "Same interrupted battle-station subject as SW15.svg. The thicker cutaway reads smaller.",
    "jedy6.svg": "A fine-lined Maul portrait. SW8.svg retains more of the facial pattern at small size.",
    "Mandalorian.svg": "A second front-facing rangefinder helmet. The solid version in SW5.svg reads smaller.",
    "porg life.svg": "Porg body with a printed slogan. Kept the expressive text-free porg.",
    "Shutlle silhouette 6.svg": "Another front-facing straight-wing TIE, represented by 99.svg.",
    "starwars-4.svg": "An outline variant of the winged eye in starwars-28.svg.",
    "starwars-25.svg": "Enclosed variant of the Jedi wings. Kept the open crest and the feathered winged seal.",
    "starwars-27.svg": "Imperial cog already represented by 75.svg.",
    "starwars-32.svg": "The same straight-wing TIE silhouette and hub as 99.svg.",
    "starwars-36.svg": "Inverted winged-cog design. Kept the upright form in SW44.svg.",
    "starwars-37.svg": "Inverted top-down fighter from the same visual family as starwars-31.svg.",
    "starwars-46.svg": "Small Yoda face variant. Kept the expressive ear and eye detail of SW45.svg.",
    "starwars-47.svg": "Blank Yoda-shaped silhouette with no facial marks. SW45.svg represents Yoda.",
    "stoormtrooper text with guns.svg": "Crossed props and stacked lettering overwhelm the small helmet.",
    "SW19.svg": "Same starbird as starwars-24.svg with an added enclosing ring.",
    "SW20.svg": "Imperial cog already represented by 75.svg.",
    "SW41.svg": "Similar Wookiee portrait. SW40.svg has stronger mouth and cheek silhouettes.",
    "Symbol Boba Fett Mandalorian Crest.svg": "The pictured eagle insignia does not match the supplier's Boba Fett label.",
    "Symbol Raziel Clan.svg": "A Raziel clan mark from a different setting, outside this Star Wars selection.",
}
