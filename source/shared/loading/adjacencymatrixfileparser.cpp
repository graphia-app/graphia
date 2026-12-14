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

#include "adjacencymatrixfileparser.h"

#include "shared/graph/igraphmodel.h"
#include "shared/graph/imutablegraph.h"
#include "shared/loading/iuserelementdata.h"
#include "shared/utils/string.h"

#include <QLocale>
#include <QObject>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

AdjacencyMatrixParser::AdjacencyMatrixParser(IUserNodeData* userNodeData,
    IUserEdgeData* userEdgeData, TabularData* tabularData) :
    _userNodeData(userNodeData), _userEdgeData(userEdgeData)
{
    if(tabularData != nullptr)
        _tabularData = std::move(*tabularData);
}

void AdjacencyMatrixParser::addEdge(IGraphModel* graphModel,
    NodeId sourceNodeId, NodeId targetNodeId,
    double edgeWeight, double absEdgeWeight)
{
    EdgeId edgeId;
    bool setWeights = true;

    if(_skipDuplicates)
        edgeId = graphModel->mutableGraph().firstEdgeIdBetween(sourceNodeId, targetNodeId);

    if(edgeId.isNull())
        edgeId = graphModel->mutableGraph().addEdge(sourceNodeId, targetNodeId);
    else
        setWeights = _userEdgeData->valueBy(edgeId, absoluteEdgeWeightAttribute()._name).toDouble() < absEdgeWeight;

    if(setWeights)
    {
        _userEdgeData->setValueBy(edgeId, edgeWeightAttribute(),
            QString::number(edgeWeight, 'g', QLocale::FloatingPointShortest));
        _userEdgeData->setValueBy(edgeId, absoluteEdgeWeightAttribute(),
            QString::number(absEdgeWeight, 'g', QLocale::FloatingPointShortest));
    }
}

bool AdjacencyMatrixParser::parseAdjacencyMatrix(const TabularData& tabularData, IGraphModel* graphModel)
{
    setProgress(-1);

    if(tabularData.numRows() == 0 || tabularData.numColumns() == 0)
    {
        setFailureReason(QObject::tr("Matrix is empty."));
        return false;
    }

    bool hasColumnHeaders = false;
    bool hasRowHeaders = false;

           // Check first column for row headers
    for(size_t rowIndex = 0; rowIndex < tabularData.numRows(); rowIndex++)
    {
        const auto& value = tabularData.valueAt(0, rowIndex);
        if(rowIndex > 0 && !value.isEmpty() && !u::isNumeric(value))
        {
            hasRowHeaders = true;
            break;
        }
    }

           // Check first row for column headers
    for(size_t columnIndex = 0; columnIndex < tabularData.numColumns(); columnIndex++)
    {
        const auto& value = tabularData.valueAt(columnIndex, 0);
        if(columnIndex > 0 && !value.isEmpty() && !u::isNumeric(value))
        {
            hasColumnHeaders = true;
            break;
        }
    }

    const size_t dataStartRow = hasColumnHeaders ? 1 : 0;
    const size_t dataStartColumn = hasRowHeaders ? 1 : 0;

           // Check datarect is square
    const auto dataHeight = tabularData.numRows() - dataStartRow;
    const auto dataWidth = tabularData.numColumns() - dataStartColumn;
    if(dataWidth != dataHeight)
    {
        setFailureReason(QObject::tr("Matrix is not square."));
        return false;
    }

    const auto totalIterations = static_cast<uint64_t>(tabularData.numColumns() * tabularData.numRows());
    uint64_t progress = 0;

    std::map<size_t, NodeId> indexToNodeId;

    // Nodes are indexed by their position in the data, and named by
    // whichever headers there are, if any
    const auto addNode = [&](size_t index)
    {
        if(indexToNodeId.contains(index))
            return indexToNodeId.at(index);

        QString nodeName;
        if(hasColumnHeaders)
            nodeName = tabularData.valueAt(index + dataStartColumn, 0);
        else if(hasRowHeaders)
            nodeName = tabularData.valueAt(0, index + dataStartRow);

        if(nodeName.isEmpty())
            nodeName = QObject::tr("Node %1").arg(index + 1);

        auto nodeId = graphModel->mutableGraph().addNode();
        _userNodeData->setValueBy(nodeId, nodeNameAttribute(), nodeName);
        graphModel->setNodeName(nodeId, nodeName);

        indexToNodeId[index] = nodeId;

        return nodeId;
    };

    for(size_t rowIndex = dataStartRow; rowIndex < tabularData.numRows(); rowIndex++)
    {
        for(size_t columnIndex = dataStartColumn; columnIndex < tabularData.numColumns(); columnIndex++)
        {
            const auto& value = tabularData.valueAt(columnIndex, rowIndex);
            double edgeWeight = u::toNumber(value);

            if(std::isnan(edgeWeight) || !std::isfinite(edgeWeight))
                edgeWeight = 0.0;

            const auto absEdgeWeight = std::abs(edgeWeight);

            if(absEdgeWeight <= _minimumAbsEdgeWeight)
                continue;

            const auto sourceIndex = rowIndex - dataStartRow;
            const auto targetIndex = columnIndex - dataStartColumn;

            if(_skipLoops && sourceIndex == targetIndex)
                continue;

            // The value in row r and column c is an edge from r's node to c's
            const NodeId sourceNodeId = addNode(sourceIndex);
            const NodeId targetNodeId = addNode(targetIndex);
            addEdge(graphModel, sourceNodeId, targetNodeId, edgeWeight, absEdgeWeight);

            setProgress(static_cast<int>((progress++ * 100) / totalIterations));
        }

        if(cancelled())
        {
            setProgress(-1);
            return false;
        }
    }

    setProgress(-1);

    return true;
}

bool AdjacencyMatrixParser::parseEdgeList(const TabularData& tabularData, IGraphModel* graphModel)
{
    std::map<QString, NodeId> nodeIdMap;

    size_t progress = 0;
    setProgress(-1);

    for(size_t rowIndex = 0; rowIndex < tabularData.numRows(); rowIndex++)
    {
        const auto& firstCell = tabularData.valueAt(0, rowIndex);
        const auto& secondCell = tabularData.valueAt(1, rowIndex);

        auto edgeWeight = u::toNumber(tabularData.valueAt(2, rowIndex));
        if(std::isnan(edgeWeight) || !std::isfinite(edgeWeight))
            edgeWeight = 0.0;

        const auto absEdgeWeight = std::abs(edgeWeight);

        if(absEdgeWeight <= _minimumAbsEdgeWeight)
            continue;

        if(_skipLoops && firstCell == secondCell)
            continue;

        NodeId sourceNodeId;
        NodeId targetNodeId;

        if(!nodeIdMap.contains(firstCell))
        {
            sourceNodeId = graphModel->mutableGraph().addNode();
            nodeIdMap.emplace(firstCell, sourceNodeId);

            const auto nodeName = QObject::tr("Node %1").arg(static_cast<int>(sourceNodeId + 1));
            _userNodeData->setValueBy(sourceNodeId, nodeNameAttribute(), nodeName);
            graphModel->setNodeName(sourceNodeId, nodeName);
        }
        else
            sourceNodeId = nodeIdMap[firstCell];

        if(!nodeIdMap.contains(secondCell))
        {
            targetNodeId = graphModel->mutableGraph().addNode();
            nodeIdMap.emplace(secondCell, targetNodeId);

            const auto nodeName = QObject::tr("Node %1").arg(static_cast<int>(targetNodeId + 1));
            _userNodeData->setValueBy(targetNodeId, nodeNameAttribute(), nodeName);
            graphModel->setNodeName(targetNodeId, nodeName);
        }
        else
            targetNodeId = nodeIdMap[secondCell];

        addEdge(graphModel, sourceNodeId, targetNodeId, edgeWeight, absEdgeWeight);

        if(cancelled())
        {
            setProgress(-1);
            return false;
        }

        setProgress(static_cast<int>((progress++ * 100) / tabularData.numRows()));
    }

    setProgress(-1);

    return true;
}

bool AdjacencyMatrixParser::parse(const QUrl& url, IGraphModel* graphModel)
{
    if(_tabularData.empty() && !parseTabularData(url, graphModel))
        return false;

    const auto edgeListResult = AdjacencyMatrixUtils::isEdgeList(_tabularData);
    if(edgeListResult)
        return parseEdgeList(_tabularData, graphModel);

    const auto adjacencyMatrixResult = AdjacencyMatrixUtils::isAdjacencyMatrix(_tabularData);
    if(adjacencyMatrixResult)
        return parseAdjacencyMatrix(_tabularData, graphModel);

    setFailureReason(QObject::tr("Failed to identify matrix type:\n %1\n %2")
        .arg(edgeListResult._reason, adjacencyMatrixResult._reason));

    return false;
}

QString AdjacencyMatrixParser::log() const
{
    QString text;

    if(_minimumAbsEdgeWeight > 0.0)
    {
        text.append(QObject::tr("Minimum Absolute Edge Weight: %1").arg(
            u::formatNumberScientific(_minimumAbsEdgeWeight)));
    }

    if(_skipDuplicates)
    {
        if(!text.isEmpty()) text.append("\n");
        text.append(QObject::tr("Duplicate Edges Filtered"));
    }

    if(_skipLoops)
    {
        if(!text.isEmpty()) text.append("\n");
        text.append(QObject::tr("Loop Edges Filtered"));
    }

    return text;
}
