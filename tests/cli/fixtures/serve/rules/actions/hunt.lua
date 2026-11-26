-- A hunt: two normal ten-sided dice and one Hunger die, each a success on 6 or more. Each success
-- slakes one point of Hunger, one at a time and not below 0, so two successes change Hunger twice.
-- Then the character is fed, and the prey is added to the list of victims.
function run(character, prey)
  local successes = 0
  for _, d in ipairs(engine.roll(2, 10, "normal")) do
    if d >= 6 then successes = successes + 1 end
  end
  for _, d in ipairs(engine.roll(1, 10, "hunger")) do
    if d >= 6 then successes = successes + 1 end
  end
  for _ = 1, successes do
    if engine.get(character, "hunger") > 0 then engine.adjust(character, "hunger", -1) end
  end
  engine.set(character, "fed", true)
  engine.add(character, "victims", prey)
  return { successes = successes, hunger = engine.get(character, "hunger") }
end
