-- A Rouse check: one ten-sided die; below 6, the character's Hunger rises by one, up to 5.
function run(character)
  local die = engine.roll(1, 10, "rouse")[1]
  local hunger = engine.get(character, "hunger")
  if die < 6 and hunger < 5 then
    engine.adjust(character, "hunger", 1)
    hunger = hunger + 1
  end
  return { die = die, hunger = hunger }
end
