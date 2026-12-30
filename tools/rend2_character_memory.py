"""Stage the Rend2 character texture memory fixes on the Windows engine tree."""
from pathlib import Path


def stage_character_memory(tree):
    base = Path(__file__).resolve().parents[1] / "development-source/compatibility"
    folder = Path(tree) / "codemp/rd-rend2"
    path = folder / "tr_image.cpp"
    original = text = path.read_text()

    def replace(old, new):
        nonlocal text
        if new in text:
            return
        if text.count(old) != 1:
            raise ValueError(f"Unexpected Rend2 image loader near {old!r}")
        text = text.replace(old, new)

    replace('#include "glext.h"', '#include "glext.h"\n#include "st_character_memory.inc"')

    # Only consume a disposable RGBA buffer. Keep the public entry point for
    # reused pixels, render targets and procedurally generated textures.
    args = "const char *name, byte *pic, int width, int height, imgType_t type, int flags, int internalFormat"
    replace(f"image_t *R_CreateImage( {args} ) {{",
            f"static image_t *R_CreateImageData( {args}, bool disposable ) {{")
    marker = "/*\n================\nR_Create2DImageArray"
    replace(marker, f"""image_t *R_CreateImage( {args} ) {{
    return R_CreateImageData(name, pic, width, height, type, flags, internalFormat, false);
}}

""" + marker)
    signature = "static void Upload32( byte *data, int width, int height, imgType_t type, int flags,"
    replace(signature, signature + " bool disposable,")
    call = "Upload32( pic, image->width, image->height, image->type, image->flags,"
    replace(call, call + " disposable,")
    allocation = "scaledBuffer = (byte *)ri.Hunk_AllocateTempMemory( sizeof( unsigned ) * scaled_width * scaled_height );"
    replace(allocation + "\n\n\t//\n\t// scan the texture",
            """// The file loader releases these pixels immediately after upload.
    // Never alias a caller-owned buffer or a differently sized resample.
    if (disposable && width == scaled_width && height == scaled_height)
        scaledBuffer = data;
    else
        """ + allocation + "\n\n\t//\n\t// scan the texture")
    release = "if ( scaledBuffer != 0 )\n\t\tri.Hunk_FreeTempMemory( scaledBuffer );"
    start, end = text.index(signature), text.index("static void EmptyTexture(")
    body = text[start:end]
    copy = "\t\tCom_Memcpy (scaledBuffer, data, width*height*4);"
    body = body.replace(copy, "\t\tif (scaledBuffer != data) Com_Memcpy (scaledBuffer, data, width*height*4);")
    body = body.replace(release, "if (scaledBuffer && scaledBuffer != data)\n\t\tri.Hunk_FreeTempMemory( scaledBuffer );")
    if "if (scaledBuffer && scaledBuffer != data)" not in body or "if (scaledBuffer != data)" not in body:
        raise ValueError("Unexpected Upload32 copy or release")
    text = text[:start] + body + text[end:]

    # Preserve the weather and daylight staging anchors. Skip the sky path
    # for character textures, which have no alternate daylight face.
    weather = 'if (!Q_stricmpn(name, "gfx/stweather/", 14)) {'
    replace(weather, "if (!ST_CanDecodeCharacter(name)) return NULL;\n        " + weather)
    generate = "if (r_normalMapping->integer && !(type == IMGTYPE_NORMAL) &&"
    replace(generate, """ST_FitCharacterImage(name, pic, width, height,
                         type == IMGTYPE_NORMAL || type == IMGTYPE_NORMALHEIGHT);
    """ + generate)
    sky = "image_t *daylightFace = ST_CreateDaylightSky("
    replace(sky, """if (ST_CharacterImage(name)) {
        image = R_CreateImageData(name, pic, width, height, type, loadFlags, internalFormat, true);
        Z_Free(pic);
        return image;
    }
    """ + sky)
    replace("R_CreateImage( normalName, normalPic, normalWidth, normalHeight, IMGTYPE_NORMAL, normalFlags, 0 );",
            "R_CreateImageData(normalName, normalPic, normalWidth, normalHeight, IMGTYPE_NORMAL, normalFlags, 0, true);")
    packed = "R_LoadImage(packedImageName, &packedPic, &packedWidth, &packedHeight);"
    replace(packed, "if (!ST_CanDecodeCharacter(packedImageName)) return;\n\t" + packed)
    replace("GLint swizzle[4] = { GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA };",
            """ST_FitCharacterImage(packedImageName, packedPic, packedWidth, packedHeight, false);
    GLint swizzle[4] = { GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA };""")
    replace("R_CreateImage(packedName, packedPic, packedWidth, packedHeight, IMGTYPE_COLORALPHA, flags & ~IMGFLAG_SRGB, 0);",
            "R_CreateImageData(packedName, packedPic, packedWidth, packedHeight, IMGTYPE_COLORALPHA, flags & ~IMGFLAG_SRGB, 0, true);")

    # Spec/gloss previously allocated a second image and leaked it. Transform
    # the original pixels, then free them with the matching decoder allocator.
    spec = "R_LoadImage(specImageName, &specPic, &specWidth, &specHeight);"
    replace(spec, "if (!ST_CanDecodeCharacter(specImageName)) return NULL;\n\t" + spec)
    replace("byte *sdrSpecPic = (byte *)ri.Hunk_AllocateTempMemory(sizeof(unsigned) * specWidth * specHeight);",
            "ST_FitCharacterImage(specImageName, specPic, specWidth, specHeight, false);")
    for channel in range(3):
        replace(f"sdrSpecPic[i + {channel}] = FloatToByte(", f"specPic[i + {channel}] = FloatToByte(")
    replace("\t\tsdrSpecPic[i + 3] = specPic[i + 3];\n\t}\n\tri.Hunk_FreeTempMemory(specPic);\n\n"
            "\treturn R_CreateImage(sdrName, sdrSpecPic, specWidth, specHeight, IMGTYPE_COLORALPHA, flags & ~IMGFLAG_SRGB, 0);",
            """    }
    image = R_CreateImageData(sdrName, specPic, specWidth, specHeight, IMGTYPE_COLORALPHA, flags & ~IMGFLAG_SRGB, 0, true);
    Z_Free(specPic);
    return image;""")
    replace("currentColor[2] = ByteToFloat(specPic[i + 2]);",
            "currentColor[2] = ByteToFloat(specPic[i + 2]);\n        if (!(specPic[i] | specPic[i+1] | specPic[i+2])) continue;")

    for name in ("st_character_memory.h", "st_character_memory.inc"):
        dest = folder / name
        data = (base / name).read_bytes()
        if not dest.exists() or dest.read_bytes() != data:
            dest.write_bytes(data)
    if text != original:
        path.write_text(text, newline="\n")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    stage_character_memory(parser.parse_args().engine)
