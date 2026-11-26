#!/usr/bin/env qross-qt6
# Qross - scripting bridge for Qt applications.
# SPDX-License-Identifier: LGPL-2.0-or-later

# Run by qross-qt6, which leaves the Manager to static destruction: Ruby
# shuts down there and runs the block. The call before the exit fills the
# backend's cache of the Manager's methods, which the block reads again.

Qross.interpreters
at_exit { puts "exit hook sees #{Qross.interpreters.join(', ')}" }
