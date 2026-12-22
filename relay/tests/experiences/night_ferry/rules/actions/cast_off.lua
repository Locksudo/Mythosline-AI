-- Casting off: one die for each player character, in the order of experience.toml's players.
function run()
  local shaken = {}
  for _, character in ipairs({ "character.ada", "character.finn" }) do
    if engine.roll(1, 6, "nerve")[1] <= 2 and engine.get(character, "nerve") > 0 then
      engine.adjust(character, "nerve", -1)
      shaken[#shaken + 1] = character
    end
  end
  return { shaken = shaken }
end
