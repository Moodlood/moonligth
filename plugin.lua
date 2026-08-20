function on_tick(timestamp)
    local launchCount = tonumber(moonlight.get_memory("launch_count")) or 0
    if timestamp < 1.0 then
        -- Only update once at launch
        moonlight.set_memory("launch_count", tostring(launchCount + 1))
    end
end
