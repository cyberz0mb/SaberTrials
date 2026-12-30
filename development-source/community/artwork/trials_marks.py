"""Project-drawn emblem geometry. Each drawing uses a 64-unit design grid."""

# Keep these IDs stable in saved cards and on the wire.
ORIGINALS = (
    (16, "Sentinel Beacon", "Saber Trials", "sentinel_beacon",
     '<path d="M29 10h6v8h-6zM19 11l4 5-5 5-4-6zm26 0 5 4-4 6-5-5z"/>'
     '<path d="M25 22h14l-3 12 5 14H23l5-14zM21 51h22l7 6H14z"/>'),
    (17, "Twin Suns", "Saber Trials", "twin_suns",
     '<circle cx="23" cy="27" r="14"/><circle cx="46" cy="15" r="8"/>'
     '<path d="M3 51l16-12 12 6 9-10 21 16-31-1-13 5z"/>'),
    (18, "Hyperlane", "Saber Trials", "hyperlane",
     '<path d="M7 37l23-24h12L16 37zm9 10 33-34h9L24 48zm10 7 19-20h12L39 54z"/>'),
    (19, "Prism Forge", "Saber Trials", "prism_forge",
     '<path fill-rule="evenodd" d="M32 5l12 13-12 15-12-15zm0 7-6 6 6 8 6-8z"/>'
     '<path d="M5 35h54L45 45h-8v5l7 7H20l7-7v-5h-7z"/>'),
    (20, "Ion Moth", "Starships", "ion_moth",
     '<path d="M29 23l3-16 3 16-1 17-2 11-2-11zM26 28 6 12l3 19 16 7zm12 0 20-16-3 19-16 7z'
     'M25 41 9 35l6 16 10-4zm14 0 16-6-6 16-10-4z"/>'),
    (21, "Ringrunner", "Starships", "ringrunner",
     '<path fill-rule="evenodd" d="M8 37c0-14 22-28 39-27 10 0 14 7 10 15l-6 3c4-8 1-12-6-12-14 0-31 12-31 21 0 4 3 6 8 6l-5 5c-6-1-9-5-9-11z"/>'
     '<path d="m16 56 15-23-9 1 5-5 13-2 16-5-7 11-17 8z"/>'),
    (22, "Comet Lance", "Unit Crests", "comet_lance",
     '<path d="M6 55 22 27l12-7-14 24zm15-3 20-18-6 12z"/>'
     '<path fill-rule="evenodd" d="m24 36 9-18 22-9-8 22-16 10zm12-8 4 2 7-11-11 5z"/>'),
    (23, "Gatekeeper", "Saber Trials", "gatekeeper",
     '<path d="M6 54V27L20 11h24l14 16v27H45V31l-9-8h-8l-9 8v23z"/>'
     '<path d="m26 45 6-9 6 9-6 10z"/>'),
    (24, "Talon Flight", "Unit Crests", "talon_flight",
     '<path d="M6 17h47L30 31H18l12-7H10zM14 33h33L28 44h-9l9-6H17zM21 47h19L27 57z"/>'),
    (25, "Echo Squadron", "Unit Crests", "echo_squadron",
     '<path fill="none" stroke="#000" stroke-width="5.6" stroke-linecap="round" d="M17 14a23 23 0 0 0 0 35m30-35a23 23 0 0 1 0 35M22 22a12 12 0 0 0 0 19m20-19a12 12 0 0 1 0 19"/>'
     '<path d="m32 23 6 9-6 22-6-22z"/>'),
    (26, "Rampart", "Unit Crests", "rampart",
     '<path fill-rule="evenodd" d="M8 13l10 4V9l10 4v7h8v-7l10-4v8l10-4v22c0 9-12 18-24 24C20 53 8 44 8 35zm8 14v8c1 5 8 11 16 16 8-5 15-11 16-16v-8l-16 8z"/>'),
    (27, "Kyber Spire", "Saber Trials", "kyber_spire",
     '<path d="m29 16 7-12 6 13-6 28-6-7zM13 32l2-9 9 6 4 17-9-4zm27 9 9-15 5 2-1 11-14 14zM12 48l19 6 6-4-4 10-12-4z"/>'),
    (28, "Nightwatch", "Unit Crests", "nightwatch",
     '<path fill-rule="evenodd" d="M6 12l25 10 1 6 1-6 25-10-5 27-21 18-21-18zm9 13 4 9 8 1-3-6zm34 0-9 4-3 6 8-1zM28 41l4 8 4-8-4 2z"/>'),
    (29, "Wayfinder", "Saber Trials", "wayfinder",
     '<path d="m36 6 1 19-7 5-4-6zM58 28 41 38l-7-4 5-7zM27 58l-1-19 7-5 4 6zM5 37l17-11 7 5-5 6z"/>'),
)

# The supplier's plain alphabet skips Q. This independent project-drawn letter
# ships *only in the optional set*, keeping the complete series together.
BLOCK_Q = ('<path fill-rule="evenodd" d="M31 7C14 7 6 15 6 30s8 24 25 24 25-9 25-24S48 7 31 7z'
           'm0 12c7 0 11 3 11 11s-4 12-11 12-11-4-11-12 4-11 11-11z"/>'
           '<path d="M30 34h12l17 21H44z"/>')


def svg(drawing):
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">' + drawing + '</svg>'
