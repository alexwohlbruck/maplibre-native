package org.maplibre.android.style.terrain

/**
 * The style's 3D terrain configuration.
 *
 * Terrain drapes the map over the elevation data of a raster-dem source.
 * Per the style specification, `exaggeration` is a vertical multiplier where
 * 1.0 renders true-scale elevation.
 *
 * It is recommended to give terrain its own raster-dem source (even when it
 * uses the same tiles as a hillshade source) so styles stay portable with
 * maplibre-gl-js, which keeps a separate terrain source cache.
 *
 * @property source the id of the raster-dem source providing the elevation data
 * @property exaggeration the vertical exaggeration multiplier, 1.0 by default
 * @property shading how strongly the style's light shades the slopes: 0 (the default) leaves them
 * unshaded, 1 shades them as fill extrusions are, more exaggerates. The `terrain` object's `shading`
 * key in Parchment's fork; the renderer stores it but does not draw it yet.
 */
class Terrain @JvmOverloads constructor(
    val source: String,
    val exaggeration: Float = 1.0f,
    val shading: Float = 0.0f
) {
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is Terrain) return false
        return source == other.source && exaggeration == other.exaggeration && shading == other.shading
    }

    override fun hashCode(): Int {
        return 31 * (31 * source.hashCode() + exaggeration.hashCode()) + shading.hashCode()
    }

    override fun toString(): String {
        return "Terrain{source=$source, exaggeration=$exaggeration, shading=$shading}"
    }
}
