/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <QtCore/QMetaType>
#include <QtCore/QVariant>
#include "qross_export.h"

namespace Qross
{
    /**
     * \return whether \p type holds the number in \p value: false when
     * \p type is an integer type or an enumeration and the number lies
     * beyond its range. QVariant::convert() does not look and wraps such
     * a number around, so backends ask before they convert.
     *
     * A number is an integer, a floating point value, which counts
     * rounded, or the one QVariant reads from a string or a byte array.
     * Any other value fits, and so does any number where \p type is no
     * integer type. A floating point value has to lie strictly within
     * the range of a qint64, whatever \p type holds: QVariant converts
     * through one, and the bounds themselves are what an integer beyond
     * 64 bits rounds to on its way here.
     */
    QROSSCORE_EXPORT bool fitsNumber(const QVariant& value, QMetaType type);
}
