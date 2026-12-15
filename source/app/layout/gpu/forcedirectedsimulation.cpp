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

#include "forcedirectedsimulation.h"

#include "forcedirectedprograms.h"

#include "app/graph/csradjacency.h"
#include "app/layout/layoutsettings.h"
#include "app/layout/nodepositions.h"

#include "shared/utils/cancellable.h"

#include <QOpenGLShaderProgram>
#include <QtGlobal>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numeric>

using namespace Qt::Literals::StringLiterals;

const int ForceDirectedSimulation::NodesTexWidth = 1024;
const int ForceDirectedSimulation::NeighboursTexWidth = 2048;

static size_t numNodesIn(const std::vector<const CSRAdjacency*>& components)
{
    return std::accumulate(components.begin(), components.end(), size_t{0},
        [](size_t total, const CSRAdjacency* component) { return total + component->numNodes(); });
}

static size_t totalNodeDegreeIn(const std::vector<const CSRAdjacency*>& components)
{
    return std::accumulate(components.begin(), components.end(), size_t{0},
        [](size_t total, const CSRAdjacency* component) { return total + component->neighbours().size(); });
}

ForceDirectedSimulation::ForceDirectedSimulation(ForceDirectedPrograms& programs,
    const std::vector<const CSRAdjacency*>& components, RepulsionMethod repulsionMethod) :
    _programs(&programs), _numNodes(numNodesIn(components)),
    _positionsTex{TexelArray(_numNodes, NodesTexWidth, GL_RGBA32F), TexelArray(_numNodes, NodesTexWidth, GL_RGBA32F)},
    _displacementsTex{TexelArray(_numNodes, NodesTexWidth, GL_RGBA32F), TexelArray(_numNodes, NodesTexWidth, GL_RGBA32F)},
    _forcesTex(_numNodes, NodesTexWidth, GL_RGBA32F),
    _neighbourStartsTex(_numNodes + 1, NeighboursTexWidth, GL_R32UI),
    _neighboursTex(std::max<size_t>(totalNodeDegreeIn(components), 1), NeighboursTexWidth, GL_R32UI)
{
    resolveOpenGLFunctions();

    const auto usePyramid = repulsionMethod == RepulsionMethod::BarnesHut;

    // Under Barnes-Hut, using the pyramid, we can only deal with one component at a time
    Q_ASSERT(!usePyramid || components.size() == 1);

    std::vector<uint32_t> neighbourStarts(_neighbourStartsTex.capacity(), 0);
    std::vector<uint32_t> neighbours(_neighboursTex.capacity(), 0);

    if(!usePyramid)
        _componentRangesTex.emplace(_numNodes, NodesTexWidth, GL_RG32UI);

    std::vector<uint32_t> componentRanges(_componentRangesTex ? _componentRangesTex->capacity() * 2 : 0, 0);

    uint32_t firstNode = 0;
    uint32_t firstNeighbour = 0;

    for(const auto* component : components)
    {
        const auto componentSize = static_cast<uint32_t>(component->numNodes());
        const auto& componentStarts = component->neighbourStarts();
        const auto& componentNeighbours = component->neighbours();

        for(uint32_t node = 0; node < componentSize; node++)
            neighbourStarts.at(firstNode + node) = componentStarts.at(node) + firstNeighbour;

        for(size_t i = 0; i < componentNeighbours.size(); i++)
            neighbours.at(firstNeighbour + i) = componentNeighbours.at(i) + firstNode;

        if(!usePyramid)
        {
            for(size_t node = firstNode; node < firstNode + componentSize; node++)
            {
                componentRanges.at(node * 2) = firstNode;
                componentRanges.at((node * 2) + 1) = firstNode + componentSize;
            }
        }

        firstNode += componentSize;
        firstNeighbour += static_cast<uint32_t>(componentNeighbours.size());
    }

    neighbourStarts.at(_numNodes) = firstNeighbour;

    _neighbourStartsTex.upload(neighbourStarts.data());
    _neighboursTex.upload(neighbours.data());

    if(usePyramid)
        _pyramid.emplace(programs, _numNodes);
    else
        _componentRangesTex->upload(componentRanges.data());
}

void ForceDirectedSimulation::setPositions(const std::vector<NodeId>& nodeIds, const NodeLayoutPositions& positions)
{
    Q_ASSERT(nodeIds.size() == _numNodes);

    _contiguousPositions.assign(_positionsTex.front().capacity(), QVector4D());

    for(size_t i = 0; i < _numNodes; i++)
        _contiguousPositions.at(i) = QVector4D(positions.get(nodeIds.at(i)), 0.0f);

    for(auto& positionsArray : _positionsTex)
        positionsArray.upload(_contiguousPositions.data());

    std::ranges::fill(_contiguousPositions, QVector4D());

    for(auto& displacementsArray : _displacementsTex)
        displacementsArray.upload(_contiguousPositions.data());

    _lastDrawIndex = 0;
    _readback.discardPending();
    _pendingReadIterations = 0;
}

size_t ForceDirectedSimulation::execute(const Cancellable& cancellable,
    const LayoutSettings& layoutSettings,
    const std::vector<NodeId>& nodeIds, NodeLayoutPositions& positions)
{
    const auto start = std::chrono::steady_clock::now();
    size_t iterations = 0;

    for(; iterations < _iterationsPerExecute && !cancellable.cancelled(); iterations++)
        iterate(layoutSettings);

    if(iterations == 0)
        return 0;

    if(!readPositions(nodeIds, positions))
    {
        // The next read collects what this one asked for
        _pendingReadIterations = iterations;
        return 0;
    }

    const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

#ifdef Q_OS_WASM
    // On the web build, the read is synchronous, so no read is pending
    measure(iterations, seconds);
#else
    measure(_pendingReadIterations != 0 ? _pendingReadIterations : iterations, seconds);
    _pendingReadIterations = iterations;
#endif

    return iterations;
}

bool ForceDirectedSimulation::readPositions(const std::vector<NodeId>& nodeIds, NodeLayoutPositions& positions)
{
    Q_ASSERT(nodeIds.size() == _numNodes);

    _contiguousPositions.resize(_positionsTex.front().capacity());

    if(!_readback.read(_positionsTex.at(_lastDrawIndex), _contiguousPositions))
        return false;

    for(size_t i = 0; i < _numNodes; i++)
        positions.set(nodeIds.at(i), _contiguousPositions.at(i).toVector3D());

    return true;
}

void ForceDirectedSimulation::iterate(const LayoutSettings& layoutSettings)
{
    auto& positions = _positionsTex.at(_lastDrawIndex);

    if(_pyramid)
        _pyramid->build(positions, _framebuffer);

    auto& program = _pyramid ? _programs->_barnesHut : _programs->_allPairs;
    program.bind();
    _framebuffer.drawInto({&_forcesTex});

    positions.bind(program, "positions", 0);
    _neighbourStartsTex.bind(program, "neighbourStarts", 1);
    _neighboursTex.bind(program, "neighbours", 2);

    if(_pyramid)
        _pyramid->bind(program, 3);

    if(_componentRangesTex)
        _componentRangesTex->bind(program, "componentRanges", 3);

    const auto shortRange = layoutSettings.value(u"ShortRangeRepulseTerm"_s);
    const auto longRange = 0.01f + layoutSettings.value(u"LongRangeRepulseTerm"_s);

    program.setUniformValue("numNodes", static_cast<GLint>(_numNodes));
    program.setUniformValue("shortRange", shortRange);
    program.setUniformValue("longRange", longRange);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    integrate();
}

void ForceDirectedSimulation::integrate()
{
    const float MaximumDisplacement = 10.0f;

    const auto drawIndex = 1 - _lastDrawIndex;

    auto& program = _programs->_integrate;
    program.bind();
    _framebuffer.drawInto({&_positionsTex.at(drawIndex), &_displacementsTex.at(drawIndex)});

    _positionsTex.at(_lastDrawIndex).bind(program, "positions", 0);
    _forcesTex.bind(program, "forces", 1);
    _displacementsTex.at(_lastDrawIndex).bind(program, "previousDisplacements", 2);

    program.setUniformValue("numNodes", static_cast<GLint>(_numNodes));
    program.setUniformValue("maximumDisplacement", MaximumDisplacement);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    _lastDrawIndex = drawIndex;
}

void ForceDirectedSimulation::measure(size_t iterations, double seconds)
{
    // Bounds how far the layout can run past settling
    const size_t MaximumIterations = 64;

    const double TargetSecondsPerExecute = 0.025;

    // The weight a new measurement gets in the running average
    const double NewMeasurementWeight = 0.25;

    // Smaller changes are ignored so the count doesn't jitter
    const double MinimumRelativeChange = 0.25;

    if(seconds <= 0.0)
        return;

    const auto secondsPerIteration = seconds / static_cast<double>(iterations);

    _secondsPerIteration = _secondsPerIteration > 0.0 ?
        ((1.0 - NewMeasurementWeight) * _secondsPerIteration) + (NewMeasurementWeight * secondsPerIteration) :
        secondsPerIteration;

    const auto wanted = std::clamp(TargetSecondsPerExecute / _secondsPerIteration,
        1.0, static_cast<double>(MaximumIterations));

    const auto current = static_cast<double>(_iterationsPerExecute);

    if(std::abs(wanted - current) > (MinimumRelativeChange * current))
        _iterationsPerExecute = static_cast<size_t>(wanted);
}