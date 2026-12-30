// The two tables, and reading and writing one property. Everything that knows a property by name goes through here.
#include "world/inner.h"
#include <stdarg.h>
#include <string.h>

#define T(field) offsetof(Thing, field), sizeof(((Thing *)0)->field)
#define S(field) offsetof(Scene, field), sizeof(((Scene *)0)->field)
#define WHITE 0xFFFFFFFFu

// Three numbers that mean a place, a way or a size in the room. Whoever says or reads them has z upwards, as in Blender. The structs have y
// upwards, as graphics cards and model files do. prop_store and prop_load go from one to the other, and nobody else has to.
const char PROP_WAY[] = "way", PROP_SIZES[] = "sizes";

static const Prop THING_PROPS[] = {
    {"id", PROP_WHOLE, T(id), 1, 2147483520, 1, {0}, NULL, "thing", "The number of this thing. It never changes, and no other thing in this scene has it."},
    {"name", PROP_TEXT, T(name), 0, 0, 0, {0}, NULL, "thing", "What you call it. Other things and the camera can find it by this name."},
    {"kind", PROP_ASSET, T(kind), 0, 0, 0, {0}, "kinds", "thing", "Which Lua kind gives it its rules, such as player or imp. Empty: it is only there."},
    {"parent", PROP_WHOLE, T(parent), 0, 2147483520, 1, {0}, "things", "thing", "The thing it hangs on: in a scene file its number, in Lua the thing itself. It then moves, turns, scales and disappears with it."},

    {"at", PROP_THREE, T(at), -WORLD_FAR, WORLD_FAR, 0.25f, {0}, PROP_WAY, "place", "Its place in metres: right, away from the camera, up. Measured from the parent if there is one."},
    {"turn", PROP_NUMBER, T(turn), -36000, 36000, 15, {0}, NULL, "place", "Degrees around the upright axis. 0 looks towards the camera, 90 to the right."},
    {"pitch", PROP_NUMBER, T(pitch), -360, 360, 5, {0}, NULL, "place", "Leans the picture forwards, in degrees, and what hangs on it with it. The body on the ground stays as it is."},
    {"roll", PROP_NUMBER, T(roll), -360, 360, 5, {0}, NULL, "place", "Leans the picture to the left, below 0 to the right, in degrees, and what hangs on it with it. The body on the ground stays as it is."},
    {"scale", PROP_THREE, T(scale), 0.01f, 100, 0.1f, {1, 1, 1}, PROP_SIZES, "place", "How many times wider, deeper and higher it is. Its body grows with it."},
    {"hidden", PROP_YES_NO, T(hidden), 0, 1, 1, {0}, NULL, "place", "Not drawn, and its lamp is off. It is still there for the rules."},

    {"model", PROP_ASSET, T(model), 0, 0, 0, {0}, "models", "picture", "A model from assets/models, or a built-in shape: box, sphere, cylinder, cone, capsule, plane, wedge. Such a shape is a metre wide, high and deep, only a capsule is half as wide, and it stands on its place."},
    {"sprite", PROP_ASSET, T(sprite), 0, 0, 0, {0}, "images", "picture", "An image from assets/images that stands in the room and faces the camera. For pixel art write images = square into project.qge."},
    {"sprite_way", PROP_CHOICE, T(sprite_way), 0, 1, 1, {0}, "stands|lies", "picture", "Stands on the ground and faces the camera, or lies flat on it, like a carpet or a crack."},
    {"sprite_height", PROP_NUMBER, T(sprite_height), 0.01f, 100, 0.1f, {2}, NULL, "picture", "The height of the sprite in metres. The width follows from the image."},
    {"flip", PROP_YES_NO, T(flip), 0, 1, 1, {0}, NULL, "picture", "Mirrors the sprite, left to right."},
    {"columns", PROP_WHOLE, T(columns), 1, 64, 1, {1}, NULL, "picture", "Pictures next to each other in the sprite's image."},
    {"rows", PROP_WHOLE, T(rows), 1, 64, 1, {1}, NULL, "picture", "Pictures below each other in the sprite's image."},
    {"frame", PROP_WHOLE, T(frame), 0, 4095, 1, {0}, NULL, "picture", "The first picture that is shown, counted from 0, left to right and then down."},
    {"frames", PROP_WHOLE, T(frames), 1, 4096, 1, {1}, NULL, "picture", "How many pictures from there on the animation has. 1 stands still."},
    {"frame_rate", PROP_NUMBER, T(frame_rate), 0, 60, 1, {12}, NULL, "picture", "Pictures per second."},
    {"directions", PROP_WHOLE, T(directions), 1, 64, 1, {1}, NULL, "picture", "How many sides were drawn. The animation of each side follows the one before, from the front on, turning as `turn` does."},
    {"tint", PROP_COLOR, T(tint), 0, 0, 0, {WHITE}, NULL, "picture", "Multiplies its colours. The last two digits make it see-through."},
    {"flash", PROP_COLOR, T(flash), 0, 0, 0, {WHITE}, NULL, "picture", "The colour it shows while flash_ticks run, as after a hit. The last two digits say how strongly."},
    {"flash_ticks", PROP_WHOLE, T(flash_ticks), 0, 3600, 1, {0}, NULL, "picture", "Ticks the flash still lasts. It counts down by itself."},
    {"glow", PROP_NUMBER, T(glow), 0, 20, 0.1f, {0}, NULL, "picture", "Light of its own, whatever the lamps do. Above 1 it blooms."},
    {"baked", PROP_NUMBER, T(baked), 0, 1, 0.1f, {1}, NULL, "picture", "How much of the light that was baked into the model in Blender shines. 0 switches it off, as when somebody blows out the candles."},
    {"shine", PROP_YES_NO, T(shine), 0, 1, 1, {0}, NULL, "picture", "The sprite only adds light to what is behind it, as fire, lightning and the swing of a blade do. Black parts of it are not seen."},
    {"shadow", PROP_YES_NO, T(shadow), 0, 1, 1, {1}, NULL, "picture", "Throws a shadow in the sun, and in the light of lamps that have shadows."},
    {"fade_ticks", PROP_WHOLE, T(fade_ticks), 0, 3600, 1, {0}, NULL, "picture", "Set to 8, it becomes see-through with all that hangs on it, and is removed 8 ticks later. Until then nothing hits or touches it, but its on_tick goes on. Back to 0: it is whole again. While it fades, any other number can only end it sooner, so a rule may say it in every tick."},

    {"trail", PROP_COLOR, T(trail), 0, 0, 0, {WHITE}, NULL, "trail", "The colour of the band it leaves in the air behind it, as a swung blade or a shot does. The last two digits: how much of it."},
    {"trail_seconds", PROP_NUMBER, T(trail_seconds), 0, 1, 0.05f, {0}, NULL, "trail", "How long that band stays. 0: it leaves none. 32 things can leave one at once."},
    {"trail_width", PROP_NUMBER, T(trail_width), 0, 10, 0.05f, {0.2}, NULL, "trail", "How wide the band is in metres. It faces the camera and gets narrow towards its end."},
    {"trail_blade", PROP_NUMBER, T(trail_blade), -10, 10, 0.1f, {0}, NULL, "trail", "For a blade: the band is what the line from the thing's place so many metres up sweeps over, turned with it. 0: a band of trail_width."},
    {"trail_glow", PROP_NUMBER, T(trail_glow), 0, 20, 0.5f, {2}, NULL, "trail", "How bright it is. Above 1 it blooms. 0 is not seen."},

    {"clip", PROP_ASSET, T(clip), 0, 0, 0, {0}, "clips", "animation", "The animation of the model that plays. A new one starts at 0 and blends in."},
    {"clip_time", PROP_NUMBER, T(clip_time), 0, 1e6f, 0.05f, {0}, NULL, "animation", "Seconds since the animation began. Set it to 0 to start again."},
    {"clip_speed", PROP_NUMBER, T(clip_speed), 0, 10, 0.1f, {1}, NULL, "animation", "How fast it plays. 0 holds it."},
    {"clip_loop", PROP_YES_NO, T(clip_loop), 0, 1, 1, {1}, NULL, "animation", "Starts again at the end. Otherwise the last picture stays."},
    {"clip_length", PROP_NUMBER, T(clip_length), 0, 3600, 0.05f, {0}, NULL, "animation", "Seconds the animation lasts, for the rules: clip_time then repeats or stops there. 0: a sprite's own length, or it counts on."},
    {"clip_blend", PROP_NUMBER, T(clip_blend), 0, 2, 0.05f, {0.15}, NULL, "animation", "Seconds it takes to go over from one animation to the next."},
    {"joint", PROP_ASSET, T(joint), 0, 0, 0, {0}, "joints", "animation", "The joint of the parent's model that holds it, like a sword in a hand. Only the picture follows it."},

    {"shape", PROP_CHOICE, T(shape), 0, 2, 1, {SHAPE_CIRCLE}, "none|circle|box", "body", "Its shape on the ground. With none, nothing can touch it. Every thing has a circle of half a metre until it says something else."},
    {"radius", PROP_NUMBER, T(radius), 0, 100, 0.05f, {0.5}, NULL, "body", "Of the circle, in metres."},
    {"size", PROP_THREE, T(size), 0, 200, 0.25f, {1, 1, 1}, PROP_SIZES, "body", "Of the box in metres: width, depth, height. The height counts for a floor, and otherwise it is only for looking at."},
    {"solid", PROP_YES_NO, T(solid), 0, 1, 1, {0}, NULL, "body", "Other solid things cannot walk through it."},
    {"sensor", PROP_YES_NO, T(sensor), 0, 1, 1, {0}, NULL, "body", "Notices solid things that touch it and lets them through: a trap, a door sill, an arrow."},
    {"fixed", PROP_YES_NO, T(fixed), 0, 1, 1, {0}, NULL, "body", "Nothing pushes it. Solid and fixed together make a wall."},
    {"low", PROP_YES_NO, T(low), 0, 1, 1, {0}, NULL, "body", "A wall one can see and shoot over, like a pit or a table."},
    {"flies", PROP_YES_NO, T(flies), 0, 1, 1, {0}, NULL, "body", "Passes over low walls."},
    {"ghost", PROP_YES_NO, T(ghost), 0, 1, 1, {0}, NULL, "body", "Passes through everything but walls, as in a dash. It still notices whom it touches."},
    {"weight", PROP_NUMBER, T(weight), 0.01f, 1000, 1, {1}, NULL, "body", "When two push each other, the heavier one moves less."},
    {"team", PROP_WHOLE, T(team), 0, 255, 1, {0}, NULL, "body", "Sensors ignore their own team. 0 belongs to nobody."},

    {"velocity", PROP_THREE, T(velocity), -100, 100, 0.5f, {0}, PROP_WAY, "movement", "Metres per second. Walls take away what points into them."},
    {"drag", PROP_NUMBER, T(drag), 0, 100, 0.5f, {0}, NULL, "movement", "How quickly the velocity dies out: with 5, half of it is gone after 0.14 seconds. 0: never."},
    {"bounce", PROP_NUMBER, T(bounce), 0, 1, 0.1f, {0}, NULL, "movement", "How much of the velocity comes back from a wall. 0 slides along it."},

    {"lamp", PROP_COLOR, T(lamp), 0, 0, 0, {0xFFC58FFFu}, NULL, "lamp", "The colour of its light. 32 lamps shine in a picture at most: those whose light ends nearest to where the camera looks."},
    {"lamp_range", PROP_NUMBER, T(lamp_range), 0, 100, 0.5f, {0}, NULL, "lamp", "How far its light reaches in metres. 0: no lamp."},
    {"lamp_power", PROP_NUMBER, T(lamp_power), 0, 100, 0.1f, {1}, NULL, "lamp", "How bright it is."},
    {"lamp_height", PROP_NUMBER, T(lamp_height), -100, 100, 0.1f, {1}, NULL, "lamp", "Metres above the thing's own place."},
    {"lamp_flicker", PROP_NUMBER, T(lamp_flicker), 0, 1, 0.1f, {0}, NULL, "lamp", "0 is a calm light, 1 a torch in the wind. Only the picture changes."},
    {"lamp_shadow", PROP_NUMBER, T(lamp_shadow), 0, 1, 0.1f, {0}, NULL, "lamp", "How dark the shadows are that things throw in its light. 0: none. 8 lamps that shine all around can have shadows at once, or 48 spotlights; the others shine without."},
    {"lamp_gap", PROP_NUMBER, T(lamp_gap), 0.02f, 10, 0.05f, {0.1}, NULL, "lamp", "Metres around the light where nothing throws a shadow, so that a flame may stand in its bowl. What the thing itself looks like never throws one."},
    {"lamp_baked", PROP_YES_NO, T(lamp_baked), 0, 1, 1, {0}, NULL, "lamp", "Light that was baked in Blender has this lamp in it already. Then it shines on whoever has no baked light, and on the rest only shadows show."},
    {"lamp_angle", PROP_NUMBER, T(lamp_angle), 0, 145, 5, {0}, NULL, "lamp", "Makes it a spotlight that opens so many degrees wide. 0: it shines all around."},
    {"lamp_tilt", PROP_NUMBER, T(lamp_tilt), -90, 90, 5, {90}, NULL, "lamp", "Where a spotlight shines: 90 is straight down, 0 is level, the way the thing looks, -90 is up."},
    {"lamp_soft", PROP_NUMBER, T(lamp_soft), 0, 1, 0.1f, {0.3}, NULL, "lamp", "How much of a spotlight is a soft edge. 0 is a hard edge like that of a slide."},
    {"lamp_picture", PROP_ASSET, T(lamp_picture), 0, 0, 0, {0}, "images", "lamp", "An image that a spotlight throws: the light of a window, leaves, bars, a sign. Black parts stay dark. 8 different ones at once."},

    {"mark", PROP_CHOICE, T(mark), 0, 5, 1, {SIGN_NONE}, "|disc|ring|arc|line|spot", "mark", "A sign that lies flat where the thing is and turns with it: a warning, the swing of a sword. A line goes forward from the thing, a spot is soft."},
    {"mark_radius", PROP_NUMBER, T(mark_radius), 0, 200, 0.1f, {1}, NULL, "mark", "How far it reaches in metres; of a line, how long it is. The scale of the thing does not change it."},
    {"mark_width", PROP_NUMBER, T(mark_width), 0, 100, 0.01f, {0.1}, NULL, "mark", "Metres that the bright edge of a disc, a ring or an arc is wide; of a line, how wide all of it is."},
    {"mark_open", PROP_NUMBER, T(mark_open), 0, 360, 15, {90}, NULL, "mark", "Degrees that an arc is wide, half of them on each side of where the thing looks."},
    {"mark_fill", PROP_NUMBER, T(mark_fill), 0, 1, 0.1f, {1}, NULL, "mark", "How much of it is full, from the middle outwards. Let it grow from 0 to 1, and one sees when the blow comes."},
    {"mark_color", PROP_COLOR, T(mark_color), 0, 0, 0, {WHITE}, NULL, "mark", "The colour of its mark. The last two digits say how strong it is."},
    {"mark_glow", PROP_NUMBER, T(mark_glow), 0, 20, 0.1f, {0}, NULL, "mark", "Light of its own, on top of its colour. Above 1 it blooms."},

    {"ground", PROP_CHOICE, T(floor), 0, 3, 1, {FLOOR_NONE}, "none|flat|ramp|stairs", "ground", "Whoever walks over its box stands on it, as high as the box is: a platform, or a way up from its front, the side towards the camera while `turn` is 0, to its back. It needs no `solid`."},

    {"falls", PROP_NUMBER, T(falls), 0, 10, 0.1f, {1}, NULL, "side view", "In a room seen from the side: how much of its gravity pulls this thing, if it is solid and not fixed. 0.5 is half as much, as at the top of a jump."},
    {"climbs", PROP_NUMBER, T(climbs), 0, 2, 0.05f, {0.1}, NULL, "side view", "In a room seen from the side: how high an edge may be that it goes up by itself, in metres."},
    {"camera_zone", PROP_YES_NO, T(camera_zone), 0, 1, 1, {0}, NULL, "side view", "In a room seen from the side: while whom the camera follows is in its box, the picture shows nothing outside of it. For a small side room, or a fight."},
};

static const Prop SCENE_PROPS[] = {
    {"sun", PROP_THREE, S(sun), 0, 20, 0.1f, {1, 0.95, 0.85}, NULL, "light", "Red, green and blue of the sun's light. 0 0 0 is night."},
    {"sun_turn", PROP_NUMBER, S(sun_turn), -360, 360, 15, {-40}, NULL, "light", "Where the sun stands, in degrees like `turn`: 0 is behind the camera, 90 to the right."},
    {"sun_height", PROP_NUMBER, S(sun_height), 5, 90, 5, {50}, NULL, "light", "Degrees above the ground. Low means long shadows."},
    {"sun_shadow", PROP_NUMBER, S(sun_shadow), 0, 1, 0.1f, {1}, NULL, "light", "How dark its shadows are."},
    {"sky", PROP_THREE, S(sky), 0, 20, 0.05f, {0.3, 0.35, 0.45}, NULL, "light", "Red, green and blue of the light from above, which also reaches the shadows."},
    {"ground", PROP_THREE, S(ground), 0, 20, 0.05f, {0.2, 0.16, 0.14}, NULL, "light", "Red, green and blue of the light that comes back from the ground."},
    {"light_edge", PROP_NUMBER, S(light_edge), 0, 1, 0.1f, {0.5}, NULL, "light", "The step from light to dark on a figure: 0 is soft, 1 is hard like a drawing."},
    {"rim", PROP_NUMBER, S(rim), 0, 4, 0.1f, {0.6}, NULL, "light", "The bright edge that lifts figures off the ground."},
    {"contact", PROP_NUMBER, S(contact), 0, 1, 0.1f, {0}, NULL, "light", "How dark it gets where things touch: in corners, under furniture, on the ground beside a wall. 0: off."},
    {"ink", PROP_NUMBER, S(ink), 0, 1, 0.1f, {0}, NULL, "light", "Dark lines around figures, as if drawn with a pen. 0: none."},
    {"ink_room", PROP_NUMBER, S(ink_room), 0, 1, 0.1f, {0}, NULL, "light", "The same lines around everything that is not a figure. 0: none."},

    {"background", PROP_COLOR, S(background), 0, 0, 0, {0x14121AFFu}, NULL, "air", "What one sees where nothing is."},
    {"fog", PROP_COLOR, S(fog), 0, 0, 0, {0x2A2836FFu}, NULL, "air", "The colour of the fog. The last two digits say how thick it can get: with FF it hides everything at fog_end, with 80 half of it."},
    {"fog_start", PROP_NUMBER, S(fog_start), 0, 2000, 1, {25}, NULL, "air", "Metres from the camera where the fog begins."},
    {"fog_end", PROP_NUMBER, S(fog_end), 0, 2000, 1, {0}, NULL, "air", "Metres from the camera where the fog is as thick as it gets. 0: no fog."},

    {"exposure", PROP_NUMBER, S(exposure), 0.05f, 20, 0.1f, {1}, NULL, "film", "Brightness of the whole picture."},
    {"bloom", PROP_NUMBER, S(bloom), 0, 2, 0.05f, {0.15}, NULL, "film", "How far bright light spreads."},
    {"vignette", PROP_NUMBER, S(vignette), 0, 1, 0.05f, {0.2}, NULL, "film", "Darkens the corners. 0: off."},

    {"camera_follow", PROP_TEXT, S(camera_follow), 0, 0, 0, {0}, "things", "camera", "The name or the kind of the thing it follows. Empty, or nobody there: it looks at camera_at."},
    {"camera_at", PROP_THREE, S(camera_at), -WORLD_FAR, WORLD_FAR, 0.5f, {0}, PROP_WAY, "camera", "The point it looks at. When it follows a thing: how far beside the thing it looks, such as 0 0 1 for its chest."},
    {"camera_distance", PROP_NUMBER, S(camera_distance), 1, 500, 1, {18}, NULL, "camera", "Metres from that point."},
    {"camera_pitch", PROP_NUMBER, S(camera_pitch), 5, 90, 5, {50}, NULL, "camera", "Degrees it looks down. 90 is straight from above."},
    {"camera_turn", PROP_NUMBER, S(camera_turn), -360, 360, 15, {0}, NULL, "camera", "Degrees it goes around the point. 45 gives a room seen over its corner."},
    {"camera_angle", PROP_NUMBER, S(camera_angle), 5, 120, 5, {35}, NULL, "camera", "How much it sees, in degrees from the bottom to the top of the picture."},
    {"camera_flat", PROP_YES_NO, S(camera_flat), 0, 1, 1, {0}, NULL, "camera", "No perspective: things far away are as large as near ones, for 2D games."},
    {"camera_soft", PROP_NUMBER, S(camera_soft), 0, 5, 0.05f, {0.3}, NULL, "camera", "Seconds it stays behind whom it follows. 0: it is glued to them."},
    {"camera_low", PROP_THREE, S(camera_low), -WORLD_FAR, WORLD_FAR, 0.5f, {-1000, -1000, -1000}, PROP_WAY, "camera", "The point it looks at never goes below these three numbers, so that it stays in the room."},
    {"camera_high", PROP_THREE, S(camera_high), -WORLD_FAR, WORLD_FAR, 0.5f, {1000, 1000, 1000}, PROP_WAY, "camera", "The point it looks at never goes above these three numbers."},

    // Below, though they are of the film too: the order of this table is in saved games.
    {"saturation", PROP_NUMBER, S(saturation), 0, 2, 0.05f, {1}, NULL, "mood", "How strong all colours are. 0 is black and white, 1 as they are, 2 twice as strong."},
    {"contrast", PROP_NUMBER, S(contrast), 0, 2, 0.05f, {1}, NULL, "mood", "How far bright and dark are apart. Below 1 it is misty, above 1 hard."},
    {"dark_tint", PROP_COLOR, S(dark_tint), 0, 0, 0, {0xFFFFFFFFu}, NULL, "mood", "A glass of this colour in front of the dark parts of the picture, such as #7080FFFF for a night. The last two digits say how much of it."},
    {"bright_tint", PROP_COLOR, S(bright_tint), 0, 0, 0, {0xFFFFFFFFu}, NULL, "mood", "The same in front of the bright parts, such as #FFE0B0FF for candles."},
    {"echo", PROP_NUMBER, S(echo), 0, 1, 0.05f, {0}, NULL, "sound", "How much the room answers a sound that comes from a place in it. 0: not at all, as outside. 0.3 is a hall. Music and sounds without a place have none."},
    {"echo_seconds", PROP_NUMBER, S(echo_seconds), 0.3f, 10, 0.1f, {1.5}, NULL, "sound", "How long one hears that: 0.4 a small room, 1.5 a hall, 4 a church."},

    {"side", PROP_YES_NO, S(side), 0, 1, 1, {0}, NULL, "side view", "The room is seen from the side: x is right, z is up, things fall, and y is only how far away a picture is. For games that run and jump."},
    {"gravity", PROP_NUMBER, S(gravity), 0, 300, 1, {45}, NULL, "side view", "How fast solid things that are not fixed get faster downwards, in metres per second, each second."},
    {"fall_most", PROP_NUMBER, S(fall_most), 0, 100, 1, {18}, NULL, "side view", "Nobody falls faster than so many metres per second."},
    {"camera_inside", PROP_YES_NO, S(camera_inside), 0, 1, 1, {1}, NULL, "side view", "The picture never shows what lies outside of the land, or of a thing with camera_zone while whom it follows is in there."},
    {"camera_ahead", PROP_NUMBER, S(camera_ahead), 0, 20, 0.5f, {1.5}, NULL, "side view", "Metres that the camera looks ahead of whom it follows, where he goes."},
    {"camera_loose", PROP_NUMBER, S(camera_loose), 0, 20, 0.5f, {1.5}, NULL, "side view", "While whom it follows is in the air, the camera only goes up or down when he is further than so many metres from where he stood."},

    {"land_color", PROP_COLOR, S(land_color), 0, 0, 0, {0x3C4654FFu}, NULL, "land", "The colour of the land along its edges. It multiplies land_edge and land_image."},
    {"land_deep", PROP_COLOR, S(land_deep), 0, 0, 0, {0x07080CFFu}, NULL, "land", "The colour deep inside of the land. The last two digits say how much of it."},
    {"land_light", PROP_NUMBER, S(land_light), 0, 4, 0.1f, {0.5}, NULL, "land", "How bright the line is where light from above meets the land. 0: none."},
    {"land_round", PROP_NUMBER, S(land_round), 0, 1, 0.05f, {0.3}, NULL, "land", "How round its corners look, in metres. Only the picture changes."},
    {"land_rough", PROP_NUMBER, S(land_rough), 0, 1, 0.05f, {0.12}, NULL, "land", "How rough its edges look, in metres. 0 is straight, as in a building. Only the picture changes."},
    {"land_edge", PROP_ASSET, S(land_edge), 0, 0, 0, {0}, "images", "land", "An image that runs along the edges: grass, roots, stones. Its upper third is for floors, the middle for walls, the lower third for ceilings. Left and right must fit together."},
    {"land_edge_size", PROP_NUMBER, S(land_edge_size), 0.1f, 20, 0.1f, {1}, NULL, "land", "How high one third of that image is, in metres. A quarter of it stands over the edge."},
    {"land_image", PROP_ASSET, S(land_image), 0, 0, 0, {0}, "images", "land", "An image that fills the land. Its sides must fit together."},
    {"land_fill_size", PROP_NUMBER, S(land_fill_size), 0.1f, 200, 1, {8}, NULL, "land", "How wide that image is, in metres."},
};

#define COUNT(table) (sizeof(table) / sizeof *(table))
_Static_assert(COUNT(THING_PROPS) <= 128 && COUNT(SCENE_PROPS) <= 128, "`given` has one bit for each");
const PropTable THING_TABLE = {THING_PROPS, COUNT(THING_PROPS)}, SCENE_TABLE = {SCENE_PROPS, COUNT(SCENE_PROPS)};

// ---- messages ----
bool refuse(char why[WORLD_WHY], ...) {
    if (!why) return false;
    va_list list;
    va_start(list, why);
    uint32_t at = 0;
    for (const char *part; (part = va_arg(list, const char *)) != NULL;)
        for (; *part && at < WORLD_WHY - 1; part++) why[at++] = *part;
    va_end(list);
    why[at] = 0;
    return false;
}

// ---- texts ----
static bool characters_ok(const char *text, size_t bytes, bool tabs) {
    const uint8_t *p = (const uint8_t *)text, *end = p + bytes;
    while (p < end) {
        uint32_t c = *p++, more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
        if ((c < 32 && !(tabs && c == '\t')) || c == 127 || more > (size_t)(end - p)) return false;
        if (more) c &= 0x3Fu >> more;
        for (uint32_t i = 0; i < more; i++, p++) {
            if ((*p & 0xC0) != 0x80) return false;
            c = c << 6 | (*p & 0x3F);
        }
        if ((more == 2 && c < 0x800) || (more == 3 && (c < 0x10000 || c > 0x10FFFF)) || (c >= 0xD800 && c < 0xE000)) return false;
    }
    return true;
}

bool text_ok(const char *text, size_t bytes) { return characters_ok(text, bytes, false); }
bool line_ok(const char *text, size_t bytes) { return characters_ok(text, bytes, true); }

bool name_ok(const char *text, size_t bytes) {
    for (size_t i = 0; i < bytes; i++) {
        char c = text[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (i && c >= '0' && c <= '9'))) return false;
    }
    return bytes > 0 && bytes < OWN_NAME;
}

// The names of assets become names of files, so they must stay inside the project.
static bool asset_ok(const char *text, uint32_t bytes) {
    for (uint32_t i = 0; i < bytes; i++) {
        if (text[i] == '\\' || text[i] == ':' || (text[i] == '.' && i + 1 < bytes && text[i + 1] == '.')) return false;
        if (text[i] == '/' && (i == 0 || i + 1 == bytes || text[i + 1] == '/')) return false;
    }
    return true;
}

static bool blank(char c) { return c == ' ' || c == '\t'; }

// ---- one value ----
static bool is_text(const Prop *p) { return p->kind == PROP_TEXT || p->kind == PROP_ASSET; }
static uint32_t numbers_in(const Prop *p) { return is_text(p) ? 0 : p->kind == PROP_THREE ? 3 : p->kind == PROP_PAIR ? 2 : 1; }

static int32_t choice_find(const char *choices, const char *text, uint32_t bytes) {
    for (int32_t n = 0; choices; n++) {
        const char *bar = strchr(choices, '|');
        size_t length = bar ? (size_t)(bar - choices) : strlen(choices);
        if (length == bytes && memcmp(choices, text, bytes) == 0) return n;
        choices = bar ? bar + 1 : NULL;
    }
    return -1;
}

// The nth of them, up to the bar or the end.
static const char *choice_name(const char *choices, uint32_t n, uint32_t *bytes) {
    for (; n > 0; n--) choices = strchr(choices, '|') + 1;
    const char *bar = strchr(choices, '|');
    *bytes = (uint32_t)(bar ? (size_t)(bar - choices) : strlen(choices));
    return choices;
}

static bool not_a_choice(const Prop *p, char why[WORLD_WHY]) {
    const bool empty = p->from[0] == '|';                          // the first name may be the empty one
    return refuse(why, p->name, empty ? " must be empty or one of " : " must be one of ", p->from + empty, NULL);
}

bool prop_check(const Prop *p, PropValue *v, char why[WORLD_WHY]) {
    if (is_text(p)) {
        while (v->bytes && blank(v->text[0])) v->text++, v->bytes--;
        while (v->bytes && blank(v->text[v->bytes - 1])) v->bytes--;
        if (v->bytes >= p->bytes) {
            char most[16];
            text_put_number(most, sizeof most, (float)(p->bytes - 1));
            return refuse(why, p->name, " is too long: at most ", most, " bytes", NULL);
        }
        if (v->bytes && !text_ok(v->text, v->bytes)) return refuse(why, p->name, " has characters that no text may have", NULL);
        if (p->kind == PROP_ASSET && !asset_ok(v->text, v->bytes)) return refuse(why, p->name, " must be a name inside the project, like props/chair", NULL);
        return true;
    }
    if (p->kind == PROP_CHOICE && v->text) {
        int32_t n = choice_find(p->from, v->text, v->bytes);
        if (n < 0) return not_a_choice(p, why);
        v->n[0] = n;
    }
    double low = p->low, high = p->high;
    if (p->kind == PROP_COLOR) low = 0, high = WHITE;
    if ((p->kind == PROP_WHOLE || p->kind == PROP_PAIR) && high > INT32_MAX) high = INT32_MAX;       // a float cannot say it
    for (uint32_t i = 0; i < numbers_in(p); i++) {
        if (!(v->n[i] >= low && v->n[i] <= high)) {              // also not a number
            if (p->kind == PROP_COLOR) return refuse(why, p->name, " must be a colour, 0xRRGGBBAA", NULL);
            if (p->kind == PROP_CHOICE) return not_a_choice(p, why);
            char from[32], to[32];
            text_put_number(from, sizeof from, p->low);
            text_put_number(to, sizeof to, p->high);
            return refuse(why, p->name, " must be from ", from, " to ", to, NULL);
        }
        bool whole = p->kind != PROP_NUMBER && p->kind != PROP_THREE;
        if (whole && v->n[i] != (double)(int64_t)v->n[i]) return refuse(why, p->name, " must be a whole number", NULL);
        if (v->n[i] == 0) v->n[i] = 0;                           // no minus zero
    }
    return true;
}

// Which of the three numbers is the nth in the struct, and the other way round: both change the last two.
static uint32_t third(const Prop *p, uint32_t n) { return n && (p->from == PROP_WAY || p->from == PROP_SIZES) ? 3 - n : n; }

void prop_store(const Prop *p, void *owner, const PropValue *v) {
    char *to = (char *)owner + p->at;
    switch (p->kind) {
    case PROP_NUMBER:
    case PROP_THREE:
        for (uint32_t i = 0; i < numbers_in(p); i++) {
            float f = (float)v->n[third(p, i)];
            if (i == 2 && p->from == PROP_WAY) f = -f;           // away from the camera, and towards it
            if (f == 0) f = 0;                                   // a tiny negative number became minus zero
            memcpy(to + i * sizeof f, &f, sizeof f);
        }
        break;
    case PROP_WHOLE:
    case PROP_COLOR: {
        uint32_t u = (uint32_t)(int64_t)v->n[0];                 // one that may go below 0 is an int32_t there
        memcpy(to, &u, sizeof u);
        break;
    }
    case PROP_PAIR:
        for (uint32_t i = 0; i < 2; i++) {
            const int32_t whole = (int32_t)v->n[i];
            memcpy(to + i * sizeof whole, &whole, sizeof whole);
        }
        break;
    case PROP_YES_NO:
    case PROP_CHOICE: *to = (char)(v->n[0] != 0 && p->kind == PROP_YES_NO ? 1 : (int)v->n[0]); break;
    case PROP_TEXT:
    case PROP_ASSET:
        memset(to, 0, p->bytes);
        if (v->bytes) memcpy(to, v->text, v->bytes);
        break;
    }
}

PropValue prop_load(const Prop *p, const void *owner) {
    const char *from = (const char *)owner + p->at;
    PropValue v = {0};
    switch (p->kind) {
    case PROP_NUMBER:
    case PROP_THREE:
        for (uint32_t i = 0; i < numbers_in(p); i++) {
            float f;
            memcpy(&f, from + third(p, i) * sizeof f, sizeof f);
            v.n[i] = i == 1 && p->from == PROP_WAY && f != 0 ? -f : f;           // no minus zero
        }
        break;
    case PROP_WHOLE:
    case PROP_COLOR: {
        uint32_t u;
        memcpy(&u, from, sizeof u);
        v.n[0] = p->kind == PROP_WHOLE && p->low < 0 ? (double)(int32_t)u : (double)u;
        break;
    }
    case PROP_PAIR:
        for (uint32_t i = 0; i < 2; i++) {
            int32_t whole;
            memcpy(&whole, from + i * sizeof whole, sizeof whole);
            v.n[i] = whole;
        }
        break;
    case PROP_YES_NO: v.n[0] = *(const uint8_t *)from; break;
    case PROP_CHOICE:
        v.n[0] = *(const uint8_t *)from;
        v.text = choice_name(p->from, *(const uint8_t *)from, &v.bytes);
        break;
    case PROP_TEXT:
    case PROP_ASSET:
        v.text = from;
        v.bytes = (uint32_t)strlen(from);
        break;
    }
    return v;
}

// ---- defaults ----
void prop_defaults(const PropTable *table, void *owner) {
    for (uint32_t i = 0; i < table->count; i++) {
        const Prop *p = &table->props[i];
        const PropValue v = {.n = {p->def[0], p->def[1], p->def[2]}};
        prop_store(p, owner, &v);
    }
}

const Thing *thing_default(void) {
    static _Thread_local Thing t;
    static _Thread_local bool ready;
    if (!ready) prop_defaults(&THING_TABLE, &t);
    ready = true;
    return &t;
}

const Scene *scene_default(void) {
    static _Thread_local Scene s;
    static _Thread_local bool ready;
    if (!ready) prop_defaults(&SCENE_TABLE, &s);
    ready = true;
    return &s;
}

// ---- names and texts ----
int32_t prop_find(const PropTable *table, const char *name, uint32_t bytes) {
    for (uint32_t i = 0; i < table->count; i++) {
        const char *at = table->props[i].name;
        if (bytes && at[0] == name[0] && text_is(name, bytes, at)) return (int32_t)i;
    }
    return -1;
}

static uint32_t put_whole(char *out, double whole) {
    char digits[10];
    uint32_t count = 0, sign = whole < 0, n = (uint32_t)(int64_t)(sign ? -whole : whole);
    if (sign) out[0] = '-';
    do digits[count++] = (char)('0' + n % 10); while (n /= 10);
    for (uint32_t i = 0; i < count; i++) out[sign + i] = digits[count - 1 - i];
    return sign + count;
}

uint32_t prop_to_text(const Prop *p, const PropValue *v, char *out, uint32_t cap) {
    char numbers[ASSET_NAME] = {0};
    const char *from = numbers;
    char *text = numbers;
    uint32_t at = 0;
    switch (p->kind) {
    case PROP_NUMBER:
    case PROP_THREE:
        for (uint32_t i = 0; i < numbers_in(p); i++) {
            if (i) text[at++] = ' ';
            text_put_number(text + at, (uint32_t)sizeof numbers - at, (float)v->n[i]);
            at += (uint32_t)strlen(text + at);
        }
        break;
    case PROP_WHOLE: at = put_whole(text, v->n[0]); break;
    case PROP_PAIR:
        at = put_whole(text, v->n[0]);
        text[at++] = ' ';
        at += put_whole(text + at, v->n[1]);
        break;
    case PROP_COLOR: {
        uint32_t color = (uint32_t)v->n[0], digits = (color & 255) == 255 ? 6 : 8;
        text[at++] = '#';
        for (uint32_t i = 0; i < digits; i++) text[at++] = "0123456789abcdef"[color >> (28 - 4 * i) & 15];
        break;
    }
    case PROP_YES_NO: memcpy(text, v->n[0] != 0 ? "yes" : "no", at = v->n[0] != 0 ? 3 : 2); break;
    case PROP_CHOICE:
    case PROP_TEXT:
    case PROP_ASSET:
        at = v->bytes;
        from = v->text;
        break;
    }
    if (cap == 0) return 0;
    if (at > cap - 1) at = cap - 1;
    if (at) memcpy(out, from, at);
    out[at] = 0;
    return at;
}

static bool read_whole(const char *text, uint32_t bytes, bool below_0, double *out) {
    const bool minus = below_0 && bytes && *text == '-';
    double n = 0;
    if (minus) text++, bytes--;
    for (uint32_t i = 0; i < bytes; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
        n = n * 10 + (text[i] - '0');
    }
    *out = minus ? -n : n;
    return bytes > 0 && bytes < 12;
}

static bool read_color(const char *text, uint32_t bytes, double *out) {
    uint32_t color = 0;
    if ((bytes != 7 && bytes != 9) || text[0] != '#') return false;
    for (uint32_t i = 1; i < bytes; i++) {
        char c = text[i];
        int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return false;
        color = color << 4 | (uint32_t)digit;
    }
    *out = bytes == 7 ? (color << 8 | 255) : color;
    return true;
}

bool prop_from_text(const Prop *p, const char *text, uint32_t bytes, PropValue *out, char why[WORLD_WHY]) {
    PropValue v = {0};
    while (bytes && blank(text[0])) text++, bytes--;
    while (bytes && blank(text[bytes - 1])) bytes--;
    switch (p->kind) {
    case PROP_NUMBER:
    case PROP_THREE: {
        const char *at = text, *end = text + bytes;
        for (uint32_t i = 0; i < numbers_in(p); i++) {
            float f;
            if (!text_number(&at, end, &f) || (at < end && !blank(*at)))
                return refuse(why, p->name, p->kind == PROP_THREE ? " needs three numbers, like 0 0 2" : " needs a number, like 0.5", NULL);
            v.n[i] = f;
        }
        if (at != end) return refuse(why, p->name, p->kind == PROP_THREE ? " needs three numbers and nothing else" : " needs one number and nothing else", NULL);
        break;
    }
    case PROP_WHOLE:
        if (!read_whole(text, bytes, p->low < 0, v.n)) return refuse(why, p->name, " needs a whole number, like 3", NULL);
        break;
    case PROP_PAIR: {
        uint32_t first = 0, second;
        while (first < bytes && !blank(text[first])) first++;
        for (second = first; second < bytes && blank(text[second]);) second++;
        if (!read_whole(text, first, p->low < 0, &v.n[0]) || !read_whole(text + second, bytes - second, p->low < 0, &v.n[1]))
            return refuse(why, p->name, " needs two whole numbers, like 40 60", NULL);
        break;
    }
    case PROP_COLOR:
        if (!read_color(text, bytes, v.n)) return refuse(why, p->name, " needs a colour, like #ff8800, or #ff880080 for half see-through", NULL);
        break;
    case PROP_YES_NO:
        v.n[0] = text_is(text, bytes, "yes") || text_is(text, bytes, "true");
        if (v.n[0] == 0 && !text_is(text, bytes, "no") && !text_is(text, bytes, "false")) return refuse(why, p->name, " must be yes or no", NULL);
        break;
    case PROP_CHOICE:
    case PROP_TEXT:
    case PROP_ASSET:
        v.text = text;
        v.bytes = bytes;
        break;
    }
    if (!prop_check(p, &v, why)) return false;
    *out = v;
    return true;
}
