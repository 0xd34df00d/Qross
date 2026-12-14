/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2004-2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "function.h"
#include <QtCore/QMutex>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include "context.h"
#include "gil.h"
#include "interpreter.h"
#include "ref.h"
#include "variant.h"

using namespace Qross;

namespace
{
    QMutex relaysMutex;
    QSet<PythonFunction*> relays;
}

PythonFunction::PythonFunction(QObject* sender, const QMetaMethod& signal, PyObject* callable, PythonContext* owner)
    : MetaFunction(sender, signal)
    , m_callable(callable)
    , m_owner(owner)
{
    Py_INCREF(m_callable);
    // A child goes with its parent at once, but only a sender on this thread can be the parent.
    if (sender->thread() == thread())
        setParent(sender);
    else
        connect(sender, &QObject::destroyed, this, &QObject::deleteLater);
    if (owner)
        owner->adopt(this);
    const QMutexLocker locker(&relaysMutex);
    relays.insert(this);
}

PythonFunction::~PythonFunction()
{
    {
        const QMutexLocker locker(&relaysMutex);
        relays.remove(this);
    }
    if (!pythonRunning())
        return;
    const Gil gil;
    Py_DECREF(m_callable);
}

bool PythonFunction::matches(PyObject* callable) const
{
    const int equal = PyObject_RichCompareBool(m_callable, callable, Py_EQ);
    if (equal < 0)
        PyErr_Clear();
    return equal == 1;
}

void PythonFunction::drop()
{
    if (thread() == QThread::currentThread())
    {
        delete this;
        return;
    }
    disconnectSignal();
    deleteLater();
}

QList<QPointer<PythonFunction>> PythonFunction::relaysOf(const QObject* sender)
{
    QList<QPointer<PythonFunction>> result;
    const QMutexLocker locker(&relaysMutex);
    for (PythonFunction* const relay : std::as_const(relays))
        if (relay->signalSender() == sender)
            result << relay;
    return result;
}

void PythonFunction::deleteAll()
{
    QList<PythonFunction*> remaining;
    {
        const QMutexLocker locker(&relaysMutex);
        remaining = relays.values();
    }
    qDeleteAll(remaining);
}

void PythonFunction::callback(const QVariantList& args)
{
    // The interpreter deletes its relays as it goes, but a host that runs Python itself can shut it down under them.
    if (!pythonRunning())
        return;
    const Gil gil;
    const PythonContext::Scope scope(m_owner);
    Ref arguments(PyTuple_New(args.size()));
    for (qsizetype i = 0; i < args.size(); ++i)
    {
        PyObject* const argument = toPython(args[i]);
        if (!argument)
            break;
        PyTuple_SET_ITEM(arguments.get(), i, argument);
    }
    const Ref result(PyErr_Occurred() ? nullptr : PyObject_CallObject(m_callable, arguments.get()));
    // Nothing awaits the result, so the error can only be logged.
    if (!result)
        qrosswarning(takeException().toString());
}
