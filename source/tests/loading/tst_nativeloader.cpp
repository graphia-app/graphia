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

#include "tests/common/testenvironment.h"
#include "tests/common/testgraphmodel.h"
#include "tests/common/testplugin.h"

#include "app/attributes/attributeedits.h"
#include "app/attributes/enrichmenttablemodel.h"
#include "app/commands/editattributecommand.h"
#include "app/layout/nodepositions.h"
#include "app/loading/nativeloader.h"
#include "app/loading/nativesaver.h"
#include "app/transform/transformcache.h"

#include "shared/utils/json.h"

#include <QTest>
#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>
#include <QVector3D>

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

using namespace Qt::Literals::StringLiterals;

namespace
{
class NotifyingLoader : public Loader
{
private:
    std::function<void()> _onDestroyed;

public:
    explicit NotifyingLoader(std::function<void()> onDestroyed) :
        _onDestroyed(std::move(onDestroyed))
    {}

    ~NotifyingLoader() override { _onDestroyed(); }
};

// Loads content in the native format, in the same way as Document
std::unique_ptr<TestGraphModel> load(const QByteArray& content, TestPluginInstance& pluginInstance,
    QString* failureReason = nullptr)
{
    return TestGraphModel::parse(content, [&pluginInstance](auto*, auto*)
    {
        auto loader = std::make_unique<Loader>();
        loader->setPluginInstance(&pluginInstance);
        return loader;
    }, failureReason);
}

QByteArray nativeFile(const json& header, const json& body)
{
    return QByteArray::fromStdString(json::array({header, body}).dump());
}

json header(int version, int pluginDataVersion = 1)
{
    return {{"version", version}, {"pluginName", "Test"}, {"pluginDataVersion", pluginDataVersion}};
}

// The graph a -> b -> c, with ids 0, 1 and 2
json graph()
{
    json nodes = json::array();
    for(const auto* id : {"0", "1", "2"})
        nodes.push_back({{"id", id}});

    json edges = json::array();
    edges.push_back({{"id", "0"}, {"source", "0"}, {"target", "1"}});
    edges.push_back({{"id", "1"}, {"source", "1"}, {"target", "2"}});

    return {{"directed", true}, {"nodes", nodes}, {"edges", edges}};
}

const QVector3D PositionOfB(1.5F, -2.25F, 3.0F);

// An id far beyond those of the graph's nodes
const int MissingNodeId = 100000000;

// The body of a file of the given version, as the version of NativeSaver at the time would have
// written it; the differences between versions are those that NativeLoader accounts for
json body(int version)
{
    json body;

    body["graph"] = graph();

    const std::vector<std::string> names{"a", "b", "c"};
    const std::vector<json> positions{{0.0, 0.0, 0.0},
        {PositionOfB.x(), PositionOfB.y(), PositionOfB.z()}, {1.0, 1.0, 1.0}};

    json jsonNames = json::array();
    json jsonPositions = json::array();

    for(size_t i = 0; i < names.size(); i++)
    {
        if(version >= 4)
        {
            // Values are paired with the ids of their nodes
            jsonNames.push_back({{"id", i}, {"value", names.at(i)}});
            jsonPositions.push_back({{"id", i}, {"value", positions.at(i)}});
        }
        else
        {
            // Values are in the order of the ids of their nodes
            jsonNames.push_back(names.at(i));
            jsonPositions.push_back(positions.at(i));
        }
    }

    body["nodeNames"] = jsonNames;

    json userNodeData;
    userNodeData["vectors"] = json::array({{{"Type", {{"values", {"x", "y", "z"}}}}}});
    userNodeData[version <= 3 ? "indexes" : "ids"] = {0, 1, 2};

    json userEdgeData;
    userEdgeData["vectors"] = json::array({{{"Weight", {{"values", {"0.5", "2"}}}}}});
    userEdgeData[version <= 3 ? "indexes" : "ids"] = {0, 1};

    json pluginData = {{"pluginKey", "pluginValue"}};

    if(version >= 6)
    {
        body["userNodeData"] = userNodeData;
        body["userEdgeData"] = userEdgeData;
    }
    else
    {
        // Older versions store the user data in the plugin data
        pluginData["userNodeData"] = userNodeData;
        pluginData["userEdgeData"] = userEdgeData;
    }

    body["pluginData"] = pluginData;

    if(version >= 2)
    {
        body["ui"] = {{"uiKey", "uiValue"}};
        body["pluginUiData"] = {{"pluginUiKey", "pluginUiValue"}};
    }
    else
    {
        // Version 1 only has plugin UI data, which is called "ui"
        body["ui"] = {{"pluginUiKey", "pluginUiValue"}};
    }

    body["layout"] =
    {
        {"algorithm", "ForceDirected"},
        {"settings", {{"ShortRangeRepulseTerm", 2.5}}},
        {"positions", jsonPositions},
        {"paused", true}
    };

    if(version >= 9)
    {
        body["transforms"] = {"RemoveLeaves where $NodeDegree < 1"};
        body["visualisations"] = {"NodeDegree Size"};
    }
    else
    {
        // Older versions name transforms and attributes as they were displayed
        body["transforms"] = {R"("Remove Leaves" where $"Node Degree" < 1)"};
        body["visualisations"] = {R"("Node Degree" "Size")"};
    }
    body["bookmarks"] = {{"Ends", {0, 2}}};
    body["log"] = "Log text";
    json enrichmentTable;
    // Selections A and B, observed, expected, over-representation, Fisher's and Bonferroni adjusted
    enrichmentTable["data"] = json::array({json::array({"x", "y", 3.0, 1.5, 2.0, 0.01, 0.02}),
        json::array({"x", "z", 1.0, 2.0, 0.5, 0.9, 1.0})});
    enrichmentTable["selectionA"] = "A";
    enrichmentTable["selectionB"] = "B";
    body["enrichmentTables"] = json::array({enrichmentTable});

    if(version >= 5)
    {
        body["projection"] = static_cast<int>(Projection::TwoDee);
        body["2dshading"] = static_cast<int>(Shading::Smooth);
        body["3dshading"] = static_cast<int>(Shading::Flat);
    }

    body["nodeSize"] = 0.5;
    body["edgeSize"] = 0.25;
    body["textSize"] = 0.75;

    return body;
}

// A file with a saved result for the second of its transforms, which puts every node in Cluster 7
json bodyWithTransformResults()
{
    const auto attribute = [](int valueType, int flags, const json& values)
    {
        return json
        {
            {"elementType", 2}, {"valueType", valueType}, {"flags", flags}, {"values", values},
            {"intMin", 0}, {"intMax", 0}, {"floatMin", 0.0}, {"floatMax", 0.0},
            {"userDefined", false}, {"displayName", ""}, {"description", ""}
        };
    };

    const json result =
    {
        {"index", 1},
        {"config", "WeightedLouvainCluster using $Weight with Granularity = 0.5"},
        {"precursorHash", "d1bf5ac77d6640e89033a089e932e5e90f98f374"},
        {"attributes",
        {
            {"WeightedLouvainCluster", attribute(8, 44, {"Cluster 7", "Cluster 7", "Cluster 7"})},
            {"WeightedLouvainClusterSize", attribute(2, 5, {nullptr, 2, 2})}
        }},
        {"assignedAttributeNames",
        {
            {"WeightedLouvainCluster", "WeightedLouvainCluster"},
            {"WeightedLouvainClusterSize", "WeightedLouvainClusterSize"}
        }}
    };

    auto content = body(NativeSaver::Version);
    content["transforms"] = {R"(RemoveNodes where $Type == "x")", "WeightedLouvainCluster using $Weight"};
    content["transformResults"] = json::array({result});

    return content;
}

QByteArray readFile(const QString& fileName)
{
    QFile file(fileName);
    if(!file.open(QIODevice::ReadOnly))
        return {};

    return file.readAll();
}

// QCOMPARE can't compare json values on every platform, so they're compared as strings
QString jsonString(const json& value)
{
    return QString::fromStdString(value.dump());
}
} // namespace

namespace
{
class TestNativeLoader : public QObject
{
    Q_OBJECT

private:
    TestPlugin _plugin;

    // Checks that the content of body(version) was loaded
    static void verify(TestGraphModel& model, const TestPluginInstance& pluginInstance, int version)
    {
        const auto* loader = model.parser<Loader>();
        QVERIFY(loader != nullptr);

        QCOMPARE(model.nodeNames(), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
        QCOMPARE(model.edgeNames(), (QStringList{u"a-b"_s, u"b-c"_s}));

        QCOMPARE(model.nodeValue(u"Type"_s, u"b"_s), u"y"_s);
        QCOMPARE(model.edgeNumericValue(u"Weight"_s, u"b"_s, u"c"_s), 2.0);

        QVERIFY(loader->nodePositions() != nullptr);
        QCOMPARE(loader->nodePositions()->get(model.nodeId(u"b"_s)), PositionOfB);
        QCOMPARE(loader->layoutName(), u"ForceDirected"_s);
        QCOMPARE(loader->layoutSettings().size(), 1);
        QCOMPARE(loader->layoutSettings().at(0)._name, u"ShortRangeRepulseTerm"_s);
        QCOMPARE(loader->layoutSettings().at(0)._value, 2.5F);
        QVERIFY(loader->layoutPaused());

        if(version >= 5)
        {
            QCOMPARE(loader->projection(), Projection::TwoDee);
            QCOMPARE(loader->shading2D(), Shading::Smooth);
            QCOMPARE(loader->shading3D(), Shading::Flat);
        }

        if(version >= 9)
        {
            QCOMPARE(loader->transforms(), QStringList{u"RemoveLeaves where $NodeDegree < 1"_s});
            QCOMPARE(loader->visualisations(), QStringList{u"NodeDegree Size"_s});
        }
        else
        {
            // Older names are upgraded where they are, keeping their quotes
            QCOMPARE(loader->transforms(), QStringList{uR"("RemoveLeaves" where $"NodeDegree" < 1)"_s});
            QCOMPARE(loader->visualisations(), QStringList{uR"("NodeDegree" "Size")"_s});
        }

        QCOMPARE(loader->bookmarks().size(), 1);
        QCOMPARE(loader->bookmarks().at(u"Ends"_s),
            (NodeIdSet{model.nodeId(u"a"_s), model.nodeId(u"c"_s)}));

        QCOMPARE(loader->log(), u"Log text"_s);

        QCOMPARE(loader->enrichmentTableData().size(), 1);
        const auto& enrichmentTable = loader->enrichmentTableData().at(0);
        QCOMPARE(enrichmentTable._table.size(), 2);
        QCOMPARE(enrichmentTable._table.at(0), (EnrichmentTableModel::Row{u"x"_s, u"y"_s, 3.0, 1.5, 2.0, 0.01, 0.02}));
        QCOMPARE(enrichmentTable._table.at(1), (EnrichmentTableModel::Row{u"x"_s, u"z"_s, 1.0, 2.0, 0.5, 0.9, 1.0}));
        QCOMPARE(enrichmentTable._selectionA, u"A"_s);
        QCOMPARE(enrichmentTable._selectionB, u"B"_s);

        QCOMPARE(model.graphModel().nodeSize(), 0.5F);
        QCOMPARE(model.graphModel().edgeSize(), 0.25F);
        QCOMPARE(model.graphModel().textSize(), 0.75F);

        if(version >= 2)
            QCOMPARE(jsonString(json::parse(loader->uiData())), jsonString(json({{"uiKey", "uiValue"}})));
        else
            QVERIFY(loader->uiData().isEmpty());

        QCOMPARE(jsonString(json::parse(loader->pluginUiData())),
            jsonString(json({{"pluginUiKey", "pluginUiValue"}})));
        QCOMPARE(loader->pluginUiDataVersion(), 1);

        QCOMPARE(jsonString(json::parse(pluginInstance.loadedData())["pluginKey"]),
            jsonString("pluginValue"));
        QCOMPARE(pluginInstance.loadedDataVersion(), 1);
    }

    // Loads content then applies its transforms, as Document does
    static std::unique_ptr<TestGraphModel> loadAndApplyTransforms(const QByteArray& content,
        TestPluginInstance& pluginInstance)
    {
        auto model = load(content, pluginInstance);
        if(model == nullptr)
            return nullptr;

        const auto* loader = model->parser<Loader>();
        if(auto* transformCache = loader->transformCache(); transformCache != nullptr)
            model->graphModel().setTransformCache(std::move(*transformCache));

        const auto alerts = model->applyTransforms(loader->transforms());
        return alerts.isEmpty() ? std::move(model) : nullptr;
    }

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
    }

    void versions_data()
    {
        QTest::addColumn<int>("version");

        for(int version = 1; version <= NativeSaver::Version; version++)
            QTest::addRow("%d", version) << version;
    }

    void versions()
    {
        QFETCH(const int, version);

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), body(version)), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        verify(*model, pluginInstance, version);
    }

    // Saving what was loaded, then loading it again, must give the same result
    void saveAndLoad()
    {
        const auto version = NativeSaver::Version;

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), body(version)), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto* loader = model->parser<Loader>();

        // Use the loaded state, as Document does
        NodeLayoutPositions nodePositions(model->graphModel().mutableGraph());
        for(const auto nodeId : model->graphModel().mutableGraph().nodeIds())
            nodePositions.set(nodeId, loader->nodePositions()->get(nodeId));

        model->graphModel().nodePositions().update(nodePositions);

        EnrichmentTableModel enrichmentTableModel;
        const auto& enrichmentTableData = loader->enrichmentTableData().at(0);
        enrichmentTableModel.setTableData(enrichmentTableData._table,
            enrichmentTableData._selectionA, enrichmentTableData._selectionB);

        NativeSaver::Content content;
        content._layoutName = loader->layoutName();
        content._layoutSettings = loader->layoutSettings();
        content._layoutPaused = loader->layoutPaused();
        content._projection = static_cast<int>(loader->projection());
        content._shading2D = static_cast<int>(loader->shading2D());
        content._shading3D = static_cast<int>(loader->shading3D());
        content._transforms = loader->transforms();
        content._visualisations = loader->visualisations();
        content._bookmarks = loader->bookmarks();
        content._log = loader->log();
        content._enrichmentTableModels = {&enrichmentTableModel};

        const QTemporaryDir dir;
        const auto fileName = dir.filePath(u"saved"_s);

        NativeSaver saver(QUrl::fromLocalFile(fileName), &model->graphModel(), content,
            &pluginInstance, loader->uiData(), loader->pluginUiData());
        QVERIFY(saver.save());

        TestPluginInstance reloadedPluginInstance(&_plugin);
        auto reloaded = load(readFile(fileName), reloadedPluginInstance, &failureReason);
        QVERIFY2(reloaded != nullptr, qPrintable(failureReason));

        verify(*reloaded, reloadedPluginInstance, version);
    }

    // Using a saved result is as if the transform had been applied, and it's saved again
    void transformResults()
    {
        const auto version = NativeSaver::Version;
        const auto content = bodyWithTransformResults();

        auto withoutResults = content;
        withoutResults.erase("transformResults");

        TestPluginInstance appliedPluginInstance(&_plugin);
        auto applied = loadAndApplyTransforms(nativeFile(header(version), withoutResults), appliedPluginInstance);
        QVERIFY(applied != nullptr);

        const auto cluster = u"Cluster 7"_s;
        const auto verifyResults = [&applied, &cluster](TestGraphModel& model)
        {
            QCOMPARE(model.nodeNames(), (QStringList{u"b"_s, u"c"_s}));
            QCOMPARE(model.nodeValue(u"WeightedLouvainCluster"_s, u"b"_s), cluster);
            QCOMPARE(model.nodeValue(u"WeightedLouvainClusterSize"_s, u"b"_s), u"2"_s);

            const auto& graphModel = model.graphModel();
            const auto& appliedGraphModel = applied->graphModel();
            QCOMPARE(graphModel.attributeNames(), appliedGraphModel.attributeNames());
            QCOMPARE(graphModel.assignedAttributeNamesAtTransformIndex(1),
                appliedGraphModel.assignedAttributeNamesAtTransformIndex(1));

            const auto attribute = graphModel.attributeValueByName(u"WeightedLouvainCluster"_s);
            const auto appliedAttribute = appliedGraphModel.attributeValueByName(u"WeightedLouvainCluster"_s);
            QVERIFY(attribute.hasDisplayValues());
            QCOMPARE(attribute.displayValue(cluster), appliedAttribute.displayValue(cluster));
            QCOMPARE(attribute.displayName(), appliedAttribute.displayName());
            QCOMPARE(attribute.flags(), appliedAttribute.flags());
        };

        TestPluginInstance pluginInstance(&_plugin);
        auto model = loadAndApplyTransforms(nativeFile(header(version), content), pluginInstance);
        QVERIFY(model != nullptr);
        verifyResults(*model);
        if(QTest::currentTestFailed())
            return;

        NativeSaver::Content savedContent;
        savedContent._transforms = model->parser<Loader>()->transforms();

        const QTemporaryDir dir;
        const auto fileName = dir.filePath(u"saved"_s);

        NativeSaver saver(QUrl::fromLocalFile(fileName), &model->graphModel(), savedContent, &pluginInstance, {}, {});
        QVERIFY(saver.save());

        TestPluginInstance reloadedPluginInstance(&_plugin);
        auto reloaded = loadAndApplyTransforms(readFile(fileName), reloadedPluginInstance);
        QVERIFY(reloaded != nullptr);
        verifyResults(*reloaded);

        // The first transform removes a, so the second has no value for it to save
        QVERIFY(reloaded->nodeValue(u"WeightedLouvainCluster"_s, u"a"_s).isEmpty());
    }

    // The transform is applied when its saved result can't be used
    void unusableTransformResults_data()
    {
        QTest::addColumn<int>("version");
        QTest::addColumn<QByteArray>("results");

        const auto version = NativeSaver::Version;
        const auto results = bodyWithTransformResults().at("transformResults");

        auto noAttributes = results;
        noAttributes.at(0).erase("attributes");

        auto valueOfWrongType = results;
        valueOfWrongType.at(0).at("attributes").at("WeightedLouvainCluster").at("values").at(1) = 1;

        auto unknownValueType = results;
        unknownValueType.at(0).at("attributes").at("WeightedLouvainClusterSize").at("valueType") = 0;

        QTest::newRow("older version") << version - 1 << QByteArray::fromStdString(results.dump());
        QTest::newRow("no attributes") << version << QByteArray::fromStdString(noAttributes.dump());
        QTest::newRow("value of wrong type") << version << QByteArray::fromStdString(valueOfWrongType.dump());
        QTest::newRow("unknown value type") << version << QByteArray::fromStdString(unknownValueType.dump());
        QTest::newRow("array of numbers") << version << QByteArray("[1]");
        QTest::newRow("object") << version << QByteArray("{}");
        QTest::newRow("string") << version << QByteArray(R"("x")");
    }

    void unusableTransformResults()
    {
        QFETCH(const int, version);
        QFETCH(const QByteArray, results);

        auto content = bodyWithTransformResults();
        content["transformResults"] = json::parse(results.toStdString());

        TestPluginInstance pluginInstance(&_plugin);
        auto model = loadAndApplyTransforms(nativeFile(header(version), content), pluginInstance);
        QVERIFY(model != nullptr);
        QCOMPARE(model->nodeValue(u"WeightedLouvainCluster"_s, u"b"_s), u"Cluster 1"_s);
    }

    // A file saved by a release of the application, with gzip compression
    void tutorial()
    {
        const auto content = readFile(QFINDTESTDATA("../../app/examples/Tutorial.graphia"));
        QVERIFY(!content.isEmpty());

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(content, pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto* loader = model->parser<Loader>();

        QCOMPARE(model->graph().numNodes(), 394);
        QCOMPARE(model->graph().numEdges(), 602);
        QVERIFY(model->nodeNames().contains(u"Oxford_Circus"_s));
        QVERIFY(model->edgeNames().contains(u"Oxford_Circus-Bond_Street"_s));
        QCOMPARE(model->nodeValue(u"Node Name"_s, u"Marble_Arch"_s), u"Marble_Arch"_s);

        QCOMPARE(loader->layoutName(), u"ForceDirected"_s);
        QCOMPARE(loader->nodePositions()->get(model->nodeId(u"Oxford_Circus"_s)),
            QVector3D(50.156368255615234F, -43.49605941772461F, 39.6646614074707F));
        QVERIFY(loader->transforms().isEmpty());
        QCOMPARE(jsonString(json::parse(loader->pluginUiData())),
            jsonString(json({{"sortColumn", 0}, {"sortOrder", 0}})));
    }

    void canOpen()
    {
        const QTemporaryDir dir;

        const auto write = [&dir](const QString& name, const QByteArray& content)
        {
            const auto fileName = dir.filePath(name);
            QFile file(fileName);
            if(file.open(QIODevice::WriteOnly))
                file.write(content);

            return QUrl::fromLocalFile(fileName);
        };

        const auto tutorialUrl = QUrl::fromLocalFile(QFINDTESTDATA("../../app/examples/Tutorial.graphia"));
        QVERIFY(Loader::canOpen(tutorialUrl));
        QCOMPARE(Loader::pluginNameFor(tutorialUrl), u"Generic"_s);

        const auto nativeUrl = write(u"native"_s, nativeFile(header(NativeSaver::Version), body(NativeSaver::Version)));
        QVERIFY(Loader::canOpen(nativeUrl));
        QCOMPARE(Loader::pluginNameFor(nativeUrl), u"Test"_s);

        const auto pairwiseUrl = write(u"pairwise"_s, "a b\nb c\n");
        QVERIFY(!Loader::canOpen(pairwiseUrl));
        QVERIFY(Loader::pluginNameFor(pairwiseUrl).isEmpty());

        const auto noVersionUrl = write(u"noVersion"_s, nativeFile({{"pluginName", "Test"}, {"pluginDataVersion", 1}},
            body(NativeSaver::Version)));
        QVERIFY(!Loader::canOpen(noVersionUrl));

        const auto versionNotNumberUrl = write(u"versionNotNumber"_s, nativeFile({{"version", "8"},
            {"pluginName", "Test"}, {"pluginDataVersion", 1}}, body(NativeSaver::Version)));
        QVERIFY(!Loader::canOpen(versionNotNumberUrl));
        QVERIFY(Loader::pluginNameFor(versionNotNumberUrl).isEmpty());

        const auto pluginNameNotStringUrl = write(u"pluginNameNotString"_s, nativeFile({{"version", 8},
            {"pluginName", 1}, {"pluginDataVersion", 1}}, body(NativeSaver::Version)));
        QVERIFY(!Loader::canOpen(pluginNameNotStringUrl));
    }

    // Names and positions for nodes that aren't in the graph are ignored
    void valuesForMissingNodes()
    {
        const auto version = NativeSaver::Version;
        auto content = body(version);
        content["nodeNames"].push_back({{"id", MissingNodeId}, {"value", "missing"}});
        content["layout"]["positions"].push_back({{"id", MissingNodeId}, {"value", {1.0, 2.0, 3.0}}});

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        QCOMPARE(model->nodeNames(), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
        QCOMPARE(model->parser<Loader>()->nodePositions()->get(model->nodeId(u"b"_s)), PositionOfB);
    }

    // Types and descriptions the user has given attributes are saved with the user data
    void editedAttributes()
    {
        const auto version = NativeSaver::Version;

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), body(version)), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        AttributeEdits edgeEdits;
        edgeEdits.setEdgeValue(model->edgeId(u"a"_s, u"b"_s), u"light"_s);
        EditAttributeCommand edgeCommand(&model->graphModel(), u"Weight"_s, edgeEdits,
            ValueType::String, u"Edge weights"_s);
        QVERIFY(edgeCommand.execute());

        EditAttributeCommand nodeCommand(&model->graphModel(), u"Type"_s, {}, ValueType::Unknown, u"Node types"_s);
        QVERIFY(nodeCommand.execute());

        const QTemporaryDir dir;
        const auto fileName = dir.filePath(u"saved"_s);

        NativeSaver saver(QUrl::fromLocalFile(fileName), &model->graphModel(), {}, &pluginInstance, {}, {});
        QVERIFY(saver.save());

        TestPluginInstance reloadedPluginInstance(&_plugin);
        auto reloaded = load(readFile(fileName), reloadedPluginInstance, &failureReason);
        QVERIFY2(reloaded != nullptr, qPrintable(failureReason));

        const auto* weight = reloaded->graphModel().attributeByName(u"Weight"_s);
        QVERIFY(weight != nullptr);
        QCOMPARE(weight->elementType(), ElementType::Edge);
        QCOMPARE(weight->valueType(), ValueType::String);
        QCOMPARE(weight->description(), u"Edge weights"_s);
        QCOMPARE(reloaded->edgeValue(u"Weight"_s, u"a"_s, u"b"_s), u"light"_s);
        QCOMPARE(reloaded->edgeValue(u"Weight"_s, u"b"_s, u"c"_s), u"2"_s);

        const auto* type = reloaded->graphModel().attributeByName(u"Type"_s);
        QVERIFY(type != nullptr);
        QCOMPARE(type->valueType(), ValueType::String);
        QCOMPARE(type->description(), u"Node types"_s);
    }

    // A saved type that the values can't take gives way to the type of the values
    void savedTypeTheValuesCantTake()
    {
        const auto version = NativeSaver::Version;
        auto content = body(version);
        content["userNodeData"]["vectors"] = json::array({{{"Score", {{"values", {"0.5", "1.5", "2.5"}}}}}});
        content["userNodeData"]["attributes"] = {{"Score", {{"type", "Int"}, {"vector", "Score"}}}};

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto* score = model->graphModel().attributeByName(u"Score"_s);
        QVERIFY(score != nullptr);
        QCOMPARE(score->valueType(), ValueType::Float);
        QCOMPARE(model->nodeNumericValue(u"Score"_s, u"b"_s), 1.5);
    }

    // Float user data has the precision of a double
    void floatUserDataPrecision()
    {
        const auto version = NativeSaver::Version;
        auto content = body(version);
        content["userNodeData"]["vectors"] = json::array({{{"Score",
            {{"values", {"0.5", "3000000001", "2.5"}}}}}});

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        QCOMPARE(model->nodeNumericValue(u"Score"_s, u"b"_s), 3000000001.0);
    }

    void longNumericIdentifiers_data()
    {
        QTest::addColumn<int>("version");
        QTest::addColumn<QStringList>("values");
        QTest::addColumn<ValueType>("expectedType");

        const QStringList ids{u"720575940606330726"_s, u"720575940624347879"_s, u"720575940651827446"_s};

        QTest::newRow("Version 8") << 8 << ids << ValueType::Int;
        QTest::newRow("Version 8, one within 32 bits") << 8 << QStringList{u"1"_s, ids.at(1), {}} << ValueType::Int;
        QTest::newRow("Version 8, all within 32 bits") << 8 << QStringList{u"1"_s, u"2"_s, u"3"_s} << ValueType::Float;
        QTest::newRow("Version 8, one with decimals") << 8 << QStringList{u"0.5"_s, u"3000000000"_s, u"3"_s} << ValueType::Float;
        QTest::newRow("Version 8, one beyond 64 bits") << 8 << QStringList{ids.at(0), u"9223372036854775808"_s, u"3"_s} << ValueType::String;

        // The type is one the user chose
        QTest::newRow("Current version") << NativeSaver::Version << ids << ValueType::Float;
    }

    // Before version 9 integers beyond 32 bits were saved as Float, which loses their last digits
    void longNumericIdentifiers()
    {
        QFETCH(const int, version);
        QFETCH(const QStringList, values);
        QFETCH(const ValueType, expectedType);

        auto content = body(version);
        content["userNodeData"]["vectors"] = json::array({{{"Id", {{"values", values}}}}});
        content["userNodeData"]["attributes"] = {{"Id", {{"type", "Float"}, {"vector", "Id"}}}};

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto* id = model->graphModel().attributeByName(u"Id"_s);
        QVERIFY(id != nullptr);
        QCOMPARE(id->valueType(), expectedType);

        if(expectedType != ValueType::Float)
            QCOMPARE(model->nodeValue(u"Id"_s, u"b"_s), values.at(1));
    }

    // Before version 6 the user data was stored in the plugin data, but some was sometimes in
    // the body too; the two are merged, matching values by element id
    void legacyUserDataInBodyAndPluginData()
    {
        const int version = 5;
        auto content = body(version);
        content["userNodeData"] = {{"ids", {2, 0}}, {"vectors", json::array({{{"Score", {{"values", {"30", "10"}}}}}})}};
        content["userEdgeData"] = {{"ids", {1}}, {"vectors", json::array({{{"Label", {{"values", {"bc"}}}}}})}};

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        // From the plugin data
        QCOMPARE(model->nodeValue(u"Type"_s, u"a"_s), u"x"_s);
        QCOMPARE(model->nodeValue(u"Type"_s, u"c"_s), u"z"_s);
        QCOMPARE(model->edgeNumericValue(u"Weight"_s, u"a"_s, u"b"_s), 0.5);

        // From the body
        QCOMPARE(model->nodeNumericValue(u"Score"_s, u"a"_s), 10.0);
        QCOMPARE(model->nodeNumericValue(u"Score"_s, u"c"_s), 30.0);
        QVERIFY(!model->nodeHasValue(u"Score"_s, u"b"_s));
        QCOMPARE(model->edgeValue(u"Label"_s, u"b"_s, u"c"_s), u"bc"_s);
        QCOMPARE(model->edgeValue(u"Label"_s, u"a"_s, u"b"_s), QString());
    }

    // Before version 9, transforms' parameters and their choices were named with spaces, and the
    // attribute Average Attribute created was named after the display names of those it used
    void legacyNamesOfParameters()
    {
        const int version = 8;
        auto content = body(version);
        content["transforms"] =
        {
            R"("k-NN" using $"Weight" with "k" = 3 "Rank Order" = "Ascending")",
            R"("Spanning Forest" with "Traversal Order" = "Depth First")",
            R"("Type Cast" using $"Weight" with "Type" = "Integer" "Name" = "Rank Order")",
            R"("Not A Transform" with "Some Parameter" = "Depth First")",
            R"("Average Attribute" using $"Type" $"Node Degree")"
        };
        content["visualisations"] =
        {
            R"("Mean Node Degree of Type" "Colour")",
            R"("Mean Type of Node Degree" "Colour")"
        };

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto* loader = model->parser<Loader>();

        QCOMPARE(loader->transforms(), (QStringList
        {
            uR"("KNN" using $"Weight" with "k" = 3 "RankOrder" = "Ascending")"_s,
            uR"("SpanningForest" with "TraversalOrder" = "DepthFirst")"_s,
            // A string parameter's value is left as it is, even if it looks like a choice
            uR"("TypeCast" using $"Weight" with "Type" = "Integer" "Name" = "Rank Order")"_s,
            // As is anything of a transform that doesn't exist
            uR"("Not A Transform" with "Some Parameter" = "Depth First")"_s,
            uR"("AverageAttribute" using $"Type" $"NodeDegree")"_s
        }));

        // Only the attribute that Average Attribute created is renamed
        QCOMPARE(loader->visualisations(), (QStringList
        {
            uR"("MeanNodeDegreeOfType" "Colour")"_s,
            uR"("Mean Type of Node Degree" "Colour")"_s
        }));
    }

    // The plugin's UI data refers to table columns by name, including those of an attribute's
    // parameter, which were named "Name › Parameter"
    void legacyNamesOfColumns()
    {
        const int version = 8;
        auto content = body(version);
        content["pluginUiData"] =
        {
            {"sortColumn", "Node Degree"},
            {"hiddenColumns", {"Node Degree\u2009\u203A\u2009Column 1", "Type", "Not An Attribute\u2009\u203A\u2009X"}},
            {"columnOrder", {"Type", "Node Degree"}},
            {"plotScaleAttributeName", "Type"},
            {"pluginUiKey", "Node Degree"}
        };

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto pluginUiData = json::parse(model->parser<Loader>()->pluginUiData());

        QCOMPARE(jsonString(pluginUiData["sortColumn"]), jsonString("NodeDegree"));
        QCOMPARE(jsonString(pluginUiData["hiddenColumns"]), jsonString(
            {"NodeDegree.Column 1", "Type", "Not An Attribute\u2009\u203A\u2009X"}));
        QCOMPARE(jsonString(pluginUiData["columnOrder"]), jsonString({"Type", "NodeDegree"}));
        QCOMPARE(jsonString(pluginUiData["plotScaleAttributeName"]), jsonString("Type"));

        // Only the keys whose values are attribute names
        QCOMPARE(jsonString(pluginUiData["pluginUiKey"]), jsonString("Node Degree"));
    }

    // Before version 9, a vector whose name was taken was shown as a numbered attribute, which
    // its saved settings are for, whatever the name
    void legacyNumberedUserDataName()
    {
        const int version = 8;
        auto content = body(version);
        content["userNodeData"]["vectors"] = json::array({{{"Score %1", {{"values", {"1", "2", "3"}}}}}});
        content["userNodeData"]["attributes"] = {{"Score %1(1)", {{"description", "Numbered"}}}};

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto* score = model->graphModel().attributeByName(u"Score %1(1)"_s);
        QVERIFY(score != nullptr);
        QCOMPARE(score->description(), u"Numbered"_s);
        QCOMPARE(model->nodeNumericValue(u"Score %1(1)"_s, u"b"_s), 2.0);
    }

    // In older files, a backslash in a string only escaped a quote, so other backslashes
    // are escaped when they're upgraded, to keep their meaning
    void legacyBackslashes()
    {
        const int version = 8;
        auto content = body(version);
        // moc misparses this as a raw string
        content["transforms"] = {"\"Remove Nodes\" where $\"Type\" == \"a\\b\\\\c\\\"d\""}; // NOLINT(modernize-raw-string-literal)

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        QCOMPARE(model->parser<Loader>()->transforms(),
            QStringList{u"\"RemoveNodes\" where $\"Type\" == \"a\\\\b\\\\\\\\c\\\"d\""_s});
    }

    // Loading can be cancelled part way through, as when the user closes its tab; the file's
    // debug option makes loading wait until it's cancelled
    void cancel()
    {
        const auto version = NativeSaver::Version;
        auto content = body(version);
        content["infiniteParse"] = true;

        std::mutex mutex;
        std::condition_variable loaderChanged;
        Loader* loader = nullptr;
        bool cancelIssued = false;

        std::thread canceller([&]
        {
            std::unique_lock lock(mutex);

            using namespace std::chrono_literals;
            if(!loaderChanged.wait_for(lock, 10s, [&] { return loader != nullptr; }))
                return;

            // Give the parse time to get under way, unless it ends first
            loaderChanged.wait_for(lock, 100ms, [&] { return loader == nullptr; });

            if(loader != nullptr)
            {
                loader->cancel();
                cancelIssued = true;
            }
        });

        auto forgetLoader = [&]
        {
            const std::scoped_lock lock(mutex);
            loader = nullptr;
            loaderChanged.notify_all();
        };

        TestPluginInstance pluginInstance(&_plugin);
        const auto model = TestGraphModel::parse(nativeFile(header(version), content), [&](auto*, auto*)
        {
            auto newLoader = std::make_unique<NotifyingLoader>(forgetLoader);
            newLoader->setPluginInstance(&pluginInstance);

            const std::scoped_lock lock(mutex);
            loader = newLoader.get();
            loaderChanged.notify_all();
            return newLoader;
        });

        canceller.join();
        QVERIFY(cancelIssued);
        QVERIFY(model == nullptr);
    }

    // Enrichment results with the wrong number of values are ignored, rather than
    // failing when they're shown
    void enrichmentRowsOfWrongLength()
    {
        const auto version = NativeSaver::Version;
        auto content = body(version);
        auto& rows = content["enrichmentTables"][0]["data"];
        rows.push_back(json::array({"x", "w", 1.0}));
        rows.push_back(json::array({"x", "v", 1.0, 2.0, 0.5, 0.9, 1.0, 9.0}));

        TestPluginInstance pluginInstance(&_plugin);
        QString failureReason;
        auto model = load(nativeFile(header(version), content), pluginInstance, &failureReason);
        QVERIFY2(model != nullptr, qPrintable(failureReason));

        const auto& tableData = model->parser<Loader>()->enrichmentTableData().at(0);
        QCOMPARE(tableData._table.size(), 2);

        EnrichmentTableModel tableModel;
        tableModel.setTableData(tableData._table, tableData._selectionA, tableData._selectionB);
        QCOMPARE(tableModel.rowCount(), 2);

        for(int row = 0; row < tableModel.rowCount(); row++)
        {
            for(int column = 0; column < tableModel.columnCount(); column++)
                QVERIFY(tableModel.data(tableModel.index(row, column), Qt::DisplayRole).isValid());
        }
    }

    void invalid_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<QString>("failureReason");

        const auto version = NativeSaver::Version;

        QTest::newRow("Empty") << QByteArray() << QString();
        QTest::newRow("Not JSON") << QByteArray("[{\"version\": 8, \"pluginName\": \"Test\", "
            "\"pluginDataVersion\": 1}, {") << QString();
        QTest::newRow("No body") << QByteArray::fromStdString(json::array({header(version)}).dump()) << QString();
        QTest::newRow("Body not an object") << nativeFile(header(version), json::array()) << QString();

        auto noGraph = body(version);
        noGraph.erase("graph");
        QTest::newRow("No graph") << nativeFile(header(version), noGraph) << QString();

        auto noPluginData = body(version);
        noPluginData.erase("pluginData");
        QTest::newRow("No plugin data") << nativeFile(header(version), noPluginData) << QString();

        auto uiNotObject = body(version);
        uiNotObject["ui"] = 1;
        QTest::newRow("UI not an object") << nativeFile(header(version), uiNotObject) << QString();

        auto edgeToNowhere = body(version);
        edgeToNowhere["graph"]["edges"].push_back({{"id", "2"}, {"source", "2"}, {"target", "3"}});
        QTest::newRow("Edge to nowhere") << nativeFile(header(version), edgeToNowhere) << QString();

        // User data values are matched to elements by the order of their ids, so the
        // data can't be loaded if any of the ids aren't those of elements in the graph
        auto userNodeDataForMissingNode = body(version);
        userNodeDataForMissingNode["userNodeData"]["ids"] = {0, 1, MissingNodeId};
        QTest::newRow("User node data for missing node") <<
            nativeFile(header(version), userNodeDataForMissingNode) << QString();

        auto userEdgeDataForMissingEdge = body(version);
        userEdgeDataForMissingEdge["userEdgeData"]["ids"] = {0, MissingNodeId};
        QTest::newRow("User edge data for missing edge") <<
            nativeFile(header(version), userEdgeDataForMissingEdge) << QString();

        auto pluginDataVersionNotNumber = header(version);
        pluginDataVersionNotNumber["pluginDataVersion"] = "1";
        QTest::newRow("Plugin data version not a number") <<
            nativeFile(pluginDataVersionNotNumber, body(version)) << QString();

        auto nodeNameNotString = body(version);
        nodeNameNotString["nodeNames"].push_back({{"id", 0}, {"value", json::array()}});
        // What's invalid follows the reason
        const auto invalidContent = TestEnvironment::translated("Invalid content: %1").arg(QString());
        QTest::newRow("Node name not a string") << nativeFile(header(version), nodeNameNotString) <<
            invalidContent;

        auto positionNotNumbers = body(version);
        positionNotNumbers["layout"]["positions"][0]["value"] = {"x", "y", "z"};
        QTest::newRow("Position not numbers") << nativeFile(header(version), positionNotNumbers) <<
            invalidContent;

        auto pluginUiDataNumber = body(version);
        pluginUiDataNumber["pluginUiData"] = 1;
        QTest::newRow("Plugin UI data a number") << nativeFile(header(version), pluginUiDataNumber) << QString();

        QTest::newRow("Newer version") << nativeFile(header(version + 1), body(version)) <<
            TestEnvironment::translated("It was saved using a newer version of %1. "
                "Please visit the %1 website to upgrade.").arg(QCoreApplication::applicationName());
        QTest::newRow("Newer plugin data version") << nativeFile(header(version, 2), body(version)) <<
            TestEnvironment::translated("Produced using a newer version of the plugin '%1'. Please upgrade.")
                .arg(_plugin.displayName());

        const auto tutorial = readFile(QFINDTESTDATA("../../app/examples/Tutorial.graphia"));
        QTest::newRow("Truncated compressed") << tutorial.left(tutorial.size() / 2) << QString();

        auto corrupt = tutorial;
        for(qsizetype i = 1000; i < 1100; i++)
            corrupt[i] = static_cast<char>(corrupt.at(i) ^ 0x5a);
        QTest::newRow("Corrupt compressed") << corrupt << QString();

        QTest::newRow("Gzip header only") << tutorial.left(10) << QString();
        QTest::newRow("Not compressed after gzip magic") <<
            (QByteArray("\x1f\x8b") + QByteArray(100, 'x')) << QString();
    }

    void invalid()
    {
        QFETCH(const QByteArray, content);
        QFETCH(const QString, failureReason);

        TestPluginInstance pluginInstance(&_plugin);
        QString actualFailureReason;
        QVERIFY(load(content, pluginInstance, &actualFailureReason) == nullptr);
        QVERIFY(!actualFailureReason.isEmpty());

        if(!failureReason.isEmpty())
            QVERIFY2(actualFailureReason.contains(failureReason), qPrintable(actualFailureReason));
    }
};
} // namespace

QTEST_MAIN(TestNativeLoader)
#include "tst_nativeloader.moc"
