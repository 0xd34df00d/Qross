/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2005-2007 Cyrille Berger <cberger@cberger.net>
 * Copyright (C) 2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <expected>
#include <optional>
#include "../core/interpreter.h"
#include "rubyapi.h"

namespace Qross
{
    /// \return whether Ruby is up. It stays down once the interpreter is gone.
    bool rubyRunning();

    /// \return whether the current thread is the one that started Ruby, the only one that may run it.
    bool onRubyThread();

    /// Succeeds on the thread Ruby runs on; elsewhere says why Ruby cannot be used.
    std::expected<void, Error> requireRubyThread();

    /// Where Ruby's garbage collector is, as seen from the current thread.
    enum class Collector
    {
        /// Ruby is down, and with it the list of the values to keep.
        Gone,
        /// This is the Ruby thread, the only one that may talk to the collector.
        Here,
        /// Ruby runs on another thread.
        Elsewhere
    };

    /// \return where the collector is. It outlasts rubyRunning(): the exit hooks of the scripts run with it.
    Collector collector();

    /**
     * The error \p exception stands for: "Class: message" as the message,
     * Ruby's full report as the trace, and the line the report names.
     */
    Error errorOf(VALUE exception);

    /// The \a Manager whose interpreter Ruby serves, or nullptr while it serves none.
    Manager* rubyManager();

    /**
     * Starts Ruby on first use and shuts it down with the interpreter, which
     * runs the at_exit blocks of the scripts and flushes their output. A host
     * that runs Ruby already is left alone.
     *
     * The process has one Ruby, which serves one \a Manager at a time: while
     * it does, the interpreter of another Manager reports an error from
     * createContext(). So does every interpreter once the one that started
     * Ruby is gone, since Ruby cannot start twice in a process.
     *
     * Of the signal handlers Ruby installs when it starts, those that
     * would keep SIGINT, SIGTERM and their like waiting for the next
     * script go back to the application at once. Its handlers for
     * SIGSEGV, SIGBUS and SIGILL stay: they report a crash and let Ruby
     * turn an exhausted stack inside its own code into SystemStackError.
     * An application with a crash handler of its own keeps that by
     * setting the \c crashHandlers option of the interpreter to false
     * before Ruby starts; a script cannot set it. A script that recurses
     * through the application gets SystemStackError either way.
     *
     * Ruby runs on one thread only, the one that created the interpreter.
     * Scripts and callbacks on other threads are refused rather than run;
     * signals emitted elsewhere reach their Ruby handlers through the event
     * loop of that thread. What C++ holds of Ruby can be let go of on any
     * thread: the Ruby thread tells the collector later.
     */
    class RubyInterpreter : public Interpreter
    {
        bool m_owner = false;
        std::optional<Error> m_failure;
    public:
        explicit RubyInterpreter(InterpreterInfo* info);
        ~RubyInterpreter() override;

        std::expected<std::unique_ptr<Context>, Error> createContext(Script* script) override;
    private:
        /**
         * Makes this the interpreter Ruby serves, starting Ruby unless it is
         * up already. Fails while Ruby serves another interpreter and once
         * it was shut down.
         */
        std::expected<void, Error> claim();
        void start();
    };
}
