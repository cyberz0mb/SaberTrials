"""Stage the channel chat painter and its Windows Unicode rasterizer."""
from pathlib import Path


SOURCE = Path(__file__).resolve().parents[1] / "development-source"


def stage_engine(tree):
    client = Path(tree) / "codemp/client"
    for name, folder in (("cl_focus_chat.inc", "chat"), ("st_chat_raster.h", "translator"),
                         ("cl_st_chat_text.inc", "translator")):
        text = (SOURCE / folder / name).read_text(encoding="utf-8")
        if name == "cl_st_chat_text.inc":
            # Combined clients include the later saved-color feature. The older
            # translator overlay also builds against the original entry point.
            if not (client / "cl_st_chat_color.h").is_file():
                raise ValueError("Combined chat source is missing saved color support")
            text = text.replace('#include "st_chat_raster.h"', '#include "st_chat_raster.h"\n#include "cl_st_chat_color.h"')
            old = "    stChatLayoutRequest_t request={31,shown,"
            if text.count(old) != 1:
                raise ValueError("Chat input color anchor changed")
            text = text.replace(old, "    const std::string colored=ST_ChatColorPrefix()+shown;\n"
                                     "    stChatLayoutRequest_t request={31,colored.c_str(),")
        target = client / name
        if target.read_text(encoding="utf-8") != text:
            target.write_text(text, encoding="utf-8")
