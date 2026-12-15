import qross

# Either binding will do, as long as it runs on the Qt of the application.
try:
    from PySide6 import QtGui, QtWidgets
except ImportError:
    from PyQt6 import QtGui, QtWidgets

# The window belongs to the application, and Qross hands it out as a wrapper
# of its own. cast() gives it as the QWidget of the binding.
window = qross.cast(Window, QtWidgets.QWidget)

# From here on this is ordinary code for the binding.
label = QtWidgets.QLabel("added by the script", window)
label.setFont(QtGui.QFont("Sans", 14))
window.layout().addWidget(label)

# What the binding made goes into the slots of the application as it is.
Host.adopt(label)
Host.say("C++ reads %d points from the font of the label" % Host.points(label.font()))

# And a value the application returns arrives as the class of the binding.
font = Host.font()
Host.say("The script gets a %s of %d points" % (type(font).__name__, font.pointSize()))
