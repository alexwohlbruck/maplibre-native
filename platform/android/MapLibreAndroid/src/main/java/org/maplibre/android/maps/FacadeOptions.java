package org.maplibre.android.maps;

import androidx.annotation.NonNull;

import java.util.Arrays;

/**
 * The built-in facades shaded walls are drawn with: soft glass bands, a look per kind of building
 * ({@code fill-extrusion-facade-style}), and at night a share of the buildings lit, spilling light on
 * the ground round them. The web app's {@code facadeWallShader}; colours are sRGB 0-1.
 */
public final class FacadeOptions {

  /** The glass's colour. */
  @NonNull
  public float[] glass = {0.55f, 0.7f, 0.86f};
  /** How much of the glass is its own colour rather than the wall's. */
  public float glassMix = 0.6f;
  /** 1 lights the windows, 0 by day. */
  public float night = 0f;
  /** The lit windows' colour. */
  @NonNull
  public float[] windowLight = {1f, 0.82f, 0.56f};
  /** How strongly lit windows glow. */
  public float windowGlow = 1f;
  /** Multiplies every kind of building's share of lit buildings. */
  public float litScale = 0f;

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof FacadeOptions)) {
      return false;
    }
    FacadeOptions other = (FacadeOptions) o;
    return Arrays.equals(glass, other.glass) && glassMix == other.glassMix && night == other.night
      && Arrays.equals(windowLight, other.windowLight) && windowGlow == other.windowGlow
      && litScale == other.litScale;
  }

  @Override
  public int hashCode() {
    return Arrays.hashCode(new float[] {glassMix, night, windowGlow, litScale});
  }
}
