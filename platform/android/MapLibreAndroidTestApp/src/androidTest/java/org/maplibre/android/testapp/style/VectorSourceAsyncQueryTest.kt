package org.maplibre.android.testapp.style

import android.os.Looper
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.maplibre.android.geometry.LatLngBounds
import org.maplibre.android.style.sources.TileSet
import org.maplibre.android.style.sources.VectorSource
import org.maplibre.android.testapp.activity.EspressoTest
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference

/**
 * The asynchronous bounded read answers on the thread that asked, from the native run loop: the callback's class and
 * method must already be known there, where only the boot class loader is.
 */
@RunWith(AndroidJUnit4::class)
class VectorSourceAsyncQueryTest : EspressoTest() {

    @Test
    fun answersOnTheCallingThread() {
        validateTestSetup()
        val answered = CountDownLatch(2)
        val answeredOn = AtomicReference<Thread>()
        rule.runOnUiThread {
            val source = VectorSource("async-query", TileSet("2.1.0", "https://example.com/{z}/{x}/{y}.pbf"))
            maplibreMap.style!!.addSource(source)
            val bounds = LatLngBounds.from(1.0, 1.0, -1.0, -1.0)
            repeat(2) {
                source.querySourceFeaturesAsync(arrayOf("roads"), bounds, null) {
                    answeredOn.set(Thread.currentThread())
                    answered.countDown()
                }
            }
        }
        assertTrue("answered", answered.await(10, TimeUnit.SECONDS))
        assertEquals(Looper.getMainLooper().thread, answeredOn.get())
    }
}
