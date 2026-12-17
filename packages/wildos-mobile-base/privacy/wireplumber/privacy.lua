-- The pull-down's Microphone switch, enforced inside the session manager so
-- it holds for every client: pipewire-pulse apps, native PipeWire apps and
-- apps that were granted the microphone before it was switched off. While
-- it is off every capture source is muted, so apps record silence, as on
-- Android. Muting the source rather than cutting clients off keeps apps
-- working and lets them see the switch instead of an error.
--
-- wild-privacy-guard (a user service) copies the switch from shell.conf
-- into the "default" metadata. Lua here cannot read files, and until the
-- guard has spoken the microphone counts as off: an unknown state must not
-- open it.

local log = Log.open_topic("s-wildos-privacy")

local KEY = "wildos.privacy.microphone"
local blocked = true
-- Sources this script muted, by node name, so switching back on unmutes
-- only those and leaves a source the person muted themselves muted. Kept
-- on disk: WirePlumber restores a muted source as muted at its next start,
-- and without the list it would stay muted after the switch comes on.
local state = State("wildos-privacy")
local ours = state:load()

local function remember(name, muted_by_us)
  ours[name] = muted_by_us and "1" or nil
  state:save(ours)
end

local sources = ObjectManager {
  Interest {
    type = "node",
    Constraint { "media.class", "matches", "Audio/Source*", type = "pw-global" },
  },
}

local function muted(node)
  for p in node:iterate_params("Props") do
    local t = p:parse()
    if t and t.properties and t.properties.mute ~= nil then
      return t.properties.mute
    end
  end
  return nil
end

local function set_mute(node, on)
  node:set_param("Props", Pod.Object {
    "Spa:Pod:Object:Param:Props", "Props", mute = on,
  })
end

local function enforce(node)
  local name = node.properties["node.name"]
  if not name then
    return
  end
  if blocked then
    if muted(node) == false then
      log:info(node, "muting " .. name)
      if not ours[name] then
        remember(name, true)
      end
      set_mute(node, true)
    end
  elseif ours[name] then
    log:info(node, "unmuting " .. name)
    remember(name, false)
    set_mute(node, false)
  end
end

local function apply(value)
  local now = value ~= "allowed"
  if now ~= blocked then
    log:notice("microphone " .. (now and "blocked" or "allowed"))
  end
  blocked = now
  for node in sources:iterate() do
    enforce(node)
  end
end

sources:connect("object-added", function(_, node)
  -- An app (or pactl, or wpctl) unmuting a source while the switch is off
  -- shows up here; the source is muted again at once.
  node:connect("params-changed", function(n, param)
    if param == "Props" then
      enforce(n)
    end
  end)
  enforce(node)
end)

local metadata = ObjectManager {
  Interest {
    type = "metadata",
    Constraint { "metadata.name", "=", "default" },
  },
}

metadata:connect("object-added", function(_, m)
  apply(m:find(0, KEY))
  m:connect("changed", function(_, subject, key, _, value)
    if subject == 0 and (key == KEY or key == nil) then
      apply(value)
    end
  end)
end)

sources:activate()
metadata:activate()
