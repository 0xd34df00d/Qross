/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2004-2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "interpreter.h"
#include "../core/manager.h"
#include "bridge.h"
#include "context.h"
#include "function.h"
#include "gil.h"
#include "module.h"
#include "ref.h"
#include "variant.h"

QROSS_EXPORT_INTERPRETER(Qross::PythonInterpreter)

using namespace Qross;

namespace
{
    PythonInterpreter* serving = nullptr;
    /// Set when the interpreter that started Python goes: Python is finalized then, or left to the Qt bindings.
    bool ended = false;
    /// What the Manager that Python serves, or served last, wants done with an exception that nothing catches.
    PythonSettings::Uncaught uncaught = PythonSettings::Uncaught::Logged;

    QString textOf(PyObject* object)
    {
        return object && PyUnicode_Check(object) ? toString(object) : QString();
    }

    /// Calls \p function of \p module if a script has loaded that module; what it raises goes where Python reports such.
    void callIfLoaded(const char* module, const char* function)
    {
        PyObject* const loaded = PyDict_GetItemString(PyImport_GetModuleDict(), module);
        const Ref done(loaded ? PyObject_CallMethod(loaded, function, nullptr) : nullptr);
        if (loaded && !done)
            PyErr_WriteUnraisable(loaded);
    }

    /**
     * What finalizing does for the scripts, in its order: their threads are
     * waited for, their exit hooks run, what they left unreachable is
     * collected, which runs its finalizers, and what they printed is written
     * out. The first two are the functions Python itself calls by these
     * names when it finalizes.
     */
    void windDown()
    {
        callIfLoaded("threading", "_shutdown");
        callIfLoaded("atexit", "_run_exitfuncs");
        // Through the module rather than PyGC_Collect(), which does nothing for a script that switched the collector off.
        const Ref collector(PyImport_ImportModule("gc"));
        const Ref collected(collector ? PyObject_CallMethod(collector.get(), "collect", nullptr) : nullptr);
        if (!collected)
            PyErr_Clear();
        for (const char* const stream : { "stdout", "stderr" })
        {
            PyObject* const file = PySys_GetObject(stream);
            if (!file || file == Py_None)
                continue;
            const Ref flushed(PyObject_CallMethod(file, "flush", nullptr));
            // What is printed from here on, by a handler a binding still calls, would wait in a buffer that nothing
            // writes out when the process ends.
            const Ref reconfigure(PyObject_GetAttrString(file, "reconfigure"));
            const Ref arguments(PyTuple_New(0));
            const Ref options(Py_BuildValue("{s:O}", "line_buffering", Py_True));
            const Ref unbuffered(reconfigure && arguments && options ? PyObject_Call(reconfigure.get(), arguments.get(), options.get()) : nullptr);
            PyErr_Clear();
        }
    }

    /// What \p kind and \p value stand for, as sys.excepthook() gets them: \p value need not be an exception.
    Error describe(PyObject* kind, PyObject* value)
    {
        if (PyExceptionInstance_Check(value))
            return errorOf(value);
        const Ref name(PyType_Check(kind) ? PyType_GetName(reinterpret_cast<PyTypeObject*>(kind)) : PyObject_Str(kind));
        const Ref text(PyObject_Str(value));
        PyErr_Clear();
        return Error { QStringLiteral("%1: %2").arg(textOf(name.get()), textOf(text.get())) };
    }

    /// Has Python print the exception in \p arguments, those of its hook, as it does when the hook is its own.
    PyObject* printException(PyObject* arguments)
    {
        if (PyObject* const own = PySys_GetObject("__excepthook__"))
            return PyObject_CallObject(own, arguments);
        PyErr_SetString(PyExc_RuntimeError, "sys.__excepthook__ is gone");
        return nullptr;
    }

    PyObject* reportException(PyObject*, PyObject* arguments)
    {
        PyObject* kind = nullptr;
        PyObject* value = nullptr;
        PyObject* trace = nullptr;
        if (!PyArg_ParseTuple(arguments, "OOO:excepthook", &kind, &value, &trace))
            return nullptr;
        if (uncaught == PythonSettings::Uncaught::Printed)
            return printException(arguments);
        qrosswarning(describe(kind, value).toString());
        Py_RETURN_NONE;
    }

    PyMethodDef exceptionHook = { "excepthook", reportException, METH_VARARGS, "excepthook(type, value, traceback): reports the exception the way the application has chosen" };

    /**
     * Makes reportException() what sys.excepthook is. Python calls that
     * for an exception nothing catches, which here is one in code a Qt
     * binding calls from C++: a handler of a signal, a method that
     * overrides a virtual one. PyQt6 ends the process with qFatal() for
     * such an exception as long as the hook is the one Python starts
     * with, and calls any other.
     *
     * \return whether that worked; otherwise the exception is raised.
     */
    bool installExceptionHook()
    {
        const Ref hook(PyCFunction_New(&exceptionHook, nullptr));
        return hook && PySys_SetObject("excepthook", hook.get()) == 0;
    }
}

PythonInterpreter::PythonInterpreter(InterpreterInfo* info)
    : Interpreter(info)
{
    // A refusal is for createContext() to report, which claims again.
    (void)claim();
}

std::expected<void, Error> PythonInterpreter::claim()
{
    if (serving == this)
        return {};
    if (serving)
        return std::unexpected(Error { QStringLiteral("Python already serves another Manager") });
    if (ended)
        return std::unexpected(Error { QStringLiteral("Python cannot start again in this process") });
    serving = this;
    uncaught = interpreterInfo()->manager()->settings().python.uncaught;
    if (!Py_IsInitialized())
    {
        start();
        return {};
    }
    const Gil gil;
    if (!registerModule())
        m_failure = takeException();
    return {};
}

void PythonInterpreter::start()
{
    PyConfig config;
    PyConfig_InitPythonConfig(&config);
    // Signals stay with the application.
    config.install_signal_handlers = 0;
    config.parse_argv = 0;
    // With this, PyErr_Print() hands SystemExit to the hook like any other exception instead of ending the process.
    if (interpreterInfo()->manager()->settings().python.exit == PythonSettings::Exit::Reported)
        config.inspect = 1;
    const PyStatus status = Py_InitializeFromConfig(&config);
    PyConfig_Clear(&config);
    if (PyStatus_Exception(status))
    {
        m_failure = Error { QStringLiteral("Python failed to start: %1").arg(QString::fromUtf8(status.err_msg ? status.err_msg : "no details")) };
        return;
    }
    if (!registerModule() || !installExceptionHook())
        m_failure = takeException();
    // Released here and taken per call, so that callbacks work from any thread.
    m_mainThread = PyEval_SaveThread();
}

PythonInterpreter::~PythonInterpreter()
{
    if (serving != this)
        return;
    PythonFunction::deleteAll();
    if (m_mainThread)
    {
        PyEval_RestoreThread(m_mainThread);
        if (bindingsLoaded())
        {
            // What a script did with PySide6 or PyQt6 stays behind in the application: the connections it made to
            // signals, the widgets it gave a parent. All of that calls into Python whenever it is used or destroyed,
            // so Python stays for as long as the process does, and the scripts get what finalizing would do for them.
            windDown();
            PyEval_SaveThread();
        }
        else
        {
            forgetBindings();
            Py_FinalizeEx();
        }
        ended = true;
        // An exit hook can connect again, and a relay left behind would call into what is gone.
        PythonFunction::deleteAll();
    }
    // Only now, so that the exit hooks still convert with the handlers of the Manager.
    serving = nullptr;
}

bool Qross::pythonRunning()
{
    return !ended && Py_IsInitialized();
}

std::expected<void, Error> Qross::requirePython()
{
    if (pythonRunning())
        return {};
    return std::unexpected(Error { QStringLiteral("Python is not running") });
}

Manager* Qross::pythonManager()
{
    return serving ? serving->interpreterInfo()->manager() : nullptr;
}

std::expected<std::unique_ptr<Context>, Error> PythonInterpreter::createContext(Script* script)
{
    if (const auto claimed = claim(); !claimed)
        return std::unexpected(claimed.error());
    if (m_failure)
        return std::unexpected(*m_failure);
    return std::make_unique<PythonContext>(this, script);
}

Error Qross::takeException()
{
    const Ref exception(PyErr_GetRaisedException());
    if (!exception)
        return Error { QStringLiteral("Python failed without raising an exception") };
    return errorOf(exception.get());
}

void Qross::reportUncaught()
{
    const Ref exception(PyErr_GetRaisedException());
    if (exception && uncaught == PythonSettings::Uncaught::Printed)
    {
        const Ref trace(PyException_GetTraceback(exception.get()));
        const Ref arguments(PyTuple_Pack(3, reinterpret_cast<PyObject*>(Py_TYPE(exception.get())), exception.get(), trace ? trace.get() : Py_None));
        const Ref printed(arguments ? printException(arguments.get()) : nullptr);
        if (printed)
            return;
        // What Python cannot print is not lost.
        PyErr_Clear();
    }
    qrosswarning((exception ? errorOf(exception.get()) : takeException()).toString());
}

Error Qross::errorOf(PyObject* exception)
{
    const Ref typeName(PyObject_GetAttrString(reinterpret_cast<PyObject*>(Py_TYPE(exception)), "__name__"));
    const Ref text(PyObject_Str(exception));
    const QString message = QStringLiteral("%1: %2").arg(textOf(typeName.get()), textOf(text.get()));

    QString trace;
    const Ref module(PyImport_ImportModule("traceback"));
    const Ref lines(module ? PyObject_CallMethod(module.get(), "format_exception", "O", exception) : nullptr);
    if (const auto list = lines ? toVariant(lines.get()) : std::nullopt)
        trace = list->toStringList().join(QString()).trimmed();

    long line = -1;
    for (Ref frame(PyException_GetTraceback(exception)); frame && frame.get() != Py_None; frame = Ref(PyObject_GetAttrString(frame.get(), "tb_next")))
    {
        const Ref number(PyObject_GetAttrString(frame.get(), "tb_lineno"));
        if (number)
            line = PyLong_AsLong(number.get());
    }
    if (line < 0)
    {
        const Ref number(PyObject_GetAttrString(exception, "lineno"));
        if (number && number.get() != Py_None)
            line = PyLong_AsLong(number.get());
    }
    PyErr_Clear();

    return Error { message, trace, int(line) };
}
