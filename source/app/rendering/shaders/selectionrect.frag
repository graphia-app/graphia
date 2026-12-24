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

// The rectangle dragged out to select nodes, in the style of a selected element

#ifdef GL_ES
// Positions across the whole image need more than medium precision
precision highp float;
#endif

#include "outline.glsl"
#include "selection.glsl"

layout (location = 0) out vec4 fragColor;

uniform vec4 highlightColor;
uniform vec4 rectangle; // Left, bottom, right and top, in pixels

void main()
{
    vec2 beyondSides = max(rectangle.xy - gl_FragCoord.xy, gl_FragCoord.xy - rectangle.zw);
    float outside = length(max(beyondSides, 0.0)) + min(max(beyondSides.x, beyondSides.y), 0.0);

    if(outside > OUTSIDE * outlinePixel())
        discard;

    float alpha = outside > -INSIDE * outlinePixel() ? 1.0 : INTERIOR_ALPHA;
    fragColor = vec4(highlightColor.rgb, 1.0) * alpha;
}
