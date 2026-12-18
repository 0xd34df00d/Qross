#!/usr/bin/env qross-qt6
# Qross - scripting bridge for Qt applications.
# SPDX-License-Identifier: LGPL-2.0-or-later

# Run by qrosstest with a Manager whose settings leave sys.exit() to Python
# where Python itself acts on it, which ends the process: the last line is
# not reached. PyRun_SimpleString() does with an exception what the code
# does that PySide6 or PyQt6 calls from C++, it ends in PyErr_Print().

try:
    import ctypes
except ImportError:
    print("no ctypes here", flush=True)
else:
    print("about to exit", flush=True)
    ctypes.pythonapi.PyRun_SimpleString(b"raise SystemExit(3)")
    print("still running", flush=True)
