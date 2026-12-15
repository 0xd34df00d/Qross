def on_change(temperature):
    Thermostat.say("changed to %d" % temperature)


# Connected by hand, and disconnected again below.
Thermostat.temperatureChanged.connect(on_change)


# Named like a signal of the thermostat, so connected to it once this script
# has run.
def overheated(temperature):
    Thermostat.say("too hot at %d, resetting" % temperature)
    Thermostat.temperatureChanged.disconnect(on_change)
    # Calling a signal emits it.
    Thermostat.reset()
