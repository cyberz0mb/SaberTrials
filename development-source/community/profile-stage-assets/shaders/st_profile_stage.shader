st/profile_stage/deck
{
    cull disable
    {
        clampmap gfx/st_profile_stage/deck.png
        rgbGen vertex
    }
    {
        clampmap gfx/st_profile_stage/softbox.png
        tcGen environment
        blendFunc add
        rgbGen identity
    }
}
st/profile_stage/rim
{
    cull disable
    {
        map gfx/st_profile_stage/rim.png
        rgbGen vertex
    }
}
st/profile_stage/reflection
{
    cull disable
    sort additive
    {
        clampmap gfx/st_profile_stage/floor.png
        blendFunc add
        rgbGen identity
    }
}
st/profile_stage/contact
{
    cull disable
    sort decal
    {
        clampmap gfx/st_profile_stage/contact.png
        blendFunc blend
        rgbGen vertex
        alphaGen vertex
    }
}
st/profile_stage/exposure
{
    nopicmip
    nomipmaps
    {
        clampmap gfx/st_profile_stage/exposure.png
        blendFunc GL_DST_COLOR GL_ONE
        rgbGen vertex
    }
}
