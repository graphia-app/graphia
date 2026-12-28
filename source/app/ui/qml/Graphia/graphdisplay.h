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

#ifndef GRAPHDISPLAY_H
#define GRAPHDISPLAY_H

#include "app/graph/qmlelementid.h"
#include "app/rendering/graphrenderertypes.h"

#include <QQmlEngine>
#include <QQuickFramebufferObject>
#include <QString>
#include <QEvent>
#include <QImage>
#include <QDesktopServices>
#include <QUrl>

#include <vector>
#include <queue>
#include <memory>
#include <cstddef>

class GraphModel;
class ICommand;
class CommandManager;
class SelectionManager;
class IGraphComponent;

class GraphDisplay : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool initialised MEMBER _initialised NOTIFY initialisedChanged)

    Q_PROPERTY(bool interacting MEMBER _interacting NOTIFY interactingChanged)
    Q_PROPERTY(bool transitioning MEMBER _transitioning NOTIFY transitioningChanged)
    Q_PROPERTY(bool viewIsReset MEMBER _viewIsReset NOTIFY viewIsResetChanged)
    Q_PROPERTY(bool canEnterOverviewMode MEMBER _canEnterOverviewMode NOTIFY canEnterOverviewModeChanged)
    Q_PROPERTY(bool inOverviewMode MEMBER _inOverviewMode NOTIFY inOverviewModeChanged)

    Q_PROPERTY(int numNodes MEMBER _numNodes NOTIFY metricsChanged)
    Q_PROPERTY(int numVisibleNodes MEMBER _numVisibleNodes NOTIFY metricsChanged)
    Q_PROPERTY(int numEdges MEMBER _numEdges NOTIFY metricsChanged)
    Q_PROPERTY(int numVisibleEdges MEMBER _numVisibleEdges NOTIFY metricsChanged)
    Q_PROPERTY(int numComponents MEMBER _numComponents NOTIFY metricsChanged)

    Q_PROPERTY(int visibleComponentIndex MEMBER _visibleComponentIndex NOTIFY visibleComponentIndexChanged)

    Q_PROPERTY(float fps READ fps NOTIFY fpsChanged)

public:
    explicit GraphDisplay(QQuickItem* parent = nullptr);

    void initialise(GraphModel *graphModel, CommandManager* commandManager, SelectionManager *selectionManager);

    GraphModel* graphModel() { return _graphModel; }
    SelectionManager* selectionManager() { return _selectionManager; }

    void resetView();
    bool viewResetPending();

    Projection projection() const;
    void setProjection(Projection projection);

    Shading shading2D() const;
    void setShading2D(Shading shading2D);

    Shading shading3D() const;
    void setShading3D(Shading shading3D);

    bool updating() const { return _updating; }
    bool updatePending();
    bool initialised() const { return _initialised; }
    bool interacting() const { return _interacting; }
    void setInteracting(bool interacting);
    bool transitioning() const { return _transitioning; }
    void setTransitioning(bool transitioning);
    bool viewIsReset() const;
    bool inOverviewMode() const;
    bool canEnterOverviewMode() const;

    void switchToOverviewMode();
    bool overviewModeSwitchPending();

    void moveFocusToNode(NodeId nodeId);
    void moveFocusToNodes(const std::vector<NodeId>& nodeIds);
    std::vector<NodeId> desiredFocusNodeIds();

    void moveFocusToComponent(ComponentId componentId);
    ComponentId desiredFocusComponentId();
    ComponentId focusedComponentId() const;

    Renderer* createRenderer() const override;

    auto& events() { return _eventQueue; }

    float fps() const { return _fps; }

    // These are only called by GraphRenderer so that it can tell
    // interested parties what it's doing
    void setViewIsReset(bool viewIsReset);
    void setCanEnterOverviewMode(bool canEnterOverviewMode);
    void setInOverviewMode(bool inOverviewMode);
    void setFocusedComponentId(ComponentId componentId);

public:
    Q_INVOKABLE void captureScreenshot(int width, int height, const QString& path, int dpi,
        bool fillSize, bool transparentBackground);
    Q_INVOKABLE void requestPreview(int width, int height, bool fillSize);

private:
    bool event(QEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;

    GraphModel* _graphModel = nullptr;
    CommandManager* _commandManager = nullptr;
    SelectionManager* _selectionManager = nullptr;

    bool _viewResetPending = false;
    bool _overviewModeSwitchPending = false;
    std::vector<NodeId> _desiredFocusNodeIds;
    ComponentId _desiredFocusComponentId;

    bool _initialised = false;
    Projection _projection = Projection::Perspective;
    Shading _shading2D = Shading::Flat;
    Shading _shading3D = Shading::Smooth;
    bool _interacting = false;
    bool _transitioning = false;
    bool _viewIsReset = true;
    bool _canEnterOverviewMode = false;
    bool _inOverviewMode = true;
    ComponentId _focusedComponentId;
    int _visibleComponentIndex = -1;
    int _numNodes = 0;
    int _numVisibleNodes = 0;
    int _numEdges = 0;
    int _numVisibleEdges = 0;
    int _numComponents = 0;
    bool _updating = false;
    bool _updatePending = false;

    bool _rendererCreated = false;
    bool _layoutInitialised = false;

    std::queue<std::unique_ptr<QEvent>> _eventQueue;

    mutable float _fps = 0.0f;

    template<typename T> void enqueueEvent(const T* event)
    {
        if(!isEnabled())
            return;

        _eventQueue.emplace(std::unique_ptr<T>(event->clone()));
        update();
    }

    const IGraphComponent* focusedComponent() const;

    void updateMetrics();

public slots:
    void updateRenderer();
    void onLayoutInitialised();
    void onLayoutChanged();

private slots:
    void onRendererInitialised();
    void onSynchronizeComplete();
    void onFPSChanged(float fps);
    void onUserInteractionStarted();
    void onUserInteractionFinished();
    void onTransitionStarted();
    void onTransitionFinished();
    void onScreenshotComplete(const QImage& screenshot, const QString& path);
    void onRendererCreated();

signals:
    void initialisedChanged();

    void updatingChanged();
    void interactingChanged();
    void transitioningChanged();
    void viewIsResetChanged();
    void canEnterOverviewModeChanged();
    void inOverviewModeChanged();
    void focusedComponentIdChanged();
    void visibleComponentIndexChanged();

    void commandsStarted();
    void commandsFinished();

    void layoutInitialised();
    void layoutChanged();

    void screenshotRequested(int width, int height, QString path, int dpi, bool fillSize, bool transparentBackground);
    void previewRequested(int width, int height, bool fillSize);
    void screenshotFailed(const QUrl& fileUrl);
    void previewComplete(QString previewBase64);

    void graphChanged();
    void metricsChanged();

    void fpsChanged();

    void rendererCreated() const; // clazy:exclude=const-signal-or-slot

    void clicked(int button, int modifiers, QmlNodeId nodeId);
};

#endif // GRAPHDISPLAY_H
