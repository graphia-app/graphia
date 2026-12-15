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

// Moves each node by the force on it, damped: movement in a steady direction is
// encouraged, and movement that changes direction is discouraged

#include "highprecision.glsl"
#include "texelarray.glsl"

uniform sampler2D positions;
uniform sampler2D forces;
uniform sampler2D previousDisplacements;
uniform int numNodes;
uniform float maximumDisplacement;

layout(location = 0) out vec4 position;

// w is the displacement's length
layout(location = 1) out vec4 displacement;

void main()
{
    ivec2 texel = ivec2(gl_FragCoord.xy);

    if(indexOf(texel, NODES_WIDTH) >= numNodes)
        discard;

    vec4 current = texelFetch(positions, texel, 0);

    vec3 next = texelFetch(forces, texel, 0).xyz;
    float nextLength = length(next);

    if(nextLength > maximumDisplacement)
    {
        next *= maximumDisplacement / nextLength;
        nextLength = maximumDisplacement;
    }

    vec4 previous = texelFetch(previousDisplacements, texel, 0);
    float previousLength = previous.w;

    if(previousLength > 0.0 && nextLength > 0.0)
    {
        float dotProduct = dot(previous.xyz / previousLength, next / nextLength);

        // http://www.wolframalpha.com/input/?i=plot+0.5x%5E2%2B1.2x%2B1+from+x%3D-1to1
        float f = (0.5 * dotProduct * dotProduct) + (1.2 * dotProduct) + 1.0;

        if(nextLength > (previousLength * f))
            next *= f * (previousLength / nextLength);
    }

    float appliedLength = length(next);
    vec3 moved = current.xyz + next;

#if DIMENSIONS == 2
    moved.z = 0.0;
#endif

    position = vec4(moved, 0.0);
    displacement = vec4(next, appliedLength);
}
