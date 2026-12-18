/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2004-2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <Python.h>
#include <optional>
#include "../core/interpreter.h"

namespace Qross
{
    /// Takes the raised Python exception as an error, with the traceback as the trace.
    Error takeException();

    /// The same for \p exception, an exception object that need not be raised.
    Error errorOf(PyObject* exception);

    /**
     * Takes the raised Python exception as one that nothing catches and
     * reports it the way the \a Manager wants, see
     * PythonSettings::uncaught: as a warning, or printed by Python.
     */
    void reportUncaught();

    /// \return whether Python is up. It stays down once the interpreter that started it is gone.
    bool pythonRunning();

    /// Succeeds while Python is up; otherwise says that it cannot be used.
    std::expected<void, Error> requirePython();

    /// The \a Manager whose interpreter Python serves, or nullptr while it serves none.
    Manager* pythonManager();

    /**
     * Starts Python on first use and shuts it down with the interpreter,
     * which also flushes the output of the scripts. A host that runs Python
     * already is left alone. Scripts of one process share the interpreter
     * and its modules, which keeps them light and gives them a common
     * \c sys.path.
     *
     * The Python it starts gets a \c sys.excepthook that reports the
     * exception like reportUncaught(). Python calls the hook for an
     * exception that nothing catches, which is one in code a Qt binding
     * calls from C++, and PyQt6 ends the process for such an exception
     * while the hook is still the one Python starts with.
     *
     * Once a script has loaded PySide6 or PyQt6, Python is not shut down
     * but left running: what the script did with the binding stays in the
     * application and calls into Python later, a signal it connected as
     * much as a widget that is destroyed. The scripts get what shutting
     * down does for them all the same: their threads are waited for, their
     * exit hooks run, what they left unreachable is collected and their
     * output is written out. Python serves no \a Manager after that one.
     *
     * The process has one Python, which serves one \a Manager at a time:
     * while it does, the interpreter of another Manager reports an error
     * from createContext(). So does every interpreter once the one that
     * started Python is gone: a script object left over from the first run
     * would release its references into a second one. What is left over,
     * a context as much as a script object, reports an error when used.
     */
    class PythonInterpreter : public Interpreter
    {
        PyThreadState* m_mainThread = nullptr;
        std::optional<Error> m_failure;
    public:
        explicit PythonInterpreter(InterpreterInfo* info);
        ~PythonInterpreter() override;

        std::expected<std::unique_ptr<Context>, Error> createContext(Script* script) override;
    private:
        /**
         * Makes this the interpreter Python serves, starting Python unless
         * the host runs it. Fails while Python serves another interpreter
         * and once it was shut down.
         */
        std::expected<void, Error> claim();
        void start();
    };
}
