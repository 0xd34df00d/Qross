/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2004-2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "context.h"
#include <utility>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaMethod>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include "../core/script.h"
#include "function.h"
#include "gil.h"
#include "interpreter.h"
#include "ref.h"
#include "variant.h"
#include "wrapper.h"

using namespace Qross;

namespace
{
    thread_local PythonContext* currentContext = nullptr;

    /// \return qross_ and the name of \p script as an identifier, numbered while sys.modules has it.
    QByteArray moduleName(const QString& script)
    {
        QString stem = QFileInfo(script).completeBaseName();
        stem.replace(QRegularExpression(QStringLiteral("\\W")), QStringLiteral("_"));
        stem.remove(QRegularExpression(QStringLiteral("^_+|_+$")));
        if (stem.isEmpty())
            stem = QStringLiteral("script");

        const QByteArray base = "qross_" + stem.toUtf8();
        PyObject* const modules = PyImport_GetModuleDict();
        QByteArray name = base;
        for (int n = 2; PyDict_GetItemString(modules, name.constData()); ++n)
            name = base + '_' + QByteArray::number(n);
        return name;
    }

    /**
     * Py_CompileString() for \p source. That takes a C string and so would
     * compile what precedes the first NUL byte; such a source fails here
     * with the SyntaxError Python itself has for it.
     */
    PyObject* compile(const QByteArray& source, const char* file, int start)
    {
        if (source.contains('\0'))
        {
            PyErr_SetString(PyExc_SyntaxError, "source code string cannot contain null bytes");
            return nullptr;
        }
        return Py_CompileString(source.constData(), file, start);
    }
}

PythonContext::PythonContext(Interpreter* interpreter, Script* script)
    : Context(interpreter, script)
{
}

PythonContext::~PythonContext()
{
    if (!pythonRunning())
        return;
    const Gil gil;
    resetModule();
}

PythonContext* PythonContext::current()
{
    return currentContext;
}

PythonContext::Scope::Scope(PythonContext* context)
    : m_previous(std::exchange(currentContext, context))
{
}

PythonContext::Scope::~Scope()
{
    currentContext = m_previous;
}

void PythonContext::adopt(PythonFunction* relay)
{
    m_connections << relay;
}

void PythonContext::resetModule()
{
    for (const QPointer<PythonFunction>& relay : std::as_const(m_connections))
        delete relay.data();
    m_connections.clear();
    if (m_module)
    {
        PyObject* const modules = PyImport_GetModuleDict();
        if (PyDict_GetItemString(modules, m_name.constData()) == m_module)
            PyDict_DelItemString(modules, m_name.constData());
    }
    Py_CLEAR(m_module);
}

PyObject* PythonContext::ensureModule()
{
    if (m_module)
        return m_module;

    m_name = moduleName(script()->name());
    Ref module(PyModule_New(m_name.constData()));
    PyObject* const dict = PyModule_GetDict(module.get());
    PyDict_SetItemString(dict, "__builtins__", PyEval_GetBuiltins());
    if (!script()->file().isEmpty())
    {
        const Ref file(toPython(script()->file()));
        PyDict_SetItemString(dict, "__file__", file.get());
    }

    publish(dict, QStringLiteral("self"), script());
    for (const Published& published : script()->publishedObjects())
        publish(dict, published.name, published.object);

    // Appended rather than put first, so that a script named like an
    // installed module does not shadow it for itself.
    const QString directory = script()->directory();
    if (!directory.isEmpty())
    {
        const Ref sys(PyImport_ImportModule("sys"));
        const Ref path(sys ? PyObject_GetAttrString(sys.get(), "path") : nullptr);
        const Ref entry(toPython(directory));
        if (path && PyList_Check(path.get()) && PySequence_Contains(path.get(), entry.get()) == 0)
            PyList_Append(path.get(), entry.get());
    }
    PyErr_Clear();

    PyDict_SetItemString(PyImport_GetModuleDict(), m_name.constData(), module.get());
    m_module = module.release();
    return m_module;
}

void PythonContext::publish(PyObject* dict, const QString& name, QObject* object)
{
    const Ref wrapper(wrapObject(object));
    PyDict_SetItemString(dict, name.toUtf8().constData(), wrapper.get());
}

std::expected<void, Error> PythonContext::execute()
{
    if (const auto running = requirePython(); !running)
        return running;
    const Gil gil;
    const Scope scope(this);
    resetModule();
    PyObject* const dict = PyModule_GetDict(ensureModule());

    const QByteArray file = script()->name().toUtf8();
    const Ref code(compile(script()->code(), file.constData(), Py_file_input));
    const Ref result(code ? PyEval_EvalCode(code.get(), dict, dict) : nullptr);
    if (!result)
        return std::unexpected(takeException());
    connectSignals();
    return {};
}

void PythonContext::connectSignals()
{
    PyObject* const dict = PyModule_GetDict(m_module);
    for (const Published& published : script()->publishedObjects())
    {
        if (!(published.options & AutoConnectSignals))
            continue;
        const QPointer<QObject> sender = published.object;

        // Overloads share a name, so one connection per name.
        QSet<QByteArray> connected;
        const QMetaObject* const meta = sender->metaObject();
        for (int i = 0; sender && i < meta->methodCount(); ++i)
        {
            const QMetaMethod method = meta->method(i);
            if (method.methodType() != QMetaMethod::Signal || connected.contains(method.name()))
                continue;
            // Asking a handler for its module can run code of the script, which can take the handler out of the
            // globals and delete the sender.
            const Ref handler = Ref::borrowed(PyDict_GetItemString(dict, method.name().constData()));
            if (!handler || !PyCallable_Check(handler.get()) || !defines(handler.get()) || !sender)
                continue;
            connected.insert(method.name());
            new PythonFunction(sender, method, handler.get(), this);
        }
    }
}

bool PythonContext::defines(PyObject* callable) const
{
    if (PyType_Check(callable))
        return false;
    const Ref module(PyObject_GetAttrString(callable, "__module__"));
    if (!module || !PyUnicode_Check(module.get()))
    {
        PyErr_Clear();
        return false;
    }
    if (PyUnicode_CompareWithASCIIString(module.get(), m_name.constData()) == 0)
        return true;
    // A script may have given its module another name, such as __main__.
    PyObject* const renamed = PyDict_GetItemString(PyModule_GetDict(m_module), "__name__");
    return renamed && PyUnicode_Check(renamed) && PyUnicode_Compare(module.get(), renamed) == 0;
}

std::expected<QStringList, Error> PythonContext::functionNames(Script::Functions what)
{
    if (const auto running = requirePython(); !running)
        return std::unexpected(running.error());
    const Gil gil;
    // A copy to go through: asking a callable for its module can run code of the script, which can change the globals.
    const Ref items(PyDict_Items(PyModule_GetDict(ensureModule())));
    if (!items)
        return std::unexpected(takeException());
    QStringList names;
    for (Py_ssize_t i = 0; i < PyList_GET_SIZE(items.get()); ++i)
    {
        PyObject* const item = PyList_GET_ITEM(items.get(), i);
        PyObject* const key = PyTuple_GET_ITEM(item, 0);
        PyObject* const value = PyTuple_GET_ITEM(item, 1);
        if (!PyUnicode_Check(key) || !PyCallable_Check(value) || PyModule_Check(value))
            continue;
        const QString name = toString(key);
        if (name.startsWith(QLatin1String("__")))
            continue;
        if (what == Script::Functions::Defined && !defines(value))
            continue;
        names << name;
    }
    return names;
}

std::expected<QVariant, Error> PythonContext::callFunction(const QString& name, const QVariantList& args)
{
    if (const auto running = requirePython(); !running)
        return std::unexpected(running.error());
    const Gil gil;
    const Scope scope(this);
    PyObject* const dict = PyModule_GetDict(ensureModule());

    // Argument conversion can re-enter Python and remove the function from its module.
    const Ref function = Ref::borrowed(PyDict_GetItemString(dict, name.toUtf8().constData()));
    if (!function || !PyCallable_Check(function.get()))
        return std::unexpected(Error { QStringLiteral("No such function \"%1\"").arg(name) });

    Ref arguments(PyTuple_New(args.size()));
    for (qsizetype i = 0; i < args.size(); ++i)
    {
        PyObject* const argument = toPython(args[i]);
        if (!argument)
            return std::unexpected(takeException());
        PyTuple_SET_ITEM(arguments.get(), i, argument);
    }

    const Ref result(PyObject_CallObject(function.get(), arguments.get()));
    const auto value = result ? toVariant(result.get()) : std::nullopt;
    if (!value)
        return std::unexpected(takeException());
    return *value;
}

std::expected<QVariant, Error> PythonContext::evaluate(const QByteArray& code)
{
    if (const auto running = requirePython(); !running)
        return std::unexpected(running.error());
    const Gil gil;
    const Scope scope(this);
    PyObject* const dict = PyModule_GetDict(ensureModule());

    // An expression has a value; anything else runs as statements.
    Ref compiled(compile(code, "<evaluate>", Py_eval_input));
    if (!compiled && PyErr_ExceptionMatches(PyExc_SyntaxError))
    {
        PyErr_Clear();
        compiled = Ref(compile(code, "<evaluate>", Py_file_input));
    }
    const Ref result(compiled ? PyEval_EvalCode(compiled.get(), dict, dict) : nullptr);
    const auto value = result ? toVariant(result.get()) : std::nullopt;
    if (!value)
        return std::unexpected(takeException());
    return *value;
}
