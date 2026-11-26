#!/usr/bin/env qross-qt6
# Qross - scripting bridge for Qt applications.
# SPDX-License-Identifier: LGPL-2.0-or-later

# Run by qross-qt6, which leaves the Manager to static destruction: the
# interpreter shuts down there and runs the hook. The call before the exit
# fills the backend's cache of the Manager's methods, which the hook reads again.

import atexit


def leave():
    print("exit hook sees", ", ".join(Qross.interpreters()))
    # The Manager emits this once the interpreter is gone.
    Qross.destroyed.connect(lambda manager: None)


Qross.interpreters()
atexit.register(leave)
