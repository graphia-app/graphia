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

// The loop's ring on screen, for the traced and splatted fragment shaders

flat in vec4  ringClipCentre;
flat in vec4  ringClipOutward;
flat in vec4  ringClipSide;
flat in float tubeRadiusPixelsW;

// Traced, except for the pixels at its boundaries, which are splatted
flat in float splitAtBoundaries;

const float PI = 3.14159265;

// Angles either side of the ring's far side
const float INNER_COLOR_HALF_ANGLE = PI / 6.0; // Where a multi edge shows its inner colour
const float SHOWING_HALF_ANGLE = 2.0 * PI / 3.0; // Where the ring is outside the node

// A split loop's traced pixels keep this far inside the tube, in pixels, so that none of their rays miss
const float BOUNDARY_MARGIN = 0.05;

struct RingPoint
{
    vec2 pixel;
    vec2 turning; // Pixels per radian around the ring
    float w;
};

RingPoint ringPointAt(float angle)
{
    vec4 clip = ringClipCentre + (ringClipOutward * cos(angle)) + (ringClipSide * sin(angle));
    vec4 clipTurning = (ringClipSide * cos(angle)) - (ringClipOutward * sin(angle));
    vec2 halfViewport = viewportSize * 0.5;

    RingPoint point;
    point.pixel = (clip.xy / clip.w) * halfViewport;
    point.turning = (((clipTurning.xy * clip.w) - (clip.xy * clipTurning.w)) / (clip.w * clip.w)) * halfViewport;
    point.w = clip.w;

    return point;
}

// The angle around the ring, from its far side, of the point nearest a pixel on screen
float nearestAngleTo(vec2 pixel)
{
    const int NUM_STARTS = 8;
    const int NUM_REFINEMENTS = 4;

    float angle = 0.0;
    float nearestDistance = length(viewportSize) * 4.0;

    for(int i = 0; i < NUM_STARTS; i++)
    {
        float start = (2.0 * PI * float(i)) / float(NUM_STARTS);
        float startDistance = distance(ringPointAt(start).pixel, pixel);

        if(startDistance < nearestDistance)
        {
            angle = start;
            nearestDistance = startDistance;
        }
    }

    for(int i = 0; i < NUM_REFINEMENTS; i++)
    {
        RingPoint point = ringPointAt(angle);
        float step = dot(pixel - point.pixel, point.turning) / max(dot(point.turning, point.turning), 0.0001);
        angle += clamp(step, -0.5, 0.5);
    }

    return angle - (2.0 * PI * round(angle / (2.0 * PI)));
}

// How the tube crosses a pixel on screen, with distances in pixels
struct TubeAcrossPixel
{
    float angle;
    vec2 acrossScreen;
    float fromAxis;
    float halfWidth;
    float pixelsPerRadian;
    float w;
};

TubeAcrossPixel tubeAcross(vec2 pixel)
{
    TubeAcrossPixel tube;
    tube.angle = nearestAngleTo(pixel);

    RingPoint point = ringPointAt(tube.angle);
    tube.pixelsPerRadian = length(point.turning);
    tube.acrossScreen = tube.pixelsPerRadian > 0.0001 ?
        vec2(-point.turning.y, point.turning.x) / tube.pixelsPerRadian : vec2(1.0, 0.0);
    tube.fromAxis = dot(pixel - point.pixel, tube.acrossScreen);
    tube.halfWidth = max(tubeRadiusPixelsW / max(abs(point.w), 0.0001), 0.00001);
    tube.w = point.w;

    return tube;
}

// Whether the tube only partly covers the pixel
bool atBoundary(TubeAcrossPixel tube)
{
    float reach = 0.5 * (abs(tube.acrossScreen.x) + abs(tube.acrossScreen.y));
    return abs(tube.fromAxis) > tube.halfWidth - reach - BOUNDARY_MARGIN;
}
