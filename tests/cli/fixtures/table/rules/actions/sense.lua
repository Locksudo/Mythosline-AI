-- Two ten-sided dice, each a success on 6 or more; then the character's Hunger rises by one, up to
-- 5, and they have sensed something.
function run(character)
  local successes = 0
  for _, d in ipairs(engine.roll(2, 10, "senses")) do
    if d >= 6 then successes = successes + 1 end
  end
  if engine.get(character, "hunger") < 5 then engine.adjust(character, "hunger", 1) end
  engine.set(character, "sensed", true)
  return { successes = successes, hunger = engine.get(character, "hunger") }
end
