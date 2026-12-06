/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-texture-mappings.h"

const MeshSkinMapping mesh_skin_cape_layout[2] = {
  { { 22, 2, 2, 32, FALSE, FALSE },
    { 0, 2, 2, 32, FALSE, FALSE },
    { 2, 0, 20, 2, FALSE, FALSE },
    { 22, 0, 20, 2, TRUE, FALSE },
    { 2, 2, 20, 32, FALSE, FALSE },
    { 24, 2, 20, 32, FALSE, FALSE },
    MESH_CAPE_TEXTURE,
    TRUE },
  { { 11, 1, 1, 16, FALSE, FALSE },
    { 0, 1, 1, 16, FALSE, FALSE },
    { 1, 0, 10, 1, FALSE, FALSE },
    { 11, 0, 10, 1, TRUE, FALSE },
    { 1, 1, 10, 16, FALSE, FALSE },
    { 12, 1, 10, 16, FALSE, FALSE },
    MESH_CAPE_TEXTURE,
    TRUE }
};

const MeshSkinMapping mesh_skin_head = {
  { 16, 8, 8, 8, FALSE, FALSE },
  { 0, 8, 8, 8, FALSE, FALSE },
  { 8, 0, 8, 8, FALSE, FALSE },
  { 16, 0, 8, 8, TRUE, FALSE },
  { 8, 8, 8, 8, FALSE, FALSE },
  { 24, 8, 8, 8, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_head_cover = {
  { 48, 8, 8, 8, FALSE, FALSE },
  { 32, 8, 8, 8, FALSE, FALSE },
  { 40, 0, 8, 8, FALSE, FALSE },
  { 48, 0, 8, 8, TRUE, FALSE },
  { 40, 8, 8, 8, FALSE, FALSE },
  { 56, 8, 8, 8, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_torso = {
  { 28, 20, 4, 12, FALSE, FALSE },
  { 16, 20, 4, 12, FALSE, FALSE },
  { 20, 16, 8, 4, FALSE, FALSE },
  { 28, 16, 8, 4, TRUE, FALSE },
  { 20, 20, 8, 12, FALSE, FALSE },
  { 32, 20, 8, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_torso_cover = {
  { 28, 36, 4, 12, FALSE, FALSE },
  { 16, 36, 4, 12, FALSE, FALSE },
  { 20, 32, 8, 4, FALSE, FALSE },
  { 28, 32, 8, 4, TRUE, FALSE },
  { 20, 36, 8, 12, FALSE, FALSE },
  { 32, 36, 8, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_left_arm_old_classic = {
  { 40, 20, 4, 12, FALSE, TRUE },
  { 48, 20, 4, 12, FALSE, TRUE },
  { 44, 16, 4, 4, FALSE, TRUE },
  { 48, 16, 4, 4, TRUE, TRUE },
  { 44, 20, 4, 12, FALSE, TRUE },
  { 52, 20, 4, 12, FALSE, TRUE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_left_arm_old_slim = {
  { 40, 20, 4, 12, FALSE, TRUE },
  { 47, 20, 4, 12, FALSE, TRUE },
  { 44, 16, 3, 4, FALSE, TRUE },
  { 47, 16, 3, 4, TRUE, TRUE },
  { 44, 20, 3, 12, FALSE, TRUE },
  { 51, 20, 3, 12, FALSE, TRUE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_left_arm_classic = {
  { 40, 52, 4, 12, FALSE, FALSE },
  { 32, 52, 4, 12, FALSE, FALSE },
  { 36, 48, 4, 4, FALSE, FALSE },
  { 40, 48, 4, 4, TRUE, FALSE },
  { 36, 52, 4, 12, FALSE, FALSE },
  { 44, 52, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_left_arm_slim = {
  { 39, 52, 4, 12, FALSE, FALSE },
  { 32, 52, 4, 12, FALSE, FALSE },
  { 36, 48, 3, 4, FALSE, FALSE },
  { 39, 48, 3, 4, TRUE, FALSE },
  { 36, 52, 3, 12, FALSE, FALSE },
  { 43, 52, 3, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_left_arm_cover_classic = {
  { 56, 52, 4, 12, FALSE, FALSE },
  { 48, 52, 4, 12, FALSE, FALSE },
  { 52, 48, 4, 4, FALSE, FALSE },
  { 56, 48, 4, 4, TRUE, FALSE },
  { 52, 52, 4, 12, FALSE, FALSE },
  { 60, 52, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_left_arm_cover_slim = {
  { 55, 52, 4, 12, FALSE, FALSE },
  { 48, 52, 4, 12, FALSE, FALSE },
  { 52, 48, 3, 4, FALSE, FALSE },
  { 55, 48, 3, 4, TRUE, FALSE },
  { 52, 52, 3, 12, FALSE, FALSE },
  { 59, 52, 3, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_right_arm_old_classic = {
  { 48, 20, 4, 12, FALSE, FALSE },
  { 40, 20, 4, 12, FALSE, FALSE },
  { 44, 16, 4, 4, FALSE, FALSE },
  { 48, 16, 4, 4, TRUE, FALSE },
  { 44, 20, 4, 12, FALSE, FALSE },
  { 52, 20, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_right_arm_old_slim = {
  { 47, 20, 4, 12, FALSE, FALSE },
  { 40, 20, 4, 12, FALSE, FALSE },
  { 44, 16, 3, 4, FALSE, FALSE },
  { 47, 16, 3, 4, TRUE, FALSE },
  { 44, 20, 3, 12, FALSE, FALSE },
  { 51, 20, 3, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_right_arm_classic = {
  { 48, 20, 4, 12, FALSE, FALSE },
  { 40, 20, 4, 12, FALSE, FALSE },
  { 44, 16, 4, 4, FALSE, FALSE },
  { 48, 16, 4, 4, TRUE, FALSE },
  { 44, 20, 4, 12, FALSE, FALSE },
  { 52, 20, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_right_arm_slim = {
  { 47, 20, 4, 12, FALSE, FALSE },
  { 40, 20, 4, 12, FALSE, FALSE },
  { 44, 16, 3, 4, FALSE, FALSE },
  { 47, 16, 3, 4, TRUE, FALSE },
  { 44, 20, 3, 12, FALSE, FALSE },
  { 51, 20, 3, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_right_arm_cover_classic = {
  { 48, 36, 4, 12, FALSE, FALSE },
  { 40, 36, 4, 12, FALSE, FALSE },
  { 44, 32, 4, 4, FALSE, FALSE },
  { 48, 32, 4, 4, TRUE, FALSE },
  { 44, 36, 4, 12, FALSE, FALSE },
  { 52, 36, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_right_arm_cover_slim = {
  { 47, 36, 4, 12, FALSE, FALSE },
  { 40, 36, 4, 12, FALSE, FALSE },
  { 44, 32, 3, 4, FALSE, FALSE },
  { 47, 32, 3, 4, TRUE, FALSE },
  { 44, 36, 3, 12, FALSE, FALSE },
  { 51, 36, 3, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_right_leg = {
  { 8, 20, 4, 12, FALSE, FALSE },
  { 0, 20, 4, 12, FALSE, FALSE },
  { 4, 16, 4, 4, FALSE, FALSE },
  { 8, 16, 4, 4, TRUE, FALSE },
  { 4, 20, 4, 12, FALSE, FALSE },
  { 12, 20, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_right_leg_cover = {
  { 8, 36, 4, 12, FALSE, FALSE },
  { 0, 36, 4, 12, FALSE, FALSE },
  { 4, 32, 4, 4, FALSE, FALSE },
  { 8, 32, 4, 4, TRUE, FALSE },
  { 4, 36, 4, 12, FALSE, FALSE },
  { 12, 36, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};

const MeshSkinMapping mesh_skin_left_leg_old = {
  { 0, 20, 4, 12, FALSE, TRUE },
  { 8, 20, 4, 12, FALSE, TRUE },
  { 4, 16, 4, 4, FALSE, TRUE },
  { 8, 16, 4, 4, TRUE, TRUE },
  { 4, 20, 4, 12, FALSE, TRUE },
  { 12, 20, 4, 12, FALSE, TRUE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_left_leg = {
  { 24, 52, 4, 12, FALSE, FALSE },
  { 16, 52, 4, 12, FALSE, FALSE },
  { 20, 48, 4, 4, FALSE, FALSE },
  { 24, 48, 4, 4, TRUE, FALSE },
  { 20, 52, 4, 12, FALSE, FALSE },
  { 28, 52, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  FALSE
};

const MeshSkinMapping mesh_skin_left_leg_cover = {
  { 8, 52, 4, 12, FALSE, FALSE },
  { 0, 52, 4, 12, FALSE, FALSE },
  { 4, 48, 4, 4, FALSE, FALSE },
  { 8, 48, 4, 4, TRUE, FALSE },
  { 4, 52, 4, 12, FALSE, FALSE },
  { 12, 52, 4, 12, FALSE, FALSE },
  MESH_SKIN_TEXTURE,
  TRUE
};
