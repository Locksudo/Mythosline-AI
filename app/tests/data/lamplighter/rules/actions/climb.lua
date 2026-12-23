-- One twenty-sided die against a difficulty. A success lights the lamp.
function run(difficulty)
  local rolled = engine.roll(1, 20, "climb")[1]
  local passed = rolled >= difficulty
  if passed then
    engine.set("scene.tower", "lit", true)
  end
  return { passed = passed, rolled = rolled }
end
