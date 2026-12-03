"""Update just the Chat section on older, localized Setup checkpoints."""
from pathlib import Path
import shutil


def stage(ui):
    canonical = Path(__file__).resolve().parent
    draw = ui / "ui_st_setup_draw.inc"
    text = draw.read_text()
    if "SSUI_ChatPreview(chatTop,chatBottom)" not in text:
        start = " const bool chatPreview="
        end = " SSUI_Scrollbar(top,bottom,"
        updated = (canonical / draw.name).read_text()
        draw.write_text(text[:text.index(start)] +
                        updated[updated.index(" float chatTop="):updated.index(end)] +
                        text[text.index(end):])
    shutil.copyfile(canonical / "ui_st_chat_preview.inc", ui / "ui_st_chat_preview.inc")
