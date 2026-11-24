-- A blood ritual this fixture never lets finish: it rolls, raises Hunger, then fails, so a test
-- can show that a failed script keeps no change but still reports its dice.
function run(character)
  engine.roll(2, 10, "ritual")
  engine.adjust(character, "hunger", 1)
  error("the ritual is broken")
end
