/* Copyright © 2013-2025 Tim Angus
 * Copyright © 2013-2025 Tom Freeman
 *
 * This file is part of Graphia.
 *
 * Graphia is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Graphia is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Graphia.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef MORTON_GLSL
#define MORTON_GLSL

uint spreadBits(uint v)
{
#if DIMENSIONS == 3
    v &= 0x000003FFu;
    v = (v | (v << 16)) & 0xFF0000FFu;
    v = (v | (v <<  8)) & 0x0300F00Fu;
    v = (v | (v <<  4)) & 0x030C30C3u;
    v = (v | (v <<  2)) & 0x09249249u;
#else
    v &= 0x0000FFFFu;
    v = (v | (v << 8)) & 0x00FF00FFu;
    v = (v | (v << 4)) & 0x0F0F0F0Fu;
    v = (v | (v << 2)) & 0x33333333u;
    v = (v | (v << 1)) & 0x55555555u;
#endif
    return v;
}

int mortonIndexOf(vec3 position, vec3 origin, float size, int level)
{
    float resolution = float(1 << level);

    // What has moved outside the cube since it was measured goes in an edge cell
    vec3 unit = clamp((position - origin) / size, vec3(0.0), vec3(0.9999999));
    uvec3 cell = uvec3(unit * resolution);

#if DIMENSIONS == 3
    return int((spreadBits(cell.x) << 2) | (spreadBits(cell.y) << 1) | spreadBits(cell.z));
#else
    return int((spreadBits(cell.x) << 1) | spreadBits(cell.y));
#endif
}

#endif
