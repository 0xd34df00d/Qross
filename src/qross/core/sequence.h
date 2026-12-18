/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <QtCore/QIterable>
#include <QtCore/QVariant>
#include "qross_export.h"

namespace Qross
{
    /**
     * The container in a QVariant as the sequence of its elements, for a
     * backend that fills a QList<int> or a QSet<QString> from the list of
     * a script. An element goes to the end where the container has one,
     * and where the container puts it otherwise, as a set does.
     */
    class QROSSCORE_EXPORT Sequence
    {
        QIterable<QMetaSequence> m_container { QMetaSequence(), nullptr };
    public:
        /// Views the container that \p container holds. The variant has to outlive the view and stay as it is.
        explicit Sequence(QVariant& container);

        /// \return whether there is a container, and one that takes elements.
        bool isValid() const;
        QMetaType elementType() const;
        /// Adds \p value, converted to the type of the elements unless it has that type.
        void add(const QVariant& value);
    };
}
