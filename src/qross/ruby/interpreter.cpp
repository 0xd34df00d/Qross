/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2005-2007 Cyrille Berger <cberger@cberger.net>
 * Copyright (C) 2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "interpreter.h"
#include <atomic>
#include <csignal>
#include <iterator>
#include <QtCore/QRegularExpression>
#include <QtCore/QThread>
#include "../core/manager.h"
#include "anchor.h"
#include "call.h"
#include "context.h"
#include "function.h"
#include "stack.h"
#include "variant.h"

QROSS_EXPORT_INTERPRETER(Qross::RubyInterpreter)

using namespace Qross;

namespace
{
    enum class State
    {
        Down,
        Up,
        Leaving,
        Gone
    };

    // Read on any thread: that is how the others learn that Ruby is not theirs.
    std::atomic<State> state = State::Down;
    std::atomic<QThread*> rubyThread = nullptr;
    RubyInterpreter* serving = nullptr;

    /**
     * Ruby takes these over when it starts and turns them into exceptions
     * it raises the next time it runs, which would make SIGTERM and Ctrl-C
     * wait for the next script. They stay with the application.
     */
    constexpr int applicationSignals[] = { SIGINT, SIGHUP, SIGQUIT, SIGTERM, SIGALRM, SIGUSR1, SIGUSR2 };

    /**
     * On these Ruby reports a crash, wherever in the process it happened,
     * and aborts. SIGSEGV is also how it learns that code of its own has
     * used up the stack of the machine, which it turns into
     * SystemStackError. They stay with Ruby unless the \a Settings of
     * the application switch them off to keep its own handlers.
     */
    constexpr int crashSignals[] = { SIGSEGV, SIGBUS, SIGILL };

    /// What the application has in place for \a Count signals when Ruby starts.
    template<size_t Count>
    class Dispositions
    {
        const int (&m_signals)[Count];
        struct sigaction m_saved[Count] = {};
    public:
        explicit Dispositions(const int (&signals)[Count])
            : m_signals(signals)
        {
            for (size_t i = 0; i < Count; ++i)
                sigaction(m_signals[i], nullptr, &m_saved[i]);
        }

        void restore() const
        {
            for (size_t i = 0; i < Count; ++i)
                sigaction(m_signals[i], &m_saved[i], nullptr);
        }
    };

    VALUE requireDate(VALUE)
    {
        return rb_require("date");
    }

    VALUE fiberStackSize(VALUE)
    {
        return rb_eval_string("RubyVM::DEFAULT_PARAMS[:fiber_machine_stack_size]");
    }

    /// Without the answer, which only this implementation of Ruby gives, calls from fibers go unchecked.
    void learnFiberStackSize()
    {
        const Result size = runProtected(fiberStackSize, Qnil);
        if (size && FIXNUM_P(*size) && FIX2LONG(*size) > 0)
            setFiberStackSize(size_t(FIX2LONG(*size)));
    }

    VALUE fullMessage(VALUE exception)
    {
        VALUE options = rb_hash_new();
        rb_hash_aset(options, ID2SYM(rb_intern("highlight")), Qfalse);
        rb_hash_aset(options, ID2SYM(rb_intern("order")), ID2SYM(rb_intern("top")));
        return rb_funcallv_kw(exception, rb_intern("full_message"), 1, &options, RB_PASS_KEYWORDS);
    }

    /// \return the line of the first "file:line:" in \p text, or -1.
    long lineOf(const QString& text)
    {
        static const QRegularExpression location(QStringLiteral(":(\\d+):"));
        const QRegularExpressionMatch match = location.match(text);
        return match.hasMatch() ? match.captured(1).toLong() : -1;
    }
}

bool Qross::rubyRunning()
{
    return state == State::Up;
}

bool Qross::onRubyThread()
{
    return state == State::Up && QThread::currentThread() == rubyThread;
}

Collector Qross::collector()
{
    if (state != State::Up && state != State::Leaving)
        return Collector::Gone;
    return QThread::currentThread() == rubyThread ? Collector::Here : Collector::Elsewhere;
}

std::expected<void, Error> Qross::requireRubyThread()
{
    if (onRubyThread())
        return {};
    return std::unexpected(Error { rubyRunning() ? QStringLiteral("Ruby runs only on the thread that started it") : QStringLiteral("Ruby is not running") });
}

Error Qross::errorOf(VALUE exception)
{
    const QString type = toString(rb_class_name(rb_obj_class(exception)));
    const Result message = callProtected(exception, rb_intern("message"), {});
    const QString text = message && RB_TYPE_P(*message, T_STRING) ? toString(*message) : QString();

    long line = -1;
    const Result backtrace = callProtected(exception, rb_intern("backtrace"), {});
    if (backtrace && RB_TYPE_P(*backtrace, T_ARRAY))
        for (long i = 0; i < RARRAY_LEN(*backtrace) && line < 0; ++i)
            line = lineOf(toString(rb_ary_entry(*backtrace, i)));
    // Syntax errors name their line in the message only.
    if (line < 0)
        line = lineOf(text);

    const Result report = runProtected(fullMessage, exception);
    const QString trace = report && RB_TYPE_P(*report, T_STRING) ? toString(*report).trimmed() : QString();

    return Error { QStringLiteral("%1: %2").arg(type, text), trace, int(line) };
}

RubyInterpreter::RubyInterpreter(InterpreterInfo* info)
    : Interpreter(info)
{
    // A refusal is for createContext() to report, which claims again.
    (void)claim();
}

std::expected<void, Error> RubyInterpreter::claim()
{
    if (serving == this)
        return {};
    if (serving)
        return std::unexpected(Error { QStringLiteral("Ruby already serves another Manager") });
    if (state == State::Gone)
        return std::unexpected(Error { QStringLiteral("Ruby cannot start again in this process") });
    serving = this;
    // An earlier interpreter leaves Ruby up when the host runs it, or when that interpreter went on another thread.
    if (state == State::Down)
        start();
    return {};
}

void RubyInterpreter::start()
{
    rubyThread = QThread::currentThread();
    if (rb_cObject)
    {
        // The host runs Ruby already.
        state = State::Up;
        learnFiberStackSize();
        return;
    }

    const Dispositions application(applicationSignals);
    const Dispositions crashes(crashSignals);
    // The address of the frame, not of a variable: under a sanitizer a variable whose address is taken can live
    // off the stack, and Ruby, which goes by this address alone since 3.4, takes one beyond the stack of the
    // thread for the bottom of another stack and looks for its objects there. The pointer converts to what
    // ruby_init_stack() takes in either case, a volatile VALUE* up to Ruby 3.3 and a void* since.
    ruby_init_stack(static_cast<VALUE*>(__builtin_frame_address(0)));
    if (ruby_setup() != 0)
    {
        state = State::Gone;
        m_failure = Error { QStringLiteral("Ruby failed to start") };
        return;
    }
    // An empty program: ruby_options sets up the load path, RubyGems and
    // the rest of what the ruby binary does before it runs a script.
    const char* arguments[] = { "qross", "-e", "" };
    void* const program = ruby_options(int(std::size(arguments)), const_cast<char**>(arguments));
    m_owner = true;
    state = State::Up;
    application.restore();
    if (!interpreterInfo()->manager()->settings().ruby.crashHandlers)
        crashes.restore();

    int status = 0;
    if (!ruby_executable_node(program, &status))
    {
        m_failure = Error { QStringLiteral("Ruby failed to start, status %1").arg(status) };
        return;
    }
    ruby_script("qross");
    learnFiberStackSize();
    // Dates have a Ruby class only with the date library loaded.
    if (!runProtected(requireDate, Qnil))
        qrosswarning(QStringLiteral("Ruby cannot load the date library; dates travel as strings"));
}

RubyInterpreter::~RubyInterpreter()
{
    if (serving != this)
        return;
    if (onRubyThread())
    {
        RubyFunction::deleteAll();
        if (m_owner)
        {
            // The exit hooks cannot call into scripts any more, but what they pass on is still kept and let go.
            state = State::Leaving;
            ruby_cleanup(0);
            state = State::Gone;
            Anchor::releaseOrphans();
        }
    }
    else if (m_owner)
        qrosswarning(QStringLiteral("Ruby is left running: the interpreter is destroyed on another thread"));
    // Only now, so that the at_exit blocks still convert with the handlers of the Manager.
    serving = nullptr;
}

Manager* Qross::rubyManager()
{
    return serving ? serving->interpreterInfo()->manager() : nullptr;
}

std::expected<std::unique_ptr<Context>, Error> RubyInterpreter::createContext(Script* script)
{
    if (const auto claimed = claim(); !claimed)
        return std::unexpected(claimed.error());
    if (m_failure)
        return std::unexpected(*m_failure);
    // A context holds Ruby values from the start, and only this thread may tell the collector of them.
    if (const auto thread = requireRubyThread(); !thread)
        return std::unexpected(thread.error());
    return std::make_unique<RubyContext>(this, script);
}
