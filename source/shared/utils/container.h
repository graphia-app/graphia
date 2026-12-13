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

#ifndef CONTAINER_H
#define CONTAINER_H

#include "pair_iterator.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <vector>
#include <numeric>
#include <concepts>

namespace u
{
    template<typename T>
    concept Container = requires(T c)
    {
        requires std::swappable<T>;
        requires std::destructible<typename T::value_type>;
        requires std::same_as<typename T::reference, typename T::value_type &>;
        requires std::same_as<typename T::const_reference, const typename T::value_type &>;
        requires std::forward_iterator<typename T::iterator>;
        requires std::signed_integral<typename T::difference_type>;
        requires std::same_as<typename T::difference_type, typename std::iterator_traits<typename T::iterator>::difference_type>;
        { c.begin() } -> std::same_as<typename T::iterator>;
        { c.end() } -> std::same_as<typename T::iterator>;
        { c.size() } -> std::same_as<typename T::size_type>;
        { c.empty() } -> std::same_as<bool>;
    };

    template<typename C, typename T> void removeByValue(C& container, const T& value)
    {
        container.erase(std::remove(container.begin(), container.end(), value), container.end());
    }

    template<typename C>
    void removeDuplicates(C& container)
    {
        std::sort(container.begin(), container.end());
        container.erase(std::unique(container.begin(), container.end()), container.end());
    }

    template<typename C, typename T> int indexOf(C& container, const T& value)
    {
        auto it = std::find(container.begin(), container.end(), value);
        return it != container.end() ? static_cast<int>(std::distance(container.begin(), it)) : -1;
    }

    template<typename C, typename T>
    auto contains(const C& container, const T& value, int)
    -> decltype(container.find(value), bool())
    {
        return container.find(value) != container.end();
    }

    template<typename C, typename T>
    auto contains(const C& container, const T& value, char)
    -> decltype(std::find(container.begin(), container.end(), value), bool())
    {
        return std::find(container.begin(), container.end(), value) != container.end();
    }

    template<typename C, typename T> bool contains(const C& container, const T& value)
    {
        return contains(container, value, 0);
    }

    template<typename C, typename T> bool containsAnyOf(const C& container, const std::initializer_list<T>& values)
    {
        return std::any_of(values.begin(), values.end(), [&container](const auto& value)
        {
           return contains(container, value, 0);
        });
    }

    template<typename C, typename T> bool containsAllOf(const C& container, const std::initializer_list<T>& values)
    {
        return std::all_of(values.begin(), values.end(), [&container](const auto& value)
        {
           return contains(container, value, 0);
        });
    }

    template<typename C, typename T> bool containsKey(const C& container, const T& key)
    {
        return contains(make_key_wrapper(container), key, 0);
    }

    template<typename C, typename T> bool containsValue(const C& container, const T& value)
    {
        return contains(make_value_wrapper(container), value, 0);
    }

    template<Container C1, Container C2>
        requires(std::is_same_v<typename C1::value_type, typename C2::value_type>)
    std::vector<typename C1::value_type> setDifference(const C1& a, const C2& b)
    {
        std::vector<typename C1::value_type> result;

        std::copy_if(a.begin(), a.end(), std::back_inserter(result),
        [&b](const auto& value)
        {
            return !contains(b, value);
        });

        return result;
    }

    template<Container C1, Container C2>
        requires(std::is_same_v<typename C1::value_type, typename C2::value_type>)
    std::vector<typename C1::value_type> multisetDifference(const C1& a, const C2& b)
    {
        std::vector<typename C1::value_type> remaining(b.begin(), b.end());
        std::vector<typename C1::value_type> result;

        for (const auto& value : a)
        {
            auto it = std::find(remaining.begin(), remaining.end(), value);

            if (it != remaining.end())
                remaining.erase(it);
            else
                result.push_back(value);
        }

        return result;
    }

    template<Container C1, Container C2>
        requires(std::is_same_v<typename C1::value_type, typename C2::value_type>)
    bool setsDiffer(const C1& a, const C2& b)
    {
        if(a.size() != b.size())
            return true;

        // Both ways round, as either may have duplicates
        auto notIn = [](const auto& container)
        {
            return [&container](const auto& value) { return !contains(container, value); };
        };

        return std::any_of(a.begin(), a.end(), notIn(b)) ||
            std::any_of(b.begin(), b.end(), notIn(a));
    }

    template<Container C1, Container C2>
        requires(std::is_same_v<typename C1::value_type, typename C2::value_type>)
    bool setsEqual(const C1& a, const C2& b)
    {
        return !setsDiffer(a, b);
    }

    template<Container C1, Container C2>
        requires(std::is_same_v<typename C1::value_type, typename C2::value_type>)
    std::vector<typename C1::value_type> setIntersection(const C1& a, const C2& b)
    {
        std::vector<typename C1::value_type> result;

        std::copy_if(a.begin(), a.end(), std::back_inserter(result),
        [&b](const auto& value)
        {
            return contains(b, value);
        });

        return result;
    }

    template<Container C1, Container C2>
        requires(std::is_same_v<typename C1::value_type, typename C2::value_type>)
    bool setsIntersect(const C1& a, const C2& b)
    {
        return std::any_of(a.begin(), a.end(),
        [&b](const auto& value)
        {
            return contains(b, value);
        });
    }

    template<Container C>
    std::vector<typename C::key_type> keysFor(const C& container)
    {
        std::vector<typename C::key_type> keys;
        auto keyWrapper = make_key_wrapper(container);
        std::copy(keyWrapper.begin(), keyWrapper.end(), std::back_inserter(keys));
        return keys;
    }

    template<Container C>
    std::vector<typename C::mapped_type> valuesFor(const C& container)
    {
        std::vector<typename C::mapped_type> values;
        auto valueWrapper = make_value_wrapper(container);
        std::copy(valueWrapper.begin(), valueWrapper.end(), std::back_inserter(values));
        return values;
    }

    template<Container C>
    std::vector<typename C::value_type> vectorFrom(const C& container)
    {
        std::vector<typename C::value_type> values;
        std::copy(container.begin(), container.end(), std::back_inserter(values));
        return values;
    }

    template<typename T> struct reversing_wrapper { T& container; }; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
    template<typename T> auto begin(reversing_wrapper<T> wrapper) { return std::rbegin(wrapper.container); }
    template<typename T> auto end(reversing_wrapper<T> wrapper) { return std::rend(wrapper.container); }

    template<typename T>
    reversing_wrapper<T> reverse(T& container) { return {container}; }

    // std::ranges::iota isn't available in libc++ until version 21
    template<typename C, typename T> void iota(C& container, T value)
    {
        std::iota(std::begin(container), std::end(container), value);
    }

    template<Container C>
    std::vector<size_t> sortedIndicesOf(const C& container)
    {
        std::vector<size_t> index(container.size());
        iota(index, 0);

        std::sort(std::begin(index), std::end(index),
        [&container](size_t a, size_t b)
        {
            return container[a] < container[b]; // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
        });

        return index;
    }

    // Tied values are given the mean of the ranks they span
    template<Container C>
    std::vector<double> rankingOf(const C& container)
    {
        auto index = sortedIndicesOf(container);
        std::vector<double> ranking(container.size());

        for(size_t i = 0; i < index.size();)
        {
            auto j = i + 1;
            while(j < index.size() && container.at(index.at(j)) == container.at(index.at(i)))
                j++;

            // The values at i to j - 1 have ranks i + 1 to j
            auto rank = static_cast<double>(i + 1 + j) * 0.5;
            for(auto k = i; k < j; k++)
                ranking.at(index.at(k)) = rank;

            i = j;
        }

        return ranking;
    }

    template<Container C>
    bool hasUniqueValues(C container)
    {
        std::sort(container.begin(), container.end());
        return std::unique(container.begin(), container.end()) == container.end();
    }

    template<Container C>
    void append(C& destination, const C& source)
    {
        std::copy(source.begin(), source.end(), std::back_inserter(destination));
    }

} // namespace u

#endif // CONTAINER_H
