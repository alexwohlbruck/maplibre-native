package org.maplibre.android.maps.renderer;

import android.content.Context;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;

import androidx.annotation.CallSuper;
import androidx.annotation.Keep;
import androidx.annotation.NonNull;

import org.maplibre.android.LibraryLoader;
import org.maplibre.android.log.Logger;
import org.maplibre.android.maps.MapLibreMap;
import org.maplibre.android.maps.MapLibreMapOptions;

/**
 * The {@link MapRenderer} encapsulates the render thread.
 * <p>
 * Performs actions on the render thread to manage the resources and
 * render on the one end and acts as a scheduler to request work to
 * be performed on the render thread on the other.
 */
@Keep
public abstract class MapRenderer implements MapRendererScheduler {

  static {
    LibraryLoader.load();
  }

  private static final String TAG = "Mbgl-MapRenderer";

  /**
   * Rendering presentation refresh mode.
   */
  public enum RenderingRefreshMode {
    /**
     * The map is rendered only in response to an event that affects the rendering of the map.
     * This mode is preferred to improve battery life and overall system performance
     */
    WHEN_DIRTY,

    /**
     * The map is repeatedly re-rendered at the refresh rate of the display.
     * This mode is preferred when benchmarking the rendering
     */
    CONTINUOUS,
  }

  private static final long VSYNC_GRACE_NANOS = 2_000_000L;

  // Holds the pointer to the native peer after initialization
  private long nativePtr = 0;
  private volatile long frameIntervalNanos = 0;
  private int maximumFps = 0;
  private Surface activeSurface = null;
  private long lastFrameNanos = 0;
  private boolean frameDeferred = false;
  private final Handler pacer = new Handler(Looper.getMainLooper());
  private MapLibreMap.OnFpsChangedListener onFpsChangedListener;

  public static MapRenderer create(MapLibreMapOptions options, @NonNull Context context, Runnable initCallback) {

    MapRenderer renderer = null;
    String localFontFamily = options.getLocalIdeographFontFamily();

    if (options.getTextureMode()) {
      TextureView textureView = new TextureView(context);
      boolean translucentSurface = options.getTranslucentTextureSurface();
      renderer = MapRendererFactory.newTextureViewMapRenderer(context, textureView, localFontFamily,
              translucentSurface, options.getAntialiasingSampleCount(), initCallback);
    } else {
      boolean renderSurfaceOnTop = options.getRenderSurfaceOnTop();
      renderer = MapRendererFactory.newSurfaceViewMapRenderer(context, localFontFamily,
              renderSurfaceOnTop, options.getAntialiasingSampleCount(), initCallback);
    }

    renderer.nativeSetAntialiasingSampleCount(options.getAntialiasingSampleCount());
    return renderer;
  }

  public MapRenderer(@NonNull Context context, String localIdeographFontFamily) {
    float pixelRatio = context.getResources().getDisplayMetrics().density;

    // Initialize native peer
    nativeInitialize(this, pixelRatio, localIdeographFontFamily);
  }

  public abstract View getView();

  public void onStart() {
    // Implement if needed
  }

  public void onPause() {
    // Implement if needed
  }

  public void onResume() {
    // Implement if needed
  }

  public void onStop() {
    // Implement if needed
  }

  public void onDestroy() {
    // Implement if needed
  }

  public abstract void setRenderingRefreshMode(RenderingRefreshMode mode);

  public abstract RenderingRefreshMode getRenderingRefreshMode();

  public void setOnFpsChangedListener(MapLibreMap.OnFpsChangedListener listener) {
    onFpsChangedListener = listener;
  }

  @CallSuper
  protected void onSurfaceCreated(Surface surface) {
    final int fps;
    synchronized (pacer) {
      activeSurface = surface;
      fps = maximumFps;
    }
    applySurfaceFrameRate(surface, fps);
    nativeOnSurfaceCreated(surface);
  }

  @CallSuper
  protected void onSurfaceChanged(int width, int height) {
    nativeOnSurfaceChanged(width, height);
  }

  @CallSuper
  protected void onSurfaceDestroyed() {
    synchronized (pacer) {
      activeSurface = null;
    }
    nativeOnSurfaceDestroyed();
  }

  @CallSuper
  protected void onDrawFrame() {
    synchronized (pacer) {
      lastFrameNanos = SystemClock.elapsedRealtimeNanos();
    }
    try {
      nativeRender();
    } catch (java.lang.Error error) {
      Logger.e(TAG, error.getMessage());
    }
    if (onFpsChangedListener != null) {
      updateFps();
    }
  }

  public void setSwapBehaviorFlush(boolean flush) {
    nativeSetSwapBehaviorFlush(flush);
  }

  /**
   * May be called from any thread.
   * <p>
   * Called from the native peer to schedule work on the GL
   * thread. Explicit override for easier to read jni code.
   *
   * @param runnable the runnable to execute
   * @see MapRendererRunnable
   */
  @CallSuper
  void queueEvent(MapRendererRunnable runnable) {
    this.queueEvent((Runnable) runnable);
  }

  private native void nativeInitialize(MapRenderer self,
                                       float pixelRatio,
                                       String localIdeographFontFamily);

  @CallSuper
  @Override
  protected native void finalize() throws Throwable;

  private native void nativeOnSurfaceCreated(Surface surface);

  private native void nativeOnSurfaceChanged(int width, int height);

  private native void nativeOnSurfaceDestroyed();

  protected native void nativeReset();

  private native void nativeRender();

  private native void nativeSetSwapBehaviorFlush(boolean flush);

  private native void nativeSetAntialiasingSampleCount(int samples);

  private long timeElapsed;

  private void updateFps() {
    long currentTime = System.nanoTime();
    if (timeElapsed > 0) {
      double fps = 1E9 / ((currentTime - timeElapsed));
      onFpsChangedListener.onFpsChanged(fps);
    }
    timeElapsed = currentTime;
  }

  /**
   * The max frame rate at which this render is rendered,
   * but it can't excess the ability of device hardware.
   *
   * @param maximumFps Can be set to arbitrary integer values; 0 or less draws as often as the map asks, up to the
   *                   display's rate. It may be changed at any time.
   */
  public void setMaximumFps(int maximumFps) {
    frameIntervalNanos = maximumFps > 0 ? (long) (1E9 / maximumFps) : 0;
    final Surface surface;
    synchronized (pacer) {
      if (this.maximumFps == maximumFps) {
        return;
      }
      this.maximumFps = maximumFps;
      surface = activeSurface;
    }
    applySurfaceFrameRate(surface, maximumFps);
  }

  private static void applySurfaceFrameRate(Surface surface, int fps) {
    if (surface == null || !surface.isValid()) {
      return;
    }
    final float rate = fps > 0 ? (float) fps : 0f;
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
      surface.setFrameRate(rate, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT, Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
    } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
      surface.setFrameRate(rate, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
    }
  }

  /**
   * Holds a frame asked for sooner than the maximum frame rate allows, asking for it again once the interval since
   * the last frame has passed, rather than drawing it and sleeping the render thread through the rest. Requests in
   * the meantime join the one held. May be called from any thread.
   *
   * @return true when the frame was held, and the caller should not ask for it now
   */
  protected final boolean holdForMaximumFps() {
    final long interval = frameIntervalNanos;
    if (interval <= 0) {
      return false;
    }
    final long wait;
    synchronized (pacer) {
      if (frameDeferred) {
        return true;
      }
      wait = lastFrameNanos + interval - SystemClock.elapsedRealtimeNanos();
      // Keep a small vsync margin so 60 Hz ticks do not defer past their own deadline.
      if (wait <= VSYNC_GRACE_NANOS) {
        return false;
      }
      frameDeferred = true;
    }
    final long delayMs = Math.max(1L, (wait - VSYNC_GRACE_NANOS + 999_999L) / 1_000_000L);
    pacer.postDelayed(() -> {
      synchronized (pacer) {
        frameDeferred = false;
      }
      requestRender();
    }, delayMs);
    return true;
  }
}
