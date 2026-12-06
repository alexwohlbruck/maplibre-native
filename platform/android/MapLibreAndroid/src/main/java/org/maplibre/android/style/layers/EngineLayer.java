package org.maplibre.android.style.layers;

import androidx.annotation.Keep;

/**
 * A layer the map adds and removes itself, such as the 3D bridge decks and tunnel cuts. It has no properties beyond
 * those every {@link Layer} has.
 */
public final class EngineLayer extends Layer {

  @Keep
  EngineLayer(long nativePtr) {
    super(nativePtr);
  }

  @Override
  @Keep
  protected native void finalize() throws Throwable;
}
