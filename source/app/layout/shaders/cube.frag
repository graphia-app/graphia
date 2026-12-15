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

#include "highprecision.glsl"

uniform sampler2D minimum;
uniform sampler2D maximum;

out vec4 cube;

// A little larger than the extent, so nothing sits on the far faces
const float MARGIN = 1.01;

const float MINIMUM_SIZE = 1.0e-3;

void main()
{
    vec3 low = texelFetch(minimum, ivec2(0, 0), 0).xyz;
    vec3 high = texelFetch(maximum, ivec2(0, 0), 0).xyz;

    vec3 centre = (low + high) * 0.5;
    vec3 extent = high - low;

    float size = max(max(extent.x, max(extent.y, extent.z)) * MARGIN, MINIMUM_SIZE);

    cube = vec4(centre - vec3(size * 0.5), size);
}
