#!/usr/bin/env qross-qt6
# Qross - scripting bridge for Qt applications.
# SPDX-License-Identifier: LGPL-2.0-or-later

# Run by qross-qt6, which destroys its Manager in main(), and by qrossstatic,
# which leaves it to static destruction. Either way Ruby shuts down inside
# the destructor of the Manager and runs the block, which calls that Manager.
# The call before the exit fills the backend's cache of the Manager's
# methods, which the block reads again: static destruction would have taken
# a cache that was a static of the backend by then.

Qross.interpreters
at_exit { puts "exit hook sees #{Qross.interpreters.join(', ')}" }
