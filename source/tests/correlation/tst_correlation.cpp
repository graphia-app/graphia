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

#include "plugins/correlation/correlation.h"
#include "plugins/correlation/correlationdatavector.h"
#include "plugins/correlation/correlationtype.h"
#include "plugins/correlation/featurescaling.h"
#include "plugins/correlation/knnprotograph.h"
#include "plugins/correlation/loading/correlationfileparser.h"
#include "plugins/correlation/quantilenormaliser.h"
#include "plugins/correlation/softmaxnormaliser.h"

#include "shared/graph/edgelist.h"
#include "shared/utils/cancellable.h"
#include "shared/utils/container.h"
#include "shared/utils/progressable.h"
#include "shared/loading/tabulardata.h"

#include <QTest>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <algorithm>
#include <numbers>
#include <numeric>
#include <random>
#include <set>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

namespace
{
using Rows = QList<QList<double>>;

// Each row is a vector, numbered by its index
template<typename DataVectors, typename T>
DataVectors dataVectors(const QList<QList<T>>& rows)
{
    DataVectors vectors;

    for(int i = 0; const auto& row : rows)
    {
        vectors.emplace_back(std::vector<T>{row.begin(), row.end()}, NodeId(i++));
        vectors.back().update();
    }

    return vectors;
}

const Rows continuousRows =
{
    {1.0, 2.0, 3.0, 4.0, 5.0},
    {2.0, 4.5, 5.0, 4.0, 6.0},
    {5.0, 3.0, 2.5, 2.0, 1.0},
    {0.5, 1.0, 9.0, 3.0, 8.0},
};

QVariantMap thresholdParameters(double threshold, CorrelationPolarity polarity)
{
    return
    {
        {u"minimumThreshold"_s, threshold},
        {u"correlationPolarity"_s, static_cast<int>(polarity)},
    };
}

QVariantMap allPairsParameters()
{
    return thresholdParameters(0.0, CorrelationPolarity::Both);
}

std::map<std::pair<int, int>, double> correlationsOf(const EdgeList& edgeList)
{
    std::map<std::pair<int, int>, double> correlations;

    for(const auto& edge : edgeList)
    {
        const auto a = static_cast<int>(edge._source);
        const auto b = static_cast<int>(edge._target);
        correlations[{std::min(a, b), std::max(a, b)}] = edge._weight;
    }

    return correlations;
}

QStringList pairsOf(const EdgeList& edgeList)
{
    const auto correlations = correlationsOf(edgeList);

    QStringList pairs;
    pairs.reserve(static_cast<qsizetype>(correlations.size()));

    for(const auto& [pair, r] : correlations)
        pairs.append(u"%1-%2"_s.arg(pair.first).arg(pair.second));

    return pairs;
}

std::unique_ptr<Normaliser> createNormaliser(const QString& name)
{
    if(name == u"MinMax"_s)             return std::make_unique<MinMaxNormaliser>();
    if(name == u"Mean"_s)               return std::make_unique<MeanNormaliser>();
    if(name == u"Standardisation"_s)    return std::make_unique<StandardisationNormaliser>();
    if(name == u"UnitScaling"_s)        return std::make_unique<UnitScalingNormaliser>();
    if(name == u"Quantile"_s)           return std::make_unique<QuantileNormaliser>();
    if(name == u"Softmax"_s)            return std::make_unique<SoftmaxNormaliser>();

    return nullptr;
}

NormaliseType normaliseTypeFor(const QString& name)
{
    if(name == u"MinMax"_s)             return NormaliseType::MinMax;
    if(name == u"Mean"_s)               return NormaliseType::Mean;
    if(name == u"Standardisation"_s)    return NormaliseType::Standardisation;
    if(name == u"UnitScaling"_s)        return NormaliseType::UnitScaling;
    if(name == u"Quantile"_s)           return NormaliseType::Quantile;
    if(name == u"Softmax"_s)            return NormaliseType::Softmax;

    return NormaliseType::None;
}

bool fuzzyEqual(double a, double b)
{
    return std::abs(a - b) < 1e-6;
}

void addCorrelationTypeRows()
{
    QTest::addColumn<int>("type");
    QTest::addColumn<bool>("treatAsBinary");

    QTest::newRow("Pearson") << static_cast<int>(CorrelationType::Pearson) << false;
    QTest::newRow("Spearman") << static_cast<int>(CorrelationType::SpearmanRank) << false;
    QTest::newRow("Euclidean") << static_cast<int>(CorrelationType::EuclideanSimilarity) << false;
    QTest::newRow("Cosine") << static_cast<int>(CorrelationType::CosineSimilarity) << false;
    QTest::newRow("Bicor") << static_cast<int>(CorrelationType::Bicor) << false;
    QTest::newRow("Jaccard") << static_cast<int>(CorrelationType::Jaccard) << false;
    QTest::newRow("Jaccard binary") << static_cast<int>(CorrelationType::Jaccard) << true;
    QTest::newRow("SMC") << static_cast<int>(CorrelationType::SMC) << false;
    QTest::newRow("SMC binary") << static_cast<int>(CorrelationType::SMC) << true;
}

// Enough vectors to make several blocks
const int numManyVectors = 150;
const int manyVectorsLength = 70;

Rows randomRows(int numRows)
{
    std::mt19937 generator(1); // NOLINT(bugprone-random-generator-seed)
    std::uniform_real_distribution<double> distribution(-1.0, 1.0);

    Rows rows(numRows, QList<double>(manyVectorsLength));
    for(auto& row : rows)
        std::ranges::generate(row, [&] { return distribution(generator); });

    return rows;
}

QList<QStringList> randomDiscreteRows(int numRows)
{
    const QStringList values = {u""_s, u"0"_s, u"false"_s, u"a"_s, u"b"_s, u"c"_s};

    std::mt19937 generator(1); // NOLINT(bugprone-random-generator-seed)
    std::uniform_int_distribution<qsizetype> distribution(0, values.size() - 1);

    QList<QStringList> rows(numRows, QStringList(manyVectorsLength));
    for(auto& row : rows)
        std::ranges::generate(row, [&] { return values.at(distribution(generator)); });

    return rows;
}

double meanOf(const QList<double>& values)
{
    return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
}

double medianOf(QList<double> values)
{
    std::ranges::sort(values);
    const auto mid = values.size() / 2;
    return values.size() % 2 == 0 ? (values.at(mid - 1) + values.at(mid)) / 2.0 : values.at(mid);
}

double cosineOf(const QList<double>& a, const QList<double>& b)
{
    double ab = 0.0;
    double aa = 0.0;
    double bb = 0.0;

    for(qsizetype i = 0; i < a.size(); i++)
    {
        ab += a.at(i) * b.at(i);
        aa += a.at(i) * a.at(i);
        bb += b.at(i) * b.at(i);
    }

    return ab / std::sqrt(aa * bb);
}

QList<double> centred(QList<double> values)
{
    const auto mean = meanOf(values);
    for(auto& value : values)
        value -= mean;

    return values;
}

// Assumes no ties
QList<double> ranksOf(const QList<double>& values)
{
    QList<qsizetype> order(values.size());
    u::iota(order, 0);
    std::ranges::sort(order, {}, [&](auto i) { return values.at(i); });

    QList<double> ranks(values.size());
    for(qsizetype rank = 0; rank < order.size(); rank++)
        ranks[order.at(rank)] = static_cast<double>(rank + 1);

    return ranks;
}

QList<double> biweighted(const QList<double>& values)
{
    const auto median = medianOf(values);

    QList<double> absoluteDeviations;
    absoluteDeviations.reserve(values.size());
    for(const auto value : values)
        absoluteDeviations.append(std::abs(value - median));

    const auto mad = medianOf(absoluteDeviations);

    QList<double> weighted;
    weighted.reserve(values.size());
    for(const auto value : values)
    {
        const auto u = (value - median) / (9.0 * mad);
        const auto weight = std::abs(u) < 1.0 ? (1.0 - (u * u)) * (1.0 - (u * u)) : 0.0;
        weighted.append((value - median) * weight);
    }

    return weighted;
}

double referenceCorrelation(CorrelationType type, const QList<double>& a, const QList<double>& b)
{
    switch(type)
    {
    case CorrelationType::Pearson:          return cosineOf(centred(a), centred(b));
    case CorrelationType::SpearmanRank:     return cosineOf(centred(ranksOf(a)), centred(ranksOf(b)));
    case CorrelationType::CosineSimilarity: return cosineOf(a, b);
    case CorrelationType::Bicor:            return cosineOf(biweighted(a), biweighted(b));

    case CorrelationType::EuclideanSimilarity:
    {
        double sum = 0.0;
        for(qsizetype i = 0; i < a.size(); i++)
            sum += (a.at(i) - b.at(i)) * (a.at(i) - b.at(i));

        return 1.0 / (1.0 + std::sqrt(sum));
    }

    default: return std::nan("");
    }
}

double referenceCorrelation(CorrelationType type, bool treatAsBinary, const QStringList& a, const QStringList& b)
{
    const auto absent = [](const QString& value) { return value.isEmpty() || value == u"0"_s || value == u"false"_s; };

    int numerator = 0;
    int denominator = 0;

    for(qsizetype i = 0; i < a.size(); i++)
    {
        if(absent(a.at(i)) && absent(b.at(i)))
        {
            if(type == CorrelationType::SMC)
            {
                numerator++;
                denominator++;
            }

            continue;
        }

        denominator++;

        if(treatAsBinary ? (!absent(a.at(i)) && !absent(b.at(i))) : a.at(i) == b.at(i))
            numerator++;
    }

    return static_cast<double>(numerator) / denominator;
}
} // namespace

namespace
{
class TestCorrelation : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
    }

    void continuousCorrelation_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<int>("a");
        QTest::addColumn<int>("b");
        QTest::addColumn<double>("expected");

        // Independently computed with numpy
        const auto add = [](const char* name, CorrelationType type, const QList<double>& expected)
        {
            for(int i = 0, a = 0; a < continuousRows.size(); a++)
            {
                for(int b = a + 1; b < continuousRows.size(); b++)
                {
                    QTest::addRow("%s %d-%d", name, a, b) << static_cast<int>(type) <<
                        a << b << expected.at(i++);
                }
            }
        };

        add("Pearson", CorrelationType::Pearson,
            {0.799502686, -0.959403224, 0.678373852, -0.914772727, 0.767814038, -0.682737691});
        add("Spearman", CorrelationType::SpearmanRank,
            {0.7, -1.0, 0.7, -0.7, 0.8, -0.7});
        add("Euclidean", CorrelationType::EuclideanSimilarity,
            {0.222222222, 0.140780077, 0.127002455, 0.127892107, 0.143715584, 0.084792351});
        add("Cosine", CorrelationType::CosineSimilarity,
            {0.964836303, 0.631422302, 0.881983498, 0.738691661, 0.881351114, 0.501099759});
        add("Bicor", CorrelationType::Bicor,
            {0.724213450, -0.994384383, 0.660740496, -0.784287502, 0.785774973, -0.671857351});
    }

    void continuousCorrelation()
    {
        QFETCH(const int, type);
        QFETCH(const int, a);
        QFETCH(const int, b);
        QFETCH(const double, expected);

        auto correlation = ContinuousCorrelation::create(static_cast<CorrelationType>(type),
            CorrelationFilterType::Threshold);
        QVERIFY(correlation != nullptr);

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        auto correlations = correlationsOf(correlation->edgeList(vectors, allPairsParameters()));

        QVERIFY(correlations.contains({a, b}));
        const auto actual = correlations.at({a, b});
        QVERIFY2(fuzzyEqual(actual, expected), qPrintable(u"%1 != %2"_s.arg(actual).arg(expected)));
    }

    void discreteCorrelation_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<bool>("treatAsBinary");
        QTest::addColumn<QList<double>>("expected");

        // Expected values are for the pairs 0-1, 0-2 and 1-2; "", "0" and "false" are absences
        QTest::newRow("Jaccard") << static_cast<int>(CorrelationType::Jaccard) << false <<
            QList<double>{2.0 / 4.0, 1.0 / 4.0, 1.0 / 4.0};
        QTest::newRow("Jaccard binary") << static_cast<int>(CorrelationType::Jaccard) << true <<
            QList<double>{3.0 / 4.0, 1.0 / 4.0, 2.0 / 4.0};
        QTest::newRow("SMC") << static_cast<int>(CorrelationType::SMC) << false <<
            QList<double>{3.0 / 5.0, 2.0 / 5.0, 2.0 / 5.0};
        QTest::newRow("SMC binary") << static_cast<int>(CorrelationType::SMC) << true <<
            QList<double>{4.0 / 5.0, 2.0 / 5.0, 3.0 / 5.0};
    }

    void discreteCorrelation()
    {
        QFETCH(const int, type);
        QFETCH(const bool, treatAsBinary);
        QFETCH(const QList<double>, expected);

        const QList<QStringList> rows =
        {
            {u"a"_s, u"b"_s, u""_s, u"c"_s, u"0"_s},
            {u"a"_s, u"c"_s, u""_s, u"c"_s, u"x"_s},
            {u""_s,  u"b"_s, u""_s, u""_s,  u"x"_s},
        };

        auto correlation = DiscreteCorrelation::create(static_cast<CorrelationType>(type),
            CorrelationFilterType::Threshold);
        QVERIFY(correlation != nullptr);

        auto parameters = allPairsParameters();
        parameters.insert(u"treatAsBinary"_s, treatAsBinary);

        DiscreteDataVectors vectors;
        for(int i = 0; const auto& row : rows)
            vectors.emplace_back(std::vector<QString>{row.begin(), row.end()}, NodeId(i++));

        auto correlations = correlationsOf(correlation->edgeList(vectors, parameters));

        const QList<std::pair<int, int>> pairs = {{0, 1}, {0, 2}, {1, 2}};
        for(int i = 0; const auto& pair : pairs)
        {
            QVERIFY(correlations.contains(pair));
            const auto actual = correlations.at(pair);
            QVERIFY2(fuzzyEqual(actual, expected.at(i)), qPrintable(u"%1-%2: %3 != %4"_s
                .arg(pair.first).arg(pair.second).arg(actual).arg(expected.at(i))));
            i++;
        }
    }

    void spearmanRankTies()
    {
        // Independently computed with numpy, giving tied values their mean rank
        const Rows rows =
        {
            {1.0, 2.0, 2.0, 3.0, 5.0},
            {4.0, 4.0, 1.0, 2.0, 2.0},
            {1.0, 1.0, 1.0, 2.0, 3.0},
        };

        auto correlation = ContinuousCorrelation::create(CorrelationType::SpearmanRank,
            CorrelationFilterType::Threshold);

        const auto vectors = dataVectors<ContinuousDataVectors>(rows);
        auto correlations = correlationsOf(correlation->edgeList(vectors, allPairsParameters()));

        QVERIFY(fuzzyEqual(correlations[{0, 1}], -0.459627360));
        QVERIFY(fuzzyEqual(correlations[{0, 2}], 0.917662935));
        QVERIFY(fuzzyEqual(correlations[{1, 2}], -0.294627825));
    }

    void threshold_data()
    {
        QTest::addColumn<int>("polarity");
        QTest::addColumn<double>("threshold");
        QTest::addColumn<QStringList>("expected");

        // See continuousCorrelation_data for the Pearson values
        QTest::newRow("positive") << static_cast<int>(CorrelationPolarity::Positive) << 0.75 <<
            QStringList{u"0-1"_s, u"1-3"_s};
        QTest::newRow("negative") << static_cast<int>(CorrelationPolarity::Negative) << 0.75 <<
            QStringList{u"0-2"_s, u"1-2"_s};
        QTest::newRow("both") << static_cast<int>(CorrelationPolarity::Both) << 0.75 <<
            QStringList{u"0-1"_s, u"0-2"_s, u"1-2"_s, u"1-3"_s};
        QTest::newRow("none") << static_cast<int>(CorrelationPolarity::Positive) << 0.9 <<
            QStringList{};
    }

    void threshold()
    {
        QFETCH(const int, polarity);
        QFETCH(const double, threshold);
        QFETCH(const QStringList, expected);

        auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson,
            CorrelationFilterType::Threshold);

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        const auto parameters = thresholdParameters(threshold, static_cast<CorrelationPolarity>(polarity));

        QCOMPARE(pairsOf(correlation->edgeList(vectors, parameters)), expected);
    }

    void knnProtoGraph_data()
    {
        QTest::addColumn<int>("k");
        QTest::addColumn<int>("polarity");
        QTest::addColumn<QStringList>("correlations");
        QTest::addColumn<QStringList>("expected");

        // Correlations are added in the order given; an edge is retained if
        // it is amongst the k strongest correlations of either of its nodes
        QTest::newRow("strongest") << 1 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"0-1:0.9"_s, u"0-2:0.5"_s, u"1-2:0.6"_s, u"0-3:0.1"_s, u"1-3:0.2"_s, u"2-3:0.95"_s} <<
            QStringList{u"0-1"_s, u"2-3"_s};
        QTest::newRow("below threshold") << 1 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"0-1:0.9"_s, u"0-2:-0.5"_s, u"1-2:-0.6"_s} <<
            QStringList{u"0-1"_s};
        QTest::newRow("weaker first") << 2 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"0-1:0.9"_s, u"0-2:0.5"_s, u"0-3:0.7"_s, u"0-4:0.1"_s,
                u"1-2:0.11"_s, u"1-3:0.12"_s, u"1-4:0.13"_s,
                u"2-3:0.95"_s, u"2-4:0.96"_s, u"3-4:0.97"_s} <<
            QStringList{u"0-1"_s, u"0-3"_s, u"1-4"_s, u"2-3"_s, u"2-4"_s, u"3-4"_s};
        QTest::newRow("one sided") << 1 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"0-1:0.9"_s, u"0-2:0.5"_s, u"0-3:0.7"_s, u"1-2:0.6"_s, u"1-3:0.2"_s, u"2-3:0.3"_s} <<
            QStringList{u"0-1"_s, u"0-3"_s, u"1-2"_s};
        QTest::newRow("negative") << 1 << static_cast<int>(CorrelationPolarity::Negative) <<
            QStringList{u"0-1:-0.9"_s, u"0-2:-0.2"_s, u"0-3:-0.5"_s,
                u"1-2:0.5"_s, u"1-3:0.5"_s, u"2-3:-0.95"_s} <<
            QStringList{u"0-1"_s, u"2-3"_s};
        QTest::newRow("both") << 1 << static_cast<int>(CorrelationPolarity::Both) <<
            QStringList{u"0-1:0.5"_s, u"0-2:-0.9"_s, u"0-3:0.1"_s,
                u"1-2:0.1"_s, u"1-3:0.8"_s, u"2-3:0.1"_s} <<
            QStringList{u"0-2"_s, u"1-3"_s};

        // 0 has no correlations of its own, only correlations added to the others
        QTest::newRow("first without correlations") << 1 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"1-2:0.9"_s, u"3-4:0.8"_s} <<
            QStringList{u"1-2"_s, u"3-4"_s};

        // 3 is as strongly correlated with 0 as with 1; whichever order they're added
        // in, which varies as correlations are calculated in parallel, the earlier is kept
        QTest::newRow("tie, earlier first") << 1 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"0-1:0.9"_s, u"0-3:0.8"_s, u"1-3:0.8"_s} <<
            QStringList{u"0-1"_s, u"0-3"_s};
        QTest::newRow("tie, later first") << 1 << static_cast<int>(CorrelationPolarity::Positive) <<
            QStringList{u"0-1:0.9"_s, u"1-3:0.8"_s, u"0-3:0.8"_s} <<
            QStringList{u"0-1"_s, u"0-3"_s};
    }

    void knnProtoGraph()
    {
        QFETCH(const int, k);
        QFETCH(const int, polarity);
        QFETCH(const QStringList, correlations);
        QFETCH(const QStringList, expected);

        // The vectors' contents are irrelevant; only their identities are used
        const auto vectors = dataVectors<ContinuousDataVectors>(Rows(5, {0.0}));

        auto parameters = thresholdParameters(0.0, static_cast<CorrelationPolarity>(polarity));
        parameters.insert(u"maximumK"_s, k);

        KnnProtoGraph<ContinuousDataVectors> protoGraph(vectors, parameters);

        for(const auto& correlation : correlations)
        {
            const auto pairAndR = correlation.split(u':');
            const auto pair = pairAndR.at(0).split(u'-');
            protoGraph.add(vectors.cbegin() + pair.at(0).toInt(),
                vectors.cbegin() + pair.at(1).toInt(), pairAndR.at(1).toDouble());
        }

        QStringList actual;
        actual.reserve(expected.size());
        for(const auto& relation : protoGraph)
        {
            const auto a = static_cast<int>(relation._a - vectors.cbegin());
            const auto b = static_cast<int>(relation._b - vectors.cbegin());
            actual.append(u"%1-%2"_s.arg(std::min(a, b)).arg(std::max(a, b)));
        }

        actual.sort();
        QCOMPARE(actual, expected);
    }

    void knnCorrelation()
    {
        auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson,
            CorrelationFilterType::Knn);

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        auto parameters = thresholdParameters(0.0, CorrelationPolarity::Positive);
        parameters.insert(u"maximumK"_s, 1);

        // 2 has no positive correlations; 3 is most strongly correlated with 1
        QCOMPARE(pairsOf(correlation->edgeList(vectors, parameters)), (QStringList{u"0-1"_s, u"1-3"_s}));
    }

    // With k as big as it can be, and nothing filtered by polarity or
    // threshold, k-NN keeps every pair, so gives the same as a threshold of 0
    void knnAllNeighbours_data()
    {
        addCorrelationTypeRows();
    }

    void knnAllNeighbours()
    {
        QFETCH(const int, type);
        QFETCH(const bool, treatAsBinary);
        const auto correlationType = static_cast<CorrelationType>(type);

        auto parameters = allPairsParameters();
        parameters.insert(u"maximumK"_s, static_cast<int>(continuousRows.size()) - 1);
        parameters.insert(u"treatAsBinary"_s, treatAsBinary);

        const auto compare = [&](const auto& threshold, const auto& knn, const auto& vectors)
        {
            QVERIFY(threshold != nullptr);
            QVERIFY(knn != nullptr);

            const auto expected = correlationsOf(threshold->edgeList(vectors, parameters));
            const auto actual = correlationsOf(knn->edgeList(vectors, parameters));
            QCOMPARE(actual, expected);

            // The matrices have the same values
            for(const auto& matrix : {knn->matrix(vectors, parameters), threshold->matrix(vectors, parameters)})
            {
                QCOMPARE(matrix.size(), vectors.size());
                for(const auto& [pair, r] : expected)
                {
                    QCOMPARE(matrix.valueAt(static_cast<size_t>(pair.first), static_cast<size_t>(pair.second)), r);
                    QCOMPARE(matrix.valueAt(static_cast<size_t>(pair.second), static_cast<size_t>(pair.first)), r);
                }
            }

            QCOMPARE(knn->name(), threshold->name());
            QCOMPARE(knn->attributeName(), threshold->attributeName());
        };

        if(correlationType == CorrelationType::Jaccard || correlationType == CorrelationType::SMC)
        {
            const QList<QStringList> rows =
            {
                {u"a"_s, u"b"_s, u""_s, u"c"_s, u"0"_s},
                {u"a"_s, u"c"_s, u""_s, u"c"_s, u"x"_s},
                {u""_s,  u"b"_s, u""_s, u""_s,  u"x"_s},
                {u"a"_s, u"b"_s, u"d"_s, u""_s,  u"x"_s},
            };

            DiscreteDataVectors vectors;
            for(int i = 0; const auto& row : rows)
                vectors.emplace_back(std::vector<QString>{row.begin(), row.end()}, NodeId(i++));

            compare(DiscreteCorrelation::create(correlationType, CorrelationFilterType::Threshold),
                DiscreteCorrelation::create(correlationType, CorrelationFilterType::Knn), vectors);
        }
        else
        {
            const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);

            compare(ContinuousCorrelation::create(correlationType, CorrelationFilterType::Threshold),
                ContinuousCorrelation::create(correlationType, CorrelationFilterType::Knn), vectors);
        }
    }

    void discreteKnn()
    {
        const QList<QStringList> rows =
        {
            {u"a"_s, u"b"_s, u"c"_s, u"d"_s},
            {u"a"_s, u"b"_s, u"c"_s, u"x"_s},
            {u"a"_s, u"y"_s, u"z"_s, u"w"_s},
            {u"q"_s, u"y"_s, u"z"_s, u"w"_s},
        };

        DiscreteDataVectors vectors;
        for(int i = 0; const auto& row : rows)
            vectors.emplace_back(std::vector<QString>{row.begin(), row.end()}, NodeId(i++));

        auto parameters = allPairsParameters();
        parameters.insert(u"maximumK"_s, 1);

        // Each row's most similar row
        auto correlation = DiscreteCorrelation::create(CorrelationType::Jaccard, CorrelationFilterType::Knn);
        QCOMPARE(pairsOf(correlation->edgeList(vectors, parameters)), (QStringList{u"0-1"_s, u"2-3"_s}));
    }

    void manyVectors_data()
    {
        addCorrelationTypeRows();
    }

    void manyVectors()
    {
        QFETCH(const int, type);
        QFETCH(const bool, treatAsBinary);
        auto correlationType = static_cast<CorrelationType>(type);

        auto parameters = allPairsParameters();
        parameters.insert(u"treatAsBinary"_s, treatAsBinary);

        EdgeList edges;
        std::function<double(int, int)> expected;

        const auto rows = randomRows(numManyVectors);
        const auto discreteRows = randomDiscreteRows(numManyVectors);

        if(correlationType == CorrelationType::Jaccard || correlationType == CorrelationType::SMC)
        {
            DiscreteDataVectors vectors;
            for(int i = 0; const auto& row : discreteRows)
                vectors.emplace_back(std::vector<QString>{row.begin(), row.end()}, NodeId(i++));

            edges = DiscreteCorrelation::create(correlationType, CorrelationFilterType::Threshold)->
                edgeList(vectors, parameters);
            expected = [&](int a, int b)
            {
                return referenceCorrelation(correlationType, treatAsBinary, discreteRows.at(a), discreteRows.at(b));
            };
        }
        else
        {
            const auto vectors = dataVectors<ContinuousDataVectors>(rows);

            edges = ContinuousCorrelation::create(correlationType, CorrelationFilterType::Threshold)->
                edgeList(vectors, parameters);
            expected = [&](int a, int b) { return referenceCorrelation(correlationType, rows.at(a), rows.at(b)); };
        }

        // Ordered by the first vector of each pair, then the second
        QVERIFY(std::ranges::is_sorted(edges, {}, [](const auto& edge)
            { return std::pair{static_cast<int>(edge._source), static_cast<int>(edge._target)}; }));

        const auto correlations = correlationsOf(edges);
        QCOMPARE(correlations.size(), static_cast<size_t>((numManyVectors * (numManyVectors - 1)) / 2));

        for(const auto& [pair, actual] : correlations)
        {
            const auto r = expected(pair.first, pair.second);
            QVERIFY2(fuzzyEqual(actual, r), qPrintable(u"%1-%2: %3 != %4"_s
                .arg(pair.first).arg(pair.second).arg(actual).arg(r)));
        }
    }

    // Many vectors fill their k nearest neighbours concurrently
    void manyVectorsKnn()
    {
        const int numVectors = 300;
        const size_t k = 3;

        const auto rows = randomRows(numVectors);

        // Each vector's k strongest correlations, ties going to the earlier vector
        std::set<std::pair<int, int>> expectedPairs;
        for(int a = 0; a < numVectors; a++)
        {
            std::vector<std::pair<double, int>> strengths;
            for(int b = 0; b < numVectors; b++)
            {
                if(b != a)
                    strengths.emplace_back(-std::abs(referenceCorrelation(CorrelationType::Pearson, rows.at(a), rows.at(b))), b);
            }

            std::ranges::sort(strengths);
            for(size_t i = 0; i < k; i++)
            {
                const auto b = strengths.at(i).second;
                expectedPairs.insert({std::min(a, b), std::max(a, b)});
            }
        }

        QStringList expected;
        expected.reserve(static_cast<qsizetype>(expectedPairs.size()));
        for(const auto& [a, b] : expectedPairs)
            expected.append(u"%1-%2"_s.arg(a).arg(b));

        const auto vectors = dataVectors<ContinuousDataVectors>(rows);
        auto parameters = allPairsParameters();
        parameters.insert(u"maximumK"_s, static_cast<int>(k));

        auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson, CorrelationFilterType::Knn);

        for(int i = 0; i < 10; i++)
            QCOMPARE(pairsOf(correlation->edgeList(vectors, parameters)), expected);
    }

    void matrix()
    {
        auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson,
            CorrelationFilterType::Threshold);

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        const auto matrix = correlation->matrix(vectors, thresholdParameters(0.75, CorrelationPolarity::Positive));

        // Pairs that don't pass the filter are left as 0; the diagonal is 1
        QCOMPARE(matrix.size(), 4u);
        QVERIFY(fuzzyEqual(matrix.valueAt(0, 1), 0.799502686));
        QVERIFY(fuzzyEqual(matrix.valueAt(3, 1), 0.767814038));
        QCOMPARE(matrix.valueAt(0, 2), 0.0);
        QCOMPARE(matrix.valueAt(2, 2), 1.0);
    }

    void euclideanDistance()
    {
        auto correlation = ContinuousCorrelation::createEuclideanDistance();

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        const auto matrix = correlation->matrix(vectors, {});
        auto edges = correlationsOf(correlation->edgeList(vectors, allPairsParameters()));

        // Independently computed with numpy
        const QList<double> expected{3.5, 6.103277808, 6.873863542, 6.819090848, 5.958187643, 10.793516572};
        for(int i = 0, a = 0; a < continuousRows.size(); a++)
        {
            for(int b = a + 1; b < continuousRows.size(); b++)
            {
                const auto actual = matrix.valueAt(static_cast<size_t>(a), static_cast<size_t>(b));
                QVERIFY2(fuzzyEqual(actual, expected.at(i)), qPrintable(u"%1-%2: %3 != %4"_s
                    .arg(a).arg(b).arg(actual).arg(expected.at(i))));

                // The edge list has the same distances
                QVERIFY(edges.contains({a, b}));
                QCOMPARE(edges.at({a, b}), actual);
                i++;
            }
        }
    }

    void nonFiniteCorrelations()
    {
        // A constant vector has no Pearson correlation with anything
        const Rows rows =
        {
            {1.0, 2.0, 3.0},
            {2.0, 2.0, 2.0},
            {3.0, 1.0, 2.0},
        };

        auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson,
            CorrelationFilterType::Threshold);

        const auto vectors = dataVectors<ContinuousDataVectors>(rows);
        QCOMPARE(pairsOf(correlation->edgeList(vectors, allPairsParameters())), QStringList{u"0-2"_s});
    }

    void noVectors()
    {
        for(const auto filterType : {CorrelationFilterType::Threshold, CorrelationFilterType::Knn})
        {
            auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson, filterType);
            QVERIFY(correlation->edgeList({}, allPairsParameters()).empty());
            QCOMPARE(correlation->matrix({}, allPairsParameters()).size(), 0u);

            auto discrete = DiscreteCorrelation::create(CorrelationType::Jaccard, filterType);
            QVERIFY(discrete->edgeList({}, allPairsParameters()).empty());
            QCOMPARE(discrete->matrix({}, allPairsParameters()).size(), 0u);
        }
    }

    void cancellation()
    {
        Cancellable cancellable;
        cancellable.cancel();

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        auto parameters = allPairsParameters();
        parameters.insert(u"maximumK"_s, 1);

        for(const auto filterType : {CorrelationFilterType::Threshold, CorrelationFilterType::Knn})
        {
            auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson, filterType);
            QVERIFY(correlation->edgeList(vectors, parameters, &cancellable).empty());
            QCOMPARE(correlation->matrix(vectors, parameters, &cancellable).size(), 0u);
        }

        DiscreteDataVectors discreteVectors;
        discreteVectors.emplace_back(std::vector<QString>{u"a"_s, u"b"_s}, NodeId(0));
        discreteVectors.emplace_back(std::vector<QString>{u"a"_s, u"c"_s}, NodeId(1));

        auto discrete = DiscreteCorrelation::create(CorrelationType::Jaccard, CorrelationFilterType::Threshold);
        QVERIFY(!discrete->edgeList(discreteVectors, allPairsParameters()).empty());
        QVERIFY(discrete->edgeList(discreteVectors, allPairsParameters(), &cancellable).empty());
    }

    void progress()
    {
        Progressable progressable;
        std::vector<int> progress;
        std::mutex mutex;
        progressable.setProgressFn([&](int percent)
        {
            const std::unique_lock<std::mutex> lock(mutex);
            progress.push_back(percent);
        });

        auto correlation = ContinuousCorrelation::create(CorrelationType::Pearson,
            CorrelationFilterType::Threshold);

        const auto vectors = dataVectors<ContinuousDataVectors>(continuousRows);
        correlation->edgeList(vectors, allPairsParameters(), nullptr, &progressable);

        // Indeterminate to begin with and at the end, and reaching 100 in between
        QVERIFY(progress.size() >= 3);
        QCOMPARE(progress.front(), -1);
        QCOMPARE(progress.back(), -1);
        QVERIFY(std::ranges::find(progress, 100) != progress.end());
        QVERIFY(std::ranges::all_of(progress, [](int p) { return p >= -1 && p <= 100; }));
    }

    void scaleValue_data()
    {
        QTest::addColumn<int>("scalingType");
        QTest::addColumn<double>("value");
        QTest::addColumn<double>("expected");

        QTest::newRow("None") << static_cast<int>(ScalingType::None) << 5.0 << 5.0;
        QTest::newRow("Log2") << static_cast<int>(ScalingType::Log2) << 8.0 << 3.0;
        QTest::newRow("Log10") << static_cast<int>(ScalingType::Log10) << 100.0 << 2.0;
        QTest::newRow("AntiLog2") << static_cast<int>(ScalingType::AntiLog2) << 3.0 << 8.0;
        QTest::newRow("AntiLog10") << static_cast<int>(ScalingType::AntiLog10) << 2.0 << 100.0;
        QTest::newRow("ArcSin") << static_cast<int>(ScalingType::ArcSin) << 1.0 << std::numbers::pi / 2.0;
    }

    void scaleValue()
    {
        QFETCH(const int, scalingType);
        QFETCH(const double, value);
        QFETCH(const double, expected);

        QVERIFY(fuzzyEqual(CorrelationFileParser::scaleValue(static_cast<ScalingType>(scalingType), value), expected));
    }

    void logScalingZero()
    {
        const std::vector<double> data = {0.0, 4.0, 2.0, -1.0};

        // Half the smallest positive value is added to each value, so that zero can be log scaled
        const auto epsilon = CorrelationFileParser::epsilonFor(data);
        QCOMPARE(epsilon, 1.0);
        QCOMPARE(CorrelationFileParser::scaleValue(ScalingType::Log2, 0.0, epsilon), 0.0);

        QCOMPARE(CorrelationFileParser::epsilonFor({}), std::nextafter(0.0, 1.0));
    }

    void logScalingNoPositiveValues()
    {
        // Rather than one so large that it swamps the values
        const auto epsilon = CorrelationFileParser::epsilonFor({0.0, -1.0});
        QCOMPARE(epsilon, std::nextafter(0.0, 1.0));
        QVERIFY(CorrelationFileParser::scaleValue(ScalingType::Log2, 0.0, epsilon) < -1000.0);
    }

    void clipValues_data()
    {
        QTest::addColumn<int>("clippingType");
        QTest::addColumn<double>("clippingValue");
        QTest::addColumn<QList<double>>("expected");

        // Rows of 5 values: 1, 2, 3, 4, 100 and 50, 40, 30, 20, 10
        QTest::newRow("None") << static_cast<int>(ClippingType::None) << 4.0 <<
            QList<double>{1.0, 2.0, 3.0, 4.0, 100.0, 50.0, 40.0, 30.0, 20.0, 10.0};
        QTest::newRow("Constant") << static_cast<int>(ClippingType::Constant) << 35.0 <<
            QList<double>{1.0, 2.0, 3.0, 4.0, 35.0, 35.0, 35.0, 30.0, 20.0, 10.0};

        // Per row, values above the given percentile are replaced by the value at it
        QTest::newRow("Winsorization") << static_cast<int>(ClippingType::Winsorization) << 75.0 <<
            QList<double>{1.0, 2.0, 3.0, 4.0, 4.0, 40.0, 40.0, 30.0, 20.0, 10.0};
        QTest::newRow("Winsorization 100") << static_cast<int>(ClippingType::Winsorization) << 100.0 <<
            QList<double>{1.0, 2.0, 3.0, 4.0, 100.0, 50.0, 40.0, 30.0, 20.0, 10.0};
    }

    void clipValues()
    {
        QFETCH(const int, clippingType);
        QFETCH(const double, clippingValue);
        QFETCH(const QList<double>, expected);

        std::vector<double> data = {1.0, 2.0, 3.0, 4.0, 100.0, 50.0, 40.0, 30.0, 20.0, 10.0};
        CorrelationFileParser::clipValues(static_cast<ClippingType>(clippingType), clippingValue, 5, data);

        QCOMPARE(QList<double>(data.begin(), data.end()), expected);
    }

    void imputeValue_data()
    {
        QTest::addColumn<int>("missingDataType");
        QTest::addColumn<int>("column");
        QTest::addColumn<int>("row");
        QTest::addColumn<double>("expected");

        // See imputeValue for the data
        QTest::newRow("Constant") << static_cast<int>(MissingDataType::Constant) << 2 << 1 << 9.0;

        QTest::newRow("Column average") << static_cast<int>(MissingDataType::ColumnAverage) << 1 << 2 << 4.0;
        QTest::newRow("Column average 2") << static_cast<int>(MissingDataType::ColumnAverage) << 4 << 4 << 3.25;

        QTest::newRow("Interpolation") << static_cast<int>(MissingDataType::RowInterpolation) << 2 << 1 << 3.0;
        QTest::newRow("Interpolation 2") << static_cast<int>(MissingDataType::RowInterpolation) << 3 << 1 << 5.0;
        QTest::newRow("Interpolation right only") << static_cast<int>(MissingDataType::RowInterpolation) << 1 << 2 << 4.0;
        QTest::newRow("Interpolation left only") << static_cast<int>(MissingDataType::RowInterpolation) << 4 << 4 << 7.0;
        QTest::newRow("Interpolation nothing on the row") << static_cast<int>(MissingDataType::RowInterpolation) << 2 << 6 << 0.0;
    }

    void imputeValue()
    {
        QFETCH(const int, missingDataType);
        QFETCH(const int, column);
        QFETCH(const int, row);
        QFETCH(const double, expected);

        const QList<QStringList> rows =
        {
            {u"Name"_s, u"S1"_s, u"S2"_s, u"S3"_s, u"S4"_s},
            {u"a"_s,    u"1"_s,  u""_s,   u""_s,   u"7"_s},
            {u"b"_s,    u""_s,   u"4"_s,  u"8"_s,  u"2"_s},
            {u"c"_s,    u"5"_s,  u"6"_s,  u""_s,   u"1"_s},
            {u"d"_s,    u"7"_s,  u""_s,   u""_s,   u""_s},
            {u"e"_s,    u"3"_s,  u"3"_s,  u"3"_s,  u"3"_s},
            {u"f"_s,    u""_s,   u""_s,   u""_s,   u""_s},
        };

        TabularData tabularData;
        for(size_t r = 0; const auto& rowValues : rows)
        {
            for(size_t c = 0; const auto& value : rowValues)
                tabularData.setValueAt(c++, r, value);

            r++;
        }

        // The data is 4 columns by 6 rows
        const QRect dataRect(1, 1, 4, 6);
        QVERIFY(tabularData.valueAt(static_cast<size_t>(column), static_cast<size_t>(row)).isEmpty());

        const auto actual = CorrelationFileParser::imputeValue(static_cast<MissingDataType>(missingDataType), 9.0,
            tabularData, dataRect, static_cast<size_t>(column), static_cast<size_t>(row));
        QVERIFY2(fuzzyEqual(actual, expected), qPrintable(u"%1 != %2"_s.arg(actual).arg(expected)));
    }

    void normalise_data()
    {
        QTest::addColumn<QString>("normaliser");
        QTest::addColumn<Rows>("input");
        QTest::addColumn<Rows>("expected");

        // Normalisation is per column; independently computed with numpy
        const Rows input = {{1.0, 10.0, 0.0}, {2.0, 20.0, 0.0}, {3.0, 40.0, 0.0}, {6.0, 30.0, 0.0}};

        QTest::newRow("MinMax") << u"MinMax"_s << input << Rows
        {
            {0.0, 0.0, 0.0}, {0.2, 0.333333333, 0.0}, {0.4, 1.0, 0.0}, {1.0, 0.666666667, 0.0}
        };

        QTest::newRow("Mean") << u"Mean"_s << input << Rows
        {
            {-0.4, -0.5, 0.0}, {-0.2, -0.166666667, 0.0}, {0.0, 0.5, 0.0}, {0.6, 0.166666667, 0.0}
        };

        QTest::newRow("Standardisation") << u"Standardisation"_s << input << Rows
        {
            {-1.06904497, -1.34164079, 0.0}, {-0.534522484, -0.447213595, 0.0},
            {0.0, 1.34164079, 0.0}, {1.60356745, 0.447213595, 0.0}
        };

        QTest::newRow("UnitScaling") << u"UnitScaling"_s << input << Rows
        {
            {0.141421356, 0.182574186, 0.0}, {0.282842712, 0.365148372, 0.0},
            {0.424264069, 0.730296743, 0.0}, {0.848528137, 0.547722558, 0.0}
        };

        QTest::newRow("Softmax") << u"Softmax"_s << input << Rows
        {
            {0.00626878689, 9.35719813e-14, 0.25}, {0.0170403295, 2.06106005e-09, 0.25},
            {0.046320418, 0.9999546, 0.25}, {0.930370466, 4.53978686e-05, 0.25}
        };

        QTest::newRow("Quantile") << u"Quantile"_s <<
            Rows{{5.0, 4.0, 3.0}, {2.0, 1.0, 4.0}, {3.0, 4.5, 6.0}, {4.0, 2.0, 8.0}} << Rows
        {
            {5.83333333, 4.66666667, 2.0}, {2.0, 2.0, 3.0},
            {3.0, 5.83333333, 4.66666667}, {4.66666667, 3.0, 5.83333333}
        };

        // Tied values are given the mean of the values for the ranks they span
        QTest::newRow("Quantile ties") << u"Quantile"_s <<
            Rows{{0.0, 4.0, 3.0}, {0.0, 1.0, 4.0}, {0.0, 4.0, 6.0}, {5.0, 2.0, 8.0}} << Rows
        {
            {2.22222222, 4.5, 1.33333333}, {2.22222222, 1.33333333, 2.0},
            {2.22222222, 4.5, 3.33333333}, {5.66666667, 2.0, 5.66666667}
        };

        for(const auto* normaliser : {"MinMax", "Mean", "Standardisation", "UnitScaling", "Quantile", "Softmax"})
            QTest::addRow("%s empty", normaliser) << QString::fromLatin1(normaliser) << Rows{} << Rows{};
    }

    void normalise()
    {
        QFETCH(const QString, normaliser);
        QFETCH(const Rows, input);
        QFETCH(const Rows, expected);

        // Using the normaliser directly, and as the loader does when given the normalisation type
        auto vectors = dataVectors<ContinuousDataVectors>(input);
        QVERIFY(createNormaliser(normaliser)->process(vectors));
        compareValues(vectors, expected);

        vectors = dataVectors<ContinuousDataVectors>(input);
        QVERIFY(CorrelationFileParser::normalise(normaliseTypeFor(normaliser), vectors));
        compareValues(vectors, expected);
    }

    void noNormalisation()
    {
        const Rows input = {{1.0, 10.0}, {2.0, 20.0}};

        auto vectors = dataVectors<ContinuousDataVectors>(input);
        QVERIFY(CorrelationFileParser::normalise(NormaliseType::None, vectors));
        compareValues(vectors, input);
    }

private:
    static void compareValues(const ContinuousDataVectors& vectors, const Rows& expected)
    {
        QCOMPARE(vectors.size(), static_cast<size_t>(expected.size()));

        for(size_t row = 0; row < vectors.size(); row++)
        {
            const auto& expectedRow = expected.at(static_cast<qsizetype>(row));

            for(size_t column = 0; column < vectors.at(row).size(); column++)
            {
                const auto actual = vectors.at(row).valueAt(column);
                const auto expectedValue = expectedRow.at(static_cast<qsizetype>(column));

                QVERIFY2(fuzzyEqual(actual, expectedValue), qPrintable(u"[%1][%2]: %3 != %4"_s
                    .arg(row).arg(column).arg(actual).arg(expectedValue)));
            }
        }
    }
};
} // namespace

QTEST_GUILESS_MAIN(TestCorrelation)
#include "tst_correlation.moc"
