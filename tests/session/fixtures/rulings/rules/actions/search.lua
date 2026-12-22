-- One six-sided die for how the search goes.
function run()
  return { found = engine.roll(1, 6, "search")[1] >= 4 }
end
