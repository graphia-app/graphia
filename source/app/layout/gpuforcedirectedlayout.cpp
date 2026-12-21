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

#include "gpuforcedirectedlayout.h"
#include "fastinitiallayout.h"
#include "forcedirectedmetalayout.h"

#include "app/graph/graph.h"
#include "app/graph/graphmodel.h"
#include "app/rendering/openglfunctions.h"

#include "shared/utils/scopetimer.h"

#include <utility>
#include <vector>

GpuForceDirectedLayout::GpuForceDirectedLayout(const IGraphComponent& graphComponent,
    NodeLayoutPositions& positions,
    Layout::Dimensionality dimensionalityMode, const LayoutSettings* settings) :
    Layout(graphComponent, positions, settings, Iterative::Yes,
        Dimensionality::TwoOrThreeDee, 0.4f, 4),
    _flattened(dimensionalityMode == Layout::Dimensionality::TwoDee)
{}

GpuForceDirectedLayout::~GpuForceDirectedLayout()
{
    if(_isBatched)
        forceDirectedMetaLayout().removeFromBatch(this);
}

ForceDirectedMetaLayout& GpuForceDirectedLayout::forceDirectedMetaLayout()
{
    return dynamic_cast<ForceDirectedMetaLayout&>(*metaLayout());
}

void GpuForceDirectedLayout::rebuild(Dimensionality dimensionality)
{
    auto& meta = forceDirectedMetaLayout();

    if(meta.context() == nullptr)
        return;

    // Below this size, comparing every pair costs less than building a pyramid
    const size_t MinimumPyramidNodes = 4096;

    const auto wasBatched = std::exchange(_isBatched, graphComponent().numNodes() < MinimumPyramidNodes);

    if(_isBatched)
    {
        _simulation.reset();
        meta.addToBatch(this);

        return;
    }

    if(wasBatched)
        meta.removeFromBatch(this);

    _simulation.reset();
    _simulation = std::make_unique<ForceDirectedSimulation>(meta.programs(dimensionality),
        std::vector<const CSRAdjacency*>{&_adjacency},
        ForceDirectedSimulation::RepulsionMethod::BarnesHut);

    _simulation->setPositions(graphComponent().nodeIds(), positions());

    unfinish();
}

bool GpuForceDirectedLayout::execute(bool firstIteration, Dimensionality dimensionality)
{
    bool executed = false;
    bool rebuildRequired = _simulation != nullptr &&
        &forceDirectedMetaLayout().programs(dimensionality) != &_simulation->programs();

    if(firstIteration)
    {
        FastInitialLayout initialLayout(graphComponent(), positions());
        executed = initialLayout.execute(firstIteration, dimensionality);
        rebuildRequired = true;
    }

    if(dimensionality == Dimensionality::ThreeDee && _flattened)
    {
        float jiggle = 0.1f;

        // Force the nodes off the 2D plane
        for(const auto nodeId : nodeIds())
        {
            auto position = positions().get(nodeId);
            position.setZ(jiggle);
            positions().set(nodeId, position);

            jiggle = -jiggle;
        }

        executed = true;
        rebuildRequired = true;
    }

    _flattened = dimensionality == Dimensionality::TwoDee;

    if(std::exchange(_rebuildRequired, false))
    {
        _adjacency = CSRAdjacency(graphComponent());
        rebuildRequired = true;
    }

    if(rebuildRequired)
        rebuild(dimensionality);

    // If it's batched, the simulation is performed in the meta layout
    if(_isBatched)
        return executed;

    if(_simulation == nullptr)
    {
        _finished = true;
        return executed;
    }

    SCOPE_TIMER_MULTISAMPLES(50)

    const auto iterations = _simulation->execute(*this, *_settings,
        graphComponent().nodeIds(), positions());

    if(iterations == 0)
        return executed;

    checkStability(iterations);

    return true;
}

void GpuForceDirectedLayout::checkStability(size_t iterations)
{
    _stability.check(graphComponent().nodeIds(), positions(), iterations);
    _finished = _stability.stable();
}

void GpuForceDirectedLayout::unfinish()
{
    _finished = false;
    _stability = {};

    if(_isBatched)
        forceDirectedMetaLayout().invalidateBatch();
}

GpuForceDirectedLayoutFactory::GpuForceDirectedLayoutFactory(GraphModel* graphModel) :
    LayoutFactory(graphModel)
{
    _layoutSettings.registerSetting("ShortRangeRepulseTerm", QObject::tr("Local"),
        QObject::tr("The repulsive force between nodes that are near each other"),
        1000.0f, 1000000000.0f, 1000000.0f, LayoutSettingScaleType::Log);

    _layoutSettings.registerSetting("LongRangeRepulseTerm", QObject::tr("Global"),
        QObject::tr("The repulsive force between nodes that are far apart"),
        0.0f, 20.0f, 10.0f);

    _surface.setFormat(OpenGLFunctions::minimumFormat());
    _surface.create();
}

std::unique_ptr<Layout> GpuForceDirectedLayoutFactory::create(ComponentId componentId,
    NodeLayoutPositions& nodePositions, Layout::Dimensionality dimensionalityMode)
{
    const auto* component = _graphModel->graph().componentById(componentId);
    return std::make_unique<GpuForceDirectedLayout>(*component, nodePositions,
        dimensionalityMode, &_layoutSettings);
}

std::unique_ptr<MetaLayout> GpuForceDirectedLayoutFactory::createMeta()
{
    return std::make_unique<ForceDirectedMetaLayout>(_surface, _layoutSettings);
}
