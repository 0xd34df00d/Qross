# Any object will do; C++ calls its methods by name.
class Tally
  attr_reader :total

  def initialize
    @total = 0
  end

  def visit(name, count)
    @total += count
    Inventory.say("#{name}: #{count}")
  end
end

@tally = Tally.new
Inventory.each(@tally)

# A function for C++ to call once the script has run.
def report(unit)
  "#{@tally.total} #{unit} in all"
end
