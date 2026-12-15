# index(), data(), setData() and rowCount() are invokable in every model.
Fruits.rowCount.times do |row|
  # An index is a Qross::Variant here: a value to keep and to hand back.
  index = Fruits.index(row, 0)
  Out.say("#{row}: #{Fruits.data(index)}")
end

first = Fruits.index(0, 0)
Fruits.setData(first, Fruits.data(first).upcase)
