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

#include "adjacencymatrixtabulardataparser.h"

#include "shared/graph/edgelist.h"
#include "shared/graph/elementid_containers.h"
#include "shared/graph/undirectededge.h"

#include "shared/loading/graphsizeestimate.h"
#include "shared/loading/adjacencymatrixutils.h"

#include <QPoint>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <ranges>
#include <vector>

MatrixTypeResult AdjacencyMatrixTabularDataParser::onParseComplete()
{
    const auto& data = tabularData();
    QPoint topLeft;
    EdgeList edgeList;

    setProgress(-1);

    MatrixTypeResult result;

    if(result = AdjacencyMatrixUtils::isEdgeList(data); result)
    {
        std::map<QString, NodeId> nodeIds;
        const auto nodeIdFor = [&nodeIds](const QString& cell)
            { return nodeIds.try_emplace(cell, nodeIds.size()).first->second; };

        for(size_t rowIndex = 0; rowIndex < data.numRows(); rowIndex++)
        {
            const auto source = nodeIdFor(data.valueAt(0, rowIndex));
            const auto target = nodeIdFor(data.valueAt(1, rowIndex));
            const double weight = data.valueAt(2, rowIndex).toDouble();
            const EdgeListEdge edge{._source = source, ._target = target, ._weight = weight};

            edgeList.emplace_back(edge);

            setProgress(static_cast<int>((rowIndex * 100) / data.numRows()));
        }
    }
    else if(result = AdjacencyMatrixUtils::isAdjacencyMatrix(data, &topLeft); result)
    {
        for(auto rowIndex = static_cast<size_t>(topLeft.y()); rowIndex < data.numRows(); rowIndex++)
        {
            for(auto columnIndex = static_cast<size_t>(topLeft.x()); columnIndex < data.numColumns(); columnIndex++)
            {
                const double weight = data.valueAt(columnIndex, rowIndex).toDouble();

                if(weight == 0.0)
                    continue;

                edgeList.emplace_back(EdgeListEdge{._source = NodeId(rowIndex - static_cast<size_t>(topLeft.y())),
                    ._target = NodeId(columnIndex - static_cast<size_t>(topLeft.x())), ._weight = weight});
            }

            setProgress(static_cast<int>((rowIndex * 100) / data.numRows()));
        }
    }
    else
        return result;

    setProgress(-1);

    _binaryMatrix = true;
    double lastSeenWeight = 0.0;
    for(const auto& edge : edgeList)
    {
        if(lastSeenWeight != 0.0 && edge._weight != lastSeenWeight)
        {
            _binaryMatrix = false;
            break;
        }

        lastSeenWeight = edge._weight;
    }

    emit binaryMatrixChanged();

    std::vector<UndirectedEdge> nonLoopEdges;
    NodeIdHashSet nodes;
    NodeIdHashSet nodesWithLoops;

    for(const auto& edge : edgeList)
    {
        nodes.insert(edge._source);
        nodes.insert(edge._target);

        if(edge._source == edge._target)
            nodesWithLoops.insert(edge._source);
        else
            nonLoopEdges.emplace_back(edge._source, edge._target);
    }

    std::ranges::sort(nonLoopEdges);

    _allEdgesDuplicated = !nonLoopEdges.empty() &&
        std::ranges::all_of(nonLoopEdges | std::views::chunk_by(std::equal_to{}),
            [](const auto& run) { return std::ranges::distance(run) > 1; });
    _allNodesHaveLoops = !nodes.empty() && nodesWithLoops.size() == nodes.size();

    emit allEdgesDuplicatedChanged();
    emit allNodesHaveLoopsChanged();

    _graphSizeEstimate = graphSizeEstimateThreshold(edgeList);
    emit graphSizeEstimateChanged();

    return result;
}
