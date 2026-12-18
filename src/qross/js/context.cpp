/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2007-2008 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "context.h"
#include <optional>
#include <utility>
#include <QtCore/QMetaEnum>
#include <QtCore/QMetaMethod>
#include <QtCore/QSet>
#include <QtQml/QJSManagedValue>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include "../core/script.h"
#include "object.h"
#include "widgets.h"

using namespace Qross;

namespace
{
    // Loading any QML that imports the module registers its value types,
    // QModelIndex among them, for the whole process; nothing else does.
    void importQtQml(QQmlEngine& engine)
    {
        QQmlComponent component(&engine);
        component.setData("import QtQml\nQtObject {}", {});
    }
}

JsContext::JsContext(Interpreter* interpreter, Script* script)
    : Context(interpreter, script)
{
}

JsContext::~JsContext()
{
    dropEngine();
}

QObject* JsContext::engine()
{
    return &ensureEngine();
}

QQmlEngine& JsContext::ensureEngine()
{
    return m_engine ? *m_engine : createEngine();
}

void JsContext::dropEngine()
{
    disconnectSignals();
    if (!m_engine)
        return;
    removeWidgets(*m_engine);
    m_engine.reset();
}

QQmlEngine& JsContext::createEngine()
{
    dropEngine();
    m_engine = std::make_unique<QQmlEngine>();
    if (script()->config().options.javascript.qml)
        importQtQml(*m_engine);
    JsObject::prepareEngine(*m_engine);
    // Before the objects, so that one named like a widget class is what the script finds.
    if (script()->config().options.javascript.widgets)
        installWidgets(*m_engine, script()->directory());

    QJSValue global = m_engine->globalObject();
    publish(global, QStringLiteral("self"), script());
    for (const Published& published : script()->publishedObjects())
        publish(global, published.name, published.object);
    return *m_engine;
}

void JsContext::publish(QJSValue& global, const QString& name, QObject* object)
{
    QJSEngine::setObjectOwnership(object, QJSEngine::CppOwnership);
    QJSValue wrapper = m_engine->newQObject(object);

    const QMetaObject* const meta = object->metaObject();
    for (int i = 0; i < meta->enumeratorCount(); ++i)
    {
        const QMetaEnum enumerator = meta->enumerator(i);
        for (int j = 0; j < enumerator.keyCount(); ++j)
            wrapper.setProperty(QString::fromLatin1(enumerator.key(j)), enumerator.value(j));
    }

    global.setProperty(name, wrapper);
}

std::expected<void, Error> JsContext::execute()
{
    QQmlEngine& engine = createEngine();

    // A shebang is not JavaScript; its newline stays so that line numbers do.
    QString code = QString::fromUtf8(script()->code());
    if (code.startsWith(QLatin1String("#!")))
    {
        const qsizetype eol = code.indexOf(QLatin1Char('\n'));
        code.remove(0, eol < 0 ? code.size() : eol);
    }

    // The trace is empty exactly when nothing was thrown: even a syntax
    // error carries the frame of its location. An Error object is a value
    // like any other.
    QStringList trace;
    const QJSValue result = engine.evaluate(code, script()->name(), 1, &trace);
    if (!trace.isEmpty() || engine.isInterrupted())
        return std::unexpected(errorOf(result, trace));

    connectSignals(engine);
    return {};
}

void JsContext::connectSignals(QQmlEngine& engine)
{
    const QJSValue global = engine.globalObject();
    // A connection made with the handler alone is one the script can undo with disconnect(handler), but Qt calls
    // such a handler on the thread of the sender. A sender on another thread is therefore connected to a
    // receiver, an object that lives on the thread of the engine and goes with it, connections included. The
    // adapter gives the handler the global object as this, which it has without a receiver.
    QJSValue receiver;
    QJSValue adapt;
    // The functions of the script, without the built-ins of the engine, which are callable globals too.
    std::optional<QSet<QString>> defined;
    for (const Published& published : script()->publishedObjects())
    {
        if (!(published.options & AutoConnectSignals))
            continue;
        QObject* const sender = published.object;
        if (!defined)
        {
            const QStringList names = functionNames(Script::Functions::Defined).value_or(QStringList());
            defined = QSet<QString>(names.cbegin(), names.cend());
        }

        // Overloads share a name and a wrapper property, so one connection per name.
        QSet<QString> connected;
        const QJSValue wrapper = global.property(published.name);
        const QMetaObject* const meta = sender->metaObject();
        for (int i = 0; i < meta->methodCount(); ++i)
        {
            const QMetaMethod method = meta->method(i);
            if (method.methodType() != QMetaMethod::Signal)
                continue;
            const QString name = QString::fromLatin1(method.name());
            if (!defined->contains(name) || connected.contains(name))
                continue;
            connected.insert(name);
            const QJSValue handler = global.property(name);
            const QJSValue signal = wrapper.property(name);
            const QJSValue connect = signal.property(QStringLiteral("connect"));
            if (sender->thread() == engine.thread())
            {
                connect.callWithInstance(signal, { handler });
                m_connections << Connection { signal, handler };
                continue;
            }
            if (receiver.isUndefined())
            {
                receiver = engine.newQObject(new QObject(&engine));
                adapt = engine.evaluate(QStringLiteral("(function(handler, global) { return function() { return handler.apply(global, arguments); }; })"));
            }
            connect.callWithInstance(signal, { receiver, adapt.call({ handler, global }) });
        }
    }
}

void JsContext::disconnectSignals()
{
    // Qt ties a connection made with the handler alone to the sender, where it would stay once the engine is gone.
    for (const Connection& connection : std::exchange(m_connections, {}))
        connection.signal.property(QStringLiteral("disconnect")).callWithInstance(connection.signal, { connection.handler });
}

std::expected<QStringList, Error> JsContext::functionNames(Script::Functions)
{
    QQmlEngine& engine = ensureEngine();
    // Object.keys() reads every property on its way and so runs getters; for-in and the descriptor do not.
    // The function keeps the variables out of the globals of the script.
    QStringList trace;
    const QJSValue names = engine.evaluate(QStringLiteral(R"js(
        (function() {
            var names = [];
            for (var name in this) {
                var property = Object.getOwnPropertyDescriptor(this, name);
                if (property !== undefined && typeof property.value === 'function')
                    names.push(name);
            }
            return names;
        }).call(this)
    )js"),
        {}, 1, &trace);
    if (!trace.isEmpty() || engine.isInterrupted())
        return std::unexpected(errorOf(names, trace));
    return names.toVariant().toStringList();
}

std::expected<QVariant, Error> JsContext::callFunction(const QString& name, const QVariantList& args)
{
    QQmlEngine& engine = ensureEngine();
    // Before the property is read, which would hand out an exception that is on its way as its value.
    if (const auto arrived = checkCall(engine); !arrived)
        return std::unexpected(arrived.error());

    const QJSValue function = engine.globalObject().property(name);
    if (!function.isCallable())
        return std::unexpected(Error { QStringLiteral("No such function \"%1\"").arg(name) });

    QJSValueList arguments;
    for (const QVariant& arg : args)
        arguments << engine.toScriptValue(arg);

    const QJSValue result = QJSManagedValue(function, &engine).call(arguments);
    if (const auto ended = checkCall(engine); !ended)
        return std::unexpected(ended.error());
    return result.toVariant();
}

std::expected<QVariant, Error> JsContext::evaluate(const QByteArray& code)
{
    QQmlEngine& engine = ensureEngine();
    QStringList trace;
    const QJSValue result = engine.evaluate(QString::fromUtf8(code), {}, 1, &trace);
    if (!trace.isEmpty() || engine.isInterrupted())
        return std::unexpected(errorOf(result, trace));
    return result.toVariant();
}
