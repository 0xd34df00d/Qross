/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <Python.h>

namespace Qross
{
    /**
     * Makes \c qross a module scripts can import, once in a process. It
     * names the types of what Qross hands out, \c QObject, \c Method and
     * \c Variant, and has \c cast() for the Qt bindings.
     *
     * \return whether that worked; otherwise the exception is raised.
     */
    bool registerModule();
}
