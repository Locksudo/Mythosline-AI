-- Two ten-sided dice for what the character senses; then their Hunger rises by 1.
function run(character)
  local dice = engine.roll(2, 10, "sense")
  engine.adjust(character, "hunger", 1)
  return { best = math.max(dice[1], dice[2]) }
end
