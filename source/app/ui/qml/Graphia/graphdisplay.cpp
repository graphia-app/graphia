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

#include "graphdisplay.h"

#include "app/graph/graph.h"
#include "shared/graph/igraphcomponent.h"
#include "app/graph/graphmodel.h"

#include "app/rendering/graphrenderer.h"

#include "app/commands/commandmanager.h"
#include <QFileInfo>
#include <QSaveFile>
#include <QtGlobal>
#include <algorithm>
#include <iterator>

GraphDisplay::GraphDisplay(QQuickItem* parent) :
    QQuickFramebufferObject(parent)
{
    // Prevent updates until we're properly initialised
    setFlag(Flag::ItemHasContents, false);

    setMirrorVertically(true);
    setAcceptedMouseButtons(Qt::AllButtons);
}

void GraphDisplay::initialise(GraphModel* graphModel, CommandManager* commandManager, SelectionManager* selectionManager)
{
    _graphModel = graphModel;
    _commandManager = commandManager;
    _selectionManager = selectionManager;

    setFlag(Flag::ItemHasContents, true);

    connect(this, &GraphDisplay::rendererCreated, this, &GraphDisplay::onRendererCreated);

    connect(&_graphModel->graph(), &Graph::graphChanged, this, &GraphDisplay::graphChanged);
    connect(&_graphModel->graph(), &Graph::graphChanged, [this] { updateMetrics(); });

    connect(&_graphModel->graph(), &Graph::graphChanged, this, &GraphDisplay::metricsChanged);
    connect(this, &GraphDisplay::focusedComponentIdChanged, this, &GraphDisplay::metricsChanged);

    updateMetrics();
    emit graphChanged();
    emit metricsChanged();

    // Force an initial update; this will usually occur anyway for other reasons,
    // but it can't hurt to do it unconditionally too
    update();
}

void GraphDisplay::resetView()
{
    _viewResetPending = true;
    updateRenderer();
}

bool GraphDisplay::viewResetPending()
{
    const bool b = _viewResetPending;
    _viewResetPending = false;
    return b;
}

bool GraphDisplay::updatePending()
{
    const bool b = _updatePending;
    _updatePending = false;
    return b;
}

Projection GraphDisplay::projection() const
{
    return _projection;
}

void GraphDisplay::setProjection(Projection projection)
{
    if(projection != _projection)
    {
        _projection = projection;
        updateRenderer();
    }
}

Shading GraphDisplay::shading2D() const
{
    return _shading2D;
}

void GraphDisplay::setShading2D(Shading shading2D)
{
    if(shading2D != _shading2D)
    {
        _shading2D = shading2D;
        update();
    }
}

Shading GraphDisplay::shading3D() const
{
    return _shading3D;
}

void GraphDisplay::setShading3D(Shading shading3D)
{
    if(shading3D != _shading3D)
    {
        _shading3D = shading3D;
        update();
    }
}

void GraphDisplay::setInteracting(bool interacting)
{
    if(_interacting != interacting)
    {
        _interacting = interacting;
        emit interactingChanged();
    }
}

void GraphDisplay::setTransitioning(bool transitioning)
{
    if(_transitioning != transitioning)
    {
        _transitioning = transitioning;
        emit transitioningChanged();
    }
}

bool GraphDisplay::viewIsReset() const
{
    return _viewIsReset;
}

bool GraphDisplay::inOverviewMode() const
{
    return _inOverviewMode;
}

void GraphDisplay::setViewIsReset(bool viewIsReset)
{
    if(_viewIsReset != viewIsReset)
    {
        _viewIsReset = viewIsReset;
        emit viewIsResetChanged();
    }
}

bool GraphDisplay::canEnterOverviewMode() const
{
    return _canEnterOverviewMode;
}

void GraphDisplay::setCanEnterOverviewMode(bool canEnterOverviewMode)
{
    if(_canEnterOverviewMode != canEnterOverviewMode)
    {
        _canEnterOverviewMode = canEnterOverviewMode;
        emit canEnterOverviewModeChanged();
    }
}

void GraphDisplay::setInOverviewMode(bool inOverviewMode)
{
    if(_inOverviewMode != inOverviewMode)
    {
        _inOverviewMode = inOverviewMode;
        emit inOverviewModeChanged();
    }
}

void GraphDisplay::setFocusedComponentId(ComponentId componentId)
{
    if(_focusedComponentId != componentId)
    {
        _focusedComponentId = componentId;
        updateMetrics();
        emit focusedComponentIdChanged();
    }
}

void GraphDisplay::captureScreenshot(int width, int height, const QString& path, int dpi,
    bool fillSize, bool transparentBackground)
{
    if(width <= 0 || height <= 0)
        return;

    emit screenshotRequested(width, height, path, dpi, fillSize, transparentBackground);
    update();
}

void GraphDisplay::requestPreview(int width, int height, bool fillSize)
{
    if(width <= 0 || height <= 0)
        return;

    emit previewRequested(width, height, fillSize);
    update();
}

void GraphDisplay::switchToOverviewMode()
{
    _overviewModeSwitchPending = true;
    updateRenderer();
}

bool GraphDisplay::overviewModeSwitchPending()
{
    const bool b = _overviewModeSwitchPending;
    _overviewModeSwitchPending = false;
    return b;
}

void GraphDisplay::moveFocusToNode(NodeId nodeId)
{
    _desiredFocusNodeIds = {nodeId};
    updateRenderer();
}

void GraphDisplay::moveFocusToNodes(const std::vector<NodeId>& nodeIds)
{
    _desiredFocusNodeIds = nodeIds;
    updateRenderer();
}

std::vector<NodeId> GraphDisplay::desiredFocusNodeIds()
{
    auto nodeIds = _desiredFocusNodeIds;
    _desiredFocusNodeIds.clear();
    return nodeIds;
}

void GraphDisplay::moveFocusToComponent(ComponentId componentId)
{
    _desiredFocusComponentId = componentId;
    updateRenderer();
}

ComponentId GraphDisplay::desiredFocusComponentId()
{
    ComponentId componentId = _desiredFocusComponentId;
    _desiredFocusComponentId.setToNull();
    return componentId;
}

ComponentId GraphDisplay::focusedComponentId() const
{
    return _focusedComponentId;
}

QQuickFramebufferObject::Renderer* GraphDisplay::createRenderer() const
{
    auto* graphRenderer = new GraphRenderer(_graphModel, _commandManager, _selectionManager);
    connect(this, &GraphDisplay::commandsStarted, graphRenderer, &GraphRenderer::onCommandsStarted, Qt::DirectConnection);
    connect(this, &GraphDisplay::commandsFinished, graphRenderer, &GraphRenderer::onCommandsFinished, Qt::DirectConnection);
    connect(this, &GraphDisplay::commandsFinished, this, &GraphDisplay::updateRenderer, Qt::DirectConnection);
    connect(this, &GraphDisplay::layoutInitialised, graphRenderer, &GraphRenderer::onLayoutInitialised, Qt::DirectConnection);
    connect(this, &GraphDisplay::layoutChanged, graphRenderer, &GraphRenderer::onLayoutChanged, Qt::DirectConnection);
    connect(this, &GraphDisplay::screenshotRequested, graphRenderer, &GraphRenderer::onScreenshotRequested);
    connect(this, &GraphDisplay::previewRequested, graphRenderer, &GraphRenderer::onPreviewRequested);

    connect(graphRenderer, &GraphRenderer::initialised, this, &GraphDisplay::onRendererInitialised);
    connect(graphRenderer, &GraphRenderer::previewComplete, this, &GraphDisplay::previewComplete);
    connect(graphRenderer, &GraphRenderer::screenshotComplete, this, &GraphDisplay::onScreenshotComplete);
    connect(graphRenderer, &GraphRenderer::modeChanged, this, &GraphDisplay::update);
    connect(graphRenderer, &GraphRenderer::userInteractionStarted, this, &GraphDisplay::onUserInteractionStarted);
    connect(graphRenderer, &GraphRenderer::userInteractionFinished, this, &GraphDisplay::onUserInteractionFinished);
    connect(graphRenderer, &GraphRenderer::transitionStarted, this, &GraphDisplay::onTransitionStarted);
    connect(graphRenderer, &GraphRenderer::transitionFinished, this, &GraphDisplay::onTransitionFinished);
    connect(graphRenderer, &GraphRenderer::taskAddedToExecutor, this, &GraphDisplay::update);

    connect(graphRenderer, &GraphRenderer::synchronizeComplete, this, &GraphDisplay::onSynchronizeComplete);

    connect(graphRenderer, &GraphRenderer::clicked, this, &GraphDisplay::clicked);

    connect(graphRenderer, &GraphRenderer::fpsChanged, this, &GraphDisplay::onFPSChanged);

    emit rendererCreated();
    return graphRenderer;
}

bool GraphDisplay::event(QEvent* e)
{
    if(e->type() == QEvent::Type::NativeGesture)
    {
        enqueueEvent(dynamic_cast<QNativeGestureEvent*>(e));
        return true;
    }

    return QQuickItem::event(e);
}

void GraphDisplay::onLayoutInitialised()
{
    if(_rendererCreated)
        emit layoutInitialised();

    _layoutInitialised = true;
}

void GraphDisplay::onLayoutChanged()
{
    emit layoutChanged();
    update();
}

void GraphDisplay::onRendererInitialised()
{
    _initialised = true;
    emit initialisedChanged();
}

void GraphDisplay::onSynchronizeComplete()
{
    // The renderer has yet to synchronise with the latest update
    if(_updatePending)
        return;

    const bool changed = _updating;

    _updating = false;

    if(changed)
        emit updatingChanged();
}

void GraphDisplay::onFPSChanged(float fps)
{
    _fps = fps;
    emit fpsChanged();
}

void GraphDisplay::onUserInteractionStarted()
{
    setInteracting(true);
}

void GraphDisplay::onUserInteractionFinished()
{
    setInteracting(false);

    // Force a call to GraphRenderer::synchronize so that any
    // pending renderer state gets reflected in the QuickItem
    update();
}

void GraphDisplay::onTransitionStarted()
{
    setTransitioning(true);
}

void GraphDisplay::onTransitionFinished()
{
    setTransitioning(false);

    // Force a call to GraphRenderer::synchronize so that any
    // pending renderer state gets reflected in the QuickItem
    update();
}

void GraphDisplay::onScreenshotComplete(const QImage& screenshot, const QString& path)
{
    _commandManager->executeOnce([this, screenshot, path](Command&)
    {
        const QUrl fileUrl(path);
        const auto localFile = fileUrl.toLocalFile();
        const auto format = QFileInfo(localFile).suffix().toLatin1();

        QSaveFile file(localFile);
        file.setDirectWriteFallback(true);

        if(!file.open(QIODevice::WriteOnly) || !screenshot.save(&file, format.constData()) || !file.commit())
        {
            emit screenshotFailed(fileUrl);
            return false;
        }
#ifndef Q_OS_WASM
        QDesktopServices::openUrl(fileUrl);
#endif
        return true;
    },{tr("Save Screenshot"), tr("Saving Screenshot"), tr("Screenshot Saved")});
}

void GraphDisplay::onRendererCreated()
{
    if(_layoutInitialised)
        emit layoutInitialised();

    _rendererCreated = true;
}

void GraphDisplay::mousePressEvent(QMouseEvent* e)
{
    // Any mouse press events cause us to get focus, not so much because we
    // need focus ourselves, but we want other controls to lose focus
    setFocus(true);

    enqueueEvent(e);
}

void GraphDisplay::mouseReleaseEvent(QMouseEvent* e)        { enqueueEvent(e); }
void GraphDisplay::mouseMoveEvent(QMouseEvent* e)           { enqueueEvent(e); }
void GraphDisplay::mouseDoubleClickEvent(QMouseEvent* e)    { enqueueEvent(e); }
void GraphDisplay::wheelEvent(QWheelEvent* e)               { enqueueEvent(e); }

const IGraphComponent* GraphDisplay::focusedComponent() const
{
    return !_focusedComponentId.isNull() && _graphModel->graph().containsComponentId(_focusedComponentId) ?
        _graphModel->graph().componentById(_focusedComponentId) : nullptr;
}

void GraphDisplay::updateMetrics()
{
    const auto& graph = _graphModel->graph();
    const auto& componentIds = graph.componentIds();
    _numComponents = static_cast<int>(componentIds.size());
    _visibleComponentIndex = static_cast<int>(std::distance(componentIds.begin(),
        std::ranges::find(componentIds, _focusedComponentId)) + 1);

    const auto* component = focusedComponent();
    const auto& nodeIds = component != nullptr ? component->nodeIds() : graph.nodeIds();
    const auto& edgeIds = component != nullptr ? component->edgeIds() : graph.edgeIds();

    _numNodes = static_cast<int>(nodeIds.size());
    _numVisibleNodes = static_cast<int>(std::ranges::count_if(nodeIds,
        [&graph](NodeId nodeId) { return graph.typeOf(nodeId) != MultiElementType::Tail; }));
    _numEdges = static_cast<int>(edgeIds.size());
    _numVisibleEdges = static_cast<int>(std::ranges::count_if(edgeIds,
        [&graph](EdgeId edgeId) { return graph.typeOf(edgeId) != MultiElementType::Tail; }));

    emit visibleComponentIndexChanged();
}

void GraphDisplay::updateRenderer()
{
    const bool changed = !_updating;
    _updating = true;
    _updatePending = true;

    if(changed)
        emit updatingChanged();

    update();
}
