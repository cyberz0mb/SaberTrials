"""Add TaystJK's cl_pureBaseBypass setting to the Saber Trials multiplayer engine.

Ported from TaystJK (https://github.com/taysta/TaystJK), GPLv2:
  d376304c07aeb5d324354f8a78c7f44f83237b25 (merge of c773dba5) cl_pureBaseBypass
  1e79929cc2dceda8f27faf5b099a0029c3adcf17 switchable bypass
  0820887800d30f139bfdd18d9ace5b0a4263399a and
  493d31ea08af1fdc7c35cc12c51a7207ccf57755 original pure base change

TaystJK's protocolswitch branch selects assets2.pk3 for protocol 25. This engine
only speaks protocol 26, so the retail assets3.pk3 is always used.
"""
import argparse
from pathlib import Path

PORTED = "// Ported from TaystJK (GPLv2), https://github.com/taysta/TaystJK commit d376304c"

EDITS = {
    "client/client.h": [(
        "extern int cl_connectedToPureServer;",
        "extern int cl_connectedToPureServer;\nextern cvar_t *cl_pureBaseBypass;",
    )],
    "client/cl_main.cpp": [(
        "void CL_Init( void ) {",
        "cvar_t *cl_pureBaseBypass;\n\nvoid CL_Init( void ) {",
    ), (
        '\tcl_motd = Cvar_Get ("cl_motd", "1", CVAR_ARCHIVE_ND, "Display welcome message from master server on the bottom of connection screen" );',
        '\tcl_motd = Cvar_Get ("cl_motd", "1", CVAR_ARCHIVE_ND, "Display welcome message from master server on the bottom of connection screen" );\n'
        '\tcl_pureBaseBypass = Cvar_Get( "cl_pureBaseBypass", "1", CVAR_ARCHIVE, "Bypass pure checks on pure base servers, takes effect on next connect" );',
    )],
    "client/cl_parse.cpp": [(
        '''	s = Info_ValueForKey( systemInfo, "sv_paks" );
	t = Info_ValueForKey( systemInfo, "sv_pakNames" );
	FS_PureServerSetLoadedPaks( s, t );
''',
        '''	FS_SetPureBaseBypass( cl_pureBaseBypass->integer ? qtrue : qfalse );
	if ( !cl_pureBaseBypass->integer ) {
		s = Info_ValueForKey( systemInfo, "sv_paks" );
		t = Info_ValueForKey( systemInfo, "sv_pakNames" );
		FS_PureServerSetLoadedPaks( s, t );
	}
''',
    )],
    "qcommon/qcommon.h": [(
        "const char *FS_ReferencedPakPureChecksums( void );",
        "void FS_SetPureBaseBypass( qboolean enabled );\nconst char *FS_ReferencedPakPureChecksums( void );",
    )],
    "qcommon/files.cpp": [(
        '''/*
=====================
FS_ReferencedPakPureChecksums
''',
        PORTED + '''
static qboolean fs_pureBaseBypass = qfalse;

void FS_SetPureBaseBypass( qboolean enabled )
{
	fs_pureBaseBypass = enabled;
}

/*
=====================
FS_ReferencedPakPureChecksums
''',
    ), (
        '''	int nFlags, numPaks, checksum;

	info[0] = 0;

	checksum = fs_checksumFeed;
	numPaks = 0;
	for (nFlags = FS_CGAME_REF; nFlags; nFlags = nFlags >> 1) {
''',
        '''	int nFlags, numPaks, checksum;
	const qboolean bypass = fs_pureBaseBypass;

	info[0] = 0;

	checksum = fs_checksumFeed;
	numPaks = 0;
	search = NULL;

	if ( bypass ) {
		// Answer with the retail packs only, starting at assets3.pk3.
		for ( search = fs_searchpaths ; search ; search = search->next ) {
			if ( search->pack && search->pack->checksum == -1342311474 ) {
				search->pack->referenced = FS_GENERAL_REF | FS_UI_REF | FS_CGAME_REF;
				break;
			}
		}
	}

	for (nFlags = FS_CGAME_REF; nFlags; nFlags = nFlags >> 1) {
''',
    ), (
        '''		for ( search = fs_searchpaths ; search ; search = search->next ) {
			// is the element a pak file and has it been referenced based on flag?
			if ( search->pack && (search->pack->referenced & nFlags)) {
				Q_strcat( info, sizeof( info ), va("%i ", search->pack->pure_checksum ) );
				if (nFlags & (FS_CGAME_REF | FS_UI_REF)) {
					break;
				}
				checksum ^= search->pack->pure_checksum;
				numPaks++;
''',
        '''		if ( !bypass ) {
			search = fs_searchpaths;
		}
		for ( ; search ; search = search->next ) {
			// is the element a pak file and has it been referenced based on flag?
			if ( search->pack && (search->pack->referenced & nFlags)) {
				Q_strcat( info, sizeof( info ), va("%i ", search->pack->pure_checksum ) );
				if (nFlags & (FS_CGAME_REF | FS_UI_REF)) {
					break;
				}
				checksum ^= search->pack->pure_checksum;
				numPaks++;
				if ( bypass && search->pack->checksum == 1767559464 ) {
					break;	// assets0.pk3
				}
''',
    )],
}


def stage(tree):
    root = Path(tree) / "codemp"
    staged = {}
    for name, edits in EDITS.items():
        path = root / name
        data = path.read_bytes().decode("latin-1")
        eol = "\r\n" if "\r\n" in data else "\n"
        text = data.replace("\r\n", "\n")
        for old, new in edits:
            if new in text:
                continue
            if text.count(old) != 1:
                raise ValueError(f"Missing pure base insertion point in {path}: {old.strip().splitlines()[0]}")
            text = text.replace(old, new)
        staged[path] = text.replace("\n", eol).encode("latin-1")
    # Write only once every edit has been located.
    for path, data in staged.items():
        if path.read_bytes() != data:
            path.write_bytes(data)
    return [path.relative_to(tree).as_posix() for path in staged]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path, help="Prepared engine source directory")
    print("\n".join(stage(parser.parse_args().tree)))
