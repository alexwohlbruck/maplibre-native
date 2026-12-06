package org.maplibre.android.maps;

import androidx.annotation.ColorInt;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import java.util.Objects;

/**
 * Road tunnels cut into the terrain at their portals, for {@link MapLibreMap#setTunnels(TunnelOptions)}.
 * <p>
 * The map draws them while its style has terrain and {@link #objectsDrawn} is true, from zoom 15,
 * and mutes the flat tunnel lines under them there.
 */
public final class TunnelOptions {

  /** The web's light colours: a road's floor, the concrete and the wall tops. */
  @ColorInt
  public static final int DEFAULT_SURFACE_COLOR = 0xFF787D87;
  @ColorInt
  public static final int DEFAULT_CONCRETE_COLOR = 0xFFE0E0E6;
  @ColorInt
  public static final int DEFAULT_PARAPET_COLOR = 0xFFF5F5F7;

  /** Barrelman's {@code tunnel_cuts} tile URL, with {z}, {x} and {y} to fill in; read at zoom 14. */
  @NonNull
  public final String tunnelCutsUrl;

  /** The layer the tunnels are drawn under; null, or a layer the style lacks, draws them over every layer. */
  @Nullable
  public final String beforeLayerId;

  /** A road's floor. */
  @ColorInt
  public final int surfaceColor;

  /** The walls, the headwall and the bore; a path's floor, and a rail's at 80%. */
  @ColorInt
  public final int concreteColor;

  /** The tops of the walls and the headwall. */
  @ColorInt
  public final int parapetColor;

  /** Whether the map's 3D objects are drawn: the tunnels are drawn only with them. */
  public final boolean objectsDrawn;

  public TunnelOptions(@NonNull String tunnelCutsUrl) {
    this(tunnelCutsUrl, null, DEFAULT_SURFACE_COLOR, DEFAULT_CONCRETE_COLOR, DEFAULT_PARAPET_COLOR, true);
  }

  public TunnelOptions(@NonNull String tunnelCutsUrl, @Nullable String beforeLayerId, @ColorInt int surfaceColor,
                       @ColorInt int concreteColor, @ColorInt int parapetColor, boolean objectsDrawn) {
    this.tunnelCutsUrl = tunnelCutsUrl;
    this.beforeLayerId = beforeLayerId;
    this.surfaceColor = surfaceColor;
    this.concreteColor = concreteColor;
    this.parapetColor = parapetColor;
    this.objectsDrawn = objectsDrawn;
  }

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof TunnelOptions)) {
      return false;
    }
    TunnelOptions other = (TunnelOptions) o;
    return tunnelCutsUrl.equals(other.tunnelCutsUrl) && Objects.equals(beforeLayerId, other.beforeLayerId)
      && surfaceColor == other.surfaceColor && concreteColor == other.concreteColor
      && parapetColor == other.parapetColor && objectsDrawn == other.objectsDrawn;
  }

  @Override
  public int hashCode() {
    return Objects.hash(tunnelCutsUrl, beforeLayerId, surfaceColor, concreteColor, parapetColor, objectsDrawn);
  }
}
