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

#ifndef SELECTIONMANAGER_H
#define SELECTIONMANAGER_H

#include "shared/ui/iselectionmanager.h"
#include "shared/utils/namedbool.h"

#include <QObject>
#include <QString>

#include <cstddef>
#include <atomic>
#include <mutex>
#include <vector>

class GraphModel;

class SelectionManager : public QObject, public ISelectionManager
{
    Q_OBJECT
public:
    explicit SelectionManager(const GraphModel& graphModel);

    NodeIdSet selectedNodes() const override;
    NodeIdSet unselectedNodes() const override;
    size_t numNodesSelected() const override;

    bool selectNode(NodeId nodeId) override;
    bool selectNodes(const NodeIdSet& nodeIds) override;
    bool selectNodes(const std::vector<NodeId>& nodeIds);

    bool deselectNode(NodeId nodeId) override;
    bool deselectNodes(const NodeIdSet& nodeIds) override;
    bool deselectNodes(const std::vector<NodeId>& nodeIds);

    bool toggleNode(NodeId nodeId);

    bool nodeIsSelected(NodeId nodeId) const override;
    bool nodesAreSelected() const override;

    bool selectAllNodes() override;
    bool clearNodeSelection() override;
    void invertNodeSelection() override;

    bool replaceSelectionWith(const NodeIdSet& nodeIds);
    bool replaceSelectionWith(const std::vector<NodeId>& nodeIds);

    void setNodesMask(const NodeIdSet& nodeIds, NamedBool<"applyMask"> applyMask = "applyMask"_yes);
    void setNodesMask(const std::vector<NodeId>& nodeIds, NamedBool<"applyMask"> applyMask = "applyMask"_yes);
    void clearNodesMask();
    bool nodesMaskActive() const;

    QString numNodesSelectedAsString() const;

    // Fn returning false is analogous to break
    template<typename Fn>
    void forEachSelectedNode(const Fn& fn) const
    {
        const std::unique_lock<std::recursive_mutex> lock(_mutex);

        for(const auto nodeId : _selectedNodeIds)
        {
            if(!fn(nodeId)) // cppcheck-suppress useStlAlgorithm
                return;
        }
    }

    void suppressSignals();

private:
    const GraphModel* _graphModel = nullptr;

    mutable std::recursive_mutex _mutex;
    NodeIdSet _selectedNodeIds;

    // Temporary storage for NodeIds that have been deleted
    std::vector<NodeId> _deletedNodes;

    NodeIdSet _nodeIdsMask;

    std::atomic_bool _suppressSignals = false;

    bool signalsSuppressed();

    template<typename Fn>
    bool callFnAndMaybeEmit(const Fn& fn)
    {
        bool selectionWillChange = false;

        {
            const std::unique_lock<std::recursive_mutex> lock(_mutex);
            selectionWillChange = fn();
        }

        if(!signalsSuppressed() && selectionWillChange)
            emit selectionChanged(this);

        return selectionWillChange;
    }

signals:
    void selectionChanged(const SelectionManager* selectionManager);
    void nodesMaskChanged();
};

#endif // SELECTIONMANAGER_H
