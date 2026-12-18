/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <QtCore/QVariant>
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
#include <QtCore/QMetaSequence>
#else
#include <QtCore/QSequentialIterable>
#endif

namespace Qross
{
    /**
     * A container of any type as the sequence of its elements, which
     * QMetaType::view() makes of it for a backend that fills one. Qt 6.11
     * has a class of QMetaSequence for this and deprecates the one
     * before it.
     */
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
    using SequenceView = QMetaSequence::Iterable;
#else
    using SequenceView = QSequentialIterable;
#endif

    /// Adds \p value at the end of \p sequence, converted to the type of its elements.
    inline void appendTo(SequenceView& sequence, const QVariant& value)
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
        sequence.append(value);
#else
        sequence.addValue(value, QSequentialIterable::AtEnd);
#endif
    }
}
