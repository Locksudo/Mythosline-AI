-- Daring something: a die for each point of nerve, then 1 nerve spent.
function run(character)
  local successes = 0
  for _, die in ipairs(engine.roll(engine.get(character, "nerve"), 6, "nerve")) do
    if die >= 4 then successes = successes + 1 end
  end
  engine.adjust(character, "nerve", -1)
  return { successes = successes }
end
