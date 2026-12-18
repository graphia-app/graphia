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

#ifndef FORCEDIRECTEDSIMULATION_H
#define FORCEDIRECTEDSIMULATION_H

#include "barneshutpyramid.h"
#include "texelarray.h"
#include "texelarrayframebuffer.h"
#include "texelarrayreadback.h"

#include "app/rendering/openglfunctions.h"

#include "shared/graph/elementid.h"

#include <QVector4D>

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

class Cancellable;
class CSRAdjacency;
struct ForceDirectedPrograms;
class LayoutSettings;
class NodeLayoutPositions;

class ForceDirectedSimulation : public OpenGLFunctions
{
public:
    static const int NodesTexWidth;
    static const int NeighboursTexWidth;

    enum class RepulsionMethod : unsigned char { AllPairs, BarnesHut };

    ForceDirectedSimulation(ForceDirectedPrograms& programs,
        const std::vector<const CSRAdjacency*>& components, RepulsionMethod repulsionMethod);

    ForceDirectedSimulation(const ForceDirectedSimulation&) = delete;
    ForceDirectedSimulation& operator=(const ForceDirectedSimulation&) = delete;

    const ForceDirectedPrograms& programs() const { return *_programs; }
    size_t numNodes() const { return _numNodes; }

    void setPositions(const std::vector<NodeId>& nodeIds, const NodeLayoutPositions& positions);

    size_t execute(const Cancellable& cancellable, const LayoutSettings& layoutSettings,
        const std::vector<NodeId>& nodeIds, NodeLayoutPositions& positions);

private:
    ForceDirectedPrograms* _programs = nullptr;
    size_t _numNodes = 0;

    std::array<TexelArray, 2> _positionsTex;
    std::array<TexelArray, 2> _displacementsTex;
    size_t _lastDrawIndex = 0;

    TexelArray _forcesTex;
    TexelArray _neighbourStartsTex;
    TexelArray _neighboursTex;

    std::optional<TexelArray> _componentRangesTex;
    std::optional<BarnesHutPyramid> _pyramid;

    TexelArrayFramebuffer _framebuffer;
    TexelArrayReadback _readback;

    std::vector<QVector4D> _contiguousPositions;

    size_t _iterationsPerExecute = 1;
    double _secondsPerIteration = 0.0;

    size_t _pendingReadIterations = 0;

    bool readPositions(const std::vector<NodeId>& nodeIds, NodeLayoutPositions& positions);
    void iterate(const LayoutSettings& layoutSettings);
    void integrate();
    void measure(size_t iterations, double seconds);
};

#endif // FORCEDIRECTEDSIMULATION_H
