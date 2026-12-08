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

// Splats a loop too narrow to trace, or a split loop's boundary pixels

#include "lighting.glsl"
#include "projection.glsl"
#include "viewport.glsl"
#include "nodeocclusion.glsl"
#include "outline.glsl"
#include "pixelbox.glsl"
#include "loopring.glsl"

flat in vec3  innerVColor;
flat in vec3  outerVColor;
flat in float vSelected;
flat in vec2  lightPlacement;
flat in float projectionScale;

flat in mat2  zToClip;

flat in vec3  ringCentre;
flat in vec3  ringOutward;
flat in vec3  ringAxis;
flat in float ringRadius;
flat in float tubeRadius;

flat in vec2  coverageDepths;

uniform vec4 outlineColor;

uniform float minimumSplattedWidthPixels;

// For SplatCompositor
layout (location = 0) out vec4 outCoveredColor;
layout (location = 1) out vec4 outCoverage;
layout (location = 2) out vec4 outOverlap;

void main()
{
    vec2 pixel = gl_FragCoord.xy - (viewportSize * 0.5);
    TubeAcrossPixel tube = tubeAcross(pixel);

    if(splitAtBoundaries > 0.5 && !atBoundary(tube))
        discard;

    float angle = tube.angle;
    float fromAxis = tube.fromAxis;
    float halfWidth = tube.halfWidth;
    vec2 acrossScreen = tube.acrossScreen;

    // Past where it enters the node, the tube fades out over a pixel
    float showing = clamp(0.5 + ((SHOWING_HALF_ANGLE - abs(angle)) * tube.pixelsPerRadian), 0.0, 1.0);
    float covered = showing * (boxWithin(acrossScreen, halfWidth - fromAxis) - boxWithin(acrossScreen, -halfWidth - fromAxis));

    if(covered <= 0.0)
        discard;

    vec3 ringSide = cross(ringAxis, ringOutward);
    vec3 onRing = ringCentre + (((ringOutward * cos(angle)) + (ringSide * sin(angle))) * ringRadius);
    vec3 tangent = (ringSide * cos(angle)) - (ringOutward * sin(angle));
    vec3 toEye = normalize(towardsEye(zToClip, onRing));
    vec3 facing = normalize(toEye - (tangent * dot(toEye, tangent)));
    vec3 across = normalize(cross(tangent, toEye));

    bool inner = innerVColor != outerVColor && abs(angle) <= INNER_COLOR_HALF_ANGLE;
    vec3 color = inner ? innerVColor : outerVColor;
    vec3 overAll = adsModelAcrossCylinder(onRing, across, facing, color, lightPlacement);

    // The normal at the middle of the part of the tube's width the pixel covers
    // across points the opposite way on screen to acrossScreen
    float coveredMiddle = clamp(0.5 * (max(fromAxis - 0.5, -halfWidth) + min(fromAxis + 0.5, halfWidth)) / halfWidth,
        -1.0, 1.0);
    vec3 normal = (facing * sqrt(1.0 - (coveredMiddle * coveredMiddle))) - (across * coveredMiddle);
    vec3 overPart = adsModel(onRing + (normal * tubeRadius), normal, color, lightPlacement);

    vec3 shaded = flattened(mix(overAll, overPart,
        smoothstep(minimumSplattedWidthPixels, 2.0 * minimumSplattedWidthPixels, 2.0 * halfWidth)), color);

    float differing = clamp(1.4 - (0.8 * halfWidth / outlinePixel()), 0.6, 1.0);
    shaded = mix(shaded, outlineColor.rgb,
        flatness * outlineOpacityInside(halfWidth - abs(fromAxis), differing, projectionScale));

    // The tube's near side
    float nearSideZ = min(onRing.z + tubeRadius, min(nearPlaneZ(zToClip), -0.0001));
    float depth = depthAt(zToClip, nearSideZ);
    gl_FragDepth = depth;

    float weighted = covered * coverageWeight(nearSideZ, coverageDepths, zToClip) * leftByNodes(depth);
    outCoveredColor = vec4(shaded * weighted, -log(max(1.0 - covered, 0.0001)));
    outCoverage = vec4(weighted, weighted * vSelected, covered, covered * covered);

    // The middle of the stretch across the pixel the tube covers
    float reach = 0.5 * (abs(acrossScreen.x) + abs(acrossScreen.y));
    vec2 where = acrossScreen * 0.5 * (max(-fromAxis - halfWidth, -reach) + min(-fromAxis + halfWidth, reach));
    outOverlap = vec4(where * covered, dot(where, where) * covered, 0.0);
}
