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

// Lays out a quad over the sphere that bounds a loop's torus on screen
// The tube's width on screen decides which builds draw it

flat out float element;
flat out vec3  innerVColor;
flat out vec3  outerVColor;
flat out float vSelected;
flat out float projectionScale;

out vec3 impostorPosition; // In view space

#include "loopgeometry.glsl"
#include "element.glsl"

// Loops are numbered as edges, after the layer's other edges
uniform int firstLoopEdgeIndex;

// The ring in clip space: its centre, and its radii along ringOutward and ringSide
flat out vec4 ringClipCentre;
flat out vec4 ringClipOutward;
flat out vec4 ringClipSide;

// The tube's radius in pixels where w is 1, which scales as 1/w
flat out float tubeRadiusPixelsW;

flat out float splitAtBoundaries;

#ifdef LOOP_COVERAGE
#include "splatcompositor.glsl"

flat out vec2 coverageDepths;
#endif

void collapse()
{
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}

void main()
{
    element = edgeElement(firstLoopEdgeIndex + gl_InstanceID);

    outerVColor = outerColor.rgb;
    innerVColor = innerColor.rgb;
    vSelected = selected;

    LoopOnScreen loop = loopOnScreen();

    bool split = loopSplitAtBoundaries(loop);
    splitAtBoundaries = split ? 1.0 : 0.0;

#ifdef LOOP_TRACED
    bool drawnHere = loopTraced(loop);
#else
    bool drawnHere = !loopTraced(loop) || split;
#endif

    if(!drawnHere || loop.hidden)
    {
        collapse();
        return;
    }

    // One pixel past the outline, so the splatted build's soft edge isn't cut off
    vec2 cornerPixel = loop.crossesNearPlane ? vertexPosition.xy * viewportSize * 0.5 :
        loop.centrePixel + (vertexPosition.xy * (loop.reachPixels + 1.0));
    float cornerZ = min(ringCentre.z + ringRadius + tubeRadius, loop.nearZ);

    impostorPosition = unproject(loop.projectionMatrix, zToClip, cornerPixel / (viewportSize * 0.5), cornerZ);
    gl_Position = loop.projectionMatrix * vec4(impostorPosition, 1.0);

    projectionScale = viewProjectionScale(loop.projectionMatrix, ringCentre, size);

    vec3 ringSide = cross(ringAxis, ringOutward);
    ringClipCentre = loop.projectionMatrix * vec4(ringCentre, 1.0);
    ringClipOutward = loop.projectionMatrix * vec4(ringOutward * ringRadius, 0.0);
    ringClipSide = loop.projectionMatrix * vec4(ringSide * ringRadius, 0.0);
    tubeRadiusPixelsW = size * loop.pixelsPerUnit;

#ifdef LOOP_COVERAGE
    coverageDepths = coverageDepthsOf(component);
#endif
}
