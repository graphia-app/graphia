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

// Draws an image only in and around where it differs from the previous one

layout (location = 0) out vec4 fragColor;

uniform sampler2D image;
uniform sampler2D previousImage;

void main()
{
    const int MARGIN_PIXELS = 3;

    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 highest = textureSize(image, 0) - 1;
    bool changed = false;

    for(int y = -MARGIN_PIXELS; y <= MARGIN_PIXELS; y++)
    {
        for(int x = -MARGIN_PIXELS; x <= MARGIN_PIXELS; x++)
        {
            ivec2 neighbour = clamp(pixel + ivec2(x, y), ivec2(0), highest);
            changed = changed || texelFetch(image, neighbour, 0) != texelFetch(previousImage, neighbour, 0);
        }
    }

    if(!changed)
        discard;

    fragColor = texelFetch(image, pixel, 0);
}
