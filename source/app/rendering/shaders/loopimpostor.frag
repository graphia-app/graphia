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

// Traces a loop's torus through each fragment of its quad

#include "lighting.glsl"
#include "projection.glsl"
#include "viewport.glsl"
#include "subelement.glsl"
#include "loopring.glsl"

flat in float element;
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

in vec3 impostorPosition;

layout (location = 0) out vec4  outColor;
layout (location = 1) out vec2  outElement;
layout (location = 2) out float outSubElement;
layout (location = 3) out vec4  outSelection;

const int MAX_STEPS = 256;

// In the ring's own space, where it is a circle of radius 1 about z
float distanceToTube(vec3 position, float tube)
{
    return length(vec2(length(position.xy) - 1.0, position.z)) - tube;
}

void main()
{
    // Partly covered pixels are left to the splatted build, as tracing makes them all or nothing
    if(splitAtBoundaries > 0.5 && atBoundary(tubeAcross(gl_FragCoord.xy - (viewportSize * 0.5))))
        discard;

    vec3 rayDirection = -normalize(towardsEye(zToClip, impostorPosition));

    vec3 ringSide = cross(ringAxis, ringOutward);
    mat3 fromRing = mat3(ringOutward, ringSide, ringAxis);
    mat3 toRing = transpose(fromRing);

    // Each ray is traced from its point nearest the ring's centre
    // From the quad, distances are too large for a float to resolve a thin tube
    vec3 nearest = impostorPosition - ringCentre;
    nearest -= rayDirection * dot(nearest, rayDirection);

    vec3 origin = (toRing * nearest) / ringRadius;
    vec3 direction = toRing * rayDirection;
    float tube = tubeRadius / ringRadius;

    // The torus lies within a sphere about the ring's centre
    float bound = 1.0 + tube;
    float halfChordSquared = (bound * bound) - dot(origin, origin);

    if(halfChordSquared < 0.0)
        discard;

    float halfChord = sqrt(halfChordSquared);
    float t = -halfChord;
    float closeEnough = tube * 0.001;
    bool hit = false;

    // No step reaches past the surface, since none is longer than the distance to it
    for(int i = 0; i < MAX_STEPS && t <= halfChord; i++)
    {
        float distance = distanceToTube(origin + (direction * t), tube);

        if(distance < closeEnough)
        {
            hit = true;
            break;
        }

        t += distance;
    }

    if(!hit)
        discard;

    vec3 onTorus = origin + (direction * t);
    vec2 aroundRing = length(onTorus.xy) > 0.0 ? normalize(onTorus.xy) : vec2(1.0, 0.0);
    vec3 normal = fromRing * normalize(onTorus - vec3(aroundRing, 0.0));
    vec3 position = ringCentre + nearest + (rayDirection * (t * ringRadius));

    bool inner = innerVColor != outerVColor && abs(atan(aroundRing.y, aroundRing.x)) <= INNER_COLOR_HALF_ANGLE;
    vec3 color = inner ? innerVColor : outerVColor;

    outColor = vec4(flattened(adsModel(position, normal, color, lightPlacement), color), 1.0);
    outElement = vec2(element, projectionScale);
    outSubElement = storedSubElement(inner ? INNER_COLOR_SUB_ELEMENT : SHAFT_SUB_ELEMENT);
    outSelection = vec4(vec3(vSelected), 1.0);

    gl_FragDepth = depthAt(zToClip, position.z);
}
