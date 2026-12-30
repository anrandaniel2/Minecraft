// =============================================================================
// OBSIDIAN - Block geometry tables & meshing decision rules
// -----------------------------------------------------------------------------
// Canonical cube face corner tables (outward CCW winding), cross-plant quads,
// liquid surface heights and the face-culling policy shared by the section
// mesher. Kept data-driven so custom resource-pack geometry (Milestone 8) can
// replace the cube table per block without touching the mesher.
// =============================================================================
#pragma once

#include "world/blocks/block_def.h"
#include "world/meshing/terrain_vertex.h"
#include <cstdint>

namespace obsidian::world {

// Corner positions (unit cube, local 0..1) for each face, ordered so that
// (v1-v0)x(v2-v0) points out of the block. Index with FACE_*.
extern const float kFaceCorners[FACE_COUNT][4][3];

// Outward normal per face.
extern const float kFaceNormals[FACE_COUNT][3];

// UV orientation per face corner: maps corner index -> (u,v) tile coords.
// Sides keep the texture upright; top/bottom map x/z directly.
extern const float kFaceUVs[FACE_COUNT][4][2];

// True when the face of `cur` toward `neigh` should emit geometry.
// `neighborWaterloggedOnly` marks cells whose water comes from the overlay
// layer (their solid block still occludes its own faces).
bool should_draw_face(const BlockDef& cur, uint32_t curId,
                      const BlockDef* neigh, uint32_t neighId);

// Height of a liquid's top surface (in block units 0..1) given whether the
// block above carries the same liquid. Full cube (1.0) when submerged.
float liquid_surface_height(const BlockDef& liquid, bool sameAbove);

} // namespace obsidian::world
