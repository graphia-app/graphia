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

// A point per node, aimed at its leaf of a BarnesHutPyramid.
// Additive blending sums the positions in each leaf and counts them.

#include "highprecision.glsl"
#include "texelarray.glsl"
#include "morton.glsl"

uniform sampler2D positions;
uniform sampler2D cube;
uniform int leafLevel;
uniform int leafOffset;
uniform int pyramidHeight;

flat out vec4 contribution;

void main()
{
    vec3 position = texelFetch(positions, texelOf(gl_VertexID, NODES_WIDTH), 0).xyz;

    vec4 bounds = texelFetch(cube, ivec2(0, 0), 0);
    int cell = leafOffset + mortonIndexOf(position, bounds.xyz, bounds.w, leafLevel);

    vec2 uv = (vec2(texelOf(cell, PYRAMID_WIDTH)) + 0.5) / vec2(float(PYRAMID_WIDTH), float(pyramidHeight));
    gl_Position = vec4((uv * 2.0) - 1.0, 0.0, 1.0);
    gl_PointSize = 1.0;

    contribution = vec4(position, 1.0);
}
