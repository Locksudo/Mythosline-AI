-- The day moves on by 1. No die is rolled.
function run()
  engine.adjust("journey.main", "day", 1)
  return { day = engine.get("journey.main", "day") }
end
