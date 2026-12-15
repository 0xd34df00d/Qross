/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2007-2008 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "interpreter.h"
#include "../core/script.h"
#include "context.h"
#include "object.h"
#include "widgets.h"

QROSS_EXPORT_INTERPRETER(Qross::JsInterpreter)

using namespace Qross;

JsInterpreter::JsInterpreter(InterpreterInfo* info)
    : Interpreter(info)
{
    JsObject::registerTypes();
}

std::expected<std::unique_ptr<Context>, Error> JsInterpreter::createContext(Script* script)
{
    if (script->config().options.javascript.widgets)
        if (const std::optional<Error> refusal = widgetsRefusal())
            return std::unexpected(*refusal);
    return std::make_unique<JsContext>(this, script);
}
