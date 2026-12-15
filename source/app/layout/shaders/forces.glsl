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

#ifndef FORCES_GLSL
#define FORCES_GLSL

// The forces that act on a node

#include "texelarray.glsl"

uniform sampler2D positions;
uniform usampler2D neighbourStarts;
uniform usampler2D neighbours;
uniform int numNodes;
uniform float shortRange;
uniform float longRange;

const float COINCIDENT_SEPARATION = 0.0001;
const float SOFTENING = 0.0001;
const float STIFFNESS = 0.001;

// Nodes in exactly the same place have no direction to be pushed apart in, so
// one is invented from the tag. In 2D the z axis is never used
vec3 separationFor(int tag)
{
    int which = tag % (DIMENSIONS * 2);
    int axis = which % DIMENSIONS;
    float direction = which < DIMENSIONS ? 1.0 : -1.0;

    if(axis == 0) return vec3(direction * COINCIDENT_SEPARATION, 0.0, 0.0);
    if(axis == 1) return vec3(0.0, direction * COINCIDENT_SEPARATION, 0.0);
    return vec3(0.0, 0.0, direction * COINCIDENT_SEPARATION);
}

// Arrived at by experiment; shortRange and longRange weight local and global structure
float repulsion(float distanceSq)
{
    return ((distanceSq * distanceSq * longRange) + shortRange) /
        ((distanceSq * distanceSq * distanceSq) + SOFTENING);
}

vec3 repulsionFrom(vec3 difference, float mass, float spreadSq, int tag)
{
    float distanceSq = dot(difference, difference) + spreadSq;

    if(distanceSq == 0.0)
    {
        difference = separationFor(tag);
        distanceSq = COINCIDENT_SEPARATION * COINCIDENT_SEPARATION;
    }

    return difference * (mass * repulsion(distanceSq));
}

vec3 attractionOn(int node, vec3 position)
{
    int first = int(texelFetch(neighbourStarts, texelOf(node, NEIGHBOURS_WIDTH), 0).x);
    int last = int(texelFetch(neighbourStarts, texelOf(node + 1, NEIGHBOURS_WIDTH), 0).x);

    vec3 attraction = vec3(0.0);

    for(int n = first; n < last; n++)
    {
        int neighbour = int(texelFetch(neighbours, texelOf(n, NEIGHBOURS_WIDTH), 0).x);

        vec3 difference = texelFetch(positions, texelOf(neighbour, NODES_WIDTH), 0).xyz - position;
        attraction += difference * (dot(difference, difference) * STIFFNESS);
    }

    return attraction;
}

#endif
