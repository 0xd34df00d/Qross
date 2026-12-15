/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

namespace Qross
{
    /**
     * What Ruby starts with. It starts once in a process, for the first
     * \a Manager that needs it, so the settings of that Manager are the
     * ones that count. A host that runs Ruby already keeps what it has set
     * up.
     */
    struct RubySettings
    {
        /**
         * Whether Ruby keeps the handlers it installs for SIGSEGV, SIGBUS
         * and SIGILL when it starts. They report a crash, and SIGSEGV is
         * how Ruby notices that code of its own has used up the stack,
         * which it then turns into SystemStackError. An application with a
         * crash handler of its own switches this off to keep that one.
         */
        bool crashHandlers = true;
    };

    /// What the interpreters of a \a Manager start with, fixed once the Manager is made.
    struct Settings
    {
        RubySettings ruby = {};
    };
}
