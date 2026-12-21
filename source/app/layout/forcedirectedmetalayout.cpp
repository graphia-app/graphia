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

#include "forcedirectedmetalayout.h"

#include "gpuforcedirectedlayout.h"

#include "shared/utils/container.h"
#include "shared/utils/scopetimer.h"

#include <QDebug>

#include <algorithm>
#include <utility>

ForceDirectedMetaLayout::ForceDirectedMetaLayout(QOffscreenSurface& surface,
    const LayoutSettings& settings) :
    _surface(&surface), _settings(&settings)
{}

GpuComputeContext* ForceDirectedMetaLayout::context()
{
    if(!std::exchange(_contextCreationAttempted, true))
    {
        auto context = std::make_unique<GpuComputeContext>(*_surface);

        if(context->valid())
            _context = std::move(context);
        else
            qWarning() << "Force directed layout unavailable: the GPU can't run it";
    }

    return _context.get();
}

ForceDirectedPrograms& ForceDirectedMetaLayout::programs(Layout::Dimensionality dimensionality)
{
    auto& programs = dimensionality == Layout::Dimensionality::TwoDee ?
        _twoDeePrograms : _threeDeePrograms;

    if(programs == nullptr)
        programs = std::make_unique<ForceDirectedPrograms>(dimensionality);

    return *programs;
}

void ForceDirectedMetaLayout::addToBatch(GpuForceDirectedLayout* layout)
{
    if(!u::contains(_batchedLayouts, layout))
        _batchedLayouts.emplace_back(layout);

    _rebuildRequired = true;
}

void ForceDirectedMetaLayout::removeFromBatch(GpuForceDirectedLayout* layout)
{
    std::erase(_batchedLayouts, layout);
    _rebuildRequired = true;
}

void ForceDirectedMetaLayout::buildBatch(ForceDirectedPrograms& programs)
{
    _batchNodeIds.clear();

    std::vector<const CSRAdjacency*> components;

    for(auto* layout : _batchedLayouts)
    {
        if(layout->finished())
            continue;

        components.emplace_back(&layout->_adjacency);
        _batchNodeIds.insert(_batchNodeIds.end(),
            layout->nodeIds().begin(), layout->nodeIds().end());
    }

    _batchSimulation.reset();
    _batchSimulation = std::make_unique<ForceDirectedSimulation>(programs, components,
        ForceDirectedSimulation::RepulsionMethod::AllPairs);
    _batchSimulation->setPositions(_batchNodeIds, _batchedLayouts.front()->positions());
    _batchPrograms = &programs;
}

void ForceDirectedMetaLayout::execute(Layout::Dimensionality dimensionality)
{
    SCOPE_TIMER_MULTISAMPLES(50)

    if(_context == nullptr)
        return;

    if(std::ranges::all_of(_batchedLayouts, [](const auto* layout) { return layout->finished(); }))
        return;

    auto& currentPrograms = programs(dimensionality);

    if(std::exchange(_rebuildRequired, false) || &currentPrograms != _batchPrograms)
        buildBatch(currentPrograms);

    const auto iterations = _batchSimulation->execute(*this, *_settings,
        _batchNodeIds, _batchedLayouts.front()->positions());

    if(iterations == 0)
        return;

    for(auto* layout : _batchedLayouts)
    {
        if(layout->finished())
            continue;

        layout->checkStability(iterations);

        if(layout->finished())
            _rebuildRequired = true;
    }
}
