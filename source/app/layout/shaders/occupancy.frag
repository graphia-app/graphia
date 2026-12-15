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
uniform sampler2D pyramid;
uniform int leafOffset;
#else
uniform sampler2D previousStage[1];
#endif

out vec4 occupancy;

void main()
{
    int first = indexOf(ivec2(gl_FragCoord.xy), outputWidth) * REDUCTION_CHUNK;

    float fullest = 0.0;

    for(int k = 0; k < REDUCTION_CHUNK; k++)
    {
        int i = first + k;

        if(i >= inputSize)
            break;

#ifdef FIRST_STAGE
        fullest = max(fullest, texelFetch(pyramid, texelOf(leafOffset + i, PYRAMID_WIDTH), 0).w);
#else
        fullest = max(fullest, elementAt(previousStage[0], i).x);
#endif
    }

    occupancy = vec4(fullest, 0.0, 0.0, 0.0);
}
