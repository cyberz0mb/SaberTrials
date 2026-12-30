"""Fit the installed title artwork to the window in each renderer."""
from pathlib import Path
import shutil


def replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Unexpected splash source: " + old[:70])
    return text.replace(old, new)


def stage(tree):
    rd = tree / "codemp"
    src = Path(__file__).resolve().parents[1] / "development-source/compatibility/st_splash.h"
    shutil.copyfile(src, rd / "rd-common/st_splash.h")
    for name in ("rd-vanilla", "rd-rend2", "rd-vulkan"):
        path = rd / name / ("vk_init.cpp" if name == "rd-vulkan" else "tr_init.cpp")
        text = path.read_text()
        if '#include "../rd-common/st_splash.h"' in text:
            continue
        if name == "rd-vanilla":
            first = text.index("image_t *pImage;", text.index("void R_Splash()"))
            end = text.index("extern void", first)
            text = text[:first] + '''STSplashRect rect;
    image_t *pImage = ST_SplashImage(glConfig.vidWidth, glConfig.vidHeight,
        [](const char *path){ return R_FindImageFile(path, qfalse, qfalse, qfalse, GL_CLAMP_TO_EDGE); }, rect);
    if (!pImage) return;
    ''' + text[end:]
            text = replace(text, "RB_SetGL2D();\n\tif (pImage", """RB_SetGL2D();
    qglClearColor(0, 0, 0, 1);
    qglClear(GL_COLOR_BUFFER_BIT);
    qglViewport(rect.x, rect.y, rect.w, rect.h);
    if (pImage""")
            text = replace(text, "qglEnd();\n\n\tri.WIN_Present", "qglEnd();\n    qglViewport(0, 0, glConfig.vidWidth, glConfig.vidHeight);\n\n\tri.WIN_Present")
        elif name == "rd-rend2":
            text = replace(text, 'image_t *pImage = R_FindImageFile( "menu/splash", IMGTYPE_COLORALPHA, IMGFLAG_NONE);',
                           '''STSplashRect rect;
    image_t *pImage = ST_SplashImage(glConfig.vidWidth, glConfig.vidHeight,
        [](const char *path){ return R_FindImageFile(path, IMGTYPE_COLORALPHA, IMGFLAG_CLAMPTOEDGE | IMGFLAG_NO_COMPRESSION); }, rect);
    if (!pImage) return;
    qglViewport(rect.x, rect.y, rect.w, rect.h);''')
            text = replace(text, "RB_InstantTriangle();\n\n\tri.WIN_Present", "RB_InstantTriangle();\n    qglViewport(0, 0, glConfig.vidWidth, glConfig.vidHeight);\n\n\tri.WIN_Present")
            glsl = path.with_name("tr_glsl.cpp")
            glsl.write_text(replace(glsl.read_text(), "2.0 - (position.y * 0.5 + 0.5)", "1.0 - (position.y * 0.5 + 0.5)"))
        else:
            start = text.index("float\t", text.index("VkImageBlit", text.index("static void vk_render_splash")))
            end = text.index("if( !splashImage )", start)
            text = text[:start] + '''STSplashRect rect;
    splashImage = ST_SplashImage(gls.windowWidth, gls.windowHeight,
        [](const char *path){ return R_FindImageFile(path, IMGFLAG_CLAMPTOEDGE | IMGFLAG_NO_COMPRESSION | IMGFLAG_NOSCALE); }, rect);
    ''' + text[end:]
            text = replace(text, "splashImage->width, splashImage->height", "static_cast<int>(splashImage->uploadWidth), static_cast<int>(splashImage->uploadHeight)")
            text = replace(text, "vk.blitX0, vk.blitY0, 0", "rect.x, rect.y, 0")
            text = replace(text, "( gls.windowWidth - vk.blitX0 ), ( gls.windowHeight - vk.blitY0 ), 1", "rect.x + rect.w, rect.y + rect.h, 1")
            anchor = "Com_Memset( &imageBlit, 0, sizeof(imageBlit) );"
            text = replace(text, anchor, '''VkClearColorValue black = {};
    black.float32[3] = 1.0f;
    VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    qvkCmdClearColorImage(vk.cmd->command_buffer, imageBuffer, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
    vk_record_image_layout_transition(vk.cmd->command_buffer, imageBuffer, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 0);
    ''' + anchor)
            text = replace(text, "splashImage->handle, VK_IMAGE_ASPECT_COLOR_BIT, \n\t\tVK_IMAGE_LAYOUT_UNDEFINED",
                            "splashImage->handle, VK_IMAGE_ASPECT_COLOR_BIT, \n\t\tVK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL")
            anchor = "vk_record_image_layout_transition( vk.cmd->command_buffer, imageBuffer, VK_IMAGE_ASPECT_COLOR_BIT,\n\t\tVK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,"
            text = replace(text, anchor, '''vk_record_image_layout_transition(vk.cmd->command_buffer, splashImage->handle, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 0);
    ''' + anchor)
            for filename in ("vk_instance.cpp","vk_local.h"):
                source = path.with_name(filename)
                lines = source.read_text().splitlines(keepends=True)
                source.write_text("".join(line + (line.replace("CmdBlitImage","CmdClearColorImage") if "CmdBlitImage" in line else "") for line in lines))
        path.write_text('#include "../rd-common/st_splash.h"\n' + text)
    vk = rd / "rd-vulkan"
    for name, old, new in (
        ("tr_local.h", "} imgFlags_t;", "    IMGFLAG_SPLASH_BLIT = 0x0400,\n} imgFlags_t;"),
        ("vk_init.cpp", "IMGFLAG_NO_COMPRESSION | IMGFLAG_NOSCALE); }, rect)",
         "IMGFLAG_NO_COMPRESSION | IMGFLAG_NOSCALE | IMGFLAG_SPLASH_BLIT); }, rect)"),
        ("vk_image.cpp", "desc.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;",
         "desc.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;\n"
         "        if (image->flags & IMGFLAG_SPLASH_BLIT) desc.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;"),
    ):
        path = vk / name
        text = path.read_text()
        if new not in text:
            path.write_text(replace(text, old, new))
