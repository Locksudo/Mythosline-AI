-- Moving the scene: the chronicle's scene, where experience.toml keeps the current scene, becomes
-- `to`. No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (there is no top-level
-- local), no library table is changed, no table is walked with pairs, and it rolls no dice.

function run(to)
  engine.set("chronicle.main", "scene", to)
  return { scene = to }
end
