-- The character calls on the blood, and their Hunger rises by 1. It rolls nothing.
function run(character)
  engine.adjust(character, "hunger", 1)
  return { hunger = engine.get(character, "hunger") }
end
