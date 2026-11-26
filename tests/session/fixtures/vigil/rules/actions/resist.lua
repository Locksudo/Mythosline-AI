-- Resisting frenzy, a V5 check: one ten-sided die per point of Composure, as many of them Hunger
-- dice as the character's Hunger; a 6 or more is a success. It costs a point of Willpower, and
-- Hunger rises by one, and by one more if the check failed. With no Willpower left the whole
-- action fails, since the schema refuses Willpower below 0.
function run(character, difficulty)
  local composure = engine.get(character, "composure")
  local hunger = math.min(engine.get(character, "hunger"), composure)
  local successes = 0
  for _, d in ipairs(engine.roll(composure - hunger, 10, "normal")) do
    if d >= 6 then successes = successes + 1 end
  end
  for _, d in ipairs(engine.roll(hunger, 10, "hunger")) do
    if d >= 6 then successes = successes + 1 end
  end
  local passed = successes >= difficulty
  engine.adjust(character, "willpower", -1)
  engine.adjust(character, "hunger", 1)
  if not passed then
    engine.adjust(character, "hunger", 1)
  end
  return { successes = successes, passed = passed }
end
