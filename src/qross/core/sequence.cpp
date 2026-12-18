/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "sequence.h"
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
#include <QtCore/QMetaSequence>
#else
#include <QtCore/QSequentialIterable>
#endif

using namespace Qross;

namespace
{
    // What QMetaType::view() makes of a container. Qt 6.11 has a class of QMetaSequence for it and deprecates the
    // one before; either is the common base class with ways to read and write that are not needed here.
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
    using View = QMetaSequence::Iterable;
#else
    using View = QSequentialIterable;
#endif
}

Sequence::Sequence(QVariant& container)
{
    View view;
    if (container.isValid() && QMetaType::view(container.metaType(), container.data(), QMetaType::fromType<View>(), &view))
        m_container = view;
}

bool Sequence::isValid() const
{
    return m_container.metaContainer().canAddValue();
}

QMetaType Sequence::elementType() const
{
    return m_container.metaContainer().valueMetaType();
}

void Sequence::add(const QVariant& value)
{
    const QMetaSequence meta = m_container.metaContainer();
    const QMetaType type = meta.valueMetaType();
    // addValue() and not addValueAtEnd(), which does nothing for a container without an end.
    if (type == QMetaType::fromType<QVariant>())
    {
        meta.addValue(m_container.mutableIterable(), &value);
        return;
    }
    QVariant converted(value);
    if (converted.metaType() != type && !converted.convert(type))
        converted = QVariant(type);
    meta.addValue(m_container.mutableIterable(), converted.constData());
}
