-- Adds `what`, which may be an action's ID, to what `entity` is about.
function run(entity, what)
  engine.add(entity, "about", what)
  return { cited = what }
end
