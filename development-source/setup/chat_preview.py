"""Migrate older localized menus that reserved half the screen for legacy chat."""
from pathlib import Path
import shutil


def stage(ui):
    canonical = Path(__file__).resolve().parent
    draw = ui / "ui_st_setup_draw.inc"
    text = draw.read_text()
    before = text
    text = text.replace('const int groupColumns=group=="Chat"?1:columns;', 'const int groupColumns=columns;')
    text = text.replace('SSUI_ChatSetting(ssui.setting)?0:std::max', 'std::max')
    start = next((mark for mark in (" float chatTop=", " const bool chatPreview=") if mark in text), None)
    if start:
        src = (canonical / draw.name).read_text()
        section = src[src.index(" for(int i:rows){"):src.index(" SSUI_Scrollbar(top,bottom")]
        if "int i,bool compact)" not in text:
            section = section.replace(",ry,i,compact)", ",ry,i)")
        text = text[:text.index(start)] + section + text[text.index(" SSUI_Scrollbar(top,bottom", text.index(start)):]
    if text != before:
        draw.write_text(text)
    source=canonical / "ui_st_chat_preview.inc"
    target=ui / source.name
    if not target.is_file() or source.read_bytes()!=target.read_bytes():
        shutil.copyfile(source,target)
