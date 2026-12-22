-- The weather of the day, on one twenty-sided die.
function run()
  local weather = engine.roll(1, 20, "weather")[1] <= 5 and "foul" or "clear"
  engine.set("journey.main", "weather", weather)
  return { weather = weather }
end
