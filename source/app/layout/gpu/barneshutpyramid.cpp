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

#include "barneshutpyramid.h"

#include "forcedirectedprograms.h"
#include "texelarrayframebuffer.h"

#include <QOpenGLShaderProgram>
#include <QVector4D>

#include <algorithm>
#include <cmath>

const int BarnesHutPyramid::TexWidth = 2048;
const int BarnesHutPyramid::MinimumLeafLevel = 2;

static int maximumLeafLevel(size_t numDimensions)
{
    const int MaximumLeafLevel3D = 7;
    const int MaximumLeafLevel2D = BarnesHutPyramid::MaximumLevels - 1;

    return numDimensions == 3 ? MaximumLeafLevel3D : MaximumLeafLevel2D;
}

size_t BarnesHutPyramid::maximumCells(size_t numDimensions)
{
    size_t numCells = 0;
    size_t levelSize = 1;

    for(int level = 0; level <= maximumLeafLevel(numDimensions); level++)
    {
        numCells += levelSize;
        levelSize <<= numDimensions;
    }

    return numCells;
}

BarnesHutPyramid::BarnesHutPyramid(ForceDirectedPrograms& programs, size_t numNodes) :
    _programs(&programs), _numNodes(numNodes),
    _bounds(numNodes, NumBoundsOutputs, GL_RGBA32F), _cube(1, 1, GL_RGBA32F),
    _cells(0, TexWidth, GL_RGBA32F), _scratch(0, TexWidth, GL_RGBA32F), _occupancy(0, 1, GL_R32F)
{
    resolveOpenGLFunctions();

    // The starting depth gives this many cells per node
    const size_t CellsPerNode = 2;

    const auto numCells = static_cast<double>(std::max<size_t>(numNodes, 1) * CellsPerNode);
    const auto leafLevel = static_cast<int>(std::ceil(std::log2(std::max(numCells, 2.0)) /
        static_cast<double>(_programs->_numDimensions)));

    setLeafLevel(std::clamp(leafLevel, MinimumLeafLevel, maximumLeafLevel(_programs->_numDimensions)));
}

void BarnesHutPyramid::setLeafLevel(int leafLevel)
{
    _leafLevel = leafLevel;

    const auto numChildren = size_t{1} << _programs->_numDimensions;
    size_t numCells = 0;
    size_t levelSize = 1;

    for(int level = 0; level <= _leafLevel; level++)
    {
        _levelOffsets.at(static_cast<size_t>(level)) = static_cast<GLint>(numCells);
        numCells += levelSize;
        _numLeaves = levelSize;
        levelSize *= numChildren;
    }

    _occupancy.resize(_numLeaves);
    _cells.resize(numCells);
    _scratch.resize(numCells);

    _occupancyReadback.discardPending();
}

void BarnesHutPyramid::measureCube(TexelArray& positions, TexelArrayFramebuffer& framebuffer)
{
    auto& bounds = _programs->_bounds;
    bounds.bind();
    positions.bind(bounds, "positions", 0);
    _bounds.run(framebuffer, bounds, _programs->_boundsReduce);

    auto& cube = _programs->_cube;
    cube.bind();
    framebuffer.drawInto({&_cube});
    _bounds.result(Minimum).bind(cube, "minimum", 0);
    _bounds.result(Maximum).bind(cube, "maximum", 1);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void BarnesHutPyramid::build(TexelArray& positions, TexelArrayFramebuffer& framebuffer)
{
    const size_t BoundsInterval = 25;
    const size_t OccupancyInterval = 25;

    // Tuning reads cells from the previous build
    if(_iteration > 0 && _iteration % OccupancyInterval == 0)
        tune(framebuffer);

    if(_iteration % BoundsInterval == 0)
        measureCube(positions, framebuffer);

    _iteration++;

    framebuffer.drawInto({&_cells});
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    auto& leaf = _programs->_leaf;
    leaf.bind();
    positions.bind(leaf, "positions", 0);
    _cube.bind(leaf, "cube", 1);
    leaf.setUniformValue("leafLevel", _leafLevel);
    leaf.setUniformValue("leafOffset", _levelOffsets.at(static_cast<size_t>(_leafLevel)));
    leaf.setUniformValue("pyramidHeight", _cells.height());

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_FUNC_ADD);
    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(_numNodes));
    glDisable(GL_BLEND);

    auto& reduce = _programs->_pyramidReduce;
    reduce.bind();
    framebuffer.drawInto({&_scratch});

    auto levelSize = _numLeaves >> _programs->_numDimensions;

    for(int level = _leafLevel - 1; level >= 0; level--)
    {
        const auto levelOffset = _levelOffsets.at(static_cast<size_t>(level));
        const auto firstRow = levelOffset / TexWidth;
        const auto lastRow = static_cast<int>((static_cast<size_t>(levelOffset) + levelSize - 1) /
            static_cast<size_t>(TexWidth));
        const auto numRows = (lastRow - firstRow) + 1;

        glViewport(0, firstRow, TexWidth, numRows);
        _cells.bind(reduce, "pyramid", 0);
        reduce.setUniformValue("levelOffset", levelOffset);
        reduce.setUniformValue("levelSize", static_cast<GLint>(levelSize));
        reduce.setUniformValue("childOffset", _levelOffsets.at(static_cast<size_t>(level) + 1));
        glDrawArrays(GL_TRIANGLES, 0, 3);

        framebuffer.copyRows(_cells, firstRow, numRows);

        levelSize >>= _programs->_numDimensions;
    }
}

void BarnesHutPyramid::bind(QOpenGLShaderProgram& program, int firstUnit)
{
    const float OpeningThreshold = 0.8f;

    _cells.bind(program, "pyramid", firstUnit);
    _cube.bind(program, "cube", firstUnit + 1);
    program.setUniformValue("leafLevel", _leafLevel);
    program.setUniformValueArray("levelOffsets", _levelOffsets.data(), MaximumLevels);
    program.setUniformValue("openingThreshold", OpeningThreshold);
}

void BarnesHutPyramid::tune(TexelArrayFramebuffer& framebuffer)
{
    const float DeepenAbove = 32.0f;
    const float ShallowBelow = 3.0f;

    auto& occupancy = _programs->_occupancy;
    occupancy.bind();
    _cells.bind(occupancy, "pyramid", 0);
    occupancy.setUniformValue("leafOffset", _levelOffsets.at(static_cast<size_t>(_leafLevel)));
    _occupancy.run(framebuffer, occupancy, _programs->_occupancyReduce);

    std::array<QVector4D, 1> fullest;

    if(!_occupancyReadback.read(_occupancy.result(), fullest))
        return;

    if(fullest.at(0).x() > DeepenAbove && _leafLevel < maximumLeafLevel(_programs->_numDimensions))
        setLeafLevel(_leafLevel + 1);
    else if(fullest.at(0).x() < ShallowBelow && _leafLevel > MinimumLeafLevel)
        setLeafLevel(_leafLevel - 1);
}
