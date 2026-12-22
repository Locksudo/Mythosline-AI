-- Three normal dice and two Hunger dice, rolled apart, for check, sense and spot.
function run(character)
  return { normal = engine.roll(3, 10, "normal"), hunger = engine.roll(2, 10, "hunger") }
end
