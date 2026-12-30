// OBSIDIAN - Block geometry tables implementation.
#include "world/meshing/block_geometry.h"
#include "world/meshing/terrain_vertex.h"

namespace obsidian::world {

// CCW from outside. Verified: cross(v1-v0, v2-v0) == outward normal.
const float kFaceCorners[FACE_COUNT][4][3] = {
    // FACE_DOWN (-Y): normal (0,-1,0)
    {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    // FACE_UP (+Y): normal (0,1,0)
    {{0,1,0},{0,1,1},{1,1,1},{1,1,0}},
    // FACE_NORTH (-Z): normal (0,0,-1)
    {{1,0,0},{0,0,0},{0,1,0},{1,1,0}},
    // FACE_SOUTH (+Z): normal (0,0,1)
    {{0,0,1},{1,0,1},{1,1,1},{0,1,1}},
    // FACE_WEST (-X): normal (-1,0,0)
    {{0,0,0},{0,0,1},{0,1,1},{0,1,0}},
    // FACE_EAST (+X): normal (1,0,0)
    {{1,0,1},{1,0,0},{1,1,0},{1,1,1}},
};

const float kFaceNormals[FACE_COUNT][3] = {
    {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1}, {-1,0,0}, {1,0,0},
};

// (u,v) per corner; v measured from the top of the tile (v=0 top).
const float kFaceUVs[FACE_COUNT][4][2] = {
    // down: map x/z; up: map x/z; sides: u along horizontal edge, v vertical.
    {{0,1},{1,1},{1,0},{0,0}}, // down
    {{0,0},{0,1},{1,1},{1,0}}, // up
    {{0,1},{1,1},{1,0},{0,0}}, // north
    {{0,1},{1,1},{1,0},{0,0}}, // south
    {{0,1},{1,1},{1,0},{0,0}}, // west
    {{0,1},{1,1},{1,0},{0,0}}, // east
};

bool should_draw_face(const BlockDef& cur, uint32_t curId,
                      const BlockDef* neigh, uint32_t neighId) {
    if (!neigh) return true;                       // unloaded / air
    if (neigh->air || !neigh->renderable) return true;
    if (neigh->opaque && neigh->shape == RenderShape::Cube) return false;
    // Same fluid merges: no internal water faces. Same glass merges too.
    if (curId == neighId &&
        (cur.liquid || cur.transparency == Transparency::Transparent)) return false;
    // A solid transparent block (glass/ice) against water: draw both sides.
    return true;
}

float liquid_surface_height(const BlockDef& liquid, bool sameAbove) {
    if (sameAbove) return 1.0f; // submerged or stacked column: full cube
    // Standing liquid surface sits 2/16 below the block top (Bedrock look).
    (void)liquid;
    return 0.875f;
}

} // namespace obsidian::world
