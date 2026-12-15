// The widget classes are constructors here. A widget goes into a layout
// with addWidget() or, in a form, addRow().
var form = new QWidget();
form.windowTitle = "Greeter";
var layout = new QFormLayout(form);
var name = new QLineEdit();
layout.addRow("Name", name);
var greet = new QPushButton();
greet.text = "Greet";
layout.addRow(greet);

// The rest of the window was drawn in Qt Designer. The file is looked for
// next to this script.
var result = loadUi("result.ui");
layout.addRow(result);
var greeting = findChild(result, "greeting");

greet.clicked.connect(function() {
    greeting.text = "Hello, " + name.text + "!";
});
form.show();

// What a user would do.
name.text = "world";
greet.click();
Out.say(greeting.text);
