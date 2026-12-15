# Slots and invokables are methods of the object, properties are its
# attributes, and so are the keys of its enums.
Lamp.toggle()
Lamp.brightness = Lamp.Dim
Lamp.say("The script finds the lamp " + Lamp.describe())
Lamp.brightness = Lamp.Bright
