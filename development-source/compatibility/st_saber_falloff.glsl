// Zero value and zero slope at the outer radius keep the broader pool from
// outlining itself. A surface at the source keeps its original peak intensity.
float ST_SaberFalloff(float squaredDistanceOverRadiusSquared)
{
    float edge = max(1.0 - squaredDistanceOverRadiusSquared, 0.0);
    return edge * edge / (1.0 + 1.35 * squaredDistanceOverRadiusSquared);
}
