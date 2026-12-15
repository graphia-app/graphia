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

// The force on each node from every other node of its component, and its edges

#include "highprecision.glsl"
#include "forces.glsl"

uniform usampler2D componentRanges;

out vec4 force;

int separationTag(int node, int other, int first, int last)
{
    int side = node < other ? 0 : DIMENSIONS;
    return last - first == 2 ? side : node + other + side;
}

void main()
{
    ivec2 texel = ivec2(gl_FragCoord.xy);
    int node = indexOf(texel, NODES_WIDTH);

    if(node >= numNodes)
        discard;

    uvec2 range = texelFetch(componentRanges, texel, 0).xy;
    int first = int(range.x);
    int last = int(range.y);

    vec3 position = texelFetch(positions, texel, 0).xyz;
    vec3 repulsion = vec3(0.0);

    for(int other = first; other < last; other++)
    {
        if(other == node)
            continue;

        vec3 there = texelFetch(positions, texelOf(other, NODES_WIDTH), 0).xyz;
        int tag = separationTag(node, other, first, last);

        repulsion += repulsionFrom(there - position, 1.0, 0.0, tag);
    }

    force = vec4(-repulsion + attractionOn(node, position), 0.0);
}
