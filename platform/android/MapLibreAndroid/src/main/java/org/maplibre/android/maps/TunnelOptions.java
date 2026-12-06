package org.maplibre.android.maps;

import androidx.annotation.ColorInt;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import java.util.Objects;

/**
 * Road tunnels cut into the terrain at their portals, for {@link MapLibreMap#setTunnels(TunnelOptions)}.
 * <p>
 * The map draws them while its style has terrain and {@link #objectsDrawn} is true, from zoom 15,
 * and mutes the flat tunnel lines under them there. A colour left null takes the deck material of the
 * same name from the style's {@code parchment:deck-palette} metadata, or the web's light palette without it.
 */
public final class TunnelOptions {

  /** Barrelman's {@code tunnel_cuts} tile URL, with {z}, {x} and {y} to fill in; read at zoom 14. */
  @NonNull
  public final String tunnelCutsUrl;

  /**
   * The layer the tunnels are drawn under. Null, or a layer the style lacks, draws them under the layer the
   * style's {@code parchment:object-anchor} metadata names, or over every layer without it.
   */
  @Nullable
  public final String beforeLayerId;

  /** A road's floor; null for the style's. */
  @Nullable
  @ColorInt
  public final Integer surfaceColor;

  /** The walls, the headwall and the bore; a path's floor, and a rail's at 80%. Null for the style's. */
  @Nullable
  @ColorInt
  public final Integer concreteColor;

  /** The tops of the walls and the headwall; null for the style's. */
  @Nullable
  @ColorInt
  public final Integer parapetColor;

  /** Whether the map's 3D objects are drawn: the tunnels are drawn only with them. */
  public final boolean objectsDrawn;

  /** Tunnels in the style's colours, under its object anchor. */
  public TunnelOptions(@NonNull String tunnelCutsUrl) {
    this(tunnelCutsUrl, null, null, null, null, true);
  }

  public TunnelOptions(@NonNull String tunnelCutsUrl, @Nullable String beforeLayerId,
                       @Nullable @ColorInt Integer surfaceColor, @Nullable @ColorInt Integer concreteColor,
                       @Nullable @ColorInt Integer parapetColor, boolean objectsDrawn) {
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
      && Objects.equals(surfaceColor, other.surfaceColor) && Objects.equals(concreteColor, other.concreteColor)
      && Objects.equals(parapetColor, other.parapetColor) && objectsDrawn == other.objectsDrawn;
  }

  @Override
  public int hashCode() {
    return Objects.hash(tunnelCutsUrl, beforeLayerId, surfaceColor, concreteColor, parapetColor, objectsDrawn);
  }
}
