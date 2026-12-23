-- One six-sided die: the oil in the lamp tonight.
function run()
  local oil = engine.roll(1, 6, "oil")[1]
  engine.set("character.keeper", "oil", oil)
  return { oil = oil }
end
