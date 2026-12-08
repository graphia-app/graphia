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

// Draws an edge too narrow to trace by how much of each pixel its shaft covers

#include "lighting.glsl"
#include "projection.glsl"
#include "viewport.glsl"
#include "nodeocclusion.glsl"
#include "outline.glsl"
#include "pixelbox.glsl"

flat in vec3  innerVColor;
flat in vec3  outerVColor;
flat in float vSelected;
in float projectionScale;

flat in mat2  zToClip;

in vec3 impostorPosition;

uniform vec4 outlineColor;

#ifdef EDGE_ACROSS
#include "edgeacross.glsl"

// The narrowest edge this build draws
uniform float minimumSplattedWidthPixels;

#else
flat in vec3 averagedOuterColor;
#endif

flat in vec3 averagedInnerColor;
in vec3 shaftCoordinate;
flat in vec2 coverageDepths;
flat in vec2 acrossScreen;

// For SplatCompositor
layout (location = 0) out vec4 outCoveredColor;
layout (location = 1) out vec4 outCoverage;
layout (location = 2) out vec4 outOverlap;

void main()
{
    float fromAxis = shaftCoordinate.x;
    float halfWidth = max(shaftCoordinate.z, 0.00001);

#ifdef EDGE_ACROSS
    if(splitAtBoundaries > 0.5)
    {
        vec3 boundary = boundaryAt();

        if(boundary.z < 0.5)
            discard;

        fromAxis = boundary.x;
        halfWidth = max(boundary.y, 0.00001);
    }
#endif
    float covered = boxWithin(acrossScreen, halfWidth - fromAxis) - boxWithin(acrossScreen, -halfWidth - fromAxis);

    if(covered <= 0.0)
        discard;

    bool inner = shaftCoordinate.y >= 0.0 && shaftCoordinate.y <= 1.0;

#ifdef EDGE_ACROSS
    // The mean over the part of the width the pixel covers, faded in from the
    // mean over all of the width as the edge widens past the threshold
    vec2 covering = clamp(vec2(max(fromAxis - 0.5, -halfWidth), min(fromAxis + 0.5, halfWidth)) / halfWidth,
        -1.0, 1.0);
    vec3 overAll = shadingAcross[0] + (shadingAcross[2] / 3.0);
    vec3 overPart = meanShadingAcross(covering);
    vec3 shaded = inner && innerVColor != outerVColor ? averagedInnerColor :
        mix(overAll, clamp(overPart, 0.0, 1.0),
            smoothstep(minimumSplattedWidthPixels, 2.0 * minimumSplattedWidthPixels, 2.0 * halfWidth));
#else
    vec3 shaded = inner ? averagedInnerColor : averagedOuterColor;
#endif

    float differing = clamp(1.4 - (0.8 * halfWidth / outlinePixel()), 0.6, 1.0);
    shaded = mix(shaded, outlineColor.rgb,
        flatness * outlineOpacityInside(halfWidth - abs(fromAxis), differing, projectionScale));

    float weighted = covered * coverageWeight(impostorPosition.z, coverageDepths, zToClip) *
        leftByNodes(gl_FragCoord.z);
    outCoveredColor = vec4(shaded * weighted, -log(max(1.0 - covered, 0.0001)));
    outCoverage = vec4(weighted, weighted * vSelected, covered, covered * covered);

    // The middle of the stretch across the pixel the shaft covers
    float reach = 0.5 * (abs(acrossScreen.x) + abs(acrossScreen.y));
    vec2 where = acrossScreen * 0.5 * (max(-fromAxis - halfWidth, -reach) + min(-fromAxis + halfWidth, reach));
    outOverlap = vec4(where * covered, dot(where, where) * covered, 0.0);
}
