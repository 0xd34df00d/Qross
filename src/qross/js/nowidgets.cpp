/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "widgets.h"

using namespace Qross;

std::optional<Error> Qross::widgetsRefusal()
{
    return Error { QStringLiteral("The JavaScript backend is built without widgets") };
}

void Qross::installWidgets(QQmlEngine&, const QString&)
{
}

void Qross::removeWidgets(QQmlEngine&)
{
}
