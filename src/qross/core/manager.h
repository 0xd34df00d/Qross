/***************************************************************************
 * manager.h
 * This file is part of the KDE project
 * copyright (C)2004-2007 by Sebastian Sauer (mail@dipe.org)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 * You should have received a copy of the GNU Library General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 ***************************************************************************/

#pragma once

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QStringList>
#include "metatype.h"
#include "published.h"
#include "qrossconfig.h"
#include "settings.h"

namespace Qross
{

    // Forward declarations.
    class Interpreter;
    class InterpreterInfo;

    /**
     * The entry point of Qross: it finds the interpreters, publishes the
     * objects every script sees and holds the handlers of custom types.
     *
     * The application creates the Manager, with the \a Settings its
     * interpreters start with, passes it to each \a Script and destroys
     * it, though not from within a running script. The destructor
     * shuts the interpreters down, which runs the exit hooks of the scripts
     * and flushes their output. It should therefore run before main()
     * returns, while the objects the scripts use are alive: during static
     * destruction, statics of Qt and of the application that the hooks rely
     * on may be gone already. A hook that comes back through one of those
     * objects finds the handlers in place but no interpreter to start a
     * script with. A script that outlives its Manager reports an error when
     * used.
     *
     * Managers can exist side by side, each with its own objects and
     * handlers. Python and Ruby serve one of them at a time and do not
     * start again in the process once that one is gone; JavaScript has no
     * such limit.
     */
    class QROSSCORE_EXPORT Manager : public QObject
    {
        Q_OBJECT
    public:
        explicit Manager(QObject* parent = nullptr);
        explicit Manager(const Settings& settings, QObject* parent = nullptr);
        ~Manager() override;

        /// What the constructor was given, or the defaults.
        const Settings& settings() const;

        /// The names of the interpreters whose plugins were found, sorted. Whether a plugin loads shows on first use.
        Q_INVOKABLE QStringList interpreters() const;
        /// \return whether \p name, or a former name such as "qtscript", names an interpreter.
        bool hasInterpreter(const QString& name) const;
        /// The description of the interpreter \p name, also under a former name, or nullptr.
        InterpreterInfo* interpreterInfo(const QString& name) const;
        /// The interpreter \p name, loading its plugin on first use, or nullptr with a warning that says why.
        Interpreter* interpreter(const QString& name) const;
        /// The name of the interpreter whose file pattern matches \p file, or an empty string.
        QString interpreterNameForFile(const QString& file) const;

        /// Makes \p object visible to every script as \p name, or as its object name.
        void addObject(QObject* object, const QString& name = {}, ObjectOptions options = {});
        void removeObject(const QString& name);
        QList<Published> publishedObjects() const;

        /**
         * \return the \a MetaTypeHandler instance for custom types
         * of type \p typeName .
         *
         * \since 4.2
         */
        MetaTypeHandler* metaTypeHandler(const QByteArray& typeName) const;

        /**
         * Register a handler for custom types.
         *
         * See also the \a WrapperInterface class.
         *
         * \param typeName The custom type the handler should handle.
         * \param handler Function that should be called to handle
         * a custom type.
         *
         * \since 4.2
         */
        void registerMetaTypeHandler(const QByteArray& typeName, MetaTypeHandler::FunctionPtr* handler);

        /**
         * Register a handler for custom types.
         *
         * See also the \a WrapperInterface class.
         *
         * \param typeName The custom type the handler should handle.
         * \param handler Function that should be called to handle
         * a custom type.
         *
         * \since 4.2
         */
        void registerMetaTypeHandler(const QByteArray& typeName, MetaTypeHandler::FunctionPtr2* handler);

        /**
         * Register a handler for custom types.
         *
         * See also the \a WrapperInterface class.
         *
         * The Manager owns the handler: it deletes it when another one is
         * registered for \p typeName and when it is destroyed itself. A
         * null \p handler removes the one the type has. Handlers are not
         * to be replaced while a script may be converting a value of the
         * type, which a script on another thread can be at any time.
         *
         * \param typeName The custom type the handler should handle.
         * \param handler The handler that should be called to handle
         * a custom type.
         *
         * \since 4.2
         */
        void registerMetaTypeHandler(const QByteArray& typeName, MetaTypeHandler* handler);

        /**
         * \return whether \p typeName has a handler assigned or not.
         */
        bool hasHandlerAssigned(const QByteArray& typeName) const;
    private:
        /// \internal d-pointer class.
        class Private;
        /// \internal d-pointer instance.
        Private* const d;
    };

}
