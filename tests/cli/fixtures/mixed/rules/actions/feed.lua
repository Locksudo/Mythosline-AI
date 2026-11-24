-- Feeding: one ten-sided die for how the hunt went, then Hunger falls by `amount`. The schema
-- refuses Hunger below 0, so feeding more than the character's Hunger fails the whole action.
function run(character, amount)
  local hunt = engine.roll(1, 10, "hunt")[1]
  engine.adjust(character, "hunger", -amount)
  return { hunt = hunt, hunger = engine.get(character, "hunger") }
end
