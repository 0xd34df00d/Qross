/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

namespace Qross
{
    /// How the Python backend works for a \a Manager.
    struct PythonSettings
    {
        /// What becomes of an exception that nothing catches.
        enum class Uncaught
        {
            /// It is logged as a warning of the application, with its traceback in the text.
            Logged,
            /// Python prints it with its traceback to its \c sys.stderr.
            Printed,
        };

        /**
         * What becomes of an exception in code of a script whose result
         * nothing awaits: a handler of a signal, or anything else that
         * PySide6 or PyQt6 calls from C++, such as a method that
         * overrides a virtual one. The bindings hand such an exception
         * to \c sys.excepthook, which Qross therefore sets in the Python
         * it starts. Setting it is also what keeps PyQt6 from ending the
         * application for the exception, whichever value this has:
         * PyQt6 does that while the hook is the one Python starts with.
         * A Python that the application runs itself keeps its hook.
         */
        Uncaught uncaught = Uncaught::Logged;
    };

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
        PythonSettings python = {};
        RubySettings ruby = {};
    };
}
