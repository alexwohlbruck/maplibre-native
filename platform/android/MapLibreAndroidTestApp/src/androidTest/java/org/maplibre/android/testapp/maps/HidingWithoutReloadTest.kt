package org.maplibre.android.testapp.maps

import androidx.test.internal.runner.junit4.AndroidJUnit4ClassRunner
import androidx.test.rule.ActivityTestRule
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.maplibre.android.AppCenter
import org.maplibre.android.maps.MapLibreMap
import org.maplibre.android.maps.Style
import org.maplibre.android.testapp.activity.espresso.DeviceIndependentTestActivity
import org.maplibre.geojson.LineString
import org.maplibre.geojson.Point
import org.maplibre.geojson.Polygon
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/**
 * Tests Style.setLayerMuted, MapLibreMap.setSymbolClip and MapLibreMap.setIsolatedCollisionLayers.
 */
@RunWith(AndroidJUnit4ClassRunner::class)
class HidingWithoutReloadTest : AppCenter() {

    @Rule
    @JvmField
    var rule = ActivityTestRule(DeviceIndependentTestActivity::class.java)

    private lateinit var map: MapLibreMap
    private lateinit var style: Style

    @Before
    fun setup() {
        val latch = CountDownLatch(1)
        rule.runOnUiThread {
            rule.activity.mapView.getMapAsync {
                map = it
                it.setStyle(Style.Builder().fromJson(STYLE)) { loaded ->
                    style = loaded
                    latch.countDown()
                }
            }
        }
        assertTrue(latch.await(30, TimeUnit.SECONDS))
    }

    private fun onUiThread(block: () -> Unit) {
        val latch = CountDownLatch(1)
        var failure: Throwable? = null
        rule.runOnUiThread {
            try {
                block()
            } catch (t: Throwable) {
                failure = t
            }
            latch.countDown()
        }
        assertTrue(latch.await(10, TimeUnit.SECONDS))
        failure?.let { throw it }
    }

    @Test
    fun mutingALayerKeepsItInTheStyle() = onUiThread {
        assertFalse(style.isLayerMuted("labels"))
        style.setLayerMuted("labels", true)
        assertTrue(style.isLayerMuted("labels"))
        assertTrue(style.getLayer("labels") != null)
        style.setLayerMuted("labels", false)
        assertFalse(style.isLayerMuted("labels"))
        style.setLayerMuted("missing", true)
        assertFalse(style.isLayerMuted("missing"))
    }

    @Test
    fun symbolClipTakesAPolygonOrNull() = onUiThread {
        val area = Polygon.fromLngLats(
            listOf(listOf(Point.fromLngLat(-1.0, -1.0), Point.fromLngLat(1.0, -1.0), Point.fromLngLat(1.0, 1.0),
                Point.fromLngLat(-1.0, 1.0), Point.fromLngLat(-1.0, -1.0)))
        )
        map.setSymbolClip(listOf("labels"), area)
        map.setSymbolClip(listOf("labels"), LineString.fromLngLats(listOf(Point.fromLngLat(0.0, 0.0), Point.fromLngLat(1.0, 1.0))))
        map.setSymbolClip(listOf("labels"), null)
    }

    @Test
    fun isolatedCollisionLayersAreKept() = onUiThread {
        assertEquals(emptyList<String>(), map.isolatedCollisionLayers)
        map.setIsolatedCollisionLayers(listOf("labels", "dots"))
        assertEquals(listOf("dots", "labels"), map.isolatedCollisionLayers)
        map.setIsolatedCollisionLayers(emptyList())
        assertEquals(emptyList<String>(), map.isolatedCollisionLayers)
    }

    companion object {
        private const val STYLE = """{
          "version": 8,
          "sources": {"points": {"type": "geojson", "data": {"type": "Point", "coordinates": [0, 0]}}},
          "layers": [{"id": "labels", "type": "symbol", "source": "points", "layout": {"text-field": "Label"}}]
        }"""
    }
}
