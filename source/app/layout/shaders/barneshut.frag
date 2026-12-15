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

// The force on each node from the cells of a BarnesHutPyramid, and its edges

#include "highprecision.glsl"
#include "forces.glsl"
#include "morton.glsl"

uniform sampler2D pyramid;
uniform sampler2D cube;
uniform int leafLevel;
uniform int levelOffsets[MAXIMUM_LEVELS];
uniform float openingThreshold;

out vec4 force;

const float LEAF_SPREAD = 0.5;
const int LAST_CHILD = (1 << DIMENSIONS) - 1;

// Whether a cell is too close to stand for the nodes in it
bool tooClose(float distanceSq, float cellWidth)
{
    return distanceSq == 0.0 || ((cellWidth * cellWidth) / distanceSq) > openingThreshold;
}

void main()
{
    ivec2 texel = ivec2(gl_FragCoord.xy);
    int node = indexOf(texel, NODES_WIDTH);

    if(node >= numNodes)
        discard;

    vec3 position = texelFetch(positions, texel, 0).xyz;

    vec4 bounds = texelFetch(cube, ivec2(0, 0), 0);
    int ownLeaf = mortonIndexOf(position, bounds.xyz, bounds.w, leafLevel);

    vec3 repulsion = vec3(0.0);

    // Depth first, without a stack: descending is a shift left, the next
    // sibling an increment, and climbing a shift right
    int level = 0;
    int index = 0;

    for(int visit = 0; visit < MAXIMUM_CELLS; visit++)
    {
        vec4 cell = texelFetch(pyramid, texelOf(levelOffsets[level] + index, PYRAMID_WIDTH), 0);

        // A node isn't repelled by itself
        if(level == leafLevel && index == ownLeaf)
            cell -= vec4(position, 1.0);

        if(cell.w > 0.0)
        {
            vec3 difference = (cell.xyz / cell.w) - position;
            float distanceSq = dot(difference, difference);
            float cellWidth = bounds.w / float(1 << level);

            if(level < leafLevel && tooClose(distanceSq, cellWidth))
            {
                level++;
                index <<= DIMENSIONS;
                continue;
            }

            float spread = level == leafLevel ? cellWidth * LEAF_SPREAD : 0.0;

            repulsion += repulsionFrom(difference, cell.w, spread * spread, node + index);
        }

        // Move to next sibling
        for(int climb = 0; climb < MAXIMUM_LEVELS && level > 0; climb++)
        {
            if((index & LAST_CHILD) != LAST_CHILD)
            {
                index++;
                break;
            }

            index >>= DIMENSIONS;
            level--;
        }

        if(level == 0)
            break;
    }

    force = vec4(-repulsion + attractionOn(node, position), 0.0);
}
