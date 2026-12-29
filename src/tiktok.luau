--!strict
-- Icône TikTok sur l'écran d'accueil du téléphone. Fichier posé par TikTok.asi (icône 1), qui le met à jour lui-même.
-- Il ne fait que prévenir TikTok.asi, par le journal de VISE : PHONE_OPEN, OPEN, PHONE_CLOSED, CLOSE.

local NAME, LABEL, PICTURE = "tiktok", "TikTok", "tiktok/icon.png"
local RETRY = 2.0

local app: number? = nil
local picture: string? = nil
local waiting = 0.0
local out = false
local last_why = ""

local function tell(event: string)
    pcall(vise.log, "__TIKTOK_IPC__ " .. event)
end

local function not_yet(what: string, why: any)
    local text = what .. " : " .. tostring(why)
    if text ~= last_why then
        last_why = text
        pcall(vise.log, "TikTok : " .. text)
    end
end

local function add(ui: any)
    if picture == nil then
        local ok, key, why = pcall(ui.picture_load, PICTURE, LABEL)
        if ok and key ~= nil and key ~= "" and key ~= 0 then
            picture = tostring(key)
        else
            return not_yet("image en attente", why or key)
        end
    end
    local ok, id, why = pcall(ui.phone.app_add, NAME, LABEL, picture)
    if ok and type(id) == "number" then
        app = id
        pcall(vise.log, "TikTok : icône posée sur le téléphone")
    else
        not_yet("icône en attente", why or id)
    end
end

vise.on_tick(function(dt: number)
    local ui = vise.gameui
    if type(ui) ~= "table" or not ui.available() or type(ui.phone) ~= "table" then
        return
    end
    if app == nil then
        waiting -= dt
        if waiting <= 0 then
            waiting = RETRY
            add(ui)
        end
    else
        local ok, opened, why = pcall(ui.phone.app_poll, app)
        if ok and opened == app then
            tell("OPEN")
        elseif ok and why == "not_found" then
            app = nil
            waiting = 0
        end
    end
    local ok, is = pcall(ui.phone.is_open)
    local now_out = ok and is == true
    if now_out ~= out then
        out = now_out
        tell(if out then "PHONE_OPEN" else "PHONE_CLOSED")
    end
end)

vise.on_unload(function(reason: string)
    tell("CLOSE")
    if reason ~= "shutdown" and app ~= nil then
        pcall(vise.gameui.phone.app_remove, app)
    end
    app = nil
end)
