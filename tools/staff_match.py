"""Apply the signed staff match operations to a platform's existing engine sources."""
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
STAFF = ROOT / "development-source/staff/codemp"

def edit(path, change):
    old = path.read_bytes()
    newline = "\r\n" if b"\r\n" in old else "\n"
    s = old.decode("utf-8").replace("\r\n", "\n")
    new = change(s)
    if new != s:
        path.write_bytes(new.replace("\n", newline).encode("utf-8"))

def insert(s, anchor, new):
    if new in s:
        return s
    if s.count(anchor) != 1:
        raise ValueError(f"Expected one anchor: {anchor!r} ({s.count(anchor)})")
    return s.replace(anchor,new)

def stage(tree,client=False):
    tree=Path(tree)
    edit(tree/"staff/st_staff_game_api.h",lambda s:insert(s,"ST_CMD_RESOLVE_AIM, ST_CMD_TOURNAMENT","ST_CMD_RESOLVE_AIM, ST_CMD_TOURNAMENT, ST_CMD_MATCH"))
    def protocol(s):
        if "r.command>ST_CMD_GHOST_TOGGLE" not in s:
            s=insert(s,"r.command>ST_CMD_TOURNAMENT","r.command>ST_CMD_MATCH")
        return insert(s," if(r.command==ST_CMD_TOURNAMENT)",''' if(r.command==ST_CMD_MATCH) {
  if(n==1)return r.args[0]=="restart";
  if(n!=2)return false;
  const auto& op=r.args[0];
  return op=="maps" || op=="map" || op=="mode" || op=="timelimit" || op=="fraglimit" || op=="announce";
 }
 if(r.command==ST_CMD_TOURNAMENT)''')
    edit(tree/"staff/st_staff_protocol.cpp",protocol)
    def server(s):
        s=insert(s,'#include "sv_staff.h"','#include "sv_staff.h"\n#include <algorithm>\n#include <iterator>\n#include <cctype>\nextern char **FS_ListFilteredFiles(const char*,const char*,char*,int*);')
        s=insert(s,'std::string Run(const STVerifiedAction&','#include "sv_staff_match.inc"\nstd::string Run(const STVerifiedAction&')
        s=insert(s,' case ST_CMD_WHOAMI:ok=true;', ' case ST_CMD_MATCH:return ManageMatch(a,ok);\n case ST_CMD_WHOAMI:ok=true;')
        return insert(s,' case ST_CMD_TOURNAMENT:name=', ' case ST_CMD_MATCH:if(!strcmp(action.args[0],"maps"))return;name=action.args[0];break;\n case ST_CMD_TOURNAMENT:name=')
    edit(tree/"server/sv_staff.cpp",server)
    files=["server/sv_staff_match.inc"]
    if client:
        files.append("client/cl_staff_match.inc")
        def frontend(s):
            s=insert(s,'#include "cl_staff_picker.inc"','#include "cl_staff_match.inc"\n#include "cl_staff_picker.inc"')
            s=insert(s,'  if(cmd==ST_CMD_RESOLVE', '  if(cmd==ST_CMD_MATCH){MatchReply(ok,message);return true;}\n  if(cmd==ST_CMD_RESOLVE') if 'if(cmd==ST_CMD_MATCH)' not in s else s
            return insert(s,' CL_AccountInit();',' CL_AccountInit();\n for(const char* name:{"st_staffmenu","st_staffui","st_map","st_mode","st_fraglimit","st_timelimit","st_announce","st_restart"})\n  Cmd_AddCommand(name,CL_MatchCommand,"Authenticated match management");')
        edit(tree/"client/cl_staff.cpp",frontend)
    for name in files:
        if (tree/name).resolve()!=(STAFF/name).resolve():
            shutil.copyfile(STAFF/name,tree/name)
    from live_match_update import staff_engine
    staff_engine(tree)
