/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2004-2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <Python.h>
#include <QtCore/QList>
#include <QtCore/QPointer>
#include "../core/metafunction.h"

namespace Qross
{
    class PythonContext;

    /**
     * Relays a signal to a Python callable.
     *
     * A relay lives on the thread that connected it, so the signal of a
     * sender on another thread arrives through the event loop of that
     * thread. It goes away with its sender and with the next run of the
     * context whose code connected it, and the callable runs with that
     * context current.
     */
    class PythonFunction : public MetaFunction
    {
        PyObject* m_callable;
        QPointer<PythonContext> m_owner;
    public:
        /// \p owner may be null for a relay that belongs to no context.
        PythonFunction(QObject* sender, const QMetaMethod& signal, PyObject* callable, PythonContext* owner);
        ~PythonFunction() override;

        /// \return whether \p callable is the one this relay calls, by Python's ==, which can run code of the script.
        bool matches(PyObject* callable) const;

        /// Stops relaying and deletes the relay, at once on its own thread and through the event loop of that thread from any other.
        void drop();

        /// \return the relays of the signals of \p sender.
        static QList<QPointer<PythonFunction>> relaysOf(const QObject* sender);

        /// Deletes every relay, for use before the interpreter shuts down.
        static void deleteAll();
    protected:
        void callback(const QVariantList& args) override;
    };
}
