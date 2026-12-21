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

#ifndef GPUFORCEDIRECTEDLAYOUT_H
#define GPUFORCEDIRECTEDLAYOUT_H

#include "layout.h"
#include "layoutfactory.h"

#include "app/graph/csradjacency.h"
#include "app/layout/forcedirectedlayoutstability.h"
#include "app/layout/gpu/forcedirectedsimulation.h"

#include "shared/graph/elementid.h"

#include <QObject>
#include <QOffscreenSurface>
#include <QString>

#include <atomic>
#include <memory>

using namespace Qt::Literals::StringLiterals;

class ForceDirectedMetaLayout;

class GpuForceDirectedLayout : public Layout
{
    Q_OBJECT

    friend class ForceDirectedMetaLayout;

public:
    GpuForceDirectedLayout(const IGraphComponent& graphComponent,
        NodeLayoutPositions& positions,
        Layout::Dimensionality dimensionalityMode,
        const LayoutSettings* settings);

    ~GpuForceDirectedLayout() override;

    bool finished() const override { return _finished || graphComponent().numNodes() == 1; }
    void unfinish() override;

    void invalidate() override { _rebuildRequired = true; }

    bool execute(bool firstIteration, Dimensionality dimensionality) override;

private:
    CSRAdjacency _adjacency;
    std::unique_ptr<ForceDirectedSimulation> _simulation;

    ForceDirectedLayoutStability _stability;

    bool _rebuildRequired = true;
    bool _flattened = false;
    bool _isBatched = false;

    std::atomic_bool _finished = false;

    ForceDirectedMetaLayout& forceDirectedMetaLayout();
    void rebuild(Dimensionality dimensionality);
    void checkStability(size_t iterations);
};

class GpuForceDirectedLayoutFactory : public LayoutFactory
{
public:
    explicit GpuForceDirectedLayoutFactory(GraphModel* graphModel);

    QString name() const override { return u"ForceDirected"_s; }
    QString displayName() const override { return QObject::tr("Force Directed"); }
    std::unique_ptr<Layout> create(ComponentId componentId,
        NodeLayoutPositions& nodePositions, Layout::Dimensionality dimensionalityMode) override;
    std::unique_ptr<MetaLayout> createMeta() override;

private:
    QOffscreenSurface _surface;
};

#endif // GPUFORCEDIRECTEDLAYOUT_H
