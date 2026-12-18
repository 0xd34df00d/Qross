/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <thread>
#include <QtCore/QFile>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>

/// The widgets a JavaScript script makes with the \c widgets option, which takes a QApplication.
class tst_JavaScriptWidgets : public QObject
{
    Q_OBJECT

    Qross::Manager m_manager;

    Qross::Config config(const QByteArray& code) const
    {
        return { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("javascript"), .options = { .javascript = { .widgets = true } } };
    }

    static QByteArray describe(const Qross::Script& script)
    {
        return script.error() ? script.error()->toString().toUtf8() : QByteArray();
    }

    template<typename T>
    static T* object(Qross::Script& script, const char* expression)
    {
        const auto value = script.evaluate(expression);
        return value ? qobject_cast<T*>(value->template value<QObject*>()) : nullptr;
    }
private Q_SLOTS:
    void makesWidgets()
    {
        Qross::Script script(m_manager, config(R"js(
var window = new QWidget();
window.windowTitle = "Made by a script";
var layout = new QVBoxLayout(window);
var label = new QLabel(window);
label.text = "hello";
var button = QPushButton(window);
button.objectName = "press";
var clicks = 0;
button.clicked.connect(function() { ++clicks; });
button.click();

var row = new QHBoxLayout(layout);
var edit = new QLineEdit();
row.addWidget(edit);
row.addStretch(1);

var grid = new QGridLayout();
layout.addLayout(grid);
var corner = new QCheckBox();
grid.addWidget(corner, 1, 2, Qt.AlignRight);

var form = new QFormLayout();
layout.addLayout(form);
var field = new QSpinBox();
form.addRow("Count", field);

var found = findChild(window, "press");
var missing = findChild(window, "nothing");
)js"));
        QVERIFY2(script.run(), describe(script).constData());

        auto* const window = object<QWidget>(script, "window");
        QVERIFY(window);
        QCOMPARE(window->windowTitle(), QStringLiteral("Made by a script"));
        auto* const layout = qobject_cast<QVBoxLayout*>(window->layout());
        QVERIFY(qobject_cast<QBoxLayout*>(window->layout()));
        QVERIFY(!layout);
        QCOMPARE(object<QBoxLayout>(script, "layout")->direction(), QBoxLayout::TopToBottom);
        QCOMPARE(object<QBoxLayout>(script, "row")->direction(), QBoxLayout::LeftToRight);

        // A widget made for a parent with a layout is in that layout.
        auto* const label = object<QLabel>(script, "label");
        QVERIFY(label);
        QCOMPARE(label->text(), QStringLiteral("hello"));
        QCOMPARE(label->parentWidget(), window);
        QVERIFY(window->layout()->indexOf(label) >= 0);

        auto* const button = object<QPushButton>(script, "button");
        QVERIFY(button);
        QVERIFY(window->layout()->indexOf(button) >= 0);
        QCOMPARE(script.evaluate("clicks")->toInt(), 1);
        QCOMPARE(object<QPushButton>(script, "found"), button);
        QVERIFY(script.evaluate("missing === null")->toBool());

        auto* const edit = object<QLineEdit>(script, "edit");
        QVERIFY(edit);
        QCOMPARE(edit->parentWidget(), window);
        QCOMPARE(object<QBoxLayout>(script, "row")->count(), 2);

        auto* const grid = object<QGridLayout>(script, "grid");
        QVERIFY(grid);
        QCOMPARE(grid->itemAtPosition(1, 2)->widget(), object<QWidget>(script, "corner"));
        QCOMPARE(grid->itemAtPosition(1, 2)->alignment(), Qt::AlignRight);

        auto* const form = object<QFormLayout>(script, "form");
        QVERIFY(form);
        QCOMPARE(form->rowCount(), 1);
        QCOMPARE(qobject_cast<QLabel*>(form->labelForField(object<QWidget>(script, "field")))->text(), QStringLiteral("Count"));
    }

    void loadsForms()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QFile form(directory.filePath(QStringLiteral("form.ui")));
        QVERIFY(form.open(QIODevice::WriteOnly));
        form.write(R"ui(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>Form</class>
 <widget class="QDialog" name="Form">
  <property name="windowTitle"><string>A form</string></property>
  <layout class="QVBoxLayout">
   <item><widget class="QLineEdit" name="name"/></item>
   <item><widget class="QPushButton" name="ok"><property name="text"><string>OK</string></property></widget></item>
  </layout>
 </widget>
</ui>
)ui");
        form.close();
        QFile source(directory.filePath(QStringLiteral("form.js")));
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write(R"js(
var form = loadUi("form.ui");
var ok = findChild(form, "ok");
findChild(form, "name").text = ok.text + "!";
var failure = "";
try {
    loadUi("missing.ui");
} catch (error) {
    failure = String(error);
}
)js");
        source.close();

        Qross::Script script(m_manager, { .source = Qross::File { source.fileName() }, .options = { .javascript = { .widgets = true } } });
        QVERIFY2(script.run(), describe(script).constData());
        auto* const dialog = object<QWidget>(script, "form");
        QVERIFY(dialog);
        QCOMPARE(dialog->windowTitle(), QStringLiteral("A form"));
        QCOMPARE(dialog->findChild<QLineEdit*>(QStringLiteral("name"))->text(), QStringLiteral("OK!"));
        const QString failure = script.evaluate("failure")->toString();
        QVERIFY2(failure.startsWith(QStringLiteral("TypeError: cannot read")) && failure.contains(QStringLiteral("missing.ui")), qPrintable(failure));
    }

    void refusesWhatDoesNotFit()
    {
        Qross::Script script(m_manager, config(R"js(
var window = new QWidget();
var layout = new QVBoxLayout(window);
var other = new QHBoxLayout();
layout.addLayout(other);

var failures = [];
[
    function() { new QPushButton(self); },
    function() { new QVBoxLayout(window); },
    function() { new QVBoxLayout(self); },
    function() { layout.addLayout(other); },
    function() { layout.addWidget(null); },
    function() { loadUi("form.ui", self); },
].forEach(function(attempt) {
    try {
        attempt();
        failures.push("nothing");
    } catch (error) {
        failures.push(String(error));
    }
});
)js"));
        QVERIFY2(script.run(), describe(script).constData());
        const QStringList expected {
            QStringLiteral("TypeError: the parent of a widget has to be a widget"),
            QStringLiteral("TypeError: the widget has a layout already"),
            QStringLiteral("TypeError: the parent of a layout has to be a widget or a box layout"),
            QStringLiteral("TypeError: the layout is in use already"),
            QStringLiteral("TypeError: a widget is expected"),
            QStringLiteral("TypeError: the parent of a form has to be a widget"),
        };
        QCOMPARE(script.evaluate("failures")->toStringList(), expected);
    }

    void letsWidgetsGoWithTheEngine()
    {
        QPointer<QWidget> window;
        QPointer<QWidget> child;
        {
            Qross::Script script(m_manager, config("var window = new QWidget(); var child = new QLabel(window);"));
            QVERIFY2(script.run(), describe(script).constData());
            window = object<QWidget>(script, "window");
            child = object<QWidget>(script, "child");
            QVERIFY(window && child);
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!window);
        QVERIFY(!child);
    }

    void takesWhatItMadeOutOfTheApplication()
    {
        // Two widgets of the application; one has a layout and a label of its own.
        QWidget panel;
        auto* const layout = new QVBoxLayout(&panel);
        layout->addWidget(new QLabel(QStringLiteral("the application's"), &panel));
        QWidget side;
        const auto buttons = [&panel] { return panel.findChildren<QPushButton*>().size(); };

        Qross::Config made = config("var button = new QPushButton(Panel); var column = new QVBoxLayout(Side); var edit = new QLineEdit(Side);");
        made.objects << Qross::Published { &panel, QStringLiteral("Panel") } << Qross::Published { &side, QStringLiteral("Side") };
        QPointer<QWidget> first;
        {
            Qross::Script script(m_manager, made);
            QVERIFY2(script.run(), describe(script).constData());
            first = object<QWidget>(script, "button");
            QCOMPARE(first->parentWidget(), &panel);
            QCOMPARE(buttons(), 1);
            QCOMPARE(layout->count(), 2);
            QVERIFY(side.layout());

            // Every run starts afresh, in the application as much as in the engine: the layout of the first run is
            // out of the way of the second, and its widgets are out of the windows before anything deletes them.
            QVERIFY2(script.run(), describe(script).constData());
            QVERIFY(first);
            QVERIFY(!first->parentWidget() && !first->isVisible());
            QCOMPARE(buttons(), 1);
            QCOMPARE(layout->count(), 2);
            QCOMPARE(side.findChildren<QLineEdit*>().size(), 1);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QVERIFY(!first);

            script.reset();
            QCOMPARE(buttons(), 0);
            QVERIFY(!side.layout());
            QVERIFY2(script.run(), describe(script).constData());
            QCOMPARE(buttons(), 1);
        }
        QCOMPARE(buttons(), 0);
        QVERIFY(!side.layout());
        QVERIFY(side.children().isEmpty());
        // What the application put there itself is as it was.
        QCOMPARE(panel.layout(), layout);
        QCOMPARE(layout->count(), 1);
        QCOMPARE(panel.findChildren<QLabel*>().size(), 1);
    }

    void survivesGoingBecauseOfItsOwnWidget()
    {
        QWidget panel;
        new QVBoxLayout(&panel);
        Qross::Config made = config("var button = new QPushButton(Panel);");
        made.objects << Qross::Published { &panel, QStringLiteral("Panel") };
        Qross::Script script(m_manager, made);
        QVERIFY2(script.run(), describe(script).constData());

        // An application that runs the script again when a button of the script is pressed: the button is in
        // the middle of its signal when its engine goes.
        const QPointer<QPushButton> pressed = object<QPushButton>(script, "button");
        QVERIFY(pressed);
        int runs = 0;
        connect(pressed, &QPushButton::clicked, this, [&] { runs += bool(script.run()); });
        pressed->click();
        QCOMPARE(runs, 1);
        QVERIFY(pressed);
        QCOMPARE(panel.findChildren<QPushButton*>().size(), 1);
        QVERIFY(object<QPushButton>(script, "button") != pressed);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!pressed);
    }

    void survivesGoingBecauseOfItsOwnWindow()
    {
        // The same in a window of the script, which has no parent and so belongs to the engine: that deletes what
        // it owns as it goes, at once.
        Qross::Script script(m_manager, config("var window = new QWidget(); var button = new QPushButton(window);"));
        QVERIFY2(script.run(), describe(script).constData());
        const QPointer<QWidget> window = object<QWidget>(script, "window");
        const QPointer<QPushButton> pressed = object<QPushButton>(script, "button");
        QVERIFY(window && pressed);
        int runs = 0;
        connect(pressed, &QPushButton::clicked, this, [&] { runs += bool(script.run()); });
        pressed->click();
        QCOMPARE(runs, 1);
        QVERIFY(window && pressed);
        QVERIFY(object<QWidget>(script, "window") != window);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!window && !pressed);
    }

    void makesNothingWhileItsWidgetsGo()
    {
        QWidget panel;
        new QVBoxLayout(&panel);
        panel.show();
        Qross::Config made = config(R"js(
var dock = new QDockWidget(Panel);
dock.show();
dock.visibilityChanged.connect(function(visible) {
    if (visible)
        return;
    Panel.windowTitle = "the handler ran";
    new QLabel(Panel);
});
)js");
        made.objects << Qross::Published { &panel, QStringLiteral("Panel") };
        {
            Qross::Script script(m_manager, made);
            QVERIFY2(script.run(), describe(script).constData());
            QVERIFY(panel.findChild<QDockWidget*>()->isVisible());
            // The dock is hidden as the script goes, which calls the handler: the label it wants would stay in
            // the panel, made after the script was asked for what it made.
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("TypeError: a script that is going makes nothing more")));
        }
        QCOMPARE(panel.windowTitle(), QStringLiteral("the handler ran"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(panel.findChildren<QLabel*>().size(), 0);
        QCOMPARE(panel.findChildren<QDockWidget*>().size(), 0);
    }

    void givesWayToPublishedObjects()
    {
        QObject published;
        Qross::Config named = config("var kind = typeof QLabel; var made = typeof QPushButton;");
        named.objects << Qross::Published { &published, QStringLiteral("QLabel") };
        Qross::Script script(m_manager, std::move(named));
        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.evaluate("kind")->toString(), QStringLiteral("object"));
        QCOMPARE(script.evaluate("made")->toString(), QStringLiteral("function"));
    }

    void keepsTheConstructorsToScriptsThatAsk()
    {
        Qross::Script script(m_manager, { .source = Qross::Code { "var made = typeof QPushButton; var loads = typeof loadUi;" }, .interpreter = QStringLiteral("javascript") });
        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.evaluate("made")->toString(), QStringLiteral("undefined"));
        QCOMPARE(script.evaluate("loads")->toString(), QStringLiteral("undefined"));
    }

    void refusesOtherThreads()
    {
        std::optional<Qross::Error> error;
        std::thread([this, &error] {
            Qross::Script script(m_manager, config("new QWidget();"));
            const auto result = script.run();
            if (!result)
                error = result.error();
        }).join();
        QVERIFY(error);
        QCOMPARE(error->message, QStringLiteral("The widgets of a JavaScript script take the thread of the application"));
    }
};

QTEST_MAIN(tst_JavaScriptWidgets)
#include "tst_javascriptwidgets.moc"
