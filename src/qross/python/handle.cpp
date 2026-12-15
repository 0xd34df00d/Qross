/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "handle.h"

using namespace Qross;

namespace
{
    struct Handle
    {
        PyObject_HEAD QVariant* value;
    };

    PyTypeObject* handleType = nullptr;

    const QVariant& valueOf(PyObject* self)
    {
        return *reinterpret_cast<Handle*>(self)->value;
    }

    void handleDealloc(PyObject* self)
    {
        delete reinterpret_cast<Handle*>(self)->value;
        PyTypeObject* const type = Py_TYPE(self);
        type->tp_free(self);
        Py_DECREF(type);
    }

    PyObject* handleRepr(PyObject* self)
    {
        return PyUnicode_FromFormat("<qross.Variant of %s>", valueOf(self).typeName());
    }

    PyObject* handleCompare(PyObject* self, PyObject* other, int op)
    {
        if ((op != Py_EQ && op != Py_NE) || !PyObject_TypeCheck(other, handleType))
            Py_RETURN_NOTIMPLEMENTED;
        // A type without an equality operator makes no two values equal, not even a value and itself.
        const bool equal = self == other || valueOf(self) == valueOf(other);
        return PyBool_FromLong(op == Py_EQ ? equal : !equal);
    }

    PyObject* handleTypeName(PyObject* self, PyObject*)
    {
        return PyUnicode_FromString(valueOf(self).typeName());
    }

    PyMethodDef handleMethods[] = {
        { "typeName", handleTypeName, METH_NOARGS, "typeName() -> the name of the C++ type of the value" },
        { nullptr, nullptr, 0, nullptr },
    };

    PyType_Slot handleSlots[] = {
        { Py_tp_dealloc, reinterpret_cast<void*>(handleDealloc) },
        { Py_tp_repr, reinterpret_cast<void*>(handleRepr) },
        { Py_tp_richcompare, reinterpret_cast<void*>(handleCompare) },
        { Py_tp_methods, handleMethods },
        { 0, nullptr },
    };

    PyType_Spec handleSpec = {
        "qross.Variant",
        sizeof(Handle),
        0,
        Py_TPFLAGS_DEFAULT | Py_TPFLAGS_IMMUTABLETYPE | Py_TPFLAGS_DISALLOW_INSTANTIATION,
        handleSlots,
    };

    bool ensureType()
    {
        if (!handleType)
            handleType = reinterpret_cast<PyTypeObject*>(PyType_FromSpec(&handleSpec));
        return handleType;
    }
}

PyObject* Qross::wrapValue(const QVariant& value)
{
    if (!ensureType())
        return nullptr;
    auto* const handle = reinterpret_cast<Handle*>(handleType->tp_alloc(handleType, 0));
    if (!handle)
        return nullptr;
    handle->value = new QVariant(value);
    return reinterpret_cast<PyObject*>(handle);
}

const QVariant* Qross::unwrapValue(PyObject* object)
{
    return handleType && PyObject_TypeCheck(object, handleType) ? reinterpret_cast<Handle*>(object)->value : nullptr;
}

bool Qross::addHandleType(PyObject* module)
{
    return ensureType() && PyModule_AddObjectRef(module, "Variant", reinterpret_cast<PyObject*>(handleType)) == 0;
}
