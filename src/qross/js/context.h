/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2007-2008 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <memory>
#include <QtCore/QList>
#include <QtQml/QJSValue>
#include "../core/context.h"

class QQmlEngine;

namespace Qross
{
    /**
     * Runs the code of a \a Script in a QQmlEngine.
     *
     * Every execute() starts from a fresh engine, so a rerun sees neither the
     * globals nor the signal connections of the previous run. The engine
     * publishes the script as \c self, the objects of the \a Manager (\c Qross
     * among them) and the objects of the script, each with the keys of its
     * enums as properties.
     *
     * The connections of \a AutoConnectSignals are removed with the
     * engine. Until then a script undoes one with disconnect() and the
     * handler, as in the other languages, unless the sender lives on
     * another thread: that connection goes through an object of the
     * engine, which brings the handler to the thread of the engine. A
     * connection a script makes itself with connect() is the engine's
     * own: given no receiver object, Qt ties it to the sender, calls the
     * handler on the thread of the sender and leaves the connection
     * there, inert, once the engine is gone.
     *
     * Published objects stay owned by C++. For everything else Qt's rule
     * applies: an object without a parent that a slot returns is owned by the
     * engine unless the host sets QJSEngine::CppOwnership on it.
     *
     * A new engine imports the QtQml module first unless the script has
     * switched \c qml off in its \a JavaScriptOptions, and has constructors
     * for widgets if the script has switched \c widgets on, see
     * installWidgets().
     */
    class JsContext : public Context
    {
        Q_OBJECT

        /// A connection of \a AutoConnectSignals made with the handler alone, which the engine does not remove.
        struct Connection
        {
            QJSValue signal;
            QJSValue handler;
        };

        std::unique_ptr<QQmlEngine> m_engine;
        QList<Connection> m_connections;
    public:
        JsContext(Interpreter* interpreter, Script* script);
        ~JsContext() override;

        /**
         * \return the engine, created on first use and replaced by every
         * execute(). Hosts reach it through the metaobject, hence the plain
         * QObject return type.
         */
        Q_INVOKABLE QObject* engine();

        std::expected<void, Error> execute() override;
        std::expected<QStringList, Error> functionNames(Script::Functions what) override;
        std::expected<QVariant, Error> callFunction(const QString& name, const QVariantList& args = QVariantList()) override;
        std::expected<QVariant, Error> evaluate(const QByteArray& code) override;
    private:
        QQmlEngine& ensureEngine();
        QQmlEngine& createEngine();
        /// Ends the engine, if there is one, with the connections and the widgets it leaves in the application.
        void dropEngine();
        void publish(QJSValue& global, const QString& name, QObject* object);
        void connectSignals(QQmlEngine& engine);
        void disconnectSignals();
    };
}
