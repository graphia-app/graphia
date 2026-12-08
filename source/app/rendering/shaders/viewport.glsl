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

// The viewport, and the whole view it is part of

uniform vec2 viewportSize;
uniform float viewportFraction;

// How many pixels a unit is across, where clip w is 1
float focalLengthPixels(mat4 projectionMatrix)
{
    return projectionMatrix[1][1] * viewportSize.y * 0.5;
}

// projectionScaleFor across the whole view, which a screenshot's tile is only part of
float viewProjectionScale(mat4 projectionMatrix, vec3 position, float extent)
{
    return viewportFraction * projectionScaleFor(projectionMatrix, position, extent);
}

vec2 pixelPosition(mat4 projectionMatrix, vec3 position)
{
    vec4 clip = projectionMatrix * vec4(position, 1.0);
    return (clip.xy / clip.w) * (viewportSize * 0.5);
}

// How far a sphere's outline reaches on screen from its projected centre
// Away from the middle of the view, perspective stretches it past its angular size
float outlineRadiusPixels(mat2 zToClip, vec3 centre, float radius, float pixelsPerUnit)
{
    vec3 towards = towardsEye(zToClip, centre);
    float wPerZ = zToClip[0].y;
    float widestUseful = length(viewportSize);

    float eyeDistance = max(length(towards), 0.0001);
    float tangentDistance = sqrt(max((eyeDistance * eyeDistance) - (radius * radius * wPerZ * wPerZ), 0.0001));

    float tanOffAxis = length(towards.xy) / max(towards.z, 0.0001);
    float tanRadius = radius * abs(wPerZ) / tangentDistance;

    // The outline's far side runs off to infinity as it turns parallel to the screen
    float closing = 1.0 - (tanOffAxis * tanRadius);

    if(closing <= 0.0)
        return widestUseful;

    return min(radius * pixelsPerUnit * (1.0 + (tanOffAxis * tanOffAxis)) /
        (tangentDistance * closing), widestUseful);
}
