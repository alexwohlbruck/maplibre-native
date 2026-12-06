package org.maplibre.android.style.terrain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Test

class TerrainTest {

    @Test
    fun shadingDefaultsToUnshaded() {
        assertEquals(0f, Terrain("dem").shading)
        assertEquals(0f, Terrain("dem", 1.5f).shading)
    }

    @Test
    fun shadingIsPartOfEquality() {
        assertEquals(Terrain("dem", 1f, 2.5f), Terrain("dem", 1f, 2.5f))
        assertEquals(Terrain("dem", 1f, 2.5f).hashCode(), Terrain("dem", 1f, 2.5f).hashCode())
        assertNotEquals(Terrain("dem", 1f, 0f), Terrain("dem", 1f, 2.5f))
    }
}
