/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "module.h"
#include "handle.h"
#include "ref.h"
#include "wrapper.h"

using namespace Qross;

namespace
{
    PyModuleDef definition = {
        .m_base = PyModuleDef_HEAD_INIT,
        .m_name = "qross",
        .m_doc = "The types of what Qross hands to scripts.",
        .m_size = -1,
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
