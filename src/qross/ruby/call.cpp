/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "call.h"

using namespace Qross;

namespace
{
    /**
     * The states rb_protect() reports when a jump ends the call it guards.
     * The numbers are those of ruby_tag_type in eval_intern.h, an internal
     * header of Ruby; its public headers do not name them.
     */
    enum Jump
    {
        Return = 1,
        Break = 2,
        Raise = 6,
        Throw = 7,
        Fatal = 8
    };

    const char* nameOf(int jump)
    {
        switch (jump)
        {
        case Return:
            return "return";
        case Break:
            return "break";
        case Throw:
            return "throw";
        default:
            return "jump";
        }
    }

    struct Call
    {
        VALUE receiver;
        ID method;
        long argc;
        const VALUE* argv;
    };

    VALUE invoke(VALUE argument)
    {
        const auto* const call = reinterpret_cast<const Call*>(argument);
        return rb_funcallv(call->receiver, call->method, int(call->argc), call->argv);
    }
}

Result Qross::runProtected(VALUE (*function)(VALUE), VALUE argument)
{
    int state = 0;
    const VALUE result = rb_protect(function, argument, &state);
    if (state == 0)
        return result;

    const VALUE error = rb_errinfo();
    rb_set_errinfo(Qnil);
    // Only a raise leaves an exception behind. A throw, a break or a return on its way to a frame
    // beyond this call leaves what Ruby needs to go on unwinding, and that cannot go through C++.
    if ((state == Raise || state == Fatal) && RTEST(rb_obj_is_kind_of(error, rb_eException)))
        return std::unexpected(error);
    return fail(rb_eLocalJumpError, QStringLiteral("%1 cannot pass through the application").arg(QLatin1String(nameOf(state))));
}

Result Qross::callProtected(VALUE receiver, ID method, long argc, const VALUE* argv)
{
    const Call call { receiver, method, argc, argv };
    return runProtected(invoke, reinterpret_cast<VALUE>(&call));
}
