/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "module.h"
#include "bridge.h"
#include "handle.h"
#include "ref.h"
#include "wrapper.h"

using namespace Qross;

namespace
{
    PyMethodDef functions[] = {
        { "cast", castToBinding, METH_VARARGS, "cast(object, type) -> the object or value as an instance of type, a class of PySide6 or PyQt6" },
        { nullptr, nullptr, 0, nullptr },
    };

    PyModuleDef definition = {
        .m_base = PyModuleDef_HEAD_INIT,
        .m_name = "qross",
        .m_doc = "The types of what Qross hands to scripts, and cast() to turn that into objects of PySide6 or PyQt6.",
        .m_size = -1,
        .m_methods = functions,
    };

    bool registered = false;
}

bool Qross::registerModule()
{
    if (registered)
        return true;
    const Ref module(PyModule_Create(&definition));
    registered = module && addWrapperTypes(module.get()) && addHandleType(module.get()) && PyDict_SetItemString(PyImport_GetModuleDict(), "qross", module.get()) == 0;
    return registered;
}
