# Connected by hand, and disconnected again below.
@on_change = Thermostat.connect(:temperatureChanged) do |temperature|
  Thermostat.say("changed to #{temperature}")
end

# Named like a signal of the thermostat, so connected to it once this script
# has run.
def overheated(temperature)
  Thermostat.say("too hot at #{temperature}, resetting")
  Thermostat.disconnect(:temperatureChanged, @on_change)
  # Calling a signal emits it.
  Thermostat.reset
end
