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

#ifndef GRAPHMODEL_H
#define GRAPHMODEL_H

#include "shared/graph/elementid_containers.h"
#include "shared/graph/grapharray.h"
#include "shared/graph/igraphmodel.h"

#include "shared/loading/userelementdata.h"

#include "shared/utils/namedbool.h"

#include "app/attributes/attribute.h"

#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <map>
#include <vector>
#include <atomic>

class GraphModelImpl;
class Graph;
class MutableGraph;
class NodePositions;

class SelectionManager;
class SearchManager;

class Application;
class ICommand;
class IPlugin;
class Progressable;
class TransformCache;

struct ElementVisual;
struct TextVisual;
using TextVisuals = std::map<ComponentId, std::vector<TextVisual>>;

class TransformInfo;
class VisualisationInfo;

class GraphTransformFactory;

class AttributeChangesTracker;

class GraphModel : public QObject, public IGraphModel
{
    friend class AttributeChangesTracker;

    Q_OBJECT
public:
    GraphModel(Application* application, IPlugin* plugin);
    ~GraphModel() override;

private:
    std::unique_ptr<GraphModelImpl> _;

    // While loading there may be lots of initial changes, and
    // we don't want to do many visual updates, so disable them
    std::atomic_bool _visualUpdatesEnabled = false;

    std::atomic_bool _graphTransformsAreChanging;
    IPlugin* _plugin;

    void removeDynamicAttributes();
    QString normalisedAttributeName(QString attribute, const QString& clashHint = {}) const;

    IMutableGraph& mutableGraphImpl() override;
    const IMutableGraph& mutableGraphImpl() const override;
    const IGraph& graphImpl() const override;

    void scheduleVisualUpdate();
    void updateVisuals(bool force);

    bool nodeIsUnhighlighted(NodeId nodeId, bool nodeIsSelected) const;
    void updateSelectionVisuals(const NodeIdSet& previousSelectedNodeIds);

public:
    MutableGraph& mutableGraph(); // NOLINT(bugprone-derived-method-shadowing-base-method)
    const MutableGraph& mutableGraph() const; // NOLINT(bugprone-derived-method-shadowing-base-method)
    const Graph& graph() const; // NOLINT(bugprone-derived-method-shadowing-base-method)

    void setNodeSize(float nodeSize);
    void setEdgeSize(float edgeSize);
    void setTextSize(float textSize);

    float nodeSize() const;
    float edgeSize() const;
    float textSize() const;

    // Unguarded; the renderer reads these under the scene update lock, or within readVisuals
    // as it starts, both of which keep visual updates out, and plugins read them with
    // readNodeVisuals and readEdgeVisuals
    const ElementVisual& nodeVisual(NodeId nodeId) const;
    const ElementVisual& edgeVisual(EdgeId edgeId) const;

    void readVisuals(const std::function<void()>& fn) const;

    void readNodeVisuals(const std::vector<NodeId>& nodeIds,
        const std::function<void(NodeId, const IElementVisual&)>& fn) const override;
    void readEdgeVisuals(const std::vector<EdgeId>& edgeIds,
        const std::function<void(EdgeId, const IElementVisual&)>& fn) const override;
    std::vector<ElementVisual> nodeVisuals(const std::vector<NodeId>& nodeIds) const;
    std::vector<ElementVisual> edgeVisuals(const std::vector<EdgeId>& edgeIds) const;
    bool hasTextVisuals() const;
    void forEachTextVisual(const std::function<void(const TextVisual&)>& fn) const;
    void forEachTextVisual(ComponentId componentId,
        const std::function<void(const TextVisual&)>& fn) const;

    NodePositions& nodePositions();
    const NodePositions& nodePositions() const;

    const NodeArray<QString>& nodeNames() const;

    QString nodeName(NodeId nodeId) const override;
    void setNodeName(NodeId nodeId, const QString& name) override;

    bool editable() const;
    bool directed() const;
    QString pluginName() const;
    QString pluginDisplayName() const;
    int pluginDataVersion() const;
    QString pluginQmlModule() const;

    bool graphTransformIsValid(const QString& transform) const;
    QStringList transformsWithMissingParametersSetToDefault(const QStringList& transforms) const;
    void buildTransforms(const QStringList& transforms, Progressable* progressable);
    void cancelTransformBuild();

    const TransformCache& transformCache() const;
    void setTransformCache(TransformCache&& transformCache);

    QStringList availableTransformNames() const;
    const GraphTransformFactory* transformFactory(const QString& transformName) const;
    QStringList availableAttributeNames(ElementType elementTypes = ElementType::All,
        ValueType valueTypes = ValueType::All, AttributeFlag skipFlags = AttributeFlag::None,
        const QStringList& skipAttributeNames = {}) const;
    QStringList avaliableConditionFnOps(const QString& attributeName) const;
    bool hasTransformInfo() const;
    const TransformInfo& transformInfoAtIndex(int index) const;
    std::map<QString, QString> assignedAttributeNamesAtTransformIndex(int index) const;
    std::vector<QString> addedOrChangedAttributeNamesAtTransformIndex(int index) const;
    std::vector<QString> addedOrChangedAttributeNamesAtTransformIndexOrLater(int firstIndex) const;
    ValueType valueTypeOfTransformAttributeName(const QString& attributeName) const;

    static bool opIsUnary(const QString& op);

    bool visualisationIsValid(const QString& visualisation) const;
    void buildVisualisations(const QStringList& visualisations);
    bool hasValidEdgeTextVisualisation() const;

    // Whether changes to attribute values, or to the graph, have left the transforms or
    // the visualisations out of date; each is cleared by rebuilding what it refers to
    bool transformRebuildRequired() const;
    bool visualisationRebuildRequired() const;

    QStringList availableVisualisationChannelNames(ElementType elementType, ValueType valueType) const;
    bool visualisationChannelAllowsMapping(const QString& channelName) const;

    QStringList visualisationDescription(const QString& attributeName, const QStringList& channelNames) const;
    void clearVisualisationInfos();
    bool hasVisualisationInfo() const;
    const VisualisationInfo& visualisationInfoAtIndex(int index) const;
    QVariantMap visualisationDefaultParameters(ValueType valueType,
                                               const QString& channelName) const;

    std::vector<QString> attributeNames(ElementType elementType = ElementType::All) const override;

    Attribute& createAttribute(QString name, QString* assignedName = nullptr, QString clashHint = {}) override;
    Attribute& createAttribute(const AttributeDeclaration& declaration) override;

    static AttributeDeclarations attributeDeclarations();

    void addAttributes(const std::map<QString, Attribute>& attributes);
    void removeAttribute(const QString& name);

    const Attribute* attributeByName(const QString& name) const override;
    Attribute* attributeByName(const QString& name) override;
    bool attributeExists(const QString& name) const override;
    QString attributeDisplayName(const QString& name) const override;
    QString attributeDisplayValue(const QString& name, const QString& value) const override;
    QString attributeStoredValue(const QString& name, const QString& displayValue) const;
    const AttributeDeclaration* attributeDeclaration(const QString& name) const;
    bool attributeIsDeclared(const QString& name) const override;
    bool attributeIsValid(const QString& name) const;
    Attribute attributeValueByName(const QString& name) const;

    static bool attributeNameIsValid(const QString& attributeName);

    static void calculateAttributeRange(const IGraph* graph, Attribute& attribute);
    void calculateAttributeRange(Attribute& attribute);

    void initialiseAttributeRanges();
    void initialiseSharedAttributeValues();

    UserNodeData& userNodeData() override;
    UserEdgeData& userEdgeData() override;

    void clearHighlightedNodes();
    void highlightNodes(const NodeIdSet& nodeIds);

    void enableVisualUpdates();

    // Brings the visuals up to date with every change requested since this last ran;
    // the requests are announced by visualUpdateRequested, and this must never be
    // called concurrently with itself, nor while a command might be changing the graph
    void applyPendingVisualUpdates();

public slots:
    void onSelectionChanged(const SelectionManager* selectionManager);
    void onFoundNodeIdsChanged(const SearchManager* searchManager);
    void onPreferenceChanged(const QString&, const QVariant&);
    void onLayoutChanged();

private slots:
    void onMutableGraphChanged(const Graph* graph);
    void onTransformedGraphWillChange(const Graph* graph);
    void onTransformedGraphChanged(const Graph* graph, bool changeOccurred);

    void onAttributesChanged(const QStringList& addedNames, const QStringList& removedNames,
        const QStringList& changedValuesNames, bool graphChangeOccurred);

signals:
    void visualsWillChange();
    void visualsChanged(VisualChangeFlags nodeChange, VisualChangeFlags edgeChange, VisualChangeFlags textChange);
    void attributesChanged(const QStringList& addedNames, const QStringList& removedNames,
        const QStringList& changedValuesNames, bool graphChanged);

    void visualUpdateRequested();
};

class AttributeChangesTracker
{
    friend class GraphModel;

private:
    GraphModel* _graphModel;
    bool _emitOnDestruct = true;

    QSet<QString> _added;
    QSet<QString> _removed;
    QSet<QString> _changed;
    std::map<QString, QString> _assignedNames;

    // Called by GraphModel
    void assignName(const QString& requestedName, const QString& assignedName);
    void add(const QString& name);
    void remove(const QString& name);
    void change(const QString& name);

public:
    explicit AttributeChangesTracker(GraphModel* graphModel,
        NamedBool<"emitOnDestruct"> emitOnDestruct = "emitOnDestruct"_yes);
    ~AttributeChangesTracker();

    QStringList added() const { return {_added.begin(), _added.end()}; }
    QStringList removed() const { return {_removed.begin(), _removed.end()}; }
    QStringList changed() const { return {_changed.begin(), _changed.end()}; }
    QStringList addedOrChanged() const;

    // Requested attribute name vs the name it was actually assigned
    const std::map<QString, QString>& assignedNames() const { return _assignedNames; }

    void emitAttributesChanged();
};

#endif // GRAPHMODEL_H
