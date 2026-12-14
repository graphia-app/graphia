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

#include "correlation.h"

#include "correlationdatavector.h"
#include "correlationtype.h"
#include "knnprotograph.h"

#include "shared/utils/cancellable.h"
#include "shared/utils/noinline.h"
#include "shared/utils/progressable.h"
#include "shared/utils/redirects.h"

#include "shared/graph/covariancematrix.h"
#include "shared/graph/edgelist.h"

#include <QObject>
#include <QString>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <ranges>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace Qt::Literals::StringLiterals;

namespace
{
template<typename DataVectors>
class ThresholdFilter
{
private:
    CorrelationPolarity _polarity = CorrelationPolarity::Positive;
    double _threshold = 0.0;

public:
    ThresholdFilter(const DataVectors&, const QVariantMap& parameters)
    {
        _threshold = parameters[u"minimumThreshold"_s].toDouble();
        _polarity = normaliseQmlEnum<CorrelationPolarity>(parameters[u"correlationPolarity"_s].toInt());
    }

    using Results = CorrelationVector<DataVectors>;

    void add(Results* results,
        DataVectors::const_iterator a,
        DataVectors::const_iterator b,
        double r)
    {
        if(correlationExceedsThreshold(_polarity, r, _threshold))
            results->push_back({a, b, r});
    }
};

template<typename DataVectors>
class KnnFilter
{
private:
    KnnProtoGraph<DataVectors> _protoGraph;

public:
    KnnFilter(const DataVectors& vectors, const QVariantMap& parameters) :
        _protoGraph(vectors, parameters)
    {}

    using Results = std::monostate;

    void add(Results*,
        DataVectors::const_iterator a,
        DataVectors::const_iterator b,
        double r)
    {
        _protoGraph.add(a, b, r);
    }

    KnnProtoGraph<DataVectors>&& results() { return std::move(_protoGraph); }
};
} // namespace

template<typename DataVectors, typename FilterMethod, typename Correlate>
static auto correlateVectorPairs(ThreadPool& threadPool, const DataVectors& vectors,
    FilterMethod& filterMethod, const Cancellable* cancellable, Progressable* progressable,
    const Correlate& correlate)
{
    struct VectorBlock
    {
        size_t _first = 0;
        size_t _last = 0;
        uint64_t _cost = 0;

        size_t size() const { return _last - _first; }
        uint64_t computeCostHint() const { return _cost; }
    };

    using Value = std::ranges::range_value_t<std::ranges::range_value_t<DataVectors>>;
    const size_t bytesPerVector = std::max<size_t>(vectors.empty() ? 1 :
        vectors.front().size() * sizeof(Value), 1);
    const size_t cacheBudgetBytes = 128uz * 1024;
    const size_t maxBlockSize = 64;

    // Small enough that a block's vectors stay in the cache
    const size_t blockSize = std::clamp<size_t>(
        cacheBudgetBytes / bytesPerVector, 1, maxBlockSize);

    std::vector<VectorBlock> blocks;
    for(size_t first = 0; first < vectors.size(); first += blockSize)
    {
        const size_t last = std::min(first + blockSize, vectors.size());
        const size_t size = last - first;
        const uint64_t cost = (size * (vectors.size() - first)) - (size * (size - 1) / 2);

        blocks.push_back({._first = first, ._last = last, ._cost = cost});
    }

    const auto totalCost = std::accumulate(blocks.begin(), blocks.end(), uint64_t{0},
        [](uint64_t sum, const auto& block) { return sum + block.computeCostHint(); });

    std::atomic<uint64_t> cost(0);

    return threadPool.parallel_for(blocks.begin(), blocks.end(),
    [&](const VectorBlock& block)
    {
        using Results = FilterMethod::Results;
        Results blockResults;
        std::vector<Results> resultsPerVector(block.size());

        for(size_t bIndex = block._first + 1; bIndex < vectors.size(); bIndex++)
        {
            if(cancellable != nullptr && cancellable->cancelled())
                return blockResults;

            const auto vectorBIt = vectors.begin() + static_cast<std::ptrdiff_t>(bIndex);

            for(size_t aIndex = block._first; aIndex < std::min(block._last, bIndex); aIndex++)
            {
                const double r = correlate(aIndex, bIndex);

                if(!std::isfinite(r))
                    continue;

                const auto vectorAIt = vectors.begin() + static_cast<std::ptrdiff_t>(aIndex);
                auto* results = &resultsPerVector.at(aIndex - block._first);

                filterMethod.add(results, vectorAIt, vectorBIt, r);
            }
        }

        if constexpr(std::ranges::range<Results>)
        {
            for(const auto& results : resultsPerVector)
                blockResults.insert(blockResults.end(), results.begin(), results.end());
        }

        cost += block.computeCostHint();

        if(progressable != nullptr)
            progressable->setProgress(static_cast<int>((cost * 100) / totalCost));

        return blockResults;
    });
}

namespace
{
struct RequiresRanking {};

struct Product
{
    static double of(double a, double b) { return a * b; }
};

struct SquaredDifference
{
    static double of(double a, double b)
    {
        const double difference = a - b;
        return difference * difference;
    }
};
} // namespace

// Several partial sums, so that the additions are independent and can be vectorised
template<typename Term>
NOINLINE static double sumOf(const ContinuousDataVector& vectorA, const ContinuousDataVector& vectorB)
{
    const size_t numSums = 8;
    const size_t size = vectorA.size();
    const double* __restrict a = vectorA.data().data();
    const double* __restrict b = vectorB.data().data();
    size_t i = 0;
    std::array<double, numSums> sums{};

    for(; i + numSums <= size; i += numSums)
    {
        for(size_t j = 0; j < numSums; j++)
            sums[j] += Term::of(a[i + j], b[i + j]); // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
    }

    double remainder = 0.0;
    for(; i < size; i++)
        remainder += Term::of(a[i], b[i]);

    return remainder + (
        ((sums.at(0) + sums.at(2)) + (sums.at(4) + sums.at(6))) +
        ((sums.at(1) + sums.at(3)) + (sums.at(5) + sums.at(7))));
}

namespace
{
template<typename Algorithm, template<typename> class FilterMethod>
class CovarianceCorrelation : public ContinuousCorrelation
{
private:
    auto process(const ContinuousDataVectors& vectors, const QVariantMap& parameters,
        const Cancellable* cancellable = nullptr, Progressable* progressable = nullptr) const
    {
        size_t size = vectors.front().size();

        if(progressable != nullptr)
            progressable->setProgress(-1);

        if constexpr(std::is_base_of_v<RequiresRanking, Algorithm>)
        {
            for(const auto& vector : vectors)
                vector.generateRanking();
        }

        Algorithm algorithm;

        if constexpr(requires { algorithm.preprocess(0, {}); })
            algorithm.preprocess(size, vectors);

        using FM = FilterMethod<ContinuousDataVectors>;
        FM filterMethod(vectors, parameters);

        auto results = correlateVectorPairs(threadPool(), vectors, filterMethod, // NOLINT(misc-const-correctness)
            cancellable, progressable,
        [&](size_t a, size_t b)
        {
            const auto* vectorA = &vectors.at(a);
            const auto* vectorB = &vectors.at(b);

            if constexpr(std::is_base_of_v<RequiresRanking, Algorithm>)
            {
                vectorA = vectorA->ranking();
                vectorB = vectorB->ranking();
            }

            return algorithm.evaluate(size, *vectorA, *vectorB);
        });

        if(progressable != nullptr)
        {
            // Returning the results might take time
            progressable->setProgress(-1);
        }

        if constexpr(requires { filterMethod.results(); })
            return filterMethod.results();
        else
            return results;
    }

public:
    EdgeList edgeList(const ContinuousDataVectors& vectors, const QVariantMap& parameters,
        Cancellable* cancellable = nullptr, Progressable* progressable = nullptr) const final
    {
        if(vectors.empty())
            return {};

        auto results = process(vectors, parameters, cancellable, progressable); // NOLINT(misc-const-correctness)

        if(cancellable != nullptr && cancellable->cancelled())
            return {};

        EdgeList edges;
        edges.reserve(static_cast<size_t>(std::distance(results.begin(), results.end())));

        std::transform(results.begin(), results.end(), std::back_inserter(edges),
        [](const auto& result)
        {
            return EdgeListEdge{result._a->nodeId(), result._b->nodeId(), result._r};
        });

        return edges;
    }

    CovarianceMatrix matrix(const ContinuousDataVectors& vectors, const QVariantMap& parameters,
        Cancellable* cancellable = nullptr, Progressable* progressable = nullptr) const final
    {
        if(vectors.empty())
            return {};

        auto results = process(vectors, parameters, cancellable, progressable); // NOLINT(misc-const-correctness)

        if(cancellable != nullptr && cancellable->cancelled())
            return {};

        CovarianceMatrix matrix(vectors.size());

        for(const auto& result : results)
        {
            const auto a = static_cast<size_t>(std::distance(vectors.begin(), result._a));
            const auto b = static_cast<size_t>(std::distance(vectors.begin(), result._b));
            matrix.setValueAt(a, b, result._r);
        }

        return matrix;
    }

    QString name() const override                   { return Algorithm::name(); }
    QString description() const override            { return Algorithm::description(); }

    QString attributeName() const override          { return Algorithm::attributeName(); }
    QString attributeDisplayName() const override   { return Algorithm::attributeDisplayName(); }
    QString attributeDescription() const override   { return Algorithm::attributeDescription(); }
};

class PearsonAlgorithm
{
public:
    double evaluate(size_t size, const ContinuousDataVector& a, const ContinuousDataVector& b) const;

    static QString name() { return QObject::tr("Pearson"); }
    static QString description()
    {
        return QObject::tr("The Pearson Correlation Coefficient is an indication "
            "of the linear correlation between two variables.");
    }

    static QString attributeName() { return u"PearsonCorrelationValue"_s; }
    static QString attributeDisplayName() { return QObject::tr("Pearson Correlation Value"); }
    static QString attributeDescription()
    {
        return QObject::tr("The %1 is an indication of "
            "the linear relationship between two variables.")
            .arg(u::redirectLink("pearson", QObject::tr("Pearson Correlation Coefficient")));
    }
};

using PearsonCorrelation = CovarianceCorrelation<PearsonAlgorithm, ThresholdFilter>;
using PearsonCorrelationKnn = CovarianceCorrelation<PearsonAlgorithm, KnnFilter>;

class SpearmanRankAlgorithm : public PearsonAlgorithm, RequiresRanking
{
public:
    static QString name() { return QObject::tr("Spearman Rank"); }
    static QString description()
    {
        return QObject::tr("Spearman's rank correlation coefficient is a "
            "nonparametric measure of the statistical dependence between "
            "the rankings of two variables. It assesses how well the "
            "relationship between two variables can be described using a "
            "monotonic function.");
    }

    static QString attributeName() { return u"SpearmanRankCorrelationValue"_s; }
    static QString attributeDisplayName() { return QObject::tr("Spearman Rank Correlation Value"); }
    static QString attributeDescription()
    {
        return QObject::tr("The %1 is an indication of "
            "the monotonic relationship between two variables.")
            .arg(u::redirectLink("spearman", QObject::tr("Spearman Rank Correlation Coefficient")));
    }
};

using SpearmanRankCorrelation = CovarianceCorrelation<SpearmanRankAlgorithm, ThresholdFilter>;
using SpearmanRankCorrelationKnn = CovarianceCorrelation<SpearmanRankAlgorithm, KnnFilter>;

class EuclideanSimilarityAlgorithm
{
public:
    double evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const;

    static QString name() { return QObject::tr("Euclidean Similarity"); }
    static QString description()
    {
        return QObject::tr("Euclidean Similarity is essentially the inverse "
            "of the Euclidean distance between two vectors.");
    }

    static QString attributeName() { return u"EuclideanSimilarity"_s; }
    static QString attributeDisplayName() { return QObject::tr("Euclidean Similarity"); }
    static QString attributeDescription()
    {
        return QObject::tr("%1 is essentially the inverse "
            "of the Euclidean distance between two vectors.")
            .arg(u::redirectLink("euclidean", QObject::tr("Euclidean Similarity")));
    }
};

using EuclideanSimilarityCorrelation = CovarianceCorrelation<EuclideanSimilarityAlgorithm, ThresholdFilter>;
using EuclideanSimilarityCorrelationKnn = CovarianceCorrelation<EuclideanSimilarityAlgorithm, KnnFilter>;

class CosineSimilarityAlgorithm
{
public:
    double evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const;

    static QString name() { return QObject::tr("Cosine Similarity"); }
    static QString description()
    {
        return QObject::tr("Cosine Similarity is a measure of similarity between two "
            "non-zero vectors of an inner product space. It is defined to equal "
            "the cosine of the angle between them, which is also the same as the "
            "inner product of the same vectors normalized to both have length 1.");
    }

    static QString attributeName() { return u"CosineSimilarity"_s; }
    static QString attributeDisplayName() { return QObject::tr("Cosine Similarity"); }
    static QString attributeDescription()
    {
        return QObject::tr("%1 is a measure of similarity between two "
            "non-zero vectors of an inner product space.")
            .arg(u::redirectLink("cosine", QObject::tr("Cosine Similarity")));
    }
};

using CosineSimilarityCorrelation = CovarianceCorrelation<CosineSimilarityAlgorithm, ThresholdFilter>;
using CosineSimilarityCorrelationKnn = CovarianceCorrelation<CosineSimilarityAlgorithm, KnnFilter>;

class BicorAlgorithm
{
private:
    const ContinuousDataVector* _base = nullptr;
    ContinuousDataVectors _processedVectors;

public:
    void preprocess(size_t size, const ContinuousDataVectors& vectors);
    double evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const;

    static QString name() { return QObject::tr("Bicor"); }
    static QString description()
    {
        return QObject::tr("Biweight Midcorrelation (also called Bicor) is a "
            "measure of similarity between samples. It is median-based, rather "
            "than mean-based, thus is less sensitive to outliers.");
    }

    static QString attributeName() { return u"BicorCorrelationValue"_s; }
    static QString attributeDisplayName() { return QObject::tr("Bicor Correlation Value"); }
    static QString attributeDescription()
    {
        return QObject::tr("%1 is a median-based measure of similarity between samples.")
            .arg(u::redirectLink("bicor", QObject::tr("Bicor")));
    }
};

using BicorCorrelation = CovarianceCorrelation<BicorAlgorithm, ThresholdFilter>;
using BicorCorrelationKnn = CovarianceCorrelation<BicorAlgorithm, KnnFilter>;

template<int Denominator, typename AlgorithmInfo, template<typename> class FilterMethod>
class MatchingCorrelation : public DiscreteCorrelation
{
private:
    struct Fraction
    {
        size_t _numerator = 0;
        size_t _denominator = 0;

        // Mutual absence is ignored when Denominator is 0 (Jaccard), and counts as a match when it is 1 (SMC)
        Fraction(size_t bothZero, size_t matchingNonZero, size_t eitherNonZero) :
            _numerator((Denominator * bothZero) + matchingNonZero),
            _denominator((Denominator * bothZero) + eitherNonZero)
        {}

        explicit operator double() const { return static_cast<double>(_numerator) / static_cast<double>(_denominator); }
    };

    // Each vector as a bit set of which of its values are non-zero
    class BitwiseVectors
    {
    private:
        using Word = uint64_t;
        static constexpr size_t WordSize = std::numeric_limits<Word>::digits;

        size_t _size = 0;
        size_t _numWords = 0;
        std::vector<Word> _words;

    public:
        explicit BitwiseVectors(const TokenisedDataVectors& vectors) :
            _size(vectors.front().size()),
            _numWords((_size + WordSize - 1) / WordSize),
            _words(vectors.size() * _numWords)
        {
            for(size_t v = 0; const auto& vector : vectors)
            {
                for(size_t i = 0; i < _size; i++)
                {
                    if(vector.valueAt(i) != 0)
                        _words.at((v * _numWords) + (i / WordSize)) |= Word{1} << (i % WordSize);
                }

                v++;
            }
        }

        Fraction fractionOf(size_t a, size_t b) const
        {
            const auto* wordsA = &_words.at(a * _numWords);
            const auto* wordsB = &_words.at(b * _numWords);

            size_t bothNonZero = 0;
            size_t eitherNonZero = 0;

            for(size_t i = 0; i < _numWords; i++)
            {
                bothNonZero += static_cast<size_t>(std::popcount(wordsA[i] & wordsB[i]));
                eitherNonZero += static_cast<size_t>(std::popcount(wordsA[i] | wordsB[i]));
            }

            return {_size - eitherNonZero, bothNonZero, eitherNonZero};
        }
    };

    // Each vector's tokens, packed contiguously
    class TokenVectors
    {
    private:
        size_t _size = 0;
        std::vector<uint32_t> _tokens;

    public:
        explicit TokenVectors(const TokenisedDataVectors& vectors) :
            _size(vectors.front().size())
        {
            _tokens.reserve(vectors.size() * _size);

            for(const auto& vector : vectors)
            {
                std::ranges::transform(vector, std::back_inserter(_tokens),
                    [](auto token) { return static_cast<uint32_t>(token); });
            }
        }

        Fraction fractionOf(size_t a, size_t b) const
        {
            const auto* tokensA = &_tokens.at(a * _size);
            const auto* tokensB = &_tokens.at(b * _size);

            uint32_t bothZero = 0;
            uint32_t equal = 0;

            for(size_t i = 0; i < _size; i++)
            {
                bothZero += (tokensA[i] | tokensB[i]) == 0 ? 1 : 0;
                equal += tokensA[i] == tokensB[i] ? 1 : 0;
            }

            return {bothZero, equal - bothZero, _size - bothZero};
        }
    };

    auto process(const TokenisedDataVectors& vectors, const QVariantMap& parameters,
        const Cancellable* cancellable = nullptr, Progressable* progressable = nullptr) const
    {
        if(progressable != nullptr)
            progressable->setProgress(-1);

        using FM = FilterMethod<TokenisedDataVectors>;
        FM filterMethod(vectors, parameters);

        const auto correlate = [&](const auto& packedVectors)
        {
            return correlateVectorPairs(threadPool(), vectors, filterMethod,
                cancellable, progressable,
                [&](size_t a, size_t b) { return static_cast<double>(packedVectors.fractionOf(a, b)); });
        };

        auto results = parameters[u"treatAsBinary"_s].toBool() ? // NOLINT(misc-const-correctness)
            correlate(BitwiseVectors(vectors)) : correlate(TokenVectors(vectors));

        if(progressable != nullptr)
        {
            // Returning the results might take time
            progressable->setProgress(-1);
        }

        if constexpr(requires { filterMethod.results(); })
            return filterMethod.results();
        else
            return results;
    }

public:
    EdgeList edgeList(const DiscreteDataVectors& vectors, const QVariantMap& parameters,
        Cancellable* cancellable = nullptr, Progressable* progressable = nullptr) const final
    {
        if(vectors.empty())
            return {};

        const auto tokenisedVectors = tokeniseDataVectors(vectors);
        auto results = process(tokenisedVectors, parameters, cancellable, progressable); // NOLINT(misc-const-correctness)

        if(cancellable != nullptr && cancellable->cancelled())
            return {};

        EdgeList edges;
        edges.reserve(static_cast<size_t>(std::distance(results.begin(), results.end())));

        std::transform(results.begin(), results.end(), std::back_inserter(edges),
        [](const auto& result)
        {
            return EdgeListEdge{result._a->nodeId(), result._b->nodeId(), result._r};
        });

        return edges;
    }

    CovarianceMatrix matrix(const DiscreteDataVectors& vectors, const QVariantMap& parameters,
        Cancellable* cancellable = nullptr, Progressable* progressable = nullptr) const final
    {
        if(vectors.empty())
            return {};

        const auto tokenisedVectors = tokeniseDataVectors(vectors);
        auto results = process(tokenisedVectors, parameters, cancellable, progressable); // NOLINT(misc-const-correctness)

        if(cancellable != nullptr && cancellable->cancelled())
            return {};

        CovarianceMatrix matrix(tokenisedVectors.size());

        for(const auto& result : results)
        {
            const auto a = static_cast<size_t>(std::distance(tokenisedVectors.begin(), result._a));
            const auto b = static_cast<size_t>(std::distance(tokenisedVectors.begin(), result._b));
            matrix.setValueAt(a, b, result._r);
        }

        return matrix;
    }

    QString name() const override                   { return AlgorithmInfo::name(); }
    QString description() const override            { return AlgorithmInfo::description(); }

    QString attributeName() const override          { return AlgorithmInfo::attributeName(); }
    QString attributeDisplayName() const override   { return AlgorithmInfo::attributeDisplayName(); }
    QString attributeDescription() const override   { return AlgorithmInfo::attributeDescription(); }
};

struct JaccardCorrelationInfo
{
    static QString name() { return QObject::tr("Jaccard"); }
    static QString description()
    {
        return QObject::tr("The Jaccard Index is a statistic used for "
            "gauging the similarity and diversity of sample sets.");
    }

    static QString attributeName() { return u"JaccardCorrelationValue"_s; }
    static QString attributeDisplayName() { return QObject::tr("Jaccard Correlation Value"); }
    static QString attributeDescription()
    {
        return QObject::tr("The %1 is a statistic used for gauging "
            "the similarity and diversity of sample sets.")
            .arg(u::redirectLink("jaccard", QObject::tr("Jaccard Index")));
    }
};

using JaccardCorrelation = MatchingCorrelation<0, JaccardCorrelationInfo, ThresholdFilter>;
using JaccardCorrelationKnn = MatchingCorrelation<0, JaccardCorrelationInfo, KnnFilter>;

struct SMCCorrelationInfo
{
    static QString name() { return QObject::tr("Simple Matching Coefficient"); }
    static QString description()
    {
        return QObject::tr("The Simple Matching Coefficient is a statistic used for "
            "gauging the similarity and diversity of sample sets. It is identical "
            "to Jaccard, except that it counts mutual absence.");
    }

    static QString attributeName() { return u"SimpleMatchingCoefficient"_s; }
    static QString attributeDisplayName() { return QObject::tr("Simple Matching Coefficient"); }
    static QString attributeDescription()
    {
        return QObject::tr("The %1 is a statistic used for gauging "
            "the similarity and diversity of sample sets.")
            .arg(u::redirectLink("smc", QObject::tr("Simple Matching Coefficient (SMC)")));
    }
};

using SMCCorrelation = MatchingCorrelation<1, SMCCorrelationInfo, ThresholdFilter>;
using SMCCorrelationKnn = MatchingCorrelation<1, SMCCorrelationInfo, KnnFilter>;

class EuclideanDistanceAlgorithm
{
public:
    double evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const;

    static QString name() { return {}; }
    static QString description() { return {}; }
    static QString attributeName() { return {}; }
    static QString attributeDisplayName() { return {}; }
    static QString attributeDescription() { return {}; }
};
} // namespace

using EuclideanDistanceCorrelation = CovarianceCorrelation<EuclideanDistanceAlgorithm, ThresholdFilter>;

std::unique_ptr<ContinuousCorrelation> ContinuousCorrelation::create(CorrelationType correlationType,
    CorrelationFilterType correlationFilterType)
{
    switch(correlationFilterType)
    {
    case CorrelationFilterType::Threshold:
        switch(correlationType)
        {
        case CorrelationType::Pearson:              return std::make_unique<PearsonCorrelation>();
        case CorrelationType::SpearmanRank:         return std::make_unique<SpearmanRankCorrelation>();
        case CorrelationType::EuclideanSimilarity:  return std::make_unique<EuclideanSimilarityCorrelation>();
        case CorrelationType::CosineSimilarity:     return std::make_unique<CosineSimilarityCorrelation>();
        case CorrelationType::Bicor:                return std::make_unique<BicorCorrelation>();
        default: break;
        }
        break;

    case CorrelationFilterType::Knn:
        switch(correlationType)
        {
        case CorrelationType::Pearson:              return std::make_unique<PearsonCorrelationKnn>();
        case CorrelationType::SpearmanRank:         return std::make_unique<SpearmanRankCorrelationKnn>();
        case CorrelationType::EuclideanSimilarity:  return std::make_unique<EuclideanSimilarityCorrelationKnn>();
        case CorrelationType::CosineSimilarity:     return std::make_unique<CosineSimilarityCorrelationKnn>();
        case CorrelationType::Bicor:                return std::make_unique<BicorCorrelationKnn>();
        default: break;
        }
        break;

    default: break;
    }

    return nullptr;
}

std::unique_ptr<DiscreteCorrelation> DiscreteCorrelation::create(CorrelationType correlationType,
    CorrelationFilterType correlationFilterType)
{
    switch(correlationFilterType)
    {
    case CorrelationFilterType::Threshold:
        switch(correlationType)
        {
        case CorrelationType::Jaccard:              return std::make_unique<JaccardCorrelation>();
        case CorrelationType::SMC:                  return std::make_unique<SMCCorrelation>();
        default: break;
        }
        break;

    case CorrelationFilterType::Knn:
        switch(correlationType)
        {
        case CorrelationType::Jaccard:              return std::make_unique<JaccardCorrelationKnn>();
        case CorrelationType::SMC:                  return std::make_unique<SMCCorrelationKnn>();
        default: break;
        }
        break;

    default: break;
    }

    return nullptr;
}

std::unique_ptr<ContinuousCorrelation> ContinuousCorrelation::createEuclideanDistance()
{
    return std::make_unique<EuclideanDistanceCorrelation>();
}

double PearsonAlgorithm::evaluate(size_t size, const ContinuousDataVector& a, const ContinuousDataVector& b) const
{
    const auto productSum = sumOf<Product>(a, b);
    const auto numerator = (static_cast<double>(size) * productSum) - (a.sum() * b.sum());
    const auto denominator = a.variability() * b.variability();

    if(denominator == 0.0)
        return std::nan("1");

    return numerator / denominator;
}

double EuclideanSimilarityAlgorithm::evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const
{
    const auto squaredDistance = sumOf<SquaredDifference>(a, b);
    const auto distance = squaredDistance != 0.0 ? std::sqrt(squaredDistance) : 0.0;

    return 1.0 / (1.0 + distance);
}

double EuclideanDistanceAlgorithm::evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const
{
    const auto squaredDistance = sumOf<SquaredDifference>(a, b);
    return squaredDistance != 0.0 ? std::sqrt(squaredDistance) : 0.0;
}

double CosineSimilarityAlgorithm::evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const
{
    const auto productSum = sumOf<Product>(a, b);
    const auto magnitudeProduct = a.magnitude() * b.magnitude();

    return magnitudeProduct > 0.0 ? productSum / magnitudeProduct : 0.0;
}

void BicorAlgorithm::preprocess(size_t size, const ContinuousDataVectors& vectors)
{
    _base = &vectors.front();
    _processedVectors.resize(vectors.size());

    for(size_t i = 0; const auto& vector : vectors)
    {
        const auto median = u::medianOf(vector.data());

        std::vector<double> absDiffs(size);
        std::vector<double> intermediate(size);

        for(size_t j = 0; const auto value : vector)
        {
            intermediate.at(j) = value - median;
            absDiffs.at(j) = std::abs(intermediate.at(j));
            j++;
        }

        const auto mad = u::medianOf(absDiffs);

        for(size_t j = 0; const auto value : intermediate)
        {
            const auto u = value / (9.0 * mad);
            const auto v = 1 - (u * u);
            const auto newValue = value * (v * v) * (v > 0.0 ? 1.0 : 0.0);

            intermediate.at(j++) = newValue;
        }

        auto& processedVector = _processedVectors.at(i++);
        processedVector = {intermediate, vector.nodeId()};
        processedVector.update();
    }
}

double BicorAlgorithm::evaluate(size_t, const ContinuousDataVector& a, const ContinuousDataVector& b) const
{
    const auto indexA = static_cast<size_t>(std::distance(_base, &a));
    const auto indexB = static_cast<size_t>(std::distance(_base, &b));
    // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
    const auto& processedVectorA = _processedVectors[indexA];
    const auto& processedVectorB = _processedVectors[indexB];
    // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

    const auto productSum = sumOf<Product>(processedVectorA, processedVectorB);
    return productSum / (processedVectorA.magnitude() * processedVectorB.magnitude());
}
