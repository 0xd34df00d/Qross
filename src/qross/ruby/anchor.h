/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include "rubyapi.h"

namespace Qross
{
    /**
     * Keeps a Ruby value from the garbage collector.
     *
     * Only the Ruby thread may talk to the collector, while what holds a
     * Ruby value for C++ can end on any thread. The collector is therefore
     * told of a cell on the heap rather than of a member. An anchor that
     * ends elsewhere leaves its cell, and the value, in place; the Ruby
     * thread takes the cell off the list of the collector when it next
     * makes or ends an anchor.
     */
    class Anchor
    {
        VALUE* const m_cell;
    public:
        /// For the Ruby thread, as is assigning.
        explicit Anchor(VALUE value = Qnil);
        ~Anchor();

        Anchor(const Anchor&) = delete;
        Anchor& operator=(const Anchor&) = delete;

        Anchor& operator=(VALUE value)
        {
            *m_cell = value;
            return *this;
        }

        operator VALUE() const { return *m_cell; }

        /// Releases the cells of the anchors that ended on other threads. For the Ruby thread, and for after Ruby is gone.
        static void releaseOrphans();
    };
}
