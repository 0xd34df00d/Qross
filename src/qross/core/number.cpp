/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "number.h"
#include <cmath>
#include <limits>
#include <optional>

using namespace Qross;

namespace
{
    /// The numbers an integer type holds: up to \a highest, and down to zero when unsigned or to minus \a highest minus one.
    struct Range
    {
        quint64 highest;
        bool isUnsigned;

        bool holdsUnsigned(quint64 number) const
        {
            return number <= highest;
        }

        bool holdsSigned(qint64 number) const
        {
            return number >= 0 ? holdsUnsigned(quint64(number)) : !isUnsigned && quint64(-(number + 1)) <= highest;
        }

        /// QVariant reads the number of a string as wide as it gets and cuts it down afterwards. A string without one is left to it.
        bool holdsNumberIn(const auto& text) const
        {
            bool ok = false;
            if (isUnsigned)
            {
                const qulonglong number = text.toULongLong(&ok);
                return !ok || holdsUnsigned(number);
            }
            const qlonglong number = text.toLongLong(&ok);
            return !ok || holdsSigned(number);
        }
    };

    std::optional<Range> rangeOf(QMetaType type)
    {
        bool isUnsigned = false;
        switch (type.id())
        {
        case QMetaType::UChar:
        case QMetaType::UShort:
        case QMetaType::UInt:
        case QMetaType::ULong:
        case QMetaType::ULongLong:
            isUnsigned = true;
            break;
        case QMetaType::Char:
            isUnsigned = !std::numeric_limits<char>::is_signed;
            break;
        case QMetaType::SChar:
        case QMetaType::Short:
        case QMetaType::Int:
        case QMetaType::Long:
        case QMetaType::LongLong:
            break;
        default:
            if (!(type.flags() & QMetaType::IsEnumeration))
                return std::nullopt;
            isUnsigned = type.flags() & QMetaType::IsUnsignedEnumeration;
            break;
        }
        const int bits = int(type.sizeOf()) * 8 - !isUnsigned;
        return Range { bits < 64 ? (quint64(1) << bits) - 1 : std::numeric_limits<quint64>::max(), isUnsigned };
    }
}

bool Qross::fitsNumber(const QVariant& value, QMetaType type)
{
    const std::optional<Range> range = rangeOf(type);
    if (!range)
        return true;

    switch (value.typeId())
    {
    case QMetaType::Bool:
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::Short:
    case QMetaType::Int:
    case QMetaType::Long:
    case QMetaType::LongLong:
        return range->holdsSigned(value.toLongLong());
    case QMetaType::UChar:
    case QMetaType::UShort:
    case QMetaType::UInt:
    case QMetaType::ULong:
    case QMetaType::ULongLong:
        return range->holdsUnsigned(value.toULongLong());
    case QMetaType::Float:
    case QMetaType::Double: {
        // QVariant rounds to a qint64 on its way to any integer type, so nothing beyond that arrives intact.
        // The lowest qint64 is left out too: an integer too wide for 64 bits travels as the nearest double,
        // and for the one just below the range that is this one. The comparisons are false for a NaN.
        const double number = std::round(value.toDouble());
        return number > -0x1p63 && number < 0x1p63 && range->holdsSigned(qint64(number));
    }
    case QMetaType::QString:
        return range->holdsNumberIn(value.toString());
    case QMetaType::QByteArray:
        return range->holdsNumberIn(value.toByteArray());
    default:
        return true;
    }
}
