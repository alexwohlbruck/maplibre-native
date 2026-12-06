#ifdef GL_ES
precision mediump float;
#else

#if !defined(lowp)
#define lowp
#endif

#if !defined(mediump)
#define mediump
#endif

#if !defined(highp)
#define highp
#endif

#endif

out highp vec4 fragColor;

// Keeps an elevated line's fragment to its own tile, whose neighbours draw the rest of the line, and to the side of
// the terrain its pass draws: 1 underground, 2 overground, 0 both.
void elevated_line_fragment(highp vec2 tile_pos, highp float lift, float pass) {
    if (tile_pos.x < 0.0 || tile_pos.y < 0.0 || tile_pos.x > 8192.0 || tile_pos.y > 8192.0) discard;
    if (pass > 0.5 && pass < 1.5 && lift >= 0.0) discard;
    if (pass > 1.5 && lift < 0.0) discard;
}
