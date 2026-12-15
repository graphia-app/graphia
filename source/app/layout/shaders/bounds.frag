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
#include "texelarray.glsl"

uniform int outputWidth;
uniform int inputSize;

#ifdef FIRST_STAGE
uniform sampler2D positions;
#else
uniform sampler2D previousStage[2];
#endif

layout(location = 0) out vec4 minimum;
layout(location = 1) out vec4 maximum;

void main()
{
    int first = indexOf(ivec2(gl_FragCoord.xy), outputWidth) * REDUCTION_CHUNK;

    vec3 low = vec3(1.0e30);
    vec3 high = vec3(-1.0e30);

    for(int k = 0; k < REDUCTION_CHUNK; k++)
    {
        int i = first + k;

        if(i >= inputSize)
            break;

#ifdef FIRST_STAGE
        vec3 position = texelFetch(positions, texelOf(i, NODES_WIDTH), 0).xyz;
        low = min(low, position);
        high = max(high, position);
#else
        low = min(low, elementAt(previousStage[0], i).xyz);
        high = max(high, elementAt(previousStage[1], i).xyz);
#endif
    }

    minimum = vec4(low, 0.0);
    maximum = vec4(high, 0.0);
}
