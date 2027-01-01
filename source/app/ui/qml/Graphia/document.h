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

#ifndef DOCUMENT_H
#define DOCUMENT_H

#include "shared/ui/idocument.h"
#include "graphdisplay.h"

#include "app/attributes/enrichmenttablemodel.h"
#include "app/attributes/attributeedits.h"
#include "app/commands/commandmanager.h"
#include "app/graph/qmlelementid.h"
#include "app/layout/layoutthread.h"
#include "app/loading/parserthread.h"
#include "app/rendering/graphrenderertypes.h"
#include "app/preferences.h"
#include "app/ui/findtypes.h"

#include "shared/attributes/iattribute.h"
#include "shared/attributes/valuetype.h"
#include "shared/graph/elementtype.h"
#include "shared/plugins/iplugin.h"
#include "shared/utils/deferredexecutor.h"
#include "shared/utils/qmlenum.h"
#include "shared/utils/failurereason.h"

#include <QIODevice>
#include <QObject>
#include <QQmlEngine>
#include <QQuickItem>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <QByteArray>
#include <QColor>
#include <QList>
#include <QVariant>
#include <QVariantList>

#include <vector>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <atomic>

using namespace Qt::Literals::StringLiterals;

class Graph;
class Application;
class GraphModel;
class SearchManager;
class SelectionManager;
class TabularData;
class AvailableAttributesModel;
class AvailableTransformsModel;

Q_DECLARE_OPAQUE_POINTER(const Graph*)
Q_DECLARE_OPAQUE_POINTER(const SearchManager*)
Q_DECLARE_OPAQUE_POINTER(const SelectionManager*)

DEFINE_QML_ENUM(LayoutPauseState,
    Running, RunningFinished, Paused);

class Document : public QObject, public IDocument, public FailureReason
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Application* application MEMBER _application NOTIFY applicationChanged)
    Q_PROPERTY(GraphDisplay* graphDisplay MEMBER _graphDisplay NOTIFY graphDisplayChanged)
    Q_PROPERTY(QObject* plugin READ pluginInstance NOTIFY pluginInstanceChanged)
    Q_PROPERTY(QString pluginName MEMBER _pluginName NOTIFY pluginNameChanged)
    Q_PROPERTY(QString pluginDisplayName MEMBER _pluginDisplayName NOTIFY pluginNameChanged)
    Q_PROPERTY(QString pluginQmlModule READ pluginQmlModule NOTIFY pluginQmlModuleChanged)

    Q_PROPERTY(QColor contrastingColor READ contrastingColorForBackground NOTIFY contrastingColorChanged)

    Q_PROPERTY(QString title MEMBER _title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QString status MEMBER _status WRITE setStatus NOTIFY statusChanged)
    Q_PROPERTY(QString log MEMBER _log WRITE setLog NOTIFY logChanged)
    Q_PROPERTY(bool loadComplete READ isLoadComplete NOTIFY loadComplete)
    Q_PROPERTY(QString failureReason READ failureReason WRITE setFailureReason NOTIFY failureReasonChanged)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool editable READ editable NOTIFY editableChanged)
    Q_PROPERTY(bool directed READ directed NOTIFY directedChanged)

    Q_PROPERTY(bool graphChanging READ graphChanging NOTIFY graphChangingChanged)

    Q_PROPERTY(QVariantList enrichmentTableModels READ enrichmentTableModels NOTIFY enrichmentTableModelsChanged)

    Q_PROPERTY(bool commandInProgress READ commandInProgress NOTIFY commandInProgressChanged)
    Q_PROPERTY(int commandProgress READ commandProgress NOTIFY commandProgressChanged)
    Q_PROPERTY(QString commandVerb READ commandVerb NOTIFY commandVerbChanged)
    Q_PROPERTY(bool commandIsCancellable READ commandIsCancellable NOTIFY commandIsCancellableChanged)
    Q_PROPERTY(bool commandIsCancelling READ commandIsCancelling NOTIFY commandIsCancellingChanged)

    Q_PROPERTY(QML_ENUM_PROPERTY(LayoutPauseState) layoutPauseState READ layoutPauseState NOTIFY layoutPauseStateChanged)
    Q_PROPERTY(QString layoutName READ layoutName NOTIFY layoutNameChanged)
    Q_PROPERTY(QString layoutDisplayName READ layoutDisplayName NOTIFY layoutDisplayNameChanged)

    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)
    Q_PROPERTY(QString nextUndoAction READ nextUndoAction NOTIFY nextUndoActionChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY canRedoChanged)
    Q_PROPERTY(QString nextRedoAction READ nextRedoAction NOTIFY nextRedoActionChanged)

    Q_PROPERTY(bool canResetView READ canResetView NOTIFY canResetViewChanged)
    Q_PROPERTY(bool canEnterOverviewMode READ canEnterOverviewMode NOTIFY canEnterOverviewModeChanged)

    Q_PROPERTY(QStringList transforms MEMBER _graphTransformsFromUI NOTIFY transformsChanged)
    Q_PROPERTY(QStringList visualisations MEMBER _visualisationsFromUI NOTIFY visualisationsChanged)
    Q_PROPERTY(QStringList layoutSettingNames MEMBER _layoutSettingNames NOTIFY layoutSettingNamesChanged)

    Q_PROPERTY(float fps READ fps NOTIFY fpsChanged)

    Q_PROPERTY(bool saveRequired MEMBER _saveRequired NOTIFY saveRequiredChanged)

    Q_PROPERTY(int foundIndex READ foundIndex NOTIFY foundIndexChanged)
    Q_PROPERTY(int numNodesFound READ numNodesFound NOTIFY numNodesFoundChanged)

    Q_PROPERTY(int numNodesSelected READ numNodesSelected NOTIFY numNodesSelectedChanged)
    Q_PROPERTY(int numHeadNodesSelected READ numHeadNodesSelected NOTIFY numHeadNodesSelectedChanged)
    Q_PROPERTY(int numInvisibleNodesSelected READ numInvisibleNodesSelected NOTIFY numInvisibleNodesSelectedChanged)
    Q_PROPERTY(bool nodesMaskActive READ nodesMaskActive NOTIFY nodesMaskActiveChanged)

    Q_PROPERTY(QVariantList selectedNodeIds READ selectedNodeIds NOTIFY selectedNodeIdsChanged)
    Q_PROPERTY(QVariantList selectedHeadNodeIds READ selectedHeadNodeIds NOTIFY selectedHeadNodeIdsChanged)

    Q_PROPERTY(QStringList bookmarks READ bookmarks NOTIFY bookmarksChanged)

    Q_PROPERTY(bool hasValidEdgeTextVisualisation READ hasValidEdgeTextVisualisation
        NOTIFY hasValidEdgeTextVisualisationChanged)

    Q_PROPERTY(float nodeSize READ nodeSize WRITE setNodeSize NOTIFY nodeSizeChanged)
    Q_PROPERTY(float edgeSize READ edgeSize WRITE setEdgeSize NOTIFY edgeSizeChanged)
    Q_PROPERTY(float textSize READ textSize WRITE setTextSize NOTIFY textSizeChanged)

public:
    explicit Document(QObject* parent = nullptr);
    ~Document() override;

public: // IDocument
    const IGraphModel* graphModel() const override;
    IGraphModel* graphModel() override;

    const ISelectionManager* selectionManager() const override;
    ISelectionManager* selectionManager() override;

    const ICommandManager* commandManager() const override { return &_commandManager; }
    ICommandManager* commandManager() override { return &_commandManager; }

    MessageBoxButton messageBox(MessageBoxIcon icon, const QString& title, const QString& text,
        Flags<MessageBoxButton> buttons = MessageBoxButton::Ok) override;

    void moveFocusToNode(NodeId nodeId) override;
    void moveFocusToNodes(const std::vector<NodeId>& nodeIds) override;

    void clearSelectedNodes() override;
    void selectNodes(const NodeIdSet& nodeIds) override;

    void clearHighlightedNodes() override;
    void highlightNodes(const NodeIdSet& nodeIds) override;

    void reportProblem(const QString& description) const override;

    const QString& log() const override;
    void setLog(const QString& log) override;

public:
    static QColor contrastingColorForBackground();

    bool isLoadComplete() const { return _loadComplete; }

    bool commandInProgress() const;
    bool busy() const;
    bool editable() const;
    bool directed() const;
    bool graphChanging() const;

    int commandProgress() const;
    QString commandVerb() const;
    bool commandIsCancellable() const;
    bool commandIsCancelling() const;

    QString layoutName() const;
    QString layoutDisplayName() const;
    std::vector<LayoutSetting> layoutSettings() const;
    void updateLayoutDimensionality();
    void updateLayoutState();
    LayoutPauseState layoutPauseState(); // clazy:exclude=qproperty-type-mismatch

    bool canUndo() const;
    QString nextUndoAction() const;
    bool canRedo() const;
    QString nextRedoAction() const;

    bool canResetView() const;
    bool canEnterOverviewMode() const;

    void setTitle(const QString& title);
    void setStatus(const QString& status);

    // cppcheck-suppress returnByReference
    QStringList transforms() const { return _graphTransforms; }
    QStringList graphTransformConfigurationsFromUI() const;
    void setTransforms(const QStringList& transforms);

    // cppcheck-suppress returnByReference
    QStringList visualisations() const { return _visualisations; }
    void setVisualisations(const QStringList& visualisations);
    void refreshVisualisations();

    const QVariantList& enrichmentTableModels() { return _enrichmentTableModels; }

    float fps() const;

    QObject* pluginInstance();
    QString pluginQmlModule() const;

    QStringList bookmarks() const;
    NodeIdSet nodeIdsForBookmark(const QString& name) const;

    size_t executeOnMainThread(DeferredExecutor::TaskFn task,
        const QString& description = u"GenericTask"_s);

    void executeOnMainThreadAndWait(DeferredExecutor::TaskFn task,
        const QString& description = u"GenericTask"_s);

    float nodeSize() const;
    void setNodeSize(float nodeSize);

    float edgeSize() const;
    void setEdgeSize(float edgeSize);

    float textSize() const;
    void setTextSize(float textSize);

private:
    Application* _application = nullptr;
    GraphDisplay* _graphDisplay = nullptr;

    PreferencesWatcher _preferencesWatcher;

    QString _title;
    QString _status;
    QString _log;

    int _loadProgress = 0;
    QString _loadPhase;
    bool _loadComplete = false;

    std::atomic_bool _graphChanging;
    std::atomic_bool _layoutRequired;

    std::unique_ptr<GraphModel> _graphModel;

    std::unique_ptr<IPluginInstance> _pluginInstance;
    QString _pluginName;
    QString _pluginDisplayName;

    std::unique_ptr<SelectionManager> _selectionManager;
    std::unique_ptr<SearchManager> _searchManager;
    CommandManager _commandManager;
    std::unique_ptr<ParserThread> _graphFileParserThread;

    std::unique_ptr<LayoutThread> _layoutThread;
    QStringList _layoutSettingNames;

    DeferredExecutor _deferredExecutor;

    std::vector<NodeId> _foundNodeIds;
    bool _foundItValid = false;
    std::vector<NodeId>::const_iterator _foundIt = _foundNodeIds.begin();

    // This is a mildly awkward hack to ensure than the numNodesFoundChanged signal
    // gets emitted /after/ the foundIndexChanged signal so that the number of
    // found nodes text in the UI gets updated minimally
    bool _numNodesFoundChanged = false;

    QStringList _graphTransformsFromUI;
    QStringList _graphTransforms;

    QStringList _visualisationsFromUI;
    QStringList _visualisations;

    QVariantList _enrichmentTableModels;

    std::atomic_bool _saveRequired = false;

    QByteArray _uiData;

    QByteArray _pluginUiData;
    int _pluginUiDataVersion = -1;

    std::vector<LayoutSettingKeyValue> _loadedLayoutSettings;
    std::unique_ptr<ExactNodePositions> _startingNodePositions;
    bool _userLayoutPaused = false; // true if the user wants the layout to pause

    bool _previousBusy = true;

    std::map<QString, NodeIdSet> _bookmarks;

    bool hasValidEdgeTextVisualisation() const;

    void exportToFile(const QUrl& fileUrl, std::function<bool(QIODevice&, Command&)> writeFn,
        const Command::CommandDescription& commandDescription);

    void maybeEmitBusyChanged();

    int foundIndex() const;
    int numNodesFound() const;
    bool nodesMaskActive() const;
    void setFoundIt(std::vector<NodeId>::const_iterator foundIt);
    NodeId incrementFoundIt();
    NodeId decrementFoundIt();
    void selectAndFocusNode(NodeId nodeId);
    void selectAndFocusNodes(const std::vector<NodeId>& nodeIds);
    void selectAndFocusNodes(const NodeIdSet& nodeIds);
    void selectFoundNode(NodeId newFound);

    void setSaveRequired();

    int numNodesSelected() const;
    int numHeadNodesSelected() const;
    int numInvisibleNodesSelected() const;

    QVariantList selectedNodeIds() const;
    QVariantList selectedHeadNodeIds() const;

    void initialiseLayoutSettingsModel();

    QVariantMap transformAttributeParameter(const QString& transformName, const QString& parameterName) const;

signals:
    void applicationChanged();
    void graphDisplayChanged();

    void uiDataChanged(const QByteArray& uiData);

    void pluginInstanceChanged();
    void pluginNameChanged();
    void pluginQmlModuleChanged(const QByteArray& pluginUiData, int pluginUiDataVersion); // clazy:exclude=qproperty-type-mismatch

    void loadComplete(const QUrl& url, bool success); // clazy:exclude=qproperty-type-mismatch
    void failureReasonChanged();

    void titleChanged();
    void contrastingColorChanged();
    void statusChanged();
    void logChanged();

    void busyChanged();
    void editableChanged();
    void directedChanged();

    void graphWillChange(const Graph* graph);
    void graphChanged(const Graph* graph, bool changeOccurred);
    void graphChangingChanged();

    void commandInProgressChanged();
    void commandProgressChanged();
    void commandVerbChanged();
    void commandIsCancellableChanged();
    void commandIsCancellingChanged();

    void layoutPauseStateChanged();
    void layoutNameChanged();
    void layoutDisplayNameChanged();

    void commandsFinished();
    void canUndoChanged();
    void nextUndoActionChanged();
    void canRedoChanged();
    void nextRedoActionChanged();

    void canResetViewChanged();
    void canEnterOverviewModeChanged();

    void fpsChanged();

    void saveRequiredChanged();

    void foundIndexChanged();
    void numNodesFoundChanged();
    void nodesMaskActiveChanged();

    void numNodesSelectedChanged();
    void numHeadNodesSelectedChanged();
    void numInvisibleNodesSelectedChanged();

    void selectedNodeIdsChanged();
    void selectedHeadNodeIdsChanged();

    void bookmarksChanged();

    void taskAddedToExecutor();

    void enrichmentTableModelsChanged();
    void enrichmentAnalysisComplete();

    void saveComplete(bool success, QUrl fileUrl, const QString& saverName);
    void exportFailed(const QUrl& fileUrl);

    void attributesChanged(const QStringList& addedNames, const QStringList& removedNames,
        const QStringList& changedValuesNames, bool graphChanged);

    void hasValidEdgeTextVisualisationChanged();

    void transformsChanged();
    void visualisationsChanged();
    void layoutSettingNamesChanged();

    void layoutSettingChanged(const QString& name, float value);
    void nodeSizeChanged();
    void edgeSizeChanged();
    void textSizeChanged();

public:
    // Main QML interface
    Q_INVOKABLE bool openUrl(const QUrl& url, const QString& type,
        QString pluginName, const QVariantMap& parameters);

    Q_INVOKABLE void saveFile(const QUrl& fileUrl, const QString& saverName,
        const QByteArray& uiData, const QByteArray& pluginUiData);

    Q_INVOKABLE void onPreferenceChanged(const QString& key, const QVariant& value);

    Q_INVOKABLE void setUserLayoutPaused(bool userLayoutPaused);
    Q_INVOKABLE void resumeLayout();
    Q_INVOKABLE void toggleLayout();

    Q_INVOKABLE bool nodeIsSelected(QmlNodeId nodeId) const;

    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectAllFound();
    Q_INVOKABLE void selectAllVisible();
    Q_INVOKABLE void selectNone();
    Q_INVOKABLE void selectSources(QmlNodeId qmlNodeId = {}, bool add = true);
    Q_INVOKABLE void selectTargets(QmlNodeId qmlNodeId = {}, bool add = true);
    Q_INVOKABLE void selectNeighbours(QmlNodeId qmlNodeId = {}, bool add = true);
    Q_INVOKABLE void selectBySharedAttributeValue(const QString& attributeName,
        QmlNodeId qmlNodeId = {}, bool add = true);
    Q_INVOKABLE void invertSelection();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void rollback();

    Q_INVOKABLE void deleteNode(QmlNodeId nodeId);
    Q_INVOKABLE void deleteSelectedNodes();

    Q_INVOKABLE void resetView();

    Q_INVOKABLE void switchToOverviewMode();

    Q_INVOKABLE int projection() const;
    Q_INVOKABLE void setProjection(int projection);

    Q_INVOKABLE int shading2D() const;
    Q_INVOKABLE void setShading2D(int _shading2D);

    Q_INVOKABLE int shading3D() const;
    Q_INVOKABLE void setShading3D(int _shading3D);

    Q_INVOKABLE void gotoPrevComponent();
    Q_INVOKABLE void gotoNextComponent();

    Q_INVOKABLE void find(const QString& term, int options,
        const QStringList& attributeNames, int findSelectStyle);
    Q_INVOKABLE void resetFind();
    Q_INVOKABLE void selectFirstFound();
    Q_INVOKABLE void selectNextFound();
    Q_INVOKABLE void selectPrevFound();
    Q_INVOKABLE void updateFoundIndex(bool reselectIfInvalidated);

    Q_INVOKABLE void selectByAttributeValue(const QString& attributeName, const QString& term);

    Q_INVOKABLE QString nodeName(QmlNodeId nodeId) const;

    Q_INVOKABLE AvailableTransformsModel* availableTransforms() const;
    Q_INVOKABLE QVariantMap transform(const QString& transformName) const;
    Q_INVOKABLE QVariantMap transformParameter(const QString& transformName, const QString& parameterName) const;
    Q_INVOKABLE bool hasTransformInfo() const;
    Q_INVOKABLE QVariantMap transformInfoAtIndex(int index) const;

    Q_INVOKABLE bool opIsUnary(const QString& op) const;

    // The phrases transforms are shown with; see TransformDisplayText
    Q_INVOKABLE QVariantMap transformDisplayText() const;
    Q_INVOKABLE QVariantMap opDisplayText(const QString& op) const;

    Q_INVOKABLE QStringList availableAttributeNames(int _elementTypes = static_cast<int>(ElementType::All),
        int _valueTypes = static_cast<int>(ValueType::All), int _skipFlags = static_cast<int>(AttributeFlag::None),
        const QStringList& skipAttributeNames = {}) const;
    Q_INVOKABLE AvailableAttributesModel* availableAttributesModel(int elementTypes = static_cast<int>(ElementType::All),
        int valueTypes = static_cast<int>(ValueType::All), int skipFlags = static_cast<int>(AttributeFlag::None),
        const QStringList& skipAttributeNames = {}) const;
    Q_INVOKABLE bool attributeExists(const QString& attributeName) const;
    Q_INVOKABLE QVariantMap attribute(const QString& attributeName) const;
    Q_INVOKABLE QString attributeDisplayName(const QString& attributeName) const;
    Q_INVOKABLE QString attributeDisplayValue(const QString& attributeName, const QString& value) const;
    Q_INVOKABLE QString attributeStoredValue(const QString& attributeName, const QString& displayValue) const;
    Q_INVOKABLE AvailableAttributesModel* attributesSimilarTo(const QString& attributeName,
        int skipFlags = static_cast<int>(AttributeFlag::None)) const;
    Q_INVOKABLE QStringList allAttributeValues(const QString& attributeName) const;

    Q_INVOKABLE QStringList addedOrChangedAttributeNamesAtTransformIndexOrLater(int firstIndex) const;

    Q_INVOKABLE QVariantMap parseGraphTransform(const QString& transform) const;
    Q_INVOKABLE QString stringForExpression(const QString& string) const;
    Q_INVOKABLE QString attributeNameForExpression(const QString& attributeName) const;
    Q_INVOKABLE bool graphTransformIsValid(const QString& transform) const;
    Q_INVOKABLE QStringList attributeNamesReferencedBy(const QString& transform) const;
    Q_INVOKABLE bool graphTransformsAreValid(const QStringList& transforms) const;
    Q_INVOKABLE QString displayTextForGraphTransform(const QString& transform) const;
    Q_INVOKABLE void setGraphTransform(int index, const QString& transform);
    Q_INVOKABLE void removeGraphTransform(int index);
    Q_INVOKABLE void moveGraphTransform(int from, int to);

    Q_INVOKABLE QStringList availableVisualisationChannelNames(int elementType, int valueType) const;
    Q_INVOKABLE bool visualisationChannelAllowsMapping(const QString& channelName) const;
    Q_INVOKABLE QString visualisationChannelDisplayName(const QString& channelName) const;

    Q_INVOKABLE QStringList visualisationDescription(const QString& attributeName, const QStringList& channelNames) const;
    Q_INVOKABLE bool hasVisualisationInfo() const;
    Q_INVOKABLE QVariantMap visualisationInfoAtIndex(int index) const;
    Q_INVOKABLE QList<double> visualisationNumericValuesAtIndex(int index) const;
    Q_INVOKABLE QStringList visualisationStringValuesAtIndex(int index) const;

    Q_INVOKABLE QVariantMap parseVisualisation(const QString& visualisation) const;
    Q_INVOKABLE QVariantMap visualisationDefaultParameters(int valueType, const QString& channelName) const;
    Q_INVOKABLE bool visualisationIsValid(const QString& visualisation) const;
    Q_INVOKABLE bool visualisationsAreValid(const QStringList& visualisations) const;
    Q_INVOKABLE QString displayTextForVisualisation(const QString& visualisation) const;
    Q_INVOKABLE void setVisualisation(int index, const QString& visualisation);
    Q_INVOKABLE void removeVisualisation(int index);
    Q_INVOKABLE void moveVisualisation(int from, int to);

    // Execute commands to apply transform and/or visualisation changes; returns true if any were
    Q_INVOKABLE bool apply(const QStringList& transforms = {},
        const QStringList& visualisations = {},
        bool replaceLatestCommand = false,
        int newGraphTransformIndex = -1);

    Q_INVOKABLE bool update(const QStringList& newGraphTransforms = {},
        const QStringList& newVisualisations = {},
        bool replaceLatestCommand = false);

    Q_INVOKABLE QVariantMap layoutSetting(const QString& name) const;
    Q_INVOKABLE void setLayoutSettingValue(const QString& name, float value);
    Q_INVOKABLE void setLayoutSettingNormalisedValue(const QString& name, float normalisedValue);
    Q_INVOKABLE void resetLayoutSettingValue(const QString& name);

    Q_INVOKABLE void resetNodeSize();
    Q_INVOKABLE void resetEdgeSize();
    Q_INVOKABLE void resetTextSize();

    Q_INVOKABLE void cancelCommand();

    Q_INVOKABLE void writeTableModelToFile(QAbstractItemModel* model, const QUrl& fileUrl,
        const QString& extension = u"csv"_s, const QStringList& columnHeaders = {});

    Q_INVOKABLE void copyTableModelColumnToClipboard(QAbstractItemModel* model,
        int column, const QList<int>& rows) const;

    Q_INVOKABLE void addBookmark(const QString& name);
    Q_INVOKABLE void removeBookmarks(const QStringList& names);
    Q_INVOKABLE void renameBookmark(const QString& from, const QString& to);
    Q_INVOKABLE void gotoBookmark(const QString& name);
    Q_INVOKABLE void gotoAllBookmarks();

    Q_INVOKABLE void dumpGraph();

    Q_INVOKABLE void performEnrichment(const QString& selectedAttributeA, const QString& selectedAttributeB);
    Q_INVOKABLE void removeEnrichmentResults(int index);

    Q_INVOKABLE void saveNodePositionsToFile(const QUrl& fileUrl);
    Q_INVOKABLE void loadNodePositionsFromFile(const QUrl& fileUrl);

    Q_INVOKABLE void cloneAttribute(const QString& sourceAttributeName, const QString& newAttributeName);
    Q_INVOKABLE void editAttribute(const QString& attributeName, const AttributeEdits& edits,
        ValueType newType, const QString& newDescription); // clazy:exclude=fully-qualified-moc-types
    Q_INVOKABLE void removeAttributes(const QStringList& attributeNames);

    Q_INVOKABLE void importAttributesFromTable(const QString& keyAttributeName,
        std::shared_ptr<TabularData> data, int keyColumnIndex,
        const std::vector<int>& importColumnIndices, bool replace);

    Q_INVOKABLE QString graphSizeSummary() const;
    Q_INVOKABLE QString commandStackSummary() const;

    Q_INVOKABLE void startTestCommand();

private slots:
    void onLoadProgressChanged(int percentage);
    void onLoadPhaseChanged(const QString& phase);
    void onLoadComplete(const QUrl& url, bool success);

    void onBusyChanged() const;

    void onSelectionChanged(const SelectionManager* selectionManager);
    void onFoundNodeIdsChanged(const SearchManager* searchManager);

    void onPluginSaveRequired();

    void executeDeferred();
};

#endif // DOCUMENT_H
