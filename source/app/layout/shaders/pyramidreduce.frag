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

uniform sampler2D pyramid;
uniform int levelOffset;
uniform int levelSize;
uniform int childOffset;

out vec4 cell;

void main()
{
    ivec2 texel = ivec2(gl_FragCoord.xy);
    int index = indexOf(texel, PYRAMID_WIDTH);

    if(index < levelOffset || index >= (levelOffset + levelSize))
    {
        cell = texelFetch(pyramid, texel, 0);
        return;
    }

    int firstChild = childOffset + ((index - levelOffset) << DIMENSIONS);
    vec4 sum = vec4(0.0);

    for(int c = 0; c < (1 << DIMENSIONS); c++)
        sum += texelFetch(pyramid, texelOf(firstChild + c, PYRAMID_WIDTH), 0);

    cell = sum;
}
