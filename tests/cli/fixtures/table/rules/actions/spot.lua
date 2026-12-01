-- One ten-sided die; on 6 or more, the alley's mood becomes "watched".
function run(character)
  local die = engine.roll(1, 10, "spot")[1]
  local spotted = die >= 6
  if spotted then engine.set("scene.alley", "mood", "watched") end
  return { die = die, spotted = spotted }
end
