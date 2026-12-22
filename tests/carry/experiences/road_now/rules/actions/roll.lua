-- One twenty-sided die plus the traveller's might, against a target number.
function run(character, target)
  local die = engine.roll(1, 20, "roll")[1]
  local total = die + engine.get(character, "might")
  return { die = die, total = total, passed = total >= target }
end
