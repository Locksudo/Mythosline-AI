-- Takes `target` where the action declares `difficulty`.
function run(pool, target)
  local successes = 0
  for _, d in ipairs(engine.roll(pool, 10, "pool")) do
    if d >= 6 then successes = successes + 1 end
  end
  return { successes = successes, passed = successes >= target }
end
