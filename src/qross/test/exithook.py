#!/usr/bin/env qross-qt6
# Qross - scripting bridge for Qt applications.
# SPDX-License-Identifier: LGPL-2.0-or-later

# Run by qross-qt6, which destroys its Manager in main(), and by qrossstatic,
# which leaves it to static destruction. Either way the interpreter shuts
# down inside the destructor of the Manager and runs the hook, which calls
# that Manager. The call before the exit fills the backend's cache of the
# Manager's methods, which the hook reads again: static destruction would
# have taken a cache that was a static of the backend by then.

import atexit


def leave():
    print("exit hook sees", ", ".join(Qross.interpreters()))
    # The Manager emits this once the interpreter is gone.
    Qross.destroyed.connect(lambda manager: None)


Qross.interpreters()
atexit.register(leave)
