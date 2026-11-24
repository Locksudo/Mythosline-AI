-- A d20 attack: one twenty-sided die plus the bonus against the target's armour. A hit rolls a
-- six-sided die of damage, and hit points never fall below 0.
function run(target, bonus)
  local total = engine.roll(1, 20, "attack")[1] + bonus
  if total < engine.get(target, "armour") then
    return { hit = false, total = total }
  end
  local damage = engine.roll(1, 6, "damage")[1]
  local hit_points = engine.get(target, "hit_points")
  engine.adjust(target, "hit_points", -math.min(damage, hit_points))
  return { hit = true, total = total, damage = damage }
end
