#ifndef REDIRECTS_H
#define REDIRECTS_H

#include "shared/utils/preferences.h"

#include <QString>

using namespace Qt::Literals::StringLiterals;

namespace u
{
static QString redirectLink(const char* shortName, QString linkText = {})
{
    const auto baseUrl = u::getPref(u"servers/redirects"_s).toString();

    if(linkText.isEmpty())
    {
        linkText = shortName;
        linkText[0] = linkText.at(0).toUpper();
    }

    return uR"(<a href="%1/%2">%3</a>)"_s.arg(baseUrl, shortName, linkText);
}
} // namespace u

#endif // REDIRECTS_H
