/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <cstddef>

namespace Qross
{
    /**
     * \return whether the stack the caller runs on is about to be used
     * up: less than a reserve is left of it, which is a quarter of the
     * stack and two megabytes at most.
     *
     * Ruby counts the frames of its own code on every call but learns
     * that the stack of the machine is used up only from SIGSEGV. A
     * script that recurses through the application, with a slot that
     * calls back into the script in every round, uses up that stack, and
     * the jump by which Ruby leaves its signal handler would pass C++
     * frames that cannot be left that way. The methods Ruby calls in this
     * backend therefore ask first and raise SystemStackError while there
     * is room left to report it.
     *
     * The stack is that of the thread or, for a call from a fiber, the
     * memory Ruby mapped as the stack of the fiber. False where neither
     * can be told, which is everywhere but on Linux.
     */
    bool stackNearlyFull();

    /// Tells stackNearlyFull() how much stack Ruby gives a fiber. Calls from fibers are not checked before it knows.
    void setFiberStackSize(size_t size);
}
