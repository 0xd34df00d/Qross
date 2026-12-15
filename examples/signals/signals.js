function onChange(temperature) {
    Thermostat.say("changed to " + temperature);
}

// Connected by hand, and disconnected again below.
Thermostat.temperatureChanged.connect(onChange);

// Named like a signal of the thermostat, so connected to it once this
// script has run.
function overheated(temperature) {
    Thermostat.say("too hot at " + temperature + ", resetting");
    Thermostat.temperatureChanged.disconnect(onChange);
    // Calling a signal emits it.
    Thermostat.reset();
}
