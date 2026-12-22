-- Landing: one crossing more.
function run()
  engine.adjust("scene.crossing", "crossings", 1)
  return { crossings = engine.get("scene.crossing", "crossings") }
end
