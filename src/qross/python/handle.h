/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <Python.h>
#include <QtCore/QVariant>

namespace Qross
{
    /**
     * \return a new reference to a handle of \p value, a \c qross.Variant.
     *
     * A value of a type that has no Python counterpart travels in one. A
     * script cannot look into it, but it can keep it, ask it for its
     * \c typeName(), compare it with another and pass it on, and C++ then
     * gets the value back. Two handles are equal when they hold equal
     * values of a type that can be compared; a handle equals itself in
     * any case.
     */
    PyObject* wrapValue(const QVariant& value);

    /// \return the value \p object holds, or null if it is no handle.
    const QVariant* unwrapValue(PyObject* object);

    /// Makes the type of the handles the \c Variant of \p module; false with the exception raised if that fails.
    bool addHandleType(PyObject* module);
}
