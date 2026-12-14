/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "anchor.h"
#include <utility>
#include <QtCore/QList>
#include <QtCore/QMutex>
#include "interpreter.h"

using namespace Qross;

namespace
{
    QMutex orphansMutex;
    QList<VALUE*> orphans;

    void release(VALUE* cell)
    {
        if (collector() == Collector::Here)
            rb_gc_unregister_address(cell);
        delete cell;
    }
}

Anchor::Anchor(VALUE value)
    : m_cell(new VALUE(value))
{
    releaseOrphans();
    rb_gc_register_address(m_cell);
}

Anchor::~Anchor()
{
    if (collector() != Collector::Elsewhere)
    {
        release(m_cell);
        releaseOrphans();
        return;
    }
    const QMutexLocker locker(&orphansMutex);
    orphans << m_cell;
}

void Anchor::releaseOrphans()
{
    QList<VALUE*> cells;
    {
        const QMutexLocker locker(&orphansMutex);
        cells = std::exchange(orphans, {});
    }
    for (VALUE* const cell : std::as_const(cells))
        release(cell);
}
