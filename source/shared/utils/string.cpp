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

#include "shared/utils/string.h"

#include <QStringView>
#include <QLocale>
#include <QtGlobal>

#include <algorithm>
#include <iterator>
#include <cmath>
#include <limits>

using namespace Qt::Literals::StringLiterals;

bool u::isNumeric(const std::string& string)
{
    if(string.empty())
        return false;

    std::stringstream ss;
    ss << string;

    long double value = 0.0L;
    ss >> value;

    return !ss.fail() && ss.eof();
}

bool u::isNumeric(const QString& string)
{
    bool success = false;

    // cppcheck-suppress ignoredReturnValue
    string.toDouble(&success); // clazy:exclude=unused-result-check

    return success;
}

bool u::isInteger(const std::string& string)
{
    if(string.empty())
        return false;

    std::stringstream ss;
    ss << string;

    long long value = 0;
    ss >> value;

    return !ss.fail() && ss.eof();
}

bool u::isInteger(const QString& string)
{
    bool success = false;

    // cppcheck-suppress ignoredReturnValue
    string.toLongLong(&success); // clazy:exclude=unused-result-check

    return success;
}

double u::toNumber(const std::string& string)
{
    if(string.empty())
        return std::numeric_limits<double>::quiet_NaN();

    std::stringstream ss;
    ss << string;

    double value = 0.0;
    ss >> value;

    if(!ss.fail() && ss.eof())
        return value;

    return std::numeric_limits<double>::quiet_NaN();
}

double u::toNumber(const QString& string)
{
    bool success = false;
    const auto value = string.toDouble(&success);

    if(success)
        return value;

    return std::numeric_limits<double>::quiet_NaN();
}

std::vector<QString> u::toQStringVector(const QStringList& stringList)
{
    std::vector<QString> v;
    v.reserve(static_cast<size_t>(stringList.size()));
    std::ranges::copy(stringList, std::back_inserter(v));
    return v;
}

QStringList u::toQStringList(const std::vector<QString>& qStringVector)
{
    QStringList l;
    l.reserve(static_cast<int>(qStringVector.size()));

    for(const auto& string : qStringVector)
        l.append(string);

    return l;
}

// https://stackoverflow.com/a/6089413/2721809
std::istream& u::getline(std::istream& is, std::string& t)
{
    t.clear();

    // The characters in the stream are read one-by-one using a std::streambuf.
    // That is faster than reading them one-by-one using the std::istream.
    // Code that uses streambuf this way must be guarded by a sentry object.
    // The sentry object performs various tasks,
    // such as thread synchronization and updating the stream state.

    const std::istream::sentry se(is, true);
    std::streambuf* sb = is.rdbuf();
    Q_ASSERT(sb != nullptr);

    try
    {
        while(true)
        {
            const int c = sb->sbumpc();
            switch(c)
            {
            case '\n':
                return is;

            case '\r':
                if(sb->sgetc() == '\n')
                    sb->sbumpc();
                return is;

            case EOF:
                // Also handle the case when the last line has no line ending
                if(t.empty())
                    is.setstate(std::ios::eofbit);
                return is;

            default:
                t += static_cast<char>(c);
            }
        }
    }
    catch(const std::ios_base::failure&)
    {
        is.setstate(std::ios::eofbit | std::ios::badbit);
    }

    return is;
}

static QString stripZeroes(QString value)
{
    auto indexOfDecimalPoint = value.indexOf(QLocale::system().decimalPoint(), 1);
    auto indexOfLastDigit = (indexOfDecimalPoint < 0 ? value.length() : indexOfDecimalPoint) - 1;

    int i = 0;

    // Skip leading non-digits (+/- etc.)
    while(i < (indexOfLastDigit + 1) && !value.at(i).isDigit())
        i++;

    // Strip leading zeroes
    while(i < indexOfLastDigit && value.at(i).isDigit() && value.at(i) == '0')
    {
        value.remove(i, 1);
        indexOfDecimalPoint--;
        indexOfLastDigit--;
    }

    if(indexOfDecimalPoint >= 0)
    {
        // Strip trailing zeroes
        while(value.at(value.length() - 1) == '0')
            value.chop(1);

        // Strip trailing decimal point
        if(value.length() - 1 == indexOfDecimalPoint)
            value.chop(1);
    }

    return value;
}

static int maxDecimalPlacesFor(double value)
{
    const auto absValue = std::abs(value);

    if(absValue <= 0.001)   return 5;
    if(absValue <= 0.01)    return 4;
    if(absValue <= 1.0)     return 3;
    if(absValue <= 100.0)   return 2;
    if(absValue <= 1000.0)  return 1;

    return 0;
}

QString u::formatNumber(double value)
{
    QString formattedString = QLocale::system().toString(value, 'f', maxDecimalPlacesFor(value));
    formattedString = stripZeroes(formattedString);

    formattedString.replace(u"+"_s, u""_s);
    return formattedString;
}

QString u::formatNumber(long long value)
{
    return QLocale::system().toString(value);
}

QString u::formatNumberScientific(double value, int minDecimalPlaces, int maxDecimalPlaces,
                                  int minScientificFormattedStringDigitsThreshold,
                                  int maxScientificFormattedStringDigitsThreshold)
{
    QString formattedString;

    const double smallThreshold = std::pow(10, -minScientificFormattedStringDigitsThreshold);
    const double largeThreshold = std::pow(10, maxScientificFormattedStringDigitsThreshold);
    const auto locale = QLocale::system();
    const auto exponentChar = locale.exponential();
    const auto absValue = std::abs(value);

    if(maxDecimalPlaces == 0)
        maxDecimalPlaces = maxDecimalPlacesFor(value);

    maxDecimalPlaces = std::max(maxDecimalPlaces, minDecimalPlaces);

    if(std::isfinite(value) && (absValue >= largeThreshold || (absValue < smallThreshold && value != 0.0)))
    {
        formattedString = locale.toString(value, 'e', 2);

        // The 'e' format gives a lower case exponent separator, whatever the case of the locale's
        const auto splitString = formattedString.split(exponentChar, Qt::KeepEmptyParts, Qt::CaseInsensitive);

        const QString superScript = u"⁰¹²³⁴⁵⁶⁷⁸⁹"_s;
        if(splitString.length() > 1)
        {
            auto exponentValueString = stripZeroes(splitString.at(1));

            exponentValueString.replace(locale.negativeSign(), u"⁻"_s);
            exponentValueString.replace(u"-"_s, u"⁻"_s);
            exponentValueString.replace(locale.positiveSign(), u""_s);
            exponentValueString.replace(u"+"_s, u""_s);

            for(auto& character : exponentValueString)
            {
                if(character.isDigit())
                    character = superScript.at(character.digitValue());
            }

            formattedString = splitString.at(0) + u"×10"_s + exponentValueString;
        }
    }
    else
    {
        formattedString = locale.toString(value, 'f', maxDecimalPlaces);
        formattedString = stripZeroes(formattedString);
    }

    formattedString.replace(u"+"_s, u""_s);
    return formattedString;
}

QString u::formatNumberSIPostfix(double value)
{
    struct Postfix
    {
        double _threshold;
        double _divider;
        char _symbol;
    };

    const std::vector<Postfix> postfixes =
    {
        {._threshold = 1e9, ._divider = 1e9, ._symbol = 'B'},
        {._threshold = 1e6, ._divider = 1e6, ._symbol = 'M'},
        {._threshold = 1e4, ._divider = 1e3, ._symbol = 'k'},
    };

    const auto postfix = std::ranges::find_if(postfixes, [value](const auto& p) { return value >= p._threshold; });
    if(postfix == postfixes.end())
        return QString::number(value);

    return QString::number(value / postfix->_divider, 'f', 1) + postfix->_symbol;
}

bool u::isHex(const std::string& string)
{
    return isHex(QString::fromStdString(string));
}

bool u::isHex(const QString& string)
{
    static const QRegularExpression re(u"^[a-fA-F0-9]+$"_s);
    return string.size() % 2 == 0 && re.match(string).hasMatch();
}

std::string u::hexToString(const std::string& string)
{
    std::string output;

    if(isHex(string))
    {
        for(size_t i = 0; i < string.length(); i += 2)
        {
            auto byteString = string.substr(i, 2);
            const auto b = static_cast<char>(std::strtol(byteString.data(), nullptr, 16));
            output.push_back(b);
        }
    }

    return output;
}

QString u::hexToString(const QString& string)
{
    return QString::fromStdString(hexToString(string.toStdString()));
}

std::vector<std::byte> u::hexToBytes(const std::string& string)
{
    std::vector<std::byte> bytes;
    bytes.reserve(string.length() / 2);

    if(isHex(string))
    {
        for(size_t i = 0; i < string.length(); i += 2)
        {
            auto byteString = string.substr(i, 2);
            const auto b = static_cast<std::byte>(std::strtol(byteString.data(), nullptr, 16));
            bytes.push_back(b);
        }
    }

    return bytes;
}

std::vector<std::byte> u::hexToBytes(const QString& string)
{
    return hexToBytes(string.toStdString());
}

QString u::escapeQuotes(QString s)
{
    s.replace(uR"(")"_s, uR"(\")"_s);
    return s;
}

static int numericCompare(const QString& a, const QString& b, Qt::CaseSensitivity cs = Qt::CaseSensitive)
{
    if(a.isEmpty() || b.isEmpty())
        return a.compare(b, cs);

    const auto tokenise = [](const QStringView& s)
    {
        std::vector<qsizetype> indices;

        for(qsizetype i = 1; i < s.size(); i++)
        {
            if(s.at(i).isDigit() != s.at(i - 1).isDigit())
                indices.push_back(i);
        }

        indices.push_back(s.size());

        return indices;
    };

    auto aTokens = tokenise(a);
    auto bTokens = tokenise(b);

    auto aIt = aTokens.begin();
    auto bIt = bTokens.begin();
    qsizetype aIndex = 0;
    qsizetype bIndex = 0;

    while(aIt != aTokens.end() && bIt != bTokens.end())
    {
        const auto aToken = QStringView(a).sliced(aIndex, *aIt - aIndex);
        const auto bToken = QStringView(b).sliced(bIndex, *bIt - bIndex);
        int diff = 0;

        if(aToken.front().isDigit() && bToken.front().isDigit())
        {
            // Compare the numbers without converting them, so that their size doesn't matter;
            // without leading zeroes, a longer number is larger, otherwise compare the digits
            const auto withoutLeadingZeroes = [](QStringView number)
            {
                while(number.size() > 1 && number.front() == u'0')
                    number = number.sliced(1);

                return number;
            };

            const auto aNumber = withoutLeadingZeroes(aToken);
            const auto bNumber = withoutLeadingZeroes(bToken);

            if(aNumber.size() != bNumber.size())
                diff = aNumber.size() < bNumber.size() ? -1 : 1;
            else
                diff = aNumber.compare(bNumber);
        }
        else
            diff = aToken.compare(bToken, cs);

        if(diff != 0)
            return diff;

        aIndex = *aIt++;
        bIndex = *bIt++;
    }

    return a.compare(b, cs);
}

int u::numericCompare(const QString& a, const QString& b)
{
    return numericCompare(a, b, Qt::CaseSensitive);
}

int u::numericCompareCaseInsensitive(const QString& a, const QString& b)
{
    return numericCompare(a, b, Qt::CaseInsensitive);
}
