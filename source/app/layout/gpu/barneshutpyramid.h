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

#ifndef BARNESHUTPYRAMID_H
#define BARNESHUTPYRAMID_H

#include "texelarray.h"
#include "texelarrayreadback.h"
#include "texelreduction.h"

#include "app/rendering/openglfunctions.h"

#include <array>
#include <cstddef>

class QOpenGLShaderProgram;
class TexelArrayFramebuffer;
struct ForceDirectedPrograms;

// A dense octree over the nodes (a quadtree in 2D), in one texel array
class BarnesHutPyramid : public OpenGLFunctions
{
public:
    static constexpr int MaximumLevels = 11;
    static const int TexWidth;

    static size_t maximumCells(size_t numDimensions);

    BarnesHutPyramid(ForceDirectedPrograms& programs, size_t numNodes);

    void build(TexelArray& positions, TexelArrayFramebuffer& framebuffer);
    void bind(QOpenGLShaderProgram& program, int firstUnit);

private:
    static const int MinimumLeafLevel;

    enum BoundsOutput : unsigned char { Minimum, Maximum, NumBoundsOutputs };

    ForceDirectedPrograms* _programs = nullptr;
    size_t _numNodes = 0;
    size_t _iteration = 0;

    int _leafLevel = 0;
    size_t _numLeaves = 0;
    std::array<GLint, MaximumLevels> _levelOffsets = {};

    TexelReduction _bounds;
    TexelArray _cube;
    TexelArray _cells;
    TexelArray _scratch;

    TexelReduction _occupancy;
    TexelArrayReadback _occupancyReadback;

    void setLeafLevel(int leafLevel);
    void measureCube(TexelArray& positions, TexelArrayFramebuffer& framebuffer);

    void tune(TexelArrayFramebuffer& framebuffer);
};

#endif // BARNESHUTPYRAMID_H
