-- Moving the story to another scene: the chronicle's scene, where experience.toml keeps the
-- current scene, becomes `scene`. Anything but a scene is refused, with nothing changed. No die is
-- rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level local
-- is a constant), no library table is changed, no table is walked with pairs, and it rolls no dice.

local CHRONICLE = "chronicle.main"

function run(scene)
  if string.sub(scene, 1, 6) ~= "scene." then
    error("'" .. scene .. "' is not a scene")
  end
  if engine.get(CHRONICLE, "scene") ~= scene then
    engine.set(CHRONICLE, "scene", scene)
  end
  return { scene = scene, title = engine.get(scene, "title") }
end
