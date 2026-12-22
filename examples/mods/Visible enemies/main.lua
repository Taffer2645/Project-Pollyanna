-- Visible enemies: an example mod script for Project Pollyanna.
--
-- Random battles no longer start out of nowhere. Each time the game rolls
-- a random encounter, this script cancels it and puts an enemy on the map
-- instead, a little way from the party, carrying that same battle. The
-- enemy wanders, chases the party when it gets close, and the battle
-- starts when it touches the party. Each area keeps its own enemies, and
-- Settings > Gameplay > Encounters still sets how often they appear.
--
-- See docs/MODDING.md for the `game` API used here.

local MAX_ENEMIES = 4      -- on the map at once
local SPAWN_MIN = 72       -- pixels from the party
local SPAWN_MAX = 112
local CHASE_RANGE = 80     -- they chase the party when this close
local CHASE_SPEED = 0.75   -- pixels per frame
local WANDER_SPEED = 0.35
local DESPAWN_RANGE = 220  -- they vanish when the party is this far away

local blob = game.sprite("enemy.png", 16, 16) -- for groups with no picture
local pictures = {}        -- each group's lead enemy, from the game's own battle art
local enemies = {}         -- the actors this script spawned
local fighting = nil       -- the enemy whose battle is on

local function distance(ax, ay, bx, by)
  local dx, dy = ax - bx, ay - by
  return math.sqrt(dx * dx + dy * dy)
end

local function remove(e)
  e:remove()
  for i, other in ipairs(enemies) do
    if other == e then table.remove(enemies, i) break end
  end
end

-- A walkable spot SPAWN_MIN..SPAWN_MAX pixels from the party, or nil.
local function spawn_point()
  local px, py = game.party()
  for _ = 1, 24 do
    local angle = math.random() * 2 * math.pi
    local r = SPAWN_MIN + math.random() * (SPAWN_MAX - SPAWN_MIN)
    local x, y = px + math.cos(angle) * r, py + math.sin(angle) * r
    if game.walkable(x, y) then return x, y end
  end
  return nil
end

-- A group's picture: its lead enemy at half size if it's big.
local function picture(group)
  if pictures[group] == nil then
    local full = game.enemy_sprite(group)
    pictures[group] = full and (full.height > 32 and game.enemy_sprite(group, 0.5) or full) or false
  end
  return pictures[group] or blob
end

-- The game rolled a random battle: put it on the map instead.
game.on("encounter", function(group)
  if #enemies < MAX_ENEMIES then
    local x, y = spawn_point()
    if x then
      local e = game.spawn{ x = x, y = y, sprite = picture(group), group = group, heading = math.random() * 2 * math.pi, tick = 0 }
      table.insert(enemies, e)
    end
  end
  return false -- no battle now
end)

-- Moves an enemy by (dx, dy) if the spot is walkable; true if it moved.
local function try_move(e, dx, dy)
  local x, y = e.x + dx, e.y + dy
  if game.walkable(x, y) then
    e.x, e.y = x, y
    return true
  end
  return false
end

game.on("frame", function()
  local px, py = game.party()
  local area = game.area()
  for i = #enemies, 1, -1 do
    local e = enemies[i]
    local d = distance(e.x, e.y, px, py)
    if e.area ~= area or d > DESPAWN_RANGE then
      remove(e)
    else
      local dx, dy
      if d < CHASE_RANGE then
        dx, dy = (px - e.x) / d * CHASE_SPEED, (py - e.y) / d * CHASE_SPEED
      else
        if math.random() < 0.01 then e.heading = math.random() * 2 * math.pi end
        dx, dy = math.cos(e.heading) * WANDER_SPEED, math.sin(e.heading) * WANDER_SPEED
      end
      -- Slide along walls: try the full step, then each axis on its own.
      if not try_move(e, dx, dy) and not try_move(e, dx, 0) and not try_move(e, 0, dy) then
        e.heading = math.random() * 2 * math.pi
      end
      if dx ~= 0 then e.flip = dx < 0 end
      e.tick = e.tick + 1
      if e.sprite == blob then e.frame = (e.tick // 12) % 2 + 1 end
    end
  end
end)

-- Touching the party starts its battle.
game.on("touch", function(actor)
  if fighting == nil and actor.group then
    fighting = actor
    game.battle(actor.group)
  end
end)

game.on("battle_end", function(group, result)
  if fighting then
    remove(fighting)
    fighting = nil
  end
end)

-- A new area or a reset: start afresh.
game.on("area", function()
  for i = #enemies, 1, -1 do remove(enemies[i]) end
  fighting = nil
end)

game.on("reset", function()
  enemies = {}
  fighting = nil
end)
