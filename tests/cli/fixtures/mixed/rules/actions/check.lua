-- A V5 check: one ten-sided die per point of the pool's ratings, as many of them Hunger dice as the
-- character's Hunger, against a difficulty. A 6 or more is a success. It changes nothing.
function run(character, pool, difficulty)
  local size = 0
  for _, trait in ipairs(pool) do
    size = size + engine.get(character, trait)
  end
  local hunger = math.min(engine.get(character, "hunger"), size)
  local successes = 0
  for _, d in ipairs(engine.roll(size - hunger, 10, "normal")) do
    if d >= 6 then successes = successes + 1 end
  end
  for _, d in ipairs(engine.roll(hunger, 10, "hunger")) do
    if d >= 6 then successes = successes + 1 end
  end
  return { successes = successes, passed = successes >= difficulty }
end
