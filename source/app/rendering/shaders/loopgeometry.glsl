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

// Shared by the traced and splatted loop shaders

layout (location = 0) in vec3 vertexPosition; // x, y: which corner

layout (location = 3) in int   nodeIndex; // Indexes the node's geometry
layout (location = 4) in int   orientationIndex; // Indexes the loop's direction and axis

layout (location = 8) in int   component; // The component index

layout (location = 9)  in float size; // The size of the edge
layout (location = 10) in vec4  outerColor; // The outside color of the edge
layout (location = 11) in vec4  innerColor; // The inside color of the edge (used for multi edges)
layout (location = 12) in float selected;

flat out vec2  lightPlacement;
flat out mat2  zToClip;

// A loop is drawn as a torus: a tube swept around a ring
// The ring passes through the node's centre
flat out vec3  ringCentre;
flat out vec3  ringOutward;
flat out vec3  ringAxis;
flat out float ringRadius;
flat out float tubeRadius;

#include "texelbuffer.glsl"
#include "componentdata.glsl"
#include "nodegeometry.glsl"
#include "projection.glsl"
#include "viewport.glsl"

uniform TexelBuffer loopOrientations;

uniform float minimumApproximateTracedWidthPixels; // Narrower tubes are splatted
uniform float minimumTracedWidthPixels; // Narrower traced tubes splat their boundaries

struct LoopOnScreen
{
    mat4 projectionMatrix;
    float pixelsPerUnit;
    float tubeWidthPixels;
    float nearZ;
    bool crossesNearPlane;
    bool hidden;
    vec2 centrePixel;
    float reachPixels;
};

LoopOnScreen loopOnScreen()
{
    LoopOnScreen loop;

    mat4 modelViewMatrix = componentModelViewMatrix(component);
    loop.projectionMatrix = componentProjectionMatrix(component);
    lightPlacement = componentLightPlacement(component);
    zToClip = zToClipOf(loop.projectionMatrix);

    vec3 node = (modelViewMatrix * vec4(nodePosition(nodeIndex), 1.0)).xyz;
    ringRadius = nodeSize(nodeIndex);
    tubeRadius = size;

    ringOutward = normalize(mat3(modelViewMatrix) * texelAt(loopOrientations, orientationIndex * 2).xyz);
    ringAxis = normalize(mat3(modelViewMatrix) * texelAt(loopOrientations, (orientationIndex * 2) + 1).xyz);
    ringCentre = node + (ringOutward * ringRadius);

    loop.pixelsPerUnit = focalLengthPixels(loop.projectionMatrix);
    float centreW = clipWAt(zToClip, ringCentre.z);
    loop.tubeWidthPixels = 2.0 * size * loop.pixelsPerUnit / max(abs(centreW), 0.0001);

    float boundingRadius = ringRadius + tubeRadius;
    loop.nearZ = min(nearPlaneZ(zToClip), -0.0001);
    loop.crossesNearPlane = ringCentre.z + boundingRadius > loop.nearZ;
    loop.centrePixel = pixelPosition(loop.projectionMatrix, ringCentre);
    loop.reachPixels = outlineRadiusPixels(zToClip, ringCentre, boundingRadius, loop.pixelsPerUnit);

    vec2 lowest = loop.centrePixel - vec2(loop.reachPixels);
    vec2 highest = loop.centrePixel + vec2(loop.reachPixels);
    bool offScreen = any(lessThan(highest, -viewportSize * 0.5)) || any(greaterThan(lowest, viewportSize * 0.5));

    loop.hidden = ringCentre.z - boundingRadius > loop.nearZ || (!loop.crossesNearPlane && offScreen);

    return loop;
}

// Where it reaches past the near plane, a loop is traced, since what is cut there can't be splatted
bool loopTraced(LoopOnScreen loop)
{
    return loop.tubeWidthPixels >= minimumApproximateTracedWidthPixels || loop.crossesNearPlane;
}

bool loopSplitAtBoundaries(LoopOnScreen loop)
{
    return loopTraced(loop) && !loop.crossesNearPlane && loop.tubeWidthPixels < minimumTracedWidthPixels;
}
