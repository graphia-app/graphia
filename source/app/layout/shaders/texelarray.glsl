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

#ifndef TEXELARRAY_GLSL
#define TEXELARRAY_GLSL

// The shader side of TexelArray: an array laid across a texture a row at a time

ivec2 texelOf(int index, int width)
{
    return ivec2(index % width, index / width);
}

int indexOf(ivec2 texel, int width)
{
    return (texel.y * width) + texel.x;
}

vec4 elementAt(sampler2D array, int index)
{
    return texelFetch(array, texelOf(index, textureSize(array, 0).x), 0);
}

#endif
