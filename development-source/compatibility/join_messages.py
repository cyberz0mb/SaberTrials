"""Handle early messages while the MP client is waiting for its first gamestate."""


def replace_once(source, old, new):
    if new in source:
        return source
    if source.count(old) != 1:
        raise ValueError("Unexpected client join parser: " + old[:65])
    return source.replace(old, new)


def stage(tree):
    client = tree / "codemp/client"
    header = client / "client.h"
    old = header.read_text()
    new = replace_once(old, "} clientConnection_t;",
                       "    bool retriedInitialMessage;\n} clientConnection_t;")
    if new != old:
        header.write_text(new)

    parser = client / "cl_parse.cpp"
    old = parser.read_text()
    new = replace_once(old, "void CL_ParseServerMessage( msg_t *msg ) {", """static bool CL_WaitingForInitialGamestate() {
    return cls.state == CA_CONNECTED && !clc.demoplaying && !cl.gameState.dataCount;
}

void CL_ParseServerMessage( msg_t *msg ) {
    const int previousAck = clc.reliableAcknowledge;
    int previousCommand = -1;""")
    new = replace_once(new, "if ( !svc_strings[cmd] )", "if ( cmd < 0 || cmd >= ARRAY_LEN(svc_strings) || !svc_strings[cmd] )")
    new = replace_once(new, 'Com_Error (ERR_DROP,"CL_ParseServerMessage: Illegible server message\\n");', """// Before the first gamestate, our normal packet acknowledges the received
            // sequence with serverId zero. Stock servers use this to resend the
            // gamestate. Never try to continue parsing an unknown record.
            if (CL_WaitingForInitialGamestate() && previousCommand == -1 && !clc.retriedInitialMessage) {
                clc.retriedInitialMessage = true;
                clc.reliableAcknowledge = previousAck;
                Com_Printf("Dropped unreadable initial server message (command %d, sequence %d). Waiting for gamestate.\\n",
                           cmd, clc.serverMessageSequence);
                CL_WritePacket();
                return;
            }
            Com_Error(ERR_DROP, "Unreadable server message (command %d after %s, byte %d of %d, sequence %d).",
                      cmd, previousCommand < 0 ? "header" : svc_strings[previousCommand],
                      msg->readcount, msg->cursize, clc.serverMessageSequence);""")
    new = replace_once(new, "case svc_snapshot:\n\t\t\tCL_ParseSnapshot( msg );", """case svc_snapshot:
            // A snapshot can beat the fragmented gamestate to a new client.
            // Its entity baselines and player's game directory aren't known yet.
            if (CL_WaitingForInitialGamestate()) {
                SHOWNET(msg, "waiting for initial gamestate");
                return;
            }
            CL_ParseSnapshot( msg );""")
    new = replace_once(new, "CGVM_MapChange();\n\t\t\tbreak;\n\t\t}",
                       "CGVM_MapChange();\n\t\t\tbreak;\n\t\t}\n\t\tpreviousCommand = cmd;")
    if new != old:
        parser.write_text(new)
