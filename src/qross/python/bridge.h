/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <Python.h>
#include <optional>
#include <QtCore/QVariant>

namespace Qross
{
    /**
     * The way between Qross and the Qt bindings for Python, PySide6 and
     * PyQt6. The backend links neither: once a script has imported one, its
     * own functions go between its objects and the addresses of their C++
     * sides. That takes the binding to run on the Qt of the application,
     * which shows in both seeing the same application object; a binding on
     * a Qt of its own is left alone.
     *
     * \return what \p object, an object of a binding, is in C++: a pointer
     * to its QObject, a copy of its value when the metatype system knows
     * the type, a pointer to that value when \p wanted is a pointer to the
     * type, or the number of an enum member. An invalid QVariant says
     * that \p object is nothing of the kind, and nothing, with the
     * exception raised, that its C++ side is gone. \p wanted, where valid,
     * is the type the value is for, which the metatype system may know by
     * that parameter alone.
     */
    std::optional<QVariant> fromBinding(PyObject* object, QMetaType wanted = {});

    /**
     * \return a new reference to a copy of \p value as an object of a loaded
     * binding, PySide6 before PyQt6, or null without an exception when none
     * is loaded or none has a class named like the type.
     */
    PyObject* toBinding(const QVariant& value);

    /**
     * The \c cast(object, type) of the \c qross module: the QObject of a
     * wrapper, or the value of a handle, as an instance of \p type, a class
     * of a binding. An object stays the one it is in C++, and comes as the
     * class of the binding nearest to its own; a value is copied.
     * What an object is cast to is kept for as long as the object lives,
     * and raises RuntimeError once C++ has deleted it, in PySide6 because
     * the deletion is passed on to it.
     */
    PyObject* castToBinding(PyObject* module, PyObject* args);

    /// \return whether a script has loaded PySide6 or PyQt6, on whichever Qt.
    bool bindingsLoaded();

    /// Lets go of the classes of the bindings, which has to happen before Python goes.
    void forgetBindings();
}
