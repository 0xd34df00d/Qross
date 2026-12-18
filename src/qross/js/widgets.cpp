/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2007-2008 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "widgets.h"
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtQml/QQmlEngine>
#include <QtUiTools/QUiLoader>
#include <QtWidgets/QApplication>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QWidget>

using namespace Qross;

namespace
{
    /// \return the loader all engines share, which lives as long as the application.
    QUiLoader& loader()
    {
        static QPointer<QUiLoader> shared;
        if (!shared)
        {
            // A loader looks for the plugins of Qt Designer when it is made and loads every one it finds, on a
            // desktop easily a hundred libraries. Without paths to search it finds none.
            const QStringList paths = QCoreApplication::libraryPaths();
            QCoreApplication::setLibraryPaths({});
            shared = new QUiLoader(QCoreApplication::instance());
            QCoreApplication::setLibraryPaths(paths);
        }
        return *shared;
    }

    /// Throws \p message as a TypeError into the engine that \p object is known to; the call that fails returns nothing.
    void refuse(const QObject* object, const QString& message)
    {
        if (QJSEngine* const engine = qjsEngine(object))
            engine->throwError(QJSValue::TypeError, message);
    }

    /// \return whether \p layout can go into another one; throws into the engine of \p owner if it cannot.
    bool isFree(const QObject* owner, const QLayout* layout)
    {
        if (layout && !layout->parent())
            return true;
        refuse(owner, layout ? QStringLiteral("the layout is in use already") : QStringLiteral("a layout is expected"));
        return false;
    }

    // QLayout has no slots, so each layout a script makes is a subclass with the calls a script needs.
    class BoxLayout : public QBoxLayout
    {
        Q_OBJECT
    public:
        using QBoxLayout::QBoxLayout;

        Q_INVOKABLE void addWidget(QWidget* widget, int stretch = 0)
        {
            if (widget)
                QBoxLayout::addWidget(widget, stretch);
            else
                refuse(this, QStringLiteral("a widget is expected"));
        }

        Q_INVOKABLE void addLayout(QLayout* layout, int stretch = 0)
        {
            if (isFree(this, layout))
                QBoxLayout::addLayout(layout, stretch);
        }

        Q_INVOKABLE void addStretch(int stretch = 0) { QBoxLayout::addStretch(stretch); }
        Q_INVOKABLE void addSpacing(int size) { QBoxLayout::addSpacing(size); }
    };

    class GridLayout : public QGridLayout
    {
        Q_OBJECT
    public:
        Q_INVOKABLE void addWidget(QWidget* widget, int row, int column, int alignment = 0)
        {
            if (widget)
                QGridLayout::addWidget(widget, row, column, Qt::Alignment(alignment));
            else
                refuse(this, QStringLiteral("a widget is expected"));
        }

        Q_INVOKABLE void addWidget(QWidget* widget, int row, int column, int rowSpan, int columnSpan, int alignment = 0)
        {
            if (widget)
                QGridLayout::addWidget(widget, row, column, rowSpan, columnSpan, Qt::Alignment(alignment));
            else
                refuse(this, QStringLiteral("a widget is expected"));
        }

        Q_INVOKABLE void addLayout(QLayout* layout, int row, int column, int alignment = 0)
        {
            if (isFree(this, layout))
                QGridLayout::addLayout(layout, row, column, Qt::Alignment(alignment));
        }
    };

    class FormLayout : public QFormLayout
    {
        Q_OBJECT
    public:
        Q_INVOKABLE void addRow(const QString& label, QWidget* field)
        {
            if (field)
                QFormLayout::addRow(label, field);
            else
                refuse(this, QStringLiteral("a widget is expected"));
        }

        Q_INVOKABLE void addRow(QWidget* label, QWidget* field)
        {
            if (label && field)
                QFormLayout::addRow(label, field);
            else
                refuse(this, QStringLiteral("a widget is expected"));
        }

        Q_INVOKABLE void addRow(QWidget* widget)
        {
            if (widget)
                QFormLayout::addRow(widget);
            else
                refuse(this, QStringLiteral("a widget is expected"));
        }
    };

    QLayout* newLayout(const QString& className)
    {
        if (className == QLatin1String("QVBoxLayout"))
            return new BoxLayout(QBoxLayout::TopToBottom);
        if (className == QLatin1String("QHBoxLayout"))
            return new BoxLayout(QBoxLayout::LeftToRight);
        if (className == QLatin1String("QGridLayout"))
            return new GridLayout;
        return new FormLayout;
    }

    /// What the constructors and functions of an engine call. It goes with the engine, and with it what it made.
    class Factory : public QObject
    {
        Q_OBJECT

        const QString m_directory;
        QList<QPointer<QObject>> m_made;
        qsizetype m_tidyAt = 64;
        bool m_going = false;
    public:
        Factory(const QString& directory, QObject* parent)
            : QObject(parent)
            , m_directory(directory)
        {
        }

        ~Factory() override
        {
            // What a script made for a parent in the application would stay there, in the way of the next run and
            // one more of it with every run. A widget that leaves can call a handler of the script, which gets
            // nothing made any more.
            m_going = true;
            for (const QPointer<QObject>& object : std::exchange(m_made, {}))
            {
                auto* const widget = qobject_cast<QWidget*>(object.data());
                if (!widget)
                {
                    delete object.data();
                    continue;
                }
                // Out of the application at once, but deleted later: the engine may be going because of a signal
                // of this very widget. An engine that goes deletes at once what it owns, which is what has no
                // parent.
                QQmlEngine::setObjectOwnership(widget, QQmlEngine::CppOwnership);
                widget->hide();
                widget->setParent(nullptr);
                widget->deleteLater();
            }
        }

        Q_INVOKABLE QObject* widget(const QString& className, QObject* parent)
        {
            auto* const parentWidget = qobject_cast<QWidget*>(parent);
            if (!canMake(parent && !parentWidget ? QStringLiteral("the parent of a widget has to be a widget") : QString()))
                return nullptr;
            QWidget* const widget = loader().createWidget(className, parentWidget);
            if (!widget)
            {
                refuse(this, QStringLiteral("cannot make a %1").arg(className));
                return nullptr;
            }
            // As in Kross: a widget made for a parent that has a layout takes its place in it.
            if (parentWidget && parentWidget->layout())
                parentWidget->layout()->addWidget(widget);
            return keep(widget);
        }

        Q_INVOKABLE QObject* layout(const QString& className, QObject* parent)
        {
            auto* const widget = qobject_cast<QWidget*>(parent);
            auto* const box = qobject_cast<QBoxLayout*>(parent);
            QString problem;
            if (parent && !widget && !box)
                problem = QStringLiteral("the parent of a layout has to be a widget or a box layout");
            else if (widget && widget->layout())
                problem = QStringLiteral("the widget has a layout already");
            if (!canMake(problem))
                return nullptr;
            QLayout* const layout = newLayout(className);
            if (widget)
                widget->setLayout(layout);
            else if (box)
                box->addLayout(layout);
            return keep(layout);
        }

        Q_INVOKABLE QObject* load(const QString& file, QObject* parent)
        {
            auto* const parentWidget = qobject_cast<QWidget*>(parent);
            if (!canMake(parent && !parentWidget ? QStringLiteral("the parent of a form has to be a widget") : QString()))
                return nullptr;
            QFile source(QDir(m_directory).filePath(file));
            if (!source.open(QIODevice::ReadOnly))
            {
                refuse(this, QStringLiteral("cannot read \"%1\": %2").arg(source.fileName(), source.errorString()));
                return nullptr;
            }
            QWidget* const form = loader().load(&source, parentWidget);
            if (!form)
            {
                refuse(this, QStringLiteral("\"%1\" is no form: %2").arg(source.fileName(), loader().errorString()));
                return nullptr;
            }
            return keep(form);
        }

        Q_INVOKABLE QObject* child(QObject* parent, const QString& name)
        {
            return parent ? parent->findChild<QObject*>(name) : nullptr;
        }
    private:
        /// Notes \p object as made by the script, forgetting now and then what is gone already.
        QObject* keep(QObject* object)
        {
            if (m_made.size() >= m_tidyAt)
            {
                m_made.removeIf([](const QPointer<QObject>& made) { return !made; });
                m_tidyAt = std::max<qsizetype>(64, 2 * m_made.size());
            }
            m_made << object;
            return object;
        }

        /// \return whether widgets can be made here and \p problem is empty; throws into the engine otherwise.
        bool canMake(const QString& problem)
        {
            const std::optional<Error> refusal = m_going ? Error { QStringLiteral("a script that is going makes nothing more") } : widgetsRefusal();
            if (!refusal && problem.isEmpty())
                return true;
            refuse(this, refusal ? refusal->message : problem);
            return false;
        }
    };
}

std::optional<Error> Qross::widgetsRefusal()
{
    if (!qobject_cast<QApplication*>(QCoreApplication::instance()))
        return Error { QStringLiteral("The widgets of a JavaScript script take a QApplication") };
    if (QThread::currentThread() != QCoreApplication::instance()->thread())
        return Error { QStringLiteral("The widgets of a JavaScript script take the thread of the application") };
    return std::nullopt;
}

void Qross::installWidgets(QQmlEngine& engine, const QString& directory)
{
    const QJSValue factory = engine.newQObject(new Factory(directory, &engine));
    QJSValue global = engine.globalObject();

    // Called with new, such a function gives what it returns, as it does without.
    const QJSValue constructor = engine.evaluate(QStringLiteral(R"js(
        (function(factory, make, name) {
            return function(parent) { return factory[make](name, parent === undefined ? null : parent); };
        })
    )js"));
    for (const QString& name : loader().availableWidgets())
        global.setProperty(name, constructor.call({ factory, QStringLiteral("widget"), name }));
    for (const char* const name : { "QVBoxLayout", "QHBoxLayout", "QGridLayout", "QFormLayout" })
        global.setProperty(QLatin1String(name), constructor.call({ factory, QStringLiteral("layout"), QLatin1String(name) }));

    const QJSValue provide = engine.evaluate(QStringLiteral(R"js(
        (function(factory) {
            return {
                loadUi: function(file, parent) { return factory.load(file, parent === undefined ? null : parent); },
                findChild: function(object, name) { return factory.child(object, name); }
            };
        })
    )js"));
    const QJSValue functions = provide.call({ factory });
    for (const QString& name : { QStringLiteral("loadUi"), QStringLiteral("findChild") })
        global.setProperty(name, functions.property(name));
}

void Qross::removeWidgets(QQmlEngine& engine)
{
    delete engine.findChild<Factory*>(Qt::FindDirectChildrenOnly);
}

#include "widgets.moc"
