/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "stack.h"
#include <algorithm>
#include <atomic>
#include <iterator>
#include <optional>
#include <vector>
#ifdef __linux__
#include <pthread.h>
#endif
#include <QtCore/QByteArray>
#include <QtCore/QFile>

using namespace Qross;

namespace
{
    std::atomic<size_t> fiberStackSize = 0;

    /// \return how much of a stack of \p size is held back.
    size_t reserveOf(size_t size)
    {
        return std::min(size / 4, size_t(2) << 20);
    }

    /// The stack of a thread, which grows from \a start down to \a end, and the \a limit below which its reserve lies. Holds nothing when empty.
    struct Stack
    {
        const char* end = nullptr;
        const char* limit = nullptr;
        const char* start = nullptr;

        bool holds(const char* position) const { return position >= end && position < start; }
    };

    Stack stackOfThisThread()
    {
        Stack stack;
// PA-RISC is left out: its stack grows upwards.
#if defined(__linux__) && !defined(__hppa__)
        pthread_attr_t attributes;
        if (pthread_getattr_np(pthread_self(), &attributes) != 0)
            return stack;
        void* lowest = nullptr;
        size_t size = 0;
        if (pthread_attr_getstack(&attributes, &lowest, &size) == 0 && lowest)
        {
            stack.end = static_cast<const char*>(lowest);
            stack.limit = stack.end + reserveOf(size);
            stack.start = stack.end + size;
        }
        pthread_attr_destroy(&attributes);
#endif
        return stack;
    }

    /**
     * The mappings of the process as last read, by which the stack of a
     * fiber is told. Ruby maps one with a page below it that cannot be
     * touched, so the mapping around a frame of the fiber starts where
     * the stack ends. Where the mapping ends says nothing: the kernel
     * makes one mapping of the stack and whatever lies above it.
     */
    class Mappings
    {
        struct Range
        {
            quintptr start;
            quintptr end;
            bool guard;
        };

        std::vector<Range> m_ranges;
    public:
        void read()
        {
            m_ranges.clear();
#if defined(__linux__) && !defined(__hppa__)
            QFile maps(QStringLiteral("/proc/self/maps"));
            if (!maps.open(QIODevice::ReadOnly))
                return;
            const QByteArray text = maps.readAll();
            // One mapping a line, in the order of the addresses: "7f5c8a200000-7f5c8a280000 rw-p ...".
            for (qsizetype from = 0; from < text.size();)
            {
                qsizetype to = text.indexOf('\n', from);
                if (to < 0)
                    to = text.size();
                const QByteArrayView line = QByteArrayView(text).sliced(from, to - from);
                from = to + 1;

                const qsizetype dash = line.indexOf('-');
                const qsizetype space = line.indexOf(' ');
                if (dash < 0 || space < dash)
                    continue;
                bool startOk = false;
                bool endOk = false;
                const quintptr start = line.first(dash).toULongLong(&startOk, 16);
                const quintptr end = line.sliced(dash + 1, space - dash - 1).toULongLong(&endOk, 16);
                if (startOk && endOk)
                    m_ranges.push_back({ start, end, line.sliced(space + 1).startsWith("---") });
            }
#endif
        }

        /**
         * \return whether \p position lies within \p reserve of the end of
         * the stack around it, or nothing when it lies in no mapping. A
         * mapping without a guard below it is no stack of a fiber and
         * never nearly full.
         */
        std::optional<bool> nearEnd(const char* position, size_t reserve) const
        {
            const auto address = reinterpret_cast<quintptr>(position);
            const auto next = std::upper_bound(m_ranges.cbegin(), m_ranges.cend(), address, [](quintptr address, const Range& range) { return address < range.start; });
            if (next == m_ranges.cbegin() || address >= std::prev(next)->end)
                return std::nullopt;
            const auto range = std::prev(next);
            const bool guarded = range != m_ranges.cbegin() && std::prev(range)->guard && std::prev(range)->end == range->start;
            return guarded && address - range->start < reserve;
        }
    };
}

bool Qross::stackNearlyFull()
{
    thread_local const Stack thread = stackOfThisThread();
    // The frame rather than a local, which a sanitizer may keep elsewhere.
    const char* const position = static_cast<const char*>(__builtin_frame_address(0));
    if (thread.holds(position))
        return position < thread.limit;

    const size_t size = fiberStackSize;
    if (!size)
        return false;
    thread_local Mappings mappings;
    std::optional<bool> nearEnd = mappings.nearEnd(position, reserveOf(size));
    // Mappings come and go. One that is not known yet is looked up, and so is one that
    // is about to refuse the call: the memory may have become something else.
    if (!nearEnd || *nearEnd)
    {
        mappings.read();
        nearEnd = mappings.nearEnd(position, reserveOf(size));
    }
    return nearEnd.value_or(false);
}

void Qross::setFiberStackSize(size_t size)
{
    fiberStackSize = size;
}
