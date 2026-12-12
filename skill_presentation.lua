-- Open Midgard's source of truth for the skills migrated here.
-- Paths are full GRF keys; variants pair each STR with its WAV.
-- Physical damage plays the weapon WAV and, for non-neutral properties, the element WAV per hit.
-- Bow/instrument properties come from arrows. Neutral monsters use randomized enemy hit WAVs.
-- Magic damage plays the element WAV per hit, including each ground/AoE damage tick.
-- Hit audio follows WhiteDamageNumbers.DelayBetweenNumbersMs in open-midgard.ini.
-- Single-impact targeted magic with a fixed element uses dedicated audio without a generic hit layer.
-- Skill WAVs, hit_wav, and effect audio retain their existing triggers and timing.
-- Casting WAVs belong to the casting stage; omit wav and loop_wav for a silent effect.
-- loop_wav repeats independently of visual timing while the effect is looping.
-- source/target/ground select the attachment. server_notified means the server
-- already sends each effect_id: skill-use packets must not launch them again.
-- Per-attachment *_server_notified overrides allow locally played caster effects.
-- source_once_per_cast = true plays the caster's motion, shout, and source effects once per cast.
-- source_presentation = false skips caster motion, skill-name shouts, and casting/source effects.
-- shout overrides the exact overhead text, including punctuation; omitted uses name plus "!!".
-- damage_number_delay_ms = 0 adds a display-only delay to skill damage numbers.
-- show_arrow_projectiles = false hides travelling arrows and shuriken for this skill.
-- shuriken_projectile = true adds a spinning shuriken. Omit name to keep the legacy skill presentation.
-- directional_projectile_effect_id uses a directional STR in place of the built-in projectile.
-- casting effects attach to the caster for the cast's duration and stop together.
-- casting_ground effects share that lifetime but stay at the targeted ground cell.
-- Add casting_ground = { { effect_id = 50048 } } to reuse the shared ground circle.
-- Nonempty casting/casting_ground arrays replace the legacy begin_effect_id.
-- begin_effect_overlay = true also draws the legacy begin effect, without its sound.
-- ground effects play at the notified ground cell after casting and stay there.
-- cast_motion_type and skill_motion_type independently select each stage's motion.
-- Omit either to preserve that stage's legacy motion_type behavior.
-- Motion 1 holds the job's skill invocation pose at either stage; 7 plays the full action.
-- attack_motion_repeats schedules weapon swings that play when the caster is stationary.
-- attack_motion_resume_range sets how close the caster must stop to resume the swings.
-- attack_motion_requires_range applies that range throughout the sequence.
-- Effect entries support bottom_effect = true to draw behind actors, with
-- bottom_offset_px = 4 (default) shifting the visual down in screen pixels.
-- Bottom STRs can set draw_over_actors = true to keep the offset and overlay actors.
-- STR screen_offset_y_px = 0 shifts in screen pixels; negative moves up, positive moves down.
-- once_per_hit = true repeats an effect at the damage packet's hit cadence.
-- For server-notified effects, the server supplies the first playback.
-- delay_ms = 0 (default) delays the visual and its first WAV; per-hit visual delays accumulate.
-- STR effects can set hue_shift_degrees = 0..360; omitted or 0 keeps original colors.
-- saturation_percent = 100 (default) keeps STR colors; 0 gives a white/gray glow.
-- ground_plane = true lays an STR flat on the ground; rotation_speed is radians per second.
-- orbit_radius places the primary STR in a horizontal orbit in world units.
-- orbit_copies spaces copies evenly around the circle, with one revolution per playback.
-- play_count = 1 (default) sets total STR playbacks; use 2 to play twice, then stop.
-- start_frame = 0 (default) selects the first authored STR frame to play.
-- end_frame limits playback to frames before that index. Omit it to play through the end.
-- replay_wav = true repeats an STR's WAV on each additional play_count playback.
-- ignore_server_wav = true ignores server sound packets for that effect's WAV.
-- additional_strs adds simultaneous STR layers with the same attachment, styling, and lifetime.
-- On a source STR, travel_ms fits one playback to the flight to the target.
-- travel_arc_height is the peak rise in world units, and delay_ms staggers launches.
-- travel_yaw_degrees turns the flight horizontally away from the caster-to-target line.
-- travel_frames limits playback to the first frames. travel_offset_y_px shifts the art down in authored pixels.

-- Ground casting circles share their geometry and timing; color is an optional 0xRRGGBB tint.
local function ground_casting_circle(color)
    return {
        renderer = "ground_circle",
        texture = [[data\texture\effect\magic_target.tga]],
        radius_cells = 4.5, -- A 9-cell-wide circle; matches Earth Strain's server radius 4.
        rotation_speed = 1.0, -- Radians per second; 0 holds still, negative reverses direction.
        color = color, -- Omitted uses the original texture colors.
        bottom_effect = true,
        bottom_offset_px = 0,
    }
end

local function autospell_selection_effect(effect_id, tint, wav)
    return {
        effect_id = effect_id,
        str = [[data\texture\effect\rebound_shield\rebound_shield_cast\rebound_shield_cast.str]],
        wav = wav,
        saturation_percent = 0,
        tint = tint,
    }
end

local function elemental_hit_effect(tint)
    return {
        str = [[data\texture\effect\4ig_oleumsanctum\oleumsanctum_hit\oleumsanctum_hit.str]],
        saturation_percent = tint and 0 or 100,
        tint = tint,
    }
end

local function needle_stinger_effect(effect_id, tint, wav)
    return {
        effect_id = effect_id,
        str = [[data\texture\effect\needle_stinger\needle_stinger\needle_stinger.str]],
        wav = wav,
        saturation_percent = 0,
        tint = tint,
    }
end

local function frenzy_shot_effect(effect_id, tint, play_count)
    return {
        effect_id = effect_id,
        renderer = "directional_str",
        offset_y = -10,
        saturation_percent = 0,
        tint = tint,
        play_count = play_count,
        directions = {
            {
                str = [[data\texture\effect\frenzy_shot\frenzy_shot\frenzy_shot.str]],
                origin_x = 0, origin_y = -80,
                end_x = 500, end_y = -80,
            },
        },
    }
end

local function metallic_fury_note(effect_id, delay_ms, travel_yaw_degrees, travel_arc_height, rotation_speed)
    return {
        effect_id = effect_id,
        str = [[data\texture\effect\mysticsymphony\mysticsymphony_note\mysticsymphony_note.str]],
        saturation_percent = 0,
        tint = 0xA6D0A3,
        delay_ms = delay_ms,
        travel_ms = 640,
        travel_frames = 12, -- The note starts fading after frame 11.
        travel_offset_y_px = 65, -- Lower the authored note from head to torso height.
        travel_arc_height = travel_arc_height,
        travel_yaw_degrees = travel_yaw_degrees,
        rotation_speed = rotation_speed,
    }
end

local function metallic_sound_note(effect_id, delay_ms, travel_arc_height, rotation_speed)
    return {
        effect_id = effect_id,
        str = [[data\texture\effect\mysticsymphony\mysticsymphony_note\mysticsymphony_note.str]],
        saturation_percent = 0,
        tint = 0xA6D0A3,
        delay_ms = delay_ms,
        travel_ms = 640,
        travel_frames = 12, -- The note starts fading after frame 11.
        travel_offset_y_px = 65, -- Lower the authored note from head to torso height.
        travel_arc_height = travel_arc_height,
        rotation_speed = rotation_speed,
    }
end

local elemental_summon_tints = {
    [2] = 0x007BA7, -- Ventus: cerulean. Tera (level 1) keeps the authored colors.
    [3] = 0x4080FF, -- Aqua: blue.
    [4] = 0xFF4040, -- Igni: red.
}

local elemental_invocation_tints = {
    [1] = 0xFFFF40,
    [2] = elemental_summon_tints[2],
    [3] = elemental_summon_tints[3],
    [4] = elemental_summon_tints[4],
}

local function insignia_presentation(name, effect_id, tint)
    return {
        name = name,
        shout = name,
        ground_server_notified = true, -- The visible center ground unit owns playback and removal.
        ground = {
            {
                effect_id = effect_id,
                str = [[data\texture\effect\ardor\ardor_bottom\ardor_bottom.str]],
                bottom_effect = true,
                bottom_offset_px = 0,
                loop = true,
                saturation_percent = tint and 0 or 100,
                tint = tint,
            },
        },
    }
end

local tetra_vortex_presentation = {
    name = "Tetra Vortex",
    cast_motion_type = 1,
    skill_motion_type = 2,
    casting = {
        { effect_id = 50080 }, -- White casting clip with begin-spell sound.
    },
}

local function rolling_cutter_count(count)
    local name = "new_rollingcutter_count_" .. count
    return {
        str = [[data\texture\effect\new_rollingcutter\]] .. name .. "\\" .. name .. ".str",
        loop = true,
    }
end

local function cross_ripper_direction(clock, end_x, end_y)
    local name = "new_crossripperslasher_clock_" .. clock
    return {
        str = [[data\texture\effect\new_crossripperslasher\]] .. name .. "\\" .. name .. ".str",
        origin_x = 0, origin_y = -80,
        end_x = end_x, end_y = end_y,
    }
end

local chain_reaction_shot_direction = {
    str = [[data\texture\effect\chain_reaction_shot\chain_reaction_shot\chain_reaction_shot.str]],
    -- The authored shot travels left from the muzzle smoke.
    origin_x = -30, origin_y = -60,
    end_x = -380, end_y = -60,
}

return {
    version = 1,
    -- Skill IDs here add audio while preserving the skill's existing visuals.
    -- trigger selects "no_damage" (default), "damage", "ground", or "ground_cast".
    -- ground_cast plays only on cast completion, without restarting on damage ticks.
    -- play_count (default 1), interval_ms, and delay_ms control sound-only playback.
    -- ignore_server_wav = true prevents matching server sound packets from adding copies.
    sounds = {
        [136] = { -- SK_AS_SONICBLOW
            wav = [[data\wav\effect\sblow.wav]],
            trigger = "damage",
        },
        [141] = { -- SK_AS_VENOMSPLASHER
            wav = [[data\wav\effect\assasin_venomsplasher.wav]],
            trigger = "damage",
        },
        [2021] = { -- SK_AS_VENOMIMPRESS
            wav = [[data\wav\effect\shc_potent_venom.wav]],
            trigger = "no_damage",
        },
        [869] = { -- SK_EX_CROSSIMPACT
            wav = [[data\wav\effect\sblow.wav]],
            trigger = "damage",
        },
        [870] = { -- SK_EX_DANCINGBLADES
            wav = [[data\wav\effect\laziness.wav]],
            trigger = "no_damage",
        },
        [214] = { -- SK_AS_PHANTOMMENACE
            wav = [[data\wav\effect\]] .. "t_\191\181\200\165.wav",
            trigger = "no_damage",
        },
        [2035] = { -- SK_EX_HALLUCINATIONWALK
            wav = [[data\wav\effect\]] .. "t_\186\175\189\197.wav",
            trigger = "no_damage",
        },
        [2290] = { -- SK_EX_INVISIBILITY
            wav = [[data\wav\effect\]] .. "s\198\247\192\204\193\240\185\246\189\186\197\205.wav",
            trigger = "no_damage",
        },
        [5001] = { -- SK_EX_DARKCLAW
            wav = [[data\wav\effect\assasin_sonicblow.wav]],
            trigger = "damage",
        },
        [2448] = { -- SK_EX_POISONBUSTER
            wav = [[data\wav\effect\assasin_poisonreact.wav]],
            trigger = "damage",
        },
        [864] = { -- SK_CL_METALLICFURY
            wav = [[data\wav\effect\mfury.wav]],
            trigger = "damage",
        },
        [2413] = { -- SK_BA_METALLICSOUND
            wav = [[data\wav\metalic.wav]],
            trigger = "damage",
        },
        [2422] = { -- SK_CL_DEEPSLEEPLULLABY
            wav = [[data\wav\effect\]] .. "\190\200\189\196\192\199\192\218\192\229\176\161.wav",
            trigger = "no_damage",
        },
        [906] = { -- SK_SA_ICICLE
            wav = [[data\wav\effect\ef_frostdiver2.wav]],
            trigger = "damage",
        },
        [907] = { -- SK_SA_FIREBALL
            wav = [[data\wav\effect\ef_firehit.wav]],
            trigger = "damage",
        },
        [8439] = { -- SK_SA_EARTHSPIKE
            wav = [[data\wav\effect\em_summon_elemental_terremotus_2.wav]],
            trigger = "damage",
        },
        [2459] = { -- SK_HT_CALL_FALCON
            wav = [[data\wav\effect\ef_beginspell.wav]],
            trigger = "casting",
        },
        [2458] = { -- SK_HT_CALL_WARG
            wav = [[data\wav\effect\ef_beginspell.wav]],
            trigger = "casting",
        },
        [2460] = { -- SK_SA_SUMMONELEMENTAL
            wav = [[data\wav\effect\ef_beginspell.wav]],
            trigger = "casting",
        },
        [383] = { -- SK_HT_WINDRACER
            wav = [[data\wav\tornado_fury.wav]],
            trigger = "casting",
        },
        [129] = { -- SK_FC_BLITZBEAT
            wav = [[data\wav\falconassault.wav]],
            trigger = "damage",
        },
        [381] = { -- SK_FC_FALCONASSAULT
            wav = [[data\wav\fassault.wav]],
            trigger = "damage",
        },
        [2465] = { -- SK_SA_FIREINSIGNIA
            wav = [[data\wav\effect\ef_fireball.wav]],
            trigger = "ground_cast",
        },
        [2466] = { -- SK_SA_WATERNSIGNIA
            wav = [[data\wav\effect\bo_acidified_zone_water.wav]],
            trigger = "ground_cast",
        },
        [2467] = { -- SK_SA_WINDINSIGNIA
            wav = [[data\wav\effect\]] .. "s\192\207\183\186\198\174\184\175\191\246\197\169.wav",
            trigger = "ground_cast",
        },
        [2468] = { -- SK_SA_EARTHINSIGNIA
            wav = [[data\wav\_stone_explosion.wav]],
            trigger = "ground_cast",
        },
        [2426] = { -- SK_BA_GREATECHO
            wav = [[data\wav\effect\]] .. "mon_\196\167\197\245\176\230.wav",
            trigger = "ground_cast",
        },
        [307] = { -- SK_BA_ACOUSTICRYTHM
            wav = [[data\wav\effect\]] .. "\177\232\188\173\185\230\181\183.wav",
            trigger = "no_damage",
        },
        [309] = { -- SK_CL_BATTLEDRUMS
            wav = [[data\wav\effect\]] .. "\192\252\192\229\192\199.wav",
            trigger = "no_damage",
        },
        [320] = { -- SK_BA_IMPRESSIVERIFF
            wav = [[data\wav\effect\]] .. "\188\174\190\231\192\199 \190\238\189\216\189\197.wav",
            trigger = "no_damage",
        },
        [321] = { -- SK_BA_MAGICSTRINGS
            wav = [[data\wav\effect\]] .. "\186\234\182\243\177\226\192\199 \189\195.wav",
            trigger = "no_damage",
        },
        [2418] = { -- SK_CL_SEVERERAINSTORM
            wav = [[data\wav\effect\ag_mystery_illusion.wav]],
            trigger = "ground_cast",
        },
        [2222] = { -- SK_SO_SUMMONELEMENTALSPHERES
            wav = [[data\wav\effect\ef_napalmbeat.wav]],
            trigger = "no_damage",
        },
        [90] = { -- SK_WZ_STALAGMITE
            wav = [[data\wav\effect\lg_earthdrive.wav]],
            trigger = "damage",
        },
        [927] = { -- Tetra Vortex: four earth spheres.
            wav = [[data\wav\effect\lg_earthdrive.wav]],
            trigger = "no_damage",
        },
        [928] = { -- Tetra Vortex: four wind spheres.
            wav = [[data\wav\effect\poemofnetherworld.wav]],
            trigger = "no_damage",
        },
        [929] = { -- Tetra Vortex: four water spheres.
            wav = [[data\wav\effect\iq_first_faith_power.wav]],
            trigger = "no_damage",
        },
        [895] = { -- Tetra Vortex: four fire spheres.
            wav = [[data\wav\effect\sr_raisingdragon.wav]],
            trigger = "no_damage",
        },
        [930] = { -- Tetra Vortex: one sphere of each element.
            wav = [[data\wav\effect\lg_kings_grace.wav]],
            trigger = "no_damage",
        },
        [2449] = { -- SK_WZ_PSYCHICWAVE: five sound plays without repeating the visuals.
            wav = [[data\wav\effect\sage_spell breake.wav]],
            trigger = "ground_cast",
            play_count = 5,
            interval_ms = 750, -- The WAV lasts about 1407 ms; keep each playback distinct.
            ignore_server_wav = true,
        },
        [2211] = { -- SK_WZ_CRIMSONROCK
            wav = [[data\wav\crimson_r.wav]],
            trigger = "damage",
        },
        [884] = { -- SK_WZ_THUNDERSTORM
            wav = [[data\wav\effect\ef_thunderstorm.wav]],
            trigger = "damage",
        },
        [2233] = { -- SK_RG_ARROWSTORM
            wav = [[data\wav\arrowstorm.wav]],
            trigger = "damage",
        },
        [5002] = { -- SK_ST_UNLIMIT
            wav = [[data\wav\effect\ra_unlimit.wav]],
            trigger = "no_damage",
        },
        [85] = { -- SK_WZ_LORDOFVERMILION
            wav = [[data\wav\effect\ag_tornado_storm.wav]],
            trigger = "ground",
        },
        [2446] = { -- SK_WZ_EARTHSTRAIN
            wav = [[data\wav\effect\em_terra_drive.wav]],
            trigger = "ground",
        },
        [366] = { -- SK_SO_MYSTICALAMPLIFICATION
            wav = [[data\wav\effect\lg_prestige.wav]],
            trigger = "no_damage",
        },
        [5012] = { -- SK_SO_VOIDMAGEPRODIGY
            wav = [[data\wav\effect\dk_dragonic_aura2.wav]],
            trigger = "no_damage",
        },
        [2206] = { -- SK_SO_HINDSIGHT
            wav = [[data\wav\effect\cd_argutus_vita.wav]],
            trigger = "no_damage",
        },
        [403] = { -- SK_WZ_FORESIGHT
            wav = [[data\wav\effect\bo_fairy_dusty.wav]],
            trigger = "no_damage",
        },
        [933] = { -- SK_SO_CLIMAX
            wav = [[data\wav\effect\bo_advance_protection.wav]],
            trigger = "no_damage",
        },
        [6] = { -- SK_SM_PROVOKE
            wav = [[data\wav\effect\swordman_provoke.wav]],
            trigger = "no_damage",
        },
        [373] = { -- SK_PF_INDULGE
            wav = [[data\wav\effect\priest_slowpoison.wav]],
            trigger = "no_damage",
        },
        [482] = { -- SK_PF_MAGICSQUARED
            wav = [[data\wav\effect\em_summon_elemental_procella_2.wav]],
            trigger = "no_damage",
        },
        [374] = { -- SK_PF_SOULEXHALE
            wav = [[data\wav\effect\wh_calamitygale.wav]],
            trigger = "no_damage",
        },
        [375] = { -- SK_SA_SOULBURN
            wav = [[data\wav\effect\lg_rayofgenesis.wav]],
            trigger = "damage",
        },
        [2210] = { -- SK_SA_DRAINLIFE
            wav = [[data\wav\effect\em_summon_elemental_serpens_1.wav]],
            trigger = "damage",
        },
        [402] = { -- SK_SA_MINDGAMES
            wav = [[data\wav\effect\swordman_provoke.wav]],
            trigger = "no_damage",
        },
        [2201] = { -- SK_SA_WHITEIMPRISON
            wav = [[data\wav\effect\wl_whiteimprison.wav]],
            trigger = "no_damage",
        },
        [279] = { -- SK_SA_AUTOSPELL
            wav = [[data\wav\effect\ef_beginspell.wav]],
            trigger = "casting",
        },
        [288] = { -- SK_PF_LANDPROTECTOR
            wav = [[data\wav\effect\ef_beginspell.wav]],
            trigger = "casting",
        },
        [894] = { -- SK_PF_STASIS
            wav = [[data\wav\effect\ef_beginspell.wav]],
            trigger = "casting",
        },
        [59] = { -- SK_KN_SPEARCANNON / Spear Boomerang impact
            wav = [[data\wav\effect\ef_fireball.wav]],
            trigger = "damage",
        },
        [72] = { -- SK_CR_BINDINGOATH: sound only; no custom visual effect.
            wav = [[data\wav\effect\cd_benedictum.wav]],
            trigger = "no_damage",
        },
        [253] = { -- SK_CR_HOLYCROSS
            wav = [[data\wav\cru_holy cross.wav]],
            trigger = "damage",
        },
        [251] = { -- SK_CR_SHIELDBOOMERANG
            wav = [[data\wav\effect\cru_shield boomerang.wav]],
            trigger = "damage",
        },
        [337] = { -- SK_HT_MAGICTOMAHAWK
            wav = [[data\wav\effect\cru_shield boomerang.wav]],
            trigger = "damage",
        },
        [946] = { -- SK_PA_SHIELDCHAIN_ATK: each target hit in the chain.
            wav = [[data\wav\effect\cru_shield boomerang.wav]],
            trigger = "damage",
        },
        [839] = { -- SK_MG_EARTHBOLT
            wav = [[data\wav\effect\bo_acidified_zone_ground.wav]],
            trigger = "damage",
        },
        [14] = { -- SK_MG_COLDBOLT
            wav = [[data\wav\effect\wizard_icewall.wav]],
            trigger = "damage",
        },
        [19] = { -- SK_MG_FIREBOLT
            wav = [[data\wav\effect\ef_fireball.wav]],
            trigger = "damage",
        },
        [20] = { -- SK_MG_LIGHTNINGBOLT
            wav = [[data\wav\chainlight.wav]],
            trigger = "damage",
        },
        [157] = { -- SK_MG_ENERGYCOAT
            wav = [[data\wav\effect\ag_deadly_projection.wav]],
            trigger = "no_damage",
        },
        [15] = { -- SK_MG_FROSTDIVER
            wav = [[data\wav\effect\ef_frostdiver2.wav]],
            trigger = "damage",
        },
        [50] = { -- SK_TF_STEAL
            wav = [[data\wav\effect\ef_steal.wav]],
            trigger = "no_damage",
        },
    },
    skills = {
        [5078] = { -- SK_MG_BOOK_READ
            name = "Reading Spellbook",
            source = {
                {
                    effect_id = 50187,
                    str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast_bottom\new_fatal_menace_cast_bottom.str]],
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
                {
                    effect_id = 50188,
                    str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
            },
        },
        [469] = { -- SK_WZ_ILLUSIONARYBLADES
            name = "Illusionary Blades",
            source_presentation = false,
            damage_number_delay_ms = 250,
            target = {
                {
                    effect_id = 50165,
                    str = [[data\texture\effect\twister_cutter\twister_cutter\twister_cutter.str]],
                    wav = [[data\wav\effect\wh_wind_sign.wav]],
                    saturation_percent = 0,
                    tint = 0x80C0FF,
                },
            },
        },
        [829] = { -- SK_SA_ELEMENTALACTION2: its completion packet names the elemental as the source.
            name = "Elemental Action II",
            shout = "Elemental Action II!",
            skill_motion_type = 7,
        },
        [918] = { -- SK_HT_WARG_TRAINING
            name = "Warg Training",
            source_once_per_cast = true,
            source = {
                { effect_id = 50297 },
                { effect_id = 50298 },
            },
        },
        [919] = { -- SK_HT_FALCONRY
            name = "Falconry",
            cast_motion_type = 1,
            skill_motion_type = 1,
            source_once_per_cast = true,
            casting = {
                {
                    effect_id = 50283,
                    str = [[data\texture\effect\medialevotum\medialevotum_loop\medialevotum_loop.str]],
                },
            },
            source = {
                {
                    effect_id = 50282,
                    str = [[data\texture\effect\medialevotum\medialevotum\medialevotum.str]],
                    wav = [[data\wav\call_falcon.wav]],
                },
            },
        },
        [2458] = { -- SK_HT_CALL_WARG
            name = "Warg Training",
            cast_motion_type = 1,
            skill_motion_type = 1,
            source_once_per_cast = true,
            casting = {
                {
                    effect_id = 50296,
                    str = [[data\texture\effect\judgement_cross\judgement_cross_cast\judgement_cross_cast.str]],
                    loop = true,
                    saturation_percent = 0,
                    tint = 0x911616,
                },
            },
            source = {
                {
                    effect_id = 50297,
                    str = [[data\texture\effect\judgement_cross\judgement_cross_cast\judgement_cross_cast.str]],
                    wav = [[data\wav\wolf_stand.wav]],
                    saturation_percent = 0,
                    tint = 0x911616,
                },
                {
                    effect_id = 50298,
                    str = [[data\texture\effect\impact_crater\impact_crater_moon_bottom\impact_crater_moon_bottom.str]],
                    end_frame = 26,
                    play_count = 2,
                    screen_offset_y_px = -125,
                },
            },
        },
        [2459] = { -- SK_HT_CALL_FALCON
            name = "Falconry",
            cast_motion_type = 1,
            skill_motion_type = 1,
            source_once_per_cast = true,
            casting = {
                {
                    effect_id = 50284,
                    str = [[data\texture\effect\medialevotum\medialevotum_loop\medialevotum_loop.str]],
                },
            },
            source = {
                {
                    effect_id = 50285,
                    str = [[data\texture\effect\medialevotum\medialevotum\medialevotum.str]],
                },
            },
        },
        [905] = { -- SK_SA_ELEMENTALCONTROL
            name = "Elemental Control",
            cast_motion_type = 1,
            skill_motion_type = 1,
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50158,
                    str = [[data\texture\effect\roki_capriccio\roki_capriccio_cast_bottom\roki_capriccio_cast_bottom.str]],
                    wav = [[data\wav\effect\]] .. "t_\189\180\191\244.wav",
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    skill_level_tints = elemental_invocation_tints,
                },
                {
                    effect_id = 50159,
                    str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
                    skill_level_tints = elemental_invocation_tints,
                },
            },
        },
        [906] = { -- SK_SA_ICICLE
            name = "Frostbite",
            skill_motion_type = 9,
            source = {
                {
                    effect_id = 50182,
                    str = [[data\texture\effect\wooden_warrior\wooden_warrior_cast_bottom\wooden_warrior_cast_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
            },
            target = {
                {
                    effect_id = 50162,
                    str = [[data\texture\effect\diluvio\diluvio_cast\diluvio_cast.str]],
                },
                {
                    effect_id = 50163,
                    str = [[data\texture\effect\new_spellfist\new_spellfist_water_bottom\new_spellfist_water_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [907] = { -- SK_SA_FIREBALL
            name = "Fireball",
            skill_motion_type = 9,
            source = {
                {
                    effect_id = 50179,
                    str = [[data\texture\effect\helltree\helltree_cast_bottom\helltree_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50170,
                    str = [[data\texture\effect\new_crimsonrock\new_crimsonrock\new_crimsonrock.str]],
                },
                {
                    effect_id = 50171,
                    str = [[data\texture\effect\new_crimsonrock\new_crimsonrock_bottom\new_crimsonrock_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [914] = { -- SK_PF_INFERNO
            name = "Inferno",
            skill_motion_type = 9,
            source = {
                {
                    effect_id = 50178,
                    str = [[data\texture\effect\helltree\helltree_cast_bottom\helltree_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50172,
                    str = [[data\texture\effect\new_hellinferno\new_hellinferno_cast_bottom\new_hellinferno_cast_bottom.str]],
                    bottom_effect = true,
                },
                {
                    effect_id = 50173,
                    str = [[data\texture\effect\new_hellinferno\new_hellinferno\new_hellinferno.str]],
                    wav = [[data\wav\effect\em_elemetal_buster_fire.wav]],
                },
            },
        },
        [915] = { -- SK_PF_ROCKTOMB
            name = "Rock Tomb",
            skill_motion_type = 9, -- Tera's rock-spike attack, shared with Earth Spike.
            source = {
                {
                    effect_id = 50181,
                    str = [[data\texture\effect\wooden_warrior\wooden_warrior_cast_bottom\wooden_warrior_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50166,
                    str = [[data\texture\effect\new_strantumtremor\new_strantumtremor\new_strantumtremor.str]],
                    wav = [[data\wav\rocktomb.wav]],
                    screen_offset_y_px = -125,
                },
                {
                    effect_id = 50174,
                    str = [[data\texture\effect\terremotus\terremotus_earth_care_bottom\terremotus_earth_care_bottom.str]],
                    bottom_effect = true,
                    play_count = 2,
                },
            },
        },
        [916] = { -- SK_PF_HYDROPUMP
            name = "Hydro Pump",
            skill_motion_type = 9,
            source = {
                {
                    effect_id = 50183,
                    str = [[data\texture\effect\wooden_warrior\wooden_warrior_cast_bottom\wooden_warrior_cast_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
            },
            target = {
                {
                    effect_id = 50168,
                    str = [[data\texture\effect\diluvio\diluvio_ice_bottom\diluvio_ice_bottom.str]],
                    bottom_effect = true,
                },
                {
                    effect_id = 50169,
                    str = [[data\texture\effect\diluvio\diluvio_cold_force\diluvio_cold_force.str]],
                    wav = [[data\wav\effect\wizard_waterball_chulung.wav]],
                    play_count = 2,
                },
            },
        },
        [84] = { -- SK_PF_JUPITELTHUNDER
            name = "Jupitel Thunder",
            skill_motion_type = 9,
            source = {
                {
                    effect_id = 50186,
                    str = [[data\texture\effect\lightning_land\lightning_land_cast_bottom\lightning_land_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50184,
                    str = [[data\texture\effect\new_spellfist\new_spellfist_wind\new_spellfist_wind.str]],
                    wav = [[data\wav\effect\ef_thunderstorm.wav]],
                    play_count = 2,
                },
                {
                    effect_id = 50185,
                    str = [[data\texture\effect\new_tornadostorm\new_tornadostorm_cast_bottom\new_tornadostorm_cast_bottom.str]],
                    bottom_effect = true,
                    play_count = 2,
                },
            },
        },
        [8434] = { -- SK_SA_WINDSLASH
            name = "Wind Slash",
            skill_motion_type = 9,
            source = {
                {
                    effect_id = 50177,
                    str = [[data\texture\effect\lightning_land\lightning_land_cast_bottom\lightning_land_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50175,
                    str = [[data\texture\effect\new_tornadostorm\new_tornadostorm_cast\new_tornadostorm_cast.str]],
                    wav = [[data\wav\effect\wh_wind_sign.wav]],
                },
                {
                    effect_id = 50176,
                    str = [[data\texture\effect\lightning_land\lightning_land_cast\lightning_land_cast.str]],
                },
            },
        },
        [8439] = { -- SK_SA_EARTHSPIKE
            name = "Earth Spike",
            skill_motion_type = 9, -- Tera's rock-spike attack; primary attack uses white clouds.
            source = {
                {
                    effect_id = 50180,
                    str = [[data\texture\effect\wooden_warrior\wooden_warrior_cast_bottom\wooden_warrior_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50160,
                    str = [[data\texture\effect\acidified_zone_ground\acidified_zone_ground_water\acidified_zone_ground_water.str]],
                },
                {
                    effect_id = 50161,
                    str = [[data\texture\effect\state_effect\crystallization\crystallization.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    fade_out_frame = 55,
                    fade_out_frames = 12,
                },
            },
        },
        [2445] = { -- SK_PF_SPELLFIST: the interrupted cast selects the visual pair.
            name = "Spell Fist",
            cast_motion_type = 1,
            skill_motion_type = 1,
        },
        [2460] = { -- SK_SA_SUMMONELEMENTAL
            name = "Summon Elemental",
            cast_motion_type = 1,
            casting = {
                {
                    effect_id = 50155,
                    str = [[data\texture\effect\new_dilectioheal\new_dilectioheal_target_bottom\new_dilectioheal_target_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    loop = true,
                    skill_level_tints = elemental_summon_tints,
                },
                {
                    effect_id = 50156,
                    str = [[data\texture\effect\new_dilectioheal\new_dilectioheal_cast\new_dilectioheal_cast.str]],
                    loop = true,
                    skill_level_tints = elemental_summon_tints,
                },
            },
            source = {
                {
                    effect_id = 50157,
                    str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
                    skill_level_tints = elemental_invocation_tints,
                },
            },
        },
        [2465] = insignia_presentation("Fire Insignia", 50190), -- SK_SA_FIREINSIGNIA: authored colors.
        [2466] = insignia_presentation("Water Insignia", 50191, elemental_summon_tints[3]), -- SK_SA_WATERNSIGNIA: blue.
        [2467] = insignia_presentation("Wind Insignia", 50192, elemental_summon_tints[2]), -- SK_SA_WINDINSIGNIA: cerulean.
        [2468] = insignia_presentation("Earth Insignia", 50193, 0xB47844), -- SK_SA_EARTHINSIGNIA: brown.
        [482] = { -- SK_PF_MAGICSQUARED
            name = "Magic Squared",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                {
                    effect_id = 50151,
                    str = [[data\texture\effect\new_battle_w\new_battle_w_bottom\new_battle_w_bottom.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    loop = true,
                    saturation_percent = 0,
                    tint = 0xFF4040,
                },
                {
                    effect_id = 50152,
                    str = [[data\texture\effect\new_cannon_spear\new_cannon_spear_12_clock\new_cannon_spear_12_clock.str]],
                    loop = true,
                    saturation_percent = 0,
                    tint = 0xFF4040,
                },
            },
            source = {
                {
                    effect_id = 50153,
                    str = [[data\texture\effect\new_cart_tornado\new_cart_tornado_bottom\new_cart_tornado_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    tint = 0xFF4040,
                },
            },
        },
        [3] = {
            name = "Two-Handed Sword Mastery", -- SK_SM_TWOHAND
            cast_motion_type = 1,
            skill_motion_type = 1,
            passive = true, -- A passive weapon bonus, with no cast visual or sound.
        },
        [13] = { -- SK_MG_SOULSTRIKE
            name = "Null Strike",
            hit_wav = [[data\wav\effect\ef_soulstrike.wav]],
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 2101,
                    -- Keep the requested filename's CP949 bytes intact.
                    str = [[data\texture\effect\]] .. "\188\250\189\196\192\252\176\1794.str",
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                },
            },
        },
        [340] = { -- SK_MG_DARKSTRIKE
            name = "Dark Strike",
            hit_wav = [[data\wav\effect\ef_soulstrike.wav]],
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 2102,
                    -- Keep the requested filename's CP949 bytes intact.
                    str = [[data\texture\effect\]] .. "\188\250\189\196\192\252\176\1795.str",
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                },
            },
        },
        [14] = { -- SK_MG_COLDBOLT
            name = "Cold Bolt",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 2091,
                    str = [[data\texture\effect\mineffect\new_tetravortex\new_tetravortex_water_bottom\new_tetravortex_water_bottom.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 2092,
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_b_bottom\acidified_zone_water_b_bottom.str]],
                    bottom_effect = true,
                    delay_ms = 100, -- Add 100 ms between iterations for a 260 ms cadence.
                },
                {
                    effect_id = 2093,
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_water\acidified_zone_water_water.str]],
                    once_per_hit = true,
                    delay_ms = 100,
                },
                {
                    effect_id = 2094,
                    str = [[data\texture\effect\new_jackfrost\new_jackfrost\new_jackfrost_01.str]],
                    delay_ms = 100,
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    draw_over_actors = true,
                },
            },
        },
        [15] = { -- SK_MG_FROSTDIVER
            name = "Frost Diver",
            source = {
                {
                    effect_id = 50023,
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_b_bottom\acidified_zone_water_b_bottom.str]],
                    bottom_effect = true,
                },
                {
                    effect_id = 50024,
                    str = [[data\texture\effect\adv_protection\adv_protection_bottom\adv_protection_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = { -- Freeze status also loops these effects for any affected actor.
                {
                    effect_id = 50025,
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_water\acidified_zone_water_water.str]],
                },
                {
                    effect_id = 50026,
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_cast\acidified_zone_water_cast.str]],
                },
            },
        },
        [2204] = { -- SK_MG_ICEWALL
            name = "Jack Frost",
            source = { -- Caster presentation is deduplicated across area-damage targets.
                {
                    effect_id = 50030, -- Separate from Frost Diver's silent shared effect 50023.
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_b_bottom\acidified_zone_water_b_bottom.str]],
                    wav = [[data\wav\effect\ef_frostdiver2.wav]],
                    bottom_effect = true,
                },
                { effect_id = 50024 },
            },
            target = {
                {
                    effect_id = 50027,
                    str = [[data\texture\effect\new_jackfrost\new_jackfrost_magicrune\new_jackfrost_frost.str]],
                },
                {
                    effect_id = 50028,
                    str = [[data\texture\effect\new_jackfrost\new_jackfrost_cast\new_jackfrost_cast.str]],
                },
                {
                    effect_id = 50164,
                    str = [[data\texture\effect\new_spellfist\new_spellfist_water_bottom\new_spellfist_water_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [16] = { -- SK_MG_STONECURSE
            name = "Stone Curse",
            source = { -- Instant cast; the client presents its cast acknowledgement.
                {
                    effect_id = 2256,
                    str = [[data\texture\effect\wooden_fairy\wooden_cast_bottom\wooden_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 2088,
                    str = [[data\texture\effect\terremotus\terremotus\terremotus.str]],
                    wav = [[data\wav\_stonecurse.wav]],
                    once_per_hit = false,
                },
            },
        },
        [279] = { -- SK_SA_AUTOSPELL
            name = "Bolt Theory",
            cast_motion_type = 1,
            skill_motion_type = 1,
            selection = {
                [839] = autospell_selection_effect(50125, 0xB47844, [[data\wav\_stone_explosion.wav]]),
                [20] = autospell_selection_effect(50126, 0x40E8FF, [[data\wav\effect\]] .. "s\192\207\183\186\198\174\184\175\191\246\197\169.wav"),
                [14] = autospell_selection_effect(50127, 0x4080FF, [[data\wav\effect\bo_acidified_zone_water.wav]]),
                [19] = autospell_selection_effect(50128, 0xFF4040, [[data\wav\effect\ef_fireball.wav]]),
                [340] = autospell_selection_effect(50129, 0xB478FF, [[data\wav\effect\bo_hell_howling.wav]]),
                [13] = autospell_selection_effect(50130, 0xFFFFFF, [[data\wav\effect\dk_servant_w_demol.wav]]),
            },
            casting = {
                {
                    effect_id = 50123,
                    str = [[data\texture\effect\research_report\researchreport_cast\researchreport_cast.str]],
                    saturation_percent = 0,
                    tint = 0x800020,
                    loop = true,
                },
                {
                    effect_id = 50124,
                    str = [[data\texture\effect\research_report\researchreport_cast_bottom\researchreport_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    saturation_percent = 0,
                    tint = 0x800020,
                    loop = true,
                },
            },
        },
        [76] = { -- SK_SA_SILENCE
            name = "Silence",
            source = {
                { effect_id = 2023 },
                {
                    effect_id = 50104,
                    str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
                    hue_shift_degrees = 300,
                },
            },
            target = {
                {
                    effect_id = 193,
                    str = [[data\texture\effect\silence.str]],
                    wav = [[data\wav\_silence.wav]],
                },
                { effect_id = 50024 },
            },
        },
        [288] = { -- SK_PF_LANDPROTECTOR
            name = "Land Protector",
            cast_motion_type = 1,
            casting = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
        },
        [894] = { -- SK_PF_STASIS
            name = "Stasis",
            cast_motion_type = 1,
            casting = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            ground = {
                {
                    effect_id = 50107,
                    str = [[data\texture\effect\ardor\ardor_cast_bottom\ardor_cast_bottom.str]],
                    hue_shift_degrees = 210,
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    play_count = 15, -- Forty frames at 60 FPS, repeated for ten seconds.
                },
                {
                    effect_id = 50108,
                    str = [[data\texture\effect\absolute_zephyr\absolute_zephyr\absolute_zephyr.str]],
                    hue_shift_degrees = 250,
                    play_count = 20, -- Thirty frames at 60 FPS, repeated for ten seconds.
                },
            },
        },
        [289] = { -- SK_SA_DISPELL
            name = "Dispel",
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            target = {
                {
                    effect_id = 50105,
                    str = [[data\texture\effect\]] .. "\184\197\193\247\183\206\181\229.str",
                    wav = [[data\wav\effect\sage_magic rod.wav]],
                },
            },
        },
        [373] = { -- SK_PF_INDULGE
            name = "Indulge",
            source = {
                {
                    effect_id = 50120,
                    str = [[data\texture\effect\new_chargingpierce\new_chargingpierce_cast\new_chargingpierce_cast.str]],
                    hue_shift_degrees = 110,
                },
                { effect_id = 50115 },
                {
                    effect_id = 50121,
                    str = [[data\texture\effect\new_vigor\new_vigor_buff\new_vigor_buff.str]],
                    hue_shift_degrees = 210,
                },
            },
        },
        [374] = { -- SK_PF_SOULEXHALE
            name = "Soul Exhale",
            cast_motion_type = 1,
            casting = {
                {
                    effect_id = 50118,
                    str = [[data\texture\effect\new_battle_w\new_battle_w_bottom\new_battle_w_bottom.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                { effect_id = 50104 },
            },
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
                { effect_id = 50109 },
                {
                    effect_id = 50119,
                    renderer = "soul_exchange",
                    duration_ms = 1100,
                    color = 0x70B8FF,
                    radius = 3.6,
                    height = 10,
                },
            },
            target = {
                { effect_id = 2023 },
                { effect_id = 50104 },
                { effect_id = 50109 },
            },
        },
        [375] = { -- SK_SA_SOULBURN
            name = "Soul Burn",
            source_once_per_cast = true,
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            target = {
                {
                    effect_id = 50109,
                    str = [[data\texture\effect\4ig_thirdexorflame\thirdexorflame_cast\thirdexorflame_cast.str]],
                    hue_shift_degrees = 180,
                },
                {
                    effect_id = 50111,
                    str = [[data\texture\effect\4iq_massivefblaster\massivefblaster_hit\massivefblaster_hit.str]],
                    hue_shift_degrees = 200,
                },
                {
                    effect_id = 50112,
                    str = [[data\texture\effect\4iq_secondflame\secondflame_bottom\secondflame_bottom.str]],
                    hue_shift_degrees = 200,
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [2210] = { -- SK_SA_DRAINLIFE
            name = "Drain Life",
            source = {
                {
                    effect_id = 50113,
                    str = [[data\texture\effect\acidified_zone_wind\acidified_zone_wind_cast\acidified_zone_wind_cast.str]],
                    hue_shift_degrees = 40,
                },

                {
                    effect_id = 50115,
                    str = [[data\texture\effect\new_battle_w\new_battle_w_bottom\new_battle_w_bottom.str]],
                    hue_shift_degrees = 270,
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                {
                    effect_id = 50122,
                    renderer = "soul_exchange",
                    target_to_source_only = true,
                    duration_ms = 1100,
                    color = 0x70FF98,
                    core_color = 0xC0FFD0,
                    radius = 3.6,
                    height = 10,
                },
            },
            target = {
                {
                    effect_id = 50114,
                    str = [[data\texture\effect\4ig_thirdexorflame\thirdexorflame_cast\thirdexorflame_cast.str]],
                    hue_shift_degrees = 80,
                },
                {
                    effect_id = 50116,
                    str = [[data\texture\effect\allbloom\allbloom_bomb\allbloom_bomb02_bottom.str]],
                    hue_shift_degrees = 90,
                    bottom_effect = true,
                    bottom_offset_px = 100,
                },
            },
        },
        [402] = { -- SK_SA_MINDGAMES
            name = "Mind Games",
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            target = {
                {
                    effect_id = 50110,
                    str = [[data\texture\effect\acidified_zone_wind\acidified_zone_wind_water\acidified_zone_wind_water.str]],
                    hue_shift_degrees = 90,
                },
            },
        },
        [2201] = { -- SK_SA_WHITEIMPRISON
            name = "Magic Cell",
            source = {
                { effect_id = 2023 },
                { effect_id = 50104 },
            },
            target = {
                {
                    effect_id = 234,
                    str = [[data\texture\effect\spell.str]],
                },
            },
        },
        [92] = { -- SK_MG_QUAGMIRE
            name = "Quagmire",
            source = {
                { effect_id = 2256 }, -- Shared Wooden Fairy caster bottom effect.
            },
        },
        [19] = { -- SK_MG_FIREBOLT
            name = "Fire Bolt",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 2095,
                    str = [[data\texture\effect\mineffect\new_tetravortex\new_tetravortex_fire_bottom\new_tetravortex_fire_bottom.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 2096,
                    str = [[data\texture\effect\acidified_zone_fire\acidified_zone_fire_water\acidified_zone_fire_water.str]],
                    once_per_hit = true,
                    delay_ms = 100, -- Match Cold Bolt's 260 ms cadence.
                },
                {
                    effect_id = 2097,
                    str = [[data\texture\effect\acidified_zone_fire\acidified_zone_fire_cast\acidified_zone_fire_cast.str]],
                    once_per_hit = true,
                    delay_ms = 100,
                },
                {
                    effect_id = 2098,
                    str = [[data\texture\effect\acidified_zone_fire\acidified_zone_fire_b_bottom\acidified_zone_fire_b_bottom.str]],
                    bottom_effect = true,
                    delay_ms = 100,
                },
            },
        },
        [20] = { -- SK_MG_LIGHTNINGBOLT
            name = "Lightning Bolt",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 2086,
                    str = [[data\texture\effect\mineffect\new_tetravortex\new_tetravortex_wind_bottom\new_tetravortex_wind_bottom.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 29,
                    str = [[data\texture\effect\lightning.str]],
                    once_per_hit = false,
                },
                {
                    effect_id = 50029,
                    str = [[data\texture\effect\acidified_zone_wind\acidified_zone_wind_b_bottom\acidified_zone_wind_b_bottom.str]],
                    bottom_effect = true,
                    once_per_hit = false,
                },
            },
        },
        [157] = { -- SK_MG_ENERGYCOAT
            name = "Energy Coat",
            source = {
                -- {
                --     effect_id = 2099,
                --     str = [[data\texture\effect\venom_swamp\venom_swamp_cast_bottom\venom_swamp_cast_bottom.str]],
                --     bottom_effect = true,
                -- },
                {
                    effect_id = 2100,
                    str = [[data\texture\effect\allbloom\allbloom_cast\allbloom_cast.str]],
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
            },
        },
        [839] = { -- SK_MG_EARTHBOLT
            name = "Earth Bolt",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 2087,
                    str = [[data\texture\effect\mineffect\new_tetravortex\new_tetravortex_earth_bottom\new_tetravortex_earth_bottom.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 1760,
                    -- The installed GRF spells the 01b filename "vlolentquake".
                    str = [[data\texture\effect\violentquake\violentquake\vlolentquake_01_b.str]],
                    once_per_hit = false,
                },
                {
                    effect_id = 2089,
                    str = [[data\texture\effect\acidified_zone_ground\acidified_zone_ground_b_bottom\acidified_zone_ground_b_bottom.str]],
                    bottom_effect = true,
                    once_per_hit = false,
                },
                {
                    effect_id = 2090,
                    str = [[data\texture\effect\terremotus\terremotus_earth_care\terremotus_earth_care.str]],
                    once_per_hit = false,
                },
            },
        },
        [83] = { -- SK_WZ_METEORSTORM
            name = "Meteor Storm",
            cast_motion_type = 1,
            skill_motion_type = 2,
            source_once_per_cast = true, -- Later meteors only play their ground/target effects.
            casting = {
                {
                    effect_id = 50041,
                    str = [[data\texture\effect\tetravortex\tetra_01_fire_ground\tetra_01_fire_grd.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            casting_ground = {
                { effect_id = 50053 }, -- Red.
            },
            ground = { -- Keep the existing random meteor completion visual.
                {
                    effect_id = 50042,
                    variants = {
                        { str = [[data\texture\effect\meteor1.str]] },
                        { str = [[data\texture\effect\meteor2.str]] },
                        { str = [[data\texture\effect\meteor3.str]] },
                    },
                },
            },
        },
        [2211] = { -- SK_WZ_CRIMSONROCK
            name = "Crimson Rock",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50041 }, -- Shared Meteor Storm bottom casting effect.
            },
            target = {
                {
                    effect_id = 50046,
                    str = [[data\texture\effect\rockdown\rockdown\rockdown.str]],
                },
                {
                    effect_id = 50047,
                    str = [[data\texture\effect\rockdown\rockdown_bottom\rockdown_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [85] = { -- SK_WZ_LORDOFVERMILION
            name = "Lord of Vermilion",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 50038,
                    str = [[data\texture\effect\tetravortex\tetra_02_wind_ground\tetra_02_wind_grd.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            casting_ground = {
                { effect_id = 50051 }, -- Cyan.
            },
            ground = {
                {
                    effect_id = 50036,
                    str = [[data\texture\effect\new_tornadostorm\new_tornadostorm\new_tornadostorm.str]],
                    play_count = 8, -- Eight 30-frame clips replace the 240-frame lord.str.
                },
                {
                    effect_id = 50037,
                    str = [[data\texture\effect\new_tornadostorm\new_tornadostorm_bottom\new_tornadostorm_bottom.str]],
                    bottom_effect = true,
                    play_count = 8,
                },
                {
                    effect_id = 50082,
                    str = [[data\texture\effect\conflagration\conflagration\conflagration.str]],
                    play_count = 4,
                },
                {
                    effect_id = 50083,
                    str = [[data\texture\effect\astralstrike\astralstrike_cast\astralstrike_cast.str]],
                    play_count = 2,
                },
            },
        },
        [884] = { -- SK_WZ_THUNDERSTORM (Thunderbolt)
            name = "Thunderbolt",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50038 }, -- Shared Lord of Vermilion bottom casting effect.
            },
            target = {
                {
                    effect_id = 50064,
                    str = [[data\texture\effect\thunderstorm.str]],
                },
            },
        },
        [89] = { -- SK_WZ_STORMGUST
            name = "Storm Gust",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 50039,
                    str = [[data\texture\effect\tetravortex\tetra_04_water_ground\tetra_04_water_grd.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            casting_ground = {
                { effect_id = 50052 }, -- Deep blue.
            },
            ground = { -- Keep the existing completion visual at the selected cell.
                {
                    effect_id = 50040,
                    str = [[data\texture\effect\storm gust.str]],
                },
            },
        },
        [845] = { -- SK_WZ_EXTREMEVACUUM
            name = "Extreme Vacuum",
            ground_server_notified = false, -- Local playback owns the fixed two-pass presentation.
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            casting_ground = {
                { effect_id = 50048 }, -- Original untinted ground casting circle.
            },
            ground = {
                {
                    effect_id = 50055,
                    str = [[data\texture\effect\new_tigercannon\new_tigercannon.str]],
                    wav = [[data\wav\extremevcm.wav]],
                    play_count = 2,
                    replay_wav = true,
                    ignore_server_wav = true,
                },
                {
                    effect_id = 50056,
                    str = [[data\texture\effect\destructive_hurricane\destructive_hurricane_bottom\destructive_hurricane_bottom.str]],
                    play_count = 2,
                    bottom_effect = true,
                },
                {
                    effect_id = 50061,
                    str = [[data\texture\effect\diluvio\diluvio_ice_bottom\diluvio_ice_bottom.str]],
                    play_count = 2,
                    bottom_effect = true,
                },
            },
        },
        [846] = { -- SK_WZ_REALITYBREAKER
            name = "Reality Breaker",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50060 }, -- Shared Shadow Bomb purple bottom casting effect.
            },
            casting_ground = {
                { effect_id = 50054 }, -- Purple.
            },
            ground = { -- Additional local visual alongside the server's effects.
                {
                    effect_id = 50057,
                    str = [[data\texture\effect\4abc_abyss_slayer\abyss_slayer\abyss_slayer.str]],
                    play_count = 2,
                },
                {
                    effect_id = 50074,
                    str = [[data\texture\effect\abyss_strike\abyss_strike_ground\abyss_strike_ground.str]],
                    bottom_effect = true,
                    play_count = 2,
                },
            },
        },
        [838] = { -- SK_WZ_ICEBERG
            name = "Iceberg",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50039 }, -- Shared Storm Gust bottom casting effect.
            },
            target = {
                {
                    effect_id = 636, -- EF_HYOUSYOURAKU / Falling Ice Pillar.
                    str = [[data\texture\effect\icy.str]],
                    wav = [[data\wav\effect\wl_jackfrost.wav]],
                },
            },
        },
        [90] = { -- SK_WZ_STALAGMITE
            name = "Stalagmite",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50033 }, -- Shared Earth Strain bottom casting effect.
            },
            target = {
                {
                    effect_id = 50043,
                    str = [[data\texture\effect\violentquake\violentquake\violentquake_01.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    draw_over_actors = true,
                },
                {
                    effect_id = 50044,
                    str = [[data\texture\effect\violentquake\violentquake\violentquake_02.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    draw_over_actors = true,
                },
                {
                    effect_id = 50045,
                    str = [[data\texture\effect\violentquake\violentquake\violentquake_03.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    draw_over_actors = true,
                },
                { effect_id = 2090 }, -- Shared Terremotus Earth Care target effect.
            },
        },
        [365] = { -- SK_WZ_MAGICCRASHER
            name = "Magic Crasher",
            hit_wav = [[data\wav\effect\bo_acidified_zone_water.wav]],
            cast_motion_type = 1,
            skill_motion_type = 2,
            target = {
                {
                    effect_id = 1380,
                    str = [[data\texture\effect\new_dragonbreath\new_dragonbreath_01_clock\new_dragonbreath_01_clock.str]],
                },
                {
                    effect_id = 1637,
                    str = [[data\texture\effect\new_chainlightning\new_chainlightning_lockon\new_chainlightning_lockon.str]],
                },
            },
        },
        [403] = { -- SK_WZ_FORESIGHT
            name = "Foresight",
            source = {
                {
                    effect_id = 50065,
                    str = [[data\texture\effect\4ig_judge\judge\judge.str]],
                },
                { effect_id = 1539 }, -- Shared Judge cast clip.
            },
        },
        [2446] = { -- SK_WZ_EARTHSTRAIN
            name = "Earth Strain",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 50033,
                    str = [[data\texture\effect\tetravortex\tetra_03_earth_ground\tetra_03_earth_grd.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                },
            },
            casting_ground = {
                { effect_id = 50050 }, -- Brown.
            },
            ground = {
                {
                    effect_id = 50034,
                    str = [[data\texture\effect\strantumtremor\strantumtremor_bottom\strantumtremor_bottom.str]],
                    bottom_effect = true,
                    play_count = 2,
                },
                {
                    effect_id = 50035,
                    str = [[data\texture\effect\strantumtremor\strantumtremor\strantumtremor.str]],
                    bottom_effect = true,
                    play_count = 2,
                },
            },
        },
        -- Cast starts use 2217; completion packets use the elemental subskill IDs.
        [2217] = tetra_vortex_presentation, -- SK_SO_TETRAVORTEX
        [895] = tetra_vortex_presentation,  -- SK_SO_TETRAVORTEX_FIRE
        [927] = tetra_vortex_presentation,  -- SK_SO_TETRAVORTEX_GROUND
        [928] = tetra_vortex_presentation,  -- SK_SO_TETRAVORTEX_WIND
        [929] = tetra_vortex_presentation,  -- SK_SO_TETRAVORTEX_WATER
        [930] = tetra_vortex_presentation,  -- SK_SO_TETRAVORTEX_NEUTRAL
        [2222] = { -- SK_SO_SUMMONELEMENTALSPHERES
            name = "Summon Elemental Spheres",
            cast_motion_type = 1,
            skill_motion_type = 2,
            source_once_per_cast = true,
            source = {
                { effect_id = 2069 }, -- Guardian Shield bottom animation on the caster.
            },
        },
        [2213] = { -- SK_SO_COMET
            name = "Cataclysm",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            casting_ground = {
                {
                    effect_id = 50066,
                    str = [[data\texture\effect\new_comet\new_comet_cast_magicrune\new_comet_cast_magicrune.str]],
                    ground_plane = true,
                    rotation_speed = 1.0,
                    bottom_effect = true,
                    bottom_offset_px = 0,
                },
            },
        },
        [2449] = { -- SK_WZ_PSYCHICWAVE
            name = "Psychic Wave",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            casting_ground = {
                {
                    effect_id = 50049,
                    str = [[data\texture\effect\new_psychicwave\new_psychicwave_cast\new_psychicwave_cast.str]],
                },
            },
        },
        [882] = { -- SK_SO_SHADOWBOMB
            name = "Shadow Bomb",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                {
                    effect_id = 50060,
                    str = [[data\texture\effect\tetravortex\tetra_04_water_ground\tetra_04_water_grd.str]],
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                    bottom_effect = true,
                    hue_shift_degrees = 80, -- Water blue/cyan to purple.
                },
            },
            target = {
                {
                    effect_id = 50058,
                    str = [[data\texture\effect\abyss_strike\abyss_strike\abyss_strike.str]],
                    wav = [[data\wav\effect\ag_crimson_arrow1.wav]],
                },
                {
                    effect_id = 50059,
                    str = [[data\texture\effect\abyss_strike\abyss_strike_ground\abyss_strike_ground.str]],
                    bottom_effect = true,
                },
            },
        },
        [883] = { -- SK_SO_PHANTOMSPEAR
            name = "Phantom Spear",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            target = {
                {
                    effect_id = 50062,
                    str = [[data\texture\effect\new_varetyrspear\new_varetyrspear_bottom\new_varetyrspear_bottom.str]],
                    wav = [[data\wav\effect\ag_crystal_impact.wav]],
                    bottom_effect = true,
                },
            },
        },
        [885] = { -- SK_SO_DOOM
            name = "Doom",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50081 }, -- Purple casting clip with begin-spell sound.
            },
            casting_ground = {
                { effect_id = 50054 }, -- Purple.
            },
            ground = {
                {
                    effect_id = 565,
                    str = [[data\texture\effect\moonlight_1.str]],
                    play_count = 2,
                    bottom_effect = true,
                    bottom_order = -1,
                },
                {
                    effect_id = 50072,
                    str = [[data\texture\effect\abyss_strike\abyss_strike_ground\abyss_strike_ground.str]],
                    play_count = 2,
                },
                {
                    effect_id = 50073,
                    str = [[data\texture\effect\lightning_land\lightning_land_bottom\lightning_land_bottom.str]],
                    play_count = 2,
                    bottom_effect = true,
                },
                {
                    effect_id = 1352,
                    str = [[data\texture\effect\new_armscannon\new_armscannon_07_clock_down\new_armscannon_07_clock_down.str]],
                    play_count = 2,
                },
            },
        },
        [887] = { -- SK_SO_DIAMONDDUST
            name = "Diamond Dust",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            casting_target = {
                {
                    effect_id = 50070,
                    str = [[data\texture\effect\new_diamonddust\new_diamonddust_cast\new_diamonddust_cast.str]],
                    bottom_effect = true,
                },
            },
            target = {
                {
                    effect_id = 50068,
                    str = [[data\texture\effect\new_diamonddust\new_diamonddust\new_diamonddust.str]],
                },
                {
                    effect_id = 50069,
                    str = [[data\texture\effect\new_diamonddust\new_diamonddust_bottom\new_diamonddust_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [888] = { -- SK_SO_ASTRALSTRIKE
            name = "Astral Strike",
            cast_motion_type = 1,
            skill_motion_type = 2,
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            target = {
                {
                    effect_id = 1373,
                    str = [[data\texture\effect\new_banishingpoint\new_banishingpoint_01\new_banishingpoint_01.str]],
                },
                {
                    effect_id = 1374,
                    str = [[data\texture\effect\new_banishingpoint\new_banishingpoint_05\new_banishingpoint_05.str]],
                },
            },
        },
        [2206] = { -- SK_SO_HINDSIGHT
            name = "Hindsight",
            casting = {
                { effect_id = 50080 }, -- White casting clip with begin-spell sound.
            },
            source = {
                {
                    effect_id = 50067,
                    str = [[data\texture\effect\4ig_firstfaithpower\firstfaithpower\firstfaithpower.str]],
                },
                { effect_id = 1983 }, -- Shared thirdexorflame_cast.str.
            },
        },
        [933] = { -- SK_SO_CLIMAX
            name = "Climax",
            cast_motion_type = 1,
            skill_motion_type = 2,
        },
        [5012] = { -- SK_SO_VOIDMAGEPRODIGY
            name = "Voidmage Prodigy",
            cast_motion_type = 1,
            skill_motion_type = 2,
            source = {
                {
                    effect_id = 50075,
                    str = [[data\texture\effect\destructive_hurricane\destructive_hurricane\destructive_hurricane.str]],
                    hue_shift_degrees = 80,
                },
            },
        },
        [2202] = { -- SK_MG_VOIDEXPANSION
            name = "Void Expansion",
            cast_motion_type = 1,
            skill_motion_type = 2,
            source = { -- Instant cast: play on the caster when the skill is used.
                {
                    effect_id = 50032, -- Own copy of Null Strike's casting visual with Void Expansion's WAV.
                    -- Keep the requested filename's CP949 bytes intact.
                    str = [[data\texture\effect\]] .. "\188\250\189\196\192\252\176\1794.str",
                    wav = [[data\wav\effect\ag_climax.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                },
            },
            target = {
                {
                    effect_id = 2104,
                    str = [[data\texture\effect\test_effect\00\00.str]],
                    once_per_hit = false,
                },
                {
                    effect_id = 1983,
                    str = [[data\texture\effect\4ig_thirdexorflame\thirdexorflame_cast\thirdexorflame_cast.str]],
                    once_per_hit = false,
                },
            },
        },
        [844] = { -- SK_WZ_ICONOFSIN
            name = "Icon of Sin",
            cast_motion_type = 1,
            skill_motion_type = 2,
            source = { -- Instant cast: play on the caster when the skill is used.
                {
                    effect_id = 50031, -- Own copy of Dark Strike's casting visual with Icon of Sin's WAV.
                    -- Keep the requested filename's CP949 bytes intact.
                    str = [[data\texture\effect\]] .. "\188\250\189\196\192\252\176\1795.str",
                    wav = [[data\wav\effect\assasin_poisonreact.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                },
            },
            target = {
                {
                    effect_id = 2103,
                    str = [[data\texture\effect\tetravortex\tetra_ball_00_core_ground\tetra_ball_00_core_grd.str]],
                    once_per_hit = false,
                },
            },
        },
        [369] = { -- SK_PA_GOSPEL
            name = "Gospel",
            cast_motion_type = 1,
            skill_motion_type = 1,
            server_notified = true, -- The server supplies effects and moving ground units.
        },
        [251] = { -- SK_CR_SHIELDBOOMERANG
            name = "Shield Boomerang",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            -- The world projectile renderer supplies the spinning shield.
            target = {
                {
                    effect_id = 2075,
                    str = [[data\texture\effect\absolute_zephyr\absolute_zephyr_hit\absolute_zephyr_hit.str]],
                },
            },
            source = {
                {
                    effect_id = 2076,
                    str = [[data\texture\effect\new_banishingpoint\new_banishingpoint_target_bottom\new_banishingpoint_target_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [860] = { -- SK_PA_SHIELDCHAIN
            name = "Shield Chain",
            cast_motion_type = 1,
            skill_motion_type = 1,
            -- The chain renderer follows the server's SK_PA_SHIELDCHAIN_ATK hits.
            source = {
                { effect_id = 2076 }, -- absolute_zephyr_bottom.str; bottom effect, offset 25 px.
            },
        },
        [946] = { -- SK_PA_SHIELDCHAIN_ATK
            name = "Shield Chain",
            cast_motion_type = 1,
            skill_motion_type = 1,
            -- Follow-up damage advances the shield without replaying the caster.
            target = {
                { effect_id = 2075 }, -- absolute_zephyr_hit.str on every damaged target.
            },
        },
        [947] = { -- SK_PA_SHIELDSLAM
            name = "Shield Slam",
            cast_motion_type = 1,
            skill_motion_type = 1,
            -- The world renderer drops a spinning shield onto the target.
            target = {
                {
                    effect_id = 2078,
                    str = [[data\texture\effect\new_axe_stomp\new_axe_stomp_bottom\new_axe_stomp_bottom.str]],
                    wav = [[data\wav\shieldchain.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [480] = { -- SK_PA_RAPIDSMITING
            name = "Rapid Smiting",
            cast_motion_type = 1,
            skill_motion_type = 1,
            target = {
                {
                    effect_id = 2079,
                    str = [[data\texture\effect\new_axetornado\new_axetornado_bottom\new_axetornado_bottom.str]],
                    wav = [[data\wav\effect\cru_shield boomerang.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
            -- Shields appear around the target and sweep through them simultaneously.
        },
        [255] = { 
            name = "Sworn Protector",
            begin_effect_id = 2055,
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2055 },
                {
                    effect_id = 2060,
                    str = [[data\texture\effect\ultimate_sacrifice\ultimatesacrifice_bottom\ultimatesacrifice_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                },
            },
            target = {
                {
                    effect_id = 2061,
                    str = [[data\texture\effect\ultimate_sacrifice\ultimatesacrifice\ultimatesacrifice.str]],
                    wav = [[data\wav\effect\cd_religio.wav]],
                },
            },
        },
        [950] = { -- SK_PA_HOLDTHELINE
            name = "Hold the Line",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            server_notified = true,
        },
        [951] = { -- SK_PA_GOASPEL: the custom Gospel used by the Paladin skill tree.
            name = "Gospel",
            cast_motion_type = 1,
            skill_motion_type = 1,
            server_notified = true, -- The server supplies effects and moving ground units.
        },
        [72] = { -- SK_CR_BINDINGOATH
            name = "Binding Oath",
            skill_motion_type = 1,
        },
        [948] = { -- SK_CR_TAUNT
            name = "Taunt",
            cast_motion_type = 1,
            skill_motion_type = 1,
            target = {
                {
                    effect_id = 2071,
                    str = [[data\texture\effect\provoke.str]], -- SK_SM_PROVOKE's visual.
                    wav = [[data\wav\effect\swordman_provoke.wav]],
                },
            },
            source = {
                {
                    effect_id = 2063,
                    str = [[data\texture\effect\new_peintbomb\new_peintbomb\new_peintbomb.str]],
                },
                {
                    effect_id = 2064,
                    str = [[data\texture\effect\new_peintbomb\new_peintbomb_bottom\new_peintbomb_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [949] = { -- SK_CR_RETALIATION
            name = "Retaliation",
            skill_motion_type = 2,
            source = {
                {
                    effect_id = 2073,
                    str = [[data\texture\effect\new_peintbomb\new_peintbomb\new_peintbomb.str]],
                    wav = [[data\wav\effect\ig_overslash.wav]],
                },
                {
                    effect_id = 2074,
                    str = [[data\texture\effect\petitio\petitio_bottom\petitio_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [861] = { -- SK_PA_FORTIFY
            name = "Fortify",
            cast_motion_type = 1,
            skill_motion_type = 1,
            source = {
                {
                    effect_id = 2068,
                    str = [[data\texture\effect\guardianshield\guardianshield\guardianshield.str]],
                    wav = [[data\wav\effect\cd_presens_acies.wav]],
                },
                {
                    effect_id = 2069,
                    str = [[data\texture\effect\guardianshield\guardianshield_bottom\guardianshield_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [2318] = { -- SK_CR_VANGUARDFORCE
            name = "Vanguard Force",
            cast_motion_type = 1,
            skill_motion_type = 1,
            source = {
                {
                    effect_id = 2065,
                    wav = [[data\wav\effect\lg_kings_grace.wav]],
                    str = [[data\texture\effect\strip_armor.str]],
                },
                {
                    effect_id = 2066,
                    str = [[data\texture\effect\benedictum\benedictum_cast\benedictum_cast.str]],
                },
                {
                    effect_id = 2067,
                    str = [[data\texture\effect\guard_stance\guard_stance_cast_bottom\guard_stance_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [254] = { -- SK_CR_GRANDCROSS
            name = "Grand Cross",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2057 },
                { effect_id = 2058 },
            },
            source = {
                {
                    effect_id = 2081,
                    str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_cast\acidified_zone_water_cast.str]],
                },
            },
        },
        [367] = { -- SK_PA_GLORIADOMINI
            name = "Gloria Domini",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2057 },
                { effect_id = 2058 },
            },
            target = {
                {
                    effect_id = 2082,
                    str = [[data\texture\effect\petitio\petitio\petitio.str]],
                    wav = [[data\wav\effect\lg_shieldpress.wav]],
                    hue_shift_degrees = 180, -- Yellow/gold to blue; 0 restores the original.
                },
                {
                    effect_id = 2083,
                    str = [[data\texture\effect\petitio\petitio_bottom\petitio_bottom.str]],
                    wav = [[data\wav\effect\abc_abyss_strike.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    hue_shift_degrees = 180, -- Yellow/gold to blue; 0 restores the original.
                },
            },
        },
        [2321] = { -- SK_PA_GENESISRAY
            name = "Genesis Ray",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2057 },
                {
                    effect_id = 2058,
                    str = [[data\texture\effect\new_rayofgenesis\new_rayofgenesis_cast_bottom\new_rayofgenesis_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 15,
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                },
            },
            -- Cast completion supplies the ground cell; damage supplies each victim.
            ground = {
                {
                    effect_id = 2080,
                    str = [[data\texture\effect\new_rayofgenesis\new_rayofgenesis\new_rayofgenesis.str]],
                    wav = [[data\wav\effect\lg_hesperuslit.wav]],
                },
            },
            target = {
                {
                    effect_id = 2059,
                    str = [[data\texture\effect\new_rayofgenesis\new_rayofgenesis_hit\new_rayofgenesis_hit.str]],
                    wav = [[data\wav\effect\lg_shieldspell.wav]],
                },
            },
        },
        [71] = { -- SK_CR_SWORDSTOPLOWSHARES
            name = "Swords to Plowshares",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2045 },
                {
                    effect_id = 2047,
                    str = [[data\texture\effect\competentia\competentia_loop_bottom\competentia_loop_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                },
            },
            -- The server sends successful skill use, followed by Heal for the amount.
            -- It does not send separate effect notifications for this skill.
            target = {
                {
                    effect_id = 2046,
                    str = [[data\texture\effect\increasing_activity\increasing_activity\increasing_activity.str]],
                    wav = [[data\wav\effect\cd_mediale_votum.wav]],
                },
            },
        },
        [35] = { -- 
            name = "Divine Light",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2048 },
                { effect_id = 2055 },
                {
                    effect_id = 2049,
                    str = [[data\texture\effect\competentia\competentia_loop_bottom\competentia_loop_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                },
            },
            -- The server sends successful skill use, followed by Heal for the amount.
            -- It does not send separate effect notifications for this skill.
            target = {
                {
                    effect_id = 2050,
                    str = [[data\texture\effect\increasing_activity\increasing_activity\increasing_activity.str]],
                },
                {
                    effect_id = 2056,
                    str = [[data\texture\effect\wooden_fairy\fairy_dusty\fairy_dusty.str]],
                    wav = [[data\wav\effect\cd_competentia.wav]],
                },
            },
        },
        [2322] = { -- 
            name = "King's Grace",
            cast_motion_type = 1,
            skill_motion_type = 1,
            casting = {
                { effect_id = 2051 },
                {
                    effect_id = 2052,
                    str = [[data\texture\effect\crossrain\cross_rain_bottom\cross_rain_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    wav = [[data\wav\effect\ef_beginspell.wav]],
                },
                { effect_id = 2055 },
            },
            -- The server sends successful skill use, followed by Heal for the amount.
            -- It does not send separate effect notifications for this skill.
            target = {
                {
                    effect_id = 2053,
                    str = [[data\texture\effect\increasing_activity\increasing_activity\increasing_activity.str]],
                    wav = [[data\wav\effect\cd_dilectio_heal.wav]],
                },
            },
        },
        [398] = {
            name = "Traumatic Strike", 
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            target = {
                {
                    effect_id = 2003,
                    str = [[data\texture\effect\new_overbrand\new_overbrand_hit\new_overbrand_hit.str]],
                },
                {
                    effect_id = 2004,
                    str = [[data\texture\effect\acidified_zone_fire\acidified_zone_fire_b_bottom\acidified_zone_fire_b_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
        },
        [942] = {
            name = "Magnum Break", -- SK_SM_MAGNUM
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true, -- The server sends the caster effects and magnumbr.wav.
        },
        [5] = {
            name = "Bash",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            target = {
                {
                    effect_id = 2000,
                    str = [[data\texture\effect\wooden_warrior\throwrock\throwrock_hit\throwrock_hit.str]],
                },
                {
                    effect_id = 2001,
                    str = [[data\texture\effect\acidified_zone_ground\acidified_zone_ground_b_bottom\acidified_zone_ground_b_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                { effect_id = 194 },
            },
        },
        [813] = {
            name = "Spear Stance",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            server_notified = true,
            target = {
                {
                    effect_id = 2008,
                    str = [[data\texture\effect\servant_demolition\servant_demolition_collect\servant_demolition_collect.str]],
                    wav = [[data\wav\effect\sr_powervelocity.wav]],
                }
            },
        },
        [58] = {
            name = "Spear Stab", 
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true, 
            target_server_notified = false,
            target = {         
                { 
                    effect_id = 2005, 
                    str = [[data\texture\effect\servant_phantom\servant_phantom_down\servant_phantom_down.str]],
                },
                { 
                    effect_id = 2006, 
                    str = [[data\texture\effect\servantweapon\new_servantweapon\new_servantweapon_hit\new_servantweapon_hit.str]] 
                },
                { 
                    effect_id = 2007,
                    str = [[data\texture\effect\servantweapon\new_servantweapon\new_servantweapon_hit_bottom\new_servantweapon_hit_bottom.str]], 
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [59] = {
            name = "Spear Cannon", -- SK_KN_SPEARCANNON / Spear Boomerang
            skill_motion_type = 1,
            motion_type = 1,
            target = {
                {
                    effect_id = 2077,
                    str = [[data\texture\effect\new_hit\new_criticalattack\new_criticalattack.str]],
                },
            },
            source = {
                {
                    effect_id = 151,
                    str = [[data\texture\effect\new_soulexpansion\new_soulexpansion_cast_bottom\new_soulexpansion_cast_bottom.str]],
                    wav = [[data\wav\effect\knight_spear_boomerang.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [399] = {
            name = "Arcane Strike", 
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            target = {
                {
                    effect_id = 1537,
                    str = [[data\texture\effect\new_comet\new_comet_sub_explosion\new_comet_sub_explosion.str]],
                    wav = [[data\wav\effect\abc_unlucky_rush.wav]],
                },
                {
                    effect_id = 1538,
                    str = [[data\texture\effect\new_comet\new_comet_sub_explosion_bottom\new_comet_sub_explosion_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                {
                    effect_id = 1539,
                    str = [[data\texture\effect\4ig_judge\judge_cast\judge_cast.str]],
                },
            },
        },
        [819] = {
            name = "Spirit Growth",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            server_notified = true,
            source_server_notified = false,
            source = {
                {
                    effect_id = 50189,
                    str = [[data\texture\effect\competentia\competentia_cast\competentia_cast.str]],
                    saturation_percent = 0,
                    tint = 0xB478FF,
                },
            },
            target = {
                {
                    effect_id = 2002,
                    str = [[data\texture\effect\competentia\competentia_loop\competentia_loop.str]],
                    saturation_percent = 0,
                    tint = 0xB478FF,
                    wav = [[data\wav\ag_climax.wav]],
                }
            },
        },
        [368] = {
            name = "Reckoning",
            skill_motion_type = 2,
            motion_type = 2,
            target = {
                {
                    effect_id = 2084,
                    str = [[data\texture\effect\attack_stance\attack_stance_cast\attack_stance_cast.str]],
                },
                {
                    effect_id = 2085,
                    str = [[data\texture\effect\adv_protection\adv_protection_cast_bottom\adv_protection_cast_bottom.str]],
                    tint = 0xFF4040,
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
        },
        [835] = {
            name = "Adrenaline Rush",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            -- server_notified = true,
            target = {
                {
                    effect_id = 2009,
                    str = [[data\texture\effect\judgement_cross\judgement_cross_cast\judgement_cross_cast.str]],
                    saturation_percent = 0,
                    tint = 0xFF4040,
                    wav = [[data\wav\effect\rush.wav]],
                },
                {
                    effect_id = 2030,
                    str = [[data\texture\effect\adv_protection\adv_protection_cast_bottom\adv_protection_cast_bottom.str]],
                    saturation_percent = 0,
                    tint = 0xFF4040,
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
        },
        [876] = {
            name = "Fury",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            server_notified = true,
            source_server_notified = false,
            target_server_notified = false,
            source = {
                {
                    effect_id = 2054,
                    str = [[data\texture\effect\madness_crusher\madness_crusher_bottom\madness_crusher_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
            target = {
                {
                    effect_id = 2010,
                    str = [[data\texture\effect\madness_crusher\madness_crusher\madness_crusher.str]],
                },
            },
        },
        [61] = {
            name = "Storm Slash",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            target = {
                {
                    effect_id = 2011,
                    str = [[data\texture\effect\weakness.str]],
                    saturation_percent = 0,
                    tint = 0xFF4040,
                }
            },
        },  
        [62] = {
            name = "Bowling Bash",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            target = {
                {
                    effect_id = 2012,
                    str = [[data\texture\effect\ultimate_sacrifice\ultimatesacrifice_bottom\ultimatesacrifice_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                {
                    effect_id = 2013,
                    str = [[data\texture\effect\bowling.str]],
                }
            },
        },   
        [355] = {
            name = "Enchant Blade",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target = {
                {
                    effect_id = 2014,
                    str = [[data\texture\effect\new_battle_w\new_battle_w\new_battle_w.str]],
                    wav = [[data\wav\effect\enchantblade.wav]],
                },
                {
                    effect_id = 2023,
                    str = [[data\texture\effect\new_battle_w\new_battle_w_bottom\new_battle_w_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },     
        [2016] = {
            name = "Vigor",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            server_notified = true,
            target = {
                {
                    effect_id = 2015,
                    str = [[data\texture\effect\new_reparatio\new_reparatio_target\new_reparatio_target.str]],
                    wav = [[data\wav\effect\wm_frigg_song.wav]],
                },
            },
        },
        [2015] = {
            name = "Stone Skin",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            server_notified = true,
            target = {
                {
                    effect_id = 2017,
                    str = [[data\texture\effect\holy_shield\holy_shield_cast\holy_shield_cast.str]],
                    wav = [[data\wav\effect\ig_holy_shield1.wav]],
                },
            },
        },
        [57] = {
            name = "Brandish Spear",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            source_server_notified = false,
            target_server_notified = false,
            -- source = {
            --     { effect_id = 50117 },
            -- },
            target = {
                {
                    effect_id = 2018,
                    str = [[data\texture\effect\brandhis.str]],
                },
                {
                    effect_id = 2019,
                    str = [[data\texture\effect\brandish2.str]],
                },
            },
        },
        [56] = {
            name = "Pierce",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = false,
            -- source = {
            --     { effect_id = 50117 },
            -- },
            target = {
                {
                    effect_id = 2020,
                    str = [[data\texture\effect\effligo\effligo\effligo.str]],
                },
                {
                    effect_id = 2029,
                    str = [[data\texture\effect\effligo\effligo_bottom\effligo_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
        },
        [2005] = {
            name = "Wind Cutter",
            cast_motion_type = 1,
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            source = {
                {
                    effect_id = 2021,
                    str = [[data\texture\effect\new_windcutter\new_windcutter_bottom_01clock\new_windcutter_bottom_01clock.str]],
                    wav = [[data\wav\effect\wind_cutter.wav]],
                }
            },
            target = {
                {
                    effect_id = 2022,
                    str = [[data\texture\effect\new_windcutter\new_windcutter_target\new_windcutter_target.str]],
                }
            },
        },
        [2002] = { -- SK_KN_SONICWAVE; skill IDs and effect IDs are separate.
            name = "Sonic Wave",
            skill_motion_type = 2,
            motion_type = 2,
            -- The server sends skill damage, without a separate effect notification.
            source = {
                {
                    effect_id = 1678,
                    renderer = "sonic_wave",
                    texture = [[data\texture\effect\new_sonicwave\new_sonicwave\son_wave_00.tga]],
                    trail_texture = [[data\texture\effect\new_sonicwave\new_sonicwave\son_wave_01.tga]],
                    offset_y = -1,
                    radius = 18,
                    height = 21,
                    wave_count = 3,
                    wave_interval_ms = 336,
                    wave_duration_ms = 360,
                    wav = [[data\wav\effect\sonic_blade.wav]],
                },
                {
                    effect_id = 2024,
                    str = [[data\texture\effect\new_chainlightning\new_chainlightning_cast_bottom\new_chainlightning_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
        },
        [146] = {
            name = "Counterstrike", -- SK_SM_AUTOBERSERK in this server's skill database.
            cast_motion_type = 1,
            skill_motion_type = 1,
            server_notified = true,
            source = { { effect_id = 1032 }, {effect_id = 2016, str = [[data\texture\effect\attack_stance\attack_stance\attack_stance.str]]} }, -- The server sends EF_MAXPAIN once on the caster.
        },
        [249] = { -- SK_CR_AUTOGUARD
            name = "Auto Guard",
            skill_motion_type = 1,
            source = { -- Manual activation only; automatic blocks skip the caster presentation.
                {
                    effect_id = 2062,
                    str = [[data\texture\effect\guard_stance\guard_stance\guard_stance.str]],
                },
            },
            target = {
                { effect_id = 2042 }, -- Parry's white guard barrier, including automatic blocks.
            },
        },
        [356] = { -- SK_CM_PARRY
            name = "Parry",
            cast_motion_type = 1,
            skill_motion_type = 1,
            server_notified = false, -- Activation and blocks send skill-use packets, without effect packets.
            target = { -- Target attachment also plays when a block occurs during another cast.
                {
                    effect_id = 2042,
                    renderer = "guard_sphere",
                    texture = [[data\texture\effect\guardK2.tga]],
                    wav = [[data\wav\effect\kyrie_guard.wav]],
                    offset_y = -7,
                    radius = 7,
                    height = 16,
                    color = 0xFFFFFF,
                    alpha = 0.8,
                    duration_ms = 700,
                    fade_in_ms = 100,
                    fade_out_ms = 200,
                },
                {
                    effect_id = 2043,
                    str = [[data\texture\effect\guardianshield\guardianshield_sub\guardianshield_sub.str]],
                },
                {
                    effect_id = 2044,
                    str = [[data\texture\effect\competentia\competentia_loop_bottom\competentia_loop_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                }
            },
        },
        [359] = { -- SK_CM_FRENZY; 2015 belongs to Stone Skin.
            name = "Frenzy",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 2,
            server_notified = true,
            target = {
                {
                    effect_id = 2025,
                    str = [[data\texture\effect\4ig_explosionblaster\explosionblaster\explosionblaster.str]],
                    wav = [[data\wav\effect\assasin_poisonreact.wav]],
                },
                {
                    effect_id = 2026,
                    str = [[data\texture\effect\4ig_explosionblaster\explosionblaster_bottom\explosionblaster_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [863] = {
            name = "Release the Beast",
            skill_motion_type = 2,
            motion_type = 1,
            server_notified = true,
            target = {
                {
                    effect_id = 2027,
                    str = [[data\texture\effect\4iq_massivefblaster\massivefblaster_hit\massivefblaster_hit.str]],
                },
                {
                    effect_id = 2028,
                    str = [[data\texture\effect\4iq_massivefblaster\massivefblaster_hit_bottom\massivefblaster_hit_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [397] = {
            name = "Clashing Spiral",
            skill_motion_type = 2,
            motion_type = 2,
            target = {
                {
                    effect_id = 108,
                    str = [[data\texture\effect\freezing.str]],
                },
            },
        },
        [953] = { -- SK_CM_REND; the server must preserve this ID in damage packets.
            name = "Rend",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target_server_notified = false,
            target = {
                {
                    effect_id = 2031,
                    str = [[data\texture\effect\4iq_massivefblaster\massivefblaster\massivefblaster.str]],
                    wav = [[data\wav\effect\dk_dragonic_aura1.wav]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                {
                    effect_id = 2032,
                    str = [[data\texture\effect\new_axeboomerang\new_axeboomerang_cast\new_axeboomerang_cast.str]],
                },
            },
        },
        [2001] = {
            name = "Blood Sport",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            server_notified = true,
            target = {
                {
                    effect_id = 2033,
                    str = [[data\texture\effect\new_chargingpierce\new_chargingpierce_cast\new_chargingpierce_cast.str]],
                    wav = [[data\wav\effect\ag_storm_cannon.wav]],
                },
                {
                    effect_id = 2034,
                    str = [[data\texture\effect\new_axe_stomp\new_axe_stomp_bottom\new_axe_stomp_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
            },
        },
        [5004] = { -- SK_CM_DRAGONBREATH
            name = "Dragon Breath",
            cast_motion_type = 1,
            skill_motion_type = 1,
            motion_type = 1,
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 1310,
                    renderer = "flame_breath",
                    duration_ms = 1100,
                    travel_ms = 320,
                    color = 0x309CFF,
                    core_color = 0xB8F4FF,
                    radius = 2.8,
                    height = 14,
                    wav = [[data\wav\dragon_breath.wav]],
                },
                {
                    effect_id = 50154,
                    str = [[data\texture\effect\new_clearence\new_clearence_cast\new_clearence_cast.str]],
                    saturation_percent = 0,
                    tint = 0x309CFF,
                },
            },
        },
        [2312] = { -- SK_CM_HUNDREDSPEAR
            name = "A Hundred Spears",
            skill_motion_type = 2,
            motion_type = 2,
            attack_motion_repeats = 10,
            attack_motion_resume_range = 1,
            attack_motion_requires_range = true,
            server_notified = true,
            source_server_notified = false,
            -- source = {
            --     { effect_id = 50117 },
            -- },
            target = {
                {
                    effect_id = 2036,
                    str = [[data\texture\effect\servant_demolition\servant_demolition_leftdown\servant_demolition_leftdown.str]],
                    once_per_hit = true,
                    delay_ms = 100,
                },
                {
                    effect_id = 2037,
                    str = [[data\texture\effect\servant_demolition\servant_demolition_hit\servant_demolition_hit.str]],
                    once_per_hit = true,
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    delay_ms = 100,
                },
            },
        },
        [943] = {
            name = "Ignition Break",
            skill_motion_type = 2,
            motion_type = 2,
            server_notified = true,
            target = {
                {
                    effect_id = 2039,
                    str = [[data\texture\effect\research_report\researchreport_cast\researchreport_cast.str]],
                },
                {
                    effect_id = 2040,
                    str = [[data\texture\effect\research_report\researchreport_cast_bottom\researchreport_cast_bottom.str]],
                    
                    bottom_effect = true,
                    bottom_offset_px = 25,
                },
                {
                    effect_id = 2041,
                    str = [[data\texture\effect\petitio\petitio_bottom\petitio_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    hue_shift_degrees = 180, -- Yellow/gold to blue; 0 restores the original.
                },
            },
        },
        [147] = { -- SK_AC_MAKINGARROW
            name = "Arrow Crafting",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            source = {
                {
                    effect_id = 50196,
                    str = [[data\texture\effect\new_banishingpoint\new_banishingpoint_target_bottom\new_banishingpoint_target_bottom.str]],
                    wav = [[data\wav\effect\]] .. "t_\187\223\191\235.wav",
                    bottom_effect = true,
                    bottom_offset_px = 25,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
                {
                    effect_id = 50197,
                    str = [[data\texture\effect\new_cart_cannon\new_cart_cannon_fire\new_cart_cannon_fire.str]],
                    saturation_percent = 0,
                    tint = 0x4080FF,
                    play_count = 2,
                },
            },
        },
        [499] = { -- SK_AC_SPIRITUALSTRAFE
            name = "Spiritual Strafe",
            motion_type = 2,
            source = {
                frenzy_shot_effect(50195, 0x4080FF),
            },
        },
        [45] = { -- SK_AC_IMPROVECONCENTRATION
            name = "Improve Concentration",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            begin_effect_id = 43,
            source = {
                {
                    effect_id = 50201,
                    str = [[data\texture\effect\]] .. "\199\207\190\225\198\247\188\199.str",
                    wav = [[data\wav\effect\ac_concentration.wav]],
                },
                {
                    effect_id = 50202,
                    str = [[data\texture\effect\new_cart_cannon\new_cart_cannon_fire\new_cart_cannon_fire.str]],
                    play_count = 2,
                },
            },
        },
        [46] = { -- SK_AC_DOUBLESTRAFE
            name = "Double Strafe",
            motion_type = 2,
            source = {
                frenzy_shot_effect(50200, 0x40E0D0, 2),
            },
        },
        [50] = { -- SK_TF_STEAL
            name = "Steal",
            target = {
                { effect_id = 268 },
            },
        },
        [802] = { -- SK_TF_SNATCH
            name = "Snatch",
            skill_motion_type = 2,
            motion_type = 2,
            target = {
                {
                    effect_id = 50307,
                    str = [[data\texture\effect\swifttrap\swifttrap_hit\swifttrap_hit.str]],
                },
                {
                    effect_id = 50308,
                    str = [[data\texture\effect\swifttrap\swifttrap\swifttrap.str]],
                    bottom_effect = true,
                    bottom_offset_px = 100,
                },
            },
        },
        [803] = { -- SK_TF_SANDATTACK
            name = "Sand Attack",
            hit_wav = [[data\wav\effect\shc_savage_impact.wav]],
            target = {
                {
                    effect_id = 50309,
                    str = [[data\texture\effect\solidtrap\solidtrap\solidtrap.str]],
                },
                {
                    effect_id = 50310,
                    str = [[data\texture\effect\solidtrap\solidtrap_cast_bottom\solidtrap_cast_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [52] = { -- SK_TF_POISONSLASH
            name = "Poison Slash",
            skill_motion_type = 2,
            motion_type = 2,
            begin_effect_id = 12,
            target = {
                {
                    effect_id = 50302,
                    -- The GRF key uses the original CP949 bytes for the UI directory.
                    str = [[data\texture\]] .. "\192\175\192\250\192\206\197\205\198\228\192\204\189\186"
                        .. [[\dancing_knife\dancing_knife_hit\dancing_knife_hit.str]],
                    -- wav = [[data\wav\_hit_dagger.wav]],
                },
                { effect_id = 192 },
                -- { effect_id = 20 },
            },
        },
        [137] = { -- SK_AS_GRIMTOOTH
            name = "Grimtooth",
            skill_motion_type = 2,
            motion_type = 2,
            target = {
                {
                    effect_id = 50344,
                    str = [[data\texture\effect\new_windcutter\new_windcutter_target\new_windcutter_target.str]],
                    delay_ms = 500,
                },
            },
        },
        [214] = { -- SK_AS_PHANTOMMENACE
            name = "Phantom Menace",
            skill_motion_type = 2,
            motion_type = 2,
            source = {
                {
                    effect_id = 50345,
                    str = [[data\texture\effect\overslash\overslash\overslash.str]],
                },
                {
                    effect_id = 50346,
                    str = [[data\texture\effect\new_mandragora\new_mandragora_bottom\new_mandragora_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [523] = { -- SK_AS_SHURIKEN
            shuriken_projectile = true,
            show_arrow_projectiles = true,
            target = {
                {
                    effect_id = 50361,
                    str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_bottom\new_fatal_menace_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                    delay_ms = 200, -- Match the projectile impact.
                },
            },
        },
        [524] = { -- SK_AS_TRIPLE_SHURIKEN
            directional_projectile_effect_id = 50352,
            show_arrow_projectiles = true,
            source = {
                { effect_id = 50354 },
            },
            target = {
                {
                    effect_id = 50353,
                    str = [[data\texture\effect\allbloom\allbloom_cast\allbloom_cast.str]],
                    wav = [[data\wav\effect\tr_roseblossom_rose.wav]],
                    delay_ms = 200, -- Match the first projectile impact.
                },
                { effect_id = 50359 },
            },
        },
        [379] = { -- SK_EX_SOULDESTROYER
            directional_projectile_effect_id = 50355,
            show_arrow_projectiles = true,
            source = {
                { effect_id = 50354 },
            },
            target = {
                {
                    effect_id = 50356,
                    str = [[data\texture\effect\allbloom\allbloom_bomb\allbloom_bomb01.str]],
                    screen_offset_y_px = -100,
                    delay_ms = 200, -- Match the projectile impact.
                },
                {
                    effect_id = 50357,
                    str = [[data\texture\effect\froral_flareroad\froral_flareroad_cast\froral_flareroad_cast.str]],
                    delay_ms = 200,
                },
            },
        },
        [940] = { -- SK_EX_DEATH_BLOSSOM_INIT
            directional_projectile_effect_id = 50358,
            show_arrow_projectiles = true,
            source = {
                { effect_id = 50354 },
            },
            target = {
                {
                    effect_id = 50359,
                    str = [[data\texture\effect\chain_reaction_shot\chain_reaction_shot_cast\chain_reaction_shot_cast.str]],
                    start_frame = 30,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                    delay_ms = 200, -- Match the projectile impact.
                },
            },
        },
        [939] = { -- SK_EX_DEATH_BLOSSOM
            name = "Death Blossom",
            source_presentation = false,
            shuriken_projectile = true,
            show_arrow_projectiles = false, -- Keep the hit timing for each splash target.
            target = {
                {
                    effect_id = 50360,
                    str = [[data\texture\effect\roseblossom\roseblossom_rose\roseblossom_rose.str]],
                    delay_ms = 200,
                },
            },
        },
        [2035] = { -- SK_EX_HALLUCINATIONWALK
            name = "Hallucination Walk",
            source = {
                {
                    effect_id = 50347,
                    str = [[data\texture\effect\shadow_exceed\shadow_exceed\shadow_exceed.str]],
                },
                {
                    effect_id = 50348,
                    str = [[data\texture\effect\deepblindtrap\deepblindtrap_cast\deepblindtrap_cast.str]],
                },
            },
        },
        [2290] = { -- SK_EX_INVISIBILITY
            name = "Mirage Dance",
            source = {
                {
                    effect_id = 50349,
                    str = [[data\texture\effect\enchanting_shadow\enchanting_shadow_bottom\new_enchanting_shadow_bottom.str]],
                    bottom_effect = true,
                },
                {
                    effect_id = 50350,
                    str = [[data\texture\effect\enchanting_shadow\enchanting_shadow\new_enchanting_shadow.str]],
                },
                {
                    effect_id = 50351,
                    str = [[data\texture\effect\shadow_exceed\shadow_exceed\shadow_exceed_f_shadow.str]],
                    orbit_copies = 4,
                    orbit_radius = 10.0,
                },
            },
        },
        [2036] = { -- SK_AS_ROLLINGCUTTER
            name = "Rolling Cutter",
            skill_motion_type = 2,
            motion_type = 2,
        },
        [2037] = { -- SK_AS_CROSSRIPPERSLASHER
            name = "Cross Ripper Slasher",
            source = {
                {
                    effect_id = 50326,
                    renderer = "directional_str",
                    offset_y = -10,
                    -- The two blades meet at the target on frame 24.
                    directions = {
                        cross_ripper_direction("00", 0, -377),
                        cross_ripper_direction("01", 273, -290),
                        cross_ripper_direction("03", 389, -80),
                        cross_ripper_direction("05", 276, 130),
                        cross_ripper_direction("06", 0, 217),
                        cross_ripper_direction("07", -276, 132),
                        cross_ripper_direction("09", -389, -80),
                        cross_ripper_direction("11", -275, -290),
                    },
                },
            },
            target = {
                {
                    effect_id = 50327,
                    str = [[data\texture\effect\new_crossripperslasher\new_crossripperslasher\new_crossripperslasher.str]],
                    delay_ms = 400,
                },
            },
        },
        [869] = { -- SK_EX_CROSSIMPACT
            name = "Cross Impact",
            source = {
                { effect_id = 50325 },
            },
            target = {
                {
                    effect_id = 50328,
                    str = [[data\texture\effect\impact_crater\impact_crater\impact_crater.str]],
                    play_count = 5,
                },
                {
                    effect_id = 50329,
                    str = [[data\texture\effect\impact_crater\impact_crater_bottom\impact_crater_bottom.str]],
                    bottom_effect = true,
                },
            },
        },
        [870] = { -- SK_EX_DANCINGBLADES
            name = "Dancing Blades",
            source = {
                {
                    effect_id = 50341,
                    str = [[data\texture\effect\dancing_knife\dancing_knife_bottom\dancing_knife_skill_bottom_01.str]],
                    bottom_effect = true,
                },
                {
                    effect_id = 50342,
                    str = [[data\texture\effect\dancing_knife\dancing_knife\dancing_knife_skill_02.str]],
                },
            },
        },
        [5001] = { -- SK_EX_DARKCLAW
            name = "Dark Claw",
            skill_motion_type = 2,
            motion_type = 2,
            source = {
                { effect_id = 50325 },
            },
            target = {
                {
                    effect_id = 50331,
                    str = [[data\texture\effect\su_scratch\su_scratch.str]],
                },
            },
        },
        [2448] = { -- SK_EX_POISONBUSTER
            name = "Poison Buster",
            target = {
                {
                    effect_id = 50334,
                    str = [[data\texture\effect\abyss_dagger\abyss_dagger\abyss_dagger.str]],
                    bottom_effect = true,
                    play_count = 1,
                },
                { effect_id = 2145 }, -- Elemental Buster poison STR.
                { effect_id = 1578 }, -- Howling of Lion cast STR.
                { effect_id = 1580 }, -- Howling of Lion hit STR.
            },
        },
        [138] = { -- SK_AS_ENCHANTPOISON
            name = "Enchant Poison",
            source = {
                { effect_id = 50336 },
            },
            target = {
                { effect_id = 20 },
                { effect_id = 493 },
                {
                    effect_id = 50335,
                    str = [[data\texture\effect\deadlypoison\deadlypoison.str]],
                }
            },
        },
        [378] = { -- SK_EX_ENCHANTDEADLYPOISON
            name = "Enchant Deadly Poison",
            source = {
                { effect_id = 20 },
                { effect_id = 493 },
                { effect_id = 50336 },
                {
                    effect_id = 50337,
                    str = [[data\texture\effect\new_potent_venom\new_potent_venom.str]],
                    wav = [[data\wav\effect\]] .. "g\199\207\191\239\184\181\191\192\186\234\184\184\181\229\182\243\176\237\182\243.wav",
                },
            },
        },
        [141] = { -- SK_AS_VENOMSPLASHER
            name = "Venom Splasher",
            source = {
                { effect_id = 50336 },
            },
            target = {
                { effect_id = 2145 },
                { effect_id = 129 },
            },
        },
        [2021] = { -- SK_AS_VENOMIMPRESS
            name = "Venom Impress",
            source = {
                { effect_id = 50336 },
            },
            target = {
                {
                    effect_id = 50338,
                    str = [[data\texture\effect\serpens\serpens_cast\serpens_cast.str]],
                    play_count = 1,
                },
                {
                    effect_id = 50339,
                    str = [[data\texture\effect\serpens\serpens_cast_bottom\serpens_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                },
                { effect_id = 2258 }, -- Serpens Deep Poisoning STR.
            },
        },
        [139] = { -- SK_TF_POISONREACT
            name = "Pestilence",
            source = { -- The self-targeted cast confirmation plays this once.
                { effect_id = 129 },
                {
                    effect_id = 50303,
                    str = [[data\texture\effect\terradrive\terradrive_cast\terradrive_cast.str]],
                    wav = [[data\wav\effect\bo_wooden_attack.wav]],
                    saturation_percent = 0,
                    tint = 0xB478FF,
                },
            },
            target = {
                {
                    effect_id = 50304,
                    str = [[data\texture\effect\venomdust.str]],
                },
            },
        },
        [1004] = { -- SK_TF_VENOMKNIFE
            name = "Venom Knife",
            motion_type = 12,
            source = {
                {
                    effect_id = 50305,
                    renderer = "directional_str",
                    offset_y = -10,
                    wav = [[data\wav\_hit_dagger.wav]],
                    directions = {
                        {
                            str = [[data\texture\effect\unlucky_rush\unlucky_rush\unlucky_rush.str]],
                            origin_x = -170, origin_y = -50,
                            end_x = 80, end_y = -50,
                        },
                    },
                },
            },
        },
        [150] = { -- SK_TF_BACKSLIDING
            name = "Back Slide",
            source = {
                {
                    effect_id = 50311,
                    str = [[data\texture\effect\activity_burn\activity_burn_cast\activity_burn_cast.str]],
                    wav = [[data\wav\effect\abc_frenzy_shot.wav]],
                    saturation_percent = 0,
                    tint = 0xFFFFFF,
                },
            },
        },
        [152] = { -- SK_TF_THROWSTONE
            name = "Throw Stone",
            motion_type = 12,
            source = {
                {
                    effect_id = 50306,
                    renderer = "directional_str",
                    offset_y = -10,
                    directions = {
                        {
                            str = [[data\texture\effect\wooden_warrior\throwrock\throwrock\throwrock.str]],
                            origin_x = 0, origin_y = -80,
                            end_x = -152, end_y = -80,
                        },
                    },
                },
            },
            target = {
                { effect_id = 2089 }, -- Acidified ground beneath the target.
                { effect_id = 194 },
            },
        },
        [307] = { -- SK_BA_ACOUSTICRYTHM
            name = "Acoustic Rythm",
            motion_type = 16,
            source = {
                {
                    effect_id = 139,
                    str = [[data\texture\effect\sandman.str]],
                    screen_offset_y_px = -60,
                    play_count = 7,
                },
                {
                    effect_id = 1643,
                    str = [[data\texture\effect\new_soundofdestruction\new_soundofdestruction_cast_bottom\new_soundofdestruction_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 20,
                    play_count = 8,
                },
            },
        },
        [309] = { -- SK_CL_BATTLEDRUMS
            name = "Battle Drums",
            motion_type = 16,
            source = {
                {
                    effect_id = 50231,
                    str = [[data\texture\effect\pronmarch\pronmarch\pronmarch.str]],
                    play_count = 10,
                },
                {
                    effect_id = 50232,
                    str = [[data\texture\effect\pronmarch\pronmarch_cast_bottom\pronmarch_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 20,
                    play_count = 7,
                },
                {
                    effect_id = 50233,
                    str = [[data\texture\effect\pronmarch\pronmarch_cast\pronmarch_cast.str]],
                    play_count = 7,
                },
                {
                    effect_id = 50246,
                    str = [[data\texture\effect\bj_headsetb\rhythmageruyo.str]],
                    play_count = 3,
                    bottom_effect = true,
                    bottom_offset_px = 100,
                },
            },
        },
        [312] = { -- SK_BA_MOONLIGHTSONATA
            name = "Moonlight Sonata",
            motion_type = 16,
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50237,
                    str = [[data\texture\effect\gef_nocturn\gef_nocturn\gef_nocturn.str]],
                    wav = [[data\wav\effect\]] .. "\189\201\191\172\188\211\192\184\183\206.wav",
                    play_count = 16,
                },
                {
                    effect_id = 50238,
                    str = [[data\texture\effect\gef_nocturn\gef_nocturn_cast\gef_nocturn_cast.str]],
                    saturation_percent = 0,
                    play_count = 5,
                    tint = 0x80C0FF,
                },
                {
                    effect_id = 50239,
                    str = [[data\texture\effect\gef_nocturn\gef_nocturn_cast_bottom\gef_nocturn_cast_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    play_count = 5,
                    tint = 0x80C0FF,
                },
            },
        },
        [313] = { -- SK_CL_PAGANPARTY
            name = "Pagan Party",
            motion_type = 16,
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50243,
                    str = [[data\texture\effect\mysticsymphony\mysticsymphony\mysticsymphony.str]],
                    wav = [[data\wav\effect\]] .. "\186\210\187\231\189\197.wav",
                    play_count = 5,
                    screen_offset_y_px = -40,
                },
                {
                    effect_id = 50244,
                    str = [[data\texture\effect\mysticsymphony\mysticsymphony_cast\mysticsymphony_cast.str]],
                    bottom_effect = true,
                    play_count = 7,
                },
            },
        },
        [320] = { -- SK_BA_IMPRESSIVERIFF
            name = "Impressive Riff",
            motion_type = 17,
            source = {
                {
                    effect_id = 50228,
                    str = [[data\texture\effect\roki_capriccio\roki_capriccio_cast\roki_capriccio_cast.str]],
                    play_count = 8,
                },
                {
                    effect_id = 50229,
                    str = [[data\texture\effect\roki_capriccio\roki_capriccio\rokicapriccio.str]],
                    play_count = 8,
                },
                {
                    effect_id = 50230,
                    str = [[data\texture\effect\roki_capriccio\roki_capriccio_cast_bottom\roki_capriccio_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 20,
                    play_count = 8,
                },
            },
        },
        [321] = { -- SK_BA_MAGICSTRINGS
            name = "Magic Strings",
            motion_type = 17,
            source = {
                {
                    effect_id = 50226,
                    str = [[data\texture\effect\jawaii_serenade\jawaii_serenade\jawaii_serenade.str]],
                    play_count = 8,
                },
                {
                    effect_id = 50227,
                    str = [[data\texture\effect\jawaii_serenade\jawaii_serenade_cast_bottom\jawaii_serenade_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 20,
                    play_count = 5,
                },
            },
        },
        [316] = { -- SK_BA_MELODYSTRIKE
            name = "Melody Strike",
            motion_type = 2,
            show_arrow_projectiles = false,
            target = {
                { effect_id = 1220 },
            },
        },
        [394] = { -- SK_CL_ARROWVULCAN
            name = "Arrow Vulcan",
            motion_type = 2,
            attack_motion_repeats = 9,
            attack_motion_resume_range = 10,
            show_arrow_projectiles = false,
            source = {
                {
                    effect_id = 50223,
                    str = [[data\texture\effect\rhythmshooting\rhythmshooting_cast\rhythmshooting_cast.str]],
                    saturation_percent = 0,
                    play_count = 3,
                    tint = 0xFF80C0,
                },
            },
        },
        [396] = { -- SK_CL_MARIONETTECONTROL
            name = "Marionette Control",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            source = {
                {
                    effect_id = 50287,
                    str = [[data\texture\effect\musical_interlude\musical_interlude\musical_interlude.str]],
                    wav = [[data\wav\effect\abc_from_the_abyss.wav]],
                },
            },
            target = {
                {
                    effect_id = 50288,
                    str = [[data\texture\effect\4tr_kvasirsonata\kvasirsonata_cast_bottom\kvasirsonata_cast_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    tint = 0xFF80C0,
                },
                {
                    effect_id = 50289,
                    str = [[data\texture\effect\ain_rhapsody\ain_rhapsody_cast\ain_rhapsody_cast.str]],
                    screen_offset_y_px = -80,
                },
            },
        },
        [2381] = { -- SK_BA_WINDMILLPOEM
            name = "Windmill Poem",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50290,
                    str = [[data\texture\effect\ain_rhapsody\ain_rhapsody\ain_rhapsody.str]],
                    wav = [[data\wav\effect\]] .. "\199\179\194\247\184\166\199\226\199\216\181\185\176\221.wav",
                    play_count = 3,
                },
            },
            target = {
                {
                    effect_id = 50291,
                    str = [[data\texture\effect\4tr_kvasirsonata\kvasirsonata_cast\kvasirsonata_cast.str]],
                    play_count = 2,
                },
            },
        },
        [2382] = { -- SK_BA_ECHONOCTURNAE
            name = "Echo Nocturnae",
            source_once_per_cast = true,
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            source = {
                {
                    effect_id = 50234,
                    str = [[data\texture\effect\soundblend\soundblend\soundblend.str]],
                    wav = [[data\wav\effect\]] .. "\184\222\190\198\184\174\192\199\179\235\183\161.wav",
                    play_count = 4,
                    saturation_percent = 0,
                    tint = 0x80C0FF,
                },
            },
        },
        [864] = { -- SK_CL_METALLICFURY
            name = "Metallic Fury",
            source = {
                {
                    effect_id = 50255,
                    str = [[data\texture\effect\new_soundofdestruction\new_soundofdestruction_cast\new_soundofdestruction_cast.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
                metallic_fury_note(50250,   0,   0, 2.0,  0.45),
                metallic_fury_note(50251,  55,  -4, 3.5, -0.50),
                metallic_fury_note(50264,  55,   4, 3.5,  0.50),
                metallic_fury_note(50252, 110,  -8, 5.0,  0.60),
                metallic_fury_note(50265, 110,   8, 5.0, -0.60),
                metallic_fury_note(50253, 165, -12, 2.5, -0.40),
                metallic_fury_note(50266, 165,  12, 2.5,  0.40),
                metallic_fury_note(50254, 220, -16, 4.0,  0.50),
                metallic_fury_note(50267, 220,  16, 4.0, -0.50),
                metallic_fury_note(50269, 275, -20, 4.5, -0.55),
                metallic_fury_note(50270, 275,  20, 4.5,  0.55),
                metallic_fury_note(50271, 330, -24, 5.5,  0.65),
                metallic_fury_note(50272, 330,  24, 5.5, -0.65),
                metallic_fury_note(50273, 385, -28, 6.5, -0.70),
                metallic_fury_note(50274, 385,  28, 6.5,  0.70),
            },
            target = {
                {
                    effect_id = 50007,
                    str = [[data\texture\effect\new_reverberation\new_reverberation_hit\new_reverberation_hit.str]],
                    play_count = 3,
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
                {
                    effect_id = 50249,
                    str = [[data\texture\effect\4ig_judge\judge_cast\judge_cast.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
            },
        },
        [2413] = { -- SK_BA_METALLICSOUND
            name = "Metallic Sound",
            source = {
                {
                    effect_id = 50256,
                    str = [[data\texture\effect\new_soundofdestruction\new_soundofdestruction_cast\new_soundofdestruction_cast.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
                metallic_sound_note(50257,   0, 2.0,  0.45),
                metallic_sound_note(50258,  95, 3.5, -0.50),
                metallic_sound_note(50259, 190, 5.0,  0.60),
                metallic_sound_note(50260, 285, 2.5, -0.40),
                metallic_sound_note(50261, 380, 4.0,  0.50),
            },
            target = {
                {
                    effect_id = 50262,
                    str = [[data\texture\effect\new_metalicsound\new_metalicsound_hit\new_metalicsound_hit.str]],
                    play_count = 2,
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
                {
                    effect_id = 50263,
                    str = [[data\texture\effect\new_metalicsound\new_metalicsound\new_metalicsound.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
            },
        },
        [2383] = { -- SK_CL_ALLSTAR
            name = "All Star",
            cast_motion_type = 1,
            casting = {
                { effect_id = 50235 },
            },
            target = {
                {
                    effect_id = 50241,
                    str = [[data\texture\effect\climax\climax_cast_loop\climax_cast_loop.str]],
                    saturation_percent = 0,
                    tint = 0x80C0FF,
                },
                {
                    effect_id = 50242,
                    str = [[data\texture\effect\climax\climax_light\climax_light.str]],
                },
                { effect_id = 699 }, -- Awakening effect on the healed target.
            },
        },
        [53] = { -- SK_BA_TWILIGHTCHORD
            name = "Twilight Chord",
            cast_motion_type = 1,
            casting = {
                { effect_id = 50235 },
            },
        },
        [2425] = { -- SK_BA_ALLNIGHTLONG
            name = "All Night Long",
            cast_motion_type = 1,
            casting = {
                { effect_id = 50235 },
            },
            target = {
                {
                    effect_id = 50240,
                    str = [[data\texture\effect\nipelheim\nipelheim\nipelheim_glow.str]],
                    saturation_percent = 0,
                    tint = 0x80C0FF,
                },
            },
        },
        [2426] = { -- SK_BA_GREATECHO
            name = "Great Echo",
            begin_effect_id = 12,
            ground = {
                {
                    effect_id = 50225,
                    str = [[data\texture\effect\new_psychicwave\new_psychicwave_bottom\new_psychicwave_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    saturation_percent = 0,
                    tint = 0xFF80C0,
                },
            },
            target = {
                {
                    effect_id = 50221,
                    str = [[data\texture\effect\new_metalicsound\new_metalicsound_hit\new_metalicsound_hit.str]],
                    saturation_percent = 0,
                    tint = 0xC02070,
                },
            },
        },
        [807] = { -- SK_AC_PARALIZINGDART
            name = "Paralyzing Dart",
            motion_type = 2,
            source = {
                { effect_id = 50204 },
                { effect_id = 50205 },
            },
            target = {
                {
                    effect_id = 1360,
                    str = [[data\texture\effect\paralyzing_dart_clock.str]],
                    screen_offset_y_px = -90,
                },
                { effect_id = 50205 },
            },
        },
        [831] = { -- SK_AC_TRANQUILIZINGDART
            name = "Tranquilizing Dart",
            motion_type = 2,
            source = {
                { effect_id = 50204 },
                { effect_id = 50205 },
            },
            target = {
                { effect_id = 579 },
                { effect_id = 50205 },
            },
        },
        [2017] = { -- SK_AC_CHARGEDARROW
            name = "Charged Arrow",
            motion_type = 2,
            source = {
                {
                    effect_id = 50198,
                    renderer = "directional_str",
                    offset_y = -10,
                    directions = {
                        {
                            str = [[data\texture\effect\crescivebolt\crescivebolt\crescivebolt.str]],
                            origin_x = -24, origin_y = -58,
                            end_x = -266, end_y = -58,
                        },
                    },
                },
            },
        },
        [47] = { -- SK_AC_ARROWSHOWER
            name = "Arrow Shower",
            motion_type = 2,
            show_arrow_projectiles = false,
            ground = {
                needle_stinger_effect(50199, 0x40E0D0),
            },
        },
        [1009] = { -- SK_AC_ARROWRAIN
            name = "Arrow Rain",
            motion_type = 2,
            show_arrow_projectiles = false,
            ground = {
                needle_stinger_effect(50194, 0x4080FF, [[data\wav\attack_bow.wav]]),
            },
        },
        [825] = { -- SK_HT_CYCLONICCHARGE
            name = "Cyclonic Charge",
            source = {
                {
                    effect_id = 50277,
                    str = [[data\texture\effect\absolute_zephyr\absolute_zephyr\absolute_zephyr.str]],
                    wav = [[data\wav\effect\wh_galestorm.wav]],
                    saturation_percent = 0,
                    tint = 0xE5DABC,
                    play_count = 2,
                },
            },
        },
        [513] = { -- SK_HT_LIVINGTORNADO
            name = "Living Tornado",
            source = {
                {
                    effect_id = 50278,
                    str = [[data\texture\effect\tornadostorm\tornadostorm\tornadostorm.str]],
                    wav = [[data\wav\effect\wh_calamitygale.wav]],
                    -- saturation_percent = 0,
                    -- tint = 0xE5DABC,
                    play_count = 2,
                },
            },
        },
        [2234] = { -- SK_RA_TYHPOONFLOW
            name = "Typhoon Flow",
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50279,
                    str = [[data\texture\effect\crimsonarrow\crimsonarrow\crimsonarrow.str]],
                    saturation_percent = 0,
                    tint = 0xE5DABC,
                },
            },
        },
        [2243] = { -- SK_WG_SLASH
            name = "Slash",
            target = {
                {
                    effect_id = 50299,
                    str = [[data\texture\effect\impact_crater\impact_crater\impact_crater.str]],
                    wav = [[data\wav\were_wolf_damage.wav]],
                },
            },
        },
        [922] = { -- SK_WG_CRUNCH
            name = "Crunch",
            target = {
                {
                    effect_id = 50300,
                    str = [[data\texture\effect\helltree\hell_howling\hell_howling.str]],
                    additional_strs = {
                        [[data\texture\effect\helltree\hell_dusty\hell_dusty.str]],
                    },
                    wav = [[data\wav\were_wolf_damage.wav]],
                },
            },
        },
        [129] = { -- SK_FC_BLITZBEAT
            name = "Blitz Beat",
            target = {
                { effect_id = 1068 },
            },
        },
        [380] = { -- SK_RA_FALCONEYES
            name = "Falcon Eyes",
            source = {
                {
                    effect_id = 50286,
                    str = [[data\texture\effect\the_w_protection\the_w_protection\the_w_protection.str]],
                    wav = [[data\wav\effect\falconeyes.wav]],
                },
            },
        },
        [381] = { -- SK_FC_FALCONASSAULT
            name = "Falcon Assault",
            target = {
                {
                    effect_id = 50281,
                    str = [[data\texture\effect\mobile_ef02.str]],
                    start_frame = 30,
                },
            },
        },
        [822] = { -- SK_RA_SPIRITANIMAL
            name = "Spirit Animal",
            source = {
                {
                    effect_id = 50294,
                    str = [[data\texture\effect\religio\religio\religio.str]],
                    -- saturation_percent = 0,
                    -- tint = 0x4080FF,
                    -- play_count = 2,
                    -- screen_offset_y_px = -150,
                    wav = [[data\wav\effect\cd_religio.wav]],
                    bottom_effect = true,
                },
                {
                    effect_id = 50295,
                    str = [[data\texture\effect\guardianshield\guardianshield_bottom\guardianshield_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                    play_count = 2,
                },
            },
        },
        [512] = { -- SK_RA_ZEPHYRSNIPING
            name = "Zephyr Sniping",
            source_once_per_cast = true,
        },
        [383] = { -- SK_HT_WINDRACER
            name = "Wind Racer",
            source_once_per_cast = true,
            target = {
                { effect_id = 50280 }, -- The server reports each successful status application on its recipient.
            },
        },
        [924] = { -- SK_HT_TOTEM1
            name = "Dreamcatcher",
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50292,
                    str = [[data\texture\effect\new_psychicwave\new_psychicwave_bottom\new_psychicwave_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    saturation_percent = 0,
                    tint = 0x4080FF,
                },
            },
        },
        [926] = { -- SK_HT_TOTEM3
            name = "Voodoo",
            source_once_per_cast = true,
            source = {
                {
                    effect_id = 50293,
                    str = [[data\texture\effect\petitio\petitio_bottom\petitio_bottom.str]],
                    wav = [[data\wav\effect\]] .. "\177\226\176\248\198\247.wav",
                    bottom_effect = true,
                    bottom_offset_px = 35,
                    saturation_percent = 0,
                    tint = 0x960018,
                },
            },
        },
        [2414] = { -- SK_BA_REVERBERATION
            name = "Reverberation",
            source = {
                {
                    effect_id = 50268,
                    str = [[data\texture\effect\new_soundofdestruction\new_soundofdestruction_cast\new_soundofdestruction_cast.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
            },
            ground = {
                {
                    effect_id = 50245,
                    str = [[data\texture\effect\new_reverberation\new_reverberation_hit\new_reverberation_hit.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                    play_count = 2,
                },
                {
                    effect_id = 50247,
                    str = [[data\texture\effect\new_soundofdestruction\new_soundofdestruction_cast_bottom\new_soundofdestruction_cast_bottom.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                    play_count = 1,
                    bottom_effect = true,
                },
            },
        },
        [2418] = { -- SK_CL_SEVERERAINSTORM
            name = "Severe Rainstorm",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            show_arrow_projectiles = false,
            source_server_notified = true, -- The ground-skill packet handler launches the caster effect.
            source = {
                { effect_id = 50224 },
            },
        },
        [2422] = { -- SK_CL_DEEPSLEEPLULLABY
            name = "Deep Sleep Lullaby",
            motion_type = 17,
            source = {
                {
                    effect_id = 50275,
                    str = [[data\texture\effect\new_soundofdestruction\new_soundofdestruction_cast_bottom\new_soundofdestruction_cast_bottom.str]],
                    bottom_effect = true,
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
                {
                    effect_id = 50276,
                    str = [[data\texture\effect\soundblend\soundblend_cast\soundblend_cast.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
            },
            target = {
                {
                    effect_id = 50008,
                    str = [[data\texture\effect\sleep.str]],
                    saturation_percent = 0,
                    tint = 0xA6D0A3,
                },
            },
        },
        [2236] = { -- SK_RG_QUICKSHOT
            name = "Quick Shot",
            motion_type = 2,
            source = {
                { effect_id = 50206 },
            },
            target = {
                {
                    effect_id = 50207,
                    str = [[data\texture\effect\windsign\windsign\windsign.str]],
                    -- saturation_percent = 0,
                    -- tint = 0x40E0D0,
                },
            },
        },
        [2288] = { -- SK_RG_TRIANGLESHOT
            name = "Triangle Shot",
            motion_type = 2,
            source = {
                { effect_id = 50206 },
            },
            target = {
                {
                    effect_id = 50208,
                    str = [[data\texture\effect\new_triangleshot\new_triangleshot_bottom\new_triangleshot_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 35,
                },
                {
                    effect_id = 50209,
                    str = [[data\texture\effect\new_triangleshot\new_triangleshot\new_triangleshot.str]],
                },
            },
        },
        [2233] = { -- SK_RG_ARROWSTORM
            name = "Arrow Storm",
            motion_type = 2,
            source = {
                { effect_id = 50206 },
            },
            target = {
                {
                    effect_id = 50210,
                    str = [[data\texture\effect\new_arrowstorm\new_arrowstorm_01\new_arrowstorm_01.str]],
                },
                {
                    effect_id = 50211,
                    str = [[data\texture\effect\new_arrowstorm\new_arrowstorm_00\new_arrowstorm_00.str]],
                    delay_ms = 400,
                },
            },
        },
        [5002] = { -- SK_ST_UNLIMIT
            name = "Unlimit",
            motion_type = 1,
            cast_motion_type = 1,
            skill_motion_type = 1,
            source = {
                {
                    effect_id = 50212,
                    str = [[data\texture\effect\new_unlimit\new_unlimit\new_unlimit.str]],
                },
                {
                    effect_id = 50213,
                    str = [[data\texture\effect\new_unlimit\new_unlimit_bottom\new_unlimit_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                },
            },
        },
        [382] = { -- SK_ST_SHARPSHOOTING
            name = "Sharp Shooting",
            motion_type = 2,
            source = {
                {
                    effect_id = 50217,
                    str = [[data\texture\effect\sincerefaith\sincerefaith_bottom\sincerefaith_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    saturation_percent = 0,
                    tint = 0x40E0D0,
                },
                { effect_id = 50206 },
                {
                    effect_id = 50220,
                    renderer = "directional_str",
                    offset_y = -10,
                    saturation_percent = 0,
                    tint = 0x40E0D0,
                    directions = {
                        {
                            str = [[data\texture\effect\wooden_warrior\wooden_attack\wooden_attack\wooden_attack.str]],
                            -- Map the wood's starting point and the trail's leading edge to the actors.
                            origin_x = 49, origin_y = -80,
                            end_x = -235, end_y = -80,
                        },
                    },
                },
            },
            target = {
                {
                    effect_id = 50215,
                    str = [[data\texture\effect\new_aimedbolt\new_aimedbolt_target_loop\new_aimedbolt_target_loop.str]],
                    -- saturation_percent = 0,
                    -- tint = 0x40E0D0,
                },
                {
                    effect_id = 50216,
                    str = [[data\texture\effect\new_aimedbolt\new_aimedbolt_target_end\new_aimedbolt_end.str]],
                    -- saturation_percent = 0,
                    -- tint = 0x40E0D0,
                    delay_ms = 667, -- The first animation lasts 40 frames at 60 FPS.
                },
                {
                    effect_id = 50218,
                    str = [[data\texture\effect\soul_vc_strike\soul_vc_strike_cast\soul_vc_strike_cast.str]],
                    saturation_percent = 0,
                    tint = 0x40E0D0,
                },
                {
                    effect_id = 50219,
                    str = [[data\texture\effect\soul_vc_strike\soul_vc_strike_cast_bottom\soul_vc_strike_cast_bottom.str]],
                    bottom_effect = true,
                    bottom_offset_px = 0,
                    saturation_percent = 0,
                    tint = 0x40E0D0,
                },
            },
        },
    },
    -- Effect IDs also configure recovery boosts: 331 = HP, 332 = SP.
    -- These are triggered by recovery packets, independently of skills[4]/skills[9].
    -- native = true references a built-in effect by ID.
    effects = {
        [20] = { native = true }, -- Enchant Poison particles.
        [129] = { native = true }, -- venomsplasher.str.
        [192] = { native = true }, -- poison.str.
        [194] = { native = true }, -- stun.str.
        [268] = { native = true }, -- steal_coin.str.
        [493] = { native = true }, -- Enchant Poison's second particle layer.
        [699] = { native = true }, -- Awakening STR.
        [848] = { -- Dancing Blades status tick.
            str = [[data\texture\effect\dancing_knife\dancing_knife_cast\dancing_knife_cast.str]],
        },
        [1578] = { native = true }, -- Howling of Lion cast STR.
        [1580] = { native = true }, -- Howling of Lion hit STR.
        [2145] = { native = true }, -- Elemental Buster poison STR.
        [2258] = { native = true }, -- serpens_deep_poisoning.str.
        [2271] = { -- STATUS_FREEZE ends.
            str = [[data\texture\effect\frostbite\frostbite_finish\frostbite_finish.str]],
        },
        [50280] = { -- Destructive Hurricane.
            str = [[data\texture\effect\destructive_hurricane\destructive_hurricane\texture\effect\destructive_hurricane\destructive_hurricane\destructive_hurricane.str]],
            saturation_percent = 0,
            tint = 0xE5DABC,
            play_count = 2,
        },
        [50248] = { -- Reverberation caster effect.
            str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
            saturation_percent = 0,
            tint = 0xA6D0A3,
        },
        [50235] = { -- Shared blue casting effect.
            str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast_bottom\new_fatal_menace_cast_bottom.str]],
            wav = [[data\wav\effect\ef_beginspell.wav]],
            screen_offset_y_px = 40,
            saturation_percent = 0,
            tint = 0x80C0FF,
        },
        [50236] = { -- Light blue Sound Blend cast visual.
            str = [[data\texture\effect\soundblend\soundblend_cast\soundblend_cast.str]],
            saturation_percent = 0,
            tint = 0x80C0FF,
        },
        [50224] = { -- Severe Rainstorm cast completion.
            str = [[data\texture\effect\new_severerainstorm\new_severerainstorm_cast\new_severerainstorm_cast.str]],
        },
        [50222] = { -- Vulcan Arrow schedules one shot for each hit.
            renderer = "directional_str",
            offset_y = -10,
            saturation_percent = 0,
            tint = 0xFF80C0,
            directions = {
                {
                    str = [[data\texture\effect\rhythmshooting\rhythmshooting_shot\rhythmshooting_shot.str]],
                    origin_x = 0, origin_y = -80,
                    end_x = -320, end_y = -80,
                },
            },
        },
        [50352] = { -- Triple Shuriken projectile.
            renderer = "directional_str",
            offset_y = -10,
            saturation_percent = 0,
            tint = 0x4080FF,
            directions = {
                {
                    str = [[data\texture\effect\glanzen_spies\glanzen_spies\glanzen_spies.str]],
                    -- The moving trail reaches x = 498 on its last rendered frame.
                    origin_x = -19, origin_y = -80,
                    end_x = 498, end_y = -80,
                },
            },
        },
        [50354] = { -- Triple Shuriken, Soul Destroyer, and Death Blossom caster effect.
            str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
            saturation_percent = 0,
            tint = 0x4080FF,
        },
        [50355] = { -- Soul Destroyer projectile.
            renderer = "directional_str",
            wav = [[data\wav\effect\dk_servant_w_demol.wav]],
            offset_y = -10,
            saturation_percent = 0,
            tint = 0x4080FF,
            directions = {
                {
                    str = [[data\texture\effect\shadow_stab\shadow_stab\shadow_stab.str]],
                    origin_x = 12, origin_y = -65,
                    end_x = 145, end_y = -65,
                },
            },
        },
        [50358] = { -- Death Blossom projectile.
            renderer = "directional_str",
            wav = [[data\wav\effect\dk_servant_w_demol.wav]],
            offset_y = -10,
            saturation_percent = 0,
            tint = 0x4080FF,
            directions = { chain_reaction_shot_direction },
        },
        [50204] = { -- Paralyzing Dart and Tranquilizing Dart.
            renderer = "directional_str",
            offset_y = -10,
            directions = { chain_reaction_shot_direction },
        },
        [50205] = { -- Red caster flash for both darts.
            str = [[data\texture\effect\new_cart_cannon\new_cart_cannon_fire\new_cart_cannon_fire.str]],
            saturation_percent = 0,
            tint = 0xFF4040,
        },
        [50206] = { -- Green Cart Cannon caster flash.
            str = [[data\texture\effect\new_cart_cannon\new_cart_cannon_fire\new_cart_cannon_fire.str]],
            saturation_percent = 0,
            tint = 0x40E0D0,
        },
        [50214] = { -- Turquoise Axe Boomerang cast.
            str = [[data\texture\effect\new_axeboomerang\new_axeboomerang_cast\new_axeboomerang_cast.str]],
            saturation_percent = 0,
            tint = 0x40E0D0,
        },
        [50143] = elemental_hit_effect(), -- Water: original colors.
        [50144] = { -- Earth.
            str = [[data\texture\effect\new_strantumtremor\new_strantumtremor_hit\new_strantumtremor_hit.str]],
            saturation_percent = 0,
            tint = 0xB47844,
        },
        [50145] = { -- Fire: original colors.
            str = [[data\texture\effect\4ig_explosionblaster\explosionblaster_hit\explosionblaster_hit.str]],
        },
        [50146] = { -- Wind: original colors.
            str = [[data\texture\effect\new_varetyrspear\new_varetyrspear_cast\new_varetyrspear_cast.str]],
        },
        [50147] = { -- Poison.
            str = [[data\texture\effect\absolute_zephyr\absolute_zephyr_hit\absolute_zephyr_hit.str]],
            saturation_percent = 0,
            tint = 0xD3A6FF,
        },
        [50148] = { -- Holy.
            str = [[data\texture\effect\acidified_zone_wind\acidified_zone_wind_hit\acidified_zone_wind_hit.str]],
            saturation_percent = 0,
            tint = 0xFFFFFF,
        },
        [50149] = { -- Dark: original colors.
            str = [[data\texture\effect\abyss_square\abyss_square_hit\abyss_square_hit.str]],
        },
        [50150] = { -- Ghost.
            str = [[data\texture\effect\overslash\overslash_hit\overslash_hit.str]],
        },
        [50131] = { -- Spell Fist: Fire Bolt.
            str = [[data\texture\effect\new_spellfist\new_spellfist_fire\new_spellfist_fire.str]],
            wav = [[data\wav\effect\ef_fireball.wav]],
        },
        [50132] = {
            str = [[data\texture\effect\new_spellfist\new_spellfist_fire_bottom\new_spellfist_fire_bottom.str]],
            bottom_effect = true,
        },
        [50133] = { -- Spell Fist: Cold Bolt.
            str = [[data\texture\effect\new_spellfist\new_spellfist_water\new_spellfist_water.str]],
            wav = [[data\wav\effect\bo_acidified_zone_water.wav]],
        },
        [50134] = {
            str = [[data\texture\effect\new_spellfist\new_spellfist_water_bottom\new_spellfist_water_bottom.str]],
            bottom_effect = true,
        },
        [50135] = { -- Spell Fist: Lightning Bolt.
            str = [[data\texture\effect\new_spellfist\new_spellfist_wind\new_spellfist_wind.str]],
            wav = [[data\wav\effect\]] .. "s\192\207\183\186\198\174\184\175\191\246\197\169.wav",
        },
        [50136] = {
            str = [[data\texture\effect\absolute_zephyr\absolute_zephyr\absolute_zephyr.str]],
            bottom_effect = true,
            saturation_percent = 0,
            tint = 0x40E8FF,
        },
        [50137] = { -- Spell Fist: Earth Bolt.
            str = [[data\texture\effect\new_strantumtremor\new_strantumtremor_cast\new_strantumtremor_cast.str]],
            wav = [[data\wav\_stone_explosion.wav]],
        },
        [50138] = {
            str = [[data\texture\effect\new_strantumtremor\new_strantumtremor_cast_bottom\new_strantumtremor_cast_bottom.str]],
            bottom_effect = true,
        },
        [50139] = { -- Spell Fist: Null Strike.
            str = [[data\texture\effect\wooden_fairy\fairy_dusty\fairy_dusty.str]],
            wav = [[data\wav\effect\dk_servant_w_demol.wav]],
            saturation_percent = 0,
            tint = 0xFFFFFF,
        },
        [50140] = {
            str = [[data\texture\effect\wooden_warrior\wooden_warrior_cast_bottom\wooden_warrior_cast_bottom.str]],
            bottom_effect = true,
            saturation_percent = 0,
            tint = 0xFFFFFF,
        },
        [50141] = { -- Spell Fist: Dark Strike.
            str = [[data\texture\effect\new_spellfist\new_spellfist_wind\new_spellfist_wind.str]],
            wav = [[data\wav\effect\bo_hell_howling.wav]],
            saturation_percent = 0,
            tint = 0xB478FF,
        },
        [50142] = {
            str = [[data\texture\effect\absolute_zephyr\absolute_zephyr\absolute_zephyr.str]],
            bottom_effect = true,
            saturation_percent = 0,
            tint = 0xB478FF,
        },
        [864] = { -- Elemental Transfusion: the server sends this to caster and elemental.
            str = [[data\texture\effect\new_soulexpansion\new_soulexpansion_cast\new_soulexpansion_cast.str]],
            saturation_percent = 0,
            tint = 0x40FF40,
        },
        [507] = { -- Mind Games: the server launches this visual; keep it silent.
            str = [[data\texture\effect\mapae.str]],
        },
        [579] = { -- EF_ITEM_ZZZ
            str = [[data\texture\effect\sleep.str]],
        },
        [50088] = { -- Water Tetra Vortex: the server's water-form completion selects this.
            str = [[data\texture\effect\tetravortex\tetra_04_water_explosion\tetra_04_water_expn.str]],
        },
        [50089] = {
            str = [[data\texture\effect\diluvio\diluvio_cold_force\diluvio_cold_force.str]],
        },
        [50090] = {
            str = [[data\texture\effect\diluvio\diluvio_ice_bottom\diluvio_ice_bottom.str]],
            bottom_effect = true,
        },
        [50091] = { -- Wind Tetra Vortex: selected by the server's wind-form completion.
            str = [[data\texture\effect\tetravortex\tetra_02_wind_explosion\tetra_02_wind_expn.str]],
        },
        [50092] = {
            str = [[data\texture\effect\destructive_hurricane\destructive_hurricane\destructive_hurricane.str]],
        },
        [50093] = {
            str = [[data\texture\effect\destructive_hurricane\destructive_hurricane_bottom\destructive_hurricane_bottom.str]],
            bottom_effect = true,
        },
        [50094] = { -- Fire Tetra Vortex: selected by the server's fire-form completion.
            str = [[data\texture\effect\tetravortex\tetra_01_fire_explosion\tetra_01_fire_expn.str]],
        },
        [50095] = {
            str = [[data\texture\effect\ardor\ardor\ardor.str]],
        },
        [50096] = {
            str = [[data\texture\effect\ardor\ardor_flametechnic_bottom\ardor_flametechnic_bottom.str]],
            bottom_effect = true,
        },
        [50097] = { -- Earth Tetra Vortex: selected by the server's earth-form completion.
            str = [[data\texture\effect\tetravortex\tetra_03_earth_explosion\tetra_03_earth_expn.str]],
        },
        [50098] = {
            str = [[data\texture\effect\elemental_buster\elemental_buster\elemental_buster_land\elemental_buster_land.str]],
        },
        [50099] = {
            str = [[data\texture\effect\effligo\effligo_bottom\effligo_bottom.str]],
            bottom_effect = true,
        },
        [50100] = { -- Mixed Tetra Vortex: selected by the server's neutral-form completion.
            str = [[data\texture\effect\tetravortex\tetra_01_fire_explosion\tetra_01_fire_expn.str]],
            hue_shift_degrees = 280, -- Red/orange to purple.
        },
        [50101] = {
            str = [[data\texture\effect\chainlight.str]],
        },
        [50102] = {
            str = [[data\texture\effect\conflagration\conflagration\conflagration.str]],
            hue_shift_degrees = 210, -- Orange/red to blue.
            bottom_effect = true,
        },
        [50103] = {
            str = [[data\texture\effect\new_psychicwave\new_psychicwave\new_psychicwave.str]],
            bottom_effect = true,
        },
        [50117] = {
            str = [[data\texture\effect\new_soulexpansion\new_soulexpansion_cast_bottom\new_soulexpansion_cast_bottom.str]],
            bottom_effect = true,
            bottom_offset_px = 25,
        },
        [95] = { -- SK_MG_QUAGMIRE: only the center ground unit controls this loop.
            str = [[data\texture\effect\terremotus\terremotus_earth_care_bottom\terremotus_earth_care_bottom.str]],
            additional_strs = {
                [[data\texture\effect\violentquake\violentquake_bottom\violentquake_bottom.str]],
            },
            loop_wav = [[data\wav\effect\wizard_quagmire.wav]],
            bottom_effect = true,
        },
        [7] = { -- Small Heal: amounts below 200.
            str = [[data\texture\effect\acidified_zone_wind\acidified_zone_wind_cast\acidified_zone_wind_cast.str]],
        },
        [312] = { -- EF_HEAL: shared by every skill that selects this Heal effect.
            str = [[data\texture\effect\argutustelum\argutustelum_cast\argutustelum_cast.str]],
        },
        [313] = { -- EF_HEAL2: shared by every skill that selects this Heal effect.
            str = [[data\texture\effect\argutustelum\argutustelum_cast\argutustelum_cast.str]],
        },
        [1260] = {
            str = [[data\texture\effect\tetravortex\tetra_cast\tetra_cast.str]],
        },
        [1275] = {
            str = [[data\texture\effect\new_soulexpansion\new_soulexpansion_hit_bottom\new_soulexpansion_hit_bottom.str]],
            bottom_effect = true,
        },
        [1277] = {
            str = [[data\texture\effect\4abc_abyss_slayer\abyss_slayer_cast\abyss_slayer_cast.str]],
        },
        [2045] = { -- Swords to Plowshares: referenced by its casting array.
            str = [[data\texture\effect\increasing_activity\increasing_activity_cast\increasing_activity_cast.str]],
            -- SetCastDurationMs keeps this alive until completion or cancellation.
        },
        [2048] = { 
            str = [[data\texture\effect\competentia\competentia_loop\competentia_loop.str]],
        },
        [2070] = { 
            str = [[data\texture\effect\mil_shield.str]],
            bottom_effect = true,
            bottom_offset_px = 65,
            draw_over_actors = true,
        },
        [2072] = { 
            str = [[data\texture\effect\provoke.str]], 
        },
        [2051] = { 
            str = [[data\texture\effect\competentia\competentia_loop\competentia_loop.str]],
        },
        [2055] = { 
            str = [[data\texture\effect\crossrain\cross_rain_cast\cross_rain_cast.str]],
        },
        [2057] = { 
            str = [[data\texture\effect\new_rayofgenesis\new_rayofgenesis_cast\new_rayofgenesis_cast.str]],
        },
        [50016] = { -- STATUS_MILLENIUMSHIELDS: the actor's status controls this loop.
            str = [[data\texture\effect\holy_shield\holy_shield\holy_shield.str]],
            wav = [[data\wav\effect\ab_offertorium.wav]],
            loop = true,
        },
        [50071] = {
            str = [[data\texture\effect\frostbite\frostbite\frostbite.str]],
        },
        [50313] = { -- STATUS_BLIND.
            str = [[data\texture\effect\acidified_zone_water\acidified_zone_water_water\acidified_zone_water_water.str]],
            saturation_percent = 0,
            tint = 0x232423,
            loop = true,
        },
        [50314] = { -- SK_AS_ROLLINGCUTTER.
            str = [[data\texture\effect\new_rollingcutter\new_rollingcutter\new_rollingcutter.str]],
            wav = [[data\wav\attack_katar.wav]],
        },
        [50315] = rolling_cutter_count("01"),
        [50316] = rolling_cutter_count("02"),
        [50317] = rolling_cutter_count("03"),
        [50318] = rolling_cutter_count("04"),
        [50319] = rolling_cutter_count("05"),
        [50320] = rolling_cutter_count("06"),
        [50321] = rolling_cutter_count("07"),
        [50322] = rolling_cutter_count("08"),
        [50323] = rolling_cutter_count("09"),
        [50324] = rolling_cutter_count("10"),
        [50325] = { -- Sonic Blow, Cross Impact, and Dark Claw caster effect.
            str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
            saturation_percent = 0,
            tint = 0xFF8000,
        },
        [50332] = { -- STATUS_DARKCLAW.
            str = [[data\texture\effect\gc_darkcrow.str]],
            loop = true,
            bottom_effect = true,
            bottom_offset_px = 150,
        },
        [50333] = { -- STATUS_POISON.
            str = [[data\texture\effect\acidified_zone_fire\acidified_zone_fire_water\acidified_zone_fire_water.str]],
            saturation_percent = 0,
            tint = 0xB478FF,
            loop = true,
        },
        [50336] = { -- Enchant Poison, Venom Splasher, and Venom Impress caster effect.
            str = [[data\texture\effect\new_fatal_menace\new_fatal_menace_cast\new_fatal_menace_cast.str]],
            saturation_percent = 0,
            tint = 0xB478FF,
        },
        [50340] = { -- STATUS_VENOMIMPRESS.
            str = [[data\texture\effect\serpens\serpens_cast\serpens_cast.str]],
            loop = true,
        },
        [50343] = { -- Grimtooth trail segment.
            str = [[data\texture\effect\servant_phantom\servant_phantom_sub\servant_phantom_sub.str]],
            bottom_effect = true,
            bottom_offset_px = 40,
        },
        [50076] = { -- Earth sphere artwork, selected by cast level or status element.
            str = [[data\texture\effect\tetravortex\tetra_ball_03_earth\tetra_03_earth.str]],
            loop = true,
        },
        [50077] = { -- Wind sphere artwork.
            str = [[data\texture\effect\tetravortex\tetra_ball_02_wind\tetra_02_wind.str]],
            loop = true,
        },
        [50078] = { -- Fire sphere artwork.
            str = [[data\texture\effect\tetravortex\tetra_ball_01_fire\tetra_01_fire.str]],
            loop = true,
        },
        [50079] = { -- Water sphere artwork.
            str = [[data\texture\effect\tetravortex\tetra_ball_04_water\tetra_04_water.str]],
            loop = true,
        },
        [50063] = { -- White variant shared by Extreme Vacuum, Phantom Spear, and Comet while casting.
            str = [[data\texture\effect\tetravortex\tetra_04_water_ground\tetra_04_water_grd.str]],
            bottom_effect = true,
            saturation_percent = 0,
        },
        [50080] = {
            str = [[data\texture\effect\tetravortex\tetra_04_water_ground\tetra_04_water_grd.str]],
            wav = [[data\wav\effect\ef_beginspell.wav]],
            bottom_effect = true,
            saturation_percent = 0,
        },
        [50081] = {
            str = [[data\texture\effect\tetravortex\tetra_04_water_ground\tetra_04_water_grd.str]],
            wav = [[data\wav\effect\ef_beginspell.wav]],
            bottom_effect = true,
            hue_shift_degrees = 80,
        },
        -- Reuse these IDs in a skill's casting_ground array, or add another color here.
        [50048] = ground_casting_circle(),           -- Extreme Vacuum: original texture colors.
        [50050] = ground_casting_circle(0xB47844),   -- Earth Strain: brown.
        [50051] = ground_casting_circle(0x40E8FF),   -- Lord of Vermilion: cyan.
        [50052] = ground_casting_circle(0x3264FF),   -- Storm Gust: deep blue.
        [50053] = ground_casting_circle(0xFF4030),   -- Meteor Storm: red.
        [50054] = ground_casting_circle(0xB85CFF),   -- Reality Breaker: purple.
        [1068] = { -- Dragon Tail STR.
            str = [[data\texture\effect\rl_d_tail\dtdt.str]],
            screen_offset_y_px = 100,
        },
        [1220] = { -- Falling Star.
            str = [[data\texture\effect\falling_star\falling_star.str]],
            screen_offset_y_px = 100,
        },
        [1371] = { -- Vigor cast artwork.
            str = [[data\texture\effect\new_vigor\new_vigor_cast\new_vigor_cast.str]],
            saturation_percent = 0,
            tint = 0xFF80C0,
        },
        [1407] = {
            str = [[data\texture\effect\new_cannon_spear\new_cannon_spear_11_clock\new_cannon_spear_11_clock.str]],
            screen_offset_y_px = -60,
        },
        [1032] = { -- EF_MAXPAIN: brief orange guard barrier; there is no authored STR.
            renderer = "guard_sphere",
            texture = [[data\texture\effect\guardK2.tga]],
            wav = [[data\wav\effect\kyrie_guard.wav]],
            offset_y = -7,
            radius = 7,
            height = 16,
            color = 0xFF9F24,
            alpha = 0.8,
            duration_ms = 700,
            fade_in_ms = 100,
            fade_out_ms = 200,
        },
        -- Uncomment either example and choose the STR you want for that boost.
        -- recovery.str is an installed example asset; it is the Priest Recovery visual.
        -- Entries here replace the built-in visual and audio; omit wav for silence.
        [332] = { -- EF_HPTIME / SK_SM_RECOVERY HP boost
            str = [[data\texture\effect\arbitrium\arbitrium_cast\arbitrium_cast.str]],
            wav = [[data\wav\_heal_effect.wav]],
        },
        [331] = { -- EF_SPTIME / SK_SM_SRECOVERY SP boost
            str = [[data\texture\effect\presensacies\presensacies_cast\presensacies_cast.str]],
            wav = [[data\wav\_heal_effect.wav]],
        },
        -- Shared Quicken effect for all weapon types.
        [130] = {
            str = [[data\texture\effect\twohand.str]],
            wav = [[data\wav\effect\knight_twohandquicken.wav]],
            offset_y = -10,
        },
    },
}
