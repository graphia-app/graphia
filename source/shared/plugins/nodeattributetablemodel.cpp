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

#include "nodeattributetablemodel.h"

#include "shared/ui/iselectionmanager.h"
#include "shared/graph/igraphmodel.h"
#include "shared/graph/igraph.h"
#include "shared/commands/icommandmanager.h"
#include "shared/attributes/iattribute.h"
#include "shared/attributes/valuetype.h"

#include "shared/utils/container.h"
#include "shared/utils/string.h"

#include <QObject>
#include <QSet>
#include <QtGlobal>

#include <algorithm>
#include <functional>
#include <iterator>
#include <utility>

void NodeAttributeTableModel::initialise(IDocument* document, IUserNodeData* userNodeData)
{
    _roleNames.insert(Roles::NodeSelectedRole, "nodeSelected");
    _roleNames.insert(Qt::DisplayRole, "display");

    _document = document;
    _userNodeData = userNodeData;
    _graph = &_document->graphModel()->graph();

    const auto* graphModel = _document->graphModel();

    updateColumnNames();

    const auto* modelQObject = dynamic_cast<const QObject*>(graphModel);
    connect(modelQObject, SIGNAL(attributesChanged(QStringList,QStringList,QStringList,bool)),
            this, SLOT(onAttributesChanged(QStringList,QStringList,QStringList,bool)), Qt::DirectConnection);

    const auto* graphQObject = dynamic_cast<const QObject*>(&graphModel->graph());
    connect(graphQObject, SIGNAL(graphChanged(const Graph*,bool)),
            this, SLOT(onGraphChanged(const Graph*,bool)), Qt::DirectConnection);
}

QStringList NodeAttributeTableModel::columnNames() const
{
    // First make a list from the user data that has been exposed as attributes; the only
    // reason we do this instead of directly using the general list of attributes (below)
    // is because we want to preserve the order in which the attributes were created
    QStringList list = u::toQStringList(_userNodeData->exposedAttributeNames());

    for(const auto& attributeName : _document->graphModel()->attributeNames(ElementType::Node))
    {
        const auto* attribute = _document->graphModel()->attributeByName(attributeName);
        Q_ASSERT(attribute != nullptr);

        // Skip the ones that should have already been added or we can't display in a table
        if(attribute->userDefined() || attribute->hasParameter())
            continue;

        Q_ASSERT(!list.contains(attributeName));
        list.append(attributeName);
    }

    return list;
}

int NodeAttributeTableModel::indexForColumnName(const QString& columnName)
{
    const auto index = _pendingColumnNames.indexOf(columnName);
    Q_ASSERT(index >= 0);
    return static_cast<int>(index);
}

QVariant NodeAttributeTableModel::dataValue(size_t row, const QString& columnName) const
{
    const auto* attribute = _document->graphModel()->attributeByName(columnName);
    if(attribute != nullptr && attribute->isValid())
    {
        Q_ASSERT(attribute->elementType() == ElementType::Node);

        const auto nodeId = _userNodeData->elementIdForIndex(row);
        if(!attribute->valueMissingOf(nodeId))
        {
            auto value = attribute->valueOf(nodeId);

            if(value.typeId() == QMetaType::QString)
                return attribute->displayValue(value.toString());

            return value;
        }
    }

    return {};
}

void NodeAttributeTableModel::updateColumnNames()
{
    const std::unique_lock<std::recursive_mutex> lock(_updateMutex);

    // These reach the main thread when data with these columns is published
    _pendingColumnNames = columnNames();
    Q_ASSERT(u::hasUniqueValues(u::toQStringVector(_pendingColumnNames)));
}

void NodeAttributeTableModel::updateColumn(int role, NodeAttributeTableModel::Column& column,
    const QString& columnName)
{
    column.resize(static_cast<size_t>(rowCount()));

    const auto selectedNodeIds = role == Roles::NodeSelectedRole ?
        _document->selectionManager()->selectedNodes() : NodeIdSet();

    for(size_t row = 0; std::cmp_less(row, rowCount()); row++)
    {
        const NodeId nodeId = _userNodeData->elementIdForIndex(row);

        if(nodeId.isNull() || !_document->graphModel()->graph().containsNodeId(nodeId))
        {
            // The graph doesn't necessarily have a node for every row since
            // it may have been transformed, leaving empty rows
            column.at(row) = {};
        }
        else if(role == Roles::NodeSelectedRole)
            column.at(row) = selectedNodeIds.contains(nodeId);
        else
            column.at(row) = dataValue(row, columnName);
    }
}

NodeAttributeTableModel::ColumnPtr NodeAttributeTableModel::makeColumn(int role,
    const QString& columnName, const ColumnPtr& previous)
{
    Column column;
    updateColumn(role, column, columnName);

    // Keep the previous column if it's the same, so that it doesn't look changed
    if(previous != nullptr && *previous == column)
        return previous;

    return std::make_shared<const Column>(std::move(column));
}

void NodeAttributeTableModel::update()
{
    const std::unique_lock<std::recursive_mutex> lock(_updateMutex);

    auto previousData = std::move(_pendingData);
    _pendingData.clear();

    _pendingNodeSelectedColumn = makeColumn(Roles::NodeSelectedRole, {}, _pendingNodeSelectedColumn);

    for(const auto& columnName : std::as_const(_pendingColumnNames))
    {
        const auto index = _pendingData.size();
        _pendingData.emplace_back(makeColumn(Qt::DisplayRole, columnName,
            index < previousData.size() ? previousData.at(index) : nullptr));
    }

    publish();
}

void NodeAttributeTableModel::publish()
{
    const std::unique_lock<std::recursive_mutex> lock(_updateMutex);

    QMetaObject::invokeMethod(this, [this, data = _pendingData, columnNames = _pendingColumnNames,
        nodeSelectedColumn = _pendingNodeSelectedColumn] mutable
    {
        onUpdateComplete(std::move(data), std::move(columnNames), std::move(nodeSelectedColumn));
    });
}

void NodeAttributeTableModel::onUpdateComplete(Table data, QStringList columnNames, ColumnPtr nodeSelectedColumn)
{
    const auto namesChanged = columnNames != _columnNames;
    const auto nodeSelectionChanged = nodeSelectedColumn != _nodeSelectedColumn;

    if(namesChanged)
    {
        beginResetModel();
        _data = std::move(data);
        _columnNames = std::move(columnNames);
        _nodeSelectedColumn = std::move(nodeSelectedColumn);
        endResetModel();
    }
    else
    {
        Q_ASSERT(data.size() == _data.size());

        std::vector<bool> columnChanged(data.size());
        for(size_t column = 0; column < data.size(); column++)
            columnChanged.at(column) = data.at(column) != _data.at(column);

        _data = std::move(data);
        _nodeSelectedColumn = std::move(nodeSelectedColumn);

        // Each run of adjacent changed columns
        if(rowCount() > 0)
        {
            for(size_t first = 0; first < columnChanged.size(); first++)
            {
                if(!columnChanged.at(first))
                    continue;

                auto last = first;
                while(last + 1 < columnChanged.size() && columnChanged.at(last + 1))
                    last++;

                emit dataChanged(index(0, static_cast<int>(first)),
                    index(rowCount() - 1, static_cast<int>(last)), {Qt::DisplayRole});

                first = last;
            }
        }
    }

    if(namesChanged)
        emit columnNamesChanged();

    if(nodeSelectionChanged)
        emit selectionChanged();
}

void NodeAttributeTableModel::onGraphChanged(const Graph*, bool changeOccurred)
{
    if(changeOccurred)
    {
        _document->commandManager()->setPhase(tr("Attribute Table"));
        update();
        _document->commandManager()->clearPhase();
    }
}

bool NodeAttributeTableModel::columnIsCalculated(const QString& columnName) const
{
    const auto* graphModel = _document->graphModel();
    const auto* attribute = graphModel->attributeByName(columnName);

    if(attribute != nullptr && attribute->isValid())
        return !attribute->userDefined();

    return true;
}

bool NodeAttributeTableModel::columnIsHiddenByDefault(const QString&) const
{
    return false;
}

void NodeAttributeTableModel::moveFocusToNodeForRowIndex(size_t row)
{
    const auto nodeId = _userNodeData->elementIdForIndex(row);
    _document->moveFocusToNode(nodeId);
}

void NodeAttributeTableModel::moveFocusToNodesForRowIndices(const std::vector<int>& rows)
{
    std::vector<NodeId> nodeIds;
    nodeIds.reserve(rows.size());

    std::ranges::transform(rows, std::back_inserter(nodeIds),
        [this](int row) { return _userNodeData->elementIdForIndex(static_cast<size_t>(row)); });

    _document->moveFocusToNodes(nodeIds);
}

bool NodeAttributeTableModel::columnIsFloatingPoint(const QString& columnName) const
{
    const auto* graphModel = _document->graphModel();
    const auto* attribute = graphModel->attributeByName(columnName);

    if(attribute != nullptr && attribute->isValid())
        return attribute->valueType() == ValueType::Float;

    return false;
}

bool NodeAttributeTableModel::columnIsNumerical(const QString& columnName) const
{
    const auto* graphModel = _document->graphModel();
    const auto* attribute = graphModel->attributeByName(columnName);

    if(attribute != nullptr && attribute->isValid())
        return attribute->valueType() & ValueType::Numerical;

    return false;
}

QString NodeAttributeTableModel::displayNameFor(const QString& columnName) const
{
    if(columnName.isEmpty())
        return columnName;

    return _document->graphModel()->attributeDisplayName(columnName);
}

QString NodeAttributeTableModel::descriptionFor(const QString& columnName) const
{
    const auto* graphModel = _document->graphModel();

    if(columnName.isEmpty() || !graphModel->attributeExists(columnName))
        return {};

    const auto* attribute = graphModel->attributeByName(columnName);

    if(attribute != nullptr && attribute->isValid())
        return attribute->description();

    return {};
}

QString NodeAttributeTableModel::columnNameFor(size_t column) const
{
    Q_ASSERT(std::cmp_less(column, _columnNames.size()));
    return _columnNames.at(static_cast<int>(column));
}

template<typename RelatedNodesFn>
static std::vector<int> relatedNodes(const IUserNodeData* userNodeData,
    const std::vector<int>& rows, const RelatedNodesFn& relatedNodesFn)
{
    NodeIdSet relatedNodeIds;

    for(const auto row : rows)
    {
        const auto nodeId = userNodeData->elementIdForIndex(static_cast<size_t>(row));
        relatedNodeIds.insert(nodeId);
        auto nodeIds = relatedNodesFn(nodeId);
        relatedNodeIds.insert(nodeIds.begin(), nodeIds.end());
    }

    std::vector<int> relatedRows;
    relatedRows.reserve(relatedNodeIds.size());

    for(const auto nodeId : relatedNodeIds)
    {
        auto row = userNodeData->indexFor(nodeId);
        relatedRows.push_back(static_cast<int>(row));
    }

    return relatedRows;
}

std::vector<int> NodeAttributeTableModel::sourcesOf(const std::vector<int>& rows) const
{
    return relatedNodes(_userNodeData, rows, [this](auto nodeId)
    {
        return _document->graphModel()->graph().sourcesOf(nodeId);
    });
}

std::vector<int> NodeAttributeTableModel::targetsOf(const std::vector<int>& rows) const
{
    return relatedNodes(_userNodeData, rows, [this](auto nodeId)
    {
        return _document->graphModel()->graph().targetsOf(nodeId);
    });
}

std::vector<int> NodeAttributeTableModel::neighboursOf(const std::vector<int>& rows) const
{
    return relatedNodes(_userNodeData, rows, [this](auto nodeId)
    {
        return _document->graphModel()->graph().neighboursOf(nodeId);
    });
}

void NodeAttributeTableModel::cropTo(const std::vector<int>& rows) const
{
    NodeIdSet nodeIds;

    for(const auto row : rows)
    {
        const auto nodeId = _userNodeData->elementIdForIndex(static_cast<size_t>(row));
        nodeIds.insert(nodeId);
    }

    _document->selectNodes(nodeIds);
}

void NodeAttributeTableModel::onAttributesChanged(QStringList added, QStringList removed, QStringList changed, bool graphChanged)
{
    const std::unique_lock<std::recursive_mutex> lock(_updateMutex);

    const auto attributeIneligible = [this](const auto& name)
    {
        const auto* attribute = _document->graphModel()->attributeByName(name);
        return attribute->elementType() != ElementType::Node || attribute->hasParameter();
    };

    // Ignore any non-node attributes, or attributes with parameters
    added.erase(std::ranges::remove_if(added, attributeIneligible).begin(), added.end());
    changed.erase(std::ranges::remove_if(changed, attributeIneligible).begin(), changed.end());
    // (We don't do any filtering on removed as the attributes don't exist to be queried)

    QSet<QString> addedSet(added.begin(), added.end());
    QSet<QString> removedSet(removed.begin(), removed.end());
    QSet<QString> changedSet(changed.begin(), changed.end());

    // Identify any attributes that have been simultaneously added and removed
    auto addedAndRemovedSet = addedSet;
    addedAndRemovedSet.intersect(removedSet);

    // Move them to the set of changed attributes
    addedSet.subtract(addedAndRemovedSet);
    removedSet.subtract(addedAndRemovedSet);
    changedSet.unite(addedAndRemovedSet);

    // Assert that either no attributes are being added, or the ones that are are not in the table already
    Q_ASSERT(addedSet.isEmpty() || !addedSet.intersects({_pendingColumnNames.begin(), _pendingColumnNames.end()}));

    // Ignore attribute names that aren't in the table
    removedSet.intersect({_pendingColumnNames.cbegin(), _pendingColumnNames.cend()});

    const auto indicesForColumnNames = [this](const auto& names, auto compare)
    {
        std::vector<size_t> indices;
        std::transform(names.begin(), names.end(), std::back_inserter(indices),
            [this](const auto& name) { return static_cast<size_t>(indexForColumnName(name)); });
        std::sort(indices.begin(), indices.end(), compare);
        return indices;
    };

    const std::vector<size_t> changedIndices = indicesForColumnNames(changedSet, std::less<>());
    for(const size_t index : changedIndices)
    {
        const auto& columnName = _pendingColumnNames.at(static_cast<int>(index));
        auto& column = _pendingData.at(index);
        column = makeColumn(Qt::DisplayRole, columnName, column);
    }

    const std::vector<size_t> removedIndices = indicesForColumnNames(removedSet, std::greater<>());
    for(const size_t index : removedIndices)
    {
        Q_ASSERT(index < _pendingData.size());
        _pendingData.erase(_pendingData.begin() + static_cast<int>(index));
    }

    updateColumnNames();

    const std::vector<size_t> addedIndices = indicesForColumnNames(addedSet, std::less<>());
    for(const size_t index : addedIndices)
    {
        const auto& columnName = _pendingColumnNames.at(static_cast<int>(index));
        auto column = makeColumn(Qt::DisplayRole, columnName);

        if(index < _pendingData.size())
            _pendingData.insert(_pendingData.begin() + static_cast<int>(index), std::move(column));
        else
        {
            _pendingData.resize(index + 1);
            _pendingData.at(index) = std::move(column);
        }
    }

    if(!graphChanged && (!addedIndices.empty() || !removedIndices.empty() || !changedIndices.empty()))
        publish();
}

int NodeAttributeTableModel::rowCount(const QModelIndex&) const
{
    return static_cast<int>(_userNodeData->numValues());
}

int NodeAttributeTableModel::columnCount(const QModelIndex&) const
{
    return static_cast<int>(_columnNames.size());
}

QVariant NodeAttributeTableModel::data(const QModelIndex& index, int role) const
{
    const auto column = static_cast<size_t>(index.column());
    if(role == Qt::DisplayRole)
    {
        if(column >= _data.size() || _data.at(column) == nullptr)
            return {};

        const auto& dataColumn = *_data.at(column);

        const auto row = static_cast<size_t>(index.row());
        if(row >= dataColumn.size())
            return {};

        return dataColumn.at(row);
    }

    if(role == Roles::NodeSelectedRole && _nodeSelectedColumn != nullptr)
    {
        const auto row = static_cast<size_t>(index.row());
        if(row < _nodeSelectedColumn->size())
            return _nodeSelectedColumn->at(row);
    }
    return {};
}

void NodeAttributeTableModel::onSelectionChanged()
{
    ColumnPtr previousNodeSelectedColumn;

    {
        const std::unique_lock<std::recursive_mutex> lock(_updateMutex);
        previousNodeSelectedColumn = _pendingNodeSelectedColumn;
    }

    // Reselecting the same nodes still counts, so this is always passed on; keeping
    // the same column lets onUpdateComplete see that the selection hasn't changed
    auto nodeSelectedColumn = makeColumn(Roles::NodeSelectedRole, {}, previousNodeSelectedColumn);

    {
        // publish takes the selection from here, so it must be the latest
        const std::unique_lock<std::recursive_mutex> lock(_updateMutex);
        _pendingNodeSelectedColumn = nodeSelectedColumn;
    }

    QMetaObject::invokeMethod(this, [this, nodeSelectedColumn = std::move(nodeSelectedColumn)] mutable
    {
        _nodeSelectedColumn = std::move(nodeSelectedColumn);
        emit selectionChanged();
    });
}
