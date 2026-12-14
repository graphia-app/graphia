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

#ifndef ADJACENCYMATRIXTABULARDATAPARSER_H
#define ADJACENCYMATRIXTABULARDATAPARSER_H

#include "shared/graph/elementid.h"
#include "tabulardataparser.h"

#include "shared/loading/tabulardata.h"

#include <QVariantMap>
#include <QQmlEngine>

template<typename> class IUserElementData;
using IUserNodeData = IUserElementData<NodeId>;
using IUserEdgeData = IUserElementData<EdgeId>;

class AdjacencyMatrixTabularDataParser : public TabularDataParser
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantMap graphSizeEstimate READ graphSizeEstimate NOTIFY graphSizeEstimateChanged)
    Q_PROPERTY(bool binaryMatrix MEMBER _binaryMatrix NOTIFY binaryMatrixChanged)
    Q_PROPERTY(bool allEdgesDuplicated READ allEdgesDuplicated NOTIFY allEdgesDuplicatedChanged)
    Q_PROPERTY(bool allNodesHaveLoops READ allNodesHaveLoops NOTIFY allNodesHaveLoopsChanged)

private:
    QVariantMap _graphSizeEstimate;
    bool _binaryMatrix = true;
    bool _allEdgesDuplicated = false;
    bool _allNodesHaveLoops = false;

    QVariantMap graphSizeEstimate() const { return _graphSizeEstimate; }
    bool allEdgesDuplicated() const { return _allEdgesDuplicated; }
    bool allNodesHaveLoops() const { return _allNodesHaveLoops; }

    MatrixTypeResult onParseComplete() override;

signals:
    void graphSizeEstimateChanged();
    void binaryMatrixChanged();
    void allEdgesDuplicatedChanged();
    void allNodesHaveLoopsChanged();
};

#endif // ADJACENCYMATRIXTABULARDATAPARSER_H
