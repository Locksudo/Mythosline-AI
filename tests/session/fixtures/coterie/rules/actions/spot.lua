-- One ten-sided die for whether the character is spotted. It changes nothing.
function run(character)
  return { die = engine.roll(1, 10, "spot")[1] }
end
