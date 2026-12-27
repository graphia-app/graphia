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

#include "app/attributes/attribute.h"
#include "app/transform/graphtransformconfigparser.h"
#include "app/transform/transformcache.h"

#include "shared/attributes/valuetype.h"
#include "shared/utils/container.h"

#include <QString>
#include <QStringList>
#include <QTest>

#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

using namespace Qt::Literals::StringLiterals;

namespace
{
// The cache of transforms' results, which lets transforms that are unaffected by a
// change keep their results rather than being applied again
class TestTransformCache : public QObject
{
    Q_OBJECT

    std::unique_ptr<TestGraphModel> _model;

    const QString _loadedCluster = u"Cluster 7"_s;

    // A filter that changes the graph, followed by a transform that only adds attributes
    const QStringList _clusterTransforms
    {
        u"RemoveNodes where $NodeDegree < 1"_s,
        u"WeightedLouvainCluster using $Weight"_s
    };

    // Two joined triangles and an unconnected node; reading the first weight takes readTime
    static std::unique_ptr<TestGraphModel> createWeightedModel(double weight = 1.0,
        std::chrono::milliseconds readTime = {})
    {
        auto model = std::make_unique<TestGraphModel>(QStringList{u"a-b"_s, u"b-c"_s, u"c-a"_s,
            u"d-e"_s, u"e-f"_s, u"f-d"_s, u"c-d"_s, u"g"_s});

        model->graphModel().createAttribute(u"Weight"_s)
            .setFloatValueFn([weight, readTime, once = std::make_shared<std::once_flag>()](EdgeId)
            {
                std::call_once(*once, [readTime] { std::this_thread::sleep_for(readTime); });
                return weight;
            });

        return model;
    }

    // The hashes of the results in the model's cache, which are empty for those that aren't to be saved
    static QStringList precursorHashes(TestGraphModel& model)
    {
        QStringList hashes;
        for(const auto& resultSet : model.graphModel().transformCache().resultSets())
        {
            for(const auto& result : resultSet)
                hashes.append(result._precursorHash);
        }

        return hashes;
    }

    // The model has a loaded result for the last of _clusterTransforms, with every node in _loadedCluster
    void addLoadedResult(TestGraphModel& model) const
    {
        auto applied = createWeightedModel();
        applied->applyTransforms(_clusterTransforms);

        const auto& graphModel = applied->graphModel();
        const auto& appliedCache = graphModel.transformCache();

        auto result = appliedCache.resultSets().back().back();
        result._precursorHash = appliedCache.precursorHash(result._config, graphModel.graph());

        Attribute attribute;
        attribute.setStringValueFn([cluster = _loadedCluster](NodeId) { return cluster; });
        result._addedOrChangedAttributes = {{u"WeightedLouvainCluster"_s, attribute}};

        TransformCache cache(model.graphModel());
        cache.addLoaded(std::move(result));
        model.graphModel().setTransformCache(std::move(cache));
    }

    // A transform's result, which refers to an attribute, and adds one
    static TransformCache::Result result(int index, const QString& referencedAttributeName,
        const QString& addedAttributeName)
    {
        GraphTransformConfigParser parser;
        const auto parsed = parser.parse(uR"(RemoveNodes where $"%1" > 1)"_s.arg(referencedAttributeName));
        Q_ASSERT(parsed);

        TransformCache::Result result;
        result._index = index;
        result._config = parser.result();
        result._addedOrChangedAttributes.emplace(addedAttributeName, Attribute{});

        return result;
    }

    // The attributes added by the results in the cache
    static QStringList cachedAttributeNames(const TransformCache& cache)
    {
        const auto keys = u::keysFor(cache.attributes());
        QStringList names(keys.begin(), keys.end());

        names.sort();
        return names;
    }

    // 0 refers to W and adds A; 1 refers to X and adds B, and depends on nothing 0 does, so
    // its result is in the same set; 2 refers to A, which 0 adds, so starts another, and adds C
    TransformCache createCache()
    {
        TransformCache cache(_model->graphModel());
        cache.add(result(0, u"W"_s, u"A"_s));
        cache.add(result(1, u"X"_s, u"B"_s));
        cache.add(result(2, u"A"_s, u"C"_s));

        return cache;
    }

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
        _model = std::make_unique<TestGraphModel>(QStringList{u"a-b"_s});
    }

    void cleanupTestCase()
    {
        _model.reset();
    }

    void unrelatedAttribute()
    {
        auto cache = createCache();
        cache.attributeAddedOrChanged(u"Y"_s);
        QCOMPARE(cachedAttributeNames(cache), (QStringList{u"A"_s, u"B"_s, u"C"_s}));
    }

    // An attribute that's added by a result invalidates it, as its name may need to change
    void addedAttribute()
    {
        auto cache = createCache();
        cache.attributeAddedOrChanged(u"C"_s);
        QCOMPARE(cachedAttributeNames(cache), (QStringList{u"A"_s, u"B"_s}));
    }

    // Results before an invalid one in its set don't depend on it, so stay cached
    void earlierResults()
    {
        auto cache = createCache();
        cache.attributeAddedOrChanged(u"X"_s);
        QCOMPARE(cachedAttributeNames(cache), QStringList{u"A"_s});
    }

    // Results that depend on an invalid one are invalid too
    void dependentResults()
    {
        auto cache = createCache();
        cache.attributeAddedOrChanged(u"W"_s);
        QVERIFY(cache.empty());
    }

    void onlySlowResultsAreToBeSaved()
    {
        auto quickModel = createWeightedModel();
        quickModel->applyTransforms(_clusterTransforms);
        QCOMPARE(precursorHashes(*quickModel), (QStringList{{}, {}}));

        using namespace std::chrono_literals;
        auto slowModel = createWeightedModel(1.0, 1100ms);
        slowModel->applyTransforms(_clusterTransforms);

        const auto& graphModel = slowModel->graphModel();
        const auto& cache = graphModel.transformCache();
        const auto& config = cache.resultSets().back().back()._config;

        // The filter changes the graph, so isn't saved
        QCOMPARE(precursorHashes(*slowModel), (QStringList{{}, cache.precursorHash(config, graphModel.graph())}));
        QVERIFY(!precursorHashes(*slowModel).constLast().isEmpty());
    }

    void loadedResult()
    {
        auto model = createWeightedModel();
        addLoadedResult(*model);
        QCOMPARE(model->applyTransforms(_clusterTransforms), QStringList{});

        QVERIFY(!model->nodeNames().contains(u"g"_s));
        QCOMPARE(model->nodeValue(u"WeightedLouvainCluster"_s, u"a"_s), _loadedCluster);

        // It's to be saved again, though it was quick this time
        QVERIFY(!precursorHashes(*model).constLast().isEmpty());
    }

    void loadedResultWithDifferentInput_data()
    {
        QTest::addColumn<double>("weight");
        QTest::addColumn<QStringList>("transforms");

        QTest::newRow("attribute values") << 2.0 << _clusterTransforms;
        QTest::newRow("graph") << 1.0 << QStringList{u"RemoveNodes where $NodeDegree > 2"_s, _clusterTransforms.at(1)};
        QTest::newRow("parameters") << 1.0
            << QStringList{_clusterTransforms.at(0), _clusterTransforms.at(1) + u" with Granularity = 0.9"_s};
    }

    void loadedResultWithDifferentInput()
    {
        QFETCH(const double, weight);
        QFETCH(const QStringList, transforms);

        auto model = createWeightedModel(weight);
        addLoadedResult(*model);
        QCOMPARE(model->applyTransforms(transforms), QStringList{});

        const auto cluster = model->nodeValue(u"WeightedLouvainCluster"_s, u"a"_s);
        QVERIFY(cluster.startsWith(u"Cluster "_s));
        QVERIFY(cluster != _loadedCluster);
    }

    // Integers that are the same when converted to double are different values
    void precursorHashOfLargeIntegers()
    {
        const auto hashFor = [](IntType id)
        {
            TestGraphModel model({u"a-b"_s});
            model.addNodeAttribute<IntType>(u"Id"_s, {{u"a"_s, id}, {u"b"_s, 0}});
            model.applyTransforms({});

            const auto config = result(0, u"Id"_s, u"A"_s)._config;
            return model.graphModel().transformCache().precursorHash(config, model.graph());
        };

        const IntType id = 720575940606330726;
        QVERIFY(!hashFor(id).isEmpty());
        QCOMPARE(hashFor(id), hashFor(id));
        QVERIFY(hashFor(id) != hashFor(id + 1));
    }
};
} // namespace

QTEST_MAIN(TestTransformCache)
#include "tst_transformcache.moc"
