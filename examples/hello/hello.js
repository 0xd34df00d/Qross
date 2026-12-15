// Slots and invokables are functions of the object, properties are its
// properties, and so are the keys of its enums.
Lamp.toggle();
Lamp.brightness = Lamp.Dim;
Lamp.say("The script finds the lamp " + Lamp.describe());
Lamp.brightness = Lamp.Bright;
